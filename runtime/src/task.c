#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "foundation/runtime.h"
#include "core_internal.h"
#include "task_internal.h"

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#include <time.h>
#endif

#if defined(_MSC_VER)
#define FDN_THREAD_LOCAL __declspec(thread)
#else
#define FDN_THREAD_LOCAL _Thread_local FDN_RUNTIME_TLS_MODEL
#endif

typedef struct fdn_local_cell {
    struct fdn_local_cell *next;
    uintptr_t key;
    void *environment;
    fdn_shared_call invoke;
    void (*drop)(void *);
    intptr_t borrows;
} fdn_local_cell;

typedef struct fdn_local_table {
    fdn_local_cell *cells;
    fdn_local_cell **index;
    size_t index_capacity;
    size_t index_count;
    uintptr_t *pending;
    size_t pending_count;
    size_t pending_capacity;
    bool closed;
} fdn_local_table;

static void fdn_local_table_close(fdn_local_table *table);

static FDN_THREAD_LOCAL fdn_task *fdn_task_queue_head;
static FDN_THREAD_LOCAL fdn_task *fdn_task_queue_tail;
static FDN_THREAD_LOCAL size_t fdn_task_count;
static FDN_THREAD_LOCAL bool fdn_task_current_cancellation;
static FDN_THREAD_LOCAL fdn_task_cancel_check_fn fdn_task_cancellation_check;
static FDN_THREAD_LOCAL void *fdn_task_cancellation_context;
static FDN_THREAD_LOCAL fdn_task *fdn_task_current;
static FDN_THREAD_LOCAL fdn_task_idle_wake_fn fdn_task_timer_wake;
static FDN_THREAD_LOCAL fdn_task_idle_deadline_fn fdn_task_timer_deadline;
static FDN_THREAD_LOCAL fdn_task_idle_sleep_fn fdn_task_timer_sleep;
static FDN_THREAD_LOCAL unsigned int fdn_task_turns;
static FDN_THREAD_LOCAL fdn_task *fdn_task_transfer_target;
static FDN_THREAD_LOCAL fdn_task_cancel_check_fn fdn_task_transfer_cancel;
static FDN_THREAD_LOCAL void *fdn_task_transfer_context;

typedef struct fdn_task_external_hub fdn_task_external_hub;
typedef struct fdn_task_remote_wake fdn_task_remote_wake;

struct fdn_task_external_source {
    struct fdn_task_external_source *next;
    fdn_task_external_hub *hub;
    fdn_task_external_wake_fn wake;
    void *context;
};

struct fdn_task_external_hub {
    fdn_task_external_source *sources;
    bool notified;
    /* Set while the thread waits in its wait source, so that a notice ends that wait. */
    fdn_task_interrupt_fn interrupt;
    void *interrupt_context;
#if defined(_WIN32)
    CRITICAL_SECTION lock;
    CONDITION_VARIABLE ready;
#else
    pthread_mutex_t lock;
    pthread_cond_t ready;
#endif
};

struct fdn_task_remote_wake {
    fdn_task_remote_wake *next;
    fdn_task *task;
    unsigned int status;
};

struct fdn_task_executor_mailbox {
    fdn_task_remote_wake *head;
    fdn_task_remote_wake *tail;
    fdn_task_external_source *source;
#if defined(_WIN32)
    CRITICAL_SECTION lock;
#else
    pthread_mutex_t lock;
#endif
};

static FDN_THREAD_LOCAL fdn_task_external_hub *fdn_task_external_current;
static FDN_THREAD_LOCAL fdn_task_executor_mailbox *fdn_task_executor_current;
static FDN_THREAD_LOCAL size_t fdn_supervisor_count;
static FDN_THREAD_LOCAL fdn_task_wait_fn fdn_task_wait_source;
static FDN_THREAD_LOCAL fdn_task_interrupt_fn fdn_task_wait_interrupt;
static FDN_THREAD_LOCAL void *fdn_task_wait_context;
static FDN_THREAD_LOCAL fdn_task *fdn_task_held;
static FDN_THREAD_LOCAL fdn_task_start_fn fdn_task_held_start;
static FDN_THREAD_LOCAL void *fdn_task_held_context;

static void fdn_task_wake_local(fdn_task *task, unsigned int status);

static void fdn_task_executor_lock(fdn_task_executor_mailbox *executor) {
#if defined(_WIN32)
    EnterCriticalSection(&executor->lock);
#else
    if (pthread_mutex_lock(&executor->lock) != 0) {
        fdn_panic_cstr("task executor mailbox lock failed");
    }
#endif
}

static void fdn_task_executor_unlock(fdn_task_executor_mailbox *executor) {
#if defined(_WIN32)
    LeaveCriticalSection(&executor->lock);
#else
    if (pthread_mutex_unlock(&executor->lock) != 0) {
        fdn_panic_cstr("task executor mailbox unlock failed");
    }
#endif
}

static bool fdn_task_executor_drain(void *context) {
    fdn_task_executor_mailbox *executor = context;
    fdn_task_remote_wake *head;
    bool woke = false;
    if (executor == NULL || executor != fdn_task_executor_current) {
        fdn_panic_cstr("task executor mailbox belongs to a different executor");
    }
    fdn_task_executor_lock(executor);
    head = executor->head;
    executor->head = NULL;
    executor->tail = NULL;
    fdn_task_executor_unlock(executor);
    while (head != NULL) {
        fdn_task_remote_wake *next = head->next;
        if (head->task == NULL || head->task->executor != executor) {
            fdn_panic_cstr("task executor mailbox contains an invalid wake");
        }
        fdn_task_wake_local(head->task, head->status);
        fdn_dealloc(head);
        head = next;
        woke = true;
    }
    return woke;
}

static fdn_task_executor_mailbox *fdn_task_executor_open(void) {
    fdn_task_executor_mailbox *executor;
    if (fdn_task_executor_current != NULL) {
        return fdn_task_executor_current;
    }
    executor = fdn_alloc(sizeof(*executor));
    executor->head = NULL;
    executor->tail = NULL;
    executor->source = NULL;
#if defined(_WIN32)
    InitializeCriticalSection(&executor->lock);
#else
    if (pthread_mutex_init(&executor->lock, NULL) != 0) {
        fdn_panic_cstr("task executor mailbox initialization failed");
    }
#endif
    fdn_task_executor_current = executor;
    executor->source = fdn_task_external_source_open(fdn_task_executor_drain, executor);
    return executor;
}

static void fdn_task_executor_close_if_idle(void) {
    fdn_task_executor_mailbox *executor;
    if (fdn_task_count != 0 || fdn_task_executor_current == NULL) {
        return;
    }
    executor = fdn_task_executor_current;
    fdn_task_executor_lock(executor);
    if (executor->head != NULL || executor->tail != NULL) {
        fdn_task_executor_unlock(executor);
        fdn_panic_cstr("task executor mailbox closed with pending wakes");
    }
    fdn_task_executor_unlock(executor);
    fdn_task_external_source_close(executor->source);
    executor->source = NULL;
    fdn_task_executor_current = NULL;
#if defined(_WIN32)
    DeleteCriticalSection(&executor->lock);
#else
    if (pthread_mutex_destroy(&executor->lock) != 0) {
        fdn_panic_cstr("task executor mailbox destroy failed");
    }
#endif
    fdn_dealloc(executor);
}

typedef struct fdn_supervisor {
    fdn_task *head;
    fdn_task *tail;
    bool closed;
} fdn_supervisor;

typedef struct fdn_supervisor_join_frame {
    fdn_supervisor *supervisor;
    fdn_task *current;
    bool cancel;
    bool started;
} fdn_supervisor_join_frame;

uint64_t fdn_monotonic_nanoseconds(void) {
    return foundation_runtime_time_monotonic_nanoseconds();
}

static void fdn_task_external_lock(fdn_task_external_hub *hub) {
#if defined(_WIN32)
    EnterCriticalSection(&hub->lock);
#else
    if (pthread_mutex_lock(&hub->lock) != 0) {
        fdn_panic_cstr("task external source lock failed");
    }
#endif
}

static void fdn_task_external_unlock(fdn_task_external_hub *hub) {
#if defined(_WIN32)
    LeaveCriticalSection(&hub->lock);
#else
    if (pthread_mutex_unlock(&hub->lock) != 0) {
        fdn_panic_cstr("task external source unlock failed");
    }
#endif
}

static fdn_task_external_hub *fdn_task_external_open_hub(void) {
    fdn_task_external_hub *hub = fdn_alloc(sizeof(*hub));
    hub->sources = NULL;
    hub->notified = false;
    hub->interrupt = NULL;
    hub->interrupt_context = NULL;
#if defined(_WIN32)
    InitializeCriticalSection(&hub->lock);
    InitializeConditionVariable(&hub->ready);
#else
    if (pthread_mutex_init(&hub->lock, NULL) != 0 ||
        pthread_cond_init(&hub->ready, NULL) != 0) {
        fdn_panic_cstr("task external source initialization failed");
    }
#endif
    fdn_task_external_current = hub;
    return hub;
}

static void fdn_task_external_destroy_hub(fdn_task_external_hub *hub) {
#if defined(_WIN32)
    DeleteCriticalSection(&hub->lock);
#else
    if (pthread_cond_destroy(&hub->ready) != 0 ||
        pthread_mutex_destroy(&hub->lock) != 0) {
        fdn_panic_cstr("task external source destroy failed");
    }
#endif
    fdn_dealloc(hub);
}

#if !defined(_WIN32)
static struct timespec fdn_task_external_realtime_deadline(uint64_t remaining) {
    struct timespec deadline;
    const uint64_t maximum_wait = UINT64_C(3600000000000);
    if (remaining > maximum_wait) {
        remaining = maximum_wait;
    }
    if (clock_gettime(CLOCK_REALTIME, &deadline) != 0) {
        fdn_panic_cstr("task external source clock failed");
    }
    deadline.tv_sec += (time_t)(remaining / UINT64_C(1000000000));
    deadline.tv_nsec += (long)(remaining % UINT64_C(1000000000));
    if (deadline.tv_nsec >= 1000000000L) {
        ++deadline.tv_sec;
        deadline.tv_nsec -= 1000000000L;
    }
    return deadline;
}
#endif

static void fdn_task_external_wait(bool has_deadline,
                                   uint64_t deadline_nanoseconds) {
    fdn_task_external_hub *hub = fdn_task_external_current;
    if (hub == NULL) {
        fdn_panic_cstr("task external wait has no source");
    }
    fdn_task_external_lock(hub);
    if (!hub->notified && fdn_task_wait_source != NULL) {
        hub->interrupt = fdn_task_wait_interrupt;
        hub->interrupt_context = fdn_task_wait_context;
        fdn_task_external_unlock(hub);
        fdn_task_wait_source(fdn_task_wait_context,
                             has_deadline ? deadline_nanoseconds : UINT64_MAX);
        fdn_task_external_lock(hub);
        hub->interrupt = NULL;
        hub->notified = true;
    }
    while (!hub->notified) {
        if (!has_deadline) {
#if defined(_WIN32)
            if (SleepConditionVariableCS(&hub->ready, &hub->lock, INFINITE) == 0) {
                fdn_panic_cstr("task external source wait failed");
            }
#else
            if (pthread_cond_wait(&hub->ready, &hub->lock) != 0) {
                fdn_panic_cstr("task external source wait failed");
            }
#endif
            continue;
        }
        const uint64_t now = fdn_monotonic_nanoseconds();
        if (now >= deadline_nanoseconds) {
            break;
        }
        const uint64_t remaining = deadline_nanoseconds - now;
#if defined(_WIN32)
        uint64_t milliseconds = remaining / UINT64_C(1000000);
        if (remaining % UINT64_C(1000000) != 0) {
            ++milliseconds;
        }
        if (milliseconds > UINT32_MAX - 1U) {
            milliseconds = UINT32_MAX - 1U;
        }
        if (SleepConditionVariableCS(&hub->ready, &hub->lock,
                                     (DWORD)milliseconds) == 0 &&
            GetLastError() != ERROR_TIMEOUT) {
            fdn_panic_cstr("task external source timed wait failed");
        }
#else
        const struct timespec timeout =
            fdn_task_external_realtime_deadline(remaining);
        const int status = pthread_cond_timedwait(&hub->ready, &hub->lock, &timeout);
        if (status != 0 && status != ETIMEDOUT && status != EINTR) {
            fdn_panic_cstr("task external source timed wait failed");
        }
#endif
    }
    hub->notified = false;
    fdn_task_external_unlock(hub);
}

static void fdn_task_enqueue(fdn_task *task) {
    if (task->queued || task->ready) {
        fdn_panic_cstr("invalid task enqueue");
    }
    task->next = NULL;
    task->before = fdn_task_queue_tail;
    task->queued = true;
    if (fdn_task_queue_tail == NULL) {
        fdn_task_queue_head = task;
    } else {
        fdn_task_queue_tail->next = task;
    }
    fdn_task_queue_tail = task;
}

static fdn_task *fdn_task_dequeue(void) {
    fdn_task *task = fdn_task_queue_head;
    if (task == NULL) {
        return NULL;
    }
    fdn_task_queue_head = task->next;
    if (fdn_task_queue_head == NULL) {
        fdn_task_queue_tail = NULL;
    } else {
        fdn_task_queue_head->before = NULL;
    }
    task->next = NULL;
    task->queued = false;
    return task;
}

static void fdn_task_remove_queued(fdn_task *task) {
    if (!task->queued || (task->before == NULL && fdn_task_queue_head != task)) {
        fdn_panic_cstr("task is not queued on this executor");
    }
    if (task->before == NULL) {
        fdn_task_queue_head = task->next;
    } else {
        task->before->next = task->next;
    }
    if (task->next == NULL) {
        fdn_task_queue_tail = task->before;
    } else {
        task->next->before = task->before;
    }
    task->next = NULL;
    task->before = NULL;
    task->queued = false;
}

static bool fdn_task_poll_idle_sources(void) {
    bool woke = false;
    if (fdn_task_timer_wake != NULL) {
        woke = fdn_task_timer_wake();
    }
    if (fdn_task_external_current != NULL) {
        fdn_task_external_source *source = fdn_task_external_current->sources;
        while (source != NULL) {
            woke = source->wake(source->context) || woke;
            source = source->next;
        }
    }
    return woke;
}

static void fdn_task_request_cancellation(fdn_task *task) {
    while (task != NULL && !task->cancellation_requested) {
        task->cancellation_requested = true;
        if (task->cancel_wait != NULL) {
            fdn_task_cancel_wait_fn cancel_wait = task->cancel_wait;
            void *context = task->wait_context;
            if (task->waiting_on != NULL) {
                fdn_panic_cstr("task has multiple wait sources");
            }
            cancel_wait(task, context);
        }
        task = task->waiting_on;
    }
}

static void fdn_task_poll_transfer_cancellation(void) {
    if (fdn_task_transfer_target != NULL && fdn_task_transfer_cancel != NULL &&
        fdn_task_transfer_cancel(fdn_task_transfer_context)) {
        fdn_task_request_cancellation(fdn_task_transfer_target);
    }
}

static void fdn_task_wake_waiter(fdn_task *task) {
    fdn_task *waiter = task->waiter;
    if (waiter == NULL) {
        return;
    }
    if (waiter->waiting_on != task) {
        fdn_panic_cstr("invalid task waiter");
    }
    task->waiter = NULL;
    waiter->waiting_on = NULL;
    fdn_task_enqueue(waiter);
}

// Tasks that keep each other ready must not hold back timers and finished
// blocking work, so those get a look after this many turns.
#define FDN_TASK_BUSY_TURNS 64U

// How many steps a turn may take in place: a wait for a task that stands in the queue, or a native
// operation that is over when it starts. The others get their turn after that.
#define FDN_TASK_PLACE_STEPS 16U

static FDN_THREAD_LOCAL unsigned int fdn_task_place_steps;

bool fdn_task_step_in_place(void) {
    if (fdn_task_place_steps >= FDN_TASK_PLACE_STEPS) {
        return false;
    }
    ++fdn_task_place_steps;
    return true;
}

static void fdn_task_step(fdn_task *task);

static void fdn_task_start_held(bool alone) {
    const fdn_task_start_fn start = fdn_task_held_start;
    fdn_task_held = NULL;
    fdn_task_held_start = NULL;
    start(fdn_task_held_context, alone);
}

void fdn_task_hold(fdn_task *task, fdn_task_start_fn start, void *context) {
    if (fdn_task_held != NULL) fdn_task_start_held(false);
    fdn_task_held = task;
    fdn_task_held_start = start;
    fdn_task_held_context = context;
}

/* Every task of this thread waits for the held one, no timer runs, and no source but the mailbox
   and the one of the work is open. */
static bool fdn_task_held_alone(bool has_deadline) {
    size_t waiting = 0;
    size_t sources = 0;
    if (has_deadline || fdn_task_current != NULL || fdn_task_transfer_target != NULL ||
        fdn_task_wait_source != NULL || fdn_task_cancellation_check != NULL) {
        return false;
    }
    for (const fdn_task *task = fdn_task_held; task != NULL; task = task->waiter) ++waiting;
    for (const fdn_task_external_source *source = fdn_task_external_current->sources;
         source != NULL; source = source->next) {
        ++sources;
    }
    return waiting == fdn_task_count && sources == 2;
}

static void fdn_task_run_one(void) {
    fdn_task_place_steps = 0;
    if (++fdn_task_turns >= FDN_TASK_BUSY_TURNS) {
        fdn_task_turns = 0;
        (void)fdn_task_poll_idle_sources();
        if (fdn_task_wait_source != NULL) fdn_task_wait_source(fdn_task_wait_context, 0);
    }
    fdn_task *task = fdn_task_dequeue();
    while (task == NULL) {
        uint64_t deadline = 0;
        bool has_deadline = fdn_task_timer_deadline != NULL &&
                            fdn_task_timer_deadline(&deadline);
        fdn_task_poll_transfer_cancellation();
        task = fdn_task_dequeue();
        if (task != NULL) {
            break;
        }
        if (fdn_task_poll_idle_sources()) {
            task = fdn_task_dequeue();
        } else if (fdn_task_held != NULL) {
            fdn_task_start_held(fdn_task_held_alone(has_deadline));
            task = fdn_task_dequeue();
        } else if (fdn_task_external_current != NULL) {
            fdn_task_external_wait(has_deadline, deadline);
            if (fdn_task_poll_idle_sources()) {
                task = fdn_task_dequeue();
            }
        } else if (has_deadline && fdn_task_timer_sleep != NULL) {
            fdn_task_timer_sleep(deadline);
            if (fdn_task_poll_idle_sources()) {
                task = fdn_task_dequeue();
            }
        }
        if (task == NULL) {
            if (fdn_task_external_current != NULL) {
                continue;
            }
            fdn_panic_cstr("task executor made no progress");
        }
    }
    if (fdn_task_held != NULL) fdn_task_start_held(false);
    fdn_task_step(task);
}

static void fdn_supervisor_remove(fdn_supervisor *supervisor, fdn_task *task) {
    if (task->supervisor_before == NULL) {
        supervisor->head = task->supervisor_next;
    } else {
        task->supervisor_before->supervisor_next = task->supervisor_next;
    }
    if (task->supervisor_next == NULL) {
        supervisor->tail = task->supervisor_before;
    } else {
        task->supervisor_next->supervisor_before = task->supervisor_before;
    }
    task->supervisor_next = NULL;
    task->supervisor_before = NULL;
    task->supervisor = NULL;
}

static void fdn_task_release(fdn_task *task, void *result, bool move_result);

static void fdn_task_step(fdn_task *task) {
    fdn_task *previous = fdn_task_current;
    fdn_task_current = task;
    const fdn_task_poll result = task->poll(task->frame, task->cancellation_requested);
#if defined(FDN_FRAME_OUTSIDE)
    /* The task left its stack, and what it noted there with it. */
    fdn_frame_outside_slot = NULL;
#endif
    fdn_task_current = previous;
    if (result != FDN_TASK_PENDING && result != FDN_TASK_READY) {
        fdn_panic_cstr("invalid task poll result");
    }
    if (result == FDN_TASK_READY) {
        if (task->waiting_on != NULL) {
            fdn_panic_cstr("ready task still waits on a child");
        }
        if (task->locals != NULL) {
            fdn_task_current = task;
            fdn_local_table_close(task->locals);
            fdn_dealloc(task->locals);
            task->locals = NULL;
            fdn_task_current = previous;
        }
        task->ready = true;
        fdn_task_wake_waiter(task);
        fdn_supervisor *supervisor = task->supervisor;
        if (supervisor != NULL && !supervisor->closed) {
            /* Nobody waits for it, so its memory does not stay until the supervisor closes. */
            fdn_supervisor_remove(supervisor, task);
            fdn_task_release(task, NULL, false);
        }
        return;
    }
    /* A wait that ended before the step did has put the task in the queue already. */
    if (task->waiting_on == NULL && task->cancel_wait == NULL && !task->queued) {
        fdn_task_enqueue(task);
    }
}

static void fdn_task_run_turns(fdn_task *target) {
    while (!target->ready) {
        fdn_task_poll_transfer_cancellation();
        fdn_task_run_one();
    }
    if (fdn_task_held != NULL) fdn_task_start_held(false);
}

/* A trace of any task that runs meanwhile goes on with the code that waits here. */
static void fdn_task_run_until(fdn_task *target) {
    if (target->ready) return;
    FDN_ENTER_GENERATED(fdn_task_run_turns(target));
}

static void fdn_task_release(fdn_task *task, void *result, bool move_result) {
    if (!task->ready || task->waiter != NULL || task->waiting_on != NULL ||
        task->cancel_wait != NULL || task->wait_next != NULL || task->wake_ready ||
        task->supervisor != NULL || task->supervisor_next != NULL || task->transferred) {
        fdn_panic_cstr("cannot release an incomplete task");
    }
    if (move_result) {
        FDN_ENTER_GENERATED(task->move_result(task->frame, result));
    }
    FDN_ENTER_GENERATED(task->drop_frame(task->frame));
    task->frame = NULL;
    task->executor = NULL;
    --fdn_task_count;
    fdn_dealloc(task);
    fdn_task_executor_close_if_idle();
}

#define FDN_TASK_ROOM ((sizeof(fdn_task) + 15U) & ~(size_t)15U)

static fdn_task *fdn_task_open(fdn_task *task, void *frame, fdn_task_poll_fn poll,
                               fdn_task_move_result_fn move_result,
                               fdn_task_drop_frame_fn drop_frame) {
    if (poll == NULL || move_result == NULL || drop_frame == NULL) {
        fdn_panic_cstr("invalid task callbacks");
    }
    *task = (fdn_task){.frame = frame,
                       .executor = fdn_task_executor_open(),
                       .poll = poll,
                       .move_result = move_result,
                       .drop_frame = drop_frame};
    ++fdn_task_count;
    fdn_task_enqueue(task);
    return task;
}

fdn_task *fdn_task_spawn(void *frame, fdn_task_poll_fn poll,
                         fdn_task_move_result_fn move_result,
                         fdn_task_drop_frame_fn drop_frame) {
    if (frame == NULL) {
        fdn_panic_cstr("invalid task callbacks");
    }
    return fdn_task_open(fdn_alloc(sizeof(fdn_task)), frame, poll, move_result, drop_frame);
}

/* Room for a frame with its task before it, which ends with the task. */
void *fdn_task_block(size_t size) {
    if (size > SIZE_MAX - FDN_TASK_ROOM) {
        fdn_panic_cstr("task frame is too large");
    }
    return (char *)fdn_alloc(FDN_TASK_ROOM + size) + FDN_TASK_ROOM;
}

fdn_task *fdn_task_spawn_block(void *frame, fdn_task_poll_fn poll,
                               fdn_task_move_result_fn move_result,
                               fdn_task_drop_frame_fn drop_frame) {
    fdn_task *task = (fdn_task *)(void *)((char *)frame - FDN_TASK_ROOM);
    return fdn_task_open(task, frame, poll, move_result, drop_frame);
}

void fdn_task_transfer_out(fdn_task *task) {
    if (task == NULL || !task->queued || task->ready || task->transferred ||
        task->waiter != NULL || task->waiting_on != NULL || task->cancel_wait != NULL ||
        task->supervisor != NULL || task->supervisor_next != NULL) {
        fdn_panic_cstr("invalid parallel task transfer");
    }
    if (fdn_task_count == 0) {
        fdn_panic_cstr("task executor count underflow");
    }
    fdn_task_remove_queued(task);
    --fdn_task_count;
    task->executor = NULL;
    task->transferred = true;
    fdn_task_executor_close_if_idle();
}

void fdn_task_run_transferred(fdn_task *task, fdn_task_cancel_check_fn cancel,
                              fdn_task_transfer_attach_fn attach, void *context) {
    if (task == NULL || !task->transferred || cancel == NULL || attach == NULL ||
        fdn_task_queue_head != NULL || fdn_task_queue_tail != NULL ||
        fdn_task_count != 0 || fdn_task_current != NULL ||
        fdn_task_transfer_target != NULL || fdn_task_transfer_cancel != NULL ||
        fdn_task_transfer_context != NULL) {
        fdn_panic_cstr("invalid transferred task executor");
    }
    task->transferred = false;
    task->executor = fdn_task_executor_open();
    ++fdn_task_count;
    fdn_task_enqueue(task);
    fdn_task_transfer_target = task;
    fdn_task_transfer_cancel = cancel;
    fdn_task_transfer_context = context;
    attach(context, task->executor->source);
    fdn_task_run_until(task);
    attach(context, NULL);
    fdn_task_transfer_target = NULL;
    fdn_task_transfer_cancel = NULL;
    fdn_task_transfer_context = NULL;
    fdn_task_release(task, NULL, false);
    if (fdn_task_count != 0 || fdn_task_queue_head != NULL || fdn_task_queue_tail != NULL ||
        fdn_task_current != NULL) {
        fdn_panic_cstr("transferred task left executor work behind");
    }
}

bool fdn_task_poll_wait(fdn_task **task, void *result) {
    fdn_task *owned;
    if (fdn_task_current == NULL) {
        fdn_panic_cstr("task poll wait requires an active task");
    }
    if (task == NULL || *task == NULL) {
        fdn_panic_cstr("task handle was already consumed");
    }
    owned = *task;
    if (owned == fdn_task_current) {
        fdn_panic_cstr("task cannot wait on itself");
    }
    if (owned->ready) {
        if (fdn_task_current->waiting_on != NULL || fdn_task_current->cancel_wait != NULL ||
            owned->waiter != NULL) {
            fdn_panic_cstr("invalid completed task waiter");
        }
        *task = NULL;
        fdn_task_release(owned, result, true);
        return true;
    }
    if (fdn_task_current->waiting_on != NULL || fdn_task_current->cancel_wait != NULL ||
        owned->waiter != NULL) {
        fdn_panic_cstr("task already has a waiter");
    }
    if (fdn_task_current->cancellation_requested) {
        fdn_task_request_cancellation(owned);
    }
    /* The other task is the only one that waits for a turn, so its turn is now. */
    if (fdn_task_queue_head == owned && fdn_task_queue_tail == owned && fdn_task_step_in_place()) {
        fdn_task_remove_queued(owned);
        FDN_ENTER_GENERATED(fdn_task_step(owned));
        if (owned->ready) {
            /* Tasks that became ready meanwhile go before this one, as in the queue. */
            if (fdn_task_queue_head != NULL) return false;
            *task = NULL;
            fdn_task_release(owned, result, true);
            return true;
        }
        if (fdn_task_current->cancellation_requested) {
            fdn_task_request_cancellation(owned);
        }
    }
    fdn_task_current->waiting_on = owned;
    owned->waiter = fdn_task_current;
    return false;
}

/* A task that another one starts only to wait for it runs inside of it, without a turn of its own.
   The tasks in the queue go first, as they would with one, and it has its own locals. The place
   keeps the locals of the one that waits. Until then, an odd value tells that others went. */
#define FDN_TASK_PLACE_LET ((uintptr_t)1)

bool fdn_task_place_enter(uintptr_t *place) {
    fdn_task *task = fdn_task_current;
    if (*place != FDN_TASK_PLACE_LET &&
        (fdn_task_queue_head != NULL || !fdn_task_step_in_place())) {
        *place = FDN_TASK_PLACE_LET;
        return false;
    }
    if (task->cancellation_requested) fdn_task_current_cancellation = true;
    *place = (uintptr_t)task->locals;
    task->locals = NULL;
    return true;
}

bool fdn_task_place_leave(uintptr_t *place) {
    fdn_task *task = fdn_task_current;
    if ((*place & FDN_TASK_PLACE_LET) == 0) {
        if (task->locals != NULL) {
            fdn_local_table_close(task->locals);
            fdn_dealloc(task->locals);
        }
        task->locals = (fdn_local_table *)*place;
        *place = FDN_TASK_PLACE_LET;
        if (fdn_task_queue_head != NULL) return false;
    }
    return true;
}

void fdn_task_wait(fdn_task **task, void *result) {
    fdn_task *owned;
    if (task == NULL || *task == NULL) {
        fdn_panic_cstr("task handle was already consumed");
    }
    owned = *task;
    *task = NULL;
    if (owned->waiter != NULL) {
        fdn_panic_cstr("task already has a waiter");
    }
    if (fdn_task_current != NULL && fdn_task_current->cancellation_requested) {
        fdn_task_request_cancellation(owned);
    }
    fdn_task_run_until(owned);
    fdn_task_release(owned, result, true);
}

void fdn_task_drop(fdn_task **task) {
    fdn_task *owned;
    if (task == NULL || *task == NULL) {
        return;
    }
    owned = *task;
    *task = NULL;
    if (owned->waiter != NULL) {
        fdn_panic_cstr("task already has a waiter");
    }
    fdn_task_request_cancellation(owned);
    fdn_task_run_until(owned);
    fdn_task_release(owned, NULL, false);
}

bool fdn_task_cancellation_requested(const fdn_task *task) {
    return task != NULL && task->cancellation_requested;
}

bool fdn_task_cancellation_enter(bool requested) {
    const bool previous = fdn_task_current_cancellation;
    fdn_task_current_cancellation = previous || requested;
    return previous;
}

void fdn_task_cancellation_leave(bool previous) {
    fdn_task_current_cancellation = previous;
}

bool fdn_task_cancellation_current(void) {
    return fdn_task_current_cancellation ||
           (fdn_task_cancellation_check != NULL &&
            fdn_task_cancellation_check(fdn_task_cancellation_context));
}

void fdn_task_cancellation_bind(fdn_task_cancel_check_fn cancel,
                                void *context) {
    if (cancel == NULL || context == NULL ||
        fdn_task_cancellation_check != NULL ||
        fdn_task_cancellation_context != NULL) {
        fdn_panic_cstr("invalid task cancellation binding");
    }
    fdn_task_cancellation_check = cancel;
    fdn_task_cancellation_context = context;
}

void fdn_task_cancellation_unbind(fdn_task_cancel_check_fn cancel,
                                  void *context) {
    if (fdn_task_cancellation_check != cancel ||
        fdn_task_cancellation_context != context) {
        fdn_panic_cstr("invalid task cancellation unbinding");
    }
    fdn_task_cancellation_check = NULL;
    fdn_task_cancellation_context = NULL;
}

fdn_task *fdn_task_current_get(void) { return fdn_task_current; }

void fdn_task_park_current(void *context, void *value, unsigned int kind,
                           fdn_task_cancel_wait_fn cancel_wait) {
    if (fdn_task_current == NULL || context == NULL || cancel_wait == NULL) {
        fdn_panic_cstr("invalid task wait registration");
    }
    if (fdn_task_current->waiting_on != NULL || fdn_task_current->cancel_wait != NULL ||
        fdn_task_current->wake_ready) {
        fdn_panic_cstr("task already has a wait source");
    }
    fdn_task_current->wait_context = context;
    fdn_task_current->wait_value = value;
    fdn_task_current->wait_kind = kind;
    fdn_task_current->cancel_wait = cancel_wait;
}

bool fdn_task_take_wake(void *context, unsigned int kind, unsigned int *status) {
    if (fdn_task_current == NULL || status == NULL) {
        fdn_panic_cstr("invalid task wake read");
    }
    if (!fdn_task_current->wake_ready) {
        return false;
    }
    if (fdn_task_current->wake_context != context || fdn_task_current->wake_kind != kind) {
        fdn_panic_cstr("task resumed for a different wait source");
    }
    *status = fdn_task_current->wake_status;
    fdn_task_current->wake_context = NULL;
    fdn_task_current->wake_kind = 0;
    fdn_task_current->wake_status = 0;
    fdn_task_current->wake_ready = false;
    return true;
}

static void fdn_task_wake_local(fdn_task *task, unsigned int status) {
    if (task == NULL || task->cancel_wait == NULL || task->wait_context == NULL ||
        task->executor != fdn_task_executor_current || task->wake_ready ||
        task->queued || task->ready) {
        fdn_panic_cstr("invalid task wake");
    }
    task->wake_context = task->wait_context;
    task->wake_kind = task->wait_kind;
    task->wake_status = status;
    task->wake_ready = true;
    task->wait_context = NULL;
    task->wait_value = NULL;
    task->wait_kind = 0;
    task->cancel_wait = NULL;
    task->wait_next = NULL;
    fdn_task_enqueue(task);
}

void fdn_task_wake(fdn_task *task, unsigned int status) {
    fdn_task_executor_mailbox *executor;
    fdn_task_remote_wake *wake;
    if (task == NULL || task->executor == NULL) {
        fdn_panic_cstr("invalid task wake target");
    }
    executor = task->executor;
    if (executor == fdn_task_executor_current) {
        fdn_task_wake_local(task, status);
        return;
    }
    wake = fdn_alloc(sizeof(*wake));
    wake->next = NULL;
    wake->task = task;
    wake->status = status;
    fdn_task_executor_lock(executor);
    if (executor->tail == NULL) {
        executor->head = wake;
    } else {
        executor->tail->next = wake;
    }
    executor->tail = wake;
    fdn_task_executor_unlock(executor);
    fdn_task_external_source_notify(executor->source);
}

void fdn_task_set_timer_source(fdn_task_idle_wake_fn wake,
                               fdn_task_idle_deadline_fn deadline,
                               fdn_task_idle_sleep_fn sleep) {
    if (wake == NULL || deadline == NULL || sleep == NULL) {
        fdn_panic_cstr("invalid task idle hooks");
    }
    fdn_task_timer_wake = wake;
    fdn_task_timer_deadline = deadline;
    fdn_task_timer_sleep = sleep;
}

void fdn_task_set_wait_source(fdn_task_wait_fn wait, fdn_task_interrupt_fn interrupt,
                              void *context) {
    fdn_task_wait_source = wait;
    fdn_task_wait_interrupt = interrupt;
    fdn_task_wait_context = context;
}

fdn_task_external_source *fdn_task_external_source_open(
    fdn_task_external_wake_fn wake, void *context) {
    fdn_task_external_source *source;
    fdn_task_external_hub *hub;
    if (wake == NULL || context == NULL) {
        fdn_panic_cstr("invalid task external source");
    }
    hub = fdn_task_external_current;
    if (hub == NULL) {
        hub = fdn_task_external_open_hub();
    }
    source = fdn_alloc(sizeof(*source));
    source->next = hub->sources;
    source->hub = hub;
    source->wake = wake;
    source->context = context;
    hub->sources = source;
    return source;
}

void fdn_task_external_source_notify(fdn_task_external_source *source) {
    fdn_task_external_hub *hub;
    if (source == NULL || source->hub == NULL) {
        fdn_panic_cstr("invalid task external source notification");
    }
    hub = source->hub;
    fdn_task_external_lock(hub);
    if (!hub->notified) {
        hub->notified = true;
        if (hub->interrupt != NULL) {
            hub->interrupt(hub->interrupt_context);
        } else {
#if defined(_WIN32)
            WakeConditionVariable(&hub->ready);
#else
            if (pthread_cond_signal(&hub->ready) != 0) {
                fdn_panic_cstr("task external source signal failed");
            }
#endif
        }
    }
    fdn_task_external_unlock(hub);
}

void fdn_task_external_source_close(fdn_task_external_source *source) {
    fdn_task_external_hub *hub;
    fdn_task_external_source **cursor;
    if (source == NULL || source->hub == NULL) {
        fdn_panic_cstr("invalid task external source removal");
    }
    hub = source->hub;
    if (hub != fdn_task_external_current) {
        fdn_panic_cstr("task external source belongs to a different executor");
    }
    cursor = &hub->sources;
    while (*cursor != NULL && *cursor != source) {
        cursor = &(*cursor)->next;
    }
    if (*cursor == NULL) {
        fdn_panic_cstr("task external source was not registered");
    }
    *cursor = source->next;
    source->hub = NULL;
    fdn_dealloc(source);
    if (hub->sources == NULL) {
        fdn_task_external_current = NULL;
        fdn_task_external_destroy_hub(hub);
    }
}

size_t fdn_task_live_count(void) { return fdn_task_count; }

static fdn_supervisor *fdn_supervisor_from_handle(uint64_t handle) {
    fdn_supervisor *supervisor = (fdn_supervisor *)(uintptr_t)handle;
    if (supervisor == NULL) {
        fdn_panic_cstr("supervisor handle is closed");
    }
    return supervisor;
}

static bool fdn_supervisor_close(fdn_supervisor *supervisor, bool cancel) {
    fdn_task *task;
    if (supervisor->closed) {
        if (supervisor->head != NULL || supervisor->tail != NULL) {
            fdn_panic_cstr("closed supervisor still owns tasks");
        }
        return false;
    }
    supervisor->closed = true;
    if (!cancel) {
        return true;
    }
    task = supervisor->head;
    while (task != NULL) {
        fdn_task_request_cancellation(task);
        task = task->supervisor_next;
    }
    return true;
}

static void fdn_supervisor_release_closed(fdn_supervisor *supervisor) {
    if (!supervisor->closed || supervisor->head != NULL || supervisor->tail != NULL) {
        fdn_panic_cstr("supervisor must join before release");
    }
    --fdn_supervisor_count;
    fdn_dealloc(supervisor);
}

static bool fdn_task_poll_discard(fdn_task **task) {
    fdn_task *owned;
    if (fdn_task_current == NULL) {
        fdn_panic_cstr("task poll discard requires an active task");
    }
    if (task == NULL || *task == NULL) {
        fdn_panic_cstr("task handle was already consumed");
    }
    owned = *task;
    if (owned == fdn_task_current) {
        fdn_panic_cstr("task cannot wait on itself");
    }
    if (owned->ready) {
        if (fdn_task_current->waiting_on != NULL || fdn_task_current->cancel_wait != NULL ||
            owned->waiter != NULL) {
            fdn_panic_cstr("invalid completed task waiter");
        }
        *task = NULL;
        fdn_task_release(owned, NULL, false);
        return true;
    }
    if (fdn_task_current->waiting_on != NULL || fdn_task_current->cancel_wait != NULL ||
        owned->waiter != NULL) {
        fdn_panic_cstr("task already has a waiter");
    }
    if (fdn_task_current->cancellation_requested) {
        fdn_task_request_cancellation(owned);
    }
    fdn_task_current->waiting_on = owned;
    owned->waiter = fdn_task_current;
    return false;
}

static void fdn_supervisor_join_cancel_remaining(fdn_supervisor_join_frame *frame) {
    fdn_task *task;
    if (frame->current != NULL) {
        fdn_task_request_cancellation(frame->current);
    }
    task = frame->supervisor->head;
    while (task != NULL) {
        fdn_task_request_cancellation(task);
        task = task->supervisor_next;
    }
}

static fdn_task_poll fdn_supervisor_join_poll(void *raw, bool cancellation_requested) {
    fdn_supervisor_join_frame *frame = raw;
    if (!frame->started) {
        (void)fdn_supervisor_close(frame->supervisor, frame->cancel);
        frame->started = true;
    }
    if (cancellation_requested && !frame->cancel) {
        frame->cancel = true;
        fdn_supervisor_join_cancel_remaining(frame);
    }
    while (true) {
        if (frame->current != NULL && !fdn_task_poll_discard(&frame->current)) {
            return FDN_TASK_PENDING;
        }
        if (frame->supervisor->head == NULL) {
            fdn_supervisor_release_closed(frame->supervisor);
            frame->supervisor = NULL;
            return FDN_TASK_READY;
        }
        frame->current = frame->supervisor->head;
        fdn_supervisor_remove(frame->supervisor, frame->current);
    }
}

static void fdn_supervisor_join_move_result(void *raw, void *output) {
    (void)raw;
    (void)output;
}

static void fdn_supervisor_join_drop_frame(void *raw) {
    fdn_supervisor_join_frame *frame = raw;
    if (frame->supervisor != NULL || frame->current != NULL) {
        fdn_panic_cstr("supervisor join task is incomplete");
    }
    fdn_dealloc(frame);
}

static fdn_task *fdn_supervisor_join_task(uint64_t handle, bool cancel) {
    fdn_supervisor_join_frame *frame = fdn_alloc(sizeof(*frame));
    frame->supervisor = fdn_supervisor_from_handle(handle);
    frame->current = NULL;
    frame->cancel = cancel;
    (void)fdn_supervisor_close(frame->supervisor, cancel);
    frame->started = true;
    return fdn_task_spawn(frame, fdn_supervisor_join_poll,
                          fdn_supervisor_join_move_result,
                          fdn_supervisor_join_drop_frame);
}

static void fdn_supervisor_join(fdn_supervisor *supervisor, bool cancel) {
    fdn_task *task;
    if (!fdn_supervisor_close(supervisor, cancel)) {
        return;
    }
    while (supervisor->head != NULL) {
        task = supervisor->head;
        fdn_task_run_until(task);
        fdn_supervisor_remove(supervisor, task);
        fdn_task_release(task, NULL, false);
    }
}

uint64_t foundation_runtime_supervisor_open(void) {
    fdn_supervisor *supervisor = fdn_alloc(sizeof(*supervisor));
    supervisor->head = NULL;
    supervisor->tail = NULL;
    supervisor->closed = false;
    ++fdn_supervisor_count;
    return (uint64_t)(uintptr_t)supervisor;
}

void foundation_runtime_supervisor_adopt(uint64_t handle, fdn_task *task) {
    fdn_supervisor *supervisor = fdn_supervisor_from_handle(handle);
    if (supervisor->closed) {
        fdn_panic_cstr("supervisor is closed");
    }
    if (task == NULL || task->supervisor != NULL || task->supervisor_next != NULL ||
        task->waiter != NULL) {
        fdn_panic_cstr("invalid supervised task");
    }
    if (task->ready) {
        fdn_task_release(task, NULL, false);
        return;
    }
    task->supervisor = supervisor;
    task->supervisor_before = supervisor->tail;
    if (supervisor->tail == NULL) {
        supervisor->head = task;
    } else {
        supervisor->tail->supervisor_next = task;
    }
    supervisor->tail = task;
}

void foundation_runtime_supervisor_wait(uint64_t handle) {
    fdn_supervisor_join(fdn_supervisor_from_handle(handle), false);
}

void foundation_runtime_supervisor_cancel(uint64_t handle) {
    fdn_supervisor_join(fdn_supervisor_from_handle(handle), true);
}

fdn_task *foundation_runtime_supervisor_wait_task(uint64_t handle) {
    return fdn_supervisor_join_task(handle, false);
}

fdn_task *foundation_runtime_supervisor_cancel_task(uint64_t handle) {
    return fdn_supervisor_join_task(handle, true);
}

void foundation_runtime_supervisor_release(uint64_t handle) {
    fdn_supervisor_release_closed(fdn_supervisor_from_handle(handle));
}

uint64_t foundation_runtime_supervisor_live_count(void) {
    return (uint64_t)fdn_supervisor_count;
}

typedef struct fdn_local_context {
    fdn_local_table thread;
    fdn_local_table root_task;
} fdn_local_context;

static FDN_THREAD_LOCAL fdn_local_context *fdn_locals;
static FDN_THREAD_LOCAL bool fdn_locals_closed;

static void fdn_local_table_close(fdn_local_table *table) {
    table->closed = true;
    free(table->index);
    table->index = NULL;
    table->index_capacity = 0;
    table->index_count = 0;
    while (table->cells != NULL) {
        fdn_local_cell *cell = table->cells;
        if (cell->borrows != 0) {
            fdn_panic_cstr("thread-local or task-local value dropped while borrowed");
        }
        table->cells = cell->next;
        if (cell->drop != NULL) FDN_ENTER_GENERATED(cell->drop(cell->environment));
        fdn_dealloc(cell);
    }
    free(table->pending);
    table->pending = NULL;
    table->pending_count = 0;
    table->pending_capacity = 0;
}

static void fdn_local_thread_teardown(fdn_local_context *context) {
    // The OS may have cleared language TLS before invoking its key destructor.
    fdn_locals = context;
    fdn_locals_closed = true;
    fdn_local_table_close(&context->root_task);
    fdn_local_table_close(&context->thread);
    fdn_locals = NULL;
    fdn_dealloc(context);
}

#if defined(_WIN32)
static INIT_ONCE fdn_local_once = INIT_ONCE_STATIC_INIT;
static DWORD fdn_local_key = FLS_OUT_OF_INDEXES;

static void WINAPI fdn_local_destroy(void *context) {
    if (context != NULL) fdn_local_thread_teardown(context);
}

static BOOL CALLBACK fdn_local_init(PINIT_ONCE once, void *parameter, void **context) {
    (void)once;
    (void)parameter;
    (void)context;
    fdn_local_key = FlsAlloc(fdn_local_destroy);
    return fdn_local_key != FLS_OUT_OF_INDEXES;
}

static void fdn_local_register(fdn_local_context *context) {
    if (!InitOnceExecuteOnce(&fdn_local_once, fdn_local_init, NULL, NULL) ||
        !FlsSetValue(fdn_local_key, context)) {
        fdn_dealloc(context);
        fdn_panic_cstr("cannot register thread-local cleanup");
    }
}
#else
static pthread_once_t fdn_local_once = PTHREAD_ONCE_INIT;
static pthread_key_t fdn_local_key;
static bool fdn_local_key_ready;

static void fdn_local_destroy(void *context) {
    if (context != NULL) fdn_local_thread_teardown(context);
}

static void fdn_local_init(void) {
    fdn_local_key_ready = pthread_key_create(&fdn_local_key, fdn_local_destroy) == 0;
}

static void fdn_local_register(fdn_local_context *context) {
    if (pthread_once(&fdn_local_once, fdn_local_init) != 0 || !fdn_local_key_ready ||
        pthread_setspecific(fdn_local_key, context) != 0) {
        fdn_dealloc(context);
        fdn_panic_cstr("cannot register thread-local cleanup");
    }
}
#endif

static fdn_local_table *fdn_local_select(bool task_local) {
    if (!task_local || fdn_task_current == NULL) {
        if (fdn_locals == NULL) {
            if (fdn_locals_closed) return NULL;
            fdn_local_context *context = fdn_alloc(sizeof(*context));
            *context = (fdn_local_context){0};
            fdn_local_register(context);
            fdn_locals = context;
        }
        return task_local ? &fdn_locals->root_task : &fdn_locals->thread;
    }
    if (fdn_task_current->locals == NULL) {
        fdn_task_current->locals = fdn_alloc(sizeof(*fdn_task_current->locals));
        *fdn_task_current->locals = (fdn_local_table){0};
    }
    return fdn_task_current->locals;
}

static size_t fdn_local_slot(uintptr_t key, size_t capacity) {
    uint64_t mixed = (uint64_t)key * UINT64_C(0x9E3779B97F4A7C15);
    return (size_t)(mixed ^ (mixed >> 29)) & (capacity - 1);
}

static void fdn_local_index_put(fdn_local_cell **index, size_t capacity, fdn_local_cell *cell) {
    size_t slot = fdn_local_slot(cell->key, capacity);
    while (index[slot] != NULL) slot = (slot + 1) & (capacity - 1);
    index[slot] = cell;
}

static void fdn_local_index_add(fdn_local_table *table, fdn_local_cell *cell) {
    if ((table->index_count + 1) * 2 > table->index_capacity) {
        const size_t capacity = table->index_capacity == 0 ? 64 : table->index_capacity * 2;
        fdn_local_cell **index = calloc(capacity, sizeof(*index));
        if (index == NULL) fdn_panic_cstr("out of memory");
        for (size_t slot = 0; slot < table->index_capacity; ++slot) {
            if (table->index[slot] != NULL) fdn_local_index_put(index, capacity, table->index[slot]);
        }
        free(table->index);
        table->index = index;
        table->index_capacity = capacity;
    }
    fdn_local_index_put(table->index, table->index_capacity, cell);
    table->index_count += 1;
}

static fdn_local_cell *fdn_local_lookup(const fdn_local_table *table, uintptr_t key) {
    if (table->index == NULL) {
        for (fdn_local_cell *cell = table->cells; cell != NULL; cell = cell->next) {
            if (cell->key == key) return cell;
        }
        return NULL;
    }
    size_t slot = fdn_local_slot(key, table->index_capacity);
    for (;;) {
        fdn_local_cell *cell = table->index[slot];
        if (cell == NULL) return NULL;
        if (cell->key == key) return cell;
        slot = (slot + 1) & (table->index_capacity - 1);
    }
}

uintptr_t fdn_local_find(uintptr_t key, bool task_local) {
    fdn_local_table *table = fdn_local_select(task_local);
    if (table == NULL) return 2;
    fdn_local_cell *found = fdn_local_lookup(table, key);
    if (found != NULL) return (uintptr_t)found;
    if (table->closed) return 2;
    for (size_t index = 0; index < table->pending_count; ++index) {
        if (table->pending[index] == key) return 1;
    }
    if (table->pending_count == table->pending_capacity) {
        const size_t capacity = table->pending_capacity == 0 ? 4 : table->pending_capacity * 2;
        uintptr_t *pending = realloc(table->pending, capacity * sizeof(*pending));
        if (pending == NULL) fdn_panic_cstr("out of memory");
        table->pending = pending;
        table->pending_capacity = capacity;
    }
    table->pending[table->pending_count++] = key;
    return 0;
}

uintptr_t fdn_local_install(uintptr_t key, bool task_local, void *environment,
                            fdn_shared_call invoke, void (*drop)(void *)) {
    fdn_local_table *table = fdn_local_select(task_local);
    if (table == NULL || table->closed) {
        fdn_panic_cstr("thread-local or task-local value installed after teardown");
    }
    size_t index = 0;
    while (index < table->pending_count && table->pending[index] != key) ++index;
    if (index == table->pending_count) {
        fdn_panic_cstr("thread-local or task-local value installed twice");
    }
    table->pending[index] = table->pending[--table->pending_count];
    fdn_local_cell *cell = fdn_alloc(sizeof(*cell));
    *cell = (fdn_local_cell){table->cells, key, environment, invoke, drop, 0};
    table->cells = cell;
    fdn_local_index_add(table, cell);
    return (uintptr_t)cell;
}

void *fdn_local_environment(uintptr_t handle) {
    return ((const fdn_local_cell *)handle)->environment;
}

fdn_shared_call fdn_local_invoke(uintptr_t handle) {
    return ((const fdn_local_cell *)handle)->invoke;
}

bool foundation_runtime_local_enter(uintptr_t handle, bool exclusive) {
    fdn_local_cell *cell = (fdn_local_cell *)handle;
    if (exclusive) {
        if (cell->borrows != 0) return false;
        cell->borrows = -1;
        return true;
    }
    if (cell->borrows < 0) return false;
    ++cell->borrows;
    return true;
}

void foundation_runtime_local_leave(uintptr_t handle, bool exclusive) {
    fdn_local_cell *cell = (fdn_local_cell *)handle;
    if (exclusive) {
        cell->borrows = 0;
        return;
    }
    --cell->borrows;
}

void fdn_local_thread_exit(void) {
    if (fdn_locals_closed) return;
    if (fdn_locals == NULL) {
        fdn_locals_closed = true;
        return;
    }
#if defined(_WIN32)
    if (!FlsSetValue(fdn_local_key, NULL)) {
#else
    if (pthread_setspecific(fdn_local_key, NULL) != 0) {
#endif
        fdn_panic_cstr("cannot unregister thread-local cleanup");
    }
    fdn_local_thread_teardown(fdn_locals);
}
