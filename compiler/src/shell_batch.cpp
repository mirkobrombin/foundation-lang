#include "foundation/runtime.h"
#include "foundation/runtime_core.h"

#include <cstdint>

#ifdef _WIN32
#include <io.h>
#endif

#ifndef _WIN32
#include <array>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <unistd.h>
#include <utility>
#include <vector>

extern "C" void foundation_runtime_shell_begin_request(std::uint64_t milliseconds);
extern "C" void foundation_runtime_shell_cancel_request();
extern "C" std::int32_t foundation_runtime_shell_end_request();

namespace {

namespace fs = std::filesystem;

std::array<int, 3> saved{-1, -1, -1};
int savedDirectory = -1;
std::vector<std::pair<std::string, std::optional<std::string>>> savedEnvironment;

void cancelRequest(int) {
    foundation_runtime_shell_cancel_request();
}

bool installCancellation() {
    if (getsid(0) != getpid() && setsid() < 0) return false;
    struct sigaction action{};
    action.sa_handler = cancelRequest;
    sigemptyset(&action.sa_mask);
    return sigaction(SIGUSR1, &action, nullptr) == 0;
}

void restoreStreams() {
    std::fflush(stdout);
    std::fflush(stderr);
    for (std::size_t stream = 0; stream < saved.size(); ++stream) {
        if (saved[stream] < 0) continue;
        if (dup2(saved[stream], static_cast<int>(stream)) < 0) std::_Exit(125);
        close(saved[stream]);
        saved[stream] = -1;
    }
    std::clearerr(stdin);
    std::clearerr(stdout);
    std::clearerr(stderr);
}

void restoreScope() {
    if (savedDirectory >= 0) {
        if (fchdir(savedDirectory) < 0) std::_Exit(125);
        close(savedDirectory);
        savedDirectory = -1;
    }
    for (const auto &[name, value] : savedEnvironment) {
        const auto restored = value ? setenv(name.c_str(), value->c_str(), 1) : unsetenv(name.c_str());
        if (restored != 0) std::_Exit(125);
    }
    savedEnvironment.clear();
}

std::string readRequest() {
    std::string directory;
    char ch;
    while (directory.size() < 16384) {
        const auto count = read(STDIN_FILENO, &ch, 1);
        if (count < 0 && errno == EINTR) continue;
        if (count != 1) return {};
        if (ch == '\n') return directory;
        directory += ch;
    }
    return {};
}

bool redirectStream(int target, const fs::path &path, int flags) {
    saved[target] = fcntl(target, F_DUPFD_CLOEXEC, 3);
    if (saved[target] < 0) return false;
    const int file = open(path.c_str(), flags | O_CLOEXEC);
    if (file < 0) return false;
    const bool success = dup2(file, target) >= 0;
    close(file);
    return success;
}

bool enterScope(const fs::path &directory) {
    std::ifstream cwd(directory / "cwd", std::ios::binary);
    const std::string path((std::istreambuf_iterator<char>(cwd)), {});
    if (!path.empty()) {
        savedDirectory = open(".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (savedDirectory < 0 || chdir(path.c_str()) != 0) return false;
    }
    std::ifstream environment(directory / "env", std::ios::binary);
    for (std::string name, value; std::getline(environment, name, '\0');) {
        if (name.empty() || !std::getline(environment, value, '\0')) return false;
        const char *old = std::getenv(name.c_str());
        savedEnvironment.emplace_back(name, old ? std::optional<std::string>(old) : std::nullopt);
        if (setenv(name.c_str(), value.c_str(), 1) != 0) return false;
    }
    return true;
}

void reportResult(std::int32_t status, bool completed, std::int32_t interrupted = 0) {
    std::fprintf(stdout, "%d %d %d %d\n", status, completed ? 1 : 0,
                 foundation_runtime_shell_status(), interrupted);
    std::fflush(stdout);
}

}
#endif

extern "C" bool foundation_shell_batch_read(fdn_string *source) {
#ifdef _WIN32
    (void)source;
    return false;
#else
    static const bool cancellation = installCancellation();
    if (!cancellation) return false;
    for (;;) {
        const auto request = readRequest();
        if (request.empty()) return false;
        const fs::path directory(request);
        std::ifstream timeoutFile(directory / "timeout");
        std::uint64_t timeout = 0;
        if (!(timeoutFile >> timeout) || timeout == 0 || timeout > 86400000) return false;
        std::ifstream input(directory / "source", std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(input)), {});
        if (!input || !redirectStream(STDIN_FILENO, directory / "stdin", O_RDONLY) ||
            !redirectStream(STDOUT_FILENO, directory / "stdout", O_WRONLY | O_TRUNC) ||
            !redirectStream(STDERR_FILENO, directory / "stderr", O_WRONLY | O_TRUNC)) {
            restoreStreams();
            return false;
        }
        if (!enterScope(directory)) {
            std::fputs("fnsh: cannot apply the request directory or environment\n", stderr);
            restoreScope();
            restoreStreams();
            reportResult(1, false);
            continue;
        }
        foundation_runtime_shell_begin_request(timeout);
        fdn_string_drop(source);
        *source = fdn_string_concat(fdn_string_static(text.data(), text.size()), fdn_string_static("", 0));
        return true;
    }
#endif
}

extern "C" bool foundation_shell_has_terminal() {
#ifdef _WIN32
    return _isatty(0) != 0;
#else
    return isatty(STDIN_FILENO) != 0;
#endif
}

extern "C" void foundation_shell_batch_finish(std::int32_t status, bool completed) {
#ifdef _WIN32
    (void)status;
    (void)completed;
#else
    const auto interrupted = foundation_runtime_shell_end_request();
    restoreScope();
    restoreStreams();
    reportResult(status, completed, interrupted);
#endif
}
