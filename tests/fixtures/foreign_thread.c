#include <pthread.h>
#include <stdint.h>

int32_t foreign_thread_work(int32_t seed);

enum { foreign_thread_count = 8, foreign_thread_rounds = 200 };

static void *foreign_thread_entry(void *argument) {
    intptr_t seed = (intptr_t)argument;
    int32_t total = 0;
    for (int round = 0; round < foreign_thread_rounds; ++round) {
        total += foreign_thread_work((int32_t)seed);
    }
    return (void *)(intptr_t)total;
}

int32_t foreign_thread_run(void) {
    pthread_t threads[foreign_thread_count];
    for (intptr_t index = 0; index < foreign_thread_count; ++index) {
        if (pthread_create(&threads[index], NULL, foreign_thread_entry, (void *)index) != 0) {
            return -1;
        }
    }
    int32_t total = 0;
    for (int index = 0; index < foreign_thread_count; ++index) {
        void *result = NULL;
        if (pthread_join(threads[index], &result) != 0) {
            return -1;
        }
        total += (int32_t)(intptr_t)result;
    }
    return total;
}
