#define _GNU_SOURCE
#include "foundation/runtime_core.h"

#ifndef _WIN32
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static char *copy_text(const fdn_string *text) {
    if (!text->length || text->length == SIZE_MAX || memchr(text->data, 0, text->length)) return NULL;
    char *copy = malloc(text->length + 1);
    if (!copy) return NULL;
    memcpy(copy, text->data, text->length);
    copy[text->length] = 0;
    return copy;
}

static uint64_t start_child(char **arguments, const char *output) {
    posix_spawn_file_actions_t actions;
    posix_spawnattr_t attributes;
    if (posix_spawn_file_actions_init(&actions)) return 0;
    if (posix_spawnattr_init(&attributes)) {
        posix_spawn_file_actions_destroy(&actions);
        return 0;
    }
    pid_t child = 0;
    /* A group of its own lets stop reach the programs that the child starts. */
    const int failed =
        posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0) ||
        posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, output,
                                         O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0600) ||
        posix_spawn_file_actions_adddup2(&actions, STDOUT_FILENO, STDERR_FILENO) ||
        posix_spawnattr_setpgroup(&attributes, 0) ||
        posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP) ||
        posix_spawnp(&child, arguments[0], &actions, &attributes, arguments, environ);
    posix_spawnattr_destroy(&attributes);
    posix_spawn_file_actions_destroy(&actions);
    return failed ? 0 : (uint64_t)child;
}
#else
#include <stdlib.h>
#include <string.h>
#include <windows.h>

struct companion {
    HANDLE process;
    HANDLE job;
};

/* Appends one argument the way the Microsoft C runtime splits a command line. */
static size_t quote_argument(char *output, const char *argument, size_t length) {
    size_t size = 0;
    size_t slashes = 0;
    output[size++] = '"';
    for (size_t i = 0; i < length; ++i) {
        if (argument[i] == '"') {
            for (size_t j = 0; j <= slashes; ++j) output[size++] = '\\';
        }
        slashes = argument[i] == '\\' ? slashes + 1 : 0;
        output[size++] = argument[i];
    }
    while (slashes--) output[size++] = '\\';
    output[size++] = '"';
    return size;
}

static wchar_t *wide_text(const char *text, size_t length) {
    if (length > INT32_MAX) return NULL;
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, (int)length, NULL, 0);
    if (size <= 0) return NULL;
    wchar_t *wide = malloc(((size_t)size + 1) * sizeof(*wide));
    if (!wide) return NULL;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, (int)length, wide, size) != size) {
        free(wide);
        return NULL;
    }
    wide[size] = 0;
    return wide;
}

static wchar_t *command_line(const fdn_string *lines) {
    if (lines->length > INT32_MAX / 5 - 3) return NULL;
    /* Quotes and backslashes at most double, and each argument adds three characters. */
    char *text = malloc(lines->length * 5 + 3);
    if (!text) return NULL;
    size_t size = 0;
    const char *at = lines->data;
    const char *const end = at + lines->length;
    while (at <= end) {
        const char *next = at < end ? memchr(at, '\n', (size_t)(end - at)) : NULL;
        if (!next) next = end;
        if (size) text[size++] = ' ';
        size += quote_argument(text + size, at, (size_t)(next - at));
        at = next + 1;
    }
    wchar_t *wide = wide_text(text, size);
    free(text);
    return wide;
}

static HANDLE open_stream(const wchar_t *path, DWORD access, DWORD creation) {
    SECURITY_ATTRIBUTES inherited = {sizeof(inherited), NULL, TRUE};
    return CreateFileW(path, access, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherited, creation,
                       FILE_ATTRIBUTE_NORMAL, NULL);
}

static uint64_t start_child(wchar_t *command, const wchar_t *output) {
    struct companion *child = calloc(1, sizeof(*child));
    if (!child) return 0;
    HANDLE input = open_stream(L"NUL", GENERIC_READ, OPEN_EXISTING);
    HANDLE log = open_stream(output, GENERIC_WRITE, CREATE_ALWAYS);
    STARTUPINFOW startup = {0};
    PROCESS_INFORMATION process = {0};
    BOOL started = FALSE;
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = input;
    startup.hStdOutput = log;
    startup.hStdError = log;
    /* A job lets stop reach the programs that the child starts. */
    child->job = CreateJobObjectW(NULL, NULL);
    if (input != INVALID_HANDLE_VALUE && log != INVALID_HANDLE_VALUE && child->job) {
        started = CreateProcessW(NULL, command, NULL, NULL, TRUE, CREATE_SUSPENDED | CREATE_NO_WINDOW,
                                 NULL, NULL, &startup, &process);
    }
    if (input != INVALID_HANDLE_VALUE) CloseHandle(input);
    if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
    if (!started) {
        if (child->job) CloseHandle(child->job);
        free(child);
        return 0;
    }
    (void)AssignProcessToJobObject(child->job, process.hProcess);
    ResumeThread(process.hThread);
    CloseHandle(process.hThread);
    child->process = process.hProcess;
    return (uint64_t)(uintptr_t)child;
}
#endif

/* Starts a program whose arguments stand on separate lines and whose output
 * goes to a file. Returns its process, or zero. */
uint64_t foundation_companion_start(const fdn_string *lines, const fdn_string *output) {
#ifndef _WIN32
    uint64_t child = 0;
    size_t count = 1;
    char *text = copy_text(lines);
    char *file = copy_text(output);
    char **arguments = NULL;
    if (text && file) {
        for (const char *at = text; *at; ++at) count += *at == '\n';
        arguments = calloc(count + 1, sizeof(*arguments));
    }
    if (arguments) {
        char *at = text;
        for (size_t i = 0; i < count; ++i) {
            arguments[i] = at;
            at += strcspn(at, "\n");
            if (*at) *at++ = 0;
        }
        child = start_child(arguments, file);
    }
    free(arguments);
    free(file);
    free(text);
    return child;
#else
    wchar_t *command = command_line(lines);
    wchar_t *file = wide_text(output->data, output->length);
    const uint64_t child = command && file ? start_child(command, file) : 0;
    free(file);
    free(command);
    return child;
#endif
}

/* Waits for a process and returns its exit code. */
int32_t foundation_companion_finish(uint64_t child) {
#ifndef _WIN32
    int status = 0;
    while (waitpid((pid_t)child, &status, 0) < 0) {
        if (errno != EINTR) return 1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
#else
    struct companion *companion = (struct companion *)(uintptr_t)child;
    DWORD status = 1;
    if (WaitForSingleObject(companion->process, INFINITE) != WAIT_OBJECT_0 ||
        !GetExitCodeProcess(companion->process, &status)) {
        status = 1;
    }
    CloseHandle(companion->process);
    CloseHandle(companion->job);
    free(companion);
    return (int32_t)status;
#endif
}

/* Asks a process, and everything it started, to end and waits for it. A C
 * compiler removes its temporary files first. */
void foundation_companion_stop(uint64_t child) {
#ifndef _WIN32
    (void)kill(-(pid_t)child, SIGTERM);
    (void)foundation_companion_finish(child);
#else
    struct companion *companion = (struct companion *)(uintptr_t)child;
    if (!TerminateJobObject(companion->job, 1)) (void)TerminateProcess(companion->process, 1);
    (void)foundation_companion_finish(child);
#endif
}
