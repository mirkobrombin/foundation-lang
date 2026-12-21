#include "foundation/runtime.h"

#include <assert.h>
#include <stdint.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#endif

typedef struct test_frame {
    int32_t input;
    int32_t result;
    int *polls;
    bool yield_once;
    bool yielded;
    bool *cancellation_seen;
} test_frame;

typedef struct parent_frame {
    fdn_task *child;
    int32_t result;
    int *parent_polls;
    int *child_polls;
    bool *parent_cancellation_seen;
    bool *child_cancellation_seen;
} parent_frame;

typedef struct supervisor_task_frame {
    uint64_t supervisor;
    fdn_task *joining;
    bool *cancellation_seen;
} supervisor_task_frame;

static fdn_task_poll poll_test(void *raw, bool cancellation_requested) {
    test_frame *frame = raw;
    ++*frame->polls;
    if (frame->cancellation_seen != NULL) {
        *frame->cancellation_seen = cancellation_requested;
    }
    if (frame->yield_once && !frame->yielded && !cancellation_requested) {
        frame->yielded = true;
        return FDN_TASK_PENDING;
    }
    frame->result = frame->input * 2;
    return FDN_TASK_READY;
}

static void move_test_result(void *raw, void *output) {
    test_frame *frame = raw;
    *(int32_t *)output = frame->result;
}

static void drop_test_frame(void *raw) { fdn_dealloc(raw); }

static fdn_task *spawn_test(int32_t input, int *polls, bool yield_once,
                            bool *cancellation_seen) {
    test_frame *frame = fdn_alloc(sizeof(*frame));
    frame->input = input;
    frame->result = 0;
    frame->polls = polls;
    frame->yield_once = yield_once;
    frame->yielded = false;
    frame->cancellation_seen = cancellation_seen;
    return fdn_task_spawn(frame, poll_test, move_test_result, drop_test_frame);
}

static fdn_task_poll poll_parent(void *raw, bool cancellation_requested) {
    parent_frame *frame = raw;
    int32_t child_result;
    ++*frame->parent_polls;
    if (frame->parent_cancellation_seen != NULL) {
        *frame->parent_cancellation_seen = cancellation_requested;
    }
    if (frame->child == NULL) {
        frame->child = spawn_test(20, frame->child_polls, true,
                                  frame->child_cancellation_seen);
    }
    if (!fdn_task_poll_wait(&frame->child, &child_result)) {
        return FDN_TASK_PENDING;
    }
    frame->result = child_result + 2;
    return FDN_TASK_READY;
}

static fdn_task_poll poll_sync_parent(void *raw, bool cancellation_requested) {
    parent_frame *frame = raw;
    int32_t child_result;
    ++*frame->parent_polls;
    if (frame->parent_cancellation_seen != NULL) {
        *frame->parent_cancellation_seen = cancellation_requested;
    }
    frame->child = spawn_test(20, frame->child_polls, true,
                              frame->child_cancellation_seen);
    fdn_task_wait(&frame->child, &child_result);
    frame->result = child_result + 2;
    return FDN_TASK_READY;
}

static void move_parent_result(void *raw, void *output) {
    parent_frame *frame = raw;
    *(int32_t *)output = frame->result;
}

static void drop_parent_frame(void *raw) {
    parent_frame *frame = raw;
    fdn_task_drop(&frame->child);
    fdn_dealloc(frame);
}

static fdn_task *spawn_parent(int *parent_polls, int *child_polls,
                              bool *parent_cancellation_seen,
                              bool *child_cancellation_seen) {
    parent_frame *frame = fdn_alloc(sizeof(*frame));
    frame->child = NULL;
    frame->result = 0;
    frame->parent_polls = parent_polls;
    frame->child_polls = child_polls;
    frame->parent_cancellation_seen = parent_cancellation_seen;
    frame->child_cancellation_seen = child_cancellation_seen;
    return fdn_task_spawn(frame, poll_parent, move_parent_result, drop_parent_frame);
}

static fdn_task *spawn_sync_parent(int *parent_polls, int *child_polls,
                                   bool *parent_cancellation_seen,
                                   bool *child_cancellation_seen) {
    parent_frame *frame = fdn_alloc(sizeof(*frame));
    frame->child = NULL;
    frame->result = 0;
    frame->parent_polls = parent_polls;
    frame->child_polls = child_polls;
    frame->parent_cancellation_seen = parent_cancellation_seen;
    frame->child_cancellation_seen = child_cancellation_seen;
    return fdn_task_spawn(frame, poll_sync_parent, move_parent_result, drop_parent_frame);
}

static fdn_task_poll poll_supervisor_task(void *raw, bool cancellation_requested) {
    supervisor_task_frame *frame = raw;
    if (cancellation_requested) {
        *frame->cancellation_seen = true;
    }
    if (frame->joining == NULL) {
        frame->joining = foundation_runtime_supervisor_cancel_task(frame->supervisor);
        frame->supervisor = 0;
    }
    if (!fdn_task_poll_wait(&frame->joining, NULL)) {
        return FDN_TASK_PENDING;
    }
    return FDN_TASK_READY;
}

static void move_supervisor_task_result(void *raw, void *output) {
    (void)raw;
    (void)output;
}

static void drop_supervisor_task_frame(void *raw) {
    supervisor_task_frame *frame = raw;
    if (frame->supervisor != 0) {
        foundation_runtime_supervisor_cancel(frame->supervisor);
        foundation_runtime_supervisor_release(frame->supervisor);
    }
    fdn_task_drop(&frame->joining);
    fdn_dealloc(frame);
}

static fdn_task *spawn_supervisor_task(uint64_t supervisor,
                                       bool *cancellation_seen) {
    supervisor_task_frame *frame = fdn_alloc(sizeof(*frame));
    frame->supervisor = supervisor;
    frame->joining = NULL;
    frame->cancellation_seen = cancellation_seen;
    return fdn_task_spawn(frame, poll_supervisor_task,
                          move_supervisor_task_result,
                          drop_supervisor_task_frame);
}

typedef struct local_trace {
    int drops;
    int polls;
    bool cancelled;
} local_trace;

static void record_drop(void *raw) {
    local_trace *trace = raw;
    ++trace->drops;
}

static void check_local(local_trace *trace, bool task, bool fresh) {
    uintptr_t cell = fdn_local_find(1, task);
    if (fresh) {
        assert(cell == 0);
        assert(fdn_local_find(1, task) == 1);
        cell = fdn_local_install(1, task, trace, NULL, record_drop);
    }
    assert(cell > 2);
    assert(fdn_local_environment(cell) == trace);
    assert(fdn_local_find(1, task) == cell);
}

#if defined(_WIN32)
static DWORD WINAPI local_worker(void *raw) {
#else
static void *local_worker(void *raw) {
#endif
    local_trace *trace = raw;
    check_local(trace, false, true);
    check_local(trace, true, true);
    check_local(trace, false, false);
    assert(trace->drops == 0);
    return 0;
}

static fdn_task_poll poll_local(void *raw, bool cancelled) {
    local_trace *trace = raw;
    check_local(trace, true, trace->polls == 0);
    assert(trace->drops == 0);
    trace->cancelled = cancelled;
    return ++trace->polls == 1 ? FDN_TASK_PENDING : FDN_TASK_READY;
}

static void move_local(void *raw, void *output) {
    local_trace *trace = raw;
    assert(trace->drops == 1);
    *(int *)output = trace->polls;
}

static void finish_local(void *raw) {
    local_trace *trace = raw;
    assert(trace->drops == 1);
}

enum { many_local_count = 300 };

typedef struct many_locals {
    uintptr_t keys[many_local_count];
    uintptr_t cells[many_local_count];
    int order[many_local_count];
    int dropped;
} many_locals;

typedef struct many_local_entry {
    many_locals *owner;
    int position;
} many_local_entry;

static many_local_entry many_entries[many_local_count];

static void record_many_drop(void *raw) {
    many_local_entry *entry = raw;
    entry->owner->order[entry->owner->dropped++] = entry->position;
}

#if defined(_WIN32)
static DWORD WINAPI many_local_worker(void *raw) {
#else
static void *many_local_worker(void *raw) {
#endif
    many_locals *locals = raw;
    for (int i = 0; i < many_local_count; ++i) {
        locals->keys[i] = (uintptr_t)(0x10000 + i * 64);
        many_entries[i] = (many_local_entry){locals, i};
        assert(fdn_local_find(locals->keys[i], false) == 0);
        locals->cells[i] = fdn_local_install(locals->keys[i], false, &many_entries[i], NULL,
                                             record_many_drop);
        assert(locals->cells[i] > 2);
        for (int j = 0; j <= i; j += 7) {
            assert(fdn_local_find(locals->keys[j], false) == locals->cells[j]);
        }
    }
    for (int i = 0; i < many_local_count; ++i) {
        assert(fdn_local_find(locals->keys[i], false) == locals->cells[i]);
        assert(fdn_local_environment(locals->cells[i]) == &many_entries[i]);
    }
    assert(fdn_local_find((uintptr_t)0x7fff0, false) == 0);
    return 0;
}

static void test_many_locals(void) {
    static many_locals locals;
#if defined(_WIN32)
    HANDLE thread = CreateThread(NULL, 0, many_local_worker, &locals, 0, NULL);
    assert(thread != NULL);
    assert(WaitForSingleObject(thread, INFINITE) == WAIT_OBJECT_0);
    assert(CloseHandle(thread));
#else
    pthread_t thread;
    assert(pthread_create(&thread, NULL, many_local_worker, &locals) == 0);
    assert(pthread_join(thread, NULL) == 0);
#endif
    assert(locals.dropped == many_local_count);
    for (int i = 0; i < many_local_count; ++i) {
        assert(locals.order[i] == many_local_count - 1 - i);
    }
}

static void test_locals(void) {
    local_trace workers[2] = {0};
    local_trace first = {0};
    local_trace second = {0};
    int polls = 0;
#if defined(_WIN32)
    HANDLE threads[2];
    for (int i = 0; i < 2; ++i) {
        threads[i] = CreateThread(NULL, 0, local_worker, &workers[i], 0, NULL);
        assert(threads[i] != NULL);
    }
    for (int i = 0; i < 2; ++i) {
        assert(WaitForSingleObject(threads[i], INFINITE) == WAIT_OBJECT_0);
        assert(CloseHandle(threads[i]));
    }
#else
    pthread_t threads[2];
    for (int i = 0; i < 2; ++i) {
        assert(pthread_create(&threads[i], NULL, local_worker, &workers[i]) == 0);
    }
    for (int i = 0; i < 2; ++i) {
        assert(pthread_join(threads[i], NULL) == 0);
    }
#endif
    assert(workers[0].drops == 2 && workers[1].drops == 2);
    fdn_task *a = fdn_task_spawn(&first, poll_local, move_local, finish_local);
    fdn_task *b = fdn_task_spawn(&second, poll_local, move_local, finish_local);
    fdn_task_wait(&a, &polls);
    assert(polls == 2 && first.drops == 1 && !first.cancelled);
    assert(second.polls == 1 && second.drops == 0);
    fdn_task_drop(&b);
    assert(second.polls == 2 && second.cancelled && second.drops == 1);
}

int main(void) {
    test_locals();
    test_many_locals();
    int polls = 0;
    int32_t result = 0;
    bool cancellation_seen = false;
    fdn_task *first = spawn_test(21, &polls, true, NULL);
    fdn_task *second = spawn_test(5, &polls, false, NULL);

    assert(polls == 0);
    assert(fdn_task_live_count() == 2);
    fdn_task_wait(&first, &result);
    assert(first == NULL);
    assert(result == 42);
    assert(polls == 3);
    assert(fdn_task_live_count() == 1);

    fdn_task_drop(&second);
    assert(second == NULL);
    assert(fdn_task_live_count() == 0);

    fdn_task *cancelled = spawn_test(8, &polls, true, &cancellation_seen);
    fdn_task_drop(&cancelled);
    assert(cancelled == NULL);
    assert(cancellation_seen);
    assert(fdn_task_live_count() == 0);

    int parent_polls = 0;
    int child_polls = 0;
    fdn_task *parent = spawn_parent(&parent_polls, &child_polls, NULL, NULL);
    fdn_task_wait(&parent, &result);
    assert(parent == NULL);
    assert(result == 42);
    assert(parent_polls == 2);
    assert(child_polls == 2);
    assert(fdn_task_live_count() == 0);

    bool parent_cancellation_seen = false;
    bool child_cancellation_seen = false;
    fdn_task *cancelled_parent = spawn_parent(&parent_polls, &child_polls,
                                               &parent_cancellation_seen,
                                               &child_cancellation_seen);
    fdn_task_drop(&cancelled_parent);
    assert(cancelled_parent == NULL);
    assert(parent_cancellation_seen);
    assert(child_cancellation_seen);
    assert(fdn_task_live_count() == 0);

    parent_cancellation_seen = false;
    child_cancellation_seen = false;
    fdn_task *cancelled_sync_parent =
        spawn_sync_parent(&parent_polls, &child_polls, &parent_cancellation_seen,
                          &child_cancellation_seen);
    fdn_task_drop(&cancelled_sync_parent);
    assert(cancelled_sync_parent == NULL);
    assert(parent_cancellation_seen);
    assert(child_cancellation_seen);
    assert(fdn_task_live_count() == 0);

    int supervised_polls = 0;
    uint64_t supervisor = foundation_runtime_supervisor_open();
    fdn_task *supervised_first = spawn_test(3, &supervised_polls, true, NULL);
    fdn_task *supervised_second = spawn_test(4, &supervised_polls, false, NULL);
    foundation_runtime_supervisor_adopt(supervisor, supervised_first);
    foundation_runtime_supervisor_adopt(supervisor, supervised_second);
    assert(foundation_runtime_supervisor_live_count() == 1);
    foundation_runtime_supervisor_wait(supervisor);
    foundation_runtime_supervisor_release(supervisor);
    assert(supervised_polls == 3);
    assert(foundation_runtime_supervisor_live_count() == 0);
    assert(fdn_task_live_count() == 0);

    bool supervised_cancellation_seen = false;
    supervisor = foundation_runtime_supervisor_open();
    fdn_task *supervised_cancelled =
        spawn_test(5, &supervised_polls, true, &supervised_cancellation_seen);
    foundation_runtime_supervisor_adopt(supervisor, supervised_cancelled);
    foundation_runtime_supervisor_cancel(supervisor);
    foundation_runtime_supervisor_release(supervisor);
    assert(supervised_cancellation_seen);
    assert(foundation_runtime_supervisor_live_count() == 0);
    assert(fdn_task_live_count() == 0);

    bool nested_cancellation_seen = false;
    bool nested_child_cancellation_seen = false;
    uint64_t nested = foundation_runtime_supervisor_open();
    fdn_task *nested_child = spawn_test(6, &supervised_polls, true,
                                        &nested_child_cancellation_seen);
    foundation_runtime_supervisor_adopt(nested, nested_child);
    supervisor = foundation_runtime_supervisor_open();
    fdn_task *supervised_nested =
        spawn_supervisor_task(nested, &nested_cancellation_seen);
    foundation_runtime_supervisor_adopt(supervisor, supervised_nested);
    foundation_runtime_supervisor_cancel(supervisor);
    foundation_runtime_supervisor_release(supervisor);
    assert(nested_cancellation_seen);
    assert(nested_child_cancellation_seen);
    assert(foundation_runtime_supervisor_live_count() == 0);
    assert(fdn_task_live_count() == 0);
    local_trace root = {0};
    check_local(&root, false, true);
    check_local(&root, true, true);
    fdn_local_thread_exit();
    fdn_local_thread_exit();
    assert(root.drops == 2);
    assert(fdn_local_find(1, false) == 2);
    assert(fdn_local_find(1, true) == 2);
    assert(fdn_live_allocations() == 0);
    return 0;
}
