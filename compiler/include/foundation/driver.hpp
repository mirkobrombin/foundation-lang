#ifndef FOUNDATION_DRIVER_HPP
#define FOUNDATION_DRIVER_HPP

#include "foundation/ast.hpp"
#include "foundation/backend.hpp"
#include "foundation/code_standard.hpp"
#include "foundation/diagnostic.hpp"
#include "foundation/fir.hpp"
#include "foundation/fsm.hpp"
#include "foundation/package_export.hpp"
#include "foundation/project.hpp"
#include "foundation/sema.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace foundation {

struct Compilation {
    std::vector<DiagnosticSource> sources;
    std::optional<FirProgram> fir;
    std::string generatedC;
    std::string generatedCHeader;
    std::string generatedMetadata;
    Diagnostics diagnostics;
};

struct ProjectAnalysis {
    std::vector<DiagnosticSource> sources;
    Program program;
    std::optional<SemanticModel> semantic;
    Diagnostics diagnostics;
};

[[nodiscard]] std::vector<std::size_t>
rootProjectSourceIds(const std::filesystem::path &path,
                     const ProjectAnalysis &analysis);

enum class FormatMode {
    Stdout,
    Check,
    Write,
};

enum class LibraryKind {
    Static,
    Shared,
};

// Selects the code generation target of build, build-library, test, emit-llvm, and emit-pii.
// Without any member, every command builds for the host exactly as it did before targets existed.
// `platform` holds `--target <platform>` of build-library, which must agree with the triple.
struct TargetOptions {
    std::optional<TargetPlatform> platform;
    std::optional<std::string> triple;
    std::optional<std::string> cpu;
    std::optional<std::string> features;
    std::optional<std::filesystem::path> sysroot;
    std::optional<std::filesystem::path> cCompiler;
    bool sixNative{};

    [[nodiscard]] bool empty() const {
        return !platform.has_value() && !triple.has_value() && !cpu.has_value() &&
               !features.has_value() && !sysroot.has_value() && !cCompiler.has_value();
    }
};

[[nodiscard]] ProjectAnalysis analyzeProject(
    const std::filesystem::path &path,
    const std::vector<SourceOverlay> &overlays = {},
    AnalyzeOptions options = {},
    ProjectMode mode = ProjectMode::Production,
    TargetPlatform target = hostTargetPlatform());
[[nodiscard]] Compilation compile(const std::filesystem::path &path,
                                  const std::vector<SourceOverlay> &overlays = {},
                                  TargetPlatform target = hostTargetPlatform());
[[nodiscard]] int checkFile(const std::filesystem::path &path,
                            TargetPlatform target = hostTargetPlatform());
[[nodiscard]] int checkPackage(const std::filesystem::path &path,
                               TargetPlatform target = hostTargetPlatform());
[[nodiscard]] int lintFile(
    const std::filesystem::path &path,
    std::optional<CodeStandardProfile> profile = std::nullopt,
    const std::vector<CodeStandardRuleSetting> &settings = {});
[[nodiscard]] int formatPath(const std::filesystem::path &path, FormatMode mode);
[[nodiscard]] int organizeImportsPath(const std::filesystem::path &path, FormatMode mode);
[[nodiscard]] int emitCFile(const std::filesystem::path &source,
                            const std::filesystem::path &output,
                            TargetPlatform target = hostTargetPlatform());
[[nodiscard]] int emitCHeaderFile(const std::filesystem::path &source,
                                  const std::filesystem::path &output,
                                  TargetPlatform target = hostTargetPlatform());
[[nodiscard]] int emitLlvmIrFile(const std::filesystem::path &source,
                                 const std::filesystem::path &output,
                                 const TargetOptions &target = {});
[[nodiscard]] int emitMetadataFile(const std::filesystem::path &source,
                                   const std::filesystem::path &output,
                                   TargetPlatform target = hostTargetPlatform());
[[nodiscard]] int emitPackageInterfaceFile(
    const std::filesystem::path &source, const std::filesystem::path &output,
    const TargetOptions &target = {});
[[nodiscard]] int emitStateMachineDiagramFile(
    const std::filesystem::path &source, const std::filesystem::path &output,
    const std::optional<std::string> &machine, StateMachineDiagramFormat format);
[[nodiscard]] int emitDocumentationFile(const std::filesystem::path &source,
                                        const std::filesystem::path &output,
                                        TargetPlatform target = hostTargetPlatform());
[[nodiscard]] int emitApplicationPlanFile(const std::filesystem::path &source,
                                          const std::filesystem::path &output);
[[nodiscard]] int emitOpenAPIFile(
    const std::filesystem::path &source, const std::filesystem::path &output,
    const std::optional<std::string> &title = std::nullopt,
    const std::optional<std::string> &version = std::nullopt);
[[nodiscard]] int emitApplicationHostFile(const std::filesystem::path &source,
                                          const std::filesystem::path &output);
[[nodiscard]] int buildFile(const std::filesystem::path &source,
                            const std::filesystem::path &output,
                            const std::vector<std::filesystem::path> &nativeInputs = {},
                            const std::vector<std::string> &nativeLinks = {},
                            BackendKind backend = defaultBackendKind(),
                            const TargetOptions &target = {});
[[nodiscard]] int buildLibrary(
    const std::filesystem::path &source,
    const std::filesystem::path &outputDirectory,
    LibraryKind kind,
    const std::vector<std::filesystem::path> &nativeInputs = {},
    BackendKind backend = defaultBackendKind(),
    bool positionIndependent = false,
    const TargetOptions &target = {});
[[nodiscard]] int exportPackage(
    const std::filesystem::path &source,
    const std::filesystem::path &outputDirectory,
    const std::string &format,
    const std::vector<std::filesystem::path> &nativeInputs = {},
    BackendKind backend = defaultBackendKind());
[[nodiscard]] int runFile(const std::filesystem::path &source,
                          const std::vector<std::filesystem::path> &nativeInputs = {},
                          const std::vector<std::string> &nativeLinks = {},
                          const std::vector<std::string> &arguments = {},
                          BackendKind backend = defaultBackendKind(),
                          const TargetOptions &target = {});
[[nodiscard]] int runTests(
    const std::filesystem::path &source,
    const std::vector<std::filesystem::path> &nativeInputs = {},
    const std::vector<std::string> &nativeLinks = {},
    BackendKind backend = defaultBackendKind(),
    const TargetOptions &target = {},
    const std::optional<std::filesystem::path> &noRunOutput = std::nullopt);

} // namespace foundation

#endif
