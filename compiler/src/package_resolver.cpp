#include "foundation/package.hpp"

#include "foundation/sha256.hpp"

#include <algorithm>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <tuple>
#include <utility>

namespace foundation {

namespace {

constexpr std::size_t maxResolvedPackages = 4096;
constexpr std::size_t maxCatalogCandidates = 65536;
constexpr std::size_t maxDependencyDepth = 256;

bool digestHex(std::string_view digest) {
    if (digest.size() != 71 || !digest.starts_with("sha256:")) {
        return false;
    }
    return std::all_of(digest.begin() + 7, digest.end(), [](const auto byte) {
        return (byte >= '0' && byte <= '9') || (byte >= 'a' && byte <= 'f');
    });
}

struct Constraint {
    PackageDependency dependency;
    std::vector<std::string> path;
};

struct SolverState {
    const PackageLock *preferred{};
    std::map<std::string, std::vector<Constraint>> constraints;
    std::map<std::string, std::size_t> selected;
    std::set<std::tuple<std::string, std::string, PackageDependencyScope>> edges;
};

struct Failure {
    std::string code;
    std::string message;
};

bool active(const PackageDependency &dependency, TargetPlatform target) {
    return !dependency.target.has_value() || targetSelected(*dependency.target, target);
}

std::string nativeDigest(const PackageManifest &manifest, TargetPlatform target) {
    std::ostringstream descriptor;
    descriptor << "foundation.native-library/v1\n"
               << manifest.nativeName.value_or(manifest.name) << '\n'
               << (manifest.nativeSOVersion.has_value()
                       ? std::to_string(*manifest.nativeSOVersion)
                       : "-")
               << '\n' << targetPlatformName(target) << '\n';
    return "sha256:" + sha256Hex(descriptor.str());
}

std::string locationName(PackageLocationKind kind) {
    switch (kind) {
    case PackageLocationKind::Path:
        return "path";
    case PackageLocationKind::Registry:
        return "registry";
    case PackageLocationKind::Sdk:
        return "sdk";
    }
    return "registry";
}

std::string pathText(const std::vector<std::string> &path) {
    std::string result;
    for (const auto &part : path) {
        if (!result.empty()) {
            result += " -> ";
        }
        result += part;
    }
    return result;
}

bool matches(const PackageCandidate &candidate, const std::vector<Constraint> &constraints,
             const PackageVersion &sdk) {
    if (!packageSdkAccepts(candidate.manifest.sdk, sdk)) {
        return false;
    }
    return std::all_of(constraints.begin(), constraints.end(), [&](const auto &constraint) {
        const auto &dependency = constraint.dependency;
        return dependency.requirement.accepts(candidate.manifest.version) &&
               dependency.kind == candidate.kind && dependency.location == candidate.location;
    });
}

void rememberFailure(std::optional<Failure> &failure, std::string code, std::string message) {
    if (!failure.has_value()) {
        failure = Failure{std::move(code), std::move(message)};
    }
}

std::string conflictMessage(std::string_view name,
                            const std::vector<Constraint> &constraints) {
    std::ostringstream output;
    output << "cannot resolve package " << name;
    for (const auto &constraint : constraints) {
        output << "; " << pathText(constraint.path) << " requires "
               << constraint.dependency.requirement.string() << " from "
               << locationName(constraint.dependency.kind) << ' '
               << constraint.dependency.location;
    }
    return output.str();
}

std::optional<std::vector<std::string>> dependencyCycle(
    const std::set<std::tuple<std::string, std::string, PackageDependencyScope>> &edges) {
    std::map<std::string, std::vector<std::string>> graph;
    for (const auto &[parent, dependency, scope] : edges) {
        static_cast<void>(scope);
        graph[parent].push_back(dependency);
        graph.try_emplace(dependency);
    }
    std::map<std::string, unsigned char> state;
    std::vector<std::string> stack;
    std::optional<std::vector<std::string>> result;
    std::function<bool(const std::string &)> visit = [&](const auto &name) {
        state[name] = 1;
        stack.push_back(name);
        for (const auto &dependency : graph[name]) {
            if (state[dependency] == 0 && visit(dependency)) {
                return true;
            }
            if (state[dependency] == 1) {
                const auto start = std::find(stack.begin(), stack.end(), dependency);
                result = std::vector<std::string>(start, stack.end());
                result->push_back(dependency);
                return true;
            }
        }
        stack.pop_back();
        state[name] = 2;
        return false;
    };
    for (const auto &[name, dependencies] : graph) {
        static_cast<void>(dependencies);
        if (state[name] == 0 && visit(name)) {
            break;
        }
    }
    return result;
}

bool solve(const std::vector<PackageCandidate> &catalog, const PackageVersion &sdk,
           TargetPlatform target, SolverState &state, std::optional<Failure> &failure) {
    auto unresolved = state.constraints.end();
    for (auto candidate = state.constraints.begin(); candidate != state.constraints.end();
         ++candidate) {
        if (!state.selected.contains(candidate->first)) {
            unresolved = candidate;
            break;
        }
    }
    if (unresolved == state.constraints.end()) {
        const auto cycle = dependencyCycle(state.edges);
        if (cycle.has_value()) {
            rememberFailure(failure, "FDN4054",
                            "package dependency cycle: " + pathText(*cycle));
            return false;
        }
        return true;
    }
    if (state.selected.size() == maxResolvedPackages) {
        rememberFailure(failure, "FDN4055", "package graph exceeds 4096 packages");
        return false;
    }

    std::vector<std::size_t> choices;
    std::optional<std::size_t> unsupported;
    for (std::size_t index = 0; index < catalog.size(); ++index) {
        if (catalog[index].manifest.name != unresolved->first ||
            !matches(catalog[index], unresolved->second, sdk)) {
            continue;
        }
        if (packageSupportsTarget(catalog[index].manifest, target)) {
            choices.push_back(index);
        } else if (!unsupported.has_value() ||
                   catalog[*unsupported].manifest.version < catalog[index].manifest.version) {
            unsupported = index;
        }
    }
    const auto locked = [&](const PackageCandidate &candidate) {
        if (state.preferred == nullptr) {
            return false;
        }
        return std::any_of(state.preferred->packages.begin(), state.preferred->packages.end(),
                           [&](const auto &package) {
                               return package.name == candidate.manifest.name &&
                                      package.version == candidate.manifest.version &&
                                      package.digest == candidate.digest &&
                                      package.kind == candidate.kind &&
                                      package.location == candidate.location;
                           });
    };
    std::sort(choices.begin(), choices.end(), [&](const auto left, const auto right) {
        const auto &leftCandidate = catalog[left];
        const auto &rightCandidate = catalog[right];
        const auto leftLocked = locked(leftCandidate);
        if (leftLocked != locked(rightCandidate)) {
            return leftLocked;
        }
        if (leftCandidate.manifest.version != rightCandidate.manifest.version) {
            return leftCandidate.manifest.version > rightCandidate.manifest.version;
        }
        return std::tie(leftCandidate.location, leftCandidate.digest) <
               std::tie(rightCandidate.location, rightCandidate.digest);
    });
    if (choices.empty() && unsupported.has_value()) {
        const auto origin = std::min_element(
            unresolved->second.begin(), unresolved->second.end(),
            [](const auto &left, const auto &right) { return left.path < right.path; });
        const auto error = unsupportedPackageTarget({}, catalog[*unsupported].manifest, target,
                                                    pathText(origin->path));
        rememberFailure(failure, error.code, error.message);
        return false;
    }
    if (choices.empty()) {
        rememberFailure(failure, "FDN4052",
                        conflictMessage(unresolved->first, unresolved->second));
        return false;
    }

    const auto origin = std::min_element(
        unresolved->second.begin(), unresolved->second.end(), [](const auto &left,
                                                                 const auto &right) {
            return left.path < right.path;
        });
    for (const auto choice : choices) {
        auto next = state;
        next.selected.emplace(unresolved->first, choice);
        auto valid = true;
        for (const auto &dependency : catalog[choice].manifest.dependencies) {
            if (!active(dependency, target) ||
                dependency.scope != PackageDependencyScope::Runtime) {
                continue;
            }
            auto path = origin->path;
            if (path.size() == maxDependencyDepth) {
                rememberFailure(failure, "FDN4055",
                                "package graph exceeds dependency depth 256");
                valid = false;
                break;
            }
            if (std::find(path.begin(), path.end(), dependency.name) != path.end()) {
                path.push_back(dependency.name);
                rememberFailure(failure, "FDN4054",
                                "package dependency cycle: " + pathText(path));
                valid = false;
                break;
            }
            path.push_back(dependency.name);
            next.constraints[dependency.name].push_back({dependency, std::move(path)});
            next.edges.emplace(unresolved->first, dependency.name,
                               PackageDependencyScope::Runtime);
        }
        if (!valid) {
            continue;
        }
        for (const auto &[name, selected] : next.selected) {
            if (!matches(catalog[selected], next.constraints[name], sdk)) {
                rememberFailure(failure, "FDN4052",
                                conflictMessage(name, next.constraints[name]));
                valid = false;
                break;
            }
        }
        if (valid && solve(catalog, sdk, target, next, failure)) {
            state = std::move(next);
            return true;
        }
    }
    return false;
}

} // namespace

std::vector<PackageError>
lockRootPackageMetadata(PackageLock &lock, const PackageManifest &manifest,
                        TargetPlatform target,
                        const std::filesystem::path &rootManifestPath) {
    std::vector<PackageError> errors;
    lock.nativeLibrary.reset();
    lock.foreign.clear();
    if (manifest.nativeLibrary) {
        lock.nativeLibrary = LockedNativeLibrary{
            manifest.nativeName.value_or(manifest.name), manifest.nativeSOVersion,
            nativeDigest(manifest, target)};
    }
    for (const auto &foreign : manifest.foreign) {
        if (foreign.kind != "path") {
            errors.push_back({rootManifestPath, 1, 1, "FDN4057",
                              "foreign resolver kind " + foreign.kind +
                                  " is not supported; Foundation 1.0 accepts path resolvers"});
            continue;
        }
        std::error_code error;
        const auto unresolvedPath = rootManifestPath.parent_path() / foreign.resolver;
        auto current = rootManifestPath.parent_path();
        auto containsSymlink = false;
        for (const auto &part : std::filesystem::path(foreign.resolver)) {
            current /= part;
            const auto status = std::filesystem::symlink_status(current, error);
            if (error || std::filesystem::is_symlink(status)) {
                containsSymlink = true;
                break;
            }
        }
        if (containsSymlink) {
            errors.push_back({unresolvedPath, 1, 1, "FDN4057",
                              "foreign path source cannot use symlinked path components"});
            continue;
        }
        const auto projectRoot = std::filesystem::canonical(
            rootManifestPath.parent_path(), error);
        const auto sourcePath = std::filesystem::canonical(
            unresolvedPath, error);
        const auto relative = error ? std::filesystem::path{} :
                                      sourcePath.lexically_relative(projectRoot);
        if (error || relative.empty() || relative.is_absolute() ||
            *relative.begin() == "..") {
            errors.push_back({rootManifestPath, 1, 1, "FDN4057",
                              "foreign path source must stay inside the package root"});
            continue;
        }
        const auto source = inspectForeignSource(sourcePath);
        if (!source.value.has_value()) {
            errors.insert(errors.end(), source.errors.begin(), source.errors.end());
            continue;
        }
        lock.foreign.push_back({foreign.ecosystem, foreign.identifier, foreign.version,
                                foreign.kind, foreign.resolver, source.value->digest});
    }
    std::sort(lock.foreign.begin(), lock.foreign.end(), [](const auto &left,
                                                           const auto &right) {
        return std::tie(left.ecosystem, left.identifier, left.version, left.kind,
                        left.resolver, left.digest) <
               std::tie(right.ecosystem, right.identifier, right.version, right.kind,
                        right.resolver, right.digest);
    });
    return errors;
}

PackageParseResult<PackageResolution>
resolvePackageGraph(const std::filesystem::path &rootManifestPath,
                    const PackageManifest &root, const PackageVersion &sdk,
                    TargetPlatform target, std::span<const PackageCandidate> inputCatalog,
                    const PackageLock *preferred) {
    PackageParseResult<PackageResolution> result;
    if (!packageSdkAccepts(root.sdk, sdk)) {
        result.errors.push_back({rootManifestPath, 1, 1, "FDN4050",
                                 "SDK " + sdk.string() + " does not satisfy root requirement " +
                                     root.sdk.string()});
        return result;
    }
    if (!packageSupportsTarget(root, target)) {
        result.errors.push_back(unsupportedPackageTarget(rootManifestPath, root, target));
        return result;
    }
    if (inputCatalog.size() > maxCatalogCandidates) {
        result.errors.push_back({rootManifestPath, 1, 1, "FDN4055",
                                 "package catalog exceeds 65536 candidates"});
        return result;
    }

    std::vector<PackageCandidate> catalog(inputCatalog.begin(), inputCatalog.end());
    const auto invalid = std::find_if(catalog.begin(), catalog.end(), [](const auto &candidate) {
        return candidate.manifest.name.empty() || !digestHex(candidate.digest) ||
               candidate.location.empty();
    });
    if (invalid != catalog.end()) {
        result.errors.push_back({rootManifestPath, 1, 1, "FDN4051",
                                 "invalid package candidate " + invalid->manifest.name});
        return result;
    }
    std::sort(catalog.begin(), catalog.end(), [](const auto &left, const auto &right) {
        return std::tie(left.manifest.name, left.manifest.version, left.kind, left.location,
                        left.digest) <
               std::tie(right.manifest.name, right.manifest.version, right.kind,
                        right.location, right.digest);
    });
    const auto duplicate = std::adjacent_find(catalog.begin(), catalog.end(),
                                              [](const auto &left, const auto &right) {
        return left.manifest.name == right.manifest.name &&
               left.manifest.version == right.manifest.version &&
               left.kind == right.kind && left.location == right.location;
    });
    if (duplicate != catalog.end()) {
        result.errors.push_back(
            {rootManifestPath, 1, 1, "FDN4053",
             "duplicate package candidate " + duplicate->manifest.name + ' ' +
                 duplicate->manifest.version.string() + " from " +
                 locationName(duplicate->kind) + ' ' + duplicate->location});
        return result;
    }

    SolverState state;
    state.preferred = preferred;
    for (const auto &dependency : root.dependencies) {
        if (!active(dependency, target) ||
            dependency.scope == PackageDependencyScope::Generator) {
            continue;
        }
        state.constraints[dependency.name].push_back(
            {dependency, {root.name, dependency.name}});
        state.edges.emplace(root.name, dependency.name, dependency.scope);
    }
    std::optional<Failure> failure;
    if (!solve(catalog, sdk, target, state, failure)) {
        const auto &resolvedFailure = *failure;
        result.errors.push_back(
            {rootManifestPath, 1, 1, resolvedFailure.code, resolvedFailure.message});
        return result;
    }

    PackageResolution resolution;
    resolution.lock.rootName = root.name;
    resolution.lock.rootVersion = root.version;
    resolution.lock.target = target;
    result.errors = lockRootPackageMetadata(resolution.lock, root, target,
                                            rootManifestPath);
    if (!result.errors.empty()) {
        return result;
    }
    for (const auto &[name, index] : state.selected) {
        const auto &candidate = catalog[index];
        resolution.lock.packages.push_back({name, candidate.manifest.version, candidate.digest,
                                            candidate.kind, candidate.location});
        resolution.packages.push_back(candidate);
    }
    for (const auto &[parent, dependency, scope] : state.edges) {
        resolution.lock.edges.push_back({parent, dependency, scope});
    }
    result.value = std::move(resolution);
    return result;
}

} // namespace foundation
