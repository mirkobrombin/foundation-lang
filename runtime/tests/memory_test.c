#include "foundation/runtime.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#if !defined(_WIN32)
#include <pthread.h>
#endif

#define REQUIRE(condition) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            return 1; \
        } \
    } while (0)

enum { BLOCKS = 200 };

static size_t size_at(size_t index) {
    static const size_t edges[] = {0,  1,    16,   24,   25,   40,   41,
                                   1023, 1024, 1032, 1033, 1048, 4096, 70000};
    return edges[index % (sizeof(edges) / sizeof(edges[0]))];
}

static int fill_and_resize(void) {
    unsigned char *blocks[BLOCKS];
    for (size_t round = 0; round < 3; ++round) {
        for (size_t index = 0; index < BLOCKS; ++index) {
            blocks[index] = foundation_runtime_memory_allocate(size_at(index));
            REQUIRE(blocks[index] != NULL);
            REQUIRE((uintptr_t)blocks[index] % 16 == 0);
            memset(blocks[index], (int)index, size_at(index));
        }
        for (size_t index = 0; index < BLOCKS; ++index) {
            const size_t previous = size_at(index);
            const size_t size = size_at(index + round + 1);
            blocks[index] = foundation_runtime_memory_resize(blocks[index], previous, size);
            REQUIRE(blocks[index] != NULL);
            for (size_t byte = 0; byte < previous && byte < size; ++byte) {
                REQUIRE(blocks[index][byte] == (unsigned char)index);
            }
            memset(blocks[index], 0xa5, size);
        }
        for (size_t index = 0; index < BLOCKS; ++index) {
            foundation_runtime_memory_release(blocks[index], size_at(index + round + 1));
        }
    }
    return 0;
}

#if defined(__linux__)
/* A large block starts at a cache line, also after it has grown between other blocks. */
static int large_blocks(void) {
    unsigned char *blocks[16];
    size_t size = 4096;
    for (size_t index = 0; index < 16; ++index) {
        blocks[index] = foundation_runtime_memory_allocate(size + index * 24);
        REQUIRE(blocks[index] != NULL && (uintptr_t)blocks[index] % 64 == 0);
        memset(blocks[index], (int)index, size + index * 24);
    }
    for (; size < 1000000; size *= 2) {
        for (size_t index = 0; index < 16; ++index) {
            const size_t previous = size + index * 24;
            const size_t next = size * 2 + index * 24;
            blocks[index] = foundation_runtime_memory_resize(blocks[index], previous, next);
            REQUIRE(blocks[index] != NULL && (uintptr_t)blocks[index] % 64 == 0);
            REQUIRE(blocks[index][0] == index && blocks[index][previous - 1] == index);
            memset(blocks[index] + previous, (int)index, next - previous);
        }
    }
    for (size_t index = 0; index < 16; ++index) {
        foundation_runtime_memory_release(blocks[index], size + index * 24);
    }
    return 0;
}
#endif

/* Blocks by class and by size are the same blocks. */
static int take_and_give(void) {
    for (size_t round = 0; round < 3; ++round) {
        for (size_t bin = 0; bin < 64; ++bin) {
            const size_t size = 24 + 16 * bin;
            unsigned char *first = foundation_runtime_memory_take(bin);
            unsigned char *second = foundation_runtime_memory_allocate(size);
            REQUIRE(first != NULL && second != NULL && first != second);
            REQUIRE((uintptr_t)first % 16 == 0);
            memset(first, 0x5a, size);
            memset(second, 0xa5, size);
            REQUIRE(first[size - 1] == 0x5a);
            foundation_runtime_memory_release(first, size);
            foundation_runtime_memory_give(second, bin);
        }
    }
    return 0;
}

#if !defined(_WIN32)
static void *worker_fill(void *result) {
    *(int *)result = fill_and_resize();
    return NULL;
}

static void *worker_release(void *context) {
    void **blocks = context;
    for (size_t index = 0; index < BLOCKS; ++index) {
        foundation_runtime_memory_release(blocks[index], size_at(index));
    }
    return NULL;
}

static void *worker_allocate(void *context) {
    void **blocks = context;
    for (size_t index = 0; index < BLOCKS; ++index) {
        blocks[index] = foundation_runtime_memory_allocate(size_at(index));
    }
    return NULL;
}

static int cross_threads(void) {
    pthread_t threads[4];
    int results[4] = {0};
    void *blocks[BLOCKS];
    for (size_t index = 0; index < 4; ++index) {
        REQUIRE(pthread_create(&threads[index], NULL, worker_fill, &results[index]) == 0);
    }
    for (size_t index = 0; index < 4; ++index) {
        REQUIRE(pthread_join(threads[index], NULL) == 0);
        REQUIRE(results[index] == 0);
    }
    for (size_t round = 0; round < 3; ++round) {
        REQUIRE(pthread_create(&threads[0], NULL, worker_allocate, blocks) == 0);
        REQUIRE(pthread_join(threads[0], NULL) == 0);
        for (size_t index = 0; index < BLOCKS; ++index) REQUIRE(blocks[index] != NULL);
        REQUIRE(pthread_create(&threads[0], NULL, worker_release, blocks) == 0);
        REQUIRE(pthread_join(threads[0], NULL) == 0);
    }
    return 0;
}
#endif

int main(int argc, char **argv) {
    const size_t live = fdn_live_allocations();
    if (argc > 1 && strcmp(argv[1], "twice") == 0) {
        void *block = foundation_runtime_memory_allocate(64);
        foundation_runtime_memory_release(block, 64);
        foundation_runtime_memory_release(block, 64);
        return 0;
    }
    if (argc > 1 && strcmp(argv[1], "given-twice") == 0) {
        void *block = foundation_runtime_memory_take(3);
        foundation_runtime_memory_give(block, 3);
        foundation_runtime_memory_give(block, 3);
        return 0;
    }
    foundation_runtime_memory_release(NULL, 64);
    void *moved = foundation_runtime_memory_resize(NULL, 0, 40);
    REQUIRE(moved != NULL);
    /* Both sizes fit into the same block. */
    REQUIRE(foundation_runtime_memory_resize(moved, 40, 25) == moved);
    foundation_runtime_memory_release(moved, 25);
    REQUIRE(foundation_runtime_memory_allocate(SIZE_MAX) == NULL);
    REQUIRE(fill_and_resize() == 0);
    REQUIRE(take_and_give() == 0);
#if defined(__linux__)
    REQUIRE(large_blocks() == 0);
#endif
#if !defined(_WIN32)
    REQUIRE(cross_threads() == 0);
#endif
    REQUIRE(fdn_live_allocations() == live);
    return 0;
}
