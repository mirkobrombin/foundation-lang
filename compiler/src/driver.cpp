#include "foundation/driver.hpp"

#include "foundation/application.hpp"
#include "foundation/codegen.hpp"
#include "foundation/documentation.hpp"
#include "foundation/formatter.hpp"
#include "foundation/imports.hpp"
#include "foundation/lint.hpp"
#include "foundation/lower.hpp"
#include "foundation/llvm_codegen.hpp"
#include "foundation/metadata.hpp"
#include "foundation/package.hpp"
#include "foundation/package_interface.hpp"
#include "foundation/process.hpp"
#include "foundation/project.hpp"
#include "foundation/sdk.hpp"
#include "foundation/sema.hpp"

#include <llvm/TargetParser/Triple.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <regex>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <process.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace foundation {

namespace {

class TempDirectory {
  public:
    explicit TempDirectory(std::filesystem::path path) : path_(std::move(path)) {}

    TempDirectory(const TempDirectory &) = delete;
    TempDirectory &operator=(const TempDirectory &) = delete;

    TempDirectory(TempDirectory &&other) noexcept : path_(std::move(other.path_)) {
        other.path_.clear();
    }

    TempDirectory &operator=(TempDirectory &&) = delete;

    ~TempDirectory() {
        if (path_.empty()) {
            return;
        }
        std::error_code error;
        std::filesystem::remove_all(path_, error);
    }

    [[nodiscard]] const std::filesystem::path &path() const { return path_; }

  private:
    std::filesystem::path path_;
};

bool prepareParent(const std::filesystem::path &path) {
    const auto parent = path.parent_path();
    if (parent.empty()) {
        return true;
    }

    std::error_code error;
    std::filesystem::create_directories(parent, error);
    if (!error) {
        return true;
    }
    std::cerr << "foundationc: cannot create output directory " << parent.string() << ": "
              << error.message() << '\n';
    return false;
}

bool writeFile(const std::filesystem::path &path, std::string_view contents) {
    if (!prepareParent(path)) {
        return false;
    }

    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) {
        std::cerr << "foundationc: cannot write " << path.string() << '\n';
        return false;
    }
    output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    if (output) {
        return true;
    }
    std::cerr << "foundationc: failed while writing " << path.string() << '\n';
    return false;
}

std::optional<std::string> readSourceFile(const std::filesystem::path &path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        std::cerr << "foundationc: cannot read " << path.string() << '\n';
        return std::nullopt;
    }
    std::ostringstream contents;
    contents << input.rdbuf();
    if (input.bad()) {
        std::cerr << "foundationc: failed while reading " << path.string() << '\n';
        return std::nullopt;
    }
    return contents.str();
}

std::vector<std::string> llvmSourcePaths(const std::vector<DiagnosticSource> &sources) {
    std::vector<std::string> paths;
    paths.reserve(sources.size());
    for (const auto &source : sources) {
        paths.push_back(source.identity.empty() ? source.path : source.identity);
    }
    return paths;
}

std::vector<std::string> llvmReproducibleSourcePaths(
    const std::vector<DiagnosticSource> &sources) {
    std::vector<std::string> paths;
    paths.reserve(sources.size());
    for (const auto &source : sources) {
        paths.push_back(source.path.empty() ? source.identity : source.path);
    }
    return paths;
}

std::filesystem::path normalizedAbsolutePath(const std::filesystem::path &path) {
    std::error_code error;
    const auto absolute = std::filesystem::absolute(path, error);
    return (error ? path : absolute).lexically_normal();
}

void appendSourcePathMap(std::vector<std::string> &arguments, std::string_view compilerId,
                         const std::filesystem::path &source, std::string_view replacement) {
    if (source.empty()) {
        return;
    }
    const auto prefix = normalizedAbsolutePath(source).string();
    if (compilerId == "MSVC") {
        arguments.push_back("/pathmap:" + prefix + "=" + std::string(replacement));
        return;
    }
    arguments.push_back("-ffile-prefix-map=" + prefix + "=" + std::string(replacement));
}

std::filesystem::path sourceIdentity(const std::filesystem::path &path) {
    std::error_code error;
    auto result = std::filesystem::absolute(path, error);
    if (error) {
        return path.lexically_normal();
    }
    const auto canonical = std::filesystem::weakly_canonical(result, error);
    return error ? result.lexically_normal() : canonical;
}

std::vector<std::size_t> rootProjectSources(const std::filesystem::path &source,
                                            const ProjectAnalysis &analysis) {
    std::vector<std::size_t> result;
    std::error_code error;
    const auto sourceStatus = std::filesystem::status(source, error);
    if (!error && std::filesystem::is_regular_file(sourceStatus)) {
        const auto identity = sourceIdentity(source).generic_string();
        for (std::size_t index = 0; index < analysis.sources.size(); ++index) {
            if (analysis.sources[index].identity == identity) {
                result.push_back(index);
                break;
            }
        }
        return result;
    }
    if (error || !std::filesystem::is_directory(sourceStatus)) {
        return result;
    }
    const auto root = sourceIdentity(source);
    for (std::size_t index = 0; index < analysis.sources.size(); ++index) {
        const auto &input = analysis.sources[index];
        if (input.path.starts_with("packages/")) {
            continue;
        }
        const auto relative = std::filesystem::path(input.identity).lexically_relative(root);
        if (!relative.empty() && *relative.begin() != "..") {
            result.push_back(index);
        }
    }
    return result;
}

CodeStandardProfile projectCodeStandard(const std::filesystem::path &source) {
    const auto manifestPath = discoverPackageManifest(source);
    if (!manifestPath.has_value()) {
        return CodeStandardProfile::Standard;
    }
    const auto manifest = readPackageManifest(*manifestPath);
    return manifest.value.has_value() ? manifest.value->codeStandard
                                      : CodeStandardProfile::Standard;
}

long processId() {
#ifdef _WIN32
    return static_cast<long>(_getpid());
#else
    return static_cast<long>(getpid());
#endif
}

bool replaceableFile(const std::filesystem::path &path) {
    std::error_code error;
    const auto status = std::filesystem::symlink_status(path, error);
    if (error) {
        std::cerr << "foundationc: cannot inspect " << path.string() << ": " << error.message()
                  << '\n';
        return false;
    }
    if (std::filesystem::is_symlink(status)) {
        std::cerr << "foundationc: refusing to replace symbolic link " << path.string() << '\n';
        return false;
    }
    if (!std::filesystem::is_regular_file(status)) {
        std::cerr << "foundationc: refusing to replace non-regular file " << path.string() << '\n';
        return false;
    }
    return true;
}

bool writeExclusiveFile(const std::filesystem::path &path, std::string_view contents) {
#ifdef _WIN32
    const auto handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        std::cerr << "foundationc: cannot create temporary file " << path.string()
                  << ": win32 error " << GetLastError() << '\n';
        return false;
    }
    std::size_t offset{};
    bool written = true;
    while (offset < contents.size()) {
        const auto remaining = contents.size() - offset;
        const auto limit = static_cast<std::size_t>(std::numeric_limits<DWORD>::max());
        const auto chunk = static_cast<DWORD>(remaining < limit ? remaining : limit);
        DWORD count{};
        if (WriteFile(handle, contents.data() + offset, chunk, &count, nullptr) == 0 ||
            count == 0) {
            written = false;
            break;
        }
        offset += count;
    }
    if (written && FlushFileBuffers(handle) == 0) {
        written = false;
    }
    if (CloseHandle(handle) == 0) {
        written = false;
    }
#else
    auto flags = O_WRONLY | O_CREAT | O_EXCL;
#ifdef O_NOFOLLOW
    flags |= O_NOFOLLOW;
#endif
    const auto descriptor = open(path.c_str(), flags, S_IRUSR | S_IWUSR);
    if (descriptor < 0) {
        std::cerr << "foundationc: cannot create temporary file " << path.string() << '\n';
        return false;
    }
    std::size_t offset{};
    bool written = true;
    while (offset < contents.size()) {
        const auto count = write(descriptor, contents.data() + offset, contents.size() - offset);
        if (count < 0) {
            if (errno == EINTR) {
                continue;
            }
            written = false;
            break;
        }
        if (count == 0) {
            written = false;
            break;
        }
        offset += static_cast<std::size_t>(count);
    }
    if (written && fsync(descriptor) != 0) {
        written = false;
    }
    if (close(descriptor) != 0) {
        written = false;
    }
#endif
    if (written) {
        return true;
    }
    std::cerr << "foundationc: failed while writing temporary file " << path.string() << '\n';
    std::error_code removeError;
    std::filesystem::remove(path, removeError);
    return false;
}

bool replaceFile(const std::filesystem::path &path, std::string_view contents) {
    if (!replaceableFile(path)) {
        return false;
    }
    std::error_code error;
    const auto status = std::filesystem::symlink_status(path, error);
    if (error) {
        std::cerr << "foundationc: cannot inspect " << path.string() << ": " << error.message()
                  << '\n';
        return false;
    }

    static std::atomic<unsigned long> sequence{};
    const auto suffix = ".foundation-format-" + std::to_string(processId()) + "-" +
                        std::to_string(sequence.fetch_add(1, std::memory_order_relaxed));
    auto temporary = path;
    temporary += suffix;
    if (!writeExclusiveFile(temporary, contents)) {
        return false;
    }
    std::filesystem::permissions(temporary, status.permissions(), error);
    if (error) {
        std::cerr << "foundationc: cannot preserve permissions for " << path.string() << ": "
                  << error.message() << '\n';
        std::filesystem::remove(temporary, error);
        return false;
    }
#ifdef _WIN32
    if (MoveFileExW(temporary.c_str(), path.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0) {
        return true;
    }
    std::cerr << "foundationc: cannot replace " << path.string() << ": win32 error "
              << GetLastError() << '\n';
#else
    std::filesystem::rename(temporary, path, error);
    if (!error) {
        return true;
    }
    std::cerr << "foundationc: cannot replace " << path.string() << ": " << error.message()
              << '\n';
#endif
    std::filesystem::remove(temporary, error);
    return false;
}

std::optional<std::vector<std::filesystem::path>> formatterSources(
    const std::filesystem::path &input) {
    std::error_code error;
    const auto status = std::filesystem::status(input, error);
    if (error) {
        std::cerr << "foundationc: cannot inspect " << input.string() << ": " << error.message()
                  << '\n';
        return std::nullopt;
    }
    if (std::filesystem::is_regular_file(status)) {
        if (input.extension() != ".fn") {
            std::cerr << "foundationc: expected a .fn source file\n";
            return std::nullopt;
        }
        return std::vector<std::filesystem::path>{input};
    }
    if (!std::filesystem::is_directory(status)) {
        std::cerr << "foundationc: expected a Foundation source file or project directory\n";
        return std::nullopt;
    }

    std::vector<std::filesystem::path> sourceRoots{input};
    if (const auto manifest = discoverPackageManifest(input); manifest.has_value()) {
        const auto absoluteInput = std::filesystem::absolute(input, error);
        if (error) {
            std::cerr << "foundationc: cannot identify package project " << input.string()
                      << ": " << error.message() << '\n';
            return std::nullopt;
        }
        const auto sameProject =
            std::filesystem::equivalent(absoluteInput, manifest->parent_path(), error);
        if (error) {
            std::cerr << "foundationc: cannot identify package project " << input.string()
                      << ": " << error.message() << '\n';
            return std::nullopt;
        }
        if (sameProject) {
            const auto &sdk = packageSdkVersion();
            const auto project = loadLockedPackageProject(
                *manifest, sdk, hostTargetPlatform(), defaultPackageStore(), false);
            if (!project.value.has_value()) {
                for (const auto &packageError : project.errors) {
                    std::cerr << renderPackageError(packageError);
                }
                return std::nullopt;
            }
            sourceRoots = {project.value->sources.front().sourceRoot};
            if (project.value->manifest.testSource.has_value()) {
                sourceRoots.push_back(project.value->projectRoot /
                                      *project.value->manifest.testSource);
            }
        }
    }

    std::vector<std::filesystem::path> sources;
    for (const auto &sourceRoot : sourceRoots) {
        error.clear();
        std::filesystem::recursive_directory_iterator current(sourceRoot, error);
        const std::filesystem::recursive_directory_iterator end;
        while (!error && current != end) {
            const auto &entry = *current;
            const auto name = entry.path().filename().string();
            if (entry.is_directory(error) &&
                (name == "build" || (!name.empty() && name[0] == '.'))) {
                current.disable_recursion_pending();
            } else if (!error && entry.is_regular_file(error) &&
                       entry.path().extension() == ".fn") {
                sources.push_back(entry.path());
            }
            current.increment(error);
        }
        if (error) {
            std::cerr << "foundationc: cannot walk " << sourceRoot.string() << ": "
                      << error.message() << '\n';
            return std::nullopt;
        }
    }
    std::sort(sources.begin(), sources.end(), [](const auto &left, const auto &right) {
        return left.generic_string() < right.generic_string();
    });
    if (sources.empty()) {
        std::cerr << "foundationc: no .fn source files found under " << input.string()
                  << '\n';
        return std::nullopt;
    }
    return sources;
}

std::optional<TempDirectory> createTempDirectory() {
    std::error_code error;
    const auto root = std::filesystem::temp_directory_path(error);
    if (error) {
        std::cerr << "foundationc: cannot find temporary directory: " << error.message() << '\n';
        return std::nullopt;
    }

    static std::atomic<unsigned long> sequence{};
    for (unsigned int attempt = 0; attempt < 100; ++attempt) {
        const auto suffix = std::to_string(processId()) + "-" +
                            std::to_string(sequence.fetch_add(1, std::memory_order_relaxed));
        auto candidate = root / ("foundationc-" + suffix);
        if (std::filesystem::create_directory(candidate, error)) {
            return TempDirectory(std::move(candidate));
        }
        if (error && error != std::errc::file_exists) {
            std::cerr << "foundationc: cannot create temporary directory: " << error.message()
                      << '\n';
            return std::nullopt;
        }
        error.clear();
    }

    std::cerr << "foundationc: cannot allocate a unique temporary directory\n";
    return std::nullopt;
}

std::string_view generatedProgramExtension(BackendKind backend, TargetPlatform platform,
                                           bool targetToolchain) {
    if (backend == BackendKind::C) {
        return ".c";
    }
    if (!targetToolchain) {
        return ".bc";
    }
    return platform == TargetPlatform::Windows ? ".obj" : ".o";
}

std::filesystem::path generatedProgramPath(const std::filesystem::path &directory,
                                           BackendKind backend, TargetPlatform platform,
                                           bool targetToolchain) {
    const auto extension = generatedProgramExtension(backend, platform, targetToolchain);
    return directory / ("program" + std::string(extension));
}

int report(const std::filesystem::path &path, const Compilation &compilation) {
    if (!compilation.diagnostics.hasErrors()) {
        return 0;
    }
    if (compilation.sources.empty()) {
        std::cerr << renderDiagnostics(path.string(), {}, compilation.diagnostics);
    } else {
        std::cerr << renderDiagnostics(compilation.sources, compilation.diagnostics);
    }
    return 1;
}

// The resolved code generation target of one command. A host target without target options keeps
// every build step exactly as it was before targets existed: the configured C compiler, the host
// linker, and the host system libraries. Any other target compiles C and links through Clang.
struct BuildTarget {
    LlvmTargetSelection selection;
    TargetPlatform platform{hostTargetPlatform()};
    bool cross{};
    bool toolchain{};
    std::optional<std::filesystem::path> sysroot;
    std::optional<std::filesystem::path> cCompiler;
};

LlvmTargetSelection hostTargetSelection() {
    LlvmTargetSelection selection;
    selection.triple = defaultLlvmTargetTriple();
    selection.cpu = "generic";
    selection.coff = llvm::Triple(selection.triple).isOSBinFormatCOFF();
    return selection;
}

// Validates the triple, CPU, and features and maps the triple to its platform; with
// `--target freestanding` every triple generates code without an operating system. Reports
// FDN8002, FDN8005, FDN8006, FDN8007, or FDN8009.
std::optional<BuildTarget> resolveBuildTarget(const TargetOptions &options,
                                              Diagnostics &diagnostics) {
    BuildTarget result;
    result.selection = hostTargetSelection();
    if (options.empty()) {
        return result;
    }
    const auto selection = selectLlvmTarget(options.triple.value_or(defaultLlvmTargetTriple()),
                                            options.cpu, options.features, diagnostics);
    if (!selection.has_value()) {
        return std::nullopt;
    }
    if (options.sixNative && selection->triple != "x86_64-unknown-freebsd15.1" &&
        selection->triple != "aarch64-unknown-freebsd15.1") {
        diagnostics.error(
            "FDN8009",
            "SIX requires x86_64-unknown-freebsd15.1 or aarch64-unknown-freebsd15.1",
            {});
        return std::nullopt;
    }
    const auto platform = options.platform == TargetPlatform::Freestanding
                              ? std::optional<TargetPlatform>{TargetPlatform::Freestanding}
                              : tripleTargetPlatform(selection->triple);
    if (!platform.has_value()) {
        diagnostics.error("FDN8009",
                          "triple " + selection->triple +
                              " names an operating system without a Foundation target",
                          {});
        return std::nullopt;
    }
    if (options.platform.has_value() && *options.platform != *platform) {
        diagnostics.error("FDN8009",
                          "triple " + selection->triple + " builds for " +
                              std::string(targetPlatformName(*platform)) + ", not --target " +
                              std::string(targetPlatformName(*options.platform)),
                          {});
        return std::nullopt;
    }
    result.selection = *selection;
    result.platform = *platform;
    result.cross = selection->triple != defaultLlvmTargetTriple();
    result.toolchain = result.cross || options.cpu.has_value() || options.features.has_value() ||
                       options.sysroot.has_value() || options.cCompiler.has_value() ||
                       *platform == TargetPlatform::Freestanding;
    result.sysroot = options.sysroot;
    result.cCompiler = options.cCompiler;
    return result;
}

// Requires the lock of a package project to target the triple's platform. The lock never records
// the triple, so only the platform is compared.
bool lockMatchesTarget(const std::filesystem::path &source, const TargetOptions &options,
                       const BuildTarget &target, Diagnostics &diagnostics) {
    if (!options.triple.has_value()) {
        return true;
    }
    const auto manifestPath = discoverPackageManifest(source);
    if (!manifestPath.has_value()) {
        return true;
    }
    const auto lock = readPackageLock(manifestPath->parent_path() / "foundation.lock");
    if (!lock.value.has_value() || lock.value->target == target.platform) {
        return true;
    }
    diagnostics.error("FDN8009",
                      "triple " + target.selection.triple + " builds for " +
                          std::string(targetPlatformName(target.platform)) +
                          " but the lock targets " +
                          std::string(targetPlatformName(lock.value->target)),
                      {});
    return false;
}

LlvmCodegenOptions targetCodegenOptions(const BuildTarget &target) {
    LlvmCodegenOptions options;
    options.targetTriple = target.selection.triple;
    options.cpu = target.selection.cpu;
    options.features = target.selection.features;
    return options;
}

std::string_view targetObjectExtension(const BuildTarget &target) {
    return target.platform == TargetPlatform::Windows ? ".obj" : ".o";
}

// The Clang that belongs to the compiler's LLVM: FOUNDATION_CLANG when set, the SDK's bin/clang
// when the SDK ships one, and otherwise the Clang found when the compiler was configured.
std::string toolchainClang() {
    if (const auto *configured = std::getenv("FOUNDATION_CLANG");
        configured != nullptr && configured[0] != '\0') {
        return configured;
    }
#ifdef _WIN32
    const auto shipped = sdkAsset("bin/clang.exe", std::filesystem::path{FOUNDATION_CLANG});
#else
    const auto shipped = sdkAsset("bin/clang", std::filesystem::path{FOUNDATION_CLANG});
#endif
    std::error_code error;
    if (std::filesystem::is_regular_file(shipped, error)) {
        return shipped.string();
    }
    return FOUNDATION_CLANG;
}

std::filesystem::path runtimeIncludeDirectory() {
    return sdkAsset("runtime/include", std::filesystem::path{FOUNDATION_RUNTIME_INCLUDE});
}

// The options every Clang invocation for a target receives: the triple, the sysroot, the linker of
// a cross build, and the CPU and features after every option the driver derives from the triple,
// so explicit entries take precedence. Without --cpu, Clang keeps its default CPU for the triple.
void appendTargetCompilerOptions(std::vector<std::string> &arguments, const BuildTarget &target,
                                 bool link) {
    arguments.push_back("--target=" + target.selection.triple);
    if (target.sysroot.has_value()) {
        arguments.push_back("--sysroot=" + target.sysroot->string());
    }
    if (link && target.cross) {
        arguments.push_back("-fuse-ld=lld");
    }
    if (target.selection.coff) {
        // Clang's incremental linking mode stamps COFF objects with the current time.
        arguments.push_back("-mno-incremental-linker-compatible");
    }
    const llvm::Triple triple(target.selection.triple);
    if (target.platform == TargetPlatform::Freestanding && triple.isAArch64() &&
        triple.isOSLinux()) {
        // The freestanding archive cannot depend on compiler-rt's outlined atomics.
        arguments.push_back("-mno-outline-atomics");
    }
    if (target.selection.cpuSelected) {
        arguments.insert(arguments.end(),
                         {"-Xclang", "-target-cpu", "-Xclang", target.selection.cpu});
    }
    for (const auto &feature : target.selection.features) {
        arguments.insert(arguments.end(), {"-Xclang", "-target-feature", "-Xclang", feature});
    }
}

// Every freestanding C compilation uses this option set.
std::vector<std::string> freestandingCompilerArguments(
    const std::string &compiler, const BuildTarget &target, bool positionIndependent,
    const std::filesystem::path &source, const std::filesystem::path &output,
    const std::filesystem::path &generatedInclude) {
    const auto runtimeInclude = runtimeIncludeDirectory();
    std::vector<std::string> arguments{compiler};
    appendTargetCompilerOptions(arguments, target, false);
    arguments.insert(arguments.end(), {"-std=c11", "-ffreestanding", "-nostdlibinc",
                                       "-fno-stack-protector", "-O2",
                                       "-Wall", "-Wextra", "-Wpedantic", "-Werror",
                                       "-ffunction-sections", "-fdata-sections",
                                       "-DFOUNDATION_FREESTANDING=1",
                                       // The archive is static, so library.h must not import.
                                       "-DFOUNDATION_LIBRARY_STATIC=1"});
    appendSourcePathMap(arguments, "Clang", runtimeInclude.parent_path().parent_path(),
                        "foundation-sdk");
    appendSourcePathMap(arguments, "Clang", source.parent_path(), "source");
    if (positionIndependent) {
        arguments.push_back("-fPIC");
    }
    arguments.insert(arguments.end(), {"-I", runtimeInclude.string(), "-I",
                                       generatedInclude.string(), "-c", source.string(), "-o",
                                       output.string()});
    return arguments;
}

// Compiles one hosted C source to an object for the target.
std::vector<std::string> hostedTargetObjectArguments(
    const std::string &compiler, const BuildTarget &target, bool positionIndependent,
    const std::filesystem::path &source, const std::filesystem::path &output,
    const std::filesystem::path &generatedInclude) {
    const auto runtimeInclude = runtimeIncludeDirectory();
    std::vector<std::string> arguments{compiler};
    appendTargetCompilerOptions(arguments, target, false);
    arguments.insert(arguments.end(),
                     {"-std=c11", "-O2", "-Wall", "-Wextra", "-Wpedantic", "-Werror"});
    if (positionIndependent) {
        arguments.push_back("-fPIC");
    }
    arguments.insert(arguments.end(), {"-I", runtimeInclude.string(), "-I",
                                       generatedInclude.string(), "-c", source.string(), "-o",
                                       output.string()});
    appendSourcePathMap(arguments, "Clang", runtimeInclude.parent_path().parent_path(),
                        "foundation-sdk");
    appendSourcePathMap(arguments, "Clang", source.parent_path(), "source");
    return arguments;
}

std::vector<std::string> targetObjectArguments(const std::string &compiler,
                                               const BuildTarget &target,
                                               bool positionIndependent,
                                               const std::filesystem::path &source,
                                               const std::filesystem::path &output,
                                               const std::filesystem::path &generatedInclude) {
    if (target.platform == TargetPlatform::Freestanding) {
        return freestandingCompilerArguments(compiler, target, positionIndependent, source, output,
                                             generatedInclude);
    }
    return hostedTargetObjectArguments(compiler, target, positionIndependent, source, output,
                                       generatedInclude);
}

// Names the C runtime objects a cross link takes from the sysroot.
std::vector<std::string> sysrootRuntimeObjects(const BuildTarget &target) {
    const llvm::Triple triple(target.selection.triple);
    if (target.platform == TargetPlatform::Linux) {
        return {"crt1.o", "crti.o"};
    }
    if (target.platform == TargetPlatform::FreeBSD) {
        return {"crt1.o"};
    }
    if (target.platform == TargetPlatform::Windows && triple.isWindowsGNUEnvironment()) {
        return {"crt2.o"};
    }
    if (target.platform == TargetPlatform::MacOS) {
        return {"libSystem.tbd"};
    }
    return {};
}

// Requires a cross build of a hosted target to name a sysroot that holds the C runtime objects.
// Reports FDN8010.
bool sysrootProvidesRuntime(const std::string &compiler, const BuildTarget &target,
                            Diagnostics &diagnostics) {
    if (!target.cross || target.platform == TargetPlatform::Freestanding) {
        return true;
    }
    if (!target.sysroot.has_value()) {
        diagnostics.error("FDN8010",
                          "cross build for " + target.selection.triple +
                              " requires --sysroot <directory> holding the target C library",
                          {});
        return false;
    }
    std::error_code error;
    if (!std::filesystem::is_directory(*target.sysroot, error)) {
        diagnostics.error("FDN8010",
                          "sysroot directory " + target.sysroot->string() + " does not exist",
                          {});
        return false;
    }
    for (const auto &object : sysrootRuntimeObjects(target)) {
        std::vector<std::string> arguments{compiler};
        appendTargetCompilerOptions(arguments, target, false);
        arguments.push_back("-print-file-name=" + object);
        std::string found;
        const auto status = runProcess(arguments, ProcessOutput::Capture, &found);
        while (!found.empty() && (found.back() == '\n' || found.back() == '\r')) {
            found.pop_back();
        }
        error.clear();
        if (status != 0 || found == object ||
            !std::filesystem::is_regular_file(std::filesystem::path(found), error)) {
            diagnostics.error("FDN8010",
                              "sysroot " + target.sysroot->string() + " lacks " + object +
                                  " for " + target.selection.triple,
                              {});
            return false;
        }
    }
    return true;
}

// Identifies the target C compiler as Clang, then compiles a probe with the complete option set.
// Reports FDN8008 when either step fails and FDN8010 when a cross build lacks its sysroot.
std::optional<std::string> selectTargetCompiler(const BuildTarget &target,
                                                bool positionIndependent,
                                                const std::filesystem::path &directory,
                                                Diagnostics &diagnostics) {
    const auto compiler =
        target.cCompiler.has_value() ? target.cCompiler->string() : toolchainClang();
    std::string version;
    const auto versionStatus = runProcess({compiler, "--version"}, ProcessOutput::Capture,
                                          &version);
    static const std::regex clangVersion("clang version ([0-9]+(\\.[0-9]+)*)");
    if (versionStatus != 0 ||
        !std::regex_search(version.substr(0, version.find('\n')), clangVersion)) {
        diagnostics.error("FDN8008",
                          "C compiler " + compiler +
                              " failed Clang identification: --version did not report a clang "
                              "version",
                          {});
        return std::nullopt;
    }
    if (!sysrootProvidesRuntime(compiler, target, diagnostics)) {
        return std::nullopt;
    }
    // -Wpedantic rejects an empty translation unit, so the probe declares one type.
    const auto probe = directory / "probe.c";
    if (!writeFile(probe, "typedef int foundation_target_probe;\n") ||
        runProcess(targetObjectArguments(compiler, target, positionIndependent, probe,
                                         directory / "probe.o", directory),
                   ProcessOutput::StdoutToStderrOnFailure) != 0) {
        diagnostics.error("FDN8008",
                          "C compiler " + compiler + " failed the " +
                              (target.platform == TargetPlatform::Freestanding ? "freestanding"
                                                                               : "target") +
                              " probe for " + target.selection.triple,
                          {});
        return std::nullopt;
    }
    return compiler;
}

void appendPlatformLinkArguments(std::vector<std::string> &arguments, TargetPlatform platform) {
    if (platform == TargetPlatform::Windows) {
        return;
    }
    arguments.push_back("-pthread");
    if (platform == TargetPlatform::MacOS) {
        arguments.insert(arguments.end(), {"-Wl,-no_uuid", "-Wl,-no_adhoc_codesign", "-Wl,-S",
                                           "-framework", "ApplicationServices"});
        return;
    }
    if (platform != TargetPlatform::FreeBSD) {
        arguments.push_back("-ldl");
    }
    if (platform == TargetPlatform::Linux || platform == TargetPlatform::FreeBSD) {
        arguments.push_back("-lutil");
    }
}

void appendWindowsSystemLibraries(std::vector<std::string> &arguments, TargetPlatform platform) {
    if (platform == TargetPlatform::Windows) {
        arguments.insert(arguments.end(),
                         {"-lbcrypt", "-lgdi32", "-liphlpapi", "-luser32", "-lws2_32"});
    }
}

constexpr const char *generatedRuntimeSanitizer() {
#if defined(FOUNDATION_GENERATED_ADDRESS_UNDEFINED_SANITIZER)
    return "-fsanitize=address,undefined";
#elif defined(FOUNDATION_GENERATED_THREAD_SANITIZER)
    return "-fsanitize=thread";
#else
    return nullptr;
#endif
}

std::vector<std::string> compilerArguments(const BuildTarget &target, const std::string &compiler,
                                           const std::filesystem::path &generated,
                                           const std::filesystem::path &output,
                                           const std::filesystem::path &nativeInclude,
                                           const std::vector<std::filesystem::path> &nativeInputs,
                                           const std::vector<std::string> &nativeLinks,
                                           bool verifyAllocations = false) {
    const auto runtimeInclude =
        sdkAsset("runtime/include", std::filesystem::path{FOUNDATION_RUNTIME_INCLUDE});
    const std::vector<std::filesystem::path> runtimeSources{
        sdkAsset("runtime/src/core.c", std::filesystem::path{FOUNDATION_RUNTIME_CORE_SOURCE}),
        sdkAsset("runtime/src/runtime.c", std::filesystem::path{FOUNDATION_RUNTIME_SOURCE}),
        sdkAsset("runtime/src/fs_host.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_FS_HOST_SOURCE}),
        sdkAsset("runtime/src/process.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_PROCESS_SOURCE}),
        sdkAsset("runtime/src/process_stream_posix.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_PROCESS_STREAM_POSIX_SOURCE}),
        sdkAsset("runtime/src/process_stream_windows.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_PROCESS_STREAM_WINDOWS_SOURCE}),
        sdkAsset("runtime/src/pty_posix.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_PTY_POSIX_SOURCE}),
        sdkAsset("runtime/src/pty_windows.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_PTY_WINDOWS_SOURCE}),
        sdkAsset("runtime/src/terminal.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_TERMINAL_SOURCE}),
        sdkAsset("runtime/src/desktop.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_DESKTOP_SOURCE}),
        sdkAsset("runtime/src/crypto.c", std::filesystem::path{FOUNDATION_RUNTIME_CRYPTO_SOURCE}),
        sdkAsset("runtime/src/parse.c", std::filesystem::path{FOUNDATION_RUNTIME_PARSE_SOURCE}),
        sdkAsset("runtime/src/task.c", std::filesystem::path{FOUNDATION_RUNTIME_TASK_SOURCE}),
        sdkAsset("runtime/src/cancellation.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_CANCELLATION_SOURCE}),
        sdkAsset("runtime/src/channel.c", std::filesystem::path{FOUNDATION_RUNTIME_CHANNEL_SOURCE}),
        sdkAsset("runtime/src/blocking.c", std::filesystem::path{FOUNDATION_RUNTIME_BLOCKING_SOURCE}),
        sdkAsset("runtime/src/pool.c", std::filesystem::path{FOUNDATION_RUNTIME_POOL_SOURCE}),
        sdkAsset("runtime/src/reactor.c", std::filesystem::path{FOUNDATION_RUNTIME_REACTOR_SOURCE}),
        sdkAsset("runtime/src/watch.c", std::filesystem::path{FOUNDATION_RUNTIME_WATCH_SOURCE}),
        sdkAsset("runtime/src/resiliency.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_RESILIENCY_SOURCE}),
        sdkAsset("runtime/src/net.c", std::filesystem::path{FOUNDATION_RUNTIME_NET_SOURCE}),
        sdkAsset("runtime/src/plugin.c", std::filesystem::path{FOUNDATION_RUNTIME_PLUGIN_SOURCE}),
        sdkAsset("runtime/src/plugin_sandbox.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_PLUGIN_SANDBOX_SOURCE}),
    };
    std::vector<std::string> arguments{compiler};
    const std::string compilerId = target.toolchain ? "Clang" : FOUNDATION_C_COMPILER_ID;
    if (compilerId == "MSVC") {
        auto objectDirectory = generated.parent_path().string();
        objectDirectory.push_back(std::filesystem::path::preferred_separator);
        arguments.insert(arguments.end(), {"/nologo", "/std:c11",
                                           "/experimental:c11atomics",
                                           "/experimental:deterministic", "/W4", "/WX",
                                           "/Fo:" + objectDirectory,
                                           "/I" + runtimeInclude.string(),
                                           "/I" + nativeInclude.string(),
                                           "/Fe:" + output.string()});
        if (verifyAllocations) {
            arguments.push_back("/DFOUNDATION_VERIFY_ALLOCATIONS=1");
        }
        appendSourcePathMap(arguments, compilerId, runtimeInclude.parent_path().parent_path(),
                            "foundation-sdk");
        appendSourcePathMap(arguments, compilerId, generated.parent_path(), "foundation-build");
        for (std::size_t index = 0; index < nativeInputs.size(); ++index) {
            if (nativeInputs[index].extension() == ".c") {
                appendSourcePathMap(arguments, compilerId, nativeInputs[index].parent_path(),
                                    "native/" + std::to_string(index));
            }
        }
        arguments.push_back(generated.string());
        for (const auto &source : runtimeSources) {
            arguments.push_back(source.string());
        }
        for (const auto &input : nativeInputs) {
            arguments.push_back(input.string());
        }
        for (const auto &link : nativeLinks) {
            arguments.push_back(link + ".lib");
        }
        arguments.push_back("bcrypt.lib");
        arguments.push_back("gdi32.lib");
        arguments.push_back("iphlpapi.lib");
        arguments.push_back("user32.lib");
        arguments.push_back("ws2_32.lib");
        arguments.insert(arguments.end(), {"/link", "/Brepro", "/STACK:16777216"});
        return arguments;
    }

    if (target.toolchain) {
        appendTargetCompilerOptions(arguments, target, true);
    }
    arguments.insert(arguments.end(), {"-std=c11", "-Wall", "-Wextra", "-Wpedantic", "-Werror",
                                       generated.string()});
    appendSourcePathMap(arguments, compilerId, runtimeInclude.parent_path().parent_path(),
                        "foundation-sdk");
    appendSourcePathMap(arguments, compilerId, generated.parent_path(), "foundation-build");
    for (std::size_t index = 0; index < nativeInputs.size(); ++index) {
        if (nativeInputs[index].extension() == ".c") {
            appendSourcePathMap(arguments, compilerId, nativeInputs[index].parent_path(),
                                "native/" + std::to_string(index));
        }
    }
    if (const auto *sanitizer = generatedRuntimeSanitizer()) {
        arguments.push_back(sanitizer);
    }
    for (const auto &source : runtimeSources) {
        arguments.push_back(source.string());
    }
    arguments.insert(arguments.end(), {"-I", runtimeInclude.string(), "-I",
                                       nativeInclude.string()});
    if (verifyAllocations) {
        arguments.push_back("-DFOUNDATION_VERIFY_ALLOCATIONS=1");
    }
    appendPlatformLinkArguments(arguments, target.platform);
    for (const auto &input : nativeInputs) {
        arguments.push_back(input.string());
    }
    for (const auto &link : nativeLinks) {
        arguments.push_back("-l" + link);
    }
    appendWindowsSystemLibraries(arguments, target.platform);
    arguments.insert(arguments.end(), {"-o", output.string()});
    return arguments;
}

std::vector<std::filesystem::path> runtimeSourceFiles() {
    return {
        sdkAsset("runtime/src/core.c", std::filesystem::path{FOUNDATION_RUNTIME_CORE_SOURCE}),
        sdkAsset("runtime/src/runtime.c", std::filesystem::path{FOUNDATION_RUNTIME_SOURCE}),
        sdkAsset("runtime/src/fs_host.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_FS_HOST_SOURCE}),
        sdkAsset("runtime/src/process.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_PROCESS_SOURCE}),
        sdkAsset("runtime/src/process_stream_posix.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_PROCESS_STREAM_POSIX_SOURCE}),
        sdkAsset("runtime/src/process_stream_windows.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_PROCESS_STREAM_WINDOWS_SOURCE}),
        sdkAsset("runtime/src/pty_posix.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_PTY_POSIX_SOURCE}),
        sdkAsset("runtime/src/pty_windows.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_PTY_WINDOWS_SOURCE}),
        sdkAsset("runtime/src/terminal.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_TERMINAL_SOURCE}),
        sdkAsset("runtime/src/desktop.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_DESKTOP_SOURCE}),
        sdkAsset("runtime/src/crypto.c", std::filesystem::path{FOUNDATION_RUNTIME_CRYPTO_SOURCE}),
        sdkAsset("runtime/src/parse.c", std::filesystem::path{FOUNDATION_RUNTIME_PARSE_SOURCE}),
        sdkAsset("runtime/src/task.c", std::filesystem::path{FOUNDATION_RUNTIME_TASK_SOURCE}),
        sdkAsset("runtime/src/cancellation.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_CANCELLATION_SOURCE}),
        sdkAsset("runtime/src/channel.c", std::filesystem::path{FOUNDATION_RUNTIME_CHANNEL_SOURCE}),
        sdkAsset("runtime/src/blocking.c", std::filesystem::path{FOUNDATION_RUNTIME_BLOCKING_SOURCE}),
        sdkAsset("runtime/src/pool.c", std::filesystem::path{FOUNDATION_RUNTIME_POOL_SOURCE}),
        sdkAsset("runtime/src/reactor.c", std::filesystem::path{FOUNDATION_RUNTIME_REACTOR_SOURCE}),
        sdkAsset("runtime/src/watch.c", std::filesystem::path{FOUNDATION_RUNTIME_WATCH_SOURCE}),
        sdkAsset("runtime/src/resiliency.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_RESILIENCY_SOURCE}),
        sdkAsset("runtime/src/net.c", std::filesystem::path{FOUNDATION_RUNTIME_NET_SOURCE}),
        sdkAsset("runtime/src/plugin.c", std::filesystem::path{FOUNDATION_RUNTIME_PLUGIN_SOURCE}),
        sdkAsset("runtime/src/plugin_sandbox.c",
                 std::filesystem::path{FOUNDATION_RUNTIME_PLUGIN_SANDBOX_SOURCE}),
    };
}

// Links the program bitcode with the runtime through LLVM link-time optimization, so the runtime's
// checked operations, strings, and allocation inline into the program. The SDK's Clang drives the
// link with lld and hands both bitcode modules to it unchanged; it compiles C only for the native
// inputs a package declares. Without runtime
// bitcode for the triple, the runtime sources join the same link. Reports FDN8014 when that
// fallback has no working Clang.
std::optional<std::vector<std::string>> llvmLinkArguments(
    const std::filesystem::path &program, const std::filesystem::path &output,
    const std::filesystem::path &nativeInclude,
    const std::vector<std::filesystem::path> &nativeInputs,
    const std::vector<std::string> &nativeLinks, bool verifyAllocations,
    Diagnostics &diagnostics) {
    const auto clang = sdkClang();
    const auto triple = defaultLlvmTargetTriple();
    const auto *sanitizer = generatedRuntimeSanitizer();
    const auto bitcode = sanitizer == nullptr ? runtimeBitcode(triple) : std::nullopt;
    if (!bitcode.has_value() &&
        runProcess({clang, "-dumpversion"}, ProcessOutput::Capture) != 0) {
        diagnostics.error("FDN8014",
                          "no runtime bitcode for " + triple + " and no Clang to build it: " +
                              clang,
                          {});
        return std::nullopt;
    }
    const auto runtimeInclude = runtimeIncludeDirectory();
    std::vector<std::string> arguments{clang,         "-flto=full", "-O2",
                                       "-fuse-ld=lld", "-std=c11",   "-Wall",
                                       "-Wextra",      "-Wpedantic", "-Werror",
                                       "-Wno-override-module",
                                       "-Wno-unused-command-line-argument"};
#if defined(__APPLE__)
    arguments.insert(arguments.end(), {"-Xclang", "-triple", "-Xclang", triple});
#endif
    if (sanitizer != nullptr) {
        arguments.push_back(sanitizer);
    }
    appendSourcePathMap(arguments, "Clang", runtimeInclude.parent_path().parent_path(),
                        "foundation-sdk");
    appendSourcePathMap(arguments, "Clang", program.parent_path(), "foundation-build");
    for (std::size_t index = 0; index < nativeInputs.size(); ++index) {
        if (nativeInputs[index].extension() == ".c") {
            appendSourcePathMap(arguments, "Clang", nativeInputs[index].parent_path(),
                                "native/" + std::to_string(index));
        }
    }
    if (verifyAllocations) {
        arguments.push_back("-DFOUNDATION_VERIFY_ALLOCATIONS=1");
    }
    arguments.insert(arguments.end(), {"-Xlinker", program.string()});
    if (bitcode.has_value()) {
        arguments.insert(arguments.end(), {"-Xlinker", bitcode->string()});
    } else {
        for (const auto &source : runtimeSourceFiles()) {
            arguments.push_back(source.string());
        }
    }
    arguments.insert(arguments.end(), {"-I", runtimeInclude.string(), "-I",
                                       nativeInclude.string()});
    for (const auto &input : nativeInputs) {
        arguments.push_back(input.string());
    }
#ifdef _WIN32
    arguments.push_back("-Wl,/STACK:16777216");
#else
    arguments.push_back("-pthread");
#if defined(__APPLE__)
    arguments.insert(arguments.end(), {"-Wl,-no_uuid", "-Wl,-no_adhoc_codesign", "-Wl,-S",
                                       "-framework", "ApplicationServices"});
#else
    arguments.push_back("-ldl");
#if defined(__linux__)
    arguments.push_back("-lutil");
#endif
#endif
#endif
    for (const auto &link : nativeLinks) {
        arguments.push_back("-l" + link);
    }
#ifdef _WIN32
    arguments.insert(arguments.end(),
                     {"-lbcrypt", "-lgdi32", "-liphlpapi", "-luser32", "-lws2_32"});
#endif
    arguments.insert(arguments.end(), {"-o", output.string()});
    return arguments;
}

// Explains an empty native library. Only functions of the manifest's package
// are exported, so sources that declare another package export nothing.
std::string missingExportsMessage(const std::vector<DiagnosticSource> &sources,
                                  const PackageManifest &manifest) {
    if (!sources.empty() && !sources.front().packageName.empty() &&
        sources.front().packageName != manifest.name) {
        return "native library exports no C ABI functions: the sources declare package " +
               sources.front().packageName + " but the manifest names package " +
               manifest.name;
    }
    return "native library exports no C ABI functions";
}

// Reports whether the C compiler reaches thread-local storage through TLS descriptors when asked.
// Position-independent code otherwise calls __tls_get_addr on every access to the runtime's frame
// chain. Only x86-64 Linux needs asking: other targets use descriptors already or have no such
// option. The probe's diagnostics are discarded because a refusal only keeps the default.
bool compilerSupportsTlsDescriptors(const std::filesystem::path &directory) {
#if defined(__linux__) && defined(__x86_64__)
    const std::string compilerId = FOUNDATION_C_COMPILER_ID;
    if (compilerId == "MSVC") {
        return false;
    }
    const auto probe = directory / "tls-probe.c";
    if (!writeFile(probe, "typedef int foundation_tls_probe;\n")) {
        return false;
    }
    return runProcess({"/bin/sh", "-c",
                       "exec \"$0\" -fPIC -mtls-dialect=gnu2 -c \"$1\" -o \"$2\" 2>/dev/null",
                       FOUNDATION_C_COMPILER, probe.string(), (directory / "tls-probe.o").string()},
                      ProcessOutput::StdoutToStderrOnFailure) == 0;
#else
    static_cast<void>(directory);
    return false;
#endif
}

bool compileLibraryObject(const BuildTarget &target, const std::string &compiler,
                          const std::filesystem::path &source,
                          const std::filesystem::path &output,
                          const std::filesystem::path &generatedInclude,
                          bool positionIndependent, bool tlsDescriptors) {
    if (target.toolchain) {
        return runProcess(hostedTargetObjectArguments(compiler, target, positionIndependent,
                                                      source, output, generatedInclude),
                          ProcessOutput::StdoutToStderrOnFailure) == 0;
    }
    const auto runtimeInclude = runtimeIncludeDirectory();
    const std::string compilerId = FOUNDATION_C_COMPILER_ID;
    std::vector<std::string> arguments{FOUNDATION_C_COMPILER};
    if (compilerId == "MSVC") {
        arguments.insert(arguments.end(), {"/nologo", "/std:c11",
                                           "/experimental:c11atomics",
                                           "/experimental:deterministic", "/O2", "/W4", "/WX",
                                           "/c", source.string(), "/I" + runtimeInclude.string(),
                                           "/I" + generatedInclude.string(),
                                           "/Fo:" + output.string()});
        appendSourcePathMap(arguments, compilerId, runtimeInclude.parent_path().parent_path(),
                            "foundation-sdk");
        appendSourcePathMap(arguments, compilerId, source.parent_path(), "source");
    } else {
        arguments.insert(arguments.end(), {"-std=c11", "-O2", "-Wall", "-Wextra",
                                           "-Wpedantic", "-Werror"});
        if (positionIndependent) {
            arguments.push_back("-fPIC");
        }
        if (tlsDescriptors) {
            arguments.push_back("-mtls-dialect=gnu2");
        }
        arguments.insert(arguments.end(), {"-I", runtimeInclude.string(), "-I",
                                           generatedInclude.string(), "-c", source.string(),
                                           "-o", output.string()});
        appendSourcePathMap(arguments, compilerId, runtimeInclude.parent_path().parent_path(),
                            "foundation-sdk");
        appendSourcePathMap(arguments, compilerId, source.parent_path(), "source");
    }
    return runProcess(arguments, ProcessOutput::StdoutToStderrOnFailure) == 0;
}

bool msvcLibraryNames(const BuildTarget &target) {
    if (!target.toolchain) {
#if defined(_WIN32) && defined(_MSC_VER)
        return true;
#else
        return false;
#endif
    }
    return target.platform == TargetPlatform::Windows &&
           llvm::Triple(target.selection.triple).isWindowsMSVCEnvironment();
}

std::string sharedLibraryFilename(TargetPlatform platform, std::string_view name,
                                  unsigned int soVersion) {
    if (platform == TargetPlatform::Windows) {
        return std::string(name) + ".dll";
    }
    if (platform == TargetPlatform::MacOS) {
        return "lib" + std::string(name) +
               (soVersion == 0 ? std::string{} : "." + std::to_string(soVersion)) + ".dylib";
    }
    return "lib" + std::string(name) + ".so" +
           (soVersion == 0 ? std::string{} : "." + std::to_string(soVersion));
}

std::string sharedLibraryLinkFilename(TargetPlatform platform, std::string_view name) {
    if (platform == TargetPlatform::Windows) {
        return std::string(name) + ".dll";
    }
    if (platform == TargetPlatform::MacOS) {
        return "lib" + std::string(name) + ".dylib";
    }
    return "lib" + std::string(name) + ".so";
}

std::string staticLibraryFilename(const BuildTarget &target, std::string_view name) {
    if (msvcLibraryNames(target)) {
        return std::string(name) + ".lib";
    }
    return "lib" + std::string(name) + ".a";
}

std::string renderElfVersionScript(const PackageInterface &packageInterface) {
    std::ostringstream output;
    output << "FOUNDATION_" << packageInterface.abiMajor << " {\n    global:\n";
    for (const auto &function : packageInterface.exports) {
        output << "        " << function.cSymbol << ";\n";
    }
    for (const auto &symbol : packageInterface.data) {
        output << "        " << symbol.cSymbol << ";\n";
    }
    output << "        fdn_alloc;\n"
              "        fdn_dealloc;\n"
              "        fdn_string_drop;\n"
              "        fdn_panic;\n"
              "        fdn_panic_cstr;\n"
              "    local:\n"
              "        *;\n"
              "};\n";
    return output.str();
}

std::string renderExportList(const PackageInterface &packageInterface, bool leadingUnderscore) {
    std::ostringstream output;
    const auto prefix = leadingUnderscore ? "_" : "";
    for (const auto &function : packageInterface.exports) {
        output << prefix << function.cSymbol << '\n';
    }
    for (const auto &symbol : packageInterface.data) {
        output << prefix << symbol.cSymbol << '\n';
    }
    output << prefix << "fdn_alloc\n"
           << prefix << "fdn_dealloc\n"
           << prefix << "fdn_string_drop\n"
           << prefix << "fdn_panic\n"
           << prefix << "fdn_panic_cstr\n";
    return output.str();
}

std::string renderWindowsDefinition(const PackageInterface &packageInterface) {
    std::ostringstream output;
    output << "LIBRARY " << packageInterface.library << "\nEXPORTS\n";
    for (const auto &function : packageInterface.exports) {
        output << "    " << function.cSymbol << '\n';
    }
    for (const auto &symbol : packageInterface.data) {
        output << "    " << symbol.cSymbol << " DATA\n";
    }
    output << "    fdn_alloc\n"
              "    fdn_dealloc\n"
              "    fdn_string_drop\n"
              "    fdn_panic\n"
              "    fdn_panic_cstr\n";
    return output.str();
}

// Names the export control file of a shared library and renders it: a version script for ELF,
// an exported symbols list for Mach-O, and a module definition for PE.
std::pair<std::string, std::string> sharedLibraryControl(TargetPlatform platform,
                                                         const PackageInterface &packageInterface) {
    if (platform == TargetPlatform::Windows) {
        return {"exports.def", renderWindowsDefinition(packageInterface)};
    }
    if (platform == TargetPlatform::MacOS) {
        return {"exports.list", renderExportList(packageInterface, true)};
    }
    return {"exports.map", renderElfVersionScript(packageInterface)};
}

bool archiveLibrary(const BuildTarget &target, const std::filesystem::path &output,
                    const std::vector<std::filesystem::path> &objects) {
    if (target.toolchain) {
        std::vector<ArchiveMember> members;
        for (const auto &object : objects) {
            members.push_back({object.filename().string(), object});
        }
        Diagnostics diagnostics;
        if (!writeDeterministicArchive(output, members, target.selection.triple, diagnostics)) {
            std::cerr << renderDiagnostics(output.string(), {}, diagnostics);
            return false;
        }
        return true;
    }
    std::vector<std::string> arguments;
    const std::string compilerId = FOUNDATION_C_COMPILER_ID;
    if (compilerId == "MSVC") {
        arguments = {FOUNDATION_ARCHIVER, "/NOLOGO", "/Brepro", "/OUT:" + output.string()};
    } else {
        arguments = {FOUNDATION_ARCHIVER, "rcs", output.string()};
    }
    for (const auto &object : objects) {
        arguments.push_back(object.string());
    }
    return runProcess(arguments, ProcessOutput::StdoutToStderrOnFailure) == 0;
}

bool linkSharedLibrary(const BuildTarget &target, const std::string &compiler,
                       const std::filesystem::path &output,
                       const std::vector<std::filesystem::path> &objects,
                       const PackageInterface &packageInterface,
                       const std::filesystem::path &controlFile,
                       const std::filesystem::path &importLibrary,
                       const std::vector<std::string> &nativeLinks) {
    static_cast<void>(packageInterface);
    static_cast<void>(importLibrary);
    std::vector<std::string> links;
    for (const auto &link : packageInterface.links) {
        if (!link.target.has_value() || targetSelected(*link.target, packageInterface.target)) {
            links.push_back(link.name);
        }
    }
    for (const auto &link : nativeLinks) {
        if (std::find(links.begin(), links.end(), link) == links.end()) {
            links.push_back(link);
        }
    }
    std::vector<std::string> arguments{compiler};
    const std::string compilerId = target.toolchain ? "Clang" : FOUNDATION_C_COMPILER_ID;
    if (compilerId == "MSVC") {
        arguments.insert(arguments.end(), {"/nologo", "/LD", "/Fe:" + output.string()});
        for (const auto &object : objects) {
            arguments.push_back(object.string());
        }
        for (const auto &link : links) {
            arguments.push_back(link + ".lib");
        }
        arguments.insert(arguments.end(), {"bcrypt.lib", "gdi32.lib", "iphlpapi.lib",
                                           "user32.lib", "ws2_32.lib", "/link", "/Brepro",
                                           "/DEF:" + controlFile.string(),
                                           "/IMPLIB:" + importLibrary.string()});
        return runProcess(arguments, ProcessOutput::StdoutToStderrOnFailure) == 0;
    }

    if (target.toolchain) {
        appendTargetCompilerOptions(arguments, target, true);
    }
    arguments.push_back("-shared");
    for (const auto &object : objects) {
        arguments.push_back(object.string());
    }
    if (target.platform == TargetPlatform::Windows) {
        arguments.insert(arguments.end(), {"-Wl,--no-undefined", controlFile.string(),
                                           "-Wl,--out-implib," + importLibrary.string(),
                                           "-lbcrypt", "-lgdi32", "-liphlpapi", "-luser32",
                                           "-lws2_32"});
    } else if (target.platform == TargetPlatform::MacOS) {
        const auto installName =
            "@rpath/" + sharedLibraryFilename(target.platform, packageInterface.library,
                                              packageInterface.soVersion);
        arguments.insert(arguments.end(),
                         {"-Wl,-undefined,error", "-Wl,-install_name," + installName,
                          "-Wl,-exported_symbols_list," + controlFile.string(), "-Wl,-S",
                          "-pthread", "-framework", "ApplicationServices"});
    } else {
        arguments.insert(arguments.end(), {"-Wl,--no-undefined",
                                           "-Wl,-soname," + output.filename().string(),
                                           "-Wl,--version-script," + controlFile.string(),
                                           "-pthread", "-ldl"});
    }
    for (const auto &link : links) {
        arguments.push_back("-l" + link);
    }
    arguments.insert(arguments.end(), {"-o", output.string()});
    return runProcess(arguments, ProcessOutput::StdoutToStderrOnFailure) == 0;
}

struct NativeBuildInputs {
    std::vector<std::filesystem::path> sources;
    std::vector<std::string> links;
};

void appendNativeSource(std::vector<std::filesystem::path> &sources,
                        const std::filesystem::path &source) {
    const auto identity = sourceIdentity(source);
    const auto duplicate = std::any_of(sources.begin(), sources.end(), [&](const auto &entry) {
        return sourceIdentity(entry) == identity;
    });
    if (!duplicate) {
        sources.push_back(source);
    }
}

void appendNativeLink(std::vector<std::string> &links, const std::string &link) {
    if (std::find(links.begin(), links.end(), link) == links.end()) {
        links.push_back(link);
    }
}

std::optional<NativeBuildInputs>
nativeBuildInputs(const std::filesystem::path &source, ProjectMode mode,
                  const std::vector<std::filesystem::path> &explicitSources,
                  const std::vector<std::string> &explicitLinks,
                  TargetPlatform target = hostTargetPlatform()) {
    NativeBuildInputs result;
    const auto manifestPath = discoverPackageManifest(source);
    if (manifestPath.has_value()) {
        const auto &sdk = packageSdkVersion();
        const auto project = loadLockedPackageProject(
            *manifestPath, sdk, target, defaultPackageStore(), mode == ProjectMode::Test);
        if (!project.value.has_value()) {
            for (const auto &error : project.errors) {
                std::cerr << renderPackageError(error);
            }
            return std::nullopt;
        }
        for (const auto &package : project.value->sources) {
            for (const auto &native : package.manifest.nativeSources) {
                if (native.target.has_value() && !targetSelected(*native.target, target)) {
                    continue;
                }
                const auto path = package.packageRoot / native.path;
                std::error_code error;
                const auto status = std::filesystem::symlink_status(path, error);
                if (error || !std::filesystem::is_regular_file(status) ||
                    std::filesystem::is_symlink(status)) {
                    std::cerr << "foundationc: native source is not a regular file: "
                              << path.string() << '\n';
                    return std::nullopt;
                }
                appendNativeSource(result.sources, path);
            }
            for (const auto &link : package.manifest.nativeLinks) {
                if (!link.target.has_value() || targetSelected(*link.target, target)) {
                    appendNativeLink(result.links, link.library);
                }
            }
        }
    }
    for (const auto &native : explicitSources) {
        appendNativeSource(result.sources, native);
    }
    for (const auto &link : explicitLinks) {
        appendNativeLink(result.links, link);
    }
    return result;
}

// Resolves the target and checks it against the lock. Prints the diagnostics of a failure.
std::optional<BuildTarget> commandTarget(const std::filesystem::path &source,
                                         const TargetOptions &options) {
    Diagnostics diagnostics;
    auto target = resolveBuildTarget(options, diagnostics);
    if (target.has_value() && !lockMatchesTarget(source, options, *target, diagnostics)) {
        target.reset();
    }
    if (!target.has_value()) {
        std::cerr << renderDiagnostics(source.string(), {}, diagnostics);
    }
    return target;
}

// Selects the C compiler that compiles the runtime and links: the configured C compiler for the
// host without target options, and the identified target Clang otherwise.
std::optional<std::string> commandCompiler(const std::filesystem::path &source,
                                           const BuildTarget &target, bool positionIndependent,
                                           const std::filesystem::path &directory) {
    if (!target.toolchain) {
        return std::string(FOUNDATION_C_COMPILER);
    }
    Diagnostics diagnostics;
    auto compiler = selectTargetCompiler(target, positionIndependent, directory, diagnostics);
    if (!compiler.has_value()) {
        std::cerr << renderDiagnostics(source.string(), {}, diagnostics);
    }
    return compiler;
}

int buildCompilation(const std::filesystem::path &source, const std::filesystem::path &output,
                     const std::filesystem::path &temporarySource,
                     const std::filesystem::path &temporaryHeader,
                     const std::vector<std::filesystem::path> &nativeInputs,
                     const std::vector<std::string> &nativeLinks,
                     BackendKind backend, const BuildTarget &target) {
    if (target.platform == TargetPlatform::Freestanding) {
        std::cerr << "foundationc: executables cannot target freestanding; use build-library\n";
        return 2;
    }
    const auto native = nativeBuildInputs(source, ProjectMode::Production,
                                          nativeInputs, nativeLinks, target.platform);
    if (!native.has_value()) {
        return 1;
    }
    auto compilation = compile(source, {}, target.platform);
    if (const auto status = report(source, compilation); status != 0) {
        return status;
    }
    if (!prepareParent(output) ||
        !writeFile(temporaryHeader, compilation.generatedCHeader)) {
        return 1;
    }
    if (backend == BackendKind::Llvm && !target.toolchain) {
        auto options = targetCodegenOptions(target);
        options.sourcePaths = llvmSourcePaths(compilation.sources);
        if (!compilation.fir.has_value() ||
            !emitLlvmBitcode(*compilation.fir, temporarySource, source.generic_string(), options,
                             compilation.diagnostics)) {
            return report(source, compilation);
        }
        const auto link = llvmLinkArguments(temporarySource, output, temporaryHeader.parent_path(),
                                            native->sources, native->links, false,
                                            compilation.diagnostics);
        if (!link.has_value()) {
            return report(source, compilation);
        }
        return runProcess(*link, ProcessOutput::StdoutToStderrOnFailure);
    }
    const auto compiler = commandCompiler(source, target, false, temporaryHeader.parent_path());
    if (!compiler.has_value()) {
        return 1;
    }
    if (backend == BackendKind::Llvm) {
        auto options = targetCodegenOptions(target);
        options.sourcePaths = llvmSourcePaths(compilation.sources);
        if (!compilation.fir.has_value() ||
            !emitLlvmObject(*compilation.fir, temporarySource, source.generic_string(), options,
                            compilation.diagnostics)) {
            return report(source, compilation);
        }
    } else if (!writeFile(temporarySource, compilation.generatedC)) {
        return 1;
    }
    return runProcess(compilerArguments(target, *compiler, temporarySource, output,
                                        temporaryHeader.parent_path(), native->sources,
                                        native->links),
                      ProcessOutput::StdoutToStderrOnFailure);
}

} // namespace

std::vector<std::size_t> rootProjectSourceIds(const std::filesystem::path &path,
                                              const ProjectAnalysis &analysis) {
    return rootProjectSources(path, analysis);
}

namespace {

bool hasAttribute(const FirProgram &program, const std::vector<FirAttributeUse> &attributes,
                  std::string_view name) {
    return std::any_of(attributes.begin(), attributes.end(), [&](const auto &attribute) {
        return attribute.declaration < program.attributeDeclarations.size() &&
               program.attributeDeclarations[attribute.declaration].name == name;
    });
}

bool requiresApplicationHost(const FirProgram &program) {
    if (program.main >= program.functions.size() ||
        program.functions[program.main].name != "main") {
        return false;
    }
    return std::any_of(program.functions.begin(), program.functions.end(),
                       [&](const auto &function) {
                           if (hasAttribute(program, function.attributes,
                                            "foundation.web.Route")) {
                               return true;
                           }
                           if (!function.constructor) {
                               return false;
                           }
                           const auto separator = function.name.rfind('.');
                           if (separator == std::string::npos) {
                               return false;
                           }
                           const auto owner =
                               std::string_view(function.name).substr(0, separator);
                           return std::any_of(program.structs.begin(), program.structs.end(),
                                              [&](const auto &type) {
                                                  return type.service && type.name == owner;
                                              });
                       });
}

bool generatedSourceHasDeclarations(std::string_view source) {
    return source.find("\nmethods ") != std::string_view::npos ||
           source.find("\nstruct FoundationApplication") != std::string_view::npos;
}

bool generatedFoundationSource(std::string_view contents) {
    return contents.find("// foundation:generated package/v1") != std::string_view::npos ||
           contents.find("// foundation:generated application/v1") != std::string_view::npos;
}

std::optional<SourceOverlay> deriveProjectSource(const ProjectAnalysis &analysis,
                                                 Diagnostics &diagnostics) {
    if (analysis.sources.empty() || analysis.sources.front().packageName.empty()) {
        return std::nullopt;
    }
    if (std::any_of(analysis.sources.begin(), analysis.sources.end(), [](const auto &source) {
            return generatedFoundationSource(source.contents);
        })) {
        return std::nullopt;
    }

    auto declarations = analysis.program;
    for (auto &function : declarations.functions) {
        function.hasBody = false;
    }
    Diagnostics declarationDiagnostics;
    const auto semantic = analyze(
        declarations, declarationDiagnostics,
        AnalyzeOptions{.requireMain = false, .retainInvalidModel = true});
    if (!semantic.has_value()) {
        return std::nullopt;
    }

    const auto fir = lower(declarations, *semantic);
    const auto generated = requiresApplicationHost(fir)
                               ? emitApplicationHost(fir, diagnostics)
                               : emitPackageSource(fir, diagnostics,
                                                   analysis.sources.front().packageName);
    if (diagnostics.hasErrors() || !generatedSourceHasDeclarations(generated)) {
        return std::nullopt;
    }

    const auto sourcePath = std::filesystem::path(analysis.sources.front().identity)
                                .parent_path() / ".foundation.generated.fn";
    return SourceOverlay{sourcePath, generated};
}

} // namespace

ProjectAnalysis analyzeProject(const std::filesystem::path &path,
                               const std::vector<SourceOverlay> &overlays,
                               AnalyzeOptions options,
                               ProjectMode mode,
                               TargetPlatform target) {
    ProjectAnalysis analysis;
    auto loaded = loadProject(path, analysis.diagnostics, overlays, mode, target);
    if (!loaded.has_value()) {
        return analysis;
    }
    analysis.sources = std::move(loaded->sources);
    analysis.program = std::move(loaded->program);
    if (analysis.diagnostics.hasErrors()) {
        return analysis;
    }

    const auto generated = deriveProjectSource(analysis, analysis.diagnostics);
    if (analysis.diagnostics.hasErrors()) {
        return analysis;
    }
    if (generated.has_value()) {
        auto completeOverlays = overlays;
        completeOverlays.push_back(*generated);
        loaded = loadProject(path, analysis.diagnostics, completeOverlays, mode, target);
        if (!loaded.has_value()) {
            return analysis;
        }
        analysis.sources = std::move(loaded->sources);
        analysis.program = std::move(loaded->program);
        if (analysis.diagnostics.hasErrors()) {
            return analysis;
        }
    }
    options.target = target;
    analysis.semantic = analyze(analysis.program, analysis.diagnostics, options);
    return analysis;
}

Compilation compile(const std::filesystem::path &path,
                    const std::vector<SourceOverlay> &overlays,
                    TargetPlatform target) {
    Compilation compilation;
    auto analysis = analyzeProject(
        path, overlays,
        AnalyzeOptions{.requireMain = target != TargetPlatform::Freestanding},
        ProjectMode::Production, target);
    compilation.sources = std::move(analysis.sources);
    compilation.diagnostics = std::move(analysis.diagnostics);
    if (!analysis.semantic.has_value()) {
        return compilation;
    }

    auto fir = lower(analysis.program, *analysis.semantic);
    if (target == TargetPlatform::Freestanding) {
        // Freestanding code has no entry point: the root package's C exports are the roots.
        const auto rootPackage =
            compilation.sources.empty() ? std::string{} : compilation.sources.front().packageName;
        compilation.generatedC = emitPackageC(fir, rootPackage, path.generic_string(), true);
        compilation.generatedCHeader = emitCHeader(fir, true);
    } else {
        compilation.generatedC = emitC(fir, path.generic_string());
        compilation.generatedCHeader = emitCHeader(fir);
    }
    compilation.generatedMetadata = emitMetadata(fir);
    compilation.fir = std::move(fir);
    return compilation;
}

int checkFile(const std::filesystem::path &path, TargetPlatform target) {
    const auto compilation = compile(path, {}, target);
    return report(path, compilation);
}

int checkPackage(const std::filesystem::path &path, TargetPlatform target) {
    auto analysis = analyzeProject(path, {}, AnalyzeOptions{.requireMain = false},
                                   ProjectMode::Production, target);
    Compilation compilation;
    compilation.sources = std::move(analysis.sources);
    compilation.diagnostics = std::move(analysis.diagnostics);
    if (analysis.semantic.has_value()) {
        compilation.fir = lower(analysis.program, *analysis.semantic);
    }
    return report(path, compilation);
}

int formatPath(const std::filesystem::path &path, FormatMode mode) {
    const auto sources = formatterSources(path);
    if (!sources.has_value()) {
        return 2;
    }
    if (mode == FormatMode::Stdout && sources->size() != 1) {
        std::cerr << "foundationc: stdout formatting requires one source file\n";
        return 2;
    }
    if (mode == FormatMode::Write) {
        for (const auto &source : *sources) {
            if (!replaceableFile(source)) {
                return 1;
            }
        }
    }

    struct FormattedFile {
        std::filesystem::path path;
        std::string contents;
    };
    std::vector<FormattedFile> changed;
    for (const auto &source : *sources) {
        const auto contents = readSourceFile(source);
        if (!contents.has_value()) {
            return 1;
        }
        auto formatted = formatSource(*contents);
        if (formatted.diagnostics.hasErrors()) {
            std::cerr << renderDiagnostics(source.string(), *contents, formatted.diagnostics);
            return 1;
        }
        if (mode == FormatMode::Stdout) {
            std::cout << formatted.contents;
            if (!std::cout) {
                std::cerr << "foundationc: failed while writing formatted source\n";
                return 1;
            }
        } else if (formatted.contents != *contents) {
            changed.push_back({source, std::move(formatted.contents)});
        }
    }
    if (mode == FormatMode::Check) {
        for (const auto &file : changed) {
            std::cout << file.path.generic_string() << '\n';
        }
        if (!std::cout) {
            std::cerr << "foundationc: failed while writing formatter check output\n";
            return 1;
        }
        return changed.empty() ? 0 : 1;
    }
    if (mode == FormatMode::Write) {
        for (const auto &file : changed) {
            if (!replaceFile(file.path, file.contents)) {
                return 1;
            }
        }
    }
    return 0;
}

int organizeImportsPath(const std::filesystem::path &path, FormatMode mode) {
    const auto sources = formatterSources(path);
    if (!sources.has_value()) {
        return 2;
    }
    if (mode == FormatMode::Stdout && sources->size() != 1) {
        std::cerr << "foundationc: stdout import organization requires one source file\n";
        return 2;
    }
    if (mode == FormatMode::Write) {
        for (const auto &source : *sources) {
            if (!replaceableFile(source)) {
                return 1;
            }
        }
    }

    const auto analysis = analyzeProject(
        path, {}, AnalyzeOptions{.requireMain = false, .retainInvalidModel = true},
        ProjectMode::Test);
    if (analysis.sources.empty()) {
        std::cerr << renderDiagnostics(analysis.sources, analysis.diagnostics);
        return 1;
    }

    struct OrganizedFile {
        std::filesystem::path path;
        std::string contents;
    };
    std::vector<OrganizedFile> changed;
    for (const auto &source : *sources) {
        const auto identity = sourceIdentity(source).generic_string();
        const auto found = std::find_if(
            analysis.sources.begin(), analysis.sources.end(), [&](const DiagnosticSource &input) {
                return input.identity == identity;
            });
        if (found == analysis.sources.end()) {
            std::cerr << "foundationc: source is outside the analyzed project: "
                      << source.generic_string() << '\n';
            return 1;
        }
        const auto sourceId = static_cast<std::size_t>(found - analysis.sources.begin());
        auto organized = organizeImports(analysis, sourceId);
        if (organized.diagnostics.hasErrors()) {
            std::cerr << renderDiagnostics(analysis.sources, organized.diagnostics);
            return 1;
        }
        if (mode == FormatMode::Stdout) {
            std::cout << organized.contents;
            if (!std::cout) {
                std::cerr << "foundationc: failed while writing organized source\n";
                return 1;
            }
        } else if (organized.contents != found->contents) {
            changed.push_back({source, std::move(organized.contents)});
        }
    }
    if (mode == FormatMode::Check) {
        for (const auto &file : changed) {
            std::cout << file.path.generic_string() << '\n';
        }
        if (!std::cout) {
            std::cerr << "foundationc: failed while writing import check output\n";
            return 1;
        }
        return changed.empty() ? 0 : 1;
    }
    if (mode == FormatMode::Write) {
        for (const auto &file : changed) {
            if (!replaceFile(file.path, file.contents)) {
                return 1;
            }
        }
    }
    return 0;
}

int emitCFile(const std::filesystem::path &source, const std::filesystem::path &output,
              TargetPlatform target) {
    const auto compilation = compile(source, {}, target);
    if (const auto status = report(source, compilation); status != 0) {
        return status;
    }
    return writeFile(output, compilation.generatedC) ? 0 : 1;
}

int emitCHeaderFile(const std::filesystem::path &source, const std::filesystem::path &output,
                    TargetPlatform target) {
    const auto compilation = compile(source, {}, target);
    if (const auto status = report(source, compilation); status != 0) {
        return status;
    }
    return writeFile(output, compilation.generatedCHeader) ? 0 : 1;
}

int emitLlvmIrFile(const std::filesystem::path &source,
                   const std::filesystem::path &output,
                   const TargetOptions &targetOptions) {
    const auto target = commandTarget(source, targetOptions);
    if (!target.has_value()) {
        return 1;
    }
    auto options = targetCodegenOptions(*target);
    if (target->platform == TargetPlatform::Freestanding) {
        const auto manifestPath = discoverPackageManifest(source);
        if (!manifestPath.has_value()) {
            std::cerr << "foundationc: a freestanding emit-llvm requires a package project\n";
            return 2;
        }
        const auto manifest = readPackageManifest(*manifestPath);
        if (!manifest.value.has_value()) {
            for (const auto &error : manifest.errors) {
                std::cerr << renderPackageError(error);
            }
            return 1;
        }
        auto analysis = analyzeProject(source, {}, AnalyzeOptions{.requireMain = false},
                                       ProjectMode::Production, TargetPlatform::Freestanding);
        Compilation result;
        result.sources = analysis.sources;
        result.diagnostics = analysis.diagnostics;
        if (const auto status = report(source, result); status != 0) {
            return status;
        }
        if (!analysis.semantic.has_value()) {
            return 1;
        }
        const auto fir = lower(analysis.program, *analysis.semantic);
        options.sourcePaths = llvmReproducibleSourcePaths(analysis.sources);
        options.libraryPackage = manifest.value->name;
        options.positionIndependent = false;
        options.freestanding = true;
        const auto generated = emitLlvmIr(fir, manifestPath->filename().generic_string(),
                                          options, result.diagnostics);
        if (!generated.has_value()) {
            return report(source, result);
        }
        return writeFile(output, *generated) ? 0 : 1;
    }
    auto compilation = compile(source, {}, target->platform);
    if (const auto status = report(source, compilation); status != 0) {
        return status;
    }
    if (!compilation.fir.has_value()) {
        return 1;
    }
    options.sourcePaths = llvmSourcePaths(compilation.sources);
    const auto generated = emitLlvmIr(*compilation.fir, source.generic_string(), options,
                                      compilation.diagnostics);
    if (!generated.has_value()) {
        return report(source, compilation);
    }
    return writeFile(output, *generated) ? 0 : 1;
}

int emitMetadataFile(const std::filesystem::path &source, const std::filesystem::path &output,
                     TargetPlatform target) {
    const auto compilation = compile(source, {}, target);
    if (const auto status = report(source, compilation); status != 0) {
        return status;
    }
    return writeFile(output, compilation.generatedMetadata) ? 0 : 1;
}

int emitPackageInterfaceFile(const std::filesystem::path &source,
                             const std::filesystem::path &output,
                             const TargetOptions &targetOptions) {
    const auto manifestPath = discoverPackageManifest(source);
    if (!manifestPath.has_value()) {
        std::cerr << "foundationc: emit-pii requires a package project\n";
        return 2;
    }
    const auto manifest = readPackageManifest(*manifestPath);
    if (!manifest.value.has_value()) {
        for (const auto &error : manifest.errors)
            std::cerr << renderPackageError(error);
        return 1;
    }
    if (!manifest.value->nativeLibrary) {
        std::cerr << "foundationc: emit-pii requires native_library c\n";
        return 2;
    }
    const auto lock = readPackageLock(manifestPath->parent_path() / "foundation.lock");
    if (!lock.value.has_value()) {
        for (const auto &error : lock.errors)
            std::cerr << renderPackageError(error);
        return 1;
    }

    const auto freestandingLock = lock.value->target == TargetPlatform::Freestanding;
    if (freestandingLock && !targetOptions.triple.has_value()) {
        std::cerr << "foundationc: emit-pii requires --triple for a freestanding lock\n";
        return 2;
    }
    const auto target = commandTarget(source, targetOptions);
    if (!target.has_value()) {
        return 1;
    }
    std::optional<LlvmTargetSelection> selection;
    if (freestandingLock) {
        selection = target->selection;
    }

    auto analysis = analyzeProject(
        source, {}, AnalyzeOptions{.requireMain = false}, ProjectMode::Production,
        freestandingLock ? TargetPlatform::Freestanding : target->platform);
    std::optional<PackageInterface> packageInterface;
    if (analysis.semantic.has_value()) {
        const auto fir = lower(analysis.program, *analysis.semantic);
        packageInterface = buildPackageInterface(fir, *manifest.value, *lock.value,
                                                 analysis.diagnostics);
        if (packageInterface.has_value() && packageInterface->exports.empty() &&
            packageInterface->data.empty()) {
            analysis.diagnostics.error("FDN2122",
                                       missingExportsMessage(analysis.sources, *manifest.value),
                                       {0, 0, 1, 1});
            packageInterface.reset();
        }
        if (packageInterface.has_value() && selection.has_value()) {
            packageInterface->abiMinor = std::max(packageInterface->abiMinor, 4U);
            packageInterface->freestanding = freestandingInterface(
                fir, manifest.value->name, selection->triple, selection->cpu,
                selection->features);
        }
    }
    Compilation result;
    result.sources = std::move(analysis.sources);
    result.diagnostics = std::move(analysis.diagnostics);
    if (const auto status = report(source, result); status != 0)
        return status;
    return packageInterface.has_value() &&
                   writeFile(output, renderPackageInterfaceJson(std::move(*packageInterface)))
               ? 0
               : 1;
}

int emitStateMachineDiagramFile(const std::filesystem::path &source,
                                const std::filesystem::path &output,
                                const std::optional<std::string> &machine,
                                StateMachineDiagramFormat format) {
    auto analysis = analyzeProject(source, {}, AnalyzeOptions{.requireMain = false});
    if (!analysis.semantic.has_value()) {
        Compilation result;
        result.sources = std::move(analysis.sources);
        result.diagnostics = std::move(analysis.diagnostics);
        return report(source, result);
    }
    const auto fir = lower(analysis.program, *analysis.semantic);
    const auto generated = emitStateMachineDiagram(fir, analysis.diagnostics, machine, format);
    Compilation result;
    result.sources = std::move(analysis.sources);
    result.diagnostics = std::move(analysis.diagnostics);
    if (const auto status = report(source, result); status != 0) {
        return status;
    }
    return writeFile(output, generated) ? 0 : 1;
}

int emitDocumentationFile(const std::filesystem::path &source,
                          const std::filesystem::path &output,
                          TargetPlatform target) {
    if (output.extension() != ".md") {
        std::cerr << "foundationc: documentation output must use the .md extension\n";
        return 2;
    }
    auto analysis = analyzeProject(source, {}, AnalyzeOptions{.requireMain = false},
                                   ProjectMode::Production, target);
    Compilation result;
    result.sources = analysis.sources;
    result.diagnostics = analysis.diagnostics;
    if (const auto status = report(source, result); status != 0) {
        return status;
    }
    return writeFile(output, emitDocumentation(analysis, rootProjectSourceIds(source, analysis)))
               ? 0
               : 1;
}

int lintFile(const std::filesystem::path &source,
             std::optional<CodeStandardProfile> profile,
             const std::vector<CodeStandardRuleSetting> &settings) {
    auto analysis = analyzeProject(source, {}, AnalyzeOptions{.requireMain = false},
                                   ProjectMode::Test);
    Compilation result;
    result.sources = analysis.sources;
    result.diagnostics = analysis.diagnostics;
    if (const auto status = report(source, result); status != 0) {
        return status;
    }
    auto selected = profile.value_or(projectCodeStandard(source));
    std::vector<CodeStandardRuleSetting> effectiveSettings;
    if (const auto manifestPath = discoverPackageManifest(source); manifestPath.has_value()) {
        const auto manifest = readPackageManifest(*manifestPath);
        if (manifest.value.has_value()) {
            if (!profile.has_value()) {
                selected = manifest.value->codeStandard;
            }
            effectiveSettings = manifest.value->codeStandardRules;
        }
    }
    effectiveSettings.insert(effectiveSettings.end(), settings.begin(), settings.end());
    auto findings = lintProject(analysis, selected, rootProjectSourceIds(source, analysis),
                                effectiveSettings);
    if (findings.empty()) {
        return 0;
    }
    std::cerr << renderDiagnostics(analysis.sources, findings);
    return 1;
}

int emitApplicationPlanFile(const std::filesystem::path &source,
                            const std::filesystem::path &output) {
    auto analysis = analyzeProject(source);
    if (analysis.semantic.has_value()) {
        const auto fir = lower(analysis.program, *analysis.semantic);
        const auto generated = emitApplicationPlan(fir, analysis.diagnostics);
        Compilation result;
        result.sources = std::move(analysis.sources);
        result.diagnostics = std::move(analysis.diagnostics);
        if (const auto status = report(source, result); status != 0) {
            return status;
        }
        return writeFile(output, generated) ? 0 : 1;
    }
    Compilation result;
    result.sources = std::move(analysis.sources);
    result.diagnostics = std::move(analysis.diagnostics);
    return report(source, result);
}

int emitOpenAPIFile(const std::filesystem::path &source,
                    const std::filesystem::path &output,
                    const std::optional<std::string> &title,
                    const std::optional<std::string> &version) {
    if (output.extension() != ".json") {
        std::cerr << "foundationc: OpenAPI output must use the .json extension\n";
        return 2;
    }
    auto analysis = analyzeProject(source);
    if (analysis.semantic.has_value()) {
        auto documentTitle = title.value_or("");
        auto documentVersion = version.value_or("");
        if (const auto manifestPath = discoverPackageManifest(source);
            manifestPath.has_value()) {
            const auto manifest = readPackageManifest(*manifestPath);
            if (manifest.value.has_value()) {
                if (documentTitle.empty()) {
                    documentTitle = manifest.value->name;
                }
                if (documentVersion.empty()) {
                    documentVersion = manifest.value->version.string();
                }
            }
        }
        if (documentTitle.empty()) {
            documentTitle = "Foundation API";
        }
        if (documentVersion.empty()) {
            documentVersion = "0.0.0";
        }
        const auto fir = lower(analysis.program, *analysis.semantic);
        const auto generated = emitOpenAPI(fir, analysis.diagnostics, documentTitle,
                                           documentVersion);
        Compilation result;
        result.sources = std::move(analysis.sources);
        result.diagnostics = std::move(analysis.diagnostics);
        if (const auto status = report(source, result); status != 0) {
            return status;
        }
        return writeFile(output, generated) ? 0 : 1;
    }
    Compilation result;
    result.sources = std::move(analysis.sources);
    result.diagnostics = std::move(analysis.diagnostics);
    return report(source, result);
}

namespace {

int emitApplicationHostSourceFile(const std::filesystem::path &source,
                                  const std::filesystem::path &output) {
    if (output.extension() != ".fn") {
        std::cerr << "foundationc: generated source output must use the .fn extension\n";
        return 2;
    }

    std::error_code error;
    const auto status = std::filesystem::symlink_status(output, error);
    const auto exists = !error && status.type() != std::filesystem::file_type::not_found;
    if (error && error != std::errc::no_such_file_or_directory) {
        std::cerr << "foundationc: cannot inspect " << output.string() << ": "
                  << error.message() << '\n';
        return 1;
    }
    if (exists) {
        if (!replaceableFile(output)) {
            return 1;
        }
        const auto contents = readSourceFile(output);
        if (!contents.has_value()) {
            return 1;
        }
        if (!generatedFoundationSource(*contents)) {
            std::cerr << "foundationc: refusing to replace non-generated source "
                      << output.string() << '\n';
            return 1;
        }
    }

    ProjectAnalysis analysis;
    auto loaded = loadProject(source, analysis.diagnostics);
    if (!loaded.has_value()) {
        Compilation result;
        result.diagnostics = std::move(analysis.diagnostics);
        return report(source, result);
    }
    analysis.sources = std::move(loaded->sources);
    analysis.program = std::move(loaded->program);
    std::string generatedSourcePath;
    if (exists) {
        const auto identity = sourceIdentity(output).generic_string();
        const auto found = std::find_if(
            analysis.sources.begin(), analysis.sources.end(), [&](const auto &candidate) {
                if (candidate.identity == identity) {
                    return true;
                }
                return std::filesystem::path(candidate.path).filename() == output.filename() &&
                       generatedFoundationSource(candidate.contents);
            });
        if (found != analysis.sources.end()) {
            generatedSourcePath = found->path;
            for (auto &function : analysis.program.functions) {
                if (function.sourcePath == generatedSourcePath) {
                    function.hasBody = false;
                }
            }
        }
    }
    for (auto &function : analysis.program.functions) {
        function.hasBody = false;
    }
    if (!analysis.diagnostics.hasErrors()) {
        Diagnostics declarationDiagnostics;
        analysis.semantic = analyze(
            analysis.program, declarationDiagnostics,
            AnalyzeOptions{.requireMain = false, .retainInvalidModel = true});
    }
    if (analysis.semantic.has_value()) {
        const auto fir = lower(analysis.program, *analysis.semantic);
        const auto generated =
            emitApplicationHost(fir, analysis.diagnostics, generatedSourcePath);
        Compilation result;
        result.sources = std::move(analysis.sources);
        result.diagnostics = std::move(analysis.diagnostics);
        if (const auto reportStatus = report(source, result); reportStatus != 0) {
            return reportStatus;
        }
        return (exists ? replaceFile(output, generated) : writeFile(output, generated)) ? 0 : 1;
    }
    Compilation result;
    result.sources = std::move(analysis.sources);
    result.diagnostics = std::move(analysis.diagnostics);
    return report(source, result);
}

} // namespace

int emitApplicationHostFile(const std::filesystem::path &source,
                            const std::filesystem::path &output) {
    return emitApplicationHostSourceFile(source, output);
}

int buildFile(const std::filesystem::path &source, const std::filesystem::path &output,
              const std::vector<std::filesystem::path> &nativeInputs,
              const std::vector<std::string> &nativeLinks,
              BackendKind backend, const TargetOptions &targetOptions) {
    const auto target = commandTarget(source, targetOptions);
    if (!target.has_value()) {
        return 1;
    }
    auto temporary = createTempDirectory();
    if (!temporary.has_value()) {
        return 1;
    }
    const auto generated = generatedProgramPath(temporary->path(), backend, target->platform, target->toolchain);
    return buildCompilation(source, output, generated,
                            temporary->path() / "foundation_abi.h", nativeInputs, nativeLinks,
                            backend, *target);
}

namespace {

std::vector<ArchiveMember> runtimeCoreSources() {
    return {
        {"core.o", sdkAsset("runtime/src/core.c",
                            std::filesystem::path{FOUNDATION_RUNTIME_CORE_SOURCE})},
        {"core_print.o", sdkAsset("runtime/src/core_print.c",
                                  std::filesystem::path{FOUNDATION_RUNTIME_CORE_PRINT_SOURCE})},
    };
}

int buildFreestandingLibrary(const std::filesystem::path &source,
                             const std::filesystem::path &outputDirectory,
                             const std::vector<std::filesystem::path> &nativeInputs,
                             BackendKind backend, bool positionIndependent,
                             const BuildTarget &target) {
    const auto manifestPath = discoverPackageManifest(source);
    if (!manifestPath.has_value()) {
        std::cerr << "foundationc: build-library requires a package project\n";
        return 2;
    }
    const auto manifest = readPackageManifest(*manifestPath);
    if (!manifest.value.has_value()) {
        for (const auto &error : manifest.errors) {
            std::cerr << renderPackageError(error);
        }
        return 1;
    }
    if (!manifest.value->nativeLibrary || !manifest.value->nativeName.has_value()) {
        std::cerr << "foundationc: build-library requires native_library c and native_name\n";
        return 2;
    }
    const auto lock = readPackageLock(manifestPath->parent_path() / "foundation.lock");
    if (!lock.value.has_value()) {
        for (const auto &error : lock.errors) {
            std::cerr << renderPackageError(error);
        }
        return 1;
    }
    auto temporary = createTempDirectory();
    if (!temporary.has_value()) {
        return 1;
    }
    const auto compiler = commandCompiler(source, target, positionIndependent, temporary->path());
    if (!compiler.has_value()) {
        return 1;
    }
    const auto native = nativeBuildInputs(source, ProjectMode::Production, nativeInputs, {},
                                          TargetPlatform::Freestanding);
    if (!native.has_value()) {
        return 1;
    }

    auto analysis = analyzeProject(source, {}, AnalyzeOptions{.requireMain = false},
                                   ProjectMode::Production, TargetPlatform::Freestanding);
    std::optional<FirProgram> fir;
    std::optional<PackageInterface> packageInterface;
    if (analysis.semantic.has_value()) {
        fir = lower(analysis.program, *analysis.semantic);
        packageInterface = buildPackageInterface(*fir, *manifest.value, *lock.value,
                                                 analysis.diagnostics);
        if (packageInterface.has_value() && packageInterface->exports.empty() &&
            packageInterface->data.empty()) {
            analysis.diagnostics.error("FDN2122",
                                       missingExportsMessage(analysis.sources, *manifest.value),
                                       {0, 0, 1, 1});
            packageInterface.reset();
        }
    }
    Compilation result;
    result.sources = analysis.sources;
    result.diagnostics = analysis.diagnostics;
    if (const auto status = report(source, result); status != 0) {
        return status;
    }
    if (!fir.has_value() || !packageInterface.has_value()) {
        return 1;
    }
    for (const auto &input : native->sources) {
        const auto extension = input.extension();
        if (extension != ".c" && extension != ".o" && extension != ".obj") {
            std::cerr << "foundationc: native library inputs must be C sources or objects\n";
            return 2;
        }
    }
    packageInterface->abiMinor = std::max(packageInterface->abiMinor, 4U);
    packageInterface->freestanding =
        freestandingInterface(*fir, manifest.value->name, target.selection.triple,
                              target.selection.cpu, target.selection.features);

    const auto headerContents = emitPackageCHeader(*fir, manifest.value->name,
                                                   packageInterface->library);
    const auto interfaceContents = renderPackageInterfaceJson(*packageInterface);
    if (!writeFile(temporary->path() / "foundation_abi.h", headerContents)) {
        return 1;
    }

    std::vector<ArchiveMember> members;
    const auto generatedObject = temporary->path() / "foundation.o";
    const auto librarySourceIdentity = manifestPath->filename().generic_string();
    if (backend == BackendKind::Llvm) {
        Diagnostics diagnostics;
        auto options = targetCodegenOptions(target);
        options.sourcePaths = llvmReproducibleSourcePaths(analysis.sources);
        options.libraryPackage = manifest.value->name;
        options.positionIndependent = positionIndependent;
        options.freestanding = true;
        if (!emitLlvmObject(*fir, generatedObject, librarySourceIdentity, options,
                            diagnostics)) {
            std::cerr << renderDiagnostics(source.string(), {}, diagnostics);
            return 1;
        }
    } else {
        const auto generatedSource = temporary->path() / "foundation.c";
        if (!writeFile(generatedSource, emitPackageC(*fir, manifest.value->name,
                                                     librarySourceIdentity, true)) ||
            runProcess(freestandingCompilerArguments(*compiler, target, positionIndependent,
                                                     generatedSource, generatedObject,
                                                     temporary->path()),
                       ProcessOutput::StdoutToStderrOnFailure) != 0) {
            return 1;
        }
    }
    members.push_back({"foundation.o", generatedObject});
    for (const auto &core : runtimeCoreSources()) {
        const auto object = temporary->path() / core.name;
        if (runProcess(freestandingCompilerArguments(*compiler, target, positionIndependent,
                                                     core.path, object, temporary->path()),
                       ProcessOutput::StdoutToStderrOnFailure) != 0) {
            return 1;
        }
        members.push_back({core.name, object});
    }
    for (std::size_t index = 0; index < native->sources.size(); ++index) {
        const auto &input = native->sources[index];
        const auto name = "native-" + std::to_string(index) + ".o";
        if (input.extension() != ".c") {
            members.push_back({name, input});
            continue;
        }
        const auto object = temporary->path() / name;
        if (runProcess(freestandingCompilerArguments(*compiler, target, positionIndependent,
                                                     input, object, temporary->path()),
                       ProcessOutput::StdoutToStderrOnFailure) != 0) {
            return 1;
        }
        members.push_back({name, object});
    }
    const auto artifactName = "lib" + packageInterface->library + ".a";
    const auto artifact = temporary->path() / artifactName;
    Diagnostics archiveDiagnostics;
    if (!writeDeterministicArchive(artifact, members, target.selection.triple,
                                   archiveDiagnostics)) {
        std::cerr << renderDiagnostics(source.string(), {}, archiveDiagnostics);
        return 1;
    }

    std::error_code error;
    const auto status = std::filesystem::symlink_status(outputDirectory, error);
    if (!error && std::filesystem::is_symlink(status)) {
        std::cerr << "foundationc: refusing symbolic-link output directory\n";
        return 1;
    }
    error.clear();
    const auto includeDirectory = outputDirectory / "include";
    const auto runtimeHeaderDirectory = includeDirectory / "foundation";
    const auto libraryDirectory = outputDirectory / "lib";
    const auto metadataDirectory = outputDirectory / "share" / "foundation";
    std::filesystem::create_directories(runtimeHeaderDirectory, error);
    if (!error) {
        std::filesystem::create_directories(libraryDirectory, error);
    }
    if (!error) {
        std::filesystem::create_directories(metadataDirectory, error);
    }
    if (error) {
        std::cerr << "foundationc: cannot create library output directories: "
                  << error.message() << '\n';
        return 1;
    }
    const auto libraryHeader =
        readSourceFile(runtimeIncludeDirectory() / "foundation" / "library.h");
    const auto hookHeader =
        readSourceFile(runtimeIncludeDirectory() / "foundation" / "freestanding.h");
    if (!libraryHeader.has_value() || !hookHeader.has_value() ||
        !writeFile(includeDirectory / (packageInterface->library + ".h"), headerContents) ||
        !writeFile(runtimeHeaderDirectory / "library.h", *libraryHeader) ||
        !writeFile(runtimeHeaderDirectory / "freestanding.h", *hookHeader) ||
        !writeFile(metadataDirectory / (packageInterface->library + ".pii.json"),
                   interfaceContents)) {
        return 1;
    }
    const auto publishedArtifact = libraryDirectory / artifactName;
    std::filesystem::copy_file(artifact, publishedArtifact,
                               std::filesystem::copy_options::overwrite_existing, error);
    if (error) {
        std::cerr << "foundationc: cannot publish " << publishedArtifact.string() << ": "
                  << error.message() << '\n';
        return 1;
    }
    std::cout << "library " << publishedArtifact.generic_string() << '\n'
              << "header "
              << (includeDirectory / (packageInterface->library + ".h")).generic_string()
              << '\n'
              << "interface "
              << (metadataDirectory / (packageInterface->library + ".pii.json")).generic_string()
              << '\n';
    return 0;
}

} // namespace

int buildLibrary(const std::filesystem::path &source,
                 const std::filesystem::path &outputDirectory,
                 LibraryKind kind,
                 const std::vector<std::filesystem::path> &nativeInputs,
                 BackendKind backend,
                 bool positionIndependent,
                 const TargetOptions &targetOptions) {
    const auto target = commandTarget(source, targetOptions);
    if (!target.has_value()) {
        return 1;
    }
    if (target->platform == TargetPlatform::Freestanding) {
        if (kind != LibraryKind::Static) {
            std::cerr << "foundationc: a freestanding library is static\n";
            return 2;
        }
        return buildFreestandingLibrary(source, outputDirectory, nativeInputs, backend,
                                        positionIndependent, *target);
    }
    const auto manifestPath = discoverPackageManifest(source);
    if (!manifestPath.has_value()) {
        std::cerr << "foundationc: build-library requires a package project\n";
        return 2;
    }
    const auto manifest = readPackageManifest(*manifestPath);
    if (!manifest.value.has_value()) {
        for (const auto &error : manifest.errors) {
            std::cerr << renderPackageError(error);
        }
        return 1;
    }
    if (!manifest.value->nativeLibrary || !manifest.value->nativeName.has_value()) {
        std::cerr << "foundationc: build-library requires native_library c and native_name\n";
        return 2;
    }
    const auto lockPath = manifestPath->parent_path() / "foundation.lock";
    const auto lock = readPackageLock(lockPath);
    if (!lock.value.has_value()) {
        for (const auto &error : lock.errors) {
            std::cerr << renderPackageError(error);
        }
        return 1;
    }
    if (lock.value->target != target->platform) {
        std::cerr << "foundationc: build-library requires a lock for the host target\n";
        return 2;
    }
    const auto native = nativeBuildInputs(source, ProjectMode::Production,
                                          nativeInputs, {}, target->platform);
    if (!native.has_value()) {
        return 1;
    }

    auto analysis = analyzeProject(source, {}, AnalyzeOptions{.requireMain = false},
                                   ProjectMode::Production, lock.value->target);
    std::optional<FirProgram> fir;
    std::optional<PackageInterface> packageInterface;
    if (analysis.semantic.has_value()) {
        fir = lower(analysis.program, *analysis.semantic);
        packageInterface = buildPackageInterface(*fir, *manifest.value, *lock.value,
                                                 analysis.diagnostics);
        if (packageInterface.has_value() && packageInterface->exports.empty() &&
            packageInterface->data.empty()) {
            analysis.diagnostics.error("FDN2122",
                                       missingExportsMessage(analysis.sources, *manifest.value),
                                       {0, 0, 1, 1});
            packageInterface.reset();
        }
    }
    Compilation result;
    result.sources = analysis.sources;
    result.diagnostics = analysis.diagnostics;
    if (const auto status = report(source, result); status != 0) {
        return status;
    }
    if (!fir.has_value() || !packageInterface.has_value()) {
        return 1;
    }
    for (const auto &input : native->sources) {
        const auto extension = input.extension();
        if (extension != ".c" && extension != ".o" && extension != ".obj") {
            std::cerr << "foundationc: native library inputs must be C sources or objects\n";
            return 2;
        }
    }

    auto temporary = createTempDirectory();
    if (!temporary.has_value()) {
        return 1;
    }
    const auto header = temporary->path() / "foundation_abi.h";
    const auto headerContents = emitPackageCHeader(*fir, manifest.value->name,
                                                   packageInterface->library);
    const auto interfaceContents = renderPackageInterfaceJson(*packageInterface);
    if (!writeFile(header, headerContents)) {
        return 1;
    }

    const auto objectExtension = targetObjectExtension(*target);
    std::vector<std::filesystem::path> objects;
    const auto compilePositionIndependent =
        kind == LibraryKind::Shared || positionIndependent;
    const auto compiler =
        commandCompiler(source, *target, compilePositionIndependent, temporary->path());
    if (!compiler.has_value()) {
        return 1;
    }
    const auto tlsDescriptors = !target->toolchain && compilePositionIndependent &&
                                compilerSupportsTlsDescriptors(temporary->path());
    const auto generatedObject = temporary->path() / ("foundation" + std::string(objectExtension));
    const auto librarySourceIdentity = manifestPath->filename().generic_string();
    if (backend == BackendKind::Llvm) {
        Diagnostics diagnostics;
        auto options = targetCodegenOptions(*target);
        options.sourcePaths = llvmReproducibleSourcePaths(analysis.sources);
        options.libraryPackage = manifest.value->name;
        if (!emitLlvmObject(*fir, generatedObject, librarySourceIdentity, options,
                            diagnostics)) {
            std::cerr << renderDiagnostics(source.string(), {}, diagnostics);
            return 1;
        }
    } else {
        const auto generatedSource = temporary->path() / "foundation.c";
        if (!writeFile(generatedSource,
                       emitPackageC(*fir, manifest.value->name, librarySourceIdentity)) ||
            !compileLibraryObject(*target, *compiler, generatedSource, generatedObject,
                                  temporary->path(), compilePositionIndependent,
                                  tlsDescriptors)) {
            return 1;
        }
    }
    objects.push_back(generatedObject);

    const auto runtimeSources = runtimeSourceFiles();
    for (std::size_t index = 0; index < runtimeSources.size(); ++index) {
        const auto object = temporary->path() /
                            ("runtime-" + std::to_string(index) + std::string(objectExtension));
        if (!compileLibraryObject(*target, *compiler, runtimeSources[index], object,
                                  temporary->path(), compilePositionIndependent,
                                  tlsDescriptors)) {
            return 1;
        }
        objects.push_back(object);
    }
    for (std::size_t index = 0; index < native->sources.size(); ++index) {
        const auto &input = native->sources[index];
        if (input.extension() == ".c") {
            const auto object = temporary->path() /
                                ("native-" + std::to_string(index) +
                                 std::string(objectExtension));
            if (!compileLibraryObject(*target, *compiler, input, object, temporary->path(),
                                      compilePositionIndependent, tlsDescriptors)) {
                return 1;
            }
            objects.push_back(object);
            continue;
        }
        objects.push_back(input);
    }

    const auto artifactName = kind == LibraryKind::Shared
                                  ? sharedLibraryFilename(target->platform,
                                                          packageInterface->library,
                                                          packageInterface->soVersion)
                                  : staticLibraryFilename(*target, packageInterface->library);
    const auto artifact = temporary->path() / artifactName;
    const auto importLibrary = temporary->path() /
                               staticLibraryFilename(*target, packageInterface->library);
    if (kind == LibraryKind::Static) {
        if (!archiveLibrary(*target, artifact, objects)) {
            return 1;
        }
    } else {
        const auto [controlName, controlContents] =
            sharedLibraryControl(target->platform, *packageInterface);
        const auto control = temporary->path() / controlName;
        if (!writeFile(control, controlContents) ||
            !linkSharedLibrary(*target, *compiler, artifact, objects, *packageInterface, control,
                               importLibrary, native->links)) {
            return 1;
        }
    }

    std::error_code error;
    const auto status = std::filesystem::symlink_status(outputDirectory, error);
    if (!error && std::filesystem::is_symlink(status)) {
        std::cerr << "foundationc: refusing symbolic-link output directory\n";
        return 1;
    }
    error.clear();
    const auto includeDirectory = outputDirectory / "include";
    const auto runtimeHeaderDirectory = includeDirectory / "foundation";
    const auto libraryDirectory = outputDirectory / "lib";
    const auto metadataDirectory = outputDirectory / "share" / "foundation";
    std::filesystem::create_directories(runtimeHeaderDirectory, error);
    if (!error) {
        std::filesystem::create_directories(libraryDirectory, error);
    }
    if (!error) {
        std::filesystem::create_directories(metadataDirectory, error);
    }
    if (error) {
        std::cerr << "foundationc: cannot create library output directories: "
                  << error.message() << '\n';
        return 1;
    }
    const auto runtimeHeader = readSourceFile(runtimeIncludeDirectory() / "foundation" /
                                              "library.h");
    if (!runtimeHeader.has_value() ||
        !writeFile(includeDirectory / (packageInterface->library + ".h"), headerContents) ||
        !writeFile(runtimeHeaderDirectory / "library.h", *runtimeHeader) ||
        !writeFile(metadataDirectory / (packageInterface->library + ".pii.json"),
                   interfaceContents)) {
        return 1;
    }
    const auto publishedArtifact = libraryDirectory / artifactName;
    std::filesystem::copy_file(artifact, publishedArtifact,
                               std::filesystem::copy_options::overwrite_existing, error);
    if (error) {
        std::cerr << "foundationc: cannot publish " << publishedArtifact.string() << ": "
                  << error.message() << '\n';
        return 1;
    }
    if (kind == LibraryKind::Shared && target->platform != TargetPlatform::Windows) {
        const auto linkName =
            sharedLibraryLinkFilename(target->platform, packageInterface->library);
        if (linkName != artifactName) {
            const auto publishedLink = libraryDirectory / linkName;
            error.clear();
            std::filesystem::remove(publishedLink, error);
            if (!error) {
                std::filesystem::create_symlink(publishedArtifact.filename(), publishedLink,
                                                error);
            }
            if (error) {
                std::cerr << "foundationc: cannot publish shared library link: "
                          << error.message() << '\n';
                return 1;
            }
        }
    }
    if (kind == LibraryKind::Shared && target->platform == TargetPlatform::Windows &&
        std::filesystem::exists(importLibrary)) {
        std::filesystem::copy_file(importLibrary,
                                   libraryDirectory / importLibrary.filename(),
                                   std::filesystem::copy_options::overwrite_existing, error);
        if (error) {
            std::cerr << "foundationc: cannot publish import library: " << error.message()
                      << '\n';
            return 1;
        }
    }
    std::cout << "library " << publishedArtifact.generic_string() << '\n'
              << "header "
              << (includeDirectory / (packageInterface->library + ".h")).generic_string()
              << '\n'
              << "interface "
              << (metadataDirectory / (packageInterface->library + ".pii.json")).generic_string()
              << '\n';
    return 0;
}

namespace {

struct BindingGenerator {
    std::string name;
    std::filesystem::path directory;
    std::filesystem::path manifestPath;
    PackageBindingLibrary library{PackageBindingLibrary::Static};
    bool shipped{};
};

void reportGeneratorError(const std::filesystem::path &path, std::string code,
                          std::string message, std::string_view log = {}) {
    std::cerr << renderPackageError({path, 1, 1, std::move(code), std::move(message)});
    if (!log.empty()) {
        std::cerr << log;
        if (log.back() != '\n') {
            std::cerr << '\n';
        }
    }
}

std::optional<BindingGenerator> bindingGeneratorAt(const std::filesystem::path &directory,
                                                   const std::string &format, bool shipped) {
    const auto manifestPath = directory / "foundation.package";
    std::error_code error;
    if (!std::filesystem::is_regular_file(manifestPath, error)) {
        return std::nullopt;
    }
    const auto manifest = readPackageManifest(manifestPath);
    if (!manifest.value.has_value() || manifest.value->bindingGenerator != format) {
        return std::nullopt;
    }
    return BindingGenerator{format, directory, manifestPath, manifest.value->bindingLibrary,
                            shipped};
}

// Resolves a format to a generator package: a path dependency of the project with scope
// generator first, then the generator shipped with the SDK.
std::optional<BindingGenerator> findBindingGenerator(const std::filesystem::path &manifestPath,
                                                     const PackageManifest &manifest,
                                                     const std::string &format) {
    for (const auto &dependency : manifest.dependencies) {
        if (dependency.scope != PackageDependencyScope::Generator) {
            continue;
        }
        const auto directory =
            (manifestPath.parent_path() / dependency.location).lexically_normal();
        if (auto found = bindingGeneratorAt(directory, format, false)) {
            return found;
        }
    }
    if (const auto libexec = sdkLibexecDirectory()) {
        return bindingGeneratorAt(*libexec / "generators" / format, format, true);
    }
    return std::nullopt;
}

std::string readTextOrEmpty(const std::filesystem::path &path) {
    std::ifstream input(path, std::ios::binary);
    std::ostringstream contents;
    contents << input.rdbuf();
    return contents.str();
}

std::optional<std::filesystem::path>
bindingGeneratorExecutable(const BindingGenerator &generator,
                           const std::filesystem::path &work, BackendKind backend) {
#ifdef _WIN32
    const auto prebuilt = generator.directory / "generator.exe";
    const auto built = work / "generator.exe";
#else
    const auto prebuilt = generator.directory / "generator";
    const auto built = work / "generator";
#endif
    std::error_code error;
    if (generator.shipped && std::filesystem::is_regular_file(prebuilt, error)) {
        return prebuilt;
    }
    const auto compiler = compilerExecutablePath();
    if (!compiler.has_value()) {
        reportGeneratorError(generator.manifestPath, "FDN4141",
                             "generator " + generator.name + " cannot be built");
        return std::nullopt;
    }
    const auto package = work / "package";
    auto status = runProcess({compiler->string(), "package", "snapshot",
                              generator.directory.string(), "-o", package.string()},
                             ProcessOutput::StdoutToStderrOnFailure);
    if (status == 0) {
        status = runProcess({compiler->string(), "package", "resolve", package.string()},
                            ProcessOutput::StdoutToStderrOnFailure);
    }
    if (status == 0) {
        status = runProcess({compiler->string(), "build", package.string(), "-o",
                             built.string(), "--backend", std::string(backendKindName(backend))},
                            ProcessOutput::StdoutToStderrOnFailure);
    }
    if (status != 0) {
        reportGeneratorError(generator.manifestPath, "FDN4141",
                             "generator " + generator.name + " failed to build");
        return std::nullopt;
    }
    return built;
}

// Runs a generator in the sandbox and leaves its files in work/root/output.
bool runBindingGenerator(const BindingGenerator &generator, const std::filesystem::path &work,
                         const std::filesystem::path &executable,
                         const std::string &interfaceText) {
    const auto libexec = sdkLibexecDirectory();
    const auto sandbox = libexec.has_value() ? *libexec / "generator-sandbox"
                                             : std::filesystem::path{};
    std::error_code error;
    if (sandbox.empty() || !std::filesystem::is_regular_file(sandbox, error)) {
        reportGeneratorError(generator.manifestPath, "FDN4141",
                             "generator " + generator.name +
                                 " cannot run: the generator sandbox is not available on this "
                                 "host");
        return false;
    }
    const auto interfacePath = work / "interface.json";
    const auto logPath = work / "generator.log";
    const auto root = work / "root";
    std::filesystem::create_directories(root, error);
    if (error || !writeFile(interfacePath, interfaceText) || !writeFile(logPath, "")) {
        return false;
    }
    const auto status =
        runProcess({sandbox.string(), root.string(), generator.directory.string(),
                    executable.string(), interfacePath.string(), logPath.string()},
                   ProcessOutput::StdoutToStderrOnFailure);
    const auto log = readTextOrEmpty(logPath);
    if (status == 0) {
        return true;
    }
    if (status == 3) {
        reportGeneratorError(generator.manifestPath, "FDN4143",
                             "generator " + generator.name +
                                 " does not support interface document foundation.pii/v1",
                             log);
        return false;
    }
    if (status == 124) {
        reportGeneratorError(generator.manifestPath, "FDN4142",
                             "generator " + generator.name +
                                 " wrote outside its output directory",
                             log);
        return false;
    }
    if (status == 125) {
        reportGeneratorError(generator.manifestPath, "FDN4142",
                             "generator " + generator.name + " touched the network", log);
        return false;
    }
    reportGeneratorError(generator.manifestPath, "FDN4141",
                         "generator " + generator.name + " exited with status " +
                             std::to_string(status),
                         log);
    return false;
}

// Collects the regular files a generator wrote, in byte order of their relative paths.
std::optional<std::vector<std::filesystem::path>>
generatedFiles(const BindingGenerator &generator, const std::filesystem::path &output) {
    std::vector<std::filesystem::path> files;
    std::error_code error;
    for (std::filesystem::recursive_directory_iterator entry(output, error), end;
         !error && entry != end; entry.increment(error)) {
        const auto status = entry->symlink_status(error);
        if (error) {
            break;
        }
        if (std::filesystem::is_directory(status)) {
            continue;
        }
        const auto relative = entry->path().lexically_relative(output);
        const auto first = relative.begin() == relative.end() ? std::filesystem::path{}
                                                               : *relative.begin();
        if (!std::filesystem::is_regular_file(status) || first == "native" ||
            relative == "foundation.pii.json") {
            reportGeneratorError(generator.manifestPath, "FDN4141",
                                 "generator " + generator.name + " wrote " +
                                     relative.generic_string() +
                                     ", which is not a regular file it may write");
            return std::nullopt;
        }
        files.push_back(relative);
    }
    if (error) {
        reportGeneratorError(generator.manifestPath, "FDN4141",
                             "cannot read the output of generator " + generator.name + ": " +
                                 error.message());
        return std::nullopt;
    }
    std::sort(files.begin(), files.end(), [](const auto &left, const auto &right) {
        return left.generic_string() < right.generic_string();
    });
    return files;
}

bool publishPackageFile(const std::filesystem::path &outputDirectory,
                        const std::filesystem::path &relative, std::string_view contents) {
    const auto destination = outputDirectory / relative;
    std::error_code error;
    const auto destinationStatus = std::filesystem::symlink_status(destination, error);
    if (!error && std::filesystem::is_symlink(destinationStatus)) {
        std::cerr << "foundationc: refusing symbolic-link package output file\n";
        return false;
    }
    if (error != std::errc::no_such_file_or_directory && error) {
        std::cerr << "foundationc: cannot inspect package output file: " << error.message()
                  << '\n';
        return false;
    }
    error.clear();
    std::filesystem::create_directories(destination.parent_path(), error);
    if (error) {
        std::cerr << "foundationc: cannot create package output directories: "
                  << error.message() << '\n';
        return false;
    }
    if (!writeFile(destination, contents)) {
        return false;
    }
    std::cout << "package " << destination.generic_string() << '\n';
    return true;
}

} // namespace

int exportPackage(const std::filesystem::path &source,
                  const std::filesystem::path &outputDirectory,
                  const std::string &format,
                  const std::vector<std::filesystem::path> &nativeInputs,
                  BackendKind backend) {
    const auto manifestPath = discoverPackageManifest(source);
    if (!manifestPath.has_value()) {
        std::cerr << "foundationc: package export requires a package project\n";
        return 2;
    }
    const auto manifest = readPackageManifest(*manifestPath);
    if (!manifest.value.has_value()) {
        for (const auto &error : manifest.errors) {
            std::cerr << renderPackageError(error);
        }
        return 1;
    }
    const auto sourceExport = format == "go-source";
    if (!sourceExport &&
        (!manifest.value->nativeLibrary || !manifest.value->nativeName.has_value())) {
        std::cerr << "foundationc: package export requires native_library c and native_name\n";
        return 2;
    }
    const auto lock = readPackageLock(manifestPath->parent_path() / "foundation.lock");
    if (!lock.value.has_value()) {
        for (const auto &error : lock.errors) {
            std::cerr << renderPackageError(error);
        }
        return 1;
    }
    if (lock.value->target == TargetPlatform::Freestanding) {
        std::cerr << "foundationc: package export does not support the freestanding target\n";
        return 2;
    }
    if (lock.value->target != hostTargetPlatform()) {
        std::cerr << "foundationc: package export requires a lock for the host target\n";
        return 2;
    }
    std::optional<BindingGenerator> generator;
    if (!sourceExport) {
        generator = findBindingGenerator(*manifestPath, *manifest.value, format);
        if (!generator.has_value()) {
            reportGeneratorError(*manifestPath, "FDN4140",
                                 "no generator is known for format " + format);
            return 1;
        }
    }

    auto analysis = analyzeProject(source, {}, AnalyzeOptions{.requireMain = false},
                                   ProjectMode::Production, lock.value->target);
    std::optional<FirProgram> fir;
    std::optional<PackageInterface> packageInterface;
    std::optional<PackageExport> generated;
    if (analysis.semantic.has_value()) {
        fir = lower(analysis.program, *analysis.semantic);
        packageInterface = buildPackageInterface(*fir, *manifest.value, *lock.value,
                                                 analysis.diagnostics);
        if (!sourceExport && packageInterface.has_value() &&
            packageInterface->exports.empty() && packageInterface->data.empty()) {
            analysis.diagnostics.error("FDN2122",
                                       missingExportsMessage(analysis.sources, *manifest.value),
                                       {0, 0, 1, 1});
            packageInterface.reset();
        }
        if (packageInterface.has_value() && sourceExport) {
            generated = generateGoSourcePackage(*fir, *packageInterface, analysis.diagnostics);
        }
    }
    Compilation result;
    result.sources = analysis.sources;
    result.diagnostics = analysis.diagnostics;
    if (const auto status = report(source, result); status != 0) {
        return status;
    }
    if (!fir.has_value() || !packageInterface.has_value() ||
        (sourceExport && !generated.has_value())) {
        return 1;
    }

    std::error_code error;
    const auto outputStatus = std::filesystem::symlink_status(outputDirectory, error);
    if (!error && std::filesystem::is_symlink(outputStatus)) {
        std::cerr << "foundationc: refusing symbolic-link package output directory\n";
        return 1;
    }
    if (error != std::errc::no_such_file_or_directory && error) {
        std::cerr << "foundationc: cannot inspect package output directory: "
                  << error.message() << '\n';
        return 1;
    }

    if (generator.has_value()) {
        auto temporary = createTempDirectory();
        if (!temporary.has_value()) {
            return 1;
        }
        const auto executable =
            bindingGeneratorExecutable(*generator, temporary->path(), backend);
        if (!executable.has_value()) {
            return 1;
        }
        const auto interfaceText = renderPackageInterfaceJson(*packageInterface);
        if (!runBindingGenerator(*generator, temporary->path(), *executable, interfaceText)) {
            return 1;
        }
        const auto generatedRoot = temporary->path() / "root" / "output";
        const auto files = generatedFiles(*generator, generatedRoot);
        if (!files.has_value()) {
            return 1;
        }
        const auto libraryKind = generator->library == PackageBindingLibrary::Shared
                                     ? LibraryKind::Shared
                                     : LibraryKind::Static;
        const auto pic = libraryKind == LibraryKind::Static &&
                         hostTargetPlatform() != TargetPlatform::Windows;
        const auto status = buildLibrary(source, outputDirectory / "native", libraryKind,
                                         nativeInputs, backend, pic);
        if (status != 0) {
            return status;
        }
        for (const auto &file : *files) {
            if (!publishPackageFile(outputDirectory, file,
                                    readTextOrEmpty(generatedRoot / file))) {
                return 1;
            }
        }
        return publishPackageFile(outputDirectory, "foundation.pii.json", interfaceText) ? 0 : 1;
    }

    for (const auto &file : generated->files) {
        if (!publishPackageFile(outputDirectory, file.path, file.contents)) {
            return 1;
        }
    }
    return 0;
}

int runFile(const std::filesystem::path &source,
            const std::vector<std::filesystem::path> &nativeInputs,
            const std::vector<std::string> &nativeLinks,
            const std::vector<std::string> &arguments,
            BackendKind backend, const TargetOptions &targetOptions) {
    const auto target = commandTarget(source, targetOptions);
    if (!target.has_value()) {
        return 1;
    }
    if (target->cross) {
        Diagnostics diagnostics;
        diagnostics.error("FDN8011",
                          "run cannot execute code built for " + target->selection.triple +
                              " on this host",
                          {});
        std::cerr << renderDiagnostics(source.string(), {}, diagnostics);
        return 1;
    }
    auto temporary = createTempDirectory();
    if (!temporary.has_value()) {
        return 1;
    }
#ifdef _WIN32
    const auto executable = temporary->path() / "program.exe";
#else
    const auto executable = temporary->path() / "program";
#endif
    const auto generated = generatedProgramPath(temporary->path(), backend, target->platform, target->toolchain);
    const auto status = buildCompilation(source, executable, generated,
                                         temporary->path() / "foundation_abi.h", nativeInputs, nativeLinks,
                                         backend, *target);
    if (status != 0) {
        return status;
    }
    std::vector<std::string> processArguments{executable.string()};
    processArguments.insert(processArguments.end(), arguments.begin(), arguments.end());
    return runProcess(processArguments);
}

int runTests(const std::filesystem::path &source,
             const std::vector<std::filesystem::path> &nativeInputs,
             const std::vector<std::string> &nativeLinks,
             BackendKind backend, const TargetOptions &targetOptions,
             const std::optional<std::filesystem::path> &noRunOutput) {
    const auto target = commandTarget(source, targetOptions);
    if (!target.has_value()) {
        return 1;
    }
    if (target->cross && !noRunOutput.has_value()) {
        Diagnostics diagnostics;
        diagnostics.error("FDN8011",
                          "test cannot execute code built for " + target->selection.triple +
                              " on this host; use --no-run",
                          {});
        std::cerr << renderDiagnostics(source.string(), {}, diagnostics);
        return 1;
    }
    if (target->platform == TargetPlatform::Freestanding) {
        std::cerr << "foundationc: tests cannot target freestanding\n";
        return 2;
    }
    const auto native = nativeBuildInputs(source, ProjectMode::Test,
                                          nativeInputs, nativeLinks, target->platform);
    if (!native.has_value()) {
        return 1;
    }
    auto analysis = analyzeProject(source, {}, AnalyzeOptions{.requireMain = false},
                                   ProjectMode::Test, target->platform);
    if (analysis.diagnostics.hasErrors()) {
        if (analysis.sources.empty()) {
            std::cerr << renderDiagnostics(source.string(), {}, analysis.diagnostics);
        } else {
            std::cerr << renderDiagnostics(analysis.sources, analysis.diagnostics);
        }
        return 1;
    }
    if (!analysis.semantic.has_value()) {
        return 1;
    }

    const auto fir = lower(analysis.program, *analysis.semantic);
    std::vector<FirFunctionId> tests;
    for (FirFunctionId function = 0; function < fir.functions.size(); ++function) {
        if (fir.functions[function].testName.has_value()) {
            tests.push_back(function);
        }
    }
    auto temporary = createTempDirectory();
    if (!temporary.has_value()) {
        return 1;
    }
    const auto header = temporary->path() / "foundation_abi.h";
    if (!writeFile(header, emitCHeader(fir))) {
        return 1;
    }
    const auto compiler = commandCompiler(source, *target, false, temporary->path());
    if (!compiler.has_value()) {
        return 1;
    }
    if (noRunOutput.has_value()) {
        std::error_code error;
        std::filesystem::create_directories(*noRunOutput, error);
        if (error) {
            std::cerr << "foundationc: cannot create test output directory: " << error.message()
                      << '\n';
            return 1;
        }
    }
    const auto executableDirectory = noRunOutput.value_or(temporary->path());
    const auto executableSuffix =
        target->platform == TargetPlatform::Windows ? std::string(".exe") : std::string{};

    std::size_t passed{};
    for (std::size_t index = 0; index < tests.size(); ++index) {
        const auto function = tests[index];
        const auto extension = generatedProgramExtension(backend, target->platform, target->toolchain);
        const auto generated =
            temporary->path() / ("test-" + std::to_string(index) + std::string(extension));
        const auto executable =
            executableDirectory / ("test-" + std::to_string(index) + executableSuffix);
        auto command = compilerArguments(*target, *compiler, generated, executable,
                                         temporary->path(), native->sources, native->links, true);
        if (backend == BackendKind::Llvm) {
            Diagnostics diagnostics;
            auto options = targetCodegenOptions(*target);
            options.verifyAllocations = true;
            options.sourcePaths = llvmSourcePaths(analysis.sources);
            options.entry = function;
            const auto emit = target->toolchain ? emitLlvmObject : emitLlvmBitcode;
            if (!emit(fir, generated, source.generic_string(), options, diagnostics)) {
                std::cerr << renderDiagnostics(source.string(), {}, diagnostics);
                return 1;
            }
            if (!target->toolchain) {
                auto link = llvmLinkArguments(generated, executable, temporary->path(),
                                              native->sources, native->links, true, diagnostics);
                if (!link.has_value()) {
                    std::cerr << renderDiagnostics(source.string(), {}, diagnostics);
                    return 1;
                }
                command = std::move(*link);
            }
        } else if (!writeFile(generated, emitTestC(fir, function, source.generic_string()))) {
            return 1;
        }
        const auto compiled = runProcess(command, ProcessOutput::StdoutToStderrOnFailure);
        if (compiled != 0) {
            return compiled;
        }
        if (noRunOutput.has_value()) {
            std::cout << "built " << *fir.functions[function].testName << ' '
                      << executable.generic_string() << '\n';
            continue;
        }
        std::cout << "test " << *fir.functions[function].testName << '\n' << std::flush;
        const auto status = runProcess({executable.string()});
        if (status == 0) {
            ++passed;
            std::cout << "ok " << *fir.functions[function].testName << '\n';
        } else {
            std::cout << "FAILED " << *fir.functions[function].testName << '\n';
        }
    }
    if (noRunOutput.has_value()) {
        std::cout << tests.size() << " built\n";
        return 0;
    }
    std::cout << passed << " passed; " << tests.size() - passed << " failed\n";
    return passed == tests.size() ? 0 : 1;
}

} // namespace foundation
