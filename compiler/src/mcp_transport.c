#define _GNU_SOURCE
#include "foundation/runtime_core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_REQUEST (1024 * 1024)

static void assign(fdn_string *value, const char *data, size_t length) {
    fdn_string_drop(value);
    *value = fdn_string_concat(fdn_string_static(data, length), fdn_string_static("", 0));
}

static char input[MAX_REQUEST + 1];

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>

bool foundation_mcp_available(void) { return false; }
void foundation_mcp_close(void) {}
void foundation_mcp_cancel(const fdn_string *id) { (void)id; }

int32_t foundation_mcp_next(fdn_string *line, fdn_string *id, fdn_string *data, bool *failed) {
    (void)id;
    (void)data;
    (void)failed;
    if (!fgets(input, sizeof(input), stdin)) return feof(stdin) ? 0 : -1;
    const size_t size = strlen(input);
    if (size == MAX_REQUEST && input[size - 1] != '\n' && !feof(stdin)) return -1;
    assign(line, input, size);
    return 1;
}

bool foundation_mcp_submit(const fdn_string *compiler, const fdn_string *id,
                           const fdn_string *session, const fdn_string *action,
                           const fdn_string *source, const fdn_string *cwd,
                           const fdn_string *env, const fdn_string *in, bool background,
                           bool reset, uint64_t timeout, uint64_t limit, uint64_t job,
                           fdn_string *error) {
    (void)compiler; (void)id; (void)session; (void)action; (void)source; (void)cwd;
    (void)env; (void)in; (void)background; (void)reset; (void)timeout; (void)limit;
    (void)job; (void)error;
    return false;
}

#else
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;
static size_t used;

enum { max_sessions = 17, max_jobs = 16, max_pending = 64 };

struct worker {
    pid_t pid;
    int channel;
};

struct job {
    struct worker process;
    uint64_t number;
    uint64_t deadline;
    uint64_t cancellation;
    size_t limit;
    char directory[PATH_MAX];
    char reply[64];
    size_t received;
    bool done;
    bool complete;
    bool reset;
    bool cancelled;
    bool expired;
    int status;
    int block;
};

struct session {
    char name[65];
    struct job foreground;
    struct job jobs[max_jobs];
    uint64_t next;
};

struct request {
    struct session *session;
    struct job *job;
    char *id;
    uint64_t wait_until;
    uint64_t timeout;
    bool reset;
    bool background;
    bool cancelled;
    bool started;
    bool list;
    bool stop;
    bool reset_only;
    struct job submission;
    struct request *next;
};

static struct session sessions[max_sessions];
static struct request *pending;
static size_t workers;
static char *executable;


bool foundation_mcp_available(void) { return true; }

static uint64_t now_ms(void) {
    struct timespec value;
    clock_gettime(CLOCK_MONOTONIC, &value);
    return (uint64_t)value.tv_sec * 1000 + (uint64_t)value.tv_nsec / 1000000;
}

static void stop_worker(struct worker *worker) {
    if (worker->pid <= 0) return;
    close(worker->channel);
    if (kill(-worker->pid, SIGKILL) < 0 && errno == ESRCH) kill(worker->pid, SIGKILL);
    while (waitpid(worker->pid, NULL, 0) < 0 && errno == EINTR) {}
    worker->pid = 0;
}

static bool start_worker(struct worker *worker) {
    if (worker->pid > 0) return true;
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair) != 0) return false;
    bool ok = false;
    if (fcntl(pair[0], F_SETFD, FD_CLOEXEC) < 0 || fcntl(pair[1], F_SETFD, FD_CLOEXEC) < 0) {
        goto finish;
    }
#ifdef SO_NOSIGPIPE
    int enabled = 1;
    if (setsockopt(pair[0], SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof(enabled)) < 0) goto finish;
#endif
    posix_spawn_file_actions_t actions;
    if (posix_spawn_file_actions_init(&actions) != 0) goto finish;
    char *arguments[] = {executable, "shell-session", "--batch", NULL};
    pid_t child;
    if (posix_spawn_file_actions_adddup2(&actions, pair[1], STDIN_FILENO) == 0 &&
        posix_spawn_file_actions_adddup2(&actions, pair[1], STDOUT_FILENO) == 0 &&
        posix_spawn(&child, executable, &actions, NULL, arguments, environ) == 0) {
        worker->pid = child;
        worker->channel = pair[0];
        ok = true;
    }
    posix_spawn_file_actions_destroy(&actions);
finish:
    close(pair[1]);
    if (!ok) close(pair[0]);
    return ok;
}

static void clean_inputs(struct job *job) {
    if (!job->directory[0]) return;
    int dir = open(job->directory, O_RDONLY | O_CLOEXEC | O_DIRECTORY | O_NOFOLLOW);
    if (dir < 0) return;
    const char *names[] = {"source", "stdin", "env", "cwd", "timeout"};
    for (size_t i = 0; i < sizeof(names) / sizeof(*names); ++i) unlinkat(dir, names[i], 0);
    close(dir);
}

static bool write_input(int directory, const char *name, const fdn_string *value) {
    int fd = openat(directory, name, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0) return false;
    size_t offset = 0;
    while (value && offset < value->length) {
        ssize_t count = write(fd, value->data + offset, value->length - offset);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) {
            close(fd);
            return false;
        }
        offset += (size_t)count;
    }
    return close(fd) == 0;
}

static bool prepare(struct job *job, const fdn_string *source, const fdn_string *cwd,
                    const fdn_string *env, const fdn_string *in, uint64_t duration) {
    char root[PATH_MAX];
    const char *tmp = getenv("TMPDIR");
    if (!tmp || !*tmp) tmp = getenv("XDG_RUNTIME_DIR");
    if (!tmp || !*tmp) tmp = "/tmp";
    if (!realpath(tmp, root) || strchr(root, '\n') || strlen(root) + 32 >= PATH_MAX) return false;
    memcpy(job->directory, root, strlen(root));
    strcpy(job->directory + strlen(root), "/fnsh-mcp-XXXXXX");
    if (!mkdtemp(job->directory)) {
        job->directory[0] = 0;
        return false;
    }
    int dir = open(job->directory, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (dir < 0) return false;
    char timeout[32];
    snprintf(timeout, sizeof(timeout), "%llu", (unsigned long long)duration);
    const fdn_string text = fdn_string_static(timeout, strlen(timeout));
    bool ok = write_input(dir, "source", source) && write_input(dir, "cwd", cwd) &&
              write_input(dir, "env", env) && write_input(dir, "stdin", in) &&
              write_input(dir, "timeout", &text) && write_input(dir, "stdout", NULL) &&
              write_input(dir, "stderr", NULL);
    close(dir);
    return ok;
}

static bool launch(struct job *job, uint64_t timeout) {
    job->deadline = now_ms() + timeout;
    if (!start_worker(&job->process)) return false;
    char message[PATH_MAX + 1];
    size_t length = (size_t)snprintf(message, sizeof(message), "%s\n", job->directory);
    size_t sent = 0;
    while (sent < length) {
        int flags = 0;
#ifdef MSG_NOSIGNAL
        flags = MSG_NOSIGNAL;
#endif
        ssize_t count = send(job->process.channel, message + sent, length - sent, flags);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return false;
        sent += (size_t)count;
    }
    return true;
}

static void cancel_job(struct job *job) {
    if (!job->done && !job->cancellation && job->process.pid > 0) {
        job->cancellation = now_ms();
        kill(job->process.pid, SIGUSR1);
    }
}

static void update(struct job *job) {
    if (job->done || !job->number) return;
    const uint64_t now = now_ms();
    job->expired = !job->cancellation && now >= job->deadline;
    bool reset = job->process.pid <= 0 || now >= job->deadline + 750 ||
                 (job->cancellation && now >= job->cancellation + 750);
    if (!reset) {
        ssize_t n = recv(job->process.channel, job->reply + job->received,
                         sizeof(job->reply) - job->received - 1, MSG_DONTWAIT);
        if (n < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) return;
        if (n > 0) {
            job->received += (size_t)n;
            job->reply[job->received] = 0;
            if (!strchr(job->reply, '\n') && job->received < sizeof(job->reply) - 1) return;
            int complete = 0, interrupted = 0;
            reset = sscanf(job->reply, "%d %d %d %d", &job->block, &complete, &job->status,
                           &interrupted) != 4;
            job->complete = complete == 1;
            job->cancelled = interrupted == 130;
            job->expired = job->expired || interrupted == 124;
        } else {
            siginfo_t info = {0};
            reset = true;
            if (waitid(P_PID, (id_t)job->process.pid, &info, WEXITED | WNOWAIT | WNOHANG) == 0) {
                if (!info.si_pid) return;
                job->block = info.si_code == CLD_EXITED ? info.si_status : 128 + info.si_status;
                job->status = job->block;
                job->complete = job->block == 0;
            }
        }
    }
    if (reset) stop_worker(&job->process);
    job->reset = reset;
    job->cancelled = job->cancelled || job->cancellation != 0;
    if (job->cancelled) job->expired = false;
    if (job->cancelled || job->expired) {
        job->block = job->cancelled ? 130 : 124;
        job->complete = false;
    }
    clean_inputs(job);
    job->done = true;
}

static const char *boolean(bool value) {
    return value ? "true" : "false";
}

static void quote(FILE *stream, const char *text, size_t length) {
    fputc('"', stream);
    for (size_t i = 0; i < length; ++i) {
        unsigned char c = (unsigned char)text[i];
        if (c == '"' || c == '\\') fputc('\\', stream);
        if (c < 32) {
            fprintf(stream, "\\u%04x", c);
        } else if (c < 128) {
            fputc(c, stream);
        } else {
            size_t width = c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
            if (width <= length - i && fdn_utf8_valid(text + i, width)) {
                fwrite(text + i, 1, width, stream);
                i += width - 1;
            } else {
                fputs("\\ufffd", stream);
            }
        }
    }
    fputc('"', stream);
}

static void output(FILE *stream, struct job *job, const char *name, size_t cap) {
    char path[PATH_MAX + 8];
    snprintf(path, sizeof(path), "%s/%s", job->directory, name);
    int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    char *bytes = malloc(cap + 1);
    size_t size = 0;
    if (fd >= 0) {
        while (bytes && size <= cap) {
            ssize_t n = read(fd, bytes + size, cap + 1 - size);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;
            size += (size_t)n;
        }
        close(fd);
    }
    bool truncated = size > cap;
    if (truncated) {
        size = cap;
        while (size && ((unsigned char)bytes[size] & 0xc0) == 0x80) --size;
    }
    fprintf(stream, "\"%s\":{\"text\":", name);
    quote(stream, bytes, size);
    fprintf(stream, ",\"truncated\":%s,\"path\":", boolean(truncated));
    quote(stream, path, strlen(path));
    fputc('}', stream);
    free(bytes);
}

static void describe(FILE *stream, struct job *job, bool done) {
    fprintf(stream, "{\"jobId\":%llu,\"done\":%s", (unsigned long long)job->number, boolean(done));
    char path[PATH_MAX + 8];
    snprintf(path, sizeof(path), "%s/stdout", job->directory);
    fputs(",\"stdoutPath\":", stream);
    quote(stream, path, strlen(path));
    snprintf(path, sizeof(path), "%s/stderr", job->directory);
    fputs(",\"stderrPath\":", stream);
    quote(stream, path, strlen(path));
    fputc('}', stream);
}

static void render(FILE *stream, struct request *request, bool *failed) {
    struct job *job = request->job;
    if (request->list) {
        fputs("{\"jobs\":[", stream);
        bool first = true;
        for (size_t i = 0; i < max_jobs; ++i) {
            struct job *entry = &request->session->jobs[i];
            if (!entry->number) continue;
            if (!first) fputc(',', stream);
            describe(stream, entry, entry->done);
            first = false;
        }
        fputs("]}", stream);
    } else if (request->reset_only) {
        fputs("{\"sessionReset\":true}", stream);
    } else if (!job) {
        fputs("{\"completed\":false,\"error\":\"Unknown or unavailable fnsh job\"}", stream);
        *failed = true;
    } else if (request->background || !job->done) {
        describe(stream, job, false);
    } else {
        *failed = !job->complete || job->block != 0;
        fputc('{', stream);
        if (request->wait_until) {
            fprintf(stream, "\"jobId\":%llu,\"done\":true,", (unsigned long long)job->number);
        }
        output(stream, job, "stdout", job->limit / 2);
        fputc(',', stream);
        output(stream, job, "stderr", job->limit - job->limit / 2);
        fprintf(stream, ",\"blockStatus\":%d,\"status\":%d,\"completed\":%s,\"timedOut\":%s,"
                "\"cancelled\":%s,\"sessionReset\":%s}", job->block, job->status,
                boolean(job->complete), boolean(job->expired), boolean(job->cancelled),
                boolean(job->reset));
    }
}

static struct job *job_slot(struct session *session) {
    struct job *oldest = NULL;
    for (size_t i = 0; i < max_jobs; ++i) {
        struct job *job = &session->jobs[i];
        if (!job->number) return job;
        if (job->done && (!oldest || job->number < oldest->number)) oldest = job;
    }
    return oldest;
}

static void begin(struct request *request) {
    struct session *session = request->session;
    request->started = true;
    if (request->cancelled || request->list) return;
    if (request->wait_until) {
        request->wait_until = now_ms() + request->timeout;
        for (size_t i = 0; i < max_jobs; ++i) {
            if (session->jobs[i].number == request->submission.number) {
                request->job = &session->jobs[i];
                if (request->stop) cancel_job(request->job);
                break;
            }
        }
        return;
    }
    if (request->reset) stop_worker(&session->foreground.process);
    if (request->reset_only) return;
    struct job *job = request->background ? job_slot(session) : &session->foreground;
    if (!job) return;
    struct worker process = job->process;
    *job = request->submission;
    request->submission.directory[0] = 0;
    request->job = job;
    job->process = process;
    job->number = ++session->next;
    job->block = 125;
    if (!launch(job, request->timeout)) {
        stop_worker(&job->process);
        update(job);
    }
}

static bool reject(fdn_string *error, const char *message) {
    assign(error, message, strlen(message));
    return false;
}

static bool equals(const fdn_string *value, const char *text) {
    return value->length == strlen(text) && memcmp(value->data, text, value->length) == 0;
}

bool foundation_mcp_submit(const fdn_string *compiler, const fdn_string *id,
                           const fdn_string *session, const fdn_string *action,
                           const fdn_string *source, const fdn_string *cwd,
                           const fdn_string *env, const fdn_string *in, bool background,
                           bool reset, uint64_t timeout, uint64_t limit, uint64_t job,
                           fdn_string *error) {
    if (!executable) executable = strndup(compiler->data, compiler->length);
    if (!executable) return reject(error, "Cannot start fnsh");
    size_t count = 0;
    struct request **end = &pending;
    while (*end) {
        if (++count >= max_pending) return reject(error, "fnsh request queue is full");
        end = &(*end)->next;
    }
    size_t index = 0;
    if (session->length) {
        if (session->length > 64) return reject(error, "Invalid fnsh session");
        for (index = 1; index < max_sessions; ++index) {
            if (!sessions[index].name[0]) {
                memcpy(sessions[index].name, session->data, session->length);
                break;
            }
            if (equals(session, sessions[index].name)) break;
        }
        if (index == max_sessions) return reject(error, "fnsh connection already has 16 named sessions");
    }
    bool stop = equals(action, "stop");
    bool wait = stop || equals(action, "wait");
    bool list = equals(action, "list");
    if (wait && !job) return reject(error, "Unknown fnsh job");
    if (!wait && !list && !equals(action, "run")) return reject(error, "Unknown fnsh action");
    struct request *request = calloc(1, sizeof(*request));
    if (!request) return reject(error, "Cannot allocate fnsh request");
    request->id = strndup(id->data, id->length);
    request->session = &sessions[index];
    request->timeout = timeout;
    request->reset = reset;
    request->reset_only = reset && !source->length && !wait && !list;
    request->list = list;
    request->stop = stop;
    request->wait_until = wait ? 1 : 0;
    request->background = background && !wait && !list;
    request->submission.limit = (size_t)limit;
    request->submission.number = job;
    if (!request->id || (!wait && !list && !request->reset_only &&
        !prepare(&request->submission, source, cwd, env, in, timeout))) {
        clean_inputs(&request->submission);
        free(request->id);
        free(request);
        return reject(error, "Cannot write fnsh request files");
    }
    *end = request;
    return true;
}

void foundation_mcp_cancel(const fdn_string *id) {
    for (struct request *entry = pending; entry; entry = entry->next) {
        if (!equals(id, entry->id)) continue;
        entry->cancelled = true;
        if (entry->job && !entry->wait_until) cancel_job(entry->job);
    }
}

static int advance(fdn_string *id, fdn_string *data, bool *failed, bool *active) {
    bool busy[max_sessions] = {false};
    size_t running = 0;
    for (size_t i = 0; i < max_sessions; ++i) {
        for (size_t j = 0; j < max_jobs; ++j) {
            struct job *job = &sessions[i].jobs[j];
            if (!job->number || job->done) continue;
            update(job);
            if (job->done) stop_worker(&job->process);
            else *active = true;
        }
    }
    for (struct request *request = pending; request; request = request->next) {
        if (request->started) ++running;
    }
    struct request **cursor = &pending;
    while (*cursor) {
        struct request *request = *cursor;
        cursor = &request->next;
        size_t index = (size_t)(request->session - sessions);
        if (busy[index]) continue;
        busy[index] = true;
        if (!request->started) {
            if (running >= workers) continue;
            begin(request);
            ++running;
        }
        struct job *job = request->job;
        if (job && !request->background) {
            if (!request->wait_until) update(job);
            if (!job->done && (!request->wait_until ||
                (!request->cancelled && now_ms() < request->wait_until))) continue;
        }
        struct request **slot = &pending;
        while (*slot != request) slot = &(*slot)->next;
        *slot = request->next;
        clean_inputs(&request->submission);
        if (request->cancelled) {
            free(request->id);
            free(request);
            return 3;
        }
        char *response = NULL;
        size_t size = 0;
        FILE *stream = open_memstream(&response, &size);
        if (!stream) {
            free(request->id);
            free(request);
            return -1;
        }
        render(stream, request, failed);
        if (fclose(stream) != 0 || !response) {
            free(request->id);
            free(request);
            free(response);
            return -1;
        }
        assign(data, response, size);
        assign(id, request->id, strlen(request->id));
        free(response);
        free(request->id);
        free(request);
        return 2;
    }
    return 0;
}

int32_t foundation_mcp_next(fdn_string *line, fdn_string *id, fdn_string *data, bool *failed) {
    if (!workers) {
        const char *setting = getenv("FOUNDATION_FNSH_MCP_WORKERS");
        char *end = NULL;
        unsigned long value = setting ? strtoul(setting, &end, 10) : 0;
        workers = value >= 1 && value <= 16 && !*end ? value : 4;
    }
    for (;;) {
        bool active = pending != NULL;
        int event = advance(id, data, failed, &active);
        if (event == 3) continue;
        if (event) return event;
        char *newline = memchr(input, '\n', used);
        if (newline) {
            size_t length = (size_t)(newline - input);
            assign(line, input, length);
            used -= length + 1;
            memmove(input, newline + 1, used);
            return 1;
        }
        if (used == sizeof(input)) return -1;
        struct pollfd descriptor = {STDIN_FILENO, POLLIN, 0};
        int ready = poll(&descriptor, 1, active ? 25 : -1);
        if (ready == 0 || (ready < 0 && errno == EINTR)) continue;
        if (ready < 0) return -1;
        ssize_t count = read(STDIN_FILENO, input + used, sizeof(input) - used);
        if (count < 0 && errno == EINTR) continue;
        if (count < 0) return -1;
        if (!count) {
            if (!used) return 0;
            assign(line, input, used);
            used = 0;
            return 1;
        }
        used += (size_t)count;
    }
}

void foundation_mcp_close(void) {
    while (pending) {
        struct request *request = pending;
        pending = request->next;
        clean_inputs(&request->submission);
        free(request->id);
        free(request);
    }
    for (size_t i = 0; i < max_sessions; ++i) {
        stop_worker(&sessions[i].foreground.process);
        clean_inputs(&sessions[i].foreground);
        for (size_t j = 0; j < max_jobs; ++j) {
            stop_worker(&sessions[i].jobs[j].process);
            clean_inputs(&sessions[i].jobs[j]);
        }
    }
    free(executable);
}
#endif
