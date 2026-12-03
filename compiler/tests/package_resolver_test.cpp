#include "foundation/package.hpp"
#include "foundation/sha256.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>
#include <vector>

namespace {

int failures{};

void expect(bool condition, std::string_view message) {
    if (condition) {
        return;
    }
    std::cerr << "FAIL: " << message << '\n';
    ++failures;
}

bool hasCode(const std::vector<foundation::PackageError> &errors, std::string_view code) {
    return std::any_of(errors.begin(), errors.end(), [&](const auto &error) {
        return error.code == code;
    });
}

foundation::PackageRequirement requirement(std::string_view value) {
    return *foundation::parsePackageRequirement(value);
}

foundation::PackageManifest manifest(std::string name, std::string_view version) {
    foundation::PackageManifest result;
    result.name = std::move(name);
    result.version = *foundation::parsePackageVersion(version);
    result.sdk = requirement("^0.1.0");
    result.source = "src";
    return result;
}

foundation::PackageDependency dependency(std::string name, std::string_view version,
                                         std::optional<foundation::TargetSelector> target = {}) {
    return {std::move(name), requirement(version), foundation::PackageLocationKind::Registry,
            "default", target};
}

foundation::PackageDependency testDependency(std::string name, std::string_view version) {
    auto result = dependency(std::move(name), version);
    result.scope = foundation::PackageDependencyScope::Test;
    return result;
}

foundation::PackageCandidate candidate(foundation::PackageManifest value,
                                       std::string digest) {
    digest = "sha256:" + foundation::sha256Hex(digest);
    return {std::move(value), std::move(digest),
            foundation::PackageLocationKind::Registry, "default", {}};
}

void resolutionBacktracksAndIsDeterministic() {
    auto root = manifest("sample.app", "1.0.0");
    root.dependencies.push_back(dependency("sample.a", "*"));
    root.dependencies.push_back(dependency("sample.b", "*"));
    auto a1 = manifest("sample.a", "1.0.0");
    a1.dependencies.push_back(dependency("sample.c", "^1.0.0"));
    auto a2 = manifest("sample.a", "2.0.0");
    a2.dependencies.push_back(dependency("sample.c", "^2.0.0"));
    auto b = manifest("sample.b", "1.0.0");
    b.dependencies.push_back(dependency("sample.c", "^1.0.0"));
    const auto c1 = manifest("sample.c", "1.5.0");
    const auto c2 = manifest("sample.c", "2.5.0");
    std::vector<foundation::PackageCandidate> catalog{
        candidate(c2, "sha256:c2"), candidate(a2, "sha256:a2"),
        candidate(b, "sha256:b"),   candidate(c1, "sha256:c1"),
        candidate(a1, "sha256:a1"),
    };
    const auto sdk = *foundation::parsePackageVersion("0.1.0");
    const auto first = foundation::resolvePackageGraph(
        "foundation.package", root, sdk, foundation::TargetPlatform::Linux, catalog);
    std::reverse(catalog.begin(), catalog.end());
    const auto second = foundation::resolvePackageGraph(
        "foundation.package", root, sdk, foundation::TargetPlatform::Linux, catalog);
    expect(first.value.has_value() && second.value.has_value(), "compatible graph resolves");
    if (!first.value.has_value() || !second.value.has_value()) {
        return;
    }
    expect(foundation::renderPackageLock(first.value->lock) ==
               foundation::renderPackageLock(second.value->lock),
           "catalog order does not change the lock");
    const auto lock = foundation::renderPackageLock(first.value->lock);
    expect(lock.find("package sample.a 1.0.0") != std::string::npos &&
               lock.find("package sample.c 1.5.0") != std::string::npos,
           "resolver backtracks from the incompatible highest version");
}

void targetDependenciesAndConflictsAreChecked() {
    auto root = manifest("sample.app", "1.0.0");
    root.dependencies.push_back(
        dependency("sample.linux", "1.0.0", foundation::TargetSelector::Linux));
    root.dependencies.push_back(
        dependency("sample.windows", "1.0.0", foundation::TargetSelector::Windows));
    std::vector<foundation::PackageCandidate> catalog{
        candidate(manifest("sample.linux", "1.0.0"), "sha256:linux")};
    const auto sdk = *foundation::parsePackageVersion("0.1.0");
    const auto linux = foundation::resolvePackageGraph(
        "foundation.package", root, sdk, foundation::TargetPlatform::Linux, catalog);
    expect(linux.value.has_value() && linux.value->lock.packages.size() == 1,
           "inactive target dependency is not resolved");

    auto conflictRoot = manifest("sample.conflict", "1.0.0");
    conflictRoot.dependencies.push_back(dependency("sample.missing", "^2.0.0"));
    const auto conflict = foundation::resolvePackageGraph(
        "foundation.package", conflictRoot, sdk, foundation::TargetPlatform::Linux, catalog);
    expect(hasCode(conflict.errors, "FDN4052") &&
               conflict.errors.front().message.find("sample.conflict -> sample.missing") !=
                   std::string::npos,
           "conflict reports the requirement path");
}

void packageTargetsLimitResolution() {
    const auto sdk = *foundation::parsePackageVersion("0.1.0");
    auto portable = manifest("sample.native", "1.0.0");
    auto linuxOnly = manifest("sample.native", "2.0.0");
    linuxOnly.targets = {foundation::TargetSelector::Linux};
    std::vector<foundation::PackageCandidate> catalog{
        candidate(portable, "sha256:portable"), candidate(linuxOnly, "sha256:linux-only")};

    auto root = manifest("sample.app", "1.0.0");
    root.dependencies.push_back(dependency("sample.native", "*"));
    const auto linux = foundation::resolvePackageGraph(
        "foundation.package", root, sdk, foundation::TargetPlatform::Linux, catalog);
    expect(linux.value.has_value() && linux.value->lock.packages.size() == 1 &&
               linux.value->lock.packages.front().version.string() == "2.0.0",
           "a package that supports the target is selected at its highest version");
    const auto windows = foundation::resolvePackageGraph(
        "foundation.package", root, sdk, foundation::TargetPlatform::Windows, catalog);
    expect(windows.value.has_value() && windows.value->lock.packages.size() == 1 &&
               windows.value->lock.packages.front().version.string() == "1.0.0",
           "resolution falls back to a version that supports the target");

    auto pinned = manifest("sample.pinned", "1.0.0");
    pinned.dependencies.push_back(dependency("sample.native", "^2.0.0"));
    const auto rejected = foundation::resolvePackageGraph(
        "foundation.package", pinned, sdk, foundation::TargetPlatform::Windows, catalog);
    expect(!rejected.value.has_value() && hasCode(rejected.errors, "FDN4056") &&
               rejected.errors.front().message ==
                   "package sample.native 2.0.0 does not support target windows; it supports "
                   "linux; required by sample.pinned -> sample.native",
           "a dependency without the selected target names the package and its targets");

    auto hostedRoot = manifest("sample.hosted", "1.0.0");
    hostedRoot.targets = {foundation::TargetSelector::Hosted};
    const auto hosted = foundation::resolvePackageGraph(
        "foundation.package", hostedRoot, sdk, foundation::TargetPlatform::MacOS, catalog);
    const auto freestanding = foundation::resolvePackageGraph(
        "foundation.package", hostedRoot, sdk, foundation::TargetPlatform::Freestanding,
        catalog);
    expect(hosted.value.has_value() && hasCode(freestanding.errors, "FDN4056") &&
               freestanding.errors.front().message ==
                   "package sample.hosted 1.0.0 does not support target freestanding; it "
                   "supports hosted",
           "a root package without the selected target is rejected before resolution");
}

void cyclesAndSdkMismatchAreRejected() {
    auto root = manifest("sample.app", "1.0.0");
    root.dependencies.push_back(dependency("sample.a", "*"));
    auto a = manifest("sample.a", "1.0.0");
    a.dependencies.push_back(dependency("sample.b", "*"));
    auto b = manifest("sample.b", "1.0.0");
    b.dependencies.push_back(dependency("sample.a", "*"));
    std::vector<foundation::PackageCandidate> catalog{
        candidate(a, "sha256:a"), candidate(b, "sha256:b")};
    const auto sdk = *foundation::parsePackageVersion("0.1.0");
    const auto cycle = foundation::resolvePackageGraph(
        "foundation.package", root, sdk, foundation::TargetPlatform::Linux, catalog);
    expect(hasCode(cycle.errors, "FDN4054"), "dependency cycle has a stable diagnostic");

    root.sdk = requirement("^2.0.0");
    const auto mismatch = foundation::resolvePackageGraph(
        "foundation.package", root, sdk, foundation::TargetPlatform::Linux, catalog);
    expect(hasCode(mismatch.errors, "FDN4050"), "SDK mismatch has a stable diagnostic");
}

void languageLevelDoesNotPinTheToolchain() {
    auto root = manifest("sample.language", "1.0.0");
    root.language = 1;
    root.languageExplicit = true;
    root.sdk = requirement("*");
    const auto resolved = foundation::resolvePackageGraph(
        "foundation.package", root, *foundation::parsePackageVersion("99.0.0"),
        foundation::TargetPlatform::Linux, {});
    expect(resolved.value.has_value(),
           "Language 1 package resolves on a future toolchain version");
}

void cyclesAcrossPreviouslySelectedPackagesAreRejected() {
    auto root = manifest("sample.app", "1.0.0");
    root.dependencies.push_back(dependency("sample.a", "*"));
    root.dependencies.push_back(dependency("sample.b", "*"));
    auto a = manifest("sample.a", "1.0.0");
    a.dependencies.push_back(dependency("sample.c", "*"));
    auto b = manifest("sample.b", "1.0.0");
    b.dependencies.push_back(dependency("sample.a", "*"));
    auto c = manifest("sample.c", "1.0.0");
    c.dependencies.push_back(dependency("sample.b", "*"));
    std::vector<foundation::PackageCandidate> catalog{
        candidate(a, "sha256:a"), candidate(b, "sha256:b"),
        candidate(c, "sha256:c")};
    const auto resolved = foundation::resolvePackageGraph(
        "foundation.package", root, *foundation::parsePackageVersion("0.1.0"),
        foundation::TargetPlatform::Linux, catalog);
    expect(hasCode(resolved.errors, "FDN4054"),
           "cycle among previously selected packages is rejected");
}

void malformedCatalogCandidateIsRejected() {
    auto root = manifest("sample.app", "1.0.0");
    root.dependencies.push_back(dependency("sample.lib", "*"));
    std::vector<foundation::PackageCandidate> catalog{{
        manifest("sample.lib", "1.0.0"), "sha256:broken",
        foundation::PackageLocationKind::Registry, "default", {}}};
    const auto resolved = foundation::resolvePackageGraph(
        "foundation.package", root, *foundation::parsePackageVersion("0.1.0"),
        foundation::TargetPlatform::Linux, catalog);
    expect(hasCode(resolved.errors, "FDN4051"),
           "malformed catalog digest has a stable diagnostic");
}

void testDependenciesAreRootScoped() {
    auto root = manifest("sample.app", "1.0.0");
    root.testSource = "tests";
    root.dependencies.push_back(testDependency("sample.tests", "1.0.0"));
    auto tests = manifest("sample.tests", "1.0.0");
    tests.dependencies.push_back(dependency("sample.runtime", "1.0.0"));
    tests.dependencies.push_back(testDependency("sample.internal-tests", "1.0.0"));
    std::vector<foundation::PackageCandidate> catalog{
        candidate(tests, "tests"),
        candidate(manifest("sample.runtime", "1.0.0"), "runtime")};
    const auto resolved = foundation::resolvePackageGraph(
        "foundation.package", root, *foundation::parsePackageVersion("0.1.0"),
        foundation::TargetPlatform::Linux, catalog);
    expect(resolved.value.has_value() && resolved.value->lock.packages.size() == 2,
           "root test dependencies resolve with their runtime graph");
    if (!resolved.value.has_value()) {
        return;
    }
    const auto lock = foundation::renderPackageLock(resolved.value->lock);
    expect(lock.find("edge sample.app sample.tests scope test") != std::string::npos &&
               lock.find("edge sample.tests sample.runtime\n") != std::string::npos &&
               lock.find("sample.internal-tests") == std::string::npos,
           "dependency package test scopes do not leak into the root graph");
}

void nativeMetadataPinsForeignPathContent() {
    const auto root = std::filesystem::temp_directory_path() /
                      "foundation-native-metadata-test";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "native" / "libfuse");
    std::ofstream(root / "native" / "libfuse" / "fuse.h", std::ios::binary)
        << "int fuse_main(void);\n";
    auto package = manifest("sample.native", "1.0.0");
    package.nativeLibrary = true;
    package.nativeName = "sample_native";
    package.nativeSOVersion = 2;
    package.foreign.push_back(
        {"c", "libfuse", "2.9.9", "path", "native/libfuse"});
    const auto manifestPath = root / "foundation.package";
    const auto first = foundation::resolvePackageGraph(
        manifestPath, package, *foundation::parsePackageVersion("0.1.0"),
        foundation::TargetPlatform::Linux, {});
    expect(first.value.has_value() && first.value->lock.nativeLibrary.has_value() &&
               first.value->lock.foreign.size() == 1,
           "native metadata and foreign content are locked");
    std::ofstream(root / "native" / "libfuse" / "fuse.h", std::ios::binary)
        << "int fuse_changed(void);\n";
    const auto changed = foundation::resolvePackageGraph(
        manifestPath, package, *foundation::parsePackageVersion("0.1.0"),
        foundation::TargetPlatform::Linux, {});
    expect(first.value.has_value() && changed.value.has_value() &&
               first.value->lock.foreign.front().digest !=
                   changed.value->lock.foreign.front().digest,
           "foreign lock digest changes with path content");

    package.foreign.front().kind = "registry";
    const auto registry = foundation::resolvePackageGraph(
        manifestPath, package, *foundation::parsePackageVersion("0.1.0"),
        foundation::TargetPlatform::Linux, {});
    expect(hasCode(registry.errors, "FDN4057"),
           "future foreign resolver kinds are rejected during resolution");
    package.foreign.front().kind = "system";
    const auto system = foundation::resolvePackageGraph(
        manifestPath, package, *foundation::parsePackageVersion("0.1.0"),
        foundation::TargetPlatform::Linux, {});
    expect(hasCode(system.errors, "FDN4057"),
           "future system provenance is rejected during resolution");

    package.foreign.front().kind = "path";
    package.foreign.front().resolver = "escape/libfuse";
    const auto outside = root.parent_path() / "foundation-native-metadata-outside";
    std::filesystem::remove_all(outside);
    std::filesystem::create_directories(outside / "libfuse");
    std::ofstream(outside / "libfuse" / "fuse.h") << "outside\n";
    std::error_code error;
    std::filesystem::create_directory_symlink(outside, root / "escape", error);
    if (!error) {
        const auto escaped = foundation::resolvePackageGraph(
            manifestPath, package, *foundation::parsePackageVersion("0.1.0"),
            foundation::TargetPlatform::Linux, {});
        expect(hasCode(escaped.errors, "FDN4057"),
               "foreign paths cannot escape through a symlinked parent");
    }
    std::filesystem::remove(root / "escape", error);
    error.clear();
    std::filesystem::create_directory_symlink(root / "native" / "libfuse",
                                              root / "linked-libfuse", error);
    if (!error) {
        package.foreign.front().resolver = "linked-libfuse";
        const auto linkedRoot = foundation::resolvePackageGraph(
            manifestPath, package, *foundation::parsePackageVersion("0.1.0"),
            foundation::TargetPlatform::Linux, {});
        expect(hasCode(linkedRoot.errors, "FDN4057"),
               "foreign path roots cannot be symlinks even when they stay inside the package");
    }
    std::filesystem::remove_all(root);
    std::filesystem::remove_all(outside);
}

void laterRequirementOnASelectedPackageIsAConflict() {
    auto root = manifest("sample.app", "1.0.0");
    root.dependencies.push_back(dependency("sample.a", "1.0.0"));
    root.dependencies.push_back(dependency("sample.b", "*"));
    auto b = manifest("sample.b", "1.0.0");
    b.dependencies.push_back(dependency("sample.a", "^2.0.0"));
    const std::vector<foundation::PackageCandidate> catalog{
        candidate(manifest("sample.a", "1.0.0"), "sha256:a1"),
        candidate(manifest("sample.a", "2.0.0"), "sha256:a2"), candidate(b, "sha256:b")};
    const auto result = foundation::resolvePackageGraph(
        "foundation.package", root, *foundation::parsePackageVersion("0.1.0"),
        foundation::TargetPlatform::Linux, catalog);
    expect(!result.value.has_value() && hasCode(result.errors, "FDN4052") &&
               result.errors.front().message.find("sample.app -> sample.b -> sample.a") !=
                   std::string::npos,
           "a requirement that rules out an already selected package is reported");
}

void lockedVersionsArePreferredWhileTheyStillFit() {
    auto root = manifest("sample.app", "1.0.0");
    root.dependencies.push_back(dependency("sample.a", "^1.0.0"));
    const std::vector<foundation::PackageCandidate> catalog{
        candidate(manifest("sample.a", "1.0.0"), "sha256:a1"),
        candidate(manifest("sample.a", "1.2.0"), "sha256:a2")};
    const auto sdk = *foundation::parsePackageVersion("0.1.0");
    const auto fresh = foundation::resolvePackageGraph(
        "foundation.package", root, sdk, foundation::TargetPlatform::Linux, catalog);
    expect(fresh.value.has_value() &&
               fresh.value->lock.packages.front().version.string() == "1.2.0",
           "a fresh resolution takes the newest version");
    foundation::PackageLock locked;
    locked.packages.push_back({"sample.a", *foundation::parsePackageVersion("1.0.0"),
                               catalog.front().digest,
                               foundation::PackageLocationKind::Registry, "default"});
    const auto kept = foundation::resolvePackageGraph(
        "foundation.package", root, sdk, foundation::TargetPlatform::Linux, catalog, &locked);
    expect(kept.value.has_value() && kept.value->lock.packages.front().version.string() == "1.0.0",
           "a locked version that still fits is kept");
    auto raised = root;
    raised.dependencies.front() = dependency("sample.a", "^1.1.0");
    const auto moved = foundation::resolvePackageGraph(
        "foundation.package", raised, sdk, foundation::TargetPlatform::Linux, catalog, &locked);
    expect(moved.value.has_value() &&
               moved.value->lock.packages.front().version.string() == "1.2.0",
           "a locked version that no longer fits gives way");
}

} // namespace

int runPackageResolverTests() {
    lockedVersionsArePreferredWhileTheyStillFit();
    laterRequirementOnASelectedPackageIsAConflict();
    resolutionBacktracksAndIsDeterministic();
    targetDependenciesAndConflictsAreChecked();
    packageTargetsLimitResolution();
    cyclesAndSdkMismatchAreRejected();
    languageLevelDoesNotPinTheToolchain();
    cyclesAcrossPreviouslySelectedPackagesAreRejected();
    malformedCatalogCandidateIsRejected();
    testDependenciesAreRootScoped();
    nativeMetadataPinsForeignPathContent();
    return failures;
}
