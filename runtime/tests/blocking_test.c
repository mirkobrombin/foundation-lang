#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "foundation/runtime.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
typedef DWORD test_thread;
#define test_thread_self GetCurrentThreadId
#define test_thread_equal(left, right) ((left) == (right))
#else
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <unistd.h>
typedef pthread_t test_thread;
#define test_thread_self pthread_self
#define test_thread_equal(left, right) (pthread_equal(left, right) != 0)
#endif

typedef struct blocking_frame {
    fdn_blocking_job *job;
    int32_t input;
    int32_t result;
    uint32_t delay_milliseconds;
    int *polls;
    bool *cancellation_seen;
    bool wait_for_cancellation;
    test_thread *worked;
    bool own;
} blocking_frame;

typedef struct ready_frame {
    int *polls;
} ready_frame;

typedef struct timeout_frame {
    fdn_channel *receiver;
    uint64_t deadline;
    fdn_channel_status result;
} timeout_frame;

static void sleep_milliseconds(uint32_t milliseconds) {
#if defined(_WIN32)
    Sleep(milliseconds);
#else
    struct timespec delay;
    delay.tv_sec = (time_t)(milliseconds / 1000U);
    delay.tv_nsec = (long)(milliseconds % 1000U) * 1000000L;
    while (nanosleep(&delay, &delay) != 0) {
    }
#endif
}

static test_thread main_thread;

static void run_blocking(void *context) {
    blocking_frame *frame = context;
    void *allocation = fdn_alloc(1);
    if (frame->worked != NULL) {
        *frame->worked = test_thread_self();
        assert(fdn_blocking_live_jobs() == (test_thread_equal(*frame->worked, main_thread) ? 1 : 0));
    }
    if (frame->wait_for_cancellation) {
        while (!fdn_task_cancellation_current()) {
            sleep_milliseconds(1);
        }
        *frame->cancellation_seen = true;
    } else {
        sleep_milliseconds(frame->delay_milliseconds);
    }
    frame->result = frame->input * 2;
    fdn_dealloc(allocation);
}

static fdn_task_poll poll_blocking(void *context, bool cancellation_requested) {
    blocking_frame *frame = context;
    ++*frame->polls;
    if (cancellation_requested && frame->cancellation_seen != NULL) {
        *frame->cancellation_seen = true;
    }
    if (!(frame->own ? fdn_blocking_poll_own : fdn_blocking_poll)(&frame->job, frame, run_blocking)) {
        return FDN_TASK_PENDING;
    }
    return FDN_TASK_READY;
}

static void move_blocking_result(void *context, void *result) {
    blocking_frame *frame = context;
    *(int32_t *)result = frame->result;
}

static void drop_blocking_frame(void *context) {
    blocking_frame *frame = context;
    assert(frame->job == NULL);
    fdn_dealloc(frame);
}

static fdn_task *spawn_blocking(int32_t input, uint32_t delay_milliseconds,
                                int *polls, bool *cancellation_seen,
                                bool wait_for_cancellation) {
    blocking_frame *frame = fdn_alloc(sizeof(*frame));
    frame->job = NULL;
    frame->input = input;
    frame->result = 0;
    frame->delay_milliseconds = delay_milliseconds;
    frame->polls = polls;
    frame->cancellation_seen = cancellation_seen;
    frame->wait_for_cancellation = wait_for_cancellation;
    frame->worked = NULL;
    frame->own = true;
    return fdn_task_spawn(frame, poll_blocking, move_blocking_result,
                          drop_blocking_frame);
}

static fdn_task *spawn_worked(int32_t input, int *polls, test_thread *worked) {
    blocking_frame *frame = fdn_alloc(sizeof(*frame));
    *frame = (blocking_frame){.input = input, .polls = polls, .worked = worked, .own = true};
    return fdn_task_spawn(frame, poll_blocking, move_blocking_result, drop_blocking_frame);
}

typedef struct parent_frame {
    fdn_task *child;
    int *polls;
    test_thread *worked;
    int32_t result;
} parent_frame;

static fdn_task_poll poll_parent(void *context, bool cancellation_requested) {
    parent_frame *frame = context;
    (void)cancellation_requested;
    if (frame->child == NULL) frame->child = spawn_worked(5, frame->polls, frame->worked);
    return fdn_task_poll_wait(&frame->child, &frame->result) ? FDN_TASK_READY : FDN_TASK_PENDING;
}

static void move_parent_result(void *context, void *result) {
    *(int32_t *)result = ((parent_frame *)context)->result;
}

static void drop_parent_frame(void *context) { fdn_dealloc(context); }

static fdn_task_poll poll_ready(void *context, bool cancellation_requested) {
    ready_frame *frame = context;
    (void)cancellation_requested;
    ++*frame->polls;
    return FDN_TASK_READY;
}

static void move_void_result(void *context, void *result) {
    (void)context;
    (void)result;
}

static void drop_ready_frame(void *context) { fdn_dealloc(context); }

static fdn_task *spawn_ready(int *polls) {
    ready_frame *frame = fdn_alloc(sizeof(*frame));
    frame->polls = polls;
    return fdn_task_spawn(frame, poll_ready, move_void_result, drop_ready_frame);
}

static fdn_task_poll poll_timeout(void *context, bool cancellation_requested) {
    timeout_frame *frame = context;
    fdn_channel_select_case selection = {
        frame->receiver,
        NULL,
        FDN_CHANNEL_SELECT_RECEIVE,
    };
    size_t selected = SIZE_MAX;
    (void)cancellation_requested;
    const fdn_channel_status status = fdn_channel_poll_select(
        frame, &selection, 1, frame->deadline, &selected);
    if (status == FDN_CHANNEL_PENDING) {
        return FDN_TASK_PENDING;
    }
    frame->result = status;
    return FDN_TASK_READY;
}

static void move_timeout_result(void *context, void *result) {
    timeout_frame *frame = context;
    *(fdn_channel_status *)result = frame->result;
}

static void drop_timeout_frame(void *context) { fdn_dealloc(context); }

static fdn_task *spawn_timeout(fdn_channel *receiver, uint64_t delay_nanoseconds) {
    timeout_frame *frame = fdn_alloc(sizeof(*frame));
    const uint64_t now = fdn_monotonic_nanoseconds();
    frame->receiver = receiver;
    frame->deadline = now + delay_nanoseconds;
    frame->result = FDN_CHANNEL_PENDING;
    return fdn_task_spawn(frame, poll_timeout, move_timeout_result,
                          drop_timeout_frame);
}

/* A thread that could only sleep does work of the runtime itself, and any other task, also one that
   waits for somebody else or for a time, sends the work to another thread. */
static void test_place(void) {
    int polls = 0;
    int32_t result = 0;
    test_thread worked;
    fdn_task *blocking = spawn_worked(4, &polls, &worked);
    fdn_task_wait(&blocking, &result);
    assert(result == 8 && polls == 2);
    assert(test_thread_equal(worked, main_thread));

    parent_frame *frame = fdn_alloc(sizeof(*frame));
    *frame = (parent_frame){.polls = &polls, .worked = &worked};
    fdn_task *parent = fdn_task_spawn(frame, poll_parent, move_parent_result, drop_parent_frame);
    fdn_task_wait(&parent, &result);
    assert(result == 10);
    assert(test_thread_equal(worked, main_thread));

    fdn_task *ready = spawn_ready(&polls);
    blocking = spawn_worked(6, &polls, &worked);
    fdn_task_wait(&blocking, &result);
    assert(result == 12);
    assert(!test_thread_equal(worked, main_thread));
    fdn_task_wait(&ready, NULL);

    fdn_channel *sender;
    fdn_channel *receiver;
    fdn_channel_open(sizeof(int32_t), 0, NULL, &sender, &receiver);
    fdn_task *timeout = spawn_timeout(receiver, UINT64_C(5000000));
    blocking = spawn_worked(7, &polls, &worked);
    fdn_task_wait(&blocking, &result);
    assert(result == 14);
    assert(!test_thread_equal(worked, main_thread));
    fdn_channel_status status = FDN_CHANNEL_PENDING;
    fdn_task_wait(&timeout, &status);
    assert(status == FDN_CHANNEL_TIMEOUT);
    fdn_channel_drop_sender(&sender);
    fdn_channel_drop_receiver(&receiver);

    test_thread both[2];
    fdn_task *first = spawn_worked(1, &polls, &both[0]);
    fdn_task *second = spawn_worked(2, &polls, &both[1]);
    fdn_task_wait(&first, &result);
    fdn_task_wait(&second, &result);
    assert(result == 4);
    assert(!test_thread_equal(both[0], main_thread));
    assert(!test_thread_equal(both[1], main_thread));

    /* Cancelled before it starts, the work sees it in place as well. */
    bool cancellation_seen = false;
    blocking = spawn_blocking(5, 0, &polls, &cancellation_seen, true);
    fdn_task_drop(&blocking);
    assert(cancellation_seen);
    assert(!fdn_task_cancellation_current());
    assert(fdn_blocking_live_jobs() == 0);
    assert(fdn_task_live_count() == 0);
}

typedef struct work_frame {
    fdn_blocking_job *job;
    fdn_blocking_work_fn work;
    void *argument;
    bool own;
} work_frame;

static void run_work(void *context) {
    work_frame *frame = context;
    frame->work(frame->argument);
}

static fdn_task_poll poll_work(void *context, bool cancellation_requested) {
    work_frame *frame = context;
    (void)cancellation_requested;
    return (frame->own ? fdn_blocking_poll_own : fdn_blocking_poll)(&frame->job, frame, run_work)
        ? FDN_TASK_READY : FDN_TASK_PENDING;
}

static void drop_frame(void *context) { fdn_dealloc(context); }

static fdn_task *spawn_work(fdn_blocking_work_fn work, void *argument, bool own) {
    work_frame *frame = fdn_alloc(sizeof(*frame));
    *frame = (work_frame){.work = work, .argument = argument, .own = own};
    return fdn_task_spawn(frame, poll_work, move_void_result, drop_frame);
}

static void work_place(void *argument) { *(test_thread *)argument = test_thread_self(); }

/* Native code of a program can notice its thread, so it never runs on the one that waits. */
static void test_foreign_place(void) {
    test_thread worked;
    fdn_task *task = spawn_work(work_place, &worked, false);
    fdn_task_wait(&task, NULL);
    assert(!test_thread_equal(worked, main_thread));
    task = spawn_work(work_place, &worked, true);
    fdn_task_wait(&task, NULL);
    assert(test_thread_equal(worked, main_thread));
}

/* A pool that is cancelled or shut down while its only task is in the work. */
static void test_pool(bool own) {
    int polls = 0;
    bool cancellation_seen = false;
    uint64_t pool = foundation_runtime_pool_open(1);
    blocking_frame *frame = fdn_alloc(sizeof(*frame));
    *frame = (blocking_frame){.polls = &polls, .cancellation_seen = &cancellation_seen,
                              .wait_for_cancellation = true, .own = own};
    foundation_runtime_pool_submit(
        pool, fdn_task_spawn(frame, poll_blocking, move_blocking_result, drop_blocking_frame));
    sleep_milliseconds(20);
    foundation_runtime_pool_cancel(pool);
    assert(cancellation_seen);
    foundation_runtime_pool_release(pool);

    int done = 0;
    pool = foundation_runtime_pool_open(1);
    for (int index = 0; index < 3; ++index) {
        frame = fdn_alloc(sizeof(*frame));
        *frame = (blocking_frame){.polls = &done, .delay_milliseconds = 10, .own = own};
        foundation_runtime_pool_submit(
            pool, fdn_task_spawn(frame, poll_blocking, move_blocking_result, drop_blocking_frame));
        sleep_milliseconds(5);
    }
    foundation_runtime_pool_wait(pool);
    assert(done == 6);
    foundation_runtime_pool_release(pool);
}

static void work_until_requested(void *argument) {
    while (!foundation_runtime_cancellation_requested(*(uint64_t *)argument)) sleep_milliseconds(1);
}

static void work_request(void *argument) {
    sleep_milliseconds(20);
    foundation_runtime_cancellation_request(*(uint64_t *)argument);
}

/* Somebody on another thread cancels what the work asks for. */
static void test_cancelled_outside(bool own) {
    uint64_t source = foundation_runtime_cancellation_open();
    const uint64_t pool = foundation_runtime_pool_open(1);
    foundation_runtime_pool_submit(pool, spawn_work(work_request, &source, own));
    fdn_task *task = spawn_work(work_until_requested, &source, own);
    fdn_task_wait(&task, NULL);
    foundation_runtime_pool_wait(pool);
    foundation_runtime_pool_release(pool);
    foundation_runtime_cancellation_release(source);
}

typedef struct give_frame {
    fdn_channel *sender;
    fdn_blocking_job *job;
    int32_t value;
    int step;
} give_frame;

static void work_short(void *argument) {
    (void)argument;
    sleep_milliseconds(20);
}

/* Sends one value and closes the channel after that. */
static fdn_task_poll poll_give(void *context, bool cancellation_requested) {
    give_frame *frame = context;
    (void)cancellation_requested;
    if (frame->step == 0) {
        if (!fdn_blocking_poll(&frame->job, frame, work_short)) return FDN_TASK_PENDING;
        frame->step = 1;
    }
    if (frame->step == 1) {
        const fdn_channel_status status = fdn_channel_poll_send(frame->sender, &frame->value);
        if (status == FDN_CHANNEL_PENDING) return FDN_TASK_PENDING;
        assert(status == FDN_CHANNEL_READY);
        frame->step = 2;
    }
    if (!fdn_blocking_poll(&frame->job, frame, work_short)) return FDN_TASK_PENDING;
    fdn_channel_drop_sender(&frame->sender);
    return FDN_TASK_READY;
}

typedef struct take_frame {
    fdn_channel *receiver;
    int32_t value;
    int count;
} take_frame;

static fdn_task_poll poll_take(void *context, bool cancellation_requested) {
    take_frame *frame = context;
    (void)cancellation_requested;
    for (;;) {
        const fdn_channel_status status = fdn_channel_poll_receive(frame->receiver, &frame->value);
        if (status == FDN_CHANNEL_PENDING) return FDN_TASK_PENDING;
        if (status == FDN_CHANNEL_CLOSED) return FDN_TASK_READY;
        assert(status == FDN_CHANNEL_READY);
        assert(frame->value == 7);
        ++frame->count;
    }
}

static void move_take_result(void *context, void *result) {
    *(int *)result = ((take_frame *)context)->count;
}

/* A value and the end of a channel come from another thread while the work goes on, which only ends
   after the task that waits for them took them. */
#if defined(_WIN32)
static volatile LONG channel_taken;
#define channel_taken_set(value) ((void)InterlockedExchange(&channel_taken, (value)))
#define channel_taken_get() (InterlockedCompareExchange(&channel_taken, 0, 0) != 0)
#else
static atomic_bool channel_taken;
#define channel_taken_set(value) atomic_store(&channel_taken, (value) != 0)
#define channel_taken_get() atomic_load(&channel_taken)
#endif

static void work_until_taken(void *argument) {
    int *turns = argument;
    for (*turns = 0; *turns < 5000 && !channel_taken_get(); ++*turns) sleep_milliseconds(1);
}

static fdn_task_poll poll_taken(void *context, bool cancellation_requested) {
    if (poll_take(context, cancellation_requested) == FDN_TASK_PENDING) return FDN_TASK_PENDING;
    channel_taken_set(1);
    return FDN_TASK_READY;
}

static void test_channel_outside(bool own) {
    give_frame *give = fdn_alloc(sizeof(*give));
    take_frame *take = fdn_alloc(sizeof(*take));
    *give = (give_frame){.value = 7};
    *take = (take_frame){0};
    fdn_channel_open(sizeof(int32_t), 0, NULL, &give->sender, &take->receiver);
    channel_taken_set(0);
    const uint64_t pool = foundation_runtime_pool_open(1);
    foundation_runtime_pool_submit(
        pool, fdn_task_spawn(give, poll_give, move_void_result, drop_frame));
    fdn_channel *receiver = take->receiver;
    fdn_task *taking = fdn_task_spawn(take, poll_taken, move_take_result, drop_frame);
    int turns = 0;
    fdn_task *task = spawn_work(work_until_taken, &turns, own);
    fdn_task_wait(&task, NULL);
    assert(turns < 5000);
    int count = 0;
    fdn_task_wait(&taking, &count);
    assert(count == 1);
    fdn_channel_drop_receiver(&receiver);
    foundation_runtime_pool_wait(pool);
    foundation_runtime_pool_release(pool);
}

static void work_twice(void *argument) { *(int *)argument *= 2; }

/* A callback of the work starts tasks, waits for them, opens a pool and blocks again. */
static void work_inside(void *argument) {
    int polls = 0;
    int32_t result = 0;
    int value = 21;
    fdn_task *first = spawn_blocking(1, 5, &polls, NULL, false);
    fdn_task *second = spawn_blocking(2, 1, &polls, NULL, false);
    fdn_task_wait(&first, &result);
    assert(result == 2);
    fdn_task_wait(&second, &result);
    assert(result == 4);
    for (int own = 0; own < 2; ++own) {
        fdn_task *alone = spawn_work(work_twice, &value, own != 0);
        fdn_task_wait(&alone, NULL);
    }
    assert(value == 84);
    bool cancellation_seen = false;
    fdn_task *dropped = spawn_blocking(3, 0, &polls, &cancellation_seen, true);
    fdn_task_drop(&dropped);
    assert(cancellation_seen);
    assert(!fdn_task_cancellation_current());
    const uint64_t pool = foundation_runtime_pool_open(1);
    foundation_runtime_pool_submit(pool, spawn_work(work_twice, &value, false));
    foundation_runtime_pool_wait(pool);
    foundation_runtime_pool_release(pool);
    *(int *)argument = value;
}

static void test_inside(bool own) {
    int value = 0;
    fdn_task *task = spawn_work(work_inside, &value, own);
    fdn_task_wait(&task, NULL);
    assert(value == 168);
    assert(fdn_blocking_live_jobs() == 0);
    assert(fdn_task_live_count() == 0);
}

#if !defined(_WIN32)
static int signal_pipe[2];
static volatile sig_atomic_t signal_count;

static void note_signal(int number) {
    (void)number;
    ++signal_count;
}

static void *signal_then_write(void *context) {
    (void)context;
    sleep_milliseconds(50);
    assert(kill(getpid(), SIGUSR1) == 0);
    sleep_milliseconds(50);
    assert(write(signal_pipe[1], "line\n", 5) == 5);
    return NULL;
}

static void work_read(void *argument) {
    char data[5];
    *(ssize_t *)argument = read(signal_pipe[0], data, sizeof(data));
}

typedef struct line_result {
    int32_t status;
    fdn_string line;
    bool eof;
} line_result;

static void work_read_line(void *argument) {
    line_result *result = argument;
    result->status = foundation_runtime_io_read_stdin_line(&result->line, &result->eof);
}

/* A handler that does not ask the system to restart calls must not end the read of a line, nor the
   read of native code, which the signal of the process does not reach on its worker. */
static void test_signal(void) {
    struct sigaction previous;
    struct sigaction action = {.sa_handler = note_signal};
    sigset_t signals;
    sigset_t before;
    pthread_t thread;
    assert(sigaction(SIGUSR1, &action, &previous) == 0);
    assert(pipe(signal_pipe) == 0);
    sigemptyset(&signals);
    sigaddset(&signals, SIGUSR1);
    for (int own = 0; own < 2; ++own) {
        /* The thread that sends must not be the one that gets the signal. */
        assert(pthread_sigmask(SIG_BLOCK, &signals, &before) == 0);
        assert(pthread_create(&thread, NULL, signal_then_write, NULL) == 0);
        assert(pthread_sigmask(SIG_SETMASK, &before, NULL) == 0);
        if (own != 0) {
            const int input = dup(STDIN_FILENO);
            assert(dup2(signal_pipe[0], STDIN_FILENO) == STDIN_FILENO);
            line_result result = {.line = fdn_string_static("", 0)};
            fdn_task *task = spawn_work(work_read_line, &result, true);
            fdn_task_wait(&task, NULL);
            assert(result.status == 0 && !result.eof);
            assert(result.line.length == 4 && memcmp(result.line.data, "line", 4) == 0);
            fdn_string_drop(&result.line);
            if (input >= 0) {
                assert(dup2(input, STDIN_FILENO) == STDIN_FILENO);
                assert(close(input) == 0);
            }
        } else {
            ssize_t count = 0;
            fdn_task *task = spawn_work(work_read, &count, false);
            fdn_task_wait(&task, NULL);
            assert(count == 5);
        }
        assert(pthread_join(thread, NULL) == 0);
        assert(signal_count == own + 1);
    }
    assert(close(signal_pipe[0]) == 0 && close(signal_pipe[1]) == 0);
    assert(sigaction(SIGUSR1, &previous, NULL) == 0);
}
#endif

int main(void) {
    main_thread = test_thread_self();
    test_place();
    test_foreign_place();
    for (int own = 0; own < 2; ++own) {
        test_pool(own != 0);
        test_cancelled_outside(own != 0);
        test_channel_outside(own != 0);
        test_inside(own != 0);
    }
#if !defined(_WIN32)
    test_signal();
#endif
    int blocking_polls = 0;
    int ready_polls = 0;
    int32_t result = 0;
    fdn_task *blocking = spawn_blocking(21, 20, &blocking_polls, NULL, false);
    fdn_task *ready = spawn_ready(&ready_polls);

    fdn_task_wait(&blocking, &result);
    assert(result == 42);
    assert(blocking_polls == 2);
    assert(ready_polls == 1);
    fdn_task_wait(&ready, NULL);
    assert(fdn_blocking_live_jobs() == 0);

    fdn_task *saturated[4];
    int saturated_polls[4] = {0};
    for (size_t index = 0; index < 4; ++index) {
        saturated[index] = spawn_blocking(1, 1000,
                                          &saturated_polls[index], NULL,
                                          false);
    }
    int fast_polls = 0;
    fdn_task *fast = spawn_blocking(3, 0, &fast_polls, NULL, false);
    const uint64_t fast_started = fdn_monotonic_nanoseconds();
    fdn_task_wait(&fast, &result);
    const uint64_t fast_elapsed =
        fdn_monotonic_nanoseconds() - fast_started;
    assert(result == 6);
    assert(fast_elapsed < UINT64_C(500000000));
    (void)fast_elapsed;
    for (size_t index = 0; index < 4; ++index) {
        fdn_task_wait(&saturated[index], &result);
        assert(result == 2);
    }
    assert(fdn_blocking_live_jobs() == 0);

    bool cancellation_seen = false;
    blocking = spawn_blocking(5, 20, &blocking_polls, &cancellation_seen,
                              false);
    ready = spawn_ready(&ready_polls);
    fdn_task_wait(&ready, NULL);
    fdn_task_drop(&blocking);
    assert(cancellation_seen);
    assert(fdn_blocking_live_jobs() == 0);

    cancellation_seen = false;
    blocking = spawn_blocking(5, 0, &blocking_polls, &cancellation_seen, true);
    ready = spawn_ready(&ready_polls);
    fdn_task_wait(&ready, NULL);
    fdn_task_drop(&blocking);
    assert(cancellation_seen);
    assert(fdn_blocking_live_jobs() == 0);

    fdn_channel *sender;
    fdn_channel *receiver;
    fdn_channel_open(sizeof(int32_t), 0, NULL, &sender, &receiver);
    blocking = spawn_blocking(9, 50, &blocking_polls, NULL, false);
    fdn_task *timeout = spawn_timeout(receiver, UINT64_C(5000000));
    fdn_channel_status timeout_status = FDN_CHANNEL_PENDING;
    fdn_task_wait(&timeout, &timeout_status);
    assert(timeout_status == FDN_CHANNEL_TIMEOUT);
    fdn_task_wait(&blocking, &result);
    assert(result == 18);
    fdn_channel_drop_sender(&sender);
    fdn_channel_drop_receiver(&receiver);

    assert(fdn_blocking_live_jobs() == 0);
    assert(fdn_task_live_count() == 0);
    assert(fdn_channel_live_count() == 0);
    assert(fdn_live_allocations() == 0);
    return 0;
}
