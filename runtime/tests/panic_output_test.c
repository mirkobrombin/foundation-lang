#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif

#include "foundation/runtime.h"

#include <stdio.h>

#if (defined(__linux__) || defined(__APPLE__)) && (defined(__x86_64__) || defined(__aarch64__))

#include <assert.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
static const bool sanitized = true;
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
static const bool sanitized = true;
#else
static const bool sanitized = false;
#endif
#else
static const bool sanitized = false;
#endif

static const char message[] = "foundation panic: index out of bounds\n";

static void say(const char *text) { fdn_println(fdn_string_static(text, strlen(text))); }

static void three_then_panic(void) {
    say("one");
    say("two");
    say("three");
    fdn_panic_cstr("index out of bounds");
}

/* The panic comes while this thread holds the lock of standard output. */
static void locked_then_panic(void) {
    flockfile(stdout);
    say("one");
    fdn_panic_cstr("index out of bounds");
}

static void *hold_the_lock(void *context) {
    (void)context;
    flockfile(stdout);
    usleep(300000);
    funlockfile(stdout);
    return NULL;
}

/* The panic comes while another thread holds the lock of standard output. */
static void beside_then_panic(void) {
    pthread_t thread;
    say("one");
    assert(pthread_create(&thread, NULL, hold_the_lock, NULL) == 0);
    usleep(50000);
    fdn_panic_cstr("index out of bounds");
}

static void *panics(void *context) {
    (void)context;
    say("one");
    fdn_panic_cstr("index out of bounds");
    return NULL;
}

/* The panic comes from a second task, not from the thread that started the program. */
static void task_then_panic(void) {
    pthread_t thread;
    assert(pthread_create(&thread, NULL, panics, NULL) == 0);
    usleep(300000);
    _exit(9);
}

static char output[4096];
static char errors[4096];

static size_t collect(int from, char *data, size_t size) {
    size_t length = 0;
    for (;;) {
        const ssize_t count = read(from, data + length, size - 1 - length);
        if (count <= 0) break;
        length += (size_t)count;
    }
    data[length] = '\0';
    return length;
}

/* mode 0: stdout and stderr are pipes. mode 1: nobody reads the stdout pipe.
   mode 2: stdout and stderr are the same pipe. */
static int run(void (*body)(void), int mode) {
    int out[2];
    int error[2];
    int status = 0;
    (void)fflush(NULL);
    assert(pipe(out) == 0 && pipe(error) == 0);
    const pid_t child = fork();
    assert(child >= 0);
    if (child == 0) {
        (void)dup2(out[1], STDOUT_FILENO);
        if (mode == 2) (void)dup2(out[1], STDERR_FILENO);
        else (void)dup2(error[1], STDERR_FILENO);
        (void)close(out[0]);
        (void)close(out[1]);
        (void)close(error[0]);
        (void)close(error[1]);
        if (mode == 1) usleep(50000);
        body();
        _exit(9);
    }
    (void)close(out[1]);
    (void)close(error[1]);
    if (mode == 1) (void)close(out[0]);
    else (void)collect(out[0], output, sizeof(output));
    if (mode != 2) (void)collect(error[0], errors, sizeof(errors));
    (void)close(out[0]);
    (void)close(error[0]);
    assert(waitpid(child, &status, 0) == child);
    return status;
}

static void expect_panic(void (*body)(void), int mode, const char *text) {
    const int status = run(body, mode);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == EXIT_FAILURE);
    if (mode != 2) assert(strncmp(errors, message, sizeof(message) - 1) == 0);
#if defined(__GLIBC__)
    if (text != NULL) assert(strcmp(output, text) == 0);
#else
    (void)text;
#endif
}

int main(void) {
    if (sanitized) return 0;
    expect_panic(three_then_panic, 0, "one\ntwo\nthree\n");
    expect_panic(locked_then_panic, 0, "one\n");
    /* The other thread keeps the lock, so the text is lost but the exit code is not. */
    expect_panic(beside_then_panic, 0, NULL);
    expect_panic(task_then_panic, 0, "one\n");
    /* A closed pipe must not turn the exit code into a signal. */
    expect_panic(three_then_panic, 1, NULL);
    /* One destination keeps the order: what was printed, then the message. */
    expect_panic(three_then_panic, 2, "one\ntwo\nthree\nfoundation panic: index out of bounds\n");
    return 0;
}

#else

int main(void) { return 0; }

#endif
