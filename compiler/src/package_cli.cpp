#include "foundation/package_cli.hpp"

#include "foundation/driver.hpp"
#include "foundation/package.hpp"

#include <algorithm>
#include <atomic>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <vector>

#ifdef _WIN32
#include <process.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace foundation {

namespace {

struct PackageOptions {
    std::filesystem::path project;
    std::optional<std::filesystem::path> cache;
    std::optional<TargetPlatform> target;
    std::vector<PackageRegistryRoot> registries;
    std::optional<std::filesystem::path> output;
    bool offline{};
};

struct PackageExportOptions {
    std::filesystem::path project;
    std::filesystem::path output;
    std::optional<std::string> format;
    std::vector<std::filesystem::path> nativeInputs;
    BackendKind backend{defaultBackendKind()};
};

struct PackageSnapshotOptions {
    std::filesystem::path project;
    std::filesystem::path output;
};

void usage(std::ostream& output) {
    output << "usage:\n"
           << "  foundationc package init <project> <package-name>\n"
           << "  foundationc package resolve <project> [--target <platform>] "
              "[--registry <identity>=<path>]...\n"
           << "  foundationc package update <project> <package-name> "
              "[--registry <identity>=<path>]...\n"
           << "  foundationc package fetch <project> [--cache <path>] [--offline] "
              "[--registry <identity>=<path>]...\n"
           << "  foundationc package requirements <project> [--target <platform>]\n"
           << "  foundationc package locked <project>\n"
           << "  foundationc package select <requirement> <version>...\n"
           << "  foundationc package check <project> [--target <platform>]\n"
           << "  foundationc package verify <project> [--cache <path>]\n"
           << "  foundationc package inspect <project>\n"
           << "  foundationc package snapshot <project> -o <directory>\n"
           << "  foundationc package prune <project> [--cache <path>]\n"
           << "  foundationc package vendor <project> -o <directory> [--cache <path>] "
              "[--offline] [--registry <identity>=<path>]...\n"
           << "  foundationc package export <project> -o <directory>"
              " --format <generator>"
              " [--backend <llvm|c>] [--native <input>]...\n";
}

void addError(std::vector<PackageError>& errors, const std::filesystem::path& path,
              std::string code, std::string message) {
    errors.push_back({path, 1, 1, std::move(code), std::move(message)});
}

int printErrors(const std::vector<PackageError>& errors) {
    for (const auto& error : errors) {
        std::cerr << renderPackageError(error);
    }
    return 1;
}

void printChanges(const std::vector<std::filesystem::path>& changed) {
    for (const auto& path : changed) {
        std::cout << "changed " << path.generic_string() << '\n';
    }
}

int printChangesAndErrors(const std::vector<std::filesystem::path>& changed,
                          const std::vector<PackageError>& errors) {
    printChanges(changed);
    return printErrors(errors);
}

bool publishWithoutReplacement(const std::filesystem::path& source,
                               const std::filesystem::path& destination) {
#ifdef _WIN32
    return MoveFileExW(source.c_str(), destination.c_str(), MOVEFILE_WRITE_THROUGH) != 0;
#else
    return ::link(source.c_str(), destination.c_str()) == 0;
#endif
}

bool parseOptions(int argc, char** argv, int start, PackageOptions& options) {
    for (auto index = start; index < argc; index += 2) {
        if (std::string_view(argv[index]) == "--offline") {
            if (options.offline) {
                return false;
            }
            options.offline = true;
            --index;
            continue;
        }
        if (index + 1 >= argc) {
            return false;
        }
        const std::string_view option = argv[index];
        const std::string_view value = argv[index + 1];
        if (option == "--cache") {
            if (options.cache.has_value() || value.empty()) {
                return false;
            }
            options.cache = std::filesystem::path{value};
        } else if (option == "--target") {
            if (options.target.has_value()) {
                return false;
            }
            options.target = parseTargetPlatform(value);
            if (!options.target.has_value()) {
                return false;
            }
        } else if (option == "-o") {
            if (options.output.has_value() || value.empty()) {
                return false;
            }
            options.output = std::filesystem::path{value};
        } else if (option == "--registry") {
            const auto separator = value.find('=');
            if (separator == std::string_view::npos || separator == 0 ||
                separator + 1 == value.size()) {
                return false;
            }
            options.registries.push_back({std::string(value.substr(0, separator)),
                                          std::filesystem::path{value.substr(separator + 1)}});
        } else {
            return false;
        }
    }
    return true;
}

bool parseExportOptions(int argc, char** argv, int start, PackageExportOptions& options) {
    auto outputSeen = false;
    auto backendSeen = false;
    for (auto index = start; index < argc; index += 2) {
        if (index + 1 >= argc) {
            return false;
        }
        const std::string_view option = argv[index];
        const std::string_view value = argv[index + 1];
        if (option == "-o" && !outputSeen) {
            options.output = value;
            outputSeen = true;
        } else if (option == "--format" && !options.format.has_value()) {
            if (!validBindingGeneratorName(value)) {
                return false;
            }
            options.format = std::string(value);
        } else if (option == "--native") {
            options.nativeInputs.emplace_back(value);
        } else if (option == "--backend" && !backendSeen) {
            const auto backend = parseBackendKind(value);
            if (!backend.has_value()) {
                return false;
            }
            options.backend = *backend;
            backendSeen = true;
        } else {
            return false;
        }
    }
    return outputSeen && options.format.has_value();
}

bool parseSnapshotOptions(int argc, char** argv, PackageSnapshotOptions& options) {
    if (argc != 6 || std::string_view(argv[4]) != "-o" || std::string_view(argv[5]).empty()) {
        return false;
    }
    options.project = std::filesystem::path{argv[3]};
    options.output = std::filesystem::path{argv[5]};
    return true;
}

std::filesystem::path manifestPath(const std::filesystem::path& project) {
    return project.filename() == "foundation.package" ? project : project / "foundation.package";
}

std::filesystem::path lockPath(const std::filesystem::path& project) {
    const auto manifest = manifestPath(project);
    return manifest.parent_path() / "foundation.lock";
}

std::optional<std::filesystem::path> cachePath(const PackageOptions& options,
                                               std::vector<PackageError>& errors) {
    if (options.cache.has_value()) {
        return options.cache;
    }
    const auto cache = defaultPackageStore();
    if (!cache.has_value()) {
        addError(errors, options.project, "FDN4100",
                 "package cache path is unavailable; pass --cache");
    }
    return cache;
}

// Adds the registries configured in the Foundation home to those named on the
// command line; a command-line identity replaces the configured one.
PackageParseResult<std::vector<PackageRegistryRoot>>
configuredRegistries(const PackageOptions& options) {
    const auto home = defaultFoundationHome();
    if (!home.has_value()) {
        return {options.registries, {}};
    }
    const auto configured = readConfiguredPackageRegistries(*home);
    if (!configured.value.has_value()) {
        return {std::nullopt, configured.errors};
    }
    return {mergeConfiguredPackageRegistries(options.registries, *configured.value), {}};
}

PackageParseResult<PackageResolution> resolve(const PackageOptions& options,
                                              TargetPlatform target,
                                              const PackageLock* preferred = nullptr) {
    const auto path = manifestPath(options.project);
    const auto manifest = readPackageManifest(path);
    if (!manifest.value.has_value()) {
        return {std::nullopt, manifest.errors};
    }
    const auto registries = configuredRegistries(options);
    if (!registries.value.has_value()) {
        return {std::nullopt, registries.errors};
    }
    const auto &sdk = packageSdkVersion();
    return resolveProjectPackages(path, *manifest.value, sdk, target, *registries.value,
                                  preferred);
}

int requirementsCommand(const PackageOptions& options) {
    const auto path = manifestPath(options.project);
    const auto manifest = readPackageManifest(path);
    if (!manifest.value.has_value()) {
        return printErrors(manifest.errors);
    }
    const auto target = options.target.value_or(hostTargetPlatform());
    if (!packageSupportsTarget(*manifest.value, target)) {
        return printErrors({unsupportedPackageTarget(path, *manifest.value, target)});
    }
    const auto &sdk = packageSdkVersion();
    const auto catalog = collectPackageCatalog(path, *manifest.value, sdk, target,
                                               std::span<const PackageRegistryRoot>{});
    if (!catalog.value.has_value()) {
        return printErrors(catalog.errors);
    }
    std::set<std::tuple<std::string, std::string, std::string>> requirements;
    const auto collect = [&](const PackageManifest& value) {
        for (const auto& dependency : value.dependencies) {
            if (dependency.kind != PackageLocationKind::Registry ||
                (dependency.target.has_value() && !targetSelected(*dependency.target, target))) {
                continue;
            }
            requirements.emplace(dependency.location, dependency.name,
                                 dependency.requirement.string());
        }
    };
    collect(catalog.value->root);
    for (const auto& candidate : catalog.value->candidates) {
        collect(candidate.manifest);
    }
    std::cout << "format foundation.package.requirements/v1\n";
    for (const auto& [registry, name, requirement] : requirements) {
        std::cout << "registry " << registry << ' ' << name << ' ' << requirement << '\n';
    }
    return 0;
}

int lockedCommand(const PackageOptions& options) {
    std::error_code error;
    const auto path = lockPath(options.project);
    const auto status = std::filesystem::symlink_status(path, error);
    if (error == std::errc::no_such_file_or_directory ||
        (!error && status.type() == std::filesystem::file_type::not_found)) {
        std::cout << "format foundation.package.locked/v1\n";
        std::cout << "absent\n";
        return 0;
    }
    if (error) {
        std::vector<PackageError> errors;
        addError(errors, path, "FDN4105", "cannot inspect package lock");
        return printErrors(errors);
    }
    const auto lock = readPackageLock(path);
    if (!lock.value.has_value()) {
        return printErrors(lock.errors);
    }
    std::cout << "format foundation.package.locked/v1\n";
    std::cout << "target " << targetPlatformName(lock.value->target) << '\n';
    auto packages = lock.value->packages;
    std::sort(packages.begin(), packages.end(), [](const auto& left, const auto& right) {
        return left.name < right.name;
    });
    for (const auto& package : packages) {
        if (package.kind != PackageLocationKind::Registry) {
            continue;
        }
        std::cout << "registry " << package.location << ' ' << package.name << ' '
                  << package.version.string() << ' ' << package.digest << '\n';
    }
    return 0;
}

int selectPackageVersion(int argc, char** argv) {
    if (argc < 5 || argc > 4100) {
        usage(std::cerr);
        return 2;
    }
    const auto requirement = parsePackageRequirement(argv[3]);
    if (!requirement.has_value()) {
        usage(std::cerr);
        return 2;
    }
    std::optional<PackageVersion> selected;
    for (auto index = 4; index < argc; ++index) {
        const auto candidate = parsePackageVersion(argv[index]);
        if (!candidate.has_value()) {
            usage(std::cerr);
            return 2;
        }
        if (requirement->accepts(*candidate) && (!selected.has_value() || *selected < *candidate)) {
            selected = *candidate;
        }
    }
    if (!selected.has_value()) {
        std::vector<PackageError> errors;
        addError(errors, "foundation.package", "FDN4054",
                 "no package version satisfies " + requirement->string());
        return printErrors(errors);
    }
    std::cout << selected->string() << '\n';
    return 0;
}

int initialize(const std::filesystem::path& project, std::string_view name) {
    std::vector<PackageError> errors;
    if (!isValidPackageName(name)) {
        addError(errors, project, "FDN4101", "package name is invalid");
        return printErrors(errors);
    }
    std::error_code error;
    std::vector<std::filesystem::path> changed;
    const auto status = std::filesystem::symlink_status(project, error);
    if (error == std::errc::no_such_file_or_directory ||
        status.type() == std::filesystem::file_type::not_found) {
        error.clear();
        std::filesystem::create_directories(project, error);
        if (error) {
            addError(errors, project, "FDN4102", "cannot create package project directory");
            return printChangesAndErrors(changed, errors);
        }
        changed.push_back(project);
    } else if (error || !std::filesystem::is_directory(status) ||
               std::filesystem::is_symlink(status)) {
        addError(errors, project, "FDN4102", "package project must be a real directory");
        return printErrors(errors);
    }

    const auto manifest = project / "foundation.package";
    const auto manifestStatus = std::filesystem::symlink_status(manifest, error);
    if (!error && manifestStatus.type() != std::filesystem::file_type::not_found) {
        addError(errors, manifest, "FDN4103", "package manifest already exists");
        return printChangesAndErrors(changed, errors);
    }
    if (error != std::errc::no_such_file_or_directory && error) {
        addError(errors, manifest, "FDN4103", "cannot inspect package manifest path");
        return printChangesAndErrors(changed, errors);
    }
    error.clear();

    const auto source = project / "src";
    const auto sourceStatus = std::filesystem::symlink_status(source, error);
    if (error == std::errc::no_such_file_or_directory ||
        sourceStatus.type() == std::filesystem::file_type::not_found) {
        error.clear();
        std::filesystem::create_directory(source, error);
        if (error) {
            addError(errors, source, "FDN4102", "cannot create package source directory");
            return printChangesAndErrors(changed, errors);
        }
        changed.push_back(source);
    } else if (error || !std::filesystem::is_directory(sourceStatus) ||
               std::filesystem::is_symlink(sourceStatus)) {
        addError(errors, source, "FDN4102", "package source must be a real directory");
        return printChangesAndErrors(changed, errors);
    }
    error.clear();
    PackageManifest value;
    value.name = std::string(name);
    value.version = *parsePackageVersion("0.1.0");
    value.language = 1;
    value.languageExplicit = true;
    value.sdk = *parsePackageRequirement("*");
    value.codeStandardExplicit = true;
    value.source = "src";

    static std::atomic<unsigned long> sequence{};
#ifdef _WIN32
    const auto pid = static_cast<long>(_getpid());
#else
    const auto pid = static_cast<long>(getpid());
#endif
    std::filesystem::path staging;
    auto staged = false;
    for (unsigned int attempt = 0; attempt < 100; ++attempt) {
        staging = project / (".foundation.package.tmp-" + std::to_string(pid) + '-' +
                             std::to_string(sequence.fetch_add(1)));
        if (std::filesystem::create_directory(staging, error)) {
            staged = true;
            break;
        }
        if (!error || error == std::errc::file_exists) {
            error.clear();
            continue;
        }
        break;
    }
    if (!staged) {
        addError(errors, staging, "FDN4104", "cannot create manifest staging directory");
        return printChangesAndErrors(changed, errors);
    }
    const auto cleanup = [&]() {
        std::error_code ignored;
        std::filesystem::remove_all(staging, ignored);
    };
    const auto temporary = staging / "foundation.package";
    {
        std::ofstream output(temporary, std::ios::binary);
        output << renderPackageManifest(value);
        output.flush();
        if (!output) {
            cleanup();
            addError(errors, temporary, "FDN4104", "cannot write package manifest");
            return printChangesAndErrors(changed, errors);
        }
    }
    const auto verified = readPackageManifest(temporary);
    if (!verified.value.has_value()) {
        cleanup();
        return printChangesAndErrors(changed, verified.errors);
    }
    if (!publishWithoutReplacement(temporary, manifest)) {
        cleanup();
        addError(errors, manifest, "FDN4104", "cannot publish package manifest");
        return printChangesAndErrors(changed, errors);
    }
    cleanup();
    changed.push_back(manifest);
    printChanges(changed);
    return 0;
}

int writeResolvedLock(const PackageOptions& options,
                      const PackageParseResult<PackageResolution>& resolution) {
    if (!resolution.value.has_value()) {
        return printErrors(resolution.errors);
    }
    const auto path = lockPath(options.project);
    const auto written = writePackageLockAtomically(path, resolution.value->lock);
    if (!written.errors.empty()) {
        return printErrors(written.errors);
    }
    if (written.changed.empty()) {
        std::cout << "unchanged " << path.generic_string() << '\n';
    } else {
        for (const auto& changed : written.changed) {
            std::cout << "changed " << changed.generic_string() << '\n';
        }
    }
    std::cout << "resolved " << resolution.value->lock.packages.size() << " packages\n";
    return 0;
}

int resolveCommand(const PackageOptions& options) {
    const auto target = options.target.value_or(hostTargetPlatform());
    return writeResolvedLock(options, resolve(options, target));
}

// Resolves again with every locked release preferred except the named one, so
// only that package and the releases its new version requires can change.
int updateCommand(const PackageOptions& options, std::string_view name) {
    const auto path = lockPath(options.project);
    const auto lock = readPackageLock(path);
    if (!lock.value.has_value()) {
        return printErrors(lock.errors);
    }
    auto preferred = *lock.value;
    const auto selected = std::find_if(preferred.packages.begin(), preferred.packages.end(),
                                       [&](const auto& package) { return package.name == name; });
    if (selected == preferred.packages.end() ||
        selected->kind != PackageLocationKind::Registry) {
        std::vector<PackageError> errors;
        addError(errors, path, "FDN4105",
                 "package " + std::string(name) +
                     " is not a locked registry package; run package resolve");
        return printErrors(errors);
    }
    preferred.packages.erase(selected);
    return writeResolvedLock(options, resolve(options, lock.value->target, &preferred));
}

bool sameLock(const PackageLock& left, const PackageLock& right) {
    return renderPackageLock(left) == renderPackageLock(right);
}

// Names the first package whose resolution no longer matches the lock.
std::string staleLockMessage(const PackageLock& locked, const PackageLock& resolved) {
    const auto find = [](const PackageLock& lock, const std::string& name) {
        return std::find_if(lock.packages.begin(), lock.packages.end(),
                            [&](const auto& candidate) { return candidate.name == name; });
    };
    for (const auto& package : resolved.packages) {
        const auto previous = find(locked, package.name);
        if (previous == locked.packages.end())
            return "package lock is stale: " + package.name + " " + package.version.string() +
                   " is required but not locked; run package resolve";
        if (previous->version != package.version)
            return "package lock is stale: " + package.name + " is locked at " +
                   previous->version.string() + " but resolves to " +
                   package.version.string() + "; run package resolve";
        if (previous->digest != package.digest)
            return "package lock is stale: " + package.name + " " + package.version.string() +
                   " has a different digest than the lock; run package resolve";
    }
    for (const auto& package : locked.packages) {
        if (find(resolved, package.name) == resolved.packages.end())
            return "package lock is stale: " + package.name + " " + package.version.string() +
                   " is locked but no longer required; run package resolve";
    }
    return "package lock is stale; run package resolve";
}

int fetchCommand(const PackageOptions& options) {
    if (options.target.has_value()) {
        const auto manifest = readPackageManifest(manifestPath(options.project));
        if (!manifest.value.has_value()) {
            return printErrors(manifest.errors);
        }
        if (!packageSupportsTarget(*manifest.value, *options.target)) {
            return printErrors({unsupportedPackageTarget(manifestPath(options.project),
                                                         *manifest.value, *options.target)});
        }
    }
    const auto existing = readPackageLock(lockPath(options.project));
    if (!existing.value.has_value()) {
        return printErrors(existing.errors);
    }
    if (options.target.has_value() && *options.target != existing.value->target) {
        std::vector<PackageError> errors;
        addError(errors, lockPath(options.project), "FDN4105",
                 "requested target does not match the lockfile");
        return printErrors(errors);
    }
    std::vector<PackageError> errors;
    const auto store = cachePath(options, errors);
    if (!store.has_value()) {
        return printErrors(errors);
    }
    const auto registries = configuredRegistries(options);
    if (!registries.value.has_value()) {
        return printErrors(registries.errors);
    }
    auto packages = existing.value->packages;
    std::sort(packages.begin(), packages.end(), [](const auto& left, const auto& right) {
        return left.name < right.name;
    });
    std::vector<std::string> reports;
    for (const auto& package : packages) {
        if (package.kind != PackageLocationKind::Registry) {
            continue;
        }
        auto installed = false;
        const auto provided =
            provideLockedPackage(*store, package, *registries.value, options.offline, installed);
        if (!provided.value.has_value()) {
            return printErrors(provided.errors);
        }
        reports.push_back((installed ? "changed " : "verified ") +
                          provided.value->generic_string());
    }
    const auto path = manifestPath(options.project);
    const auto manifest = readPackageManifest(path);
    if (!manifest.value.has_value()) {
        return printErrors(manifest.errors);
    }
    const LockedPackageStore locked{*existing.value, *store};
    const auto resolution =
        resolveProjectPackages(path, *manifest.value, packageSdkVersion(),
                               existing.value->target, {}, &*existing.value, &locked);
    if (!resolution.value.has_value()) {
        return printErrors(resolution.errors);
    }
    if (!sameLock(*existing.value, resolution.value->lock)) {
        addError(errors, lockPath(options.project), "FDN4105",
                 staleLockMessage(*existing.value, resolution.value->lock));
        return printErrors(errors);
    }
    for (const auto& report : reports) {
        std::cout << report << '\n';
    }
    return 0;
}

int verifyCommand(const PackageOptions& options) {
    const auto manifest = readPackageManifest(manifestPath(options.project));
    if (!manifest.value.has_value()) {
        return printErrors(manifest.errors);
    }
    const auto lock = readPackageLock(lockPath(options.project));
    if (!lock.value.has_value()) {
        return printErrors(lock.errors);
    }
    if (manifest.value->name != lock.value->rootName ||
        manifest.value->version != lock.value->rootVersion) {
        std::vector<PackageError> errors;
        addError(errors, lockPath(options.project), "FDN4105",
                 "package lock root does not match the manifest");
        return printErrors(errors);
    }
    std::vector<PackageError> errors;
    const auto cache = cachePath(options, errors);
    if (!cache.has_value()) {
        return printErrors(errors);
    }
    const auto loaded = loadLockedPackageProject(
        manifestPath(options.project), packageSdkVersion(), lock.value->target, cache);
    if (!loaded.value.has_value()) {
        return printErrors(loaded.errors);
    }
    for (std::size_t index = 1; index < loaded.value->sources.size(); ++index) {
        std::cout << "verified " << loaded.value->sources[index].packageRoot.generic_string()
                  << '\n';
    }
    return 0;
}

int inspectCommand(const PackageOptions& options) {
    const auto manifest = readPackageManifest(manifestPath(options.project));
    if (!manifest.value.has_value()) {
        return printErrors(manifest.errors);
    }
    std::cout << renderPackageManifest(*manifest.value);
    std::error_code error;
    if (!std::filesystem::exists(lockPath(options.project), error) || error) {
        std::cout << "lock absent\n";
        return 0;
    }
    const auto lock = readPackageLock(lockPath(options.project));
    if (!lock.value.has_value()) {
        return printErrors(lock.errors);
    }
    std::cout << '\n' << renderPackageLock(*lock.value);
    return 0;
}

int snapshotCommand(const PackageSnapshotOptions& options) {
    const auto sourceManifestPath = manifestPath(options.project);
    const auto manifest = readPackageManifest(sourceManifestPath);
    if (!manifest.value.has_value()) {
        return printErrors(manifest.errors);
    }
    const auto projectRoot = sourceManifestPath.parent_path();
    const auto snapshot = inspectPackageSource(projectRoot, *manifest.value);
    if (!snapshot.value.has_value()) {
        return printErrors(snapshot.errors);
    }

    std::vector<PackageError> errors;
    std::error_code error;
    const auto outputStatus = std::filesystem::symlink_status(options.output, error);
    if (!error && outputStatus.type() != std::filesystem::file_type::not_found) {
        addError(errors, options.output, "FDN4114", "package snapshot output already exists");
        return printErrors(errors);
    }
    if (error && error != std::errc::no_such_file_or_directory) {
        addError(errors, options.output, "FDN4114", "cannot inspect package snapshot output");
        return printErrors(errors);
    }
    error.clear();
    auto parent = options.output.parent_path();
    if (parent.empty()) {
        parent = ".";
    }
    std::filesystem::create_directories(parent, error);
    if (error) {
        addError(errors, parent, "FDN4114", "cannot create package snapshot parent");
        return printErrors(errors);
    }

    static std::atomic<unsigned long> sequence{};
#ifdef _WIN32
    const auto pid = static_cast<long>(_getpid());
#else
    const auto pid = static_cast<long>(getpid());
#endif
    const auto staging =
        parent / ('.' + options.output.filename().string() + ".tmp-" + std::to_string(pid) + '-' +
                  std::to_string(sequence.fetch_add(1)));
    if (!std::filesystem::create_directory(staging, error)) {
        addError(errors, staging, "FDN4114", "cannot create package snapshot staging directory");
        return printErrors(errors);
    }
    const auto cleanup = [&]() {
        std::error_code ignored;
        std::filesystem::remove_all(staging, ignored);
    };
    {
        std::ofstream output(staging / "foundation.package", std::ios::binary);
        output << renderPackageManifest(*manifest.value);
        output.flush();
        if (!output) {
            cleanup();
            addError(errors, staging / "foundation.package", "FDN4114",
                     "cannot write package snapshot manifest");
            return printErrors(errors);
        }
    }
    for (const auto& file : snapshot.value->files) {
        const auto source = projectRoot / file.path;
        const auto destination = staging / file.path;
        std::filesystem::create_directories(destination.parent_path(), error);
        if (error || !std::filesystem::copy_file(source, destination, error)) {
            cleanup();
            addError(errors, source, "FDN4114", "cannot copy package snapshot source");
            return printErrors(errors);
        }
    }
    const auto copied = inspectPackageSource(staging, *manifest.value);
    if (!copied.value.has_value() || copied.value->digest != snapshot.value->digest) {
        cleanup();
        if (!copied.value.has_value()) {
            return printErrors(copied.errors);
        }
        addError(errors, options.project, "FDN4114",
                 "package source changed while the snapshot was copied");
        return printErrors(errors);
    }
    std::filesystem::rename(staging, options.output, error);
    if (error) {
        cleanup();
        addError(errors, options.output, "FDN4114", "cannot publish package snapshot");
        return printErrors(errors);
    }
    std::cout << "snapshot " << options.output.generic_string() << '\n'
              << "name " << manifest.value->name << '\n'
              << "version " << manifest.value->version.string() << '\n'
              << "digest " << snapshot.value->digest << '\n'
              << "files " << snapshot.value->files.size() + 1 << '\n';
    return 0;
}

// Copies one stored release into a directory registry, or verifies the copy
// an earlier vendor run left there.
PackageParseResult<std::filesystem::path> vendorRelease(const std::filesystem::path& stored,
                                                        const LockedPackage& package,
                                                        const std::filesystem::path& output) {
    PackageParseResult<std::filesystem::path> result;
    const auto manifest = readPackageManifest(stored / "foundation.package");
    if (!manifest.value.has_value()) {
        result.errors = manifest.errors;
        return result;
    }
    const auto snapshot = inspectPackageSource(stored, *manifest.value);
    if (!snapshot.value.has_value()) {
        result.errors = snapshot.errors;
        return result;
    }
    const auto parent = output / package.name;
    const auto destination = parent / package.version.string();
    std::error_code error;
    const auto status = std::filesystem::symlink_status(destination, error);
    if (!error && status.type() != std::filesystem::file_type::not_found) {
        const auto existing = readPackageManifest(destination / "foundation.package");
        const auto copied = existing.value.has_value()
                                ? inspectPackageSource(destination, *existing.value)
                                : PackageParseResult<PackageSourceSnapshot>{};
        if (!copied.value.has_value() || copied.value->digest != package.digest) {
            addError(result.errors, destination, "FDN4114",
                     "vendored release does not match the locked digest");
            return result;
        }
        result.value = destination;
        return result;
    }
    error.clear();
    std::filesystem::create_directories(parent, error);
    if (error) {
        addError(result.errors, parent, "FDN4114", "cannot create vendor registry directory");
        return result;
    }
    static std::atomic<unsigned long> sequence{};
#ifdef _WIN32
    const auto pid = static_cast<long>(_getpid());
#else
    const auto pid = static_cast<long>(getpid());
#endif
    const auto staging = parent / (".vendor.tmp-" + std::to_string(pid) + '-' +
                                   std::to_string(sequence.fetch_add(1)));
    if (!std::filesystem::create_directory(staging, error)) {
        addError(result.errors, staging, "FDN4114", "cannot create vendor staging directory");
        return result;
    }
    const auto cleanup = [&]() {
        std::error_code ignored;
        std::filesystem::remove_all(staging, ignored);
    };
    {
        std::ofstream file(staging / "foundation.package", std::ios::binary);
        file << renderPackageManifest(*manifest.value);
        file.flush();
        if (!file) {
            cleanup();
            addError(result.errors, staging, "FDN4114", "cannot write vendored manifest");
            return result;
        }
    }
    for (const auto& file : snapshot.value->files) {
        const auto target = staging / file.path;
        std::filesystem::create_directories(target.parent_path(), error);
        if (error || !std::filesystem::copy_file(stored / file.path, target, error)) {
            cleanup();
            addError(result.errors, target, "FDN4114", "cannot copy vendored release");
            return result;
        }
    }
    const auto copied = inspectPackageSource(staging, *manifest.value);
    if (!copied.value.has_value() || copied.value->digest != package.digest) {
        cleanup();
        addError(result.errors, destination, "FDN4114",
                 "vendored release does not match the locked digest");
        return result;
    }
    std::filesystem::rename(staging, destination, error);
    if (error) {
        cleanup();
        addError(result.errors, destination, "FDN4114", "cannot publish vendored release");
        return result;
    }
    result.value = destination;
    return result;
}

int vendorCommand(const PackageOptions& options) {
    const auto lock = readPackageLock(lockPath(options.project));
    if (!lock.value.has_value()) {
        return printErrors(lock.errors);
    }
    std::vector<PackageError> errors;
    const auto store = cachePath(options, errors);
    if (!store.has_value()) {
        return printErrors(errors);
    }
    const auto registries = configuredRegistries(options);
    if (!registries.value.has_value()) {
        return printErrors(registries.errors);
    }
    auto packages = lock.value->packages;
    std::sort(packages.begin(), packages.end(), [](const auto& left, const auto& right) {
        return left.name < right.name;
    });
    for (const auto& package : packages) {
        if (package.kind != PackageLocationKind::Registry) {
            continue;
        }
        auto installed = false;
        const auto provided =
            provideLockedPackage(*store, package, *registries.value, options.offline, installed);
        if (!provided.value.has_value()) {
            return printErrors(provided.errors);
        }
        const auto vendored = vendorRelease(*provided.value, package, *options.output);
        if (!vendored.value.has_value()) {
            return printErrors(vendored.errors);
        }
        std::cout << "vendored " << package.location << ' ' << package.name << ' '
                  << package.version.string() << ' ' << vendored.value->generic_string()
                  << '\n';
    }
    return 0;
}

int pruneCommand(const PackageOptions& options) {
    const auto lock = readPackageLock(lockPath(options.project));
    if (!lock.value.has_value()) {
        return printErrors(lock.errors);
    }
    std::vector<PackageError> errors;
    const auto cache = cachePath(options, errors);
    if (!cache.has_value()) {
        return printErrors(errors);
    }
    std::vector<std::string> keep;
    for (const auto& package : lock.value->packages) {
        if (package.kind == PackageLocationKind::Registry) {
            keep.push_back(package.digest);
        }
    }
    const auto pruned = prunePackageCache(*cache, keep);
    if (!pruned.errors.empty()) {
        return printErrors(pruned.errors);
    }
    if (pruned.changed.empty()) {
        std::cout << "unchanged " << cache->generic_string() << '\n';
    } else {
        for (const auto& changed : pruned.changed) {
            std::cout << "changed " << changed.generic_string() << '\n';
        }
    }
    return 0;
}

} // namespace

int runPackageCommand(int argc, char** argv) {
    if (argc == 5 && std::string_view(argv[2]) == "init") {
        return initialize(std::filesystem::path{argv[3]}, argv[4]);
    }
    if (argc < 4) {
        usage(std::cerr);
        return 2;
    }
    if (std::string_view(argv[2]) == "select") {
        return selectPackageVersion(argc, argv);
    }
    if (std::string_view(argv[2]) == "export") {
        PackageExportOptions options;
        options.project = std::filesystem::path{argv[3]};
        if (!parseExportOptions(argc, argv, 4, options)) {
            usage(std::cerr);
            return 2;
        }
        return exportPackage(options.project, options.output, *options.format, options.nativeInputs,
                             options.backend);
    }
    if (std::string_view(argv[2]) == "update") {
        PackageOptions options;
        options.project = std::filesystem::path{argv[3]};
        if (argc < 5 || !parseOptions(argc, argv, 5, options) || options.cache.has_value() ||
            options.target.has_value() || options.output.has_value() || options.offline) {
            usage(std::cerr);
            return 2;
        }
        return updateCommand(options, argv[4]);
    }
    if (std::string_view(argv[2]) == "snapshot") {
        PackageSnapshotOptions options;
        if (!parseSnapshotOptions(argc, argv, options)) {
            usage(std::cerr);
            return 2;
        }
        return snapshotCommand(options);
    }
    PackageOptions options;
    options.project = std::filesystem::path{argv[3]};
    if (!parseOptions(argc, argv, 4, options)) {
        usage(std::cerr);
        return 2;
    }
    const std::string_view command = argv[2];
    if ((command == "vendor") != options.output.has_value() ||
        (options.offline && command != "fetch" && command != "vendor")) {
        usage(std::cerr);
        return 2;
    }
    if (command == "vendor") {
        return vendorCommand(options);
    }
    if (command == "resolve") {
        return resolveCommand(options);
    }
    if (command == "fetch") {
        return fetchCommand(options);
    }
    if (command == "requirements") {
        return requirementsCommand(options);
    }
    if (command == "locked") {
        return lockedCommand(options);
    }
    if (command == "check") {
        return checkPackage(options.project, options.target.value_or(hostTargetPlatform()));
    }
    if (command == "verify") {
        return verifyCommand(options);
    }
    if (command == "inspect") {
        return inspectCommand(options);
    }
    if (command == "prune") {
        return pruneCommand(options);
    }
    usage(std::cerr);
    return 2;
}

} // namespace foundation
