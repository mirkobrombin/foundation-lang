#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif

#include "foundation/runtime.h"

#include <stdio.h>

#if (defined(__linux__) || defined(__APPLE__)) && (defined(__x86_64__) || defined(__aarch64__))

#include <assert.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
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

static const char message[] = "foundation panic: stack is used up\n";

static void say(const char *text) { fdn_println(fdn_string_static(text, strlen(text))); }

static void say_number(unsigned int number) {
    char text[16];
    (void)snprintf(text, sizeof(text), "%u", number);
    say(text);
}

static volatile unsigned int depth_limit = 1U << 30;

static unsigned int down(unsigned int depth) {
    volatile unsigned int here = depth;
    if (here == depth_limit) return 0;
    return down(depth + 1) + here;
}

static unsigned int down_printing(unsigned int depth) {
    volatile unsigned int here = depth;
    say_number(here);
    return down_printing(depth + 1) + here;
}

static unsigned int down_large(unsigned int depth) {
    volatile unsigned char room[2000000];
    room[0] = (unsigned char)depth;
    if (depth == depth_limit) return 0;
    return down_large(depth + 1) + room[0];
}

static void use_up(void) {
    say("text");
    (void)down(0);
}

static void use_up_printing(void) { (void)down_printing(0); }

static void use_up_large(void) {
    say("text");
    (void)down_large(0);
}

typedef struct work_frame {
    fdn_blocking_job *job;
    bool blocking;
} work_frame;

static void work(void *context) {
    (void)context;
    use_up();
}

static fdn_task_poll poll_work(void *context, bool cancellation_requested) {
    work_frame *frame = context;
    (void)cancellation_requested;
    if (!frame->blocking) use_up();
    return fdn_blocking_poll(&frame->job, frame, work) ? FDN_TASK_READY : FDN_TASK_PENDING;
}

static void move_nothing(void *context, void *result) {
    (void)context;
    (void)result;
}

static void drop_frame(void *context) { fdn_dealloc(context); }

static fdn_task *spawn(bool blocking) {
    work_frame *frame = fdn_alloc(sizeof(*frame));
    *frame = (work_frame){.blocking = blocking};
    return fdn_task_spawn(frame, poll_work, move_nothing, drop_frame);
}

static void use_up_pool(void) {
    const uint64_t pool = foundation_runtime_pool_open(1);
    foundation_runtime_pool_submit(pool, spawn(false));
    foundation_runtime_pool_wait(pool);
}

static void use_up_worker(void) {
    fdn_task *task = spawn(true);
    fdn_task_wait(&task, NULL);
}

static void *print_numbers(void *context) {
    (void)context;
    for (unsigned int number = 0;; ++number) say_number(number);
    return NULL;
}

static void use_up_beside(void) {
    pthread_t thread;
    assert(pthread_create(&thread, NULL, print_numbers, NULL) == 0);
    usleep(20000);
    (void)down(0);
}

static void *read_nowhere(void *context) {
    volatile uintptr_t nowhere = 16;
    (void)context;
    say("text");
    (void)*(volatile char *)nowhere;
    return NULL;
}

static void wrong_read(void) { (void)read_nowhere(NULL); }

static void wrong_write(void) {
    volatile char *page = mmap(NULL, 4096, PROT_READ, MAP_PRIVATE | MAP_ANON, -1, 0);
    *page = 1;
}

static void wrong_read_thread(void) {
    pthread_t thread;
    assert(pthread_create(&thread, NULL, read_nowhere, NULL) == 0);
    (void)pthread_join(thread, NULL);
}

static void sent(void) {
    (void)kill(getpid(), SIGSEGV);
    for (;;) pause();
}

static void own_handler(int number) {
    (void)number;
    _exit(7);
}

static unsigned char own_stack[65536];

static void install_own(void) {
    const stack_t stack = {.ss_sp = own_stack, .ss_size = sizeof(own_stack)};
    struct sigaction action = {.sa_handler = own_handler, .sa_flags = SA_ONSTACK};
    assert(sigaltstack(&stack, NULL) == 0);
    assert(sigaction(SIGSEGV, &action, NULL) == 0);
#if defined(__APPLE__)
    assert(sigaction(SIGBUS, &action, NULL) == 0);
#endif
}

static void own_after(void) {
    install_own();
    use_up();
}

static void own_before(void) {
    stack_t stack;
    install_own();
    fdn_stack_watch();
    assert(sigaltstack(NULL, &stack) == 0 && stack.ss_sp == own_stack);
    use_up();
}

static char output[1 << 20];
static char errors[4096];

static size_t collect(int from, char *data, size_t size) {
    size_t length = 0;
    for (;;) {
        char spare[4096];
        const size_t room = size - 1 - length;
        const ssize_t count = read(from, room != 0 ? data + length : spare,
                                   room != 0 ? room : sizeof(spare));
        if (count <= 0) break;
        if (room != 0) length += (size_t)count;
    }
    data[length] = '\0';
    return length;
}

static int run(void (*body)(void), bool watch) {
    int out[2];
    int error[2];
    int status = 0;
    assert(pipe(out) == 0 && pipe(error) == 0);
    const pid_t child = fork();
    assert(child >= 0);
    if (child == 0) {
        (void)dup2(out[1], STDOUT_FILENO);
        (void)dup2(error[1], STDERR_FILENO);
        (void)close(out[0]);
        (void)close(out[1]);
        (void)close(error[0]);
        (void)close(error[1]);
        if (watch) fdn_stack_watch();
        body();
        _exit(9);
    }
    (void)close(out[1]);
    (void)close(error[1]);
    (void)collect(out[0], output, sizeof(output));
    (void)collect(error[0], errors, sizeof(errors));
    (void)close(out[0]);
    (void)close(error[0]);
    assert(waitpid(child, &status, 0) == child);
    return status;
}

static void expect_message(void (*body)(void), const char *text) {
    const int status = run(body, true);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == EXIT_FAILURE);
    assert(strcmp(errors, message) == 0);
#if defined(__GLIBC__)
    if (text != NULL) assert(strcmp(output, text) == 0);
#else
    (void)text;
#endif
}

/* The numbers from zero on, each once. The last line may lack its end. */
static void expect_numbers(void) {
#if defined(__GLIBC__)
    unsigned int next = 0;
    const char *at = output;
    while (*at != '\0') {
        char *end;
        const unsigned long number = strtoul(at, &end, 10);
        if (*end == '\0') break;
        assert(*end == '\n' && number == next);
        ++next;
        at = end + 1;
    }
    assert(next > 100);
#endif
}

static void expect_signal(void (*body)(void)) {
    const int before = run(body, false);
    assert(WIFSIGNALED(before));
    const int after = run(body, true);
    assert(WIFSIGNALED(after) && WTERMSIG(after) == WTERMSIG(before));
    assert(output[0] == '\0' && errors[0] == '\0');
}

int main(void) {
    if (sanitized) {
        /* The sanitizer was first, so its handler stays. */
        struct sigaction before;
        struct sigaction after;
        assert(sigaction(SIGSEGV, NULL, &before) == 0);
        fdn_stack_watch();
        assert(sigaction(SIGSEGV, NULL, &after) == 0);
        if ((before.sa_flags & SA_SIGINFO) != 0) assert(after.sa_sigaction == before.sa_sigaction);
        return 0;
    }
    expect_message(use_up, "text\n");
    expect_message(use_up_large, "text\n");
    expect_message(use_up_pool, "text\n");
    expect_message(use_up_worker, "text\n");
    expect_message(use_up_printing, NULL);
    expect_numbers();
    expect_message(use_up_beside, NULL);
    expect_numbers();
    expect_signal(wrong_read);
    expect_signal(wrong_write);
    expect_signal(wrong_read_thread);
    expect_signal(sent);
    int status = run(own_after, true);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 7);
    status = run(own_before, false);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 7);
    return 0;
}

#else

int main(void) {
    fdn_stack_watch();
    return 0;
}

#endif
