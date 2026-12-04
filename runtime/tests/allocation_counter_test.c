#include "foundation/runtime.h"

#if !defined(_WIN32)
#include <pthread.h>

enum { COUNTER_ROUNDS = 10000 };

struct allocation_transfer {
    void *incoming;
    void *outgoing;
};

static void *transfer_allocations(void *context) {
    struct allocation_transfer *transfer = context;
    fdn_dealloc(transfer->incoming);
    for (unsigned round = 0; round < COUNTER_ROUNDS; ++round) {
        fdn_dealloc(fdn_alloc(16));
    }
    transfer->outgoing = fdn_alloc(16);
    return NULL;
}

static int cross_thread_counters(void) {
    const size_t before = fdn_total_allocations();
    struct allocation_transfer transfer = {fdn_alloc(16), NULL};
    pthread_t worker;
    if (pthread_create(&worker, NULL, transfer_allocations, &transfer) != 0) {
        fdn_dealloc(transfer.incoming);
        return 5;
    }
    bool snapshots_valid = true;
    for (unsigned round = 0; round < COUNTER_ROUNDS; ++round) {
        void *value = fdn_alloc(16);
        const size_t live = fdn_live_allocations();
        if (live == 0 || live > 2) {
            snapshots_valid = false;
        }
        fdn_dealloc(value);
    }
    if (pthread_join(worker, NULL) != 0) {
        return 6;
    }
    fdn_dealloc(transfer.outgoing);
    const size_t expected = before + 2 * COUNTER_ROUNDS + 2;
    return snapshots_valid && fdn_total_allocations() == expected &&
        fdn_total_deallocations() == expected && fdn_live_allocations() == 0 ? 0 : 7;
}
#endif

int main(void) {
    void *first;
    void *second;
    if (fdn_total_allocations() != 0 || fdn_total_deallocations() != 0 ||
        fdn_live_allocations() != 0) {
        return 1;
    }

    first = fdn_alloc(1);
    second = fdn_alloc(16);
    if (fdn_total_allocations() != 2 || fdn_total_deallocations() != 0 ||
        fdn_live_allocations() != 2) {
        return 2;
    }

    fdn_dealloc(first);
    if (fdn_total_allocations() != 2 || fdn_total_deallocations() != 1 ||
        fdn_live_allocations() != 1) {
        return 3;
    }

    fdn_dealloc(second);
    if (fdn_total_allocations() != 2 || fdn_total_deallocations() != 2 ||
        fdn_live_allocations() != 0) {
        return 4;
    }
#if !defined(_WIN32)
    return cross_thread_counters();
#else
    return 0;
#endif
}
