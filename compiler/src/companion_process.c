#define _GNU_SOURCE
#include "foundation/runtime_core.h"

#ifdef __linux__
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
#endif

/* Starts a program whose arguments stand on separate lines and whose output
 * goes to a file. Returns its process, or zero. */
uint64_t foundation_companion_start(const fdn_string *lines, const fdn_string *output) {
#ifdef __linux__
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
    (void)lines;
    (void)output;
    return 0;
#endif
}

/* Waits for a process and returns its exit code. */
int32_t foundation_companion_finish(uint64_t child) {
#ifdef __linux__
    int status = 0;
    while (waitpid((pid_t)child, &status, 0) < 0) {
        if (errno != EINTR) return 1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
#else
    (void)child;
    return 1;
#endif
}

/* Asks a process, and everything it started, to end and waits for it. A C
 * compiler removes its temporary files first. */
void foundation_companion_stop(uint64_t child) {
#ifdef __linux__
    (void)kill(-(pid_t)child, SIGTERM);
    (void)foundation_companion_finish(child);
#else
    (void)child;
#endif
}
