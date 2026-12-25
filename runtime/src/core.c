#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#define FDN_RUNTIME_EXPORTS_ARITHMETIC
#define FDN_RUNTIME_EXPORTS_STRING_MOVE
#include "foundation/runtime_core.h"
#include "core_internal.h"

/* The native backend writes programs for Linux only. */
#if defined(__linux__) && !defined(FOUNDATION_FREESTANDING)
#define FDN_FRAME_RECORDS
#include <pthread.h>
#endif

#include <limits.h>

#if defined(FDN_BYTE_THREAD_CACHE)
#include <dlfcn.h>
#include <link.h>
#include <pthread.h>
#endif

/* Panic paths stay out of line and out of the hot layout of their callers, also after the runtime
   and the program are optimized as one module. */
#if defined(__GNUC__) || defined(__clang__)
#define FDN_PANIC_PATH __attribute__((cold, noinline))
#elif defined(_MSC_VER)
#define FDN_PANIC_PATH __declspec(noinline)
#else
#define FDN_PANIC_PATH
#endif
#define FDN_COLD_PATH FDN_PANIC_PATH
#if defined(__GNUC__) || defined(__clang__)
#define FDN_LIKELY(condition) __builtin_expect(!!(condition), 1)
#define FDN_ALWAYS_INLINE inline __attribute__((always_inline))
#else
#define FDN_LIKELY(condition) (condition)
#define FDN_ALWAYS_INLINE inline
#endif

#if defined(FOUNDATION_FREESTANDING)
#include "foundation/freestanding.h"
/* Triples without lock-free pointer-width atomics lower the counters to the __atomic_ support
   routines, which the freestanding archive contract permits. */
#if defined(__clang__)
#pragma clang diagnostic ignored "-Watomic-alignment"
#endif
#else
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__GLIBC__)
#if __GLIBC_PREREQ(2, 34)
#include <dlfcn.h>
#define FDN_HAVE_LIBC_THREAD_FLAG 1
#endif
#endif

#if defined(__SSE2__) || (defined(_M_X64) && !defined(_M_ARM64EC))
#include <emmintrin.h>
#endif
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__)) && !defined(_MSC_VER)
#include <cpuid.h>
#include <immintrin.h>
#include <stdatomic.h>
#define FDN_UTF8_AVX2 1
#endif

#if defined(__linux__) && defined(__clang__)
#if __has_feature(address_sanitizer)
#include <unistd.h>

/* The generator sandbox has no procfs. Clang reads its sanitizer environment and
   enumerates threads through procfs, so use the startup hook for this case. */
const char *__asan_default_options(void) {
    return access("/proc/self/task", R_OK) == 0 ? "" : "detect_leaks=0";
}
#endif
#endif
#endif

/* Hosted builds keep the frame chain in thread-local storage. Freestanding builds keep it in the
   first word of the context returned by fdn_hook_context, because bare-metal targets have no TLS
   runtime. */
#if !defined(FOUNDATION_FREESTANDING)
FDN_FRAME_SLOT_VISIBILITY FDN_FRAME_SLOT_STORAGE fdn_frame *fdn_frame_current_slot;
#endif

/* The counters are global rather than per context: an owned value may be released on another
   context than the one that allocated it. */
#if defined(_WIN32) && !defined(FOUNDATION_FREESTANDING)
static volatile LONG64 fdn_allocation_count;
static volatile LONG64 fdn_deallocation_count;
static volatile LONG64 fdn_live_allocation_count;
#else
static atomic_size_t fdn_allocation_count;
static atomic_size_t fdn_deallocation_count;
#endif
static fdn_handle_count fdn_live_string_builder_count;


void fdn_handle_count_add(fdn_handle_count *count) {
#if defined(_WIN32) && !defined(FOUNDATION_FREESTANDING)
    if (InterlockedIncrement64(count) <= 0) {
        fdn_panic_cstr("runtime handle count overflow");
    }
#else
    if (atomic_fetch_add_explicit(count, 1, memory_order_relaxed) == FDN_HANDLE_COUNT_MAX) {
        fdn_panic_cstr("runtime handle count overflow");
    }
#endif
}

void fdn_handle_count_remove(fdn_handle_count *count) {
#if defined(_WIN32) && !defined(FOUNDATION_FREESTANDING)
    if (InterlockedDecrement64(count) < 0) {
        fdn_panic_cstr("runtime handle count underflow");
    }
#else
    if (atomic_fetch_sub_explicit(count, 1, memory_order_relaxed) == 0) {
        fdn_panic_cstr("runtime handle count underflow");
    }
#endif
}

uint64_t fdn_handle_count_read(fdn_handle_count *count) {
#if defined(_WIN32) && !defined(FOUNDATION_FREESTANDING)
    return (uint64_t)InterlockedCompareExchange64(count, 0, 0);
#else
    return atomic_load_explicit(count, memory_order_relaxed);
#endif
}

#if !defined(FOUNDATION_FREESTANDING)
static const char *fdn_trace_value(const char *value) {
    return value != NULL ? value : "<unknown>";
}
#endif

static unsigned fdn_utf8_common_three(const unsigned char *value) {
    return (value[0] >= 0xe1) & (value[0] <= 0xec) &
           ((((value[1] ^ 0x80) | (value[2] ^ 0x80)) & 0xc0) == 0);
}

#if defined(FDN_UTF8_AVX2)
__attribute__((target("xsave")))
static bool fdn_utf8_avx_state(void) {
    return (_xgetbv(0) & 6) == 6;
}

static bool fdn_utf8_has_avx2(void) {
    static atomic_uint capability;
    unsigned selected = atomic_load_explicit(&capability, memory_order_relaxed);
    if (selected == 0) {
        unsigned eax, ebx, ecx, edx;
        const bool available = __get_cpuid(1, &eax, &ebx, &ecx, &edx) &&
                               (ecx & (bit_AVX | bit_OSXSAVE)) == (bit_AVX | bit_OSXSAVE) &&
                               __get_cpuid_count(7, 0, &eax, &ebx, &ecx, &edx) &&
                               (ebx & bit_AVX2) != 0 && fdn_utf8_avx_state();
        selected = available ? 2 : 1;
        atomic_store_explicit(&capability, selected, memory_order_relaxed);
    }
    return selected == 2;
}

__attribute__((target("avx2")))
static size_t fdn_ascii_prefix_avx2(const char *value, size_t length) {
    size_t offset = 0;
    while (length - offset >= 128) {
        const __m256i first = _mm256_loadu_si256((const __m256i_u *)(value + offset));
        const __m256i second = _mm256_loadu_si256((const __m256i_u *)(value + offset + 32));
        const __m256i third = _mm256_loadu_si256((const __m256i_u *)(value + offset + 64));
        const __m256i fourth = _mm256_loadu_si256((const __m256i_u *)(value + offset + 96));
        const __m256i combined = _mm256_or_si256(_mm256_or_si256(first, second),
                                                  _mm256_or_si256(third, fourth));
        if (_mm256_movemask_epi8(combined) != 0) {
            break;
        }
        offset += 128;
    }
    return offset;
}
#endif

#if defined(FDN_UTF8_AVX2)
__attribute__((noinline))
static bool fdn_utf8_valid_tail(const char *value, size_t length) {
#else
bool fdn_utf8_valid(const char *value, size_t length) {
#endif
    size_t offset = 0;
    while (offset < length) {
        const unsigned char first = (unsigned char)value[offset];
        if (first <= 0x7f) {
#if !defined(FOUNDATION_FREESTANDING)
#if defined(__SSE2__) || (defined(_M_X64) && !defined(_M_ARM64EC))
            while (length - offset >= 64) {
                __m128i first_block, second_block, third_block, fourth_block;
                memcpy(&first_block, value + offset, sizeof(first_block));
                memcpy(&second_block, value + offset + 16, sizeof(second_block));
                memcpy(&third_block, value + offset + 32, sizeof(third_block));
                memcpy(&fourth_block, value + offset + 48, sizeof(fourth_block));
                const __m128i combined = _mm_or_si128(_mm_or_si128(first_block, second_block),
                                                       _mm_or_si128(third_block, fourth_block));
                if (_mm_movemask_epi8(combined) != 0) {
                    break;
                }
                offset += 64;
            }
#else
            while (length - offset >= 4 * sizeof(uint64_t)) {
                uint64_t first_word, second_word, third_word, fourth_word;
                memcpy(&first_word, value + offset, sizeof(first_word));
                memcpy(&second_word, value + offset + sizeof(uint64_t), sizeof(second_word));
                memcpy(&third_word, value + offset + 2 * sizeof(uint64_t), sizeof(third_word));
                memcpy(&fourth_word, value + offset + 3 * sizeof(uint64_t), sizeof(fourth_word));
                if (((first_word | second_word | third_word | fourth_word) &
                     UINT64_C(0x8080808080808080)) != 0) {
                    break;
                }
                offset += 4 * sizeof(uint64_t);
            }
#endif
            while (length - offset >= sizeof(uint64_t)) {
                uint64_t word;
                memcpy(&word, value + offset, sizeof(word));
                if ((word & UINT64_C(0x8080808080808080)) != 0) {
                    break;
                }
                offset += sizeof(word);
            }
            if (offset == length) break;
            if ((unsigned char)value[offset] <= 0x7f) ++offset;
#else
            ++offset;
#endif
            continue;
        }
        if (first >= 0xc2 && first <= 0xdf) {
            if (offset + 1 >= length || (unsigned char)value[offset + 1] < 0x80 ||
                (unsigned char)value[offset + 1] > 0xbf) {
                return 0;
            }
            offset += 2;
            continue;
        }
        if (first >= 0xe0 && first <= 0xef) {
            const unsigned char *bytes = (const unsigned char *)value + offset;
            if (length - offset >= 12 &&
                (fdn_utf8_common_three(bytes) & fdn_utf8_common_three(bytes + 3) &
                 fdn_utf8_common_three(bytes + 6) & fdn_utf8_common_three(bytes + 9))) {
                offset += 12;
                continue;
            }
            if (length - offset >= 3 && fdn_utf8_common_three(bytes)) {
                offset += 3;
                continue;
            }
            unsigned char second;
            unsigned char third;
            if (offset + 2 >= length) {
                return 0;
            }
            second = (unsigned char)value[offset + 1];
            third = (unsigned char)value[offset + 2];
            if ((first == 0xe0 && (second < 0xa0 || second > 0xbf)) ||
                (first == 0xed && (second < 0x80 || second > 0x9f)) ||
                (first != 0xe0 && first != 0xed && (second < 0x80 || second > 0xbf)) ||
                third < 0x80 || third > 0xbf) {
                return 0;
            }
            offset += 3;
            continue;
        }
        if (first >= 0xf0 && first <= 0xf4) {
            unsigned char second;
            unsigned char third;
            unsigned char fourth;
            if (offset + 3 >= length) {
                return 0;
            }
            second = (unsigned char)value[offset + 1];
            third = (unsigned char)value[offset + 2];
            fourth = (unsigned char)value[offset + 3];
            if ((first == 0xf0 && (second < 0x90 || second > 0xbf)) ||
                (first == 0xf4 && (second < 0x80 || second > 0x8f)) ||
                (first != 0xf0 && first != 0xf4 && (second < 0x80 || second > 0xbf)) ||
                third < 0x80 || third > 0xbf || fourth < 0x80 || fourth > 0xbf) {
                return 0;
            }
            offset += 4;
            continue;
        }
        return 0;
    }
    return 1;
}

#if defined(FDN_UTF8_AVX2)
__attribute__((target("avx2"), always_inline))
static inline __m256i fdn_utf8_three_byte_mismatch(__m256i bytes, __m256i mask, __m256i tags) {
    const __m256i e0 = _mm256_set1_epi8((char)0xe0);
    const __m256i ed = _mm256_set1_epi8((char)0xed);
    const __m256i restricted = _mm256_or_si256(_mm256_cmpeq_epi8(bytes, e0),
                                               _mm256_cmpeq_epi8(bytes, ed));
    return _mm256_or_si256(_mm256_and_si256(_mm256_xor_si256(bytes, tags), mask), restricted);
}

__attribute__((target("avx2")))
static size_t fdn_utf8_three_byte_prefix(const char *value, size_t length) {
    /* The lead-byte lane moves twice before the pattern repeats after 96 bytes. */
    const __m256i masks[3] = {
        _mm256_setr_epi8(
            (char)0xf0, (char)0xc0, (char)0xc0, (char)0xf0, (char)0xc0, (char)0xc0, (char)0xf0, (char)0xc0,
            (char)0xc0, (char)0xf0, (char)0xc0, (char)0xc0, (char)0xf0, (char)0xc0, (char)0xc0, (char)0xf0,
            (char)0xc0, (char)0xc0, (char)0xf0, (char)0xc0, (char)0xc0, (char)0xf0, (char)0xc0, (char)0xc0,
            (char)0xf0, (char)0xc0, (char)0xc0, (char)0xf0, (char)0xc0, (char)0xc0, (char)0xf0, (char)0xc0),
        _mm256_setr_epi8(
            (char)0xc0, (char)0xf0, (char)0xc0, (char)0xc0, (char)0xf0, (char)0xc0, (char)0xc0, (char)0xf0,
            (char)0xc0, (char)0xc0, (char)0xf0, (char)0xc0, (char)0xc0, (char)0xf0, (char)0xc0, (char)0xc0,
            (char)0xf0, (char)0xc0, (char)0xc0, (char)0xf0, (char)0xc0, (char)0xc0, (char)0xf0, (char)0xc0,
            (char)0xc0, (char)0xf0, (char)0xc0, (char)0xc0, (char)0xf0, (char)0xc0, (char)0xc0, (char)0xf0),
        _mm256_setr_epi8(
            (char)0xc0, (char)0xc0, (char)0xf0, (char)0xc0, (char)0xc0, (char)0xf0, (char)0xc0, (char)0xc0,
            (char)0xf0, (char)0xc0, (char)0xc0, (char)0xf0, (char)0xc0, (char)0xc0, (char)0xf0, (char)0xc0,
            (char)0xc0, (char)0xf0, (char)0xc0, (char)0xc0, (char)0xf0, (char)0xc0, (char)0xc0, (char)0xf0,
            (char)0xc0, (char)0xc0, (char)0xf0, (char)0xc0, (char)0xc0, (char)0xf0, (char)0xc0, (char)0xc0)
    };
    const __m256i tags[3] = {
        _mm256_setr_epi8(
            (char)0xe0, (char)0x80, (char)0x80, (char)0xe0, (char)0x80, (char)0x80, (char)0xe0, (char)0x80,
            (char)0x80, (char)0xe0, (char)0x80, (char)0x80, (char)0xe0, (char)0x80, (char)0x80, (char)0xe0,
            (char)0x80, (char)0x80, (char)0xe0, (char)0x80, (char)0x80, (char)0xe0, (char)0x80, (char)0x80,
            (char)0xe0, (char)0x80, (char)0x80, (char)0xe0, (char)0x80, (char)0x80, (char)0xe0, (char)0x80),
        _mm256_setr_epi8(
            (char)0x80, (char)0xe0, (char)0x80, (char)0x80, (char)0xe0, (char)0x80, (char)0x80, (char)0xe0,
            (char)0x80, (char)0x80, (char)0xe0, (char)0x80, (char)0x80, (char)0xe0, (char)0x80, (char)0x80,
            (char)0xe0, (char)0x80, (char)0x80, (char)0xe0, (char)0x80, (char)0x80, (char)0xe0, (char)0x80,
            (char)0x80, (char)0xe0, (char)0x80, (char)0x80, (char)0xe0, (char)0x80, (char)0x80, (char)0xe0),
        _mm256_setr_epi8(
            (char)0x80, (char)0x80, (char)0xe0, (char)0x80, (char)0x80, (char)0xe0, (char)0x80, (char)0x80,
            (char)0xe0, (char)0x80, (char)0x80, (char)0xe0, (char)0x80, (char)0x80, (char)0xe0, (char)0x80,
            (char)0x80, (char)0xe0, (char)0x80, (char)0x80, (char)0xe0, (char)0x80, (char)0x80, (char)0xe0,
            (char)0x80, (char)0x80, (char)0xe0, (char)0x80, (char)0x80, (char)0xe0, (char)0x80, (char)0x80)
    };

    size_t offset = 0;
    while (length - offset >= 96) {
        const __m256i first = _mm256_loadu_si256((const __m256i_u *)(value + offset));
        const __m256i middle = _mm256_loadu_si256((const __m256i_u *)(value + offset + 32));
        const __m256i last = _mm256_loadu_si256((const __m256i_u *)(value + offset + 64));
        const __m256i a = fdn_utf8_three_byte_mismatch(first, masks[0], tags[0]);
        const __m256i b = fdn_utf8_three_byte_mismatch(middle, masks[1], tags[1]);
        const __m256i c = fdn_utf8_three_byte_mismatch(last, masks[2], tags[2]);
        const __m256i any = _mm256_or_si256(_mm256_or_si256(a, b), c);
        if (!_mm256_testz_si256(any, any)) break;
        offset += 96;
    }
    return offset;
}

bool fdn_utf8_valid(const char *value, size_t length) {
    if (length >= 128 && fdn_utf8_has_avx2()) {
        if ((unsigned char)value[0] < 0x80) {
            const size_t prefix = fdn_ascii_prefix_avx2(value, length);
            value += prefix;
            length -= prefix;
        }
        if (length >= 96 && ((unsigned char)value[0] & 0xf0) == 0xe0) {
            const size_t prefix = fdn_utf8_three_byte_prefix(value, length);
            value += prefix;
            length -= prefix;
        }
    }
    return fdn_utf8_valid_tail(value, length);
}
#endif

#if defined(FOUNDATION_FREESTANDING)
void fdn_context_init(fdn_context *context) {
    size_t index;
    for (index = 0; index < sizeof(context->fdn_reserved) / sizeof(context->fdn_reserved[0]);
         ++index) {
        context->fdn_reserved[index] = NULL;
    }
}
#endif

void fdn_frame_enter(fdn_frame *frame, const char *package_name, const char *function_name,
                     const char *source_file, uint32_t line, uint32_t column) {
#if defined(FOUNDATION_FREESTANDING)
    fdn_context *context = fdn_hook_context();
    frame->previous = (fdn_frame *)context->fdn_reserved[0];
#else
    frame->previous = fdn_frame_current_slot;
#endif
    frame->package_name = package_name;
    frame->function_name = function_name;
    frame->source_file = source_file;
    frame->line = line;
    frame->column = column;
    frame->native_boundary = 0;
#if defined(FOUNDATION_FREESTANDING)
    context->fdn_reserved[0] = frame;
#else
    fdn_frame_current_slot = frame;
#endif
}

fdn_frame **fdn_frame_open(fdn_frame *frame, const char *package_name, const char *function_name,
                           const char *source_file, uint32_t line, uint32_t column) {
    fdn_frame_enter(frame, package_name, function_name, source_file, line, column);
#if defined(FOUNDATION_FREESTANDING)
    return (fdn_frame **)&fdn_hook_context()->fdn_reserved[0];
#else
    return &fdn_frame_current_slot;
#endif
}

#if defined(FDN_FRAME_RECORDS)
/* Generated code can leave the place of a call to a table next to it. Such a frame has two as
   its native boundary, the start of the table as its package name and the distance to a place as
   its line. A place names its function and a function names the place that called it, both by
   their distance from the start of the table. The function of the frame has no caller. Texts are
   distances from the word that holds them. The table follows the code without padding, so
   nothing in it is aligned. */
#define FDN_FRAME_RECORDED 2

typedef struct fdn_frame_place {
    uint32_t function;
    uint32_t line;
    uint32_t column;
} fdn_frame_place;

typedef struct fdn_frame_function {
    int32_t package_name;
    int32_t function_name;
    int32_t source_file;
    uint32_t caller;
    uint32_t native_boundary;
} fdn_frame_function;

static const char *fdn_frame_text(const char *place) {
    int32_t distance;
    (void)memcpy(&distance, place, sizeof(distance));
    return place + sizeof(distance) + distance;
}

/* Read a place and its function, and return the function. */
static const char *fdn_frame_entry(const fdn_frame *frame, uint32_t distance,
                                   fdn_frame_place *place, fdn_frame_function *function) {
    const char *start = frame->package_name;
    (void)memcpy(place, start + distance, sizeof(*place));
    (void)memcpy(function, start + place->function, sizeof(*function));
    return start + place->function;
}

static uint32_t fdn_frame_count(const fdn_frame *frame) {
    fdn_frame_place place;
    fdn_frame_function function;
    uint32_t distance = frame->line;
    uint32_t count = 1;
    if (frame->native_boundary != FDN_FRAME_RECORDED) {
        return 1;
    }
    (void)fdn_frame_entry(frame, distance, &place, &function);
    while (function.caller != 0) {
        ++count;
        (void)fdn_frame_entry(frame, function.caller, &place, &function);
    }
    return count;
}

/* What a trace shows for one of the calls behind a frame, the innermost first. */
static fdn_frame fdn_frame_read(const fdn_frame *frame, uint32_t index) {
    fdn_frame shown = *frame;
    if (frame->native_boundary == FDN_FRAME_RECORDED) {
        fdn_frame_place place;
        fdn_frame_function function;
        const char *at = fdn_frame_entry(frame, frame->line, &place, &function);
        while (index > 0) {
            at = fdn_frame_entry(frame, function.caller, &place, &function);
            --index;
        }
        shown.package_name =
            function.native_boundary != 0
                ? NULL
                : fdn_frame_text(at + offsetof(fdn_frame_function, package_name));
        shown.function_name = fdn_frame_text(at + offsetof(fdn_frame_function, function_name));
        shown.source_file = fdn_frame_text(at + offsetof(fdn_frame_function, source_file));
        shown.line = place.line;
        shown.column = place.column;
        shown.native_boundary = (uint8_t)function.native_boundary;
    }
    return shown;
}

typedef struct fdn_frame_copies {
    fdn_frame *frames;
    size_t capacity;
} fdn_frame_copies;

static _Thread_local FDN_RUNTIME_TLS_MODEL fdn_frame_copies fdn_copied_frames;
static pthread_once_t fdn_copied_frames_once = PTHREAD_ONCE_INIT;
static pthread_key_t fdn_copied_frames_key;

static void fdn_copied_frames_destroy(void *value) {
    fdn_frame_copies *copies = value;
    free(copies->frames);
    copies->frames = NULL;
    copies->capacity = 0;
}

static void fdn_copied_frames_initialize(void) {
    if (pthread_key_create(&fdn_copied_frames_key, fdn_copied_frames_destroy) != 0) {
        fdn_panic_cstr("cannot create the key of the frame copies");
    }
}

/* A chain with one frame for every call, for native code that follows it. It lasts until the
   thread asks again. */
static fdn_frame *fdn_frame_copy(void) {
    fdn_frame_copies *copies = &fdn_copied_frames;
    const fdn_frame *frame;
    size_t count = 0;
    size_t at = 0;
    for (frame = fdn_frame_current_slot; frame != NULL; frame = frame->previous) {
        count += fdn_frame_count(frame);
    }
    if (count > copies->capacity) {
        fdn_frame *frames = realloc(copies->frames, count * sizeof(*frames));
        if (frames == NULL) {
            fdn_panic_cstr("out of memory");
        }
        copies->frames = frames;
        copies->capacity = count;
        (void)pthread_once(&fdn_copied_frames_once, fdn_copied_frames_initialize);
        (void)pthread_setspecific(fdn_copied_frames_key, copies);
    }
    for (frame = fdn_frame_current_slot; frame != NULL; frame = frame->previous) {
        uint32_t index;
        for (index = 0; index < fdn_frame_count(frame); ++index) {
            copies->frames[at] = fdn_frame_read(frame, index);
            copies->frames[at].previous = at + 1 < count ? &copies->frames[at + 1] : NULL;
            ++at;
        }
    }
    return copies->frames;
}
#elif !defined(FOUNDATION_FREESTANDING)
static uint32_t fdn_frame_count(const fdn_frame *frame) {
    (void)frame;
    return 1;
}

static fdn_frame fdn_frame_read(const fdn_frame *frame, uint32_t index) {
    (void)index;
    return *frame;
}
#endif

fdn_frame *fdn_frame_current(void) {
#if defined(FOUNDATION_FREESTANDING)
    return (fdn_frame *)fdn_hook_context()->fdn_reserved[0];
#else
#if defined(FDN_FRAME_RECORDS)
    const fdn_frame *frame;
    for (frame = fdn_frame_current_slot; frame != NULL; frame = frame->previous) {
        if (frame->native_boundary == FDN_FRAME_RECORDED) {
            return fdn_frame_copy();
        }
    }
#endif
    return fdn_frame_current_slot;
#endif
}

void fdn_frame_enter_native(fdn_frame *frame, const char *function_name, const char *source_file,
                            uint32_t line, uint32_t column) {
    fdn_frame_enter(frame, NULL, function_name, source_file, line, column);
    frame->native_boundary = 1;
}

#if !defined(__GNUC__) && !defined(__clang__)
void fdn_memory_copy(void *destination, const void *source, size_t length) {
    memcpy(destination, source, length);
}

void fdn_memory_set(void *destination, uint8_t value, size_t length) {
    memset(destination, value, length);
}
#endif

void fdn_frame_leave(fdn_frame *frame) {
#if defined(FOUNDATION_FREESTANDING)
    fdn_context *context = fdn_hook_context();
    if ((fdn_frame *)context->fdn_reserved[0] != frame) {
        fdn_panic_cstr("invalid frame chain");
    }
    context->fdn_reserved[0] = frame->previous;
#else
    if (fdn_frame_current_slot != frame) {
        fdn_panic_cstr("invalid frame chain");
    }
    fdn_frame_current_slot = frame->previous;
#endif
}

#if defined(FOUNDATION_FREESTANDING)
FDN_PANIC_PATH _Noreturn void fdn_panic(fdn_string message) {
    const fdn_frame *frame = (const fdn_frame *)fdn_hook_context()->fdn_reserved[0];
    fdn_panic_location location;
    const fdn_panic_location *innermost = NULL;
    if (message.data == NULL) {
        message = fdn_string_static("panic", 5);
    }
    if (frame != NULL) {
        location.package_name = frame->native_boundary != 0 ? NULL : frame->package_name;
        location.function_name = frame->function_name;
        location.source_file = frame->source_file;
        location.line = frame->line;
        location.column = frame->column;
        innermost = &location;
    }
    /* The hook contract forbids returning, but the declaration says so too, and a compiler would
       delete the trap after a direct call. The call goes through a pointer the compiler cannot
       prove noreturn, so a hook that returns reaches the trap instead of the panicked frames. */
    {
        void (*volatile hook)(fdn_string, const fdn_panic_location *) = fdn_hook_panic;
        hook(message, innermost);
    }
    __builtin_trap();
}
#else
FDN_PANIC_PATH _Noreturn void fdn_panic(fdn_string message) {
    const fdn_frame *frame;
    fputs("foundation panic: ", stderr);
    if (message.data == NULL) {
        fputs("panic", stderr);
    } else if (message.length != 0) {
        (void)fwrite(message.data, 1, message.length, stderr);
    }
    fputc('\n', stderr);
    for (frame = fdn_frame_current_slot; frame != NULL; frame = frame->previous) {
        uint32_t index;
        for (index = 0; index < fdn_frame_count(frame); ++index) {
            const fdn_frame shown = fdn_frame_read(frame, index);
            if (shown.native_boundary != 0) {
                fprintf(stderr, "  at [native] %s (%s:%u:%u)\n",
                        fdn_trace_value(shown.function_name), fdn_trace_value(shown.source_file),
                        (unsigned int)shown.line, (unsigned int)shown.column);
            } else {
                fprintf(stderr, "  at %s.%s (%s:%u:%u)\n", fdn_trace_value(shown.package_name),
                        fdn_trace_value(shown.function_name), fdn_trace_value(shown.source_file),
                        (unsigned int)shown.line, (unsigned int)shown.column);
            }
        }
    }
    fflush(stderr);
    _Exit(EXIT_FAILURE);
}
#endif

FDN_PANIC_PATH _Noreturn void fdn_panic_cstr(const char *message) {
    const char *value = message != NULL ? message : "panic";
#if defined(FOUNDATION_FREESTANDING)
    size_t length = 0;
    while (value[length] != '\0') {
        ++length;
    }
    fdn_panic(fdn_string_static(value, length));
#else
    fdn_panic(fdn_string_static(value, strlen(value)));
#endif
}

void fdn_string_drop(fdn_string *value) {
    if (value->owned != 0) {
        fdn_dealloc((void *)value->data);
    }
    value->data = NULL;
    value->length = 0;
    value->owned = 0;
}

fdn_string fdn_string_concat(fdn_string left, fdn_string right) {
    fdn_string result;
    char *data;
    if (SIZE_MAX - left.length < right.length) {
        fdn_panic_cstr("string length overflow");
    }
    result.length = left.length + right.length;
    if (result.length == 0) {
        return fdn_string_static("", 0);
    }
    data = fdn_alloc(result.length);
    if (left.length != 0) {
        (void)memcpy(data, left.data, left.length);
    }
    if (right.length != 0) {
        (void)memcpy(data + left.length, right.data, right.length);
    }
    result.data = data;
    result.owned = 1;
    return result;
}

int fdn_string_equal(fdn_string left, fdn_string right) {
    return left.length == right.length &&
           (left.length == 0 || memcmp(left.data, right.data, left.length) == 0);
}

void fdn_abi_string_concat(fdn_string *result, const fdn_string *left,
                           const fdn_string *right) {
    *result = fdn_string_concat(*left, *right);
}

int fdn_abi_string_equal(const fdn_string *left, const fdn_string *right) {
    return fdn_string_equal(*left, *right);
}

FDN_PANIC_PATH void fdn_abi_panic(const fdn_string *message) { fdn_panic(*message); }

size_t fdn_bounds_check(size_t index, size_t length) {
    if (index >= length) {
        fdn_panic_cstr("index out of bounds");
    }
    return index;
}

#if !defined(_WIN32) || defined(FOUNDATION_FREESTANDING)
#if defined(FDN_HAVE_LIBC_THREAD_FLAG)
static const char fdn_libc_thread_flag_fallback;
static _Atomic(const char *) fdn_libc_thread_flag = &fdn_libc_thread_flag_fallback;

/* Older glibc versions leave the counter updates on the atomic path. */
__attribute__((constructor))
static void fdn_resolve_libc_thread_flag(void) {
    const char *flag = dlsym(RTLD_DEFAULT, "__libc_single_threaded");
    if (flag != NULL) {
        atomic_store_explicit(&fdn_libc_thread_flag, flag, memory_order_relaxed);
    }
}
#endif

static inline size_t fdn_increment_allocation_counter(atomic_size_t *counter, memory_order order) {
#if defined(FDN_HAVE_LIBC_THREAD_FLAG)
    const char *flag = atomic_load_explicit(&fdn_libc_thread_flag, memory_order_relaxed);
    if (FDN_LIKELY(*flag != 0)) {
        const size_t previous = atomic_load_explicit(counter, memory_order_relaxed);
        atomic_store_explicit(counter, previous + 1, memory_order_relaxed);
        return previous;
    }
#endif
    return atomic_fetch_add_explicit(counter, 1, order);
}
#endif

static bool fdn_record_allocation(void) {
#if defined(_WIN32) && !defined(FOUNDATION_FREESTANDING)
    return (uint64_t)InterlockedIncrement64(&fdn_allocation_count) <= (uint64_t)SIZE_MAX &&
           (uint64_t)InterlockedIncrement64(&fdn_live_allocation_count) <= (uint64_t)SIZE_MAX;
#else
    return fdn_increment_allocation_counter(&fdn_allocation_count, memory_order_relaxed) != SIZE_MAX;
#endif
}

static bool fdn_record_deallocation(void) {
#if defined(_WIN32) && !defined(FOUNDATION_FREESTANDING)
    return (uint64_t)InterlockedIncrement64(&fdn_deallocation_count) <= (uint64_t)SIZE_MAX &&
           InterlockedDecrement64(&fdn_live_allocation_count) >= 0;
#else
    /* Each release publishes its allocation to subsequent deallocations. */
    const size_t released =
        fdn_increment_allocation_counter(&fdn_deallocation_count, memory_order_acq_rel);
    return released < atomic_load_explicit(&fdn_allocation_count, memory_order_relaxed);
#endif
}

int32_t fdn_try_alloc(size_t size, void **result) {
#if defined(FOUNDATION_FREESTANDING)
    void *value = fdn_hook_alloc(size == 0 ? 1 : size);
#else
    void *value = malloc(size == 0 ? 1 : size);
#endif
    if (value == NULL) return FDN_ALLOCATION_FAILED;
    if (!fdn_record_allocation()) return FDN_ALLOCATION_OVERFLOW;
    *result = value;
    return FDN_ALLOCATION_OK;
}

FDN_PANIC_PATH _Noreturn void fdn_panic_allocation(int32_t status) {
    if (status == FDN_ALLOCATION_FAILED) {
        fdn_panic_cstr("allocation failed");
    }
    fdn_panic_cstr("allocation counter overflow");
}

void *fdn_alloc(size_t size) {
    void *value;
    const int32_t status = fdn_try_alloc(size, &value);
    if (status != FDN_ALLOCATION_OK) {
        fdn_panic_allocation(status);
    }
    return value;
}

#if !defined(FOUNDATION_FREESTANDING)
fdn_string *fdn_program_arguments(int32_t argc, char **argv, size_t *count) {
    *count = argc > 1 ? (size_t)(argc - 1) : 0;
    if (*count == 0) {
        return NULL;
    }
    if (*count > SIZE_MAX / sizeof(fdn_string)) {
        fdn_panic_cstr("command-line argument count overflow");
    }
    fdn_string *values = fdn_alloc(*count * sizeof(*values));
    for (size_t index = 0; index < *count; ++index) {
        const char *argument = argv[index + 1];
        values[index] = fdn_string_static(argument, strlen(argument));
    }
    return values;
}
#endif

void fdn_dealloc(void *value) {
    if (value != NULL) {
        if (!fdn_record_deallocation()) {
            fdn_panic_cstr("allocation counter underflow");
        }
#if defined(FOUNDATION_FREESTANDING)
        fdn_hook_free(value);
#endif
    }
#if !defined(FOUNDATION_FREESTANDING)
    free(value);
#endif
}

/* What malloc promises on every supported target. */
#define FDN_BLOCK_ALIGNMENT (2 * sizeof(void *))

/* A stricter block starts later and keeps the address of its allocation right before the value.
   The gap is at least as wide as an address. */
void *fdn_alloc_aligned(size_t size, size_t alignment) {
    if (alignment <= FDN_BLOCK_ALIGNMENT) return fdn_alloc(size);
    if (size > SIZE_MAX - alignment) fdn_panic_cstr("allocation size overflow");
    char *block = fdn_alloc(size + alignment);
    char *value = block + (alignment - (uintptr_t)block % alignment);
    (void)memcpy(value - sizeof(block), &block, sizeof(block));
    return value;
}

void fdn_dealloc_aligned(void *value, size_t alignment) {
    if (value != NULL && alignment > FDN_BLOCK_ALIGNMENT) {
        (void)memcpy(&value, (char *)value - sizeof(value), sizeof(value));
    }
    fdn_dealloc(value);
}

fdn_callback_box *fdn_callback_box_new(void *environment, void (*invoke)(void),
                                        void (*drop)(void *)) {
    fdn_callback_box *box = fdn_alloc(sizeof(*box));
    *box = (fdn_callback_box){environment, invoke, drop};
    return box;
}

void foundation_runtime_callback_box_destroy(void *data) {
    fdn_callback_box *box = data;
    if (box == NULL) return;
    if (box->drop != NULL) box->drop(box->environment);
    fdn_dealloc(box);
}

typedef struct fdn_shared {
    fdn_handle_count references;
    void *environment;
    fdn_shared_call invoke;
    void (*drop)(void *);
} fdn_shared;

#if UINTPTR_MAX == UINT64_MAX
/* The LLVM backend reads these two fields in place. */
_Static_assert(offsetof(fdn_shared, environment) == 8, "shared environment offset");
_Static_assert(offsetof(fdn_shared, invoke) == 16, "shared function offset");
#endif

uintptr_t fdn_shared_open(void *environment, fdn_shared_call invoke, void (*drop)(void *)) {
    fdn_shared *shared = fdn_alloc(sizeof(*shared));
#if defined(_WIN32) && !defined(FOUNDATION_FREESTANDING)
    shared->references = 1;
#else
    atomic_init(&shared->references, 1);
#endif
    shared->environment = environment;
    shared->invoke = invoke;
    shared->drop = drop;
    return (uintptr_t)shared;
}

void *fdn_shared_environment(uintptr_t handle) {
    const fdn_shared *shared = (const fdn_shared *)handle;
    return shared->environment;
}

fdn_shared_call fdn_shared_invoke(uintptr_t handle) {
    const fdn_shared *shared = (const fdn_shared *)handle;
    return shared->invoke;
}

uintptr_t foundation_runtime_shared_retain(uintptr_t handle) {
    fdn_shared *shared = (fdn_shared *)handle;
    fdn_handle_count_add(&shared->references);
    return handle;
}

void foundation_runtime_shared_release(uintptr_t handle) {
    if (handle == 0) return;
    fdn_shared *shared = (fdn_shared *)handle;
#if defined(_WIN32) && !defined(FOUNDATION_FREESTANDING)
    if (InterlockedDecrement64(&shared->references) != 0) return;
#else
    if (atomic_fetch_sub_explicit(&shared->references, 1, memory_order_acq_rel) != 1) return;
#endif
    if (shared->drop != NULL) shared->drop(shared->environment);
    fdn_dealloc(shared);
}

#if defined(FDN_BYTE_THREAD_CACHE)
typedef struct fdn_byte_cache {
    void *slots[FDN_BYTE_CACHE_COUNT];
    bool registered;
} fdn_byte_cache;

static _Thread_local FDN_RUNTIME_TLS_MODEL fdn_byte_cache fdn_cached_bytes;
static pthread_once_t fdn_byte_cache_once = PTHREAD_ONCE_INIT;
static pthread_key_t fdn_byte_cache_key;
static bool fdn_byte_cache_available;

static void fdn_byte_cache_destroy(void *context) {
    fdn_byte_cache *cache = context;
    void *pending[FDN_BYTE_CACHE_COUNT];
    memcpy(pending, cache->slots, sizeof(pending));
    *cache = (fdn_byte_cache){0};
    for (unsigned index = 0; index < FDN_BYTE_CACHE_COUNT; ++index) free(pending[index]);
}

/* Whether the loader keeps the object of this map until the process ends. */
static bool fdn_runtime_stays_loaded(const struct link_map *map) {
    for (const ElfW(Dyn) *entry = map->l_ld; entry->d_tag != DT_NULL; ++entry) {
        if (entry->d_tag == DT_FLAGS_1) return (entry->d_un.d_val & DF_1_NODELETE) != 0;
    }
    return false;
}

/* A destructor registered by an unloadable shared object could outlive its code. */
static bool fdn_runtime_is_permanent(const void *symbol) {
    void *process = dlopen(NULL, RTLD_LAZY);
    if (process == NULL) return false;
    struct link_map *process_map = NULL;
    void *runtime_map = NULL;
    Dl_info info;
    const bool permanent = dlinfo(process, RTLD_DI_LINKMAP, &process_map) == 0 &&
        dladdr1(symbol, &info, &runtime_map, RTLD_DL_LINKMAP) != 0 &&
        (process_map == runtime_map || fdn_runtime_stays_loaded(runtime_map));
    dlclose(process);
    return permanent;
}

static void fdn_byte_cache_init(void) {
    fdn_byte_cache_available = fdn_runtime_is_permanent(&fdn_byte_cache_key) &&
        pthread_key_create(&fdn_byte_cache_key, fdn_byte_cache_destroy) == 0;
}

#if defined(__clang__)
__attribute__((cold, noinline))
#endif
static bool fdn_byte_cache_register(void) {
    if (fdn_cached_bytes.registered) return true;
    if (pthread_once(&fdn_byte_cache_once, fdn_byte_cache_init) != 0 ||
        !fdn_byte_cache_available ||
        pthread_setspecific(fdn_byte_cache_key, &fdn_cached_bytes) != 0) {
        return false;
    }
    fdn_cached_bytes.registered = true;
    return true;
}

static inline bool fdn_try_exchange_cached_bytes(void *previous, const uint8_t *source,
                                                 size_t header_size, void **result,
                                                 fdn_byte_cache_class bin, size_t length) {
    void **slot = &fdn_cached_bytes.slots[bin];
    void *replacement = *slot;
    if (replacement == NULL) return false;
    if (!fdn_record_allocation()) fdn_panic_allocation(FDN_ALLOCATION_OVERFLOW);

    memcpy((uint8_t *)replacement + header_size, source, length);
    memset(previous, 0, header_size + length);
    __asm__ __volatile__("" : : "r"(previous) : "memory");
    if (!fdn_record_deallocation()) fdn_panic_cstr("allocation counter underflow");
    *slot = previous;
    *result = replacement;
    return true;
}

bool fdn_try_exchange_cached_bytes_8(void *previous, const uint8_t *source,
                                     size_t header_size, void **result) {
    return fdn_try_exchange_cached_bytes(previous, source, header_size, result, FDN_BYTE_CACHE_8, 8);
}

bool fdn_try_exchange_cached_bytes_64(void *previous, const uint8_t *source,
                                      size_t header_size, void **result) {
    return fdn_try_exchange_cached_bytes(previous, source, header_size, result, FDN_BYTE_CACHE_64, 64);
}

int32_t fdn_try_alloc_cached_bytes(size_t size, fdn_byte_cache_class bin, void **result) {
    void **slot = &fdn_cached_bytes.slots[bin];
    void *value = *slot;
    if (value == NULL) return fdn_try_alloc(size, result);
    *slot = NULL;
    if (!fdn_record_allocation()) return FDN_ALLOCATION_OVERFLOW;
    *result = value;
    return FDN_ALLOCATION_OK;
}

#if defined(__clang__)
__attribute__((always_inline))
#endif
void fdn_dealloc_cached_bytes(void *value, fdn_byte_cache_class bin) {
    void **slot = &fdn_cached_bytes.slots[bin];
    if (*slot != NULL || (!fdn_cached_bytes.registered && !fdn_byte_cache_register())) {
        fdn_dealloc(value);
        return;
    }
    if (!fdn_record_deallocation()) {
        fdn_panic_cstr("allocation counter underflow");
    }
    *slot = value;
}
#endif

#if defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
#define FDN_MEMORY_SANITIZED 1
#endif
#endif
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
#define FDN_MEMORY_SANITIZED 1
#endif
#if defined(FDN_BYTE_THREAD_CACHE) && !defined(FDN_MEMORY_SANITIZED)
#define FDN_MEMORY_THREAD_CACHE 1
#endif

enum {
    FDN_MEMORY_STEP = 16,
    FDN_MEMORY_CLASSES = 64,
    FDN_MEMORY_LARGEST = FDN_MEMORY_STEP * FDN_MEMORY_CLASSES,
    FDN_MEMORY_DEPTH = 16,
};

static inline size_t fdn_memory_class(size_t size) {
    return (size - (size != 0)) / FDN_MEMORY_STEP;
}

#if defined(FDN_MEMORY_THREAD_CACHE)
typedef struct fdn_memory_block {
    struct fdn_memory_block *next;
    const void *owner;
} fdn_memory_block;

typedef struct fdn_memory_bin {
    fdn_memory_block *head;
    size_t count;
} fdn_memory_bin;

typedef struct fdn_memory_cache {
    fdn_memory_bin bins[FDN_MEMORY_CLASSES];
    bool registered;
} fdn_memory_cache;

/* Every cached block came from malloc, so another runtime or thread may free it. */
static _Thread_local FDN_RUNTIME_TLS_MODEL fdn_memory_cache fdn_cached_memory;
static pthread_once_t fdn_memory_cache_once = PTHREAD_ONCE_INIT;
static pthread_key_t fdn_memory_cache_key;
static bool fdn_memory_cache_available;

static void fdn_memory_cache_destroy(void *context) {
    fdn_memory_cache *cache = context;
    cache->registered = false;
    for (size_t index = 0; index < FDN_MEMORY_CLASSES; ++index) {
        fdn_memory_block *block = cache->bins[index].head;
        cache->bins[index] = (fdn_memory_bin){0};
        while (block != NULL) {
            fdn_memory_block *next = block->next;
            block->owner = NULL;
            free(block);
            block = next;
        }
    }
}

static void fdn_memory_cache_init(void) {
    fdn_memory_cache_available = fdn_runtime_is_permanent(&fdn_memory_cache_key) &&
        pthread_key_create(&fdn_memory_cache_key, fdn_memory_cache_destroy) == 0;
}

FDN_COLD_PATH static bool fdn_memory_cache_register(void) {
    if (pthread_once(&fdn_memory_cache_once, fdn_memory_cache_init) != 0 ||
        !fdn_memory_cache_available ||
        pthread_setspecific(fdn_memory_cache_key, &fdn_cached_memory) != 0) {
        return false;
    }
    fdn_cached_memory.registered = true;
    return true;
}

static inline void fdn_memory_cache_block(fdn_memory_bin *bin, fdn_memory_block *block) {
    block->next = bin->head;
    block->owner = &fdn_cached_memory;
    bin->head = block;
    bin->count += 1;
}

FDN_COLD_PATH static bool fdn_memory_cached(const fdn_memory_bin *bin, const void *value) {
    for (const fdn_memory_block *block = bin->head; block != NULL; block = block->next) {
        if (block == value) return true;
    }
    return false;
}
#endif

FDN_COLD_PATH static void *fdn_memory_allocate_slow(size_t size) {
    void *value;
    if (size <= FDN_MEMORY_LARGEST) size = (fdn_memory_class(size) + 1) * FDN_MEMORY_STEP;
    return fdn_try_alloc(size, &value) == FDN_ALLOCATION_OK ? value : NULL;
}

static FDN_ALWAYS_INLINE void *fdn_memory_allocate(size_t size) {
#if defined(FDN_MEMORY_THREAD_CACHE)
    if (size <= FDN_MEMORY_LARGEST) {
        fdn_memory_bin *bin = &fdn_cached_memory.bins[fdn_memory_class(size)];
        fdn_memory_block *block = bin->head;
        if (block != NULL && fdn_record_allocation()) {
            bin->head = block->next;
            bin->count -= 1;
            block->owner = NULL;
            return block;
        }
    }
#endif
    return fdn_memory_allocate_slow(size);
}

void *foundation_runtime_memory_allocate(size_t size) {
    return fdn_memory_allocate(size);
}

/* Double releases, full bins, large blocks and the first release of a thread. */
FDN_COLD_PATH static void fdn_memory_release_slow(void *value, size_t size) {
#if defined(FDN_MEMORY_THREAD_CACHE)
    if (size <= FDN_MEMORY_LARGEST) {
        fdn_memory_bin *bin = &fdn_cached_memory.bins[fdn_memory_class(size)];
        fdn_memory_block *block = value;
        if (block->owner == &fdn_cached_memory && fdn_memory_cached(bin, value)) {
            fdn_panic_cstr("memory released twice");
        }
        if (bin->count < FDN_MEMORY_DEPTH &&
            (fdn_cached_memory.registered || fdn_memory_cache_register())) {
            if (!fdn_record_deallocation()) fdn_panic_cstr("allocation counter underflow");
            fdn_memory_cache_block(bin, block);
            return;
        }
    }
#else
    (void)size;
#endif
    fdn_dealloc(value);
}

static FDN_ALWAYS_INLINE void fdn_memory_release(void *value, size_t size) {
    if (value == NULL) return;
#if defined(FDN_MEMORY_THREAD_CACHE)
    if (FDN_LIKELY(size <= FDN_MEMORY_LARGEST)) {
        fdn_memory_bin *bin = &fdn_cached_memory.bins[fdn_memory_class(size)];
        fdn_memory_block *block = value;
        if (FDN_LIKELY(block->owner != &fdn_cached_memory && bin->count < FDN_MEMORY_DEPTH &&
                       fdn_cached_memory.registered)) {
            if (!fdn_record_deallocation()) fdn_panic_cstr("allocation counter underflow");
            fdn_memory_cache_block(bin, block);
            return;
        }
    }
#endif
    fdn_memory_release_slow(value, size);
}

void foundation_runtime_memory_release(void *value, size_t size) {
    fdn_memory_release(value, size);
}

#if defined(FDN_MEMORY_THREAD_CACHE)
/* Trade a small block for a cached one. Like realloc, this neither adds nor
 * removes an allocation, so the counters stay as they are. */
static FDN_ALWAYS_INLINE void *fdn_memory_exchange(void *value, size_t previous, size_t size) {
    fdn_memory_bin *source = &fdn_cached_memory.bins[fdn_memory_class(size)];
    fdn_memory_bin *target = &fdn_cached_memory.bins[fdn_memory_class(previous)];
    fdn_memory_block *replacement = source->head;
    fdn_memory_block *block = value;
    if (replacement == NULL || block->owner == &fdn_cached_memory ||
        target->count >= FDN_MEMORY_DEPTH || !fdn_cached_memory.registered) {
        return NULL;
    }
    source->head = replacement->next;
    source->count -= 1;
    replacement->owner = NULL;
    size_t length = previous < size ? previous : size;
    /* A known upper bound makes GCC copy with REP MOVS, which starts slowly. */
    __asm__("" : "+r"(length));
    memcpy(replacement, value, length);
    fdn_memory_cache_block(target, block);
    return replacement;
}
#endif

void *foundation_runtime_memory_resize(void *value, size_t previous, size_t size) {
    if (value == NULL) return foundation_runtime_memory_allocate(size);
    if (previous <= FDN_MEMORY_LARGEST && size <= FDN_MEMORY_LARGEST &&
        fdn_memory_class(previous) == fdn_memory_class(size)) {
        return value;
    }
#if !defined(FOUNDATION_FREESTANDING)
    if (previous > FDN_MEMORY_LARGEST && size > FDN_MEMORY_LARGEST) return realloc(value, size);
#endif
#if defined(FDN_MEMORY_THREAD_CACHE)
    if (FDN_LIKELY(previous <= FDN_MEMORY_LARGEST && size <= FDN_MEMORY_LARGEST)) {
        void *exchanged = fdn_memory_exchange(value, previous, size);
        if (FDN_LIKELY(exchanged != NULL)) return exchanged;
    }
#endif
    void *replacement = fdn_memory_allocate(size);
    if (replacement == NULL) return NULL;
    memcpy(replacement, value, previous < size ? previous : size);
    fdn_memory_release(value, previous);
    return replacement;
}

size_t fdn_total_allocations(void) {
#if defined(_WIN32) && !defined(FOUNDATION_FREESTANDING)
    return (size_t)InterlockedCompareExchange64(&fdn_allocation_count, 0, 0);
#else
    return atomic_load_explicit(&fdn_allocation_count, memory_order_relaxed);
#endif
}

size_t fdn_total_deallocations(void) {
#if defined(_WIN32) && !defined(FOUNDATION_FREESTANDING)
    return (size_t)InterlockedCompareExchange64(&fdn_deallocation_count, 0, 0);
#else
    return atomic_load_explicit(&fdn_deallocation_count, memory_order_relaxed);
#endif
}

size_t fdn_live_allocations(void) {
#if defined(_WIN32) && !defined(FOUNDATION_FREESTANDING)
    return (size_t)InterlockedCompareExchange64(&fdn_live_allocation_count, 0, 0);
#else
    size_t released;
    size_t allocated;
    /* Read the allocation total while the deallocation total is stable. */
    do {
        released = atomic_load_explicit(&fdn_deallocation_count, memory_order_acquire);
        allocated = atomic_load_explicit(&fdn_allocation_count, memory_order_relaxed);
        atomic_thread_fence(memory_order_acquire);
    } while (released != atomic_load_explicit(&fdn_deallocation_count, memory_order_relaxed));
    return allocated - released;
#endif
}

FDN_PANIC_PATH _Noreturn void fdn_invalid_enum_tag(void) {
    fdn_panic_cstr("invalid enum tag");
}


fdn_string foundation_runtime_string_copy(const fdn_string *value) {
    fdn_string result;
    char *data;
    if (value == NULL || (value->data == NULL && value->length != 0)) {
        fdn_panic_cstr("invalid String value");
    }
    if (value->length == 0) {
        return fdn_string_static("", 0);
    }
    data = fdn_alloc(value->length);
    (void)memcpy(data, value->data, value->length);
    result.data = data;
    result.length = value->length;
    result.owned = 1;
    return result;
}

uint64_t foundation_runtime_string_byte_length(const fdn_string *value) {
    if (value == NULL) {
        fdn_panic_cstr("invalid String value");
    }
    return (uint64_t)value->length;
}

/* A freestanding target has to provide only the functions that compilers call on their own. */
static const char *fdn_find_byte(const char *data, char byte, size_t length) {
#if defined(FOUNDATION_FREESTANDING)
    for (size_t index = 0; index < length; ++index) {
        if (data[index] == byte) return data + index;
    }
    return NULL;
#else
    return memchr(data, byte, length);
#endif
}

bool foundation_runtime_string_contains(const fdn_string *value, const fdn_string *part) {
    size_t limit;
    size_t offset;
    if (value == NULL || part == NULL) {
        fdn_panic_cstr("invalid String value");
    }
    if (part->length == 0) {
        return true;
    }
    if (part->length > value->length) {
        return false;
    }
    limit = value->length - part->length + 1;
    offset = 0;
    while (offset < limit) {
        const char *found = fdn_find_byte(value->data + offset, part->data[0], limit - offset);
        if (found == NULL) {
            return false;
        }
        if (memcmp(found, part->data, part->length) == 0) {
            return true;
        }
        offset = (size_t)(found - value->data) + 1;
    }
    return false;
}

bool foundation_runtime_string_starts_with(const fdn_string *value, const fdn_string *prefix) {
    if (value == NULL || prefix == NULL) {
        fdn_panic_cstr("invalid String value");
    }
    return prefix->length <= value->length &&
           (prefix->length == 0 || memcmp(value->data, prefix->data, prefix->length) == 0);
}

bool foundation_runtime_string_ends_with(const fdn_string *value, const fdn_string *suffix) {
    if (value == NULL || suffix == NULL) {
        fdn_panic_cstr("invalid String value");
    }
    return suffix->length <= value->length &&
           (suffix->length == 0 ||
            memcmp(value->data + value->length - suffix->length, suffix->data,
                   suffix->length) == 0);
}

bool foundation_runtime_string_matches_at(const fdn_string *value, uint64_t offset,
                                          const fdn_string *part) {
    if (value == NULL || part == NULL) {
        fdn_panic_cstr("invalid String value");
    }
    if (offset > value->length || part->length > value->length - (size_t)offset) {
        return false;
    }
    return part->length == 0 || memcmp(value->data + (size_t)offset, part->data, part->length) == 0;
}

uint64_t foundation_runtime_string_next_json_byte(const fdn_string *value, uint64_t *offset) {
    if (value == NULL || offset == NULL) {
        fdn_panic_cstr("invalid String byte argument");
    }
    uint64_t index = *offset;
    while (index < value->length) {
        const unsigned char byte = (unsigned char)value->data[(size_t)index];
        if (byte != ' ' && byte != '\t' && byte != '\n' && byte != '\r') {
            *offset = index;
            return byte;
        }
        ++index;
    }
    *offset = index;
    return UINT64_C(256);
}

uint64_t foundation_runtime_string_next_json_string_byte(const fdn_string *value,
                                                          uint64_t *offset) {
    if (value == NULL || offset == NULL) {
        fdn_panic_cstr("invalid JSON scan argument");
    }
    if (*offset >= (uint64_t)value->length) {
        return 0;
    }
    size_t index = (size_t)*offset;
#if !defined(FOUNDATION_FREESTANDING) && defined(__SSE2__) && \
    (defined(__GNUC__) || defined(__clang__))
    const __m128i quote = _mm_set1_epi8('"');
    const __m128i slash = _mm_set1_epi8('\\');
    const __m128i last_control = _mm_set1_epi8(31);
    while (value->length - index >= 16) {
        __m128i bytes;
        memcpy(&bytes, value->data + index, sizeof(bytes));
        const __m128i controls = _mm_cmpeq_epi8(_mm_min_epu8(bytes, last_control), bytes);
        const __m128i delimiters = _mm_or_si128(_mm_cmpeq_epi8(bytes, quote),
                                                 _mm_cmpeq_epi8(bytes, slash));
        const unsigned mask = (unsigned)_mm_movemask_epi8(_mm_or_si128(controls, delimiters));
        if (mask != 0) {
            index += (unsigned)__builtin_ctz(mask);
            *offset = (uint64_t)index;
            return (unsigned char)value->data[index];
        }
        index += 16;
    }
#endif
    while (index < value->length) {
        const unsigned char byte = (unsigned char)value->data[index];
        if (byte == '"' || byte == '\\' || byte < 32) {
            *offset = (uint64_t)index;
            return byte;
        }
        ++index;
    }
    *offset = (uint64_t)index;
    return 0;
}

bool foundation_runtime_json_literal_block(const fdn_string *value, uint64_t *offset,
                                          uint16_t *tags) {
    if (value == NULL || offset == NULL || tags == NULL) {
        fdn_panic_cstr("invalid JSON scan argument");
    }
    uint64_t index = *offset;
    unsigned packed = 0;
    for (unsigned slot = 0; slot < 8; ++slot) {
        if (index >= value->length || value->length - (size_t)index < 4) {
            return false;
        }
        const char *literal = value->data + (size_t)index;
        unsigned tag;
        if (memcmp(literal, "null", 4) == 0) {
            tag = 1;
            index += 4;
        } else if (memcmp(literal, "true", 4) == 0) {
            tag = 3;
            index += 4;
        } else if (value->length - (size_t)index >= 5 && memcmp(literal, "false", 5) == 0) {
            tag = 2;
            index += 5;
        } else {
            return false;
        }
        packed |= tag << (slot * 2);
        const uint64_t delimiter = foundation_runtime_string_next_json_byte(value, &index);
        if (slot == 7) {
            if (delimiter != ',' && delimiter != ']') {
                return false;
            }
        } else {
            if (delimiter != ',') {
                return false;
            }
            ++index;
            (void)foundation_runtime_string_next_json_byte(value, &index);
        }
    }
    *tags = (uint16_t)packed;
    *offset = index;
    return true;
}

uint64_t foundation_runtime_string_skip_ascii_digits(const fdn_string *value, uint64_t offset) {
    if (value == NULL) {
        fdn_panic_cstr("invalid String value");
    }
#if (defined(__GNUC__) || defined(__clang__)) && defined(__BYTE_ORDER__) && \
    __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    if (offset <= value->length) {
        while (value->length - (size_t)offset >= sizeof(uint64_t)) {
            uint64_t word;
            memcpy(&word, value->data + (size_t)offset, sizeof(word));
            const uint64_t invalid = ((word + UINT64_C(0x4646464646464646)) |
                                      (word - UINT64_C(0x3030303030303030))) &
                                     UINT64_C(0x8080808080808080);
            if (invalid != 0) return offset + (unsigned)__builtin_ctzll(invalid) / 8;
            offset += sizeof(word);
        }
    }
#endif
    while (offset < value->length) {
        const unsigned char byte = (unsigned char)value->data[(size_t)offset];
        if ((unsigned)(byte - '0') > 9) {
            break;
        }
        ++offset;
    }
    return offset;
}

static unsigned char fdn_json_number_byte(const fdn_string *value, uint64_t offset) {
    return offset < value->length ? (unsigned char)value->data[(size_t)offset] : 0;
}

static bool fdn_json_number_digit(unsigned char byte) {
    return (unsigned)(byte - '0') <= 9;
}

bool foundation_runtime_json_scan_number(const fdn_string *value, uint64_t *offset) {
    if (value == NULL || offset == NULL) {
        fdn_panic_cstr("invalid JSON number argument");
    }

    uint64_t index = *offset;
    unsigned char byte = fdn_json_number_byte(value, index);
    if (byte == '-') {
        byte = fdn_json_number_byte(value, ++index);
    }
    if (!fdn_json_number_digit(byte)) {
        *offset = index;
        return false;
    }
    ++index;
    if (byte == '0') {
        if (fdn_json_number_digit(fdn_json_number_byte(value, index))) {
            *offset = index;
            return false;
        }
    } else {
        index = foundation_runtime_string_skip_ascii_digits(value, index);
    }
    byte = fdn_json_number_byte(value, index);
    if (byte == '.') {
        uint64_t start = ++index;
        index = foundation_runtime_string_skip_ascii_digits(value, start);
        if (index == start) {
            *offset = index;
            return false;
        }
        byte = fdn_json_number_byte(value, index);
    }
    if (byte == 'e' || byte == 'E') {
        byte = fdn_json_number_byte(value, ++index);
        if (byte == '+' || byte == '-') {
            ++index;
        }
        uint64_t start = index;
        index = foundation_runtime_string_skip_ascii_digits(value, start);
        if (index == start) {
            *offset = index;
            return false;
        }
    }
    *offset = index;
    return true;
}

static bool fdn_string_boundary(const fdn_string *value, size_t index) {
    return index == value->length || ((unsigned char)value->data[index] & 0xc0) != 0x80;
}

int32_t foundation_runtime_string_slice(const fdn_string *value, uint64_t start, uint64_t end,
                                        fdn_string *result) {
    size_t native_start;
    size_t native_end;
    if (value == NULL || result == NULL) {
        fdn_panic_cstr("invalid String slice argument");
    }
    fdn_string_drop(result);
    *result = fdn_string_static("", 0);
    if (start > end || start > (uint64_t)value->length || end > (uint64_t)value->length) {
        return 1;
    }
    native_start = (size_t)start;
    native_end = (size_t)end;
    if (!fdn_string_boundary(value, native_start) || !fdn_string_boundary(value, native_end)) {
        return 2;
    }
    if (native_start == native_end) {
        return 0;
    }
    *result = foundation_runtime_string_copy(
        &(fdn_string){value->data + native_start, native_end - native_start, 0});
    return 0;
}

static bool fdn_json_scan_short_integer(const fdn_string *value, uint64_t *offset) {
#if (defined(__GNUC__) || defined(__clang__)) && defined(__BYTE_ORDER__) && \
    __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    uint64_t first = *offset;
    if (fdn_json_number_byte(value, first) == '-') {
        ++first;
    }
    if (first > value->length || value->length - first < sizeof(uint64_t)) {
        return false;
    }
    uint64_t word;
    (void)memcpy(&word, value->data + (size_t)first, sizeof(word));
    const uint64_t stop = ((word + UINT64_C(0x4646464646464646)) |
                           (word - UINT64_C(0x3030303030303030))) &
                          UINT64_C(0x8080808080808080);
    const unsigned digits = stop == 0 ? 8U : (unsigned)__builtin_ctzll(stop) / 8U;
    if (digits == 0 || (digits > 1 && (unsigned char)word == '0')) {
        return false;
    }
    const uint64_t end = first + digits;
    const unsigned char next = fdn_json_number_byte(value, end);
    if (end != value->length && next != ',' && next != ']' &&
        next != ' ' && next != '\t' && next != '\r' && next != '\n') {
        return false;
    }
    *offset = end;
    return true;
#else
    (void)value;
    (void)offset;
    return false;
#endif
}

bool foundation_runtime_json_read_number_block(const fdn_string *value, uint64_t *offset,
                                               fdn_string *first, fdn_string *second,
                                               fdn_string *third, fdn_string *fourth,
                                               fdn_string *fifth, fdn_string *sixth,
                                               fdn_string *seventh, fdn_string *eighth) {
    fdn_string *const output[8] = {first, second, third, fourth, fifth, sixth, seventh, eighth};
    uint64_t start[8];
    uint64_t end[8];
    if (value == NULL || offset == NULL) {
        fdn_panic_cstr("invalid JSON number block argument");
    }
    uint64_t index = *offset;
    for (size_t slot = 0; slot < 8; ++slot) {
        start[slot] = index;
        if (!fdn_json_scan_short_integer(value, &index) &&
            !foundation_runtime_json_scan_number(value, &index)) {
            return false;
        }
        end[slot] = index;
        if (slot != 7) {
            if (fdn_json_number_byte(value, index) != ',' &&
                foundation_runtime_string_next_json_byte(value, &index) != ',') {
                return false;
            }
            ++index;
            const unsigned char next = fdn_json_number_byte(value, index);
            if (next != '-' && !fdn_json_number_digit(next)) {
                (void)foundation_runtime_string_next_json_byte(value, &index);
            }
        }
    }
    /* Leave the cursor and outputs unchanged if the batch does not match. */
    for (size_t slot = 0; slot < 8; ++slot) {
        if (foundation_runtime_string_slice(value, start[slot], end[slot], output[slot]) != 0) {
            fdn_panic_cstr("JSON parser slice invariant failed");
        }
    }
    *offset = index;
    return true;
}

static bool fdn_json_string_view(const fdn_string *value, uint64_t *offset,
                                 char *decoded, size_t capacity, fdn_string *view) {
    if (*offset >= value->length || value->data[*offset] != '"') return false;
    const uint64_t start = ++*offset;
    if (!fdn_string_boundary(value, (size_t)start)) return false;
    uint64_t stop = foundation_runtime_string_next_json_string_byte(value, offset);
    if (stop == '"') {
        *view = (fdn_string){value->data + start, (size_t)(*offset - start), 0};
        ++*offset;
        return true;
    }
    static const char escapes[256] = {
        ['"'] = '"', ['\\'] = '\\', ['/'] = '/', ['b'] = '\b',
        ['f'] = '\f', ['n'] = '\n', ['r'] = '\r', ['t'] = '\t'
    };
    uint64_t segment = start;
    size_t written = 0;
    while (stop == '\\') {
        const size_t count = (size_t)(*offset - segment);
        if (count >= capacity - written || *offset + 1 >= value->length) return false;
        const char escaped = escapes[(unsigned char)value->data[*offset + 1]];
        if (escaped == 0) return false;
        memcpy(decoded + written, value->data + segment, count);
        written += count;
        decoded[written++] = escaped;
        *offset += 2;
        segment = *offset;
        stop = foundation_runtime_string_next_json_string_byte(value, offset);
    }
    if (stop != '"') return false;
    const size_t tail = (size_t)(*offset - segment);
    if (tail > capacity - written) return false;
    memcpy(decoded + written, value->data + segment, tail);
    *view = (fdn_string){decoded, written + tail, 0};
    ++*offset;
    return true;
}

bool foundation_runtime_json_read_string_block(const fdn_string *value, uint64_t *offset,
                                               fdn_string *first, fdn_string *second,
                                               fdn_string *third, fdn_string *fourth,
                                               fdn_string *fifth, fdn_string *sixth,
                                               fdn_string *seventh, fdn_string *eighth) {
    if (value == NULL || offset == NULL || (value->data == NULL && value->length != 0)) {
        fdn_panic_cstr("invalid JSON string block argument");
    }
    fdn_string *const outputs[8] = {first, second, third, fourth, fifth, sixth, seventh, eighth};
    fdn_string views[8];
    char decoded[8][64];
    uint64_t index = *offset;
    for (size_t slot = 0; slot < 8; ++slot) {
        if (outputs[slot] == NULL || outputs[slot] == value) {
            fdn_panic_cstr("invalid JSON string block output");
        }
        if (!fdn_json_string_view(value, &index, decoded[slot], sizeof(decoded[slot]),
                                  &views[slot])) return false;
        if (slot != 7) {
            if (index >= value->length || value->data[index] != ',') {
                if (foundation_runtime_string_next_json_byte(value, &index) != ',') return false;
            }
            ++index;
            if (index < value->length && value->data[index] != '"') {
                (void)foundation_runtime_string_next_json_byte(value, &index);
            }
        }
    }
    for (size_t slot = 0; slot < 8; ++slot) {
        const fdn_string copy = foundation_runtime_string_copy(&views[slot]);
        fdn_string_drop(outputs[slot]);
        *outputs[slot] = copy;
    }
    *offset = index;
    return true;
}

#include "json_document_internal.h"

int32_t foundation_runtime_string_byte_at(const fdn_string *value, uint64_t index,
                                          uint64_t *result) {
    if (value == NULL || result == NULL) {
        fdn_panic_cstr("invalid String byte argument");
    }
    *result = 0;
    if (index >= (uint64_t)value->length) {
        return 1;
    }
    *result = (uint64_t)(unsigned char)value->data[(size_t)index];
    return 0;
}

bool foundation_runtime_string_find(const fdn_string *value, const fdn_string *part,
                                    uint64_t *result) {
    size_t offset;
    if (value == NULL || part == NULL || result == NULL) {
        fdn_panic_cstr("invalid String find argument");
    }
    *result = 0;
    if (part->length == 0) {
        return true;
    }
    if (part->length > value->length) {
        return false;
    }
    for (offset = 0; offset <= value->length - part->length; ++offset) {
        if (memcmp(value->data + offset, part->data, part->length) == 0) {
            *result = (uint64_t)offset;
            return true;
        }
    }
    return false;
}

int32_t foundation_runtime_string_compare(const fdn_string *left, const fdn_string *right) {
    size_t length;
    int compared;
    if (left == NULL || right == NULL) {
        fdn_panic_cstr("invalid String value");
    }
    length = left->length < right->length ? left->length : right->length;
    compared = length == 0 ? 0 : memcmp(left->data, right->data, length);
    if (compared < 0) {
        return -1;
    }
    if (compared > 0) {
        return 1;
    }
    if (left->length < right->length) {
        return -1;
    }
    if (left->length > right->length) {
        return 1;
    }
    return 0;
}

uint64_t foundation_runtime_string_hash_fnv1a(const fdn_string *value) {
    uint64_t hash = UINT64_C(14695981039346656037);
    if (value == NULL || (value->data == NULL && value->length != 0)) {
        fdn_panic_cstr("invalid string hash input");
    }
    for (size_t index = 0; index < value->length; ++index) {
        hash ^= (uint8_t)value->data[index];
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

typedef struct fdn_string_builder {
    char *data;
    size_t length;
    size_t capacity;
} fdn_string_builder;

static fdn_string_builder *fdn_builder(uint64_t handle) {
    fdn_string_builder *builder = (fdn_string_builder *)(uintptr_t)handle;
    if (builder == NULL) {
        fdn_panic_cstr("string builder is closed");
    }
    return builder;
}

static void fdn_builder_reserve(fdn_string_builder *builder, size_t required) {
    size_t capacity;
    char *data;
    if (required <= builder->capacity) {
        return;
    }
    capacity = builder->capacity == 0 ? 64 : builder->capacity;
    while (capacity < required) {
        if (capacity > SIZE_MAX / 2) {
            capacity = required;
            break;
        }
        capacity *= 2;
    }
    data = fdn_alloc(capacity);
    if (builder->length != 0) {
        (void)memcpy(data, builder->data, builder->length);
    }
    fdn_dealloc(builder->data);
    builder->data = data;
    builder->capacity = capacity;
}

uint64_t foundation_runtime_string_builder_open(void) {
    fdn_string_builder *builder = fdn_alloc(sizeof(*builder));
    builder->data = NULL;
    builder->length = 0;
    builder->capacity = 0;
    fdn_handle_count_add(&fdn_live_string_builder_count);
    return (uint64_t)(uintptr_t)builder;
}

void foundation_runtime_string_builder_append(uint64_t handle, const fdn_string *value) {
    fdn_string_builder *builder = fdn_builder(handle);
    size_t required;
    if (value == NULL || (value->data == NULL && value->length != 0)) {
        fdn_panic_cstr("invalid String value");
    }
    if (SIZE_MAX - builder->length < value->length) {
        fdn_panic_cstr("string length overflow");
    }
    required = builder->length + value->length;
    fdn_builder_reserve(builder, required);
    if (value->length != 0) {
        (void)memcpy(builder->data + builder->length, value->data, value->length);
    }
    builder->length = required;
}

bool foundation_runtime_string_builder_append_code_point(uint64_t handle, uint64_t value) {
    char bytes[4];
    size_t length;
    if (value <= 0x7f) {
        bytes[0] = (char)value;
        length = 1;
    } else if (value <= 0x7ff) {
        bytes[0] = (char)(0xc0 | (value >> 6));
        bytes[1] = (char)(0x80 | (value & 0x3f));
        length = 2;
    } else if (value >= 0xd800 && value <= 0xdfff) {
        return false;
    } else if (value <= 0xffff) {
        bytes[0] = (char)(0xe0 | (value >> 12));
        bytes[1] = (char)(0x80 | ((value >> 6) & 0x3f));
        bytes[2] = (char)(0x80 | (value & 0x3f));
        length = 3;
    } else if (value <= 0x10ffff) {
        bytes[0] = (char)(0xf0 | (value >> 18));
        bytes[1] = (char)(0x80 | ((value >> 12) & 0x3f));
        bytes[2] = (char)(0x80 | ((value >> 6) & 0x3f));
        bytes[3] = (char)(0x80 | (value & 0x3f));
        length = 4;
    } else {
        return false;
    }
    foundation_runtime_string_builder_append(handle, &(fdn_string){bytes, length, 0});
    return true;
}

fdn_string foundation_runtime_string_builder_finish(uint64_t handle) {
    fdn_string_builder *builder = fdn_builder(handle);
    fdn_string result;
    if (!fdn_utf8_valid(builder->data, builder->length)) {
        fdn_panic_cstr("string builder produced invalid UTF-8");
    }
    if (builder->length == 0) {
        result = fdn_string_static("", 0);
        fdn_dealloc(builder->data);
    } else {
        result.data = builder->data;
        result.length = builder->length;
        result.owned = 1;
    }
    fdn_dealloc(builder);
    fdn_handle_count_remove(&fdn_live_string_builder_count);
    return result;
}

void foundation_runtime_string_builder_close(uint64_t handle) {
    fdn_string_builder *builder = (fdn_string_builder *)(uintptr_t)handle;
    if (builder == NULL) {
        return;
    }
    fdn_dealloc(builder->data);
    fdn_dealloc(builder);
    fdn_handle_count_remove(&fdn_live_string_builder_count);
}

uint64_t foundation_runtime_string_builder_live_handles(void) {
    return fdn_handle_count_read(&fdn_live_string_builder_count);
}

uint64_t foundation_runtime_json_read_plain_string(const fdn_string *value, uint64_t *offset,
                                                   fdn_string *result) {
    if (value == NULL || offset == NULL || result == NULL) {
        fdn_panic_cstr("invalid JSON scan argument");
    }
    const size_t start = (size_t)*offset;
    const uint64_t byte = foundation_runtime_string_next_json_string_byte(value, offset);
    if (byte != '"') {
        return byte == 0 && *offset >= (uint64_t)value->length ? UINT64_C(256) : byte;
    }
    if (!fdn_string_boundary(value, start)) {
        fdn_panic_cstr("JSON parser slice invariant failed");
    }
    const fdn_string copy = foundation_runtime_string_copy(
        &(fdn_string){value->data + start, (size_t)*offset - start, 0});
    fdn_string_drop(result);
    *result = copy;
    ++*offset;
    return byte;
}
