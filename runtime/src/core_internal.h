#ifndef FOUNDATION_CORE_INTERNAL_H
#define FOUNDATION_CORE_INTERNAL_H

#include <stddef.h>
#include <stdint.h>

#if defined(__linux__) && defined(__GLIBC__) && !defined(FOUNDATION_FREESTANDING)
#if __GLIBC_PREREQ(2, 34)
#include <stdbool.h>
#define FDN_BYTE_THREAD_CACHE 1
typedef enum fdn_byte_cache_class {
    FDN_BYTE_CACHE_8,
    FDN_BYTE_CACHE_64,
    FDN_BYTE_CACHE_256,
    FDN_BYTE_CACHE_1024,
    FDN_BYTE_CACHE_COUNT,
} fdn_byte_cache_class;

bool fdn_try_exchange_cached_bytes_8(void *previous, const uint8_t *source,
                                     size_t header_size, void **result);
bool fdn_try_exchange_cached_bytes_64(void *previous, const uint8_t *source,
                                      size_t header_size, void **result);
int32_t fdn_try_alloc_cached_bytes(size_t size, fdn_byte_cache_class bin, void **result);
void fdn_dealloc_cached_bytes(void *value, fdn_byte_cache_class bin);
#endif
#endif

#if defined(_WIN32) && !defined(FOUNDATION_FREESTANDING)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
typedef volatile LONG64 fdn_handle_count;
#elif defined(FOUNDATION_FREESTANDING)
#include <stdatomic.h>
/* Pointer width keeps the counters lock-free on 32-bit triples. */
typedef atomic_size_t fdn_handle_count;
#define FDN_HANDLE_COUNT_MAX SIZE_MAX
#else
#include <stdatomic.h>
typedef atomic_uint_fast64_t fdn_handle_count;
#define FDN_HANDLE_COUNT_MAX UINT64_MAX
#endif

enum {
    FDN_ALLOCATION_OK = 0,
    FDN_ALLOCATION_FAILED = 3,
    FDN_ALLOCATION_OVERFLOW = 4,
};

int32_t fdn_try_alloc(size_t size, void **result);
_Noreturn void fdn_panic_allocation(int32_t status);

/* Counts live runtime handles across every thread or context. Adding past the maximum and
   removing from zero panic. */
void fdn_handle_count_add(fdn_handle_count *count);
void fdn_handle_count_remove(fdn_handle_count *count);
uint64_t fdn_handle_count_read(fdn_handle_count *count);

char *foundation_runtime_string_builder_room(uint64_t handle, size_t size);
void foundation_runtime_string_builder_take(uint64_t handle, size_t size);

/* Call generated code from the runtime. A trace goes on behind it with the code that called the
   runtime. */
#if defined(FDN_FRAME_OUTSIDE)
#define FDN_ENTER_GENERATED(call)                      \
    do {                                               \
        fdn_frame entered_;                            \
        fdn_frame_enter_generated(&entered_);          \
        call;                                          \
        fdn_frame_leave_generated(&entered_);          \
    } while (0)
#else
#define FDN_ENTER_GENERATED(call) \
    do {                          \
        call;                     \
    } while (0)
#endif

/* Watch the stack of a thread that the runtime started, in a program that asked for it. What enter
   returns belongs to leave. */
void *fdn_stack_thread_enter(void);
void fdn_stack_thread_leave(void *spare);

#endif
