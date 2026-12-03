#ifndef FOUNDATION_PACKAGE_HPP
#define FOUNDATION_PACKAGE_HPP

#include "foundation/code_standard.hpp"
#include "foundation/target.hpp"

#include <compare>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace foundation {

struct PackageError {
    std::filesystem::path path;
    std::size_t line{1};
    std::size_t column{1};
    std::string code;
    std::string message;
};

struct PackageVersion {
    std::size_t major{};
    std::size_t minor{};
    std::size_t patch{};
    std::vector<std::string> prerelease;
    std::vector<std::string> build;

    [[nodiscard]] std::string string() const;
    [[nodiscard]] std::strong_ordering operator<=>(const PackageVersion &other) const;
    [[nodiscard]] bool operator==(const PackageVersion &other) const;
};

enum class PackageRequirementKind {
    Any,
    Exact,
    Caret,
    Tilde,
};

struct PackageRequirement {
    PackageRequirementKind kind{PackageRequirementKind::Exact};
    PackageVersion version;

    [[nodiscard]] std::string string() const;
    [[nodiscard]] bool accepts(const PackageVersion &candidate) const;
};

enum class PackageLocationKind {
    Path,
    Registry,
    Sdk,
};

enum class PackageDependencyScope {
    Runtime,
    Test,
    Generator,
};

enum class PackageBindingLibrary {
    Static,
    Shared,
};

struct PackageDependency {
    std::string name;
    PackageRequirement requirement;
    PackageLocationKind kind{PackageLocationKind::Registry};
    std::string location;
    std::optional<TargetSelector> target;
    PackageDependencyScope scope{PackageDependencyScope::Runtime};
};

struct PackageManifest {
    std::string name;
    PackageVersion version;
    std::uint32_t language{1};
    bool languageExplicit{};
    PackageRequirement sdk;
    CodeStandardProfile codeStandard{CodeStandardProfile::Standard};
    bool codeStandardExplicit{};
    std::vector<CodeStandardRuleSetting> codeStandardRules;
    std::vector<TargetSelector> targets;
    std::filesystem::path source;
    std::optional<std::filesystem::path> testSource;
    std::vector<PackageDependency> dependencies;
    bool nativeLibrary{};
    std::optional<std::string> nativeName;
    std::optional<std::uint32_t> nativeSOVersion;
    struct NativeLink {
        std::string library;
        std::optional<TargetSelector> target;

        bool operator==(const NativeLink &) const = default;
    };
    struct NativeSource {
        std::filesystem::path path;
        std::optional<TargetSelector> target;

        bool operator==(const NativeSource &) const = default;
    };
    std::vector<NativeSource> nativeSources;
    std::vector<NativeLink> nativeLinks;
    struct Foreign {
        std::string ecosystem;
        std::string identifier;
        std::string version;
        std::string kind;
        std::string resolver;
    };
    std::vector<Foreign> foreign;
    std::optional<std::string> bindingGenerator;
    PackageBindingLibrary bindingLibrary{PackageBindingLibrary::Static};
};

struct LockedPackage {
    std::string name;
    PackageVersion version;
    std::string digest;
    PackageLocationKind kind{PackageLocationKind::Registry};
    std::string location;
};

struct PackageEdge {
    std::string parent;
    std::string dependency;
    PackageDependencyScope scope{PackageDependencyScope::Runtime};
};

struct LockedNativeLibrary {
    std::string name;
    std::optional<std::uint32_t> soVersion;
    std::string digest;

    bool operator==(const LockedNativeLibrary &) const = default;
};

struct LockedForeign {
    std::string ecosystem;
    std::string identifier;
    std::string version;
    std::string kind;
    std::string resolver;
    std::string digest;

    bool operator==(const LockedForeign &) const = default;
};

struct PackageLock {
    std::string rootName;
    PackageVersion rootVersion;
    TargetPlatform target{TargetPlatform::Linux};
    std::optional<LockedNativeLibrary> nativeLibrary;
    std::vector<LockedForeign> foreign;
    std::vector<LockedPackage> packages;
    std::vector<PackageEdge> edges;
};

struct PackageSourceFile {
    std::filesystem::path path;
    std::uintmax_t size{};
};

struct PackageSourceSnapshot {
    std::string digest;
    std::uintmax_t totalBytes{};
    std::vector<PackageSourceFile> files;
};

struct PackageCandidate {
    PackageManifest manifest;
    std::string digest;
    PackageLocationKind kind{PackageLocationKind::Registry};
    std::string location;
    std::filesystem::path root;
};

struct PackageResolution {
    PackageLock lock;
    std::vector<PackageCandidate> packages;
};

struct PackageRegistryRoot {
    std::string identity;
    std::filesystem::path root;
};

struct LockedPackageStore {
    const PackageLock &lock;
    std::filesystem::path root;
};

struct PackageCatalog {
    PackageManifest root;
    std::vector<PackageCandidate> candidates;
};

struct LockedPackageSource {
    std::string name;
    std::filesystem::path packageRoot;
    std::filesystem::path sourceRoot;
    PackageManifest manifest;
    PackageDependencyScope scope{PackageDependencyScope::Runtime};
};

struct LockedPackageProject {
    std::filesystem::path manifestPath;
    std::filesystem::path projectRoot;
    PackageManifest manifest;
    PackageLock lock;
    std::vector<LockedPackageSource> sources;
};

struct PackageMutationResult {
    std::vector<std::filesystem::path> changed;
    std::vector<PackageError> errors;
};

template <typename T> struct PackageParseResult {
    std::optional<T> value;
    std::vector<PackageError> errors;
};

[[nodiscard]] std::optional<PackageVersion> parsePackageVersion(std::string_view text);
[[nodiscard]] const PackageVersion &packageSdkVersion();
[[nodiscard]] bool packageSdkAccepts(const PackageRequirement &requirement,
                                     const PackageVersion &sdk);
[[nodiscard]] bool isValidPackageName(std::string_view value);
[[nodiscard]] std::optional<PackageRequirement>
parsePackageRequirement(std::string_view text);
[[nodiscard]] PackageParseResult<PackageManifest>
parsePackageManifest(const std::filesystem::path &path, std::string_view source);
[[nodiscard]] PackageParseResult<PackageManifest>
readPackageManifest(const std::filesystem::path &path);
// Reports whether a value is a binding generator name: a lower-case ASCII letter followed by at
// most 63 lower-case letters, digits, and hyphens.
[[nodiscard]] bool validBindingGeneratorName(std::string_view value);
[[nodiscard]] std::string renderPackageManifest(const PackageManifest &manifest);
[[nodiscard]] bool packageSupportsTarget(const PackageManifest &manifest, TargetPlatform target);
[[nodiscard]] std::string packageTargetsText(const PackageManifest &manifest);
[[nodiscard]] PackageError unsupportedPackageTarget(const std::filesystem::path &path,
                                                    const PackageManifest &manifest,
                                                    TargetPlatform target,
                                                    std::string_view requiredBy = {});
[[nodiscard]] PackageParseResult<PackageLock>
parsePackageLock(const std::filesystem::path &path, std::string_view source);
[[nodiscard]] PackageParseResult<PackageLock>
readPackageLock(const std::filesystem::path &path);
[[nodiscard]] std::string renderPackageLock(const PackageLock &lock);
[[nodiscard]] PackageMutationResult
writePackageLockAtomically(const std::filesystem::path &path, const PackageLock &lock);
[[nodiscard]] PackageParseResult<PackageSourceSnapshot>
inspectPackageSource(const std::filesystem::path &packageDirectory,
                     const PackageManifest &manifest);
[[nodiscard]] PackageParseResult<PackageSourceSnapshot>
inspectForeignSource(const std::filesystem::path &sourceDirectory);
[[nodiscard]] PackageParseResult<PackageResolution>
resolvePackageGraph(const std::filesystem::path &rootManifestPath,
                    const PackageManifest &root, const PackageVersion &sdk,
                    TargetPlatform target, std::span<const PackageCandidate> catalog,
                    const PackageLock *preferred = nullptr);
[[nodiscard]] std::vector<PackageError>
lockRootPackageMetadata(PackageLock &lock, const PackageManifest &manifest,
                        TargetPlatform target,
                        const std::filesystem::path &rootManifestPath);
[[nodiscard]] PackageParseResult<PackageCatalog>
collectPackageCatalog(const std::filesystem::path &rootManifestPath,
                      const PackageManifest &root, const PackageVersion &sdk,
                      TargetPlatform target,
                      std::span<const PackageRegistryRoot> registries,
                      const LockedPackageStore *locked = nullptr);
[[nodiscard]] PackageParseResult<PackageResolution>
resolveProjectPackages(const std::filesystem::path &rootManifestPath,
                       const PackageManifest &root, const PackageVersion &sdk,
                       TargetPlatform target,
                       std::span<const PackageRegistryRoot> registries,
                       const PackageLock *preferred = nullptr,
                       const LockedPackageStore *locked = nullptr);
[[nodiscard]] std::optional<std::filesystem::path>
discoverPackageManifest(const std::filesystem::path &input);
[[nodiscard]] PackageParseResult<LockedPackageProject>
loadLockedPackageProject(const std::filesystem::path &manifestPath,
                         const PackageVersion &sdk, TargetPlatform target,
                         const std::optional<std::filesystem::path> &cacheRoot,
                         bool includeTestDependencies = true);
[[nodiscard]] PackageParseResult<std::vector<PackageCandidate>>
readLocalPackageRegistry(const std::filesystem::path &registryRoot,
                         std::string_view identity, std::string_view packageName);
[[nodiscard]] PackageParseResult<std::filesystem::path>
installPackageInCache(const std::filesystem::path &cacheRoot,
                      const PackageCandidate &candidate);
[[nodiscard]] PackageParseResult<std::filesystem::path>
verifyPackageInCache(const std::filesystem::path &cacheRoot,
                     const LockedPackage &package);
[[nodiscard]] PackageMutationResult
prunePackageCache(const std::filesystem::path &cacheRoot,
                  std::span<const std::string> keepDigests);
[[nodiscard]] PackageParseResult<std::vector<PackageRegistryRoot>>
readConfiguredPackageRegistries(const std::filesystem::path &home);
[[nodiscard]] std::vector<PackageRegistryRoot>
mergeConfiguredPackageRegistries(std::span<const PackageRegistryRoot> explicitRegistries,
                                 std::span<const PackageRegistryRoot> configured);
[[nodiscard]] PackageParseResult<std::filesystem::path>
provideLockedPackage(const std::filesystem::path &storeRoot, const LockedPackage &package,
                     std::span<const PackageRegistryRoot> registries, bool offline,
                     bool &installed);
[[nodiscard]] PackageMutationResult
importLegacyPackageCache(const std::filesystem::path &legacyRoot,
                         const std::filesystem::path &storeRoot);
[[nodiscard]] std::optional<std::filesystem::path> defaultFoundationHome();
[[nodiscard]] std::optional<std::filesystem::path> defaultPackageCachePath();
[[nodiscard]] std::optional<std::filesystem::path> legacyPackageCachePath();
[[nodiscard]] std::optional<std::filesystem::path> defaultPackageStore();
[[nodiscard]] std::string renderPackageError(const PackageError &error);

} // namespace foundation

#endif
