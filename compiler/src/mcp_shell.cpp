#include "foundation/mcp_shell.hpp"

#include <llvm/ADT/SmallString.h>
#include <llvm/Support/FileSystem.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <utility>

#ifndef _WIN32
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;
#endif

namespace foundation {

namespace {

namespace fs = std::filesystem;
using llvm::json::Array;
using llvm::json::Object;
using llvm::json::Value;
using namespace std::chrono_literals;

#ifndef _WIN32
constexpr auto step = 25ms;
constexpr auto interruptionGrace = 750ms;
constexpr auto maxTimeout = 24h;
constexpr std::int64_t maxOutput = 256 * 1024;
constexpr std::size_t maxJobs = 16;

std::string requiredString(const Object &arguments, llvm::StringRef name) {
    const auto value = arguments.getString(name);
    if (!value) throw std::runtime_error("Missing string argument " + name.str());
    if (value->contains('\0')) throw std::runtime_error("NUL in argument " + name.str());
    return value->str();
}

std::int64_t integer(const Object &arguments, llvm::StringRef name,
                     std::int64_t fallback, std::int64_t minimum, std::int64_t maximum) {
    if (!arguments.get(name)) return fallback;
    const auto value = arguments.getInteger(name);
    if (!value || *value < minimum || *value > maximum) {
        throw std::runtime_error("Out of range: " + name.str());
    }
    return *value;
}

void writeFile(const fs::path &path, llvm::StringRef data) {
    std::ofstream file(path, std::ios::binary);
    file.write(data.data(), static_cast<std::streamsize>(data.size()));
    file.close();
    if (!file) throw std::runtime_error("Cannot write fnsh request files");
}

Object readOutput(const fs::path &path, std::size_t cap) {
    std::ifstream file(path, std::ios::binary);
    std::string bytes(cap, '\0');
    file.read(bytes.data(), static_cast<std::streamsize>(cap));
    bytes.resize(static_cast<std::size_t>(file.gcount()));
    bool truncated = file.peek() != std::char_traits<char>::eof();
    auto text = llvm::json::fixUTF8(bytes);
    if (text.size() > cap) {
        while (cap > 0 && (static_cast<unsigned char>(text[cap]) & 0xc0) == 0x80) --cap;
        text.resize(cap);
        truncated = true;
    }
    return Object{{"text", std::move(text)}, {"truncated", truncated},
                  {"path", path.string()}};
}

fs::path outputDirectory() {
    const char *root = std::getenv("TMPDIR");
    if (!root || !*root) root = std::getenv("XDG_RUNTIME_DIR");
    const auto prefix = root && *root ? fs::absolute(fs::path(root)) / "fnsh-mcp" : fs::path("fnsh-mcp");
    if (prefix.string().find('\n') != std::string::npos) {
        throw std::runtime_error("The fnsh output directory path contains a newline");
    }
    llvm::SmallString<128> path;
    if (const auto error = llvm::sys::fs::createUniqueDirectory(prefix.string(), path)) {
        throw std::runtime_error("Cannot create fnsh output directory: " + error.message());
    }
    auto directory = fs::absolute(fs::path(path.str().str()));
    fs::permissions(directory, fs::perms::owner_all);
    return directory;
}

struct RequestFiles {
    fs::path directory;

    ~RequestFiles() {
        std::error_code errors;
        for (const auto *name : {"source", "stdin", "env", "cwd", "timeout"}) {
            fs::remove(directory / name, errors);
        }
    }
};

class ShellWorker {
public:
    ~ShellWorker() { discard(); }

    void discard() {
        if (channel_ >= 0) close(std::exchange(channel_, -1));
        if (pid_ <= 0) return;
        // The worker stays unreaped until its process group has been signalled.
        if (kill(-pid_, SIGKILL) < 0 && errno == ESRCH) kill(pid_, SIGKILL);
        while (waitpid(pid_, nullptr, 0) < 0 && errno == EINTR) {}
        pid_ = -1;
    }

    Object run(const fs::path &compiler, const fs::path &request, std::chrono::milliseconds timeout,
               std::size_t cap, const std::atomic_bool &cancelled) {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        start(compiler);
        const auto message = request.string() + '\n';
        bool terminated = false;
        bool timedOut = false;
        std::optional<std::chrono::steady_clock::time_point> cancelling;
        int blockStatus = 125;
        int processStatus = 0;
        int complete = 0;
        if (sendRequest(message)) {
            std::string response;
            for (;;) {
                const auto now = std::chrono::steady_clock::now();
                if (cancelled && !cancelling) {
                    cancelling = now;
                    kill(pid_, SIGUSR1);
                }
                timedOut = now >= deadline && !cancelling;
                if ((cancelling && now >= *cancelling + interruptionGrace) ||
                    now >= deadline + interruptionGrace) break;
                pollfd pending{channel_, POLLIN, 0};
                const int ready = poll(&pending, 1, static_cast<int>(step.count()));
                if (ready == 0 || (ready < 0 && errno == EINTR)) continue;
                if (ready < 0) break;
                char reply[64];
                const auto count = read(channel_, reply, sizeof(reply));
                if (count < 0 && errno == EINTR) continue;
                if (count <= 0) {
                    siginfo_t info{};
                    if (waitid(P_PID, static_cast<id_t>(pid_), &info, WEXITED | WNOWAIT | WNOHANG) == 0) {
                        if (info.si_pid == 0) {
                            std::this_thread::sleep_for(step);
                            continue;
                        }
                        blockStatus = info.si_code == CLD_EXITED ? info.si_status : 128 + info.si_status;
                        processStatus = blockStatus;
                        terminated = true;
                    }
                    break;
                }
                response.append(reply, static_cast<std::size_t>(count));
                if (response.find('\n') != std::string::npos) {
                    std::istringstream received(response);
                    int interrupted = 0;
                    if (received >> blockStatus >> complete >> processStatus >> interrupted) {
                        const bool stopped = interrupted == 130 || cancelling.has_value();
                        const bool expired = !stopped && (interrupted == 124 || timedOut);
                        if (stopped || expired) {
                            return result(request, cap, stopped ? 130 : 124, processStatus,
                                          false, expired, stopped);
                        }
                        return result(request, cap, blockStatus, processStatus,
                                      complete == 1, false, false);
                    }
                    break;
                }
                if (response.size() > 64) break;
            }
        }
        const bool stopped = cancelled.load();
        discard();
        if (timedOut) blockStatus = 124;
        if (stopped) blockStatus = 130;
        return result(request, cap, blockStatus, processStatus, terminated && blockStatus == 0,
                      timedOut, stopped, true);
    }

private:
    static Object result(const fs::path &request, std::size_t cap, int blockStatus, int processStatus,
                         bool completed, bool timedOut, bool cancelled, bool reset = false) {
        auto out = readOutput(request / "stdout", cap / 2);
        auto error = readOutput(request / "stderr", cap - cap / 2);
        return Object{{"stdout", std::move(out)}, {"stderr", std::move(error)},
                      {"blockStatus", blockStatus}, {"status", processStatus}, {"completed", completed},
                      {"timedOut", timedOut}, {"cancelled", cancelled}, {"sessionReset", reset}};
    }

    void start(const fs::path &compiler) {
        if (pid_ > 0) return;
        static std::mutex spawning;
        std::lock_guard lock(spawning);
        int pair[2];
        if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair) != 0) {
            throw std::runtime_error("Cannot open fnsh session channel");
        }
        channel_ = pair[0];
        const int child = pair[1];
        for (const int fd : pair) {
            if (fcntl(fd, F_SETFD, FD_CLOEXEC) < 0) {
                close(child);
                discard();
                throw std::runtime_error("Cannot protect fnsh session descriptors");
            }
        }
#ifdef SO_NOSIGPIPE
        const int noSignal = 1;
        if (setsockopt(channel_, SOL_SOCKET, SO_NOSIGPIPE, &noSignal, sizeof(noSignal)) < 0) {
            close(child);
            discard();
            throw std::runtime_error("Cannot configure fnsh session channel");
        }
#endif
        posix_spawn_file_actions_t actions;
        posix_spawnattr_t attributes;
        int status = posix_spawn_file_actions_init(&actions);
        if (status == 0) {
            status = posix_spawn_file_actions_adddup2(&actions, child, STDIN_FILENO);
            if (status == 0) status = posix_spawn_file_actions_adddup2(&actions, child, STDOUT_FILENO);
            if (status == 0) status = posix_spawnattr_init(&attributes);
            if (status == 0) {
#ifdef POSIX_SPAWN_SETSID
                status = posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSID);
#endif
                if (status == 0) {
                    std::string executable = compiler.string();
                    char session[] = "shell-session";
                    char batch[] = "--batch";
                    char *arguments[]{executable.data(), session, batch, nullptr};
                    pid_t started = -1;
                    status = posix_spawn(&started, executable.c_str(), &actions, &attributes,
                                         arguments, environ);
                    if (status == 0) pid_ = started;
                }
                posix_spawnattr_destroy(&attributes);
            }
            posix_spawn_file_actions_destroy(&actions);
        }
        close(child);
        if (status != 0) {
            discard();
            throw std::runtime_error("Cannot start fnsh session: " + std::string(std::strerror(status)));
        }
    }

    bool sendRequest(std::string_view message) {
#ifdef MSG_NOSIGNAL
        constexpr int flags = MSG_NOSIGNAL;
#else
        constexpr int flags = 0;
#endif
        while (!message.empty()) {
            const auto sent = send(channel_, message.data(), message.size(), flags);
            if (sent < 0 && errno == EINTR) continue;
            if (sent <= 0) return false;
            message.remove_prefix(static_cast<std::size_t>(sent));
        }
        return true;
    }

    int channel_ = -1;
    pid_t pid_ = -1;
};

struct BackgroundJob {
    explicit BackgroundJob(fs::path files) : files(std::move(files)) {}

    ~BackgroundJob() {
        cancelled = true;
        if (worker.joinable()) worker.join();
    }

    fs::path files;
    std::atomic_bool cancelled{false};
    std::atomic_bool done{false};
    Object result;
    std::thread worker;
};
#endif

}

struct McpShell::State {
    explicit State(fs::path executable) : compiler(std::move(executable)) {}

    fs::path compiler;
#ifndef _WIN32
    ShellWorker foreground;
    fs::path root;
    std::uint64_t next = 0;
    std::map<std::uint64_t, std::unique_ptr<BackgroundJob>> jobs;
#endif
};

McpShell::McpShell(fs::path compiler) : state_(std::make_unique<State>(std::move(compiler))) {}

McpShell::~McpShell() = default;

bool mcpShellAvailable() {
#ifdef _WIN32
    return false;
#else
    return true;
#endif
}

Object mcpShellTool() {
    return Object{{"name", "fnsh_run"},
        {"description", "Evaluate Foundation source or manage background submissions. "
                        "On a shared connection, use a distinct session name per caller."},
        {"inputSchema", Object{{"type", "object"}, {"additionalProperties", false},
            {"properties", Object{
                {"source", Object{{"type", "string"}}},
                {"session", Object{{"type", "string"}, {"minLength", 1}, {"maxLength", 64},
                    {"description", "Name of the persistent session. Omit for the default session."}}},
                {"reset", Object{{"type", "boolean"}}},
                {"background", Object{{"type", "boolean"}}},
                {"action", Object{{"type", "string"}, {"enum", Array{"run", "list", "wait", "stop"}}}},
                {"jobId", Object{{"type", "integer"}, {"minimum", 1}}},
                {"cwd", Object{{"type", "string"}}},
                {"env", Object{{"type", "object"}, {"additionalProperties", Object{{"type", "string"}}}}},
                {"stdin", Object{{"type", "string"}}},
                {"timeoutMs", Object{{"type", "integer"}, {"minimum", 1}}},
                {"maxOutputBytes", Object{{"type", "integer"}, {"minimum", 0}}},
            }}}}};
}

Object McpShell::call(const Object &arguments, const std::atomic_bool &cancelled) {
#ifdef _WIN32
    (void)arguments;
    (void)cancelled;
    throw std::runtime_error("fnsh is unavailable on this host");
#else
    const auto action = arguments.getString("action").value_or("run");
    if (action == "list") {
        Array jobs;
        for (const auto &[id, job] : state_->jobs) {
            jobs.emplace_back(Object{{"jobId", id}, {"done", job->done.load()},
                {"stdoutPath", (job->files / "stdout").string()},
                {"stderrPath", (job->files / "stderr").string()}});
        }
        return Object{{"jobs", std::move(jobs)}};
    }
    if (action == "wait" || action == "stop") {
        const auto id = arguments.getInteger("jobId");
        const auto found = id && *id > 0 ? state_->jobs.find(static_cast<std::uint64_t>(*id)) :
                                          state_->jobs.end();
        if (found == state_->jobs.end()) throw std::runtime_error("Unknown fnsh job");
        auto &job = *found->second;
        if (action == "stop") job.cancelled = true;
        const auto wait = std::chrono::milliseconds(integer(arguments, "timeoutMs", 1000, 1, 30000));
        const auto deadline = std::chrono::steady_clock::now() + wait;
        while (!job.done && !cancelled && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(step);
        }
        if (!job.done) return Object{{"done", false}, {"jobId", *id}};
        auto result = job.result;
        result["jobId"] = *id;
        result["done"] = true;
        return result;
    }
    if (action != "run") throw std::runtime_error("Unknown fnsh action");
    const bool background = arguments.getBoolean("background").value_or(false);
    if (background && state_->jobs.size() >= maxJobs) {
        const auto completed = std::find_if(state_->jobs.begin(), state_->jobs.end(),
            [](const auto &entry) { return entry.second->done.load(); });
        if (completed == state_->jobs.end()) throw std::runtime_error("Too many active fnsh jobs");
        state_->jobs.erase(completed);
    }
    const bool reset = arguments.getBoolean("reset").value_or(false);
    if (reset) state_->foreground.discard();
    if (reset && !arguments.get("source")) return Object{{"sessionReset", true}};
    const auto source = requiredString(arguments, "source");
    const auto cwd = arguments.get("cwd") ? requiredString(arguments, "cwd") : std::string{};
    const auto input = arguments.getString("stdin").value_or("");
    const auto limit = integer(arguments, "maxOutputBytes", 8192, 0, maxOutput);
    const auto timeoutCeiling = std::chrono::duration_cast<std::chrono::milliseconds>(maxTimeout).count();
    const auto timeout = std::chrono::milliseconds(integer(arguments, "timeoutMs",
        background ? timeoutCeiling : 30000, 1, timeoutCeiling));
    std::string environment;
    if (arguments.get("env")) {
        const auto *fields = arguments.getObject("env");
        if (!fields) throw std::runtime_error("env must be an object");
        for (const auto &[name, value] : *fields) {
            const llvm::StringRef key(name);
            if (key.empty() || key.contains('=') || key.contains('\0')) {
                throw std::runtime_error("Invalid environment variable name");
            }
            const auto field = value.getAsString();
            if (!field || field->contains('\0')) {
                throw std::runtime_error("Environment values must be strings without NUL");
            }
            environment += name.str() + '\0' + field->str() + '\0';
        }
    }
    if (state_->root.empty()) {
        state_->root = outputDirectory();
    }
    const auto request = state_->root / std::to_string(++state_->next);
    fs::create_directory(request);
    writeFile(request / "source", source);
    writeFile(request / "cwd", cwd);
    writeFile(request / "env", environment);
    writeFile(request / "stdin", input);
    writeFile(request / "timeout", std::to_string(timeout.count()));
    writeFile(request / "stdout", "");
    writeFile(request / "stderr", "");
    if (!background) {
        const RequestFiles cleanup{request};
        return state_->foreground.run(state_->compiler, request, timeout,
                                      static_cast<std::size_t>(limit), cancelled);
    }
    auto job = std::make_unique<BackgroundJob>(request);
    auto *entry = job.get();
    entry->worker = std::thread([entry, compiler = state_->compiler, timeout, limit] {
        try {
            const RequestFiles cleanup{entry->files};
            ShellWorker worker;
            entry->result = worker.run(compiler, entry->files, timeout,
                                       static_cast<std::size_t>(limit), entry->cancelled);
        } catch (const std::exception &error) {
            entry->result = Object{{"completed", false}, {"blockStatus", 125}, {"error", error.what()}};
        }
        entry->done = true;
    });
    const auto id = state_->next;
    state_->jobs.emplace(id, std::move(job));
    return Object{{"jobId", id}, {"done", false}, {"stdoutPath", (request / "stdout").string()},
                  {"stderrPath", (request / "stderr").string()}};
#endif
}

}
