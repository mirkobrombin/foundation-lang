#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "foundation/runtime.h"
#include "core_internal.h"
#include "task_internal.h"

#include <stdint.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#include <stdatomic.h>
#endif

#if defined(_MSC_VER)
#define FDN_BLOCKING_THREAD_LOCAL __declspec(thread)
#else
#define FDN_BLOCKING_THREAD_LOCAL _Thread_local FDN_RUNTIME_TLS_MODEL
#endif

enum {
    FDN_BLOCKING_WAIT = 4,
    FDN_BLOCKING_READY = 1,
    FDN_BLOCKING_WORKER_LIMIT = 256,
};

typedef struct fdn_blocking_executor fdn_blocking_executor;

struct fdn_blocking_job {
    struct fdn_blocking_job *next;
    fdn_blocking_executor *executor;
    fdn_task *task;
    void *context;
    fdn_blocking_work_fn work;
#if defined(_WIN32)
    volatile LONG cancellation_requested;
#else
    atomic_bool cancellation_requested;
#endif
};

struct fdn_blocking_executor {
    fdn_blocking_job *pending_head;
    fdn_blocking_job *pending_tail;
    fdn_blocking_job *complete_head;
    fdn_blocking_job *complete_tail;
    size_t jobs;
    bool stopping;
#if defined(_WIN32)
    CRITICAL_SECTION lock;
    CONDITION_VARIABLE work_ready;
    HANDLE workers[FDN_BLOCKING_WORKER_LIMIT];
#else
    pthread_mutex_t lock;
    pthread_cond_t work_ready;
    pthread_t workers[FDN_BLOCKING_WORKER_LIMIT];
#endif
    fdn_task_external_source *source;
    size_t worker_count;
};

static FDN_BLOCKING_THREAD_LOCAL fdn_blocking_executor *fdn_blocking_current;

static void fdn_blocking_lock(fdn_blocking_executor *executor) {
#if defined(_WIN32)
    EnterCriticalSection(&executor->lock);
#else
    if (pthread_mutex_lock(&executor->lock) != 0) {
        fdn_panic_cstr("blocking executor lock failed");
    }
#endif
}

static void fdn_blocking_unlock(fdn_blocking_executor *executor) {
#if defined(_WIN32)
    LeaveCriticalSection(&executor->lock);
#else
    if (pthread_mutex_unlock(&executor->lock) != 0) {
        fdn_panic_cstr("blocking executor unlock failed");
    }
#endif
}

static void fdn_blocking_signal_work(fdn_blocking_executor *executor) {
#if defined(_WIN32)
    WakeConditionVariable(&executor->work_ready);
#else
    if (pthread_cond_signal(&executor->work_ready) != 0) {
        fdn_panic_cstr("blocking executor work signal failed");
    }
#endif
}

static void fdn_blocking_broadcast_work(fdn_blocking_executor *executor) {
#if defined(_WIN32)
    WakeAllConditionVariable(&executor->work_ready);
#else
    if (pthread_cond_broadcast(&executor->work_ready) != 0) {
        fdn_panic_cstr("blocking executor shutdown signal failed");
    }
#endif
}

static fdn_blocking_job *fdn_blocking_pop(fdn_blocking_job **head,
                                          fdn_blocking_job **tail) {
    fdn_blocking_job *job = *head;
    if (job == NULL) {
        return NULL;
    }
    *head = job->next;
    if (*head == NULL) {
        *tail = NULL;
    }
    job->next = NULL;
    return job;
}

static void fdn_blocking_push(fdn_blocking_job **head, fdn_blocking_job **tail,
                              fdn_blocking_job *job) {
    job->next = NULL;
    if (*tail == NULL) {
        *head = job;
    } else {
        (*tail)->next = job;
    }
    *tail = job;
}

static void fdn_blocking_request_cancellation(fdn_blocking_job *job) {
#if defined(_WIN32)
    (void)InterlockedExchange(&job->cancellation_requested, 1);
#else
    atomic_store_explicit(&job->cancellation_requested, true,
                          memory_order_release);
#endif
}

static bool fdn_blocking_cancellation_requested(void *context) {
    fdn_blocking_job *job = context;
#if defined(_WIN32)
    return InterlockedCompareExchange(&job->cancellation_requested, 0, 0) != 0;
#else
    return atomic_load_explicit(&job->cancellation_requested,
                                memory_order_acquire);
#endif
}

static void fdn_blocking_work(fdn_blocking_job *job) {
    fdn_task_cancellation_bind(fdn_blocking_cancellation_requested, job);
    FDN_ENTER_GENERATED(job->work(job->context));
    fdn_task_cancellation_unbind(fdn_blocking_cancellation_requested, job);
}

#if defined(_WIN32)
static DWORD WINAPI fdn_blocking_worker(void *context)
#else
static void *fdn_blocking_worker(void *context)
#endif
{
    fdn_blocking_executor *executor = context;
    void *spare = fdn_stack_thread_enter();
    for (;;) {
        fdn_blocking_job *job;
        fdn_blocking_lock(executor);
        while (executor->pending_head == NULL && !executor->stopping) {
#if defined(_WIN32)
            if (SleepConditionVariableCS(&executor->work_ready, &executor->lock,
                                         INFINITE) == 0) {
                fdn_panic_cstr("blocking executor work wait failed");
            }
#else
            if (pthread_cond_wait(&executor->work_ready, &executor->lock) != 0) {
                fdn_panic_cstr("blocking executor work wait failed");
            }
#endif
        }
        if (executor->stopping) {
            fdn_blocking_unlock(executor);
            break;
        }
        job = fdn_blocking_pop(&executor->pending_head, &executor->pending_tail);
        fdn_blocking_unlock(executor);
        if (job == NULL) {
            fdn_panic_cstr("blocking executor lost pending work");
        }
        fdn_blocking_work(job);
        fdn_blocking_lock(executor);
        fdn_blocking_push(&executor->complete_head, &executor->complete_tail, job);
        fdn_blocking_unlock(executor);
        fdn_task_external_source_notify(executor->source);
    }
    fdn_stack_thread_leave(spare);
#if defined(_WIN32)
    return 0;
#else
    return NULL;
#endif
}

static void fdn_blocking_start_worker(fdn_blocking_executor *executor) {
    const size_t index = executor->worker_count;
    if (index >= FDN_BLOCKING_WORKER_LIMIT) {
        return;
    }
#if defined(_WIN32)
    executor->workers[index] =
        CreateThread(NULL, 0, fdn_blocking_worker, executor, 0, NULL);
    if (executor->workers[index] == NULL) {
        fdn_panic_cstr("blocking executor worker creation failed");
    }
#else
    if (pthread_create(&executor->workers[index], NULL, fdn_blocking_worker,
                       executor) != 0) {
        fdn_panic_cstr("blocking executor worker creation failed");
    }
#endif
    ++executor->worker_count;
}

static void fdn_blocking_destroy(fdn_blocking_executor *executor) {
#if defined(_WIN32)
    DeleteCriticalSection(&executor->lock);
#else
    if (pthread_cond_destroy(&executor->work_ready) != 0 ||
        pthread_mutex_destroy(&executor->lock) != 0) {
        fdn_panic_cstr("blocking executor destroy failed");
    }
#endif
    fdn_dealloc(executor);
}

static void fdn_blocking_stop(fdn_blocking_executor *executor) {
    fdn_blocking_lock(executor);
    executor->stopping = true;
    fdn_blocking_broadcast_work(executor);
    fdn_blocking_unlock(executor);
    for (size_t index = 0; index < executor->worker_count; ++index) {
#if defined(_WIN32)
        if (WaitForSingleObject(executor->workers[index], INFINITE) != WAIT_OBJECT_0 ||
            CloseHandle(executor->workers[index]) == 0) {
            fdn_panic_cstr("blocking executor worker join failed");
        }
#else
        if (pthread_join(executor->workers[index], NULL) != 0) {
            fdn_panic_cstr("blocking executor worker join failed");
        }
#endif
    }
}

static bool fdn_blocking_wake_completed(void *context) {
    fdn_blocking_executor *executor = context;
    bool woke = false;
    if (executor == NULL || executor != fdn_blocking_current) {
        fdn_panic_cstr("blocking executor wake has no executor");
    }
    for (;;) {
        fdn_blocking_job *job;
        fdn_blocking_lock(executor);
        job = fdn_blocking_pop(&executor->complete_head, &executor->complete_tail);
        fdn_blocking_unlock(executor);
        if (job == NULL) {
            return woke;
        }
        fdn_task_wake(job->task, FDN_BLOCKING_READY);
        woke = true;
    }
}

static fdn_blocking_executor *fdn_blocking_open(void) {
    fdn_blocking_executor *executor = fdn_alloc(sizeof(*executor));
    executor->pending_head = NULL;
    executor->pending_tail = NULL;
    executor->complete_head = NULL;
    executor->complete_tail = NULL;
    executor->jobs = 0;
    executor->stopping = false;
    executor->source = NULL;
    executor->worker_count = 0;
#if defined(_WIN32)
    InitializeCriticalSection(&executor->lock);
    InitializeConditionVariable(&executor->work_ready);
#else
    if (pthread_mutex_init(&executor->lock, NULL) != 0 ||
        pthread_cond_init(&executor->work_ready, NULL) != 0) {
        fdn_panic_cstr("blocking executor initialization failed");
    }
#endif
    executor->source =
        fdn_task_external_source_open(fdn_blocking_wake_completed, executor);
    fdn_blocking_current = executor;
    return executor;
}

static void fdn_blocking_submit(fdn_blocking_job *job) {
    fdn_blocking_executor *executor = job->executor;
    fdn_blocking_lock(executor);
    if (executor->jobs > executor->worker_count) {
        fdn_blocking_start_worker(executor);
    }
    fdn_blocking_push(&executor->pending_head, &executor->pending_tail, job);
    fdn_blocking_signal_work(executor);
    fdn_blocking_unlock(executor);
}

/* A thread that could only sleep until the work is over does the work itself. */
static void fdn_blocking_start(void *context, bool alone) {
    fdn_blocking_job *job = context;
    if (!alone) {
        fdn_blocking_submit(job);
        return;
    }
    const bool previous = fdn_task_cancellation_enter(false);
    fdn_task_cancellation_leave(false);
    fdn_blocking_work(job);
    fdn_task_cancellation_leave(previous);
    fdn_task_wake(job->task, FDN_BLOCKING_READY);
}

static void fdn_blocking_cancel_wait(fdn_task *task, void *context) {
    fdn_blocking_job *job = context;
    if (job == NULL || job->task != task) {
        fdn_panic_cstr("blocking executor cancellation has no job");
    }
    fdn_blocking_request_cancellation(job);
}

static bool fdn_blocking_poll_work(fdn_blocking_job **slot, void *context,
                                   fdn_blocking_work_fn work, bool own) {
    fdn_task *current = fdn_task_current_get();
    if (current == NULL || slot == NULL || context == NULL || work == NULL) {
        fdn_panic_cstr("invalid blocking operation");
    }
    if (*slot != NULL) {
        fdn_blocking_job *job = *slot;
        unsigned int status;
        if (job->task != current ||
            !fdn_task_take_wake(job, FDN_BLOCKING_WAIT, &status) ||
            status != FDN_BLOCKING_READY) {
            fdn_panic_cstr("blocking operation resumed without completion");
        }
        fdn_blocking_executor *executor = job->executor;
        *slot = NULL;
        fdn_blocking_lock(executor);
        if (executor->jobs == 0) {
            fdn_panic_cstr("blocking executor job count underflow");
        }
        --executor->jobs;
        const bool stop = executor->jobs == 0;
        fdn_blocking_unlock(executor);
        fdn_dealloc(job);
        if (stop) {
            fdn_blocking_stop(executor);
            fdn_task_external_source_close(executor->source);
            executor->source = NULL;
            fdn_blocking_current = NULL;
            fdn_blocking_destroy(executor);
        }
        return true;
    }

    fdn_blocking_executor *executor = fdn_blocking_current;
    if (executor == NULL) {
        executor = fdn_blocking_open();
    }
    fdn_blocking_job *job = fdn_alloc(sizeof(*job));
    job->next = NULL;
    job->executor = executor;
    job->task = current;
    job->context = context;
    job->work = work;
#if defined(_WIN32)
    job->cancellation_requested =
        fdn_task_cancellation_requested(current) ? 1 : 0;
#else
    atomic_init(&job->cancellation_requested,
                fdn_task_cancellation_requested(current));
#endif
    *slot = job;
    fdn_task_park_current(job, NULL, FDN_BLOCKING_WAIT,
                          fdn_blocking_cancel_wait);
    fdn_blocking_lock(executor);
    if (executor->jobs == SIZE_MAX) {
        fdn_panic_cstr("blocking executor job count overflow");
    }
    ++executor->jobs;
    fdn_blocking_unlock(executor);
    if (own) {
        fdn_task_hold(current, fdn_blocking_start, job);
    } else {
        fdn_blocking_submit(job);
    }
    return false;
}

/* Native code can notice that another thread runs it: its thread-local values, those of the program
   in a callback, and a signal that ends its call because it came to the main thread. */
bool fdn_blocking_poll(fdn_blocking_job **slot, void *context, fdn_blocking_work_fn work) {
    return fdn_blocking_poll_work(slot, context, work, false);
}

bool fdn_blocking_poll_own(fdn_blocking_job **slot, void *context, fdn_blocking_work_fn work) {
    return fdn_blocking_poll_work(slot, context, work, true);
}

size_t fdn_blocking_live_jobs(void) {
    return fdn_blocking_current == NULL ? 0 : fdn_blocking_current->jobs;
}
