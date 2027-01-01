#include "foundation/runtime.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(_WIN32)
#include <pthread.h>
#include <unistd.h>
#endif
#if defined(__linux__)
#include <malloc.h>
#endif

#if defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
#define FDN_TEST_SANITIZED 1
#endif
#endif
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
#define FDN_TEST_SANITIZED 1
#endif
#if defined(__linux__) && defined(__GLIBC__)
#if __GLIBC_PREREQ(2, 34) && UINTPTR_MAX > 0xffffffffU && !defined(FDN_TEST_SANITIZED)
#define FDN_TEST_FIELD_REST 1
#endif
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

#if defined(__linux__)
/* Whether the system knows that a whole block wants huge pages: 1, 0, or -1 if it does not tell.
   A block in two ranges of memory does not count, because it could not move. */
static int huge_pages(void *block) {
    const uintptr_t place = (uintptr_t)block, last = place + malloc_usable_size(block) - 1;
    if (access("/sys/kernel/mm/transparent_hugepage/enabled", F_OK) != 0) return -1;
    FILE *maps = fopen("/proc/self/smaps", "r");
    if (maps == NULL) return -1;
    char line[4096];
    int inside = 0, found = -1;
    while (found < 0 && fgets(line, sizeof(line), maps) != NULL) {
        unsigned long long start, end;
        if (sscanf(line, "%llx-%llx ", &start, &end) == 2) {
            inside = place >= start && place < end;
            if (inside && last >= end) found = 0;
        } else if (inside && strncmp(line, "VmFlags:", 8) == 0) {
            found = strstr(line, " hg") != NULL;
        }
    }
    fclose(maps);
    return found;
}

/* A crash report holds every block, and none of the addresses that are only taken for later. */
static int crash_report(void) {
    enum { BLOCKS = 65536 };
    unsigned char **blocks = malloc(BLOCKS * sizeof(*blocks));
    REQUIRE(blocks != NULL);
    for (size_t index = 0; index < BLOCKS; ++index) {
        blocks[index] = foundation_runtime_memory_allocate(200);
        REQUIRE(blocks[index] != NULL);
        memset(blocks[index], 0x5a, 200);
    }
    FILE *maps = fopen("/proc/self/smaps", "r");
    char line[4096];
    unsigned long long start = 0, end = 0;
    size_t lost = 0, large = 0;
    while (maps != NULL && fgets(line, sizeof(line), maps) != NULL) {
        unsigned long long from, to;
        if (sscanf(line, "%llx-%llx ", &from, &to) == 2) {
            start = from;
            end = to;
        }
        if (strncmp(line, "VmFlags:", 8) != 0) continue;
        if (strstr(line, " dd") == NULL) {
#if !defined(FDN_TEST_SANITIZED)
            if (end - start > (unsigned long long)4 << 30) ++large;
#endif
            continue;
        }
        for (size_t index = 0; index < BLOCKS; ++index) {
            const uintptr_t place = (uintptr_t)blocks[index];
            if (place + 199 >= start && place < end) ++lost;
        }
    }
    if (maps != NULL) fclose(maps);
    REQUIRE(lost == 0 && large == 0);
    for (size_t index = 0; index < BLOCKS; ++index) {
        foundation_runtime_memory_release(blocks[index], 200);
    }
    free(blocks);
    return 0;
}

/* Large blocks ask for huge pages when they grow, or when the program says that it fills them. */
static int huge_blocks(void) {
    const size_t size = (size_t)64 << 20;
    const uint64_t zero = 0, three = 3;
    /* The C library can ask for huge pages itself. */
    const int asks = getenv("GLIBC_TUNABLES") != NULL;
#if defined(__GLIBC__)
    /* After the release of a large block, the next ones could come from the heap. */
    (void)mallopt(M_MMAP_THRESHOLD, 1 << 20);
#endif
    unsigned char *block = foundation_runtime_memory_allocate(size);
    REQUIRE(block != NULL && (asks || huge_pages(block) != 1));
    block[0] = 0x5a;
    block[size - 1] = 0xa5;
    /* A block that shrinks leaves its pages as they are. */
    block = foundation_runtime_memory_resize(block, size, size / 2);
    REQUIRE(block != NULL && (asks || huge_pages(block) != 1) && block[0] == 0x5a);
    block[size / 2 - 1] = 0xa5;
    block = foundation_runtime_memory_resize(block, size / 2, size);
    REQUIRE(block != NULL && (uintptr_t)block % 64 == 0 && huge_pages(block) != 0);
    block = foundation_runtime_memory_resize(block, size, size * 2);
    REQUIRE(block != NULL && huge_pages(block) != 0);
    REQUIRE(block[0] == 0x5a && block[size / 2 - 1] == 0xa5);
    foundation_runtime_memory_release(block, size * 2);
    /* The rooms of a list with elements of 16 bytes, which end just before a page does. */
    for (size_t room = ((size_t)4 << 20) - 64; room < size / 4; room = room * 2 + 64) {
        const size_t next = room * 2 + 64;
        block = foundation_runtime_memory_allocate(room);
        REQUIRE(block != NULL);
        block = foundation_runtime_memory_resize(block, room, next);
        REQUIRE(block != NULL && huge_pages(block) != 0);
        block = foundation_runtime_memory_resize(block, next, next * 2 + 64);
        REQUIRE(block != NULL && huge_pages(block) != 0);
        foundation_runtime_memory_release(block, next * 2 + 64);
        block = foundation_runtime_memory_fill_dense(&zero, sizeof(zero), (next + 48) / 8);
        REQUIRE(block != NULL && huge_pages(block) != 0);
        foundation_runtime_memory_release(block, next + 48);
    }
    block = foundation_runtime_memory_fill(&zero, sizeof(zero), size / sizeof(zero));
    REQUIRE(block != NULL && (asks || huge_pages(block) != 1));
    foundation_runtime_memory_release(block, size);
    block = foundation_runtime_memory_fill_dense(&zero, sizeof(zero), size / sizeof(zero));
    REQUIRE(block != NULL && huge_pages(block) != 0);
    for (size_t index = 0; index < size; index += 4096) REQUIRE(block[index] == 0);
    REQUIRE(block[size - 1] == 0);
    foundation_runtime_memory_release(block, size);
    /* A zeroed block starts at another place in its page, and it moves again when it grows. */
    for (int dense = 0; dense < 2; ++dense) {
        block = dense ? foundation_runtime_memory_fill_dense(&zero, sizeof(zero), size / 8)
                      : foundation_runtime_memory_fill(&zero, sizeof(zero), size / 8);
        REQUIRE(block != NULL);
        block[0] = 0x5a;
        block[size - 1] = 0xa5;
        block = foundation_runtime_memory_resize(block, size, size * 2);
        REQUIRE(block != NULL && (uintptr_t)block % 64 == 0 && huge_pages(block) != 0);
        REQUIRE(block[0] == 0x5a && block[size / 2] == 0 && block[size - 1] == 0xa5);
        foundation_runtime_memory_release(block, size * 2);
    }
    /* A small block that grows to a large one at once. */
    block = foundation_runtime_memory_allocate(100);
    REQUIRE(block != NULL);
    memset(block, 0x5a, 100);
    block = foundation_runtime_memory_resize(block, 100, size);
    REQUIRE(block != NULL && huge_pages(block) != 0 && block[0] == 0x5a && block[99] == 0x5a);
    foundation_runtime_memory_release(block, size);
    uint64_t *words = foundation_runtime_memory_fill(&three, sizeof(three), size / sizeof(three));
    REQUIRE(words != NULL && (asks || huge_pages(words) != 1));
    foundation_runtime_memory_release(words, size);
    words = foundation_runtime_memory_fill_dense(&three, sizeof(three), size / sizeof(three));
    REQUIRE(words != NULL && huge_pages(words) != 0);
    REQUIRE(words[0] == 3 && words[size / sizeof(three) - 1] == 3);
    foundation_runtime_memory_release(words, size);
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

#if defined(FDN_TEST_FIELD_REST)
typedef struct field_rest_frame {
    size_t bin;
    unsigned char tag;
    unsigned char *block;
} field_rest_frame;

static void *field_rest_worker(void *context) {
    field_rest_frame *frame = context;
    const size_t size = 24 + 16 * frame->bin;
    frame->block = foundation_runtime_memory_take(frame->bin);
    if (frame->block == NULL) return (void *)1;
    memset(frame->block, frame->tag, size);
    return NULL;
}

static int field_rest_round(size_t bin, unsigned char tag, unsigned char **block) {
    field_rest_frame frame = {bin, tag, NULL};
    pthread_t thread;
    void *result = NULL;
    REQUIRE(pthread_create(&thread, NULL, field_rest_worker, &frame) == 0);
    REQUIRE(pthread_join(thread, &result) == 0);
    REQUIRE(result == NULL && frame.block != NULL);
    *block = frame.block;
    return 0;
}

static int field_rest_filled(const unsigned char *block, size_t size, unsigned char tag) {
    for (size_t index = 0; index < size; ++index) {
        if (block[index] != tag) return 1;
    }
    return 0;
}

/* A thread exits with its block still live. The next thread must get the untouched rest of the
   same run, not a new run. Repeating the round checks that a saved rest can be saved again. */
static int field_rests(void) {
    const size_t bin = 63;
    const size_t size = 24 + 16 * bin;
    const size_t stride = 32 + 16 * bin;
    unsigned char *first = NULL, *second = NULL, *third = NULL;
    REQUIRE(field_rest_round(bin, 0x5a, &first) == 0);
    REQUIRE(field_rest_round(bin, 0xa5, &second) == 0);
    REQUIRE((uintptr_t)second == (uintptr_t)first + stride);
    REQUIRE(field_rest_filled(first, size, 0x5a) == 0);
    REQUIRE(field_rest_round(bin, 0x3c, &third) == 0);
    REQUIRE((uintptr_t)third == (uintptr_t)second + stride);
    REQUIRE(field_rest_filled(first, size, 0x5a) == 0);
    REQUIRE(field_rest_filled(second, size, 0xa5) == 0);
    REQUIRE(field_rest_filled(third, size, 0x3c) == 0);
    foundation_runtime_memory_give(third, bin);
    foundation_runtime_memory_give(second, bin);
    foundation_runtime_memory_give(first, bin);
    return 0;
}
#endif

int main(int argc, char **argv) {
#if defined(FDN_TEST_FIELD_REST)
    REQUIRE(field_rests() == 0);
#endif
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
    REQUIRE(huge_blocks() == 0);
    REQUIRE(crash_report() == 0);
#endif
#if !defined(_WIN32)
    REQUIRE(cross_threads() == 0);
#endif
    REQUIRE(fdn_live_allocations() == live);
    return 0;
}
