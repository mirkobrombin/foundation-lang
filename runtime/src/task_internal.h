#ifndef FOUNDATION_TASK_INTERNAL_H
#define FOUNDATION_TASK_INTERNAL_H

#include "foundation/runtime.h"

typedef void (*fdn_task_cancel_wait_fn)(fdn_task *task, void *context);
typedef bool (*fdn_task_idle_wake_fn)(void);
typedef bool (*fdn_task_idle_deadline_fn)(uint64_t *deadline_nanoseconds);
typedef void (*fdn_task_idle_sleep_fn)(uint64_t deadline_nanoseconds);
typedef bool (*fdn_task_external_wake_fn)(void *context);
typedef bool (*fdn_task_cancel_check_fn)(void *context);
typedef struct fdn_task_external_source fdn_task_external_source;
typedef struct fdn_task_executor_mailbox fdn_task_executor_mailbox;

struct fdn_task {
    struct fdn_task *next;
    struct fdn_task *before;
    struct fdn_task *supervisor_next;
    struct fdn_task *supervisor_before;
    void *supervisor;
    struct fdn_task *waiter;
    struct fdn_task *waiting_on;
    struct fdn_task *wait_next;
    void *wait_context;
    void *wait_value;
    fdn_task_cancel_wait_fn cancel_wait;
    unsigned int wait_kind;
    void *wake_context;
    unsigned int wake_kind;
    unsigned int wake_status;
    void *frame;
    fdn_task_executor_mailbox *executor;
    fdn_task_poll_fn poll;
    fdn_task_move_result_fn move_result;
    fdn_task_drop_frame_fn drop_frame;
    struct fdn_local_table *locals;
    bool cancellation_requested;
    bool wake_ready;
    bool queued;
    bool ready;
    bool transferred;
};

fdn_task *fdn_task_current_get(void);
void fdn_task_park_current(void *context, void *value, unsigned int kind,
                           fdn_task_cancel_wait_fn cancel_wait);
bool fdn_task_take_wake(void *context, unsigned int kind, unsigned int *status);
void fdn_task_wake(fdn_task *task, unsigned int status);
/* Tells whether the running task may take one more step without a turn of the queue. */
bool fdn_task_step_in_place(void);
void fdn_task_set_timer_source(fdn_task_idle_wake_fn wake,
                               fdn_task_idle_deadline_fn deadline,
                               fdn_task_idle_sleep_fn sleep);
fdn_task_external_source *fdn_task_external_source_open(
    fdn_task_external_wake_fn wake, void *context);
void fdn_task_external_source_notify(fdn_task_external_source *source);
void fdn_task_external_source_close(fdn_task_external_source *source);
/* Waits until the deadline, or until interrupt is called from any thread. The deadline 0 is over
   already, and UINT64_MAX never comes. */
typedef void (*fdn_task_wait_fn)(void *context, uint64_t deadline_nanoseconds);
typedef void (*fdn_task_interrupt_fn)(void *context);
/* Makes this thread wait in there when no task of it can go on. NULL ends that. */
void fdn_task_set_wait_source(fdn_task_wait_fn wait, fdn_task_interrupt_fn interrupt,
                              void *context);
/* Keeps work the task waits for until this thread would run another task or sleep, and calls start
   once by then. alone tells that nothing else of this thread could go on, end or be cancelled
   before the work is over, so that the work may run in there. */
typedef void (*fdn_task_start_fn)(void *context, bool alone);
void fdn_task_hold(fdn_task *task, fdn_task_start_fn start, void *context);
void fdn_task_transfer_out(fdn_task *task);
/* attach publishes the source to notify when cancel starts returning true, and
 * NULL once that source is about to close. */
typedef void (*fdn_task_transfer_attach_fn)(void *context,
                                            fdn_task_external_source *source);
void fdn_task_run_transferred(fdn_task *task, fdn_task_cancel_check_fn cancel,
                              fdn_task_transfer_attach_fn attach, void *context);
void fdn_task_cancellation_bind(fdn_task_cancel_check_fn cancel,
                                void *context);
void fdn_task_cancellation_unbind(fdn_task_cancel_check_fn cancel,
                                  void *context);

#endif
