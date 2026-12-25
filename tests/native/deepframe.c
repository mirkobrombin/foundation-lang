#define _GNU_SOURCE
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

enum { page = 4096, room = 256 * 1024, behind = 2 * 1024 * 1024 };

int64_t deep_frame(int32_t depth);
int32_t guard_probe(void);

static void *run(void *argument) {
    (void)argument;
    (void)deep_frame(40);
    return NULL;
}

/* A stack with one guard page and writable memory behind it. */
static int stops(size_t pages) {
    const pid_t child = fork();
    int status = 0;
    if (child == 0) {
        const struct rlimit none = {0, 0};
        const size_t size = room + pages * page;
        char *memory = mmap(NULL, behind + page + size, PROT_READ | PROT_WRITE,
                            MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        pthread_attr_t attributes;
        pthread_t thread;
        (void)setrlimit(RLIMIT_CORE, &none);
        /* A sanitizer would report the fault and exit instead. */
        (void)signal(SIGSEGV, SIG_DFL);
        if (memory == MAP_FAILED || mprotect(memory + behind, page, PROT_NONE) != 0 ||
            pthread_attr_init(&attributes) != 0 ||
            pthread_attr_setstack(&attributes, memory + behind + page, size) != 0 ||
            pthread_create(&thread, &attributes, run, NULL) != 0) {
            _exit(1);
        }
        (void)pthread_join(thread, NULL);
        _exit(0);
    }
    return child > 0 && waitpid(child, &status, 0) == child && WIFSIGNALED(status) &&
           WTERMSIG(status) == SIGSEGV;
}

int32_t guard_probe(void) {
    for (size_t pages = 0; pages < 8; ++pages) {
        if (!stops(pages)) return 1;
    }
    return 0;
}
