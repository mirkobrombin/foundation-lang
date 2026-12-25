#define _GNU_SOURCE
#include "foundation/runtime_core.h"

#ifdef __linux__
#include <malloc.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>

#ifndef MADV_POPULATE_WRITE
#define MADV_POPULATE_WRITE 23
#endif
#endif

/* Gives the heap a size that the caller is about to use. The system hands out all pages in one
   step, which costs less than half of a fault for each. Without the C library or the system call
   for it, the heap grows as always. */
void foundation_process_reserve_heap(uint64_t size) {
#if defined(__linux__) && defined(__GLIBC__)
    static bool reserved = false;
    const uintptr_t page = (uintptr_t)sysconf(_SC_PAGESIZE);
    if (reserved || size > INT32_MAX) return;
    reserved = true;
    /* Setting one limit fixes the others, so set them all: large blocks come from the heap too,
       and it returns what is far more than a build needs. */
    mallopt(M_MMAP_THRESHOLD, 32 * 1024 * 1024);
    mallopt(M_TRIM_THRESHOLD, 256 * 1024 * 1024);
    mallopt(M_TOP_PAD, (int)size);
    /* No free block is as large, so this one lies where the heap ended. */
    void *block = malloc(256 * 1024);
    mallopt(M_TOP_PAD, 1024 * 1024);
    if (!block) return;
    const uintptr_t start = ((uintptr_t)block + page - 1) / page * page;
    const uintptr_t end = (uintptr_t)sbrk(0) / page * page;
    free(block);
    if (start < end && end - start < 2 * size + 1024 * 1024) {
        (void)madvise((void *)start, end - start, MADV_POPULATE_WRITE);
    }
#else
    (void)size;
#endif
}
