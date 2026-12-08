#include "foundation/mcp.hpp"

#include "foundation/package.hpp"

#include <llvm/ADT/SmallString.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/JSON.h>
#include <llvm/Support/Process.h>
#include <llvm/Support/Program.h>
#include <llvm/Support/raw_ostream.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace foundation {

namespace {

namespace fs = std::filesystem;
using llvm::json::Array;
using llvm::json::Object;
using llvm::json::Value;

constexpr std::size_t maxRequestSize = 1024 * 1024;
constexpr std::size_t maxReleaseSize = 256 * 1024;
constexpr auto releaseApi =
    "https://api.github.com/repos/mirkobrombin/foundation-lang/releases/latest";
constexpr auto releaseTags = "https://github.com/mirkobrombin/foundation-lang/releases/tag/v";
constexpr auto fnshGuideUri = "foundation://fnsh/guide";

std::string readText(const fs::path &path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("Cannot read " + path.generic_string());
    }
    std::ostringstream result;
    result << input.rdbuf();
    return result.str();
}

void writeText(const fs::path &path, const std::string &text) {
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    output << text;
    output.close();
    if (!output) {
        throw std::runtime_error("Cannot write " + path.generic_string());
    }
}

std::string jsonText(const Value &value) {
    std::string text;
    llvm::raw_string_ostream output(text);
    output << value;
    return text;
}

fs::path sdkTool(const fs::path &sdk, std::string_view name) {
#ifdef _WIN32
    return sdk / "bin" / (std::string(name) + ".exe");
#else
    return sdk / "bin" / name;
#endif
}

struct TemporaryDirectory {
    fs::path path;

    TemporaryDirectory() {
        llvm::SmallString<128> directory;
        if (const auto error = llvm::sys::fs::createUniqueDirectory("foundation-mcp", directory)) {
            throw std::runtime_error("Cannot capture compiler output: " + error.message());
        }
        path = fs::path(std::u8string(directory.begin(), directory.end()));
    }

    ~TemporaryDirectory() {
        std::error_code error;
        fs::remove_all(path, error);
    }

    TemporaryDirectory(const TemporaryDirectory &) = delete;
    TemporaryDirectory &operator=(const TemporaryDirectory &) = delete;
};

struct CheckResult {
    int status;
    std::string text;
};

struct SdkRelease {
    PackageVersion version;
    std::string notes;
};

std::optional<SdkRelease> latestSdkRelease() {
    if (llvm::sys::Process::GetEnv("FOUNDATION_MCP_OFFLINE") == "1") {
        return std::nullopt;
    }
    const auto curl = llvm::sys::findProgramByName("curl");
    if (!curl) {
        return std::nullopt;
    }
    try {
        TemporaryDirectory capture;
        const auto output = (capture.path / "release.json").string();
        const auto maxBytes = std::to_string(maxReleaseSize);
        const std::array<llvm::StringRef, 14> command{
            *curl, "-q", "--fail", "--silent", "--max-time", "2", "--max-filesize", maxBytes,
            "--proto", "=https", "--header", "Accept: application/vnd.github+json",
            "--url", releaseApi};
        const std::array<std::optional<llvm::StringRef>, 3> redirects{
            llvm::StringRef(), output, llvm::StringRef()};
        if (llvm::sys::ExecuteAndWait(*curl, command, std::nullopt, redirects, 3) != 0 ||
            fs::file_size(capture.path / "release.json") > maxReleaseSize) {
            return std::nullopt;
        }
        auto json = llvm::json::parse(readText(capture.path / "release.json"));
        if (!json) {
            llvm::consumeError(json.takeError());
            return std::nullopt;
        }
        const auto *release = json->getAsObject();
        if (!release || release->getBoolean("draft") != false ||
            release->getBoolean("prerelease") != false) {
            return std::nullopt;
        }
        const auto tag = release->getString("tag_name");
        if (!tag || !tag->starts_with("v")) {
            return std::nullopt;
        }
        const auto version = parsePackageVersion(tag->drop_front().str());
        if (!version || !version->prerelease.empty() || !version->build.empty() ||
            tag->drop_front() != version->string()) {
            return std::nullopt;
        }
        return SdkRelease{*version, release->getString("body").value_or(llvm::StringRef{}).str()};
    } catch (const std::exception &) {
        return std::nullopt;
    }
}

CheckResult runCompiler(const fs::path &sdk, std::initializer_list<std::string> arguments) {
    const auto compiler = sdkTool(sdk, "foundationc").string();
    TemporaryDirectory capture;
    const auto stdoutPath = (capture.path / "stdout").string();
    const auto stderrPath = (capture.path / "stderr").string();
    const std::array<std::optional<llvm::StringRef>, 3> redirects{
        llvm::StringRef(), stdoutPath, stderrPath};
    std::vector<llvm::StringRef> command{compiler};
    for (const auto &argument : arguments) {
        command.emplace_back(argument);
    }
    std::string error;
    const auto status = llvm::sys::ExecuteAndWait(compiler, command, std::nullopt, redirects,
                                                   120, 0, &error);
    if (status < 0) {
        return {1, error + "\n"};
    }
    return {status, readText(stdoutPath) + readText(stderrPath)};
}

std::string substitute(std::string text, std::string_view key, std::string_view value) {
    std::size_t position{};
    while ((position = text.find(key, position)) != std::string::npos) {
        text.replace(position, key.size(), value);
        position += value.size();
    }
    return text;
}

fs::path requiredPath(std::string_view input) {
    if (input.empty() || input.find('\0') != std::string_view::npos) {
        throw std::runtime_error("Supply a project directory.");
    }
    return fs::absolute(fs::path(std::u8string(input.begin(), input.end()))).lexically_normal();
}

CheckResult initProject(const fs::path &sdk, std::string_view input,
                        std::string_view name, std::string_view kind) {
    if (!isValidPackageName(name) || name.empty()) {
        throw std::runtime_error("Supply a valid Foundation package name.");
    }
    if (kind != "application" && kind != "library") {
        throw std::runtime_error("Choose application or library.");
    }
    const auto directory = requiredPath(input);
    if (fs::exists(fs::symlink_status(directory)) || !fs::create_directory(directory)) {
        throw std::runtime_error("Choose a new directory. Scaffold never overwrites a project.");
    }
    try {
        const auto templates = sdk / "share/foundation/mcp/templates";
        const auto version = packageSdkVersion().string();
        const auto render = [&](const fs::path &file) {
            return substitute(substitute(readText(templates / file), "@PACKAGE@", name),
                              "@SDK_VERSION@", version);
        };

        writeText(directory / "foundation.package",
                  "format foundation.package/v1\nname " + std::string(name) +
                  "\nversion 0.1.0\nlanguage 1\nfcs strict\nsource src\ntest_source tests\n");
        writeText(directory / "src" / (kind == "application" ? "main.fn" : "library.fn"),
                  render(std::string(kind) + ".fn.in"));
        writeText(directory / "tests" / "project.fn", render(std::string(kind) + "-test.fn.in"));
        writeText(directory / "AGENTS.md", render("AGENTS.md.in"));
        writeText(directory / ".github/workflows/foundation.yml", render("ci.yml.in"));
        auto lock = runCompiler(sdk, {"package", "resolve", directory.string()});
        if (lock.status != 0) {
            throw std::runtime_error(lock.text);
        }
    } catch (...) {
        std::error_code error;
        fs::remove_all(directory, error);
        throw;
    }
    return {0, "Created " + std::string(kind) + " at " + directory.generic_string() + "\n"};
}

CheckResult verifyProject(const fs::path &sdk, std::string_view input) {
    const auto directory = requiredPath(input);
    const auto manifestPath = directory / "foundation.package";
    if (!fs::is_regular_file(manifestPath)) {
        return {1, "Select a package directory containing foundation.package.\n"};
    }
    const auto result = runCompiler(sdk, {"lint", directory.string()});
    if (result.status != 0) {
        return result;
    }
    return {0, "Foundation project check and FCS lint passed.\n"};
}

Object projectLayout(std::string_view input) {
    const auto directory = requiredPath(input);
    const auto manifest = readPackageManifest(directory / "foundation.package");
    if (!manifest.value) {
        throw std::runtime_error(manifest.errors.empty() ? "Cannot load project manifest."
                                 : renderPackageError(manifest.errors.front()));
    }
    const auto &package = *manifest.value;
    Object result{{"name", package.name}, {"source", package.source.generic_string()},
                  {"fcs", std::string(codeStandardProfileName(package.codeStandard))}};
    if (package.testSource) {
        result["tests"] = package.testSource->generic_string();
    }
    return result;
}

std::vector<std::string> referencePages(const fs::path &sdk) {
    std::istringstream input(readText(sdk / "share/foundation/mcp/reference.txt"));
    std::vector<std::string> paths;
    for (std::string line; std::getline(input, line);) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (!line.empty()) {
            paths.push_back(line);
        }
    }
    return paths;
}

std::string lower(std::string text) {
    for (auto &character : text) {
        if (character >= 'A' && character <= 'Z') {
            character = static_cast<char>(character - 'A' + 'a');
        }
    }
    return text;
}

Object searchReference(const fs::path &sdk, std::string_view query) {
    const auto needle = lower(std::string(query));
    if (needle.empty()) {
        throw std::runtime_error("Supply a reference search term.");
    }
    Array matches;
    for (const auto &path : referencePages(sdk)) {
        std::istringstream page(readText(sdk / "docs" / path));
        const auto inPath = lower(path).find(needle) != std::string::npos;
        std::string heading;
        for (std::string line; std::getline(page, line);) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            if (line.starts_with("#")) {
                heading = line;
            }
            if (!heading.empty() &&
                (inPath || lower(line).find(needle) != std::string::npos)) {
                matches.emplace_back(Object{{"path", path}, {"heading", heading}});
                break;
            }
        }
        if (matches.size() == 20) {
            break;
        }
    }
    return Object{{"sdkVersion", packageSdkVersion().string()}, {"results", std::move(matches)}};
}

std::string readReference(const fs::path &sdk, std::string_view path, std::string_view heading) {
    const auto pages = referencePages(sdk);
    if (std::find(pages.begin(), pages.end(), path) == pages.end()) {
        throw std::runtime_error("Select a published path from reference_search.");
    }
    auto text = readText(sdk / "docs" / path);
    if (heading.empty()) {
        return text;
    }
    std::istringstream input(text);
    std::string section;
    std::size_t level{};
    for (std::string line; std::getline(input, line);) {
        const auto hashes = line.find_first_not_of('#');
        const auto isHeading = hashes > 0 && hashes < line.size() && line[hashes] == ' ';
        if (level && isHeading && hashes <= level) {
            break;
        }
        if (!level && isHeading && lower(line).find(lower(std::string(heading))) != std::string::npos) {
            level = hashes;
        }
        if (level) {
            section += line + '\n';
        }
    }
    if (!level) {
        throw std::runtime_error("Heading is not in this reference page.");
    }
    return section;
}

Object tool(std::string name, std::string description,
            std::initializer_list<const char *> required, const char *optional = nullptr) {
    Object properties;
    Array fields;
    for (const auto field : required) {
        properties[field] = Object{{"type", "string"}};
        fields.emplace_back(field);
    }
    if (optional) {
        properties[optional] = Object{{"type", "string"}};
    }
    return Object{{"name", std::move(name)}, {"description", std::move(description)},
                  {"inputSchema", Object{{"type", "object"}, {"properties", std::move(properties)},
                                         {"required", std::move(fields)},
                                         {"additionalProperties", false}}}};
}

Object content(std::string text, bool failed = false) {
    return Object{{"content", Array{Object{{"type", "text"}, {"text", std::move(text)}}}},
                  {"isError", failed}};
}

Object callTool(const fs::path &sdk, const Object &params) {
    const auto name = params.getString("name");
    if (name == "sdk_check_update") {
        const auto release = latestSdkRelease();
        const auto &installed = packageSdkVersion();
        if (!release) {
            return content("Unable to check for Foundation SDK updates.");
        }
        if (release->version <= installed) {
            return content("Foundation SDK " + installed.string() + " is up to date.");
        }
        const auto version = release->version.string();
        auto text = "Foundation SDK " + version + " is available. Installed: " +
                    installed.string() + ". " + releaseTags + version;
        if (!release->notes.empty()) {
            text += "\n\nRelease notes from GitHub (external reference):\n" + release->notes;
        }
        auto response = content(std::move(text));
        response["structuredContent"] = Object{{"installedVersion", installed.string()},
                                              {"latestVersion", version},
                                              {"releaseUrl", releaseTags + version},
                                              {"releaseNotes", release->notes}};
        return response;
    }
    const auto *arguments = params.getObject("arguments");
    if (!arguments) {
        throw std::runtime_error("Supply tool arguments.");
    }
    const auto argument = [&](const char *key) -> std::string {
        const auto value = arguments->getString(key);
        if (!value) {
            throw std::runtime_error(std::string("Missing string argument ") + key);
        }
        return value->str();
    };
    if (name == "reference_search") {
        return content(jsonText(searchReference(sdk, argument("query"))));
    }
    if (name == "reference_read") {
        const auto heading = arguments->getString("heading").value_or(llvm::StringRef{});
        return content(readReference(sdk, argument("path"), heading));
    }
    if (name == "project_init") {
        const auto result = initProject(sdk, argument("path"), argument("name"), argument("kind"));
        return content(result.text, result.status != 0);
    }
    if (name == "project_layout") {
        return content(jsonText(projectLayout(argument("path"))));
    }
    if (name == "project_verify") {
        const auto result = verifyProject(sdk, argument("path"));
        auto response = content(result.text, result.status != 0);
        response["structuredContent"] = Object{{"status", result.status},
                                               {"diagnostics", result.text}};
        return response;
    }
    throw std::runtime_error("Unknown Foundation tool.");
}

std::optional<Value> dispatch(const fs::path &sdk, const Value &request, bool fnsh) {
    const auto *object = request.getAsObject();
    const auto *id = object ? object->get("id") : nullptr;
    const auto validId = id && (id->getAsString() || id->getAsInteger());
    const auto error = [&](int code, std::string message) -> Value {
        return Object{{"jsonrpc", "2.0"}, {"id", validId ? *id : Value(nullptr)},
                      {"error", Object{{"code", code}, {"message", std::move(message)}}}};
    };
    if (!object || object->getString("jsonrpc") != "2.0" || !object->getString("method")) {
        return error(-32600, "Invalid Request");
    }
    if (!id) {
        return std::nullopt;
    }
    if (!validId) {
        return error(-32600, "Invalid Request ID");
    }
    const auto method = *object->getString("method");
    const auto *params = object->getObject("params");
    Object result;
    if (method == "initialize") {
        const auto requested = params ? params->getString("protocolVersion") : std::nullopt;
        const auto protocol = requested == "2025-03-26" || requested == "2025-06-18"
            ? *requested : llvm::StringRef("2025-11-25");
        Object capabilities{{"tools", Object{}}};
        if (fnsh) {
            capabilities["resources"] = Object{};
        }
        result = Object{{"protocolVersion", protocol},
                        {"capabilities", std::move(capabilities)},
                        {"serverInfo", Object{{"name", "foundation-mcp"},
                                              {"version", packageSdkVersion().string()}}}};
        if (const auto release = latestSdkRelease();
            release && release->version > packageSdkVersion()) {
            result["instructions"] = "Foundation SDK " + release->version.string() +
                " is available. Installed: " + packageSdkVersion().string() +
                ". Let the user know. Use sdk_check_update for the release notes.";
        }
    } else if (fnsh && method == "resources/list") {
        result = Object{{"resources", Array{Object{{"uri", fnshGuideUri},
            {"name", "fnsh guide"}, {"mimeType", "text/markdown"}}}}};
    } else if (fnsh && method == "resources/read") {
        if (!params || params->getString("uri") != fnshGuideUri) {
            return error(-32602, "Unknown fnsh resource");
        }
        try {
            result = Object{{"contents", Array{Object{{"uri", fnshGuideUri},
                {"mimeType", "text/markdown"}, {"text", readText(sdk / "docs/fnsh.md")}}}}};
        } catch (const std::exception &) {
            return error(-32603, "Cannot read the installed fnsh guide");
        }
    } else if (method == "tools/list") {
        result = Object{{"tools", Array{
            tool("sdk_check_update", "Check for a newer stable SDK and read its release notes as "
                                    "external reference data.", {}),
            tool("reference_search", "Find headings in the installed SDK reference.", {"query"}),
            tool("reference_read", "Read an SDK reference page or heading.", {"path"}, "heading"),
            tool("project_init", "Create a Strict FCS application or library in a new directory.",
                 {"path", "name", "kind"}),
            tool("project_layout", "Read the manifest's source and test roots and FCS profile.",
                 {"path"}),
            tool("project_verify", "Check manifest, source and FCS using the installed SDK.",
                 {"path"}),
        }}};
    } else if (method == "tools/call") {
        if (!params) {
            return error(-32602, "Missing tool parameters");
        }
        try {
            result = callTool(sdk, *params);
        } catch (const std::exception &exception) {
            result = content(exception.what(), true);
        }
    } else if (method != "ping") {
        return error(-32601, "Method not found");
    }
    return Value(Object{{"jsonrpc", "2.0"}, {"id", *id}, {"result", std::move(result)}});
}

int serve(const fs::path &sdk, std::istream &input, std::ostream &output, bool fnsh) {
    for (std::string line; std::getline(input, line);) {
        if (line.size() > maxRequestSize) {
            return 1;
        }
        auto request = llvm::json::parse(line);
        if (!request) {
            llvm::consumeError(request.takeError());
            output << R"({"jsonrpc":"2.0","id":null,"error":{"code":-32700,"message":"Parse error"}})"
                   << '\n' << std::flush;
            continue;
        }
        if (const auto response = dispatch(sdk, *request, fnsh)) {
            output << jsonText(*response) << '\n' << std::flush;
        }
    }
    return input.eof() ? 0 : 1;
}

} // namespace

int runMcp(const fs::path &sdk, std::span<const std::string_view> arguments,
           std::istream &input, std::ostream &output, std::ostream &error) {
    if (arguments.empty() || (arguments.size() == 1 && arguments[0] == "stdio")) {
        return serve(sdk, input, output, false);
    }
    if (arguments.size() == 2 && arguments[0] == "stdio" && arguments[1] == "--fnsh") {
        return serve(sdk, input, output, true);
    }
    if (arguments.size() == 1 && arguments[0] == "config") {
        output << jsonText(Object{{"command", sdkTool(sdk, "foundation-mcp").string()},
                                  {"args", Array{"stdio"}}}) << '\n';
        return 0;
    }
    try {
        if (arguments.size() == 4 && arguments[0] == "init") {
            const auto result = initProject(sdk, arguments[1], arguments[2], arguments[3]);
            output << result.text;
            return result.status;
        }
        if (arguments.size() == 2 && arguments[0] == "verify") {
            const auto result = verifyProject(sdk, arguments[1]);
            output << result.text;
            return result.status;
        }
    } catch (const std::exception &exception) {
        error << "foundation-mcp: " << exception.what() << '\n';
        return 1;
    }
    error << "Usage: foundation-mcp stdio [--fnsh] | config | init <path> <package> "
             "<application|library> | verify <path>\n";
    return 1;
}

} // namespace foundation
