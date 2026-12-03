#include "foundation/package.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <system_error>

namespace foundation {

namespace {

void addError(std::vector<PackageError> &errors, const std::filesystem::path &path,
              std::string code, std::string message) {
    errors.push_back({path, 1, 1, std::move(code), std::move(message)});
}

bool realDirectory(const std::filesystem::path &path, std::error_code &error) {
    const auto status = std::filesystem::symlink_status(path, error);
    return !error && std::filesystem::is_directory(status) &&
           !std::filesystem::is_symlink(status);
}

} // namespace

PackageParseResult<std::vector<PackageCandidate>>
readLocalPackageRegistry(const std::filesystem::path &registryRoot,
                         std::string_view identity, std::string_view packageName) {
    PackageParseResult<std::vector<PackageCandidate>> result;
    std::error_code error;
    if (!isValidPackageName(identity) || !isValidPackageName(packageName) ||
        !realDirectory(registryRoot, error)) {
        addError(result.errors, registryRoot, "FDN4060",
                 "local registry must have a valid identity, package name, and real root");
        return result;
    }
    const auto packageRoot = registryRoot / std::string(packageName);
    const auto packageStatus = std::filesystem::symlink_status(packageRoot, error);
    if (error == std::errc::no_such_file_or_directory ||
        packageStatus.type() == std::filesystem::file_type::not_found) {
        result.value = std::vector<PackageCandidate>{};
        return result;
    }
    if (error || !std::filesystem::is_directory(packageStatus) ||
        std::filesystem::is_symlink(packageStatus)) {
        addError(result.errors, packageRoot, "FDN4061",
                 "registry package root must be a real directory");
        return result;
    }

    std::vector<PackageCandidate> candidates;
    std::filesystem::directory_iterator iterator(packageRoot, error);
    const std::filesystem::directory_iterator end;
    while (!error && iterator != end) {
        const auto root = iterator->path();
        const auto status = iterator->symlink_status(error);
        if (error) {
            break;
        }
        const auto version = parsePackageVersion(root.filename().string());
        if (!version.has_value() || !std::filesystem::is_directory(status) ||
            std::filesystem::is_symlink(status)) {
            addError(result.errors, root, "FDN4062",
                     "registry entries must be real directories named by semantic version");
            return result;
        }
        const auto manifestStatus =
            std::filesystem::symlink_status(root / "foundation.package", error);
        if (error || !std::filesystem::is_regular_file(manifestStatus) ||
            std::filesystem::is_symlink(manifestStatus)) {
            addError(result.errors, root / "foundation.package", "FDN4063",
                     "registry manifest must be a regular file");
            return result;
        }
        const auto parsed = readPackageManifest(root / "foundation.package");
        if (!parsed.value.has_value()) {
            result.errors.insert(result.errors.end(), parsed.errors.begin(), parsed.errors.end());
            return result;
        }
        if (parsed.value->name != packageName || parsed.value->version != *version) {
            addError(result.errors, root / "foundation.package", "FDN4063",
                     "registry path does not match package manifest identity");
            return result;
        }
        const auto snapshot = inspectPackageSource(root, *parsed.value);
        if (!snapshot.value.has_value()) {
            result.errors.insert(result.errors.end(), snapshot.errors.begin(),
                                 snapshot.errors.end());
            return result;
        }
        candidates.push_back({*parsed.value, snapshot.value->digest,
                              PackageLocationKind::Registry, std::string(identity), root});
        iterator.increment(error);
    }
    if (error) {
        addError(result.errors, packageRoot, "FDN4064", "cannot enumerate local registry");
        return result;
    }
    std::sort(candidates.begin(), candidates.end(), [](const auto &left, const auto &right) {
        return left.manifest.version < right.manifest.version;
    });
    result.value = std::move(candidates);
    return result;
}

PackageParseResult<std::vector<PackageRegistryRoot>>
readConfiguredPackageRegistries(const std::filesystem::path &home) {
    PackageParseResult<std::vector<PackageRegistryRoot>> result;
    const auto path = home / "registries.conf";
    std::error_code error;
    const auto status = std::filesystem::symlink_status(path, error);
    if (error == std::errc::no_such_file_or_directory ||
        (!error && status.type() == std::filesystem::file_type::not_found)) {
        result.value = std::vector<PackageRegistryRoot>{};
        return result;
    }
    if (error || !std::filesystem::is_regular_file(status) ||
        std::filesystem::is_symlink(status)) {
        addError(result.errors, path, "FDN4131", "registry configuration must be a regular file");
        return result;
    }
    std::ifstream input(path, std::ios::binary);
    std::ostringstream contents;
    contents << input.rdbuf();
    if (!input && !input.eof()) {
        addError(result.errors, path, "FDN4131", "cannot read registry configuration");
        return result;
    }
    std::vector<PackageRegistryRoot> registries;
    std::istringstream lines(contents.str());
    std::string line;
    std::size_t number = 0;
    auto formatSeen = false;
    while (std::getline(lines, line)) {
        ++number;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line.front() == '#') {
            continue;
        }
        if (!formatSeen) {
            if (line != "format foundation.registries/v1") {
                result.errors.push_back({path, number, 1, "FDN4131",
                                         "registry configuration must start with "
                                         "format foundation.registries/v1"});
                return result;
            }
            formatSeen = true;
            continue;
        }
        const auto first = line.find(' ');
        const auto second = first == std::string::npos ? first : line.find(' ', first + 1);
        if (first == std::string::npos || second == std::string::npos ||
            line.substr(0, first) != "registry" || second + 1 >= line.size()) {
            result.errors.push_back({path, number, 1, "FDN4131",
                                     "registry entries are written as "
                                     "registry <identity> <location>"});
            return result;
        }
        const auto identity = line.substr(first + 1, second - first - 1);
        const auto location = line.substr(second + 1);
        if (!isValidPackageName(identity)) {
            result.errors.push_back(
                {path, number, 1, "FDN4131", "registry identity " + identity + " is invalid"});
            return result;
        }
        if (location.starts_with("https://") || location.starts_with("http://")) {
            result.errors.push_back({path, number, 1, "FDN4131",
                                     "registry " + identity +
                                         " uses a URL; this compiler reads directory "
                                         "registries only"});
            return result;
        }
        const std::filesystem::path root{location};
        if (!root.is_absolute()) {
            result.errors.push_back({path, number, 1, "FDN4131",
                                     "registry " + identity +
                                         " must name an absolute directory"});
            return result;
        }
        const auto duplicate = std::any_of(
            registries.begin(), registries.end(),
            [&](const auto &registry) { return registry.identity == identity; });
        if (duplicate) {
            result.errors.push_back(
                {path, number, 1, "FDN4131", "registry " + identity + " is configured twice"});
            return result;
        }
        registries.push_back({identity, root});
    }
    result.value = std::move(registries);
    return result;
}

std::vector<PackageRegistryRoot>
mergeConfiguredPackageRegistries(std::span<const PackageRegistryRoot> explicitRegistries,
                                 std::span<const PackageRegistryRoot> configured) {
    std::vector<PackageRegistryRoot> merged(explicitRegistries.begin(), explicitRegistries.end());
    for (const auto &registry : configured) {
        const auto present =
            std::any_of(merged.begin(), merged.end(), [&](const auto &existing) {
                return existing.identity == registry.identity;
            });
        if (!present) {
            merged.push_back(registry);
        }
    }
    return merged;
}

PackageParseResult<std::filesystem::path>
provideLockedPackage(const std::filesystem::path &storeRoot, const LockedPackage &package,
                     std::span<const PackageRegistryRoot> registries, bool offline,
                     bool &installed) {
    installed = false;
    auto verified = verifyPackageInCache(storeRoot, package);
    if (verified.value.has_value()) {
        return verified;
    }
    const auto absent = std::all_of(verified.errors.begin(), verified.errors.end(),
                                    [](const auto &error) { return error.code == "FDN4070"; });
    if (!absent) {
        return verified;
    }
    PackageParseResult<std::filesystem::path> result;
    if (offline) {
        addError(result.errors, storeRoot, "FDN4130",
                 "locked package " + package.name + " " + package.version.string() + " (" +
                     package.digest + ") is not in the package store and --offline "
                                      "forbids registry access");
        return result;
    }
    const auto registry =
        std::find_if(registries.begin(), registries.end(),
                     [&](const auto &candidate) { return candidate.identity == package.location; });
    if (registry == registries.end()) {
        return verified;
    }
    auto releases = readLocalPackageRegistry(registry->root, package.location, package.name);
    if (!releases.value.has_value()) {
        result.errors = std::move(releases.errors);
        return result;
    }
    const auto release =
        std::find_if(releases.value->begin(), releases.value->end(), [&](const auto &candidate) {
            return candidate.manifest.version == package.version;
        });
    if (release == releases.value->end()) {
        addError(result.errors, registry->root, "FDN4070",
                 "locked package " + package.name + " " + package.version.string() +
                     " is not in registry " + package.location);
        return result;
    }
    if (release->digest != package.digest) {
        addError(result.errors, release->root, "FDN4072",
                 "registry release " + package.name + " " + package.version.string() +
                     " does not match the locked digest");
        return result;
    }
    auto stored = installPackageInCache(storeRoot, *release);
    installed = stored.value.has_value();
    return stored;
}

} // namespace foundation
