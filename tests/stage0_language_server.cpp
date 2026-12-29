// Runs the self-hosted language server for the comparison with stage0 and leaves out what stage0
// does not know: the completion items of newer names, and the import that an unknown name asks
// for. Everything else passes unchanged.
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#else
#include <sys/wait.h>
#endif

namespace {

constexpr std::string_view newerNames[]{
    "moveInto", "moveFrom", "needsDrop", "Vector", "Sort", "Contains", "First", "Last"};

std::string environmentValue(const char *name) {
#ifdef _WIN32
    char *value{};
    std::size_t length{};
    if (_dupenv_s(&value, &length, name) != 0 || value == nullptr) {
        return {};
    }
    std::string result(value);
    std::free(value);
    return result;
#else
    const auto *value = std::getenv(name);
    return value == nullptr ? std::string{} : std::string(value);
#endif
}

// Removes the object that holds the label from the array around it.
void removeItem(std::string &body, std::string_view label) {
    const auto found = body.find("\"label\":\"" + std::string(label) + '"');
    if (found == std::string::npos) {
        return;
    }
    std::vector<std::size_t> objects;
    bool quoted{};
    for (std::size_t at = 0; at < body.size(); ++at) {
        const auto letter = body[at];
        if (quoted) {
            if (letter == '\\') {
                ++at;
            } else if (letter == '"') {
                quoted = false;
            }
        } else if (letter == '"') {
            quoted = true;
        } else if (letter == '{') {
            objects.push_back(at);
        } else if (letter == '}' && !objects.empty()) {
            auto start = objects.back();
            auto end = at + 1;
            objects.pop_back();
            if (start > found || end <= found) {
                continue;
            }
            if (end < body.size() && body[end] == ',') {
                ++end;
            } else if (start != 0 && body[start - 1] == ',') {
                --start;
            }
            body.erase(start, end - start);
            return;
        }
    }
}

// Cuts the advice that ends the message of an unknown name.
void removeImportAdvice(std::string &body) {
    constexpr std::string_view message{"\"message\":\"unknown binding "};
    constexpr std::string_view advice{". Use import std."};
    std::size_t at{};
    while ((at = body.find(message, at)) != std::string::npos) {
        at += message.size();
        const auto end = body.find('"', at);
        const auto start = body.find(advice, at);
        if (end != std::string::npos && start < end) {
            body.erase(start, end - start);
        }
    }
}

int runServer(const std::string &server, std::string &output) {
#ifdef _WIN32
    auto *pipe = _popen(("\"\"" + server + "\"\"").c_str(), "rb");
#else
    auto *pipe = popen(('"' + server + '"').c_str(), "r");
#endif
    if (pipe == nullptr) {
        return -1;
    }
    char buffer[65536];
    while (const auto count = std::fread(buffer, 1, sizeof(buffer), pipe)) {
        output.append(buffer, count);
    }
#ifdef _WIN32
    return _pclose(pipe);
#else
    const auto status = pclose(pipe);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

} // namespace

int main() {
    const auto server = environmentValue("FOUNDATION_LS_COMPARED_SERVER");
    if (server.empty()) {
        std::cerr << "FOUNDATION_LS_COMPARED_SERVER is not set\n";
        return 2;
    }
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    std::string output;
    const auto status = runServer(server, output);
    constexpr std::string_view header{"Content-Length: "};
    constexpr std::string_view separator{"\r\n\r\n"};
    std::size_t offset{};
    while (output.compare(offset, header.size(), header) == 0) {
        const auto end = output.find(separator, offset);
        if (end == std::string::npos) {
            break;
        }
        const auto length = static_cast<std::size_t>(
            std::strtoull(output.c_str() + offset + header.size(), nullptr, 10));
        const auto start = end + separator.size();
        if (length > output.size() - start) {
            break;
        }
        auto body = output.substr(start, length);
        for (const auto label : newerNames) {
            removeItem(body, label);
        }
        removeImportAdvice(body);
        std::cout << header << body.size() << separator << body;
        offset = start + length;
    }
    // Whatever is not a message shows up in the comparison.
    std::cout << output.substr(offset);
    return status;
}
