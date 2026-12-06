#include "foundation/driver.hpp"
#include "foundation/package.hpp"
#include "foundation/package_cli.hpp"

#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

void printUsage(std::ostream& output) {
    output << "usage:\n"
           << "  foundationc check <source-or-project> [--target <platform>]\n"
           << "  foundationc lint <source-or-project> [--profile <valid|standard|strict>]"
              " [--rule <FCSCODE=off|warning|error>]\n"
           << "  foundationc format <source>\n"
           << "  foundationc format --check <source-or-project>\n"
           << "  foundationc format --write <source-or-project>\n"
           << "  foundationc imports <source>\n"
           << "  foundationc imports --check <source-or-project>\n"
           << "  foundationc imports --write <source-or-project>\n"
           << "  foundationc emit-c <source-or-project> -o <output.c>"
              " [--target <platform>]\n"
           << "  foundationc emit-c-header <source-or-project> -o <output.h>"
              " [--target <platform>]\n"
           << "  foundationc emit-llvm <source-or-project> -o <output.ll> [<target-option>]...\n"
           << "  foundationc emit-metadata <source-or-project> -o <output.json>"
              " [--target <platform>]\n"
           << "  foundationc emit-pii <project> -o <output.json> [<target-option>]...\n"
           << "  foundationc emit-fsm <source-or-project> -o <output>"
              " --format <mermaid|graphviz> [--machine <name>]\n"
           << "  foundationc documentation <source-or-project> -o <output.md>"
              " [--target <platform>]\n"
           << "  foundationc emit-app-plan <source-or-project> -o <output.json>\n"
           << "  foundationc emit-openapi <source-or-project> -o <output.json>"
              " [--title <title>] [--version <version>]\n"
           << "  foundationc emit-app-host <source-or-project> -o <output.fn>\n"
           << "  foundationc build <source-or-project> -o <executable>"
              " [--backend <llvm|c>] [--native <input>] [--native-link <library>]..."
              " [<target-option>]...\n"
           << "  foundationc build-library <project> -o <directory>"
              " --kind <static|shared> [--pic] [--backend <llvm|c>]"
              " [--native <input>]... [<target-option>]...\n"
           << "  foundationc run <source-or-project> [--backend <llvm|c>]"
              " [--native <input>] [--native-link <library>]... [<target-option>]..."
              " [-- <argument>...]\n"
           << "  foundationc test <source-or-project> [--backend <llvm|c>]"
              " [--native <input>] [--native-link <library>]... [<target-option>]..."
              " [--no-run -o <directory>]\n"
           << "  foundationc package "
              "<init|resolve|fetch|requirements|locked|select|check|verify|inspect|snapshot|prune|export> "
              "...\n"
           << "  foundationc version\n"
           << "target options:\n"
           << "  --target <platform-or-llvm-triple> --triple <llvm-triple> --cpu <name>"
              " --features <list> --sysroot <directory> --cc <clang>\n";
}

enum class TargetOptionStatus {
    Other,
    Accepted,
    Rejected,
};

// Reads one target option. Each option may appear once; `--target` takes a platform name or, when
// the value contains a hyphen, an LLVM triple that is the same as `--triple`.
TargetOptionStatus parseTargetOption(std::string_view option, std::string_view value,
                                     foundation::TargetOptions& target) {
    if (option == "--target") {
        if (value == "six") {
            if (target.platform.has_value()) {
                return TargetOptionStatus::Rejected;
            }
            target.platform = foundation::TargetPlatform::Freestanding;
            target.sixNative = true;
            return TargetOptionStatus::Accepted;
        }
        if (const auto platform = foundation::parseTargetPlatform(value); platform.has_value()) {
            if (target.platform.has_value()) {
                return TargetOptionStatus::Rejected;
            }
            target.platform = *platform;
            return TargetOptionStatus::Accepted;
        }
        if (value.find('-') == std::string_view::npos || target.triple.has_value()) {
            return TargetOptionStatus::Rejected;
        }
        target.triple = std::string(value);
        return TargetOptionStatus::Accepted;
    }
    const auto assign = [&](auto& slot) {
        if (slot.has_value()) {
            return TargetOptionStatus::Rejected;
        }
        slot = std::string(value);
        return TargetOptionStatus::Accepted;
    };
    if (option == "--triple") {
        return assign(target.triple);
    }
    if (option == "--cpu") {
        return assign(target.cpu);
    }
    if (option == "--features") {
        return assign(target.features);
    }
    if (option == "--sysroot") {
        if (target.sysroot.has_value()) {
            return TargetOptionStatus::Rejected;
        }
        target.sysroot = std::filesystem::path(value);
        return TargetOptionStatus::Accepted;
    }
    if (option == "--cc") {
        if (target.cCompiler.has_value()) {
            return TargetOptionStatus::Rejected;
        }
        target.cCompiler = std::filesystem::path(value);
        return TargetOptionStatus::Accepted;
    }
    return TargetOptionStatus::Other;
}

// A platform without a triple names the host, and the freestanding platform always needs a
// triple.
bool targetOptionsComplete(const foundation::TargetOptions& target) {
    if (target.triple.has_value() || !target.platform.has_value()) {
        return true;
    }
    return *target.platform != foundation::TargetPlatform::Freestanding &&
           *target.platform == foundation::hostTargetPlatform();
}

bool parseLintArguments(int argc, char** argv,
                        std::optional<foundation::CodeStandardProfile>& profile,
                        std::vector<foundation::CodeStandardRuleSetting>& settings) {
    for (auto index = 3; index < argc; index += 2) {
        if (index + 1 >= argc) {
            return false;
        }
        const std::string_view option = argv[index];
        const std::string_view value = argv[index + 1];
        if (option == "--profile" && !profile.has_value()) {
            profile = foundation::parseCodeStandardProfile(value);
            if (!profile.has_value()) {
                return false;
            }
            continue;
        }
        if (option == "--rule") {
            const auto separator = value.find('=');
            if (separator == std::string_view::npos || separator <= 3 ||
                !foundation::configurableCodeStandardRule(value.substr(0, separator))) {
                return false;
            }
            const auto severity =
                foundation::parseCodeStandardSeverity(value.substr(separator + 1));
            if (!severity.has_value()) {
                return false;
            }
            settings.push_back({std::string(value.substr(0, separator)), *severity});
            continue;
        }
        return false;
    }
    return true;
}

bool outputArgumentsAreValid(int argc, char** argv) {
    return argc == 5 && std::string_view(argv[3]) == "-o";
}

std::optional<foundation::TargetPlatform> parseTargetArguments(int argc, char** argv, int start) {
    if (argc == start) {
        return foundation::hostTargetPlatform();
    }
    if (argc != start + 2 || std::string_view(argv[start]) != "--target") {
        return std::nullopt;
    }
    return foundation::parseTargetPlatform(argv[start + 1]);
}

std::optional<foundation::TargetPlatform> parseOutputTargetArguments(int argc, char** argv) {
    if (argc < 5 || std::string_view(argv[3]) != "-o") {
        return std::nullopt;
    }
    return parseTargetArguments(argc, argv, 5);
}

bool parseOpenAPIArguments(int argc, char** argv, std::optional<std::string>& title,
                           std::optional<std::string>& version) {
    if (argc < 5 || std::string_view(argv[3]) != "-o") {
        return false;
    }
    for (auto index = 5; index < argc; index += 2) {
        if (index + 1 >= argc) {
            return false;
        }
        const std::string_view option = argv[index];
        if (option == "--title" && !title.has_value()) {
            title = argv[index + 1];
        } else if (option == "--version" && !version.has_value()) {
            version = argv[index + 1];
        } else {
            return false;
        }
    }
    return true;
}

bool parseStateMachineArguments(int argc, char** argv, std::optional<std::string>& machine,
                                foundation::StateMachineDiagramFormat& format) {
    if (argc < 7 || std::string_view(argv[3]) != "-o") {
        return false;
    }
    auto formatSeen = false;
    for (auto index = 5; index < argc; index += 2) {
        if (index + 1 >= argc) {
            return false;
        }
        const std::string_view option = argv[index];
        const std::string_view value = argv[index + 1];
        if (option == "--machine" && !machine.has_value()) {
            machine = value;
        } else if (option == "--format" && !formatSeen) {
            if (value == "mermaid") {
                format = foundation::StateMachineDiagramFormat::Mermaid;
            } else if (value == "graphviz") {
                format = foundation::StateMachineDiagramFormat::Graphviz;
            } else {
                return false;
            }
            formatSeen = true;
        } else {
            return false;
        }
    }
    return formatSeen;
}

bool validNativeLink(std::string_view value) {
    if (value.empty())
        return false;
    for (const auto character : value) {
        if (!((character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
              (character >= '0' && character <= '9') || character == '_')) {
            return false;
        }
    }
    return true;
}

bool parseTestArguments(int argc, char** argv, int start,
                        std::vector<std::filesystem::path>& inputs,
                        std::vector<std::string>& links, foundation::BackendKind& backend,
                        foundation::TargetOptions& target,
                        std::optional<std::filesystem::path>& noRunOutput) {
    auto backendSeen = false;
    auto noRun = false;
    for (auto index = start; index < argc; index += 2) {
        const std::string_view option = argv[index];
        if (option == "--no-run" && !noRun) {
            noRun = true;
            --index;
            continue;
        }
        if (index + 1 >= argc) {
            return false;
        }
        const auto targetStatus = parseTargetOption(option, argv[index + 1], target);
        if (targetStatus == TargetOptionStatus::Rejected) {
            return false;
        }
        if (targetStatus == TargetOptionStatus::Accepted) {
            continue;
        }
        if (option == "-o" && !noRunOutput.has_value()) {
            noRunOutput = std::filesystem::path(argv[index + 1]);
        } else if (option == "--native") {
            inputs.emplace_back(argv[index + 1]);
        } else if (option == "--native-link" && validNativeLink(argv[index + 1])) {
            links.emplace_back(argv[index + 1]);
        } else if (option == "--backend" && !backendSeen) {
            const auto parsed = foundation::parseBackendKind(argv[index + 1]);
            if (!parsed.has_value()) {
                return false;
            }
            backend = *parsed;
            backendSeen = true;
        } else {
            return false;
        }
    }
    return noRun == noRunOutput.has_value() && targetOptionsComplete(target);
}

bool parseBuildArguments(int argc, char** argv, int start, std::filesystem::path& output,
                         std::vector<std::filesystem::path>& nativeInputs,
                         std::vector<std::string>& nativeLinks, foundation::BackendKind& backend,
                         foundation::TargetOptions& target) {
    auto outputSeen = false;
    auto backendSeen = false;
    for (auto index = start; index < argc; index += 2) {
        if (index + 1 >= argc) {
            return false;
        }
        const std::string_view option = argv[index];
        const auto targetStatus = parseTargetOption(option, argv[index + 1], target);
        if (targetStatus == TargetOptionStatus::Rejected) {
            return false;
        }
        if (targetStatus == TargetOptionStatus::Accepted) {
            continue;
        }
        if (option == "-o" && !outputSeen) {
            output = argv[index + 1];
            outputSeen = true;
        } else if (option == "--native") {
            nativeInputs.emplace_back(argv[index + 1]);
        } else if (option == "--native-link" && validNativeLink(argv[index + 1])) {
            nativeLinks.emplace_back(argv[index + 1]);
        } else if (option == "--backend" && !backendSeen) {
            const auto parsed = foundation::parseBackendKind(argv[index + 1]);
            if (!parsed.has_value()) {
                return false;
            }
            backend = *parsed;
            backendSeen = true;
        } else {
            return false;
        }
    }
    return outputSeen && targetOptionsComplete(target);
}

bool parseOutputTargetOptions(int argc, char** argv, foundation::TargetOptions& target) {
    if (argc < 5 || std::string_view(argv[3]) != "-o") {
        return false;
    }
    for (auto index = 5; index < argc; index += 2) {
        if (index + 1 >= argc ||
            parseTargetOption(argv[index], argv[index + 1], target) !=
                TargetOptionStatus::Accepted) {
            return false;
        }
    }
    return targetOptionsComplete(target);
}

bool parseLibraryArguments(int argc, char** argv, int start, std::filesystem::path& output,
                           foundation::LibraryKind& kind,
                           std::vector<std::filesystem::path>& nativeInputs,
                           foundation::BackendKind& backend, bool& positionIndependent,
                           foundation::TargetOptions& target) {
    auto outputSeen = false;
    auto kindSeen = false;
    auto backendSeen = false;
    auto picSeen = false;
    for (auto index = start; index < argc;) {
        const std::string_view option = argv[index];
        if (option == "--pic" && !picSeen) {
            positionIndependent = true;
            picSeen = true;
            ++index;
            continue;
        }
        if (index + 1 >= argc) {
            return false;
        }
        const std::string_view value = argv[index + 1];
        const auto targetStatus = parseTargetOption(option, value, target);
        if (targetStatus == TargetOptionStatus::Rejected) {
            return false;
        }
        if (targetStatus == TargetOptionStatus::Accepted) {
            index += 2;
            continue;
        }
        if (option == "-o" && !outputSeen) {
            output = value;
            outputSeen = true;
        } else if (option == "--kind" && !kindSeen) {
            if (value == "static") {
                kind = foundation::LibraryKind::Static;
            } else if (value == "shared") {
                kind = foundation::LibraryKind::Shared;
            } else {
                return false;
            }
            kindSeen = true;
        } else if (option == "--native") {
            nativeInputs.emplace_back(value);
        } else if (option == "--backend" && !backendSeen) {
            const auto parsed = foundation::parseBackendKind(value);
            if (!parsed.has_value()) {
                return false;
            }
            backend = *parsed;
            backendSeen = true;
        } else {
            return false;
        }
        index += 2;
    }
    const auto freestanding = target.platform == foundation::TargetPlatform::Freestanding;
    if (!outputSeen || !kindSeen || !targetOptionsComplete(target) ||
        (freestanding && kind != foundation::LibraryKind::Static)) {
        return false;
    }
    return !positionIndependent || kind != foundation::LibraryKind::Shared || freestanding;
}

bool parseRunArguments(int argc, char** argv, int start,
                       std::vector<std::filesystem::path>& nativeInputs,
                       std::vector<std::string>& nativeLinks, std::vector<std::string>& arguments,
                       foundation::BackendKind& backend, foundation::TargetOptions& target) {
    auto index = start;
    auto backendSeen = false;
    while (index < argc) {
        const std::string_view value = argv[index];
        if (value == "--") {
            ++index;
            while (index < argc) {
                arguments.emplace_back(argv[index]);
                ++index;
            }
            return targetOptionsComplete(target);
        }
        if (index + 1 >= argc) {
            return false;
        }
        const auto targetStatus = parseTargetOption(value, argv[index + 1], target);
        if (targetStatus == TargetOptionStatus::Rejected) {
            return false;
        }
        if (targetStatus == TargetOptionStatus::Accepted) {
            index += 2;
            continue;
        }
        if (value == "--native") {
            nativeInputs.emplace_back(argv[index + 1]);
        } else if (value == "--native-link" && validNativeLink(argv[index + 1])) {
            nativeLinks.emplace_back(argv[index + 1]);
        } else if (value == "--backend" && !backendSeen) {
            const auto parsed = foundation::parseBackendKind(argv[index + 1]);
            if (!parsed.has_value()) {
                return false;
            }
            backend = *parsed;
            backendSeen = true;
        } else {
            return false;
        }
        index += 2;
    }
    return targetOptionsComplete(target);
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 2) {
        const std::string_view command = argv[1];
        if (command == "version" || command == "--version") {
            std::cout << "foundationc " << foundation::packageSdkVersion().string() << '\n';
            return 0;
        }
        if (command == "help" || command == "--help" || command == "-h") {
            printUsage(std::cout);
            return 0;
        }
    }

    if (argc >= 2) {
        const std::string_view command = argv[1];
        if (command == "package") {
            return foundation::runPackageCommand(argc, argv);
        }
        if (command == "check" && argc >= 3) {
            const auto target = parseTargetArguments(argc, argv, 3);
            if (!target.has_value()) {
                printUsage(std::cerr);
                return 2;
            }
            return foundation::checkFile(std::filesystem::path(argv[2]), *target);
        }
        if (command == "lint" && argc >= 3) {
            std::optional<foundation::CodeStandardProfile> profile;
            std::vector<foundation::CodeStandardRuleSetting> settings;
            if (!parseLintArguments(argc, argv, profile, settings)) {
                printUsage(std::cerr);
                return 2;
            }
            return foundation::lintFile(std::filesystem::path(argv[2]), profile, settings);
        }
        if (command == "format" && argc == 3) {
            return foundation::formatPath(std::filesystem::path(argv[2]),
                                          foundation::FormatMode::Stdout);
        }
        if (command == "format" && argc == 4) {
            const std::string_view mode = argv[2];
            if (mode == "--check") {
                return foundation::formatPath(std::filesystem::path(argv[3]),
                                              foundation::FormatMode::Check);
            }
            if (mode == "--write") {
                return foundation::formatPath(std::filesystem::path(argv[3]),
                                              foundation::FormatMode::Write);
            }
        }
        if (command == "imports" && argc == 3) {
            return foundation::organizeImportsPath(std::filesystem::path(argv[2]),
                                                   foundation::FormatMode::Stdout);
        }
        if (command == "imports" && argc == 4) {
            const std::string_view mode = argv[2];
            if (mode == "--check") {
                return foundation::organizeImportsPath(std::filesystem::path(argv[3]),
                                                       foundation::FormatMode::Check);
            }
            if (mode == "--write") {
                return foundation::organizeImportsPath(std::filesystem::path(argv[3]),
                                                       foundation::FormatMode::Write);
            }
        }
        if (command == "emit-c") {
            const auto target = parseOutputTargetArguments(argc, argv);
            if (!target.has_value()) {
                printUsage(std::cerr);
                return 2;
            }
            return foundation::emitCFile(std::filesystem::path(argv[2]),
                                         std::filesystem::path(argv[4]), *target);
        }
        if (command == "emit-c-header") {
            const auto target = parseOutputTargetArguments(argc, argv);
            if (!target.has_value()) {
                printUsage(std::cerr);
                return 2;
            }
            return foundation::emitCHeaderFile(std::filesystem::path(argv[2]),
                                               std::filesystem::path(argv[4]), *target);
        }
        if (command == "emit-llvm") {
            foundation::TargetOptions target;
            if (!parseOutputTargetOptions(argc, argv, target)) {
                printUsage(std::cerr);
                return 2;
            }
            return foundation::emitLlvmIrFile(std::filesystem::path(argv[2]),
                                              std::filesystem::path(argv[4]), target);
        }
        if (command == "emit-metadata") {
            const auto target = parseOutputTargetArguments(argc, argv);
            if (!target.has_value()) {
                printUsage(std::cerr);
                return 2;
            }
            return foundation::emitMetadataFile(std::filesystem::path(argv[2]),
                                                std::filesystem::path(argv[4]), *target);
        }
        if (command == "emit-pii") {
            foundation::TargetOptions target;
            if (!parseOutputTargetOptions(argc, argv, target)) {
                printUsage(std::cerr);
                return 2;
            }
            return foundation::emitPackageInterfaceFile(std::filesystem::path(argv[2]),
                                                        std::filesystem::path(argv[4]), target);
        }
        if (command == "emit-fsm") {
            std::optional<std::string> machine;
            auto format = foundation::StateMachineDiagramFormat::Mermaid;
            if (!parseStateMachineArguments(argc, argv, machine, format)) {
                printUsage(std::cerr);
                return 2;
            }
            return foundation::emitStateMachineDiagramFile(
                std::filesystem::path(argv[2]), std::filesystem::path(argv[4]), machine, format);
        }
        if (command == "documentation") {
            const auto target = parseOutputTargetArguments(argc, argv);
            if (!target.has_value()) {
                printUsage(std::cerr);
                return 2;
            }
            return foundation::emitDocumentationFile(std::filesystem::path(argv[2]),
                                                     std::filesystem::path(argv[4]), *target);
        }
        if (command == "emit-app-plan" && outputArgumentsAreValid(argc, argv)) {
            return foundation::emitApplicationPlanFile(std::filesystem::path(argv[2]),
                                                       std::filesystem::path(argv[4]));
        }
        if (command == "emit-openapi") {
            std::optional<std::string> title;
            std::optional<std::string> version;
            if (!parseOpenAPIArguments(argc, argv, title, version)) {
                printUsage(std::cerr);
                return 2;
            }
            return foundation::emitOpenAPIFile(std::filesystem::path(argv[2]),
                                               std::filesystem::path(argv[4]), title, version);
        }
        if (command == "emit-app-host" && outputArgumentsAreValid(argc, argv)) {
            return foundation::emitApplicationHostFile(std::filesystem::path(argv[2]),
                                                       std::filesystem::path(argv[4]));
        }
        if (command == "build" && argc >= 5) {
            std::filesystem::path output;
            std::vector<std::filesystem::path> nativeInputs;
            std::vector<std::string> nativeLinks;
            auto backend = foundation::defaultBackendKind();
            foundation::TargetOptions target;
            if (!parseBuildArguments(argc, argv, 3, output, nativeInputs, nativeLinks, backend,
                                     target)) {
                printUsage(std::cerr);
                return 2;
            }
            return foundation::buildFile(std::filesystem::path(argv[2]), output, nativeInputs,
                                         nativeLinks, backend, target);
        }
        if (command == "build-library" && argc >= 7) {
            std::filesystem::path output;
            auto kind = foundation::LibraryKind::Static;
            std::vector<std::filesystem::path> nativeInputs;
            auto backend = foundation::defaultBackendKind();
            auto positionIndependent = false;
            foundation::TargetOptions target;
            if (!parseLibraryArguments(argc, argv, 3, output, kind, nativeInputs, backend,
                                       positionIndependent, target)) {
                printUsage(std::cerr);
                return 2;
            }
            return foundation::buildLibrary(std::filesystem::path(argv[2]), output, kind,
                                            nativeInputs, backend, positionIndependent, target);
        }
        if (command == "run" && argc >= 3) {
            std::vector<std::filesystem::path> nativeInputs;
            std::vector<std::string> nativeLinks;
            std::vector<std::string> arguments;
            auto backend = foundation::defaultBackendKind();
            foundation::TargetOptions target;
            if (!parseRunArguments(argc, argv, 3, nativeInputs, nativeLinks, arguments, backend,
                                   target)) {
                printUsage(std::cerr);
                return 2;
            }
            return foundation::runFile(std::filesystem::path(argv[2]), nativeInputs, nativeLinks,
                                       arguments, backend, target);
        }
        if (command == "test" && argc >= 3) {
            std::vector<std::filesystem::path> nativeInputs;
            std::vector<std::string> nativeLinks;
            auto backend = foundation::defaultBackendKind();
            foundation::TargetOptions target;
            std::optional<std::filesystem::path> noRunOutput;
            if (!parseTestArguments(argc, argv, 3, nativeInputs, nativeLinks, backend, target,
                                    noRunOutput)) {
                printUsage(std::cerr);
                return 2;
            }
            return foundation::runTests(std::filesystem::path(argv[2]), nativeInputs, nativeLinks,
                                        backend, target, noRunOutput);
        }
    }

    printUsage(std::cerr);
    return 2;
}
