#define _POSIX_C_SOURCE 200809L
#include "foundation/runtime.h"
#include "foundation/runtime_core.h"

#ifdef _WIN32
#include <io.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void foundation_runtime_shell_begin_request(uint64_t milliseconds);
void foundation_runtime_shell_cancel_request(void);
int32_t foundation_runtime_shell_end_request(void);

struct saved_variable {
    char *name;
    char *value;
    struct saved_variable *next;
};

static int saved[3] = {-1, -1, -1};
static int saved_directory = -1;
static struct saved_variable *saved_environment;

static void cancel_request(int number) {
    (void)number;
    foundation_runtime_shell_cancel_request();
}

static bool install_cancellation(void) {
    if (getsid(0) != getpid() && setsid() < 0) return false;
    struct sigaction action = {0};
    action.sa_handler = cancel_request;
    sigemptyset(&action.sa_mask);
    return sigaction(SIGUSR1, &action, NULL) == 0;
}

static void restore_streams(void) {
    fflush(stdout);
    fflush(stderr);
    for (int stream = 0; stream < 3; ++stream) {
        if (saved[stream] < 0) continue;
        if (dup2(saved[stream], stream) < 0) _Exit(125);
        close(saved[stream]);
        saved[stream] = -1;
    }
    clearerr(stdin);
    clearerr(stdout);
    clearerr(stderr);
}

static void restore_scope(void) {
    if (saved_directory >= 0) {
        if (fchdir(saved_directory) < 0) _Exit(125);
        close(saved_directory);
        saved_directory = -1;
    }
    while (saved_environment) {
        struct saved_variable *entry = saved_environment;
        saved_environment = entry->next;
        if ((entry->value ? setenv(entry->name, entry->value, 1) : unsetenv(entry->name)) != 0) {
            _Exit(125);
        }
        free(entry->name);
        free(entry->value);
        free(entry);
    }
}

static int read_request(void) {
    char path[16384];
    for (size_t i = 0; i < sizeof(path); ++i) {
        ssize_t count;
        do {
            count = read(STDIN_FILENO, path + i, 1);
        } while (count < 0 && errno == EINTR);
        if (count != 1 || !path[i]) return -1;
        if (path[i] == '\n') {
            path[i] = 0;
            return open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        }
    }
    return -1;
}

static bool redirect_stream(int directory, int target, const char *path, int flags) {
    saved[target] = fcntl(target, F_DUPFD_CLOEXEC, 3);
    if (saved[target] < 0) return false;
    const int file = openat(directory, path, flags | O_CLOEXEC);
    if (file < 0) return false;
    const bool success = dup2(file, target) >= 0;
    close(file);
    return success;
}

static FILE *open_input(int directory, const char *name) {
    int fd = openat(directory, name, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return NULL;
    FILE *file = fdopen(fd, "rb");
    if (!file) close(fd);
    return file;
}

static bool read_file(int directory, const char *name, fdn_string *output) {
    FILE *file = open_input(directory, name);
    if (!file) return false;
    char *data = NULL;
    size_t capacity = 0;
    ssize_t length = getdelim(&data, &capacity, 0, file);
    bool valid = feof(file) && !ferror(file);
    fclose(file);
    if (valid) {
        fdn_string_drop(output);
        *output = fdn_string_concat(fdn_string_static(data ? data : "", length > 0 ? (size_t)length : 0),
                                    fdn_string_static("", 0));
    }
    free(data);
    return valid;
}

static bool enter_scope(int directory) {
    fdn_string path = {0};
    if (read_file(directory, "cwd", &path) && path.length) {
        saved_directory = open(".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        char *cwd = strndup(path.data, path.length);
        bool changed = saved_directory >= 0 && cwd && chdir(cwd) == 0;
        free(cwd);
        fdn_string_drop(&path);
        if (!changed) return false;
    }
    FILE *env = open_input(directory, "env");
    if (!env) return errno == ENOENT;
    char *name = NULL;
    char *value = NULL;
    size_t names = 0, values = 0;
    bool ok = true;
    ssize_t length;
    while ((length = getdelim(&name, &names, 0, env)) >= 0) {
        ok = false;
        if (length < 2 || name[length - 1]) break;
        length = getdelim(&value, &values, 0, env);
        if (length < 1 || value[length - 1]) break;
        struct saved_variable *entry = malloc(sizeof(*entry));
        if (!entry) break;
        const char *old = getenv(name);
        entry->value = old ? strdup(old) : NULL;
        if ((old && !entry->value) || setenv(name, value, 1) != 0) {
            free(entry->value);
            free(entry);
            break;
        }
        entry->name = name;
        name = NULL;
        names = 0;
        entry->next = saved_environment;
        saved_environment = entry;
        ok = true;
    }
    free(name);
    free(value);
    ok = ok && feof(env) && !ferror(env);
    fclose(env);
    return ok;
}

static void report_result(int32_t status, bool completed, int32_t interrupted) {
    fprintf(stdout, "%d %d %d %d\n", status, completed ? 1 : 0,
            foundation_runtime_shell_status(), interrupted);
    fflush(stdout);
}
#endif

bool foundation_shell_batch_read(fdn_string *source) {
#ifdef _WIN32
    (void)source;
    return false;
#else
    static bool installed;
    if (!installed && !install_cancellation()) return false;
    installed = true;
    for (;;) {
        int directory = read_request();
        if (directory < 0) return false;
        FILE *file = open_input(directory, "timeout");
        unsigned long timeout = 0;
        if (file) {
            if (fscanf(file, "%lu", &timeout) != 1) timeout = 0;
            fclose(file);
        }
        if (!timeout || timeout > 86400000 || !read_file(directory, "source", source) ||
            !redirect_stream(directory, STDIN_FILENO, "stdin", O_RDONLY) ||
            !redirect_stream(directory, STDOUT_FILENO, "stdout", O_WRONLY | O_TRUNC) ||
            !redirect_stream(directory, STDERR_FILENO, "stderr", O_WRONLY | O_TRUNC)) {
            close(directory);
            restore_streams();
            return false;
        }
        bool entered = enter_scope(directory);
        close(directory);
        if (!entered) {
            fputs("fnsh: cannot apply the request directory or environment\n", stderr);
            restore_scope();
            restore_streams();
            report_result(1, false, 0);
            continue;
        }
        foundation_runtime_shell_begin_request(timeout);
        return true;
    }
#endif
}

bool foundation_shell_has_terminal(void) {
#ifdef _WIN32
    return _isatty(0) != 0;
#else
    return isatty(STDIN_FILENO) != 0;
#endif
}

void foundation_shell_batch_finish(int32_t status, bool completed) {
#ifdef _WIN32
    (void)status;
    (void)completed;
#else
    int32_t interrupted = foundation_runtime_shell_end_request();
    restore_scope();
    restore_streams();
    report_result(status, completed, interrupted);
#endif
}
