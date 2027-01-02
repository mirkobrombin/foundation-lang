#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Copies of a build that each do a part of its work and send back what they made. A copy starts
 * with everything that the build knows, and the build works alone when one cannot be made. */

#if defined(__linux__)

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sched.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum { HELPERS_MOST = 16 };

struct helper {
    pid_t process;
    int channel;
    uint8_t *data;
    size_t length;
    size_t capacity;
    bool complete;
};

/* The jobs of all copies, in memory that they share. Each job is there once. A copy that does a
 * job adds the ones that it leads to, so the copies are done when no job is open. */
struct jobs {
    _Atomic uint64_t first;
    _Atomic uint64_t last;
    _Atomic uint64_t open;
    _Atomic bool stopped;
    uint64_t count;
    /* By place in the line, the job plus one. Behind them one mark for each job. */
    _Atomic uint32_t line[];
};

static struct jobs *jobs;
static size_t jobs_size;
static struct helper helpers[HELPERS_MOST];
static uint64_t helper_count;
static int answer_channel = -1;

/* A copy holds only the thread that made it, so a lock of another one would never open. */
static bool has_one_thread(void) {
    DIR *const threads = opendir("/proc/self/task");
    if (threads == NULL) return false;
    unsigned count = 0;
    for (const struct dirent *entry = readdir(threads); entry != NULL; entry = readdir(threads)) {
        if (entry->d_name[0] != '.') ++count;
    }
    closedir(threads);
    return count == 1;
}

uint64_t foundation_build_processors(void) {
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    if (sched_getaffinity(0, sizeof allowed, &allowed) != 0) return 1;
    return (uint64_t)CPU_COUNT(&allowed);
}

static _Atomic uint32_t *job_mark(uint64_t job) { return &jobs->line[jobs->count + job]; }

void foundation_build_job_add(uint64_t job) {
    if (jobs == NULL || job >= jobs->count) return;
    if (atomic_exchange_explicit(job_mark(job), 1, memory_order_relaxed) != 0) return;
    atomic_fetch_add_explicit(&jobs->open, 1, memory_order_relaxed);
    const uint64_t place = atomic_fetch_add_explicit(&jobs->last, 1, memory_order_relaxed);
    atomic_store_explicit(&jobs->line[place], (uint32_t)job + 1, memory_order_release);
}

/* Call this after the jobs that a job leads to were added. */
void foundation_build_job_done(void) {
    atomic_fetch_sub_explicit(&jobs->open, 1, memory_order_release);
}

/* Returns the next job plus one, or 0 when there will be none. */
uint64_t foundation_build_job_next(void) {
    for (;;) {
        if (atomic_load_explicit(&jobs->stopped, memory_order_relaxed)) return 0;
        uint64_t first = atomic_load_explicit(&jobs->first, memory_order_relaxed);
        const uint32_t job = first < jobs->count ?
            atomic_load_explicit(&jobs->line[first], memory_order_acquire) : 0;
        if (job != 0) {
            if (atomic_compare_exchange_strong_explicit(&jobs->first, &first, first + 1,
                                                        memory_order_relaxed,
                                                        memory_order_relaxed)) return job;
            continue;
        }
        if (atomic_load_explicit(&jobs->open, memory_order_acquire) == 0) return 0;
        nanosleep(&(struct timespec){.tv_nsec = 20000}, NULL);
    }
}

static bool open_jobs(uint64_t count) {
    if (count == 0 || count >= UINT32_MAX) return false;
    jobs_size = sizeof *jobs + (size_t)count * 2 * sizeof jobs->line[0];
    void *const block = mmap(NULL, jobs_size, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS,
                             -1, 0);
    if (block == MAP_FAILED) return false;
    jobs = block;
    jobs->count = count;
    return true;
}

static void close_jobs(void) {
    if (jobs != NULL) munmap(jobs, jobs_size);
    jobs = NULL;
}

static void discard_helpers(void) {
    for (uint64_t i = 0; i < helper_count; ++i) {
        if (helpers[i].channel >= 0) close(helpers[i].channel);
        kill(helpers[i].process, SIGKILL);
        while (waitpid(helpers[i].process, NULL, 0) < 0 && errno == EINTR) {}
        free(helpers[i].data);
    }
    helper_count = 0;
    close_jobs();
}

/* Returns 0 in a build that stays alone, the number of copies plus 256 in the build, and the
 * number of the copy, which starts at one, in a copy. */
uint64_t foundation_build_helpers_start(uint64_t count, uint64_t job_count, uint64_t job) {
    if (count < 2 || count > HELPERS_MOST || helper_count != 0 || !has_one_thread() ||
        !open_jobs(job_count)) return 0;
    foundation_build_job_add(job);
    const pid_t parent = getpid();
    for (uint64_t i = 0; i < count; ++i) {
        int ends[2];
        if (pipe2(ends, O_CLOEXEC) != 0) {
            discard_helpers();
            return 0;
        }
        const pid_t process = fork();
        if (process < 0) {
            close(ends[0]);
            close(ends[1]);
            discard_helpers();
            return 0;
        }
        if (process == 0) {
            prctl(PR_SET_PDEATHSIG, SIGKILL);
            if (getppid() != parent) _exit(1);
            close(ends[0]);
            for (uint64_t k = 0; k < i; ++k) close(helpers[k].channel);
            helper_count = 0;
            answer_channel = ends[1];
            /* The build does again what a copy cannot do, and reports it then. */
            const int nowhere = open("/dev/null", O_WRONLY | O_CLOEXEC);
            if (nowhere < 0 || dup2(nowhere, STDERR_FILENO) < 0 ||
                dup2(nowhere, STDOUT_FILENO) < 0) _exit(1);
            return i + 1;
        }
        close(ends[1]);
        helpers[i] = (struct helper){.process = process, .channel = ends[0]};
        helper_count = i + 1;
    }
    return 256 + count;
}

void foundation_build_helper_finish(const uint8_t *data, uint64_t length) {
    while (length != 0) {
        const ssize_t written = write(answer_channel, data, length);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) _exit(1);
        data += written;
        length -= (uint64_t)written;
    }
    _exit(0);
}

static void end_helper(struct helper *helper) {
    close(helper->channel);
    helper->channel = -1;
    int status = 1;
    pid_t ended;
    do ended = waitpid(helper->process, &status, 0);
    while (ended < 0 && errno == EINTR);
    helper->complete = ended == helper->process && WIFEXITED(status) && WEXITSTATUS(status) == 0;
    /* The job of a copy that broke off stays open, and the others would wait for its end. */
    if (!helper->complete) atomic_store(&jobs->stopped, true);
}

static bool read_helper(struct helper *helper) {
    if (helper->capacity - helper->length < 65536) {
        const size_t capacity = helper->capacity * 2 + 262144;
        uint8_t *const grown = realloc(helper->data, capacity);
        if (grown == NULL) return false;
        helper->data = grown;
        helper->capacity = capacity;
    }
    const ssize_t count = read(helper->channel, helper->data + helper->length,
                               helper->capacity - helper->length);
    if (count < 0) return errno == EINTR;
    helper->length += (size_t)count;
    return count != 0;
}

void foundation_build_helpers_wait(void) {
    uint64_t open_channels = helper_count;
    while (open_channels != 0) {
        struct pollfd channels[HELPERS_MOST];
        for (uint64_t i = 0; i < helper_count; ++i) {
            channels[i] = (struct pollfd){.fd = helpers[i].channel, .events = POLLIN};
        }
        if (poll(channels, (nfds_t)helper_count, -1) < 0) {
            if (errno == EINTR) continue;
            break;
        }
        for (uint64_t i = 0; i < helper_count; ++i) {
            if (channels[i].fd < 0 || channels[i].revents == 0 || read_helper(&helpers[i])) continue;
            end_helper(&helpers[i]);
            --open_channels;
        }
    }
    for (uint64_t i = 0; i < helper_count; ++i) {
        if (helpers[i].channel < 0) continue;
        atomic_store(&jobs->stopped, true);
        end_helper(&helpers[i]);
    }
    close_jobs();
}

/* What a copy sent, or null when it did not finish. */
const uint8_t *foundation_build_helper_answer(uint64_t number, uint64_t *length) {
    *length = 0;
    if (number == 0 || number > helper_count || !helpers[number - 1].complete) return NULL;
    *length = helpers[number - 1].length;
    return helpers[number - 1].data;
}

void foundation_build_helpers_release(void) {
    for (uint64_t i = 0; i < helper_count; ++i) free(helpers[i].data);
    helper_count = 0;
}

#else

#include <stdlib.h>

uint64_t foundation_build_processors(void) { return 1; }

uint64_t foundation_build_helpers_start(uint64_t count, uint64_t job_count, uint64_t job) {
    (void)count;
    (void)job_count;
    (void)job;
    return 0;
}

void foundation_build_job_add(uint64_t job) { (void)job; }

void foundation_build_job_done(void) {}

uint64_t foundation_build_job_next(void) { return 0; }

void foundation_build_helper_finish(const uint8_t *data, uint64_t length) {
    (void)data;
    (void)length;
    exit(1);
}

void foundation_build_helpers_wait(void) {}

const uint8_t *foundation_build_helper_answer(uint64_t number, uint64_t *length) {
    (void)number;
    *length = 0;
    return NULL;
}

void foundation_build_helpers_release(void) {}

#endif
