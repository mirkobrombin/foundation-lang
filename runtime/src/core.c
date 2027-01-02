#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#define FDN_RUNTIME_EXPORTS_ARITHMETIC
#define FDN_RUNTIME_EXPORTS_STRING_MOVE
#include "foundation/runtime_core.h"
#include "core_internal.h"

/* Forge on x86-64 keeps the places of calls in tables next to the code. */
#if (defined(__linux__) || (defined(_WIN32) && (defined(__x86_64__) || defined(_M_X64)))) && \
    !defined(_M_ARM64EC) && !defined(FOUNDATION_FREESTANDING)
#define FDN_FRAME_RECORDS
#if !defined(_WIN32)
#include <pthread.h>
#endif
#endif

#include <limits.h>

#if defined(FDN_BYTE_THREAD_CACHE)
#include <dlfcn.h>
#include <link.h>
#include <malloc.h>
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

#if defined(_MSC_VER)
#include <intrin.h>
#elif !defined(_WIN32)
#include <sched.h>
#endif
#if defined(__linux__) || defined(__APPLE__)
#include <errno.h>
#include <sys/mman.h>
#include <unistd.h>
#if defined(__x86_64__) || defined(__aarch64__)
#define FDN_STACK_WATCHED
#include <signal.h>
#include <ucontext.h>
#endif
#endif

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
#elif defined(_MSC_VER) && defined(_M_X64) && !defined(_M_ARM64EC)
#define FDN_PROCESSOR_WIDE 1
#endif
#if defined(__aarch64__) && defined(__ARM_NEON) && \
    (defined(__GNUC__) || defined(__clang__)) && !defined(_MSC_VER) && \
    defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#include <arm_neon.h>
#define FDN_NEON 1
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
#if defined(FDN_FRAME_OUTSIDE)
FDN_FRAME_SLOT_VISIBILITY FDN_FRAME_SLOT_STORAGE const char *fdn_frame_outside_slot;
#endif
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

#if defined(FDN_NEON)
/* Four bits for each of sixteen bytes, all of them set where the byte of the flags is. */
static FDN_ALWAYS_INLINE uint64_t fdn_neon_mask(uint8x16_t flags) {
    return vget_lane_u64(
        vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(flags), 4)), 0);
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
                               (ecx & (bit_AVX | bit_OSXSAVE | bit_POPCNT)) ==
                                   (bit_AVX | bit_OSXSAVE | bit_POPCNT) &&
                               __get_cpuid_count(7, 0, &eax, &ebx, &ecx, &edx) &&
                               (ebx & (bit_AVX2 | bit_BMI)) == (bit_AVX2 | bit_BMI) &&
                               fdn_utf8_avx_state();
        selected = available ? 2 : 1;
        atomic_store_explicit(&capability, selected, memory_order_relaxed);
    }
    return selected == 2;
}

/* Compiled loops read this to choose the size of their registers. */
unsigned char fdn_processor_wide = 0;

#if !defined(FOUNDATION_FREESTANDING)
__attribute__((constructor))
static void fdn_find_processor_wide(void) {
    fdn_processor_wide = fdn_utf8_has_avx2();
}
#endif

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

#if defined(FDN_PROCESSOR_WIDE)
/* Compiled loops read this to choose the size of their registers. */
unsigned char fdn_processor_wide = 0;

static void __cdecl fdn_find_processor_wide(void) {
    int basic[4];
    int extended[4];
    __cpuid(basic, 0);
    if (basic[0] < 7) {
        return;
    }
    __cpuid(basic, 1);
    __cpuidex(extended, 7, 0);
    /* POPCNT, OSXSAVE, BMI1, AVX2, and whether the system keeps the wide registers of a thread. */
    if ((basic[2] & (1 << 23)) != 0 && (basic[2] & (1 << 27)) != 0 &&
        (extended[1] & (1 << 3)) != 0 && (extended[1] & (1 << 5)) != 0 &&
        (GetEnabledXStateFeatures() & XSTATE_MASK_AVX) != 0) {
        fdn_processor_wide = 1;
    }
}

/* The C library calls the functions that this section lists before main. */
#pragma section(".CRT$XCU", read)
__declspec(allocate(".CRT$XCU")) void(__cdecl *const fdn_find_processor_wide_first)(void) =
    fdn_find_processor_wide;
#endif

#if defined(FDN_NEON)
static size_t fdn_ascii_prefix_neon(const char *value, size_t length) {
    const uint8_t *bytes = (const uint8_t *)value;
    size_t offset = 0;
    while (length - offset >= 128) {
        const uint8x16_t first = vorrq_u8(vld1q_u8(bytes + offset), vld1q_u8(bytes + offset + 16));
        const uint8x16_t second =
            vorrq_u8(vld1q_u8(bytes + offset + 32), vld1q_u8(bytes + offset + 48));
        const uint8x16_t third =
            vorrq_u8(vld1q_u8(bytes + offset + 64), vld1q_u8(bytes + offset + 80));
        const uint8x16_t fourth =
            vorrq_u8(vld1q_u8(bytes + offset + 96), vld1q_u8(bytes + offset + 112));
        const uint8x16_t combined = vorrq_u8(vorrq_u8(first, second), vorrq_u8(third, fourth));
        if (vmaxvq_u8(combined) > 0x7f) {
            break;
        }
        offset += 128;
    }
    return offset;
}

static size_t fdn_utf8_three_byte_prefix_neon(const char *value, size_t length) {
    const uint8x16_t top = vdupq_n_u8(0x80);
    size_t offset = 0;
    while (length - offset >= 48) {
        const uint8x16x3_t lanes = vld3q_u8((const uint8_t *)value + offset);
        const uint8x16_t lead = veorq_u8(lanes.val[0], vdupq_n_u8(0xe0));
        const uint8x16_t second = veorq_u8(lanes.val[1], top);
        const uint8x16_t third = veorq_u8(lanes.val[2], top);
        /* The second byte starts at a0 behind e0 and ends at 9f behind ed. */
        const uint8x16_t low = vandq_u8(vceqzq_u8(lead), vcltq_u8(second, vdupq_n_u8(0x20)));
        const uint8x16_t surrogate =
            vandq_u8(vceqq_u8(lead, vdupq_n_u8(0x0d)), vcgtq_u8(second, vdupq_n_u8(0x1f)));
        const uint8x16_t range = vorrq_u8(vcgtq_u8(lead, vdupq_n_u8(0x0f)),
                                          vcgtq_u8(vorrq_u8(second, third), vdupq_n_u8(0x3f)));
        if (vmaxvq_u8(vorrq_u8(range, vorrq_u8(low, surrogate))) != 0) {
            break;
        }
        offset += 48;
    }
    return offset;
}
#endif

#if defined(FDN_UTF8_AVX2)
__attribute__((noinline))
static bool fdn_utf8_valid_tail(const char *value, size_t length) {
#elif defined(FDN_NEON)
static FDN_ALWAYS_INLINE bool fdn_utf8_valid_tail(const char *value, size_t length) {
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
            if (offset >= sizeof(uint64_t) && length - offset < sizeof(uint64_t)) {
                /* The last word of the text also has bytes that were read before. */
                uint64_t word;
                memcpy(&word, value + length - sizeof(word), sizeof(word));
                if ((word & UINT64_C(0x8080808080808080)) == 0) break;
            }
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

/* What is wrong with two bytes in a row, one bit for each kind. A pair is wrong when its bit is in
   all three tables: of the first byte's high and low half, and of the second byte's high half. */
enum {
    FDN_UTF8_SHORT = 0x01,      /* a first byte without the next one */
    FDN_UTF8_LONG = 0x02,       /* a next byte after an ASCII one */
    FDN_UTF8_OVER_3 = 0x04,     /* three bytes for less than U+0800 */
    FDN_UTF8_LARGE = 0x08,      /* above U+10FFFF, from F4 90 on */
    FDN_UTF8_SURROGATE = 0x10,  /* U+D800 to U+DFFF */
    FDN_UTF8_OVER_2 = 0x20,     /* two bytes for ASCII */
    FDN_UTF8_OUTER = 0x40,      /* F0 80 to F0 8F, and F5 80 on */
    FDN_UTF8_TWO = 0x80,        /* two next bytes, which the length decides */
    FDN_UTF8_ANY = FDN_UTF8_SHORT | FDN_UTF8_LONG | FDN_UTF8_TWO
};

#define FDN_UTF8_TABLE(a, b, c, d, e, f, g, h, i, j, k, l, m, n, o, p)                             \
    _mm256_setr_epi8((char)(a), (char)(b), (char)(c), (char)(d), (char)(e), (char)(f), (char)(g),  \
                     (char)(h), (char)(i), (char)(j), (char)(k), (char)(l), (char)(m), (char)(n),  \
                     (char)(o), (char)(p), (char)(a), (char)(b), (char)(c), (char)(d), (char)(e),  \
                     (char)(f), (char)(g), (char)(h), (char)(i), (char)(j), (char)(k), (char)(l),  \
                     (char)(m), (char)(n), (char)(o), (char)(p))

/* Check text of any script 32 bytes at a time. Give the start of the first character that is left
   for the plain loop, or SIZE_MAX when the text is wrong. The first byte must start a character. */
__attribute__((target("avx2"), noinline))
static size_t fdn_utf8_valid_blocks(const char *value, size_t length) {
    const __m256i first_high = FDN_UTF8_TABLE(
        FDN_UTF8_LONG, FDN_UTF8_LONG, FDN_UTF8_LONG, FDN_UTF8_LONG, FDN_UTF8_LONG, FDN_UTF8_LONG,
        FDN_UTF8_LONG, FDN_UTF8_LONG, FDN_UTF8_TWO, FDN_UTF8_TWO, FDN_UTF8_TWO, FDN_UTF8_TWO,
        FDN_UTF8_SHORT | FDN_UTF8_OVER_2, FDN_UTF8_SHORT,
        FDN_UTF8_SHORT | FDN_UTF8_OVER_3 | FDN_UTF8_SURROGATE,
        FDN_UTF8_SHORT | FDN_UTF8_LARGE | FDN_UTF8_OUTER);
    const int beyond = FDN_UTF8_ANY | FDN_UTF8_LARGE | FDN_UTF8_OUTER;
    const __m256i first_low = FDN_UTF8_TABLE(
        FDN_UTF8_ANY | FDN_UTF8_OVER_3 | FDN_UTF8_OVER_2 | FDN_UTF8_OUTER,
        FDN_UTF8_ANY | FDN_UTF8_OVER_2, FDN_UTF8_ANY, FDN_UTF8_ANY, FDN_UTF8_ANY | FDN_UTF8_LARGE,
        beyond, beyond, beyond, beyond, beyond, beyond, beyond, beyond,
        beyond | FDN_UTF8_SURROGATE, beyond, beyond);
    const int next = FDN_UTF8_LONG | FDN_UTF8_OVER_2 | FDN_UTF8_TWO;
    const __m256i second_high = FDN_UTF8_TABLE(
        FDN_UTF8_SHORT, FDN_UTF8_SHORT, FDN_UTF8_SHORT, FDN_UTF8_SHORT, FDN_UTF8_SHORT,
        FDN_UTF8_SHORT, FDN_UTF8_SHORT, FDN_UTF8_SHORT, next | FDN_UTF8_OVER_3 | FDN_UTF8_OUTER,
        next | FDN_UTF8_OVER_3 | FDN_UTF8_LARGE, next | FDN_UTF8_SURROGATE | FDN_UTF8_LARGE,
        next | FDN_UTF8_SURROGATE | FDN_UTF8_LARGE, FDN_UTF8_SHORT, FDN_UTF8_SHORT, FDN_UTF8_SHORT,
        FDN_UTF8_SHORT);
    const __m256i half = _mm256_set1_epi8(0x0f);
    const __m256i top = _mm256_set1_epi8((char)0x80);
    __m256i before = _mm256_setzero_si256();
    __m256i wrong = _mm256_setzero_si256();
    size_t offset = 0;
    while (length - offset >= 32) {
        const __m256i block = _mm256_loadu_si256((const __m256i_u *)(value + offset));
        if (_mm256_testz_si256(_mm256_or_si256(block, before), top)) {
            offset += 32;
            before = block;
            while (length - offset >= 128) {
                const __m256i a = _mm256_loadu_si256((const __m256i_u *)(value + offset));
                const __m256i b = _mm256_loadu_si256((const __m256i_u *)(value + offset + 32));
                const __m256i c = _mm256_loadu_si256((const __m256i_u *)(value + offset + 64));
                const __m256i d = _mm256_loadu_si256((const __m256i_u *)(value + offset + 96));
                if (!_mm256_testz_si256(
                        _mm256_or_si256(_mm256_or_si256(a, b), _mm256_or_si256(c, d)), top)) {
                    break;
                }
                offset += 128;
            }
            continue;
        }
        const __m256i across = _mm256_permute2x128_si256(before, block, 0x21);
        const __m256i one = _mm256_alignr_epi8(block, across, 15);
        const __m256i two = _mm256_alignr_epi8(block, across, 14);
        const __m256i three = _mm256_alignr_epi8(block, across, 13);
        const __m256i pairs = _mm256_and_si256(
            _mm256_and_si256(
                _mm256_shuffle_epi8(first_high, _mm256_and_si256(_mm256_srli_epi16(one, 4), half)),
                _mm256_shuffle_epi8(first_low, _mm256_and_si256(one, half))),
            _mm256_shuffle_epi8(second_high, _mm256_and_si256(_mm256_srli_epi16(block, 4), half)));
        /* The third and fourth byte of a character must be the second of two next bytes. */
        const __m256i late = _mm256_and_si256(
            _mm256_or_si256(_mm256_subs_epu8(two, _mm256_set1_epi8(0x60)),
                            _mm256_subs_epu8(three, _mm256_set1_epi8(0x70))),
            top);
        wrong = _mm256_or_si256(wrong, _mm256_xor_si256(late, pairs));
        before = block;
        offset += 32;
    }
    if (!_mm256_testz_si256(wrong, wrong)) return SIZE_MAX;
    /* The last character may go on behind the blocks. */
    for (size_t back = 1; back <= 3 && back <= offset; ++back) {
        const unsigned char byte = (unsigned char)value[offset - back];
        if (byte >= 0xc0) return offset - back;
        if (byte < 0x80) break;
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
        if (length >= 64) {
            const size_t prefix = fdn_utf8_valid_blocks(value, length);
            if (prefix == SIZE_MAX) return false;
            value += prefix;
            length -= prefix;
        }
    }
    return fdn_utf8_valid_tail(value, length);
}
#elif defined(FDN_NEON)
__attribute__((noinline))
static bool fdn_utf8_valid_wide(const char *value, size_t length) {
    size_t offset = fdn_ascii_prefix_neon(value, length);
    /* Runs of three-byte characters with a few ASCII bytes between them. Short runs do not pay,
       so the rest goes to the plain loop once some of them came in a row. */
    unsigned misses = 0;
    while (misses < 4 && length - offset >= 48 && ((unsigned char)value[offset] & 0xf0) == 0xe0) {
        const size_t run = fdn_utf8_three_byte_prefix_neon(value + offset, length - offset);
        misses = run == 0 ? misses + 1U : 0U;
        offset += run;
        while (length - offset >= 3 &&
               fdn_utf8_common_three((const unsigned char *)value + offset)) {
            offset += 3;
        }
        for (unsigned count = 0; count < 4 && offset < length && (value[offset] & 0x80) == 0;
             ++count) {
            ++offset;
        }
    }
    return fdn_utf8_valid_tail(value + offset, length - offset);
}

bool fdn_utf8_valid(const char *value, size_t length) {
    return length < 128 ? fdn_utf8_valid_tail(value, length) : fdn_utf8_valid_wide(value, length);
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
   nothing in it is aligned.

   A frame with three as its native boundary holds the same, and it lies right below the saved RBP
   of its function. Its callers may have linked no frame at all. Such a caller leaves the distance
   from the return address to a place, in a table of its module that is searched by that address
   or else in an instruction behind its call that does nothing, and it keeps its own RBP, so
   that the callers can be followed on the stack. A place ends
   with its own distance from the start of its table. Code that only passes a call on leaves a
   distance that no table reaches, and a trace goes on with its caller.

   On Linux a call into C leaves no frame either. The caller only notes where its stack ends, in
   fdn_frame_outside_slot, and its address of return lies right below. The note stays behind when
   C returns, so generated code that starts a trace by itself takes it away. A function that C
   enters keeps the note of its caller in the function name of its frame, and gives it back. */
#define FDN_FRAME_RECORDED 2
#define FDN_FRAME_STACKED 3
/* A frame of the runtime around a call back into generated code. It shows nothing. */
#define FDN_FRAME_ENTERED 4
/* The frame of a function that C enters by a name of its own. Its package name is the note. */
#define FDN_FRAME_NAMED 5
/* The frame around a call into C of code that lists its calls. Its package name is the table, its
   function name the saved RBP of the function and its line one more than a place, or zero. Without
   an RBP the linked frames go on behind it. */
#define FDN_FRAME_LISTED 6
/* What the function that owns a table says about itself: whether C enters it, whether it keeps
   its frame in a task, and above them the bytes between the end of its stack and its RBP. */
#define FDN_FRAME_NATIVE 1U
#define FDN_FRAME_TASK 2U
/* The distance to a place. The byte above counts the pairs of words that the call passes on the
   stack. */
#define FDN_FRAME_DISTANCE 0xffffffU
#define FDN_FRAME_PASSED UINT32_MAX

typedef struct fdn_frame_place {
    uint32_t function;
    uint32_t line;
    uint32_t column;
    uint32_t distance;
} fdn_frame_place;

typedef struct fdn_frame_function {
    int32_t package_name;
    int32_t function_name;
    int32_t source_file;
    uint32_t caller;
    uint32_t native_boundary;
} fdn_frame_function;

/* The table of the calls of an object of LLVM. The parts lie at these distances from its start.
   The number of calls of each section of the code follows, and then for each call the distance
   from there to the address that it returns to and one more than its place. */
typedef struct fdn_calls {
    uint32_t sections;
    uint32_t calls;
    uint32_t places;
    uint32_t functions;
    uint32_t texts;
    uint32_t reserved;
} fdn_calls;

typedef struct fdn_calls_entry {
    int32_t address;
    uint32_t place;
} fdn_calls_entry;

/* Added to the place of a call in a function that links a frame of its own. */
#define FDN_CALLS_LAST 0x80000000U

/* The place of a call, and one more than the place that called its function, when the code of the
   function was put there. */
typedef struct fdn_calls_place {
    uint32_t function;
    uint32_t line;
    uint32_t column;
    uint32_t caller;
} fdn_calls_place;

/* One more than where the name of the package begins, or zero for a function of C. */
typedef struct fdn_calls_function {
    uint32_t package_name;
    uint32_t function_name;
    uint32_t source_file;
} fdn_calls_function;

static const fdn_calls_place *fdn_calls_place_at(const fdn_frame *frame, uint32_t place) {
    const fdn_calls *table = (const fdn_calls *)(const void *)frame->package_name;
    return (const fdn_calls_place *)(const void *)((const char *)table + table->places) + place - 1;
}

static uint32_t fdn_calls_count(const fdn_frame *frame) {
    uint32_t count = 0;
    for (uint32_t place = frame->line; place != 0;
         place = fdn_calls_place_at(frame, place)->caller) {
        ++count;
    }
    return count;
}

static fdn_frame fdn_calls_read(const fdn_frame *frame, uint32_t index) {
    const fdn_calls *table = (const fdn_calls *)(const void *)frame->package_name;
    const char *texts = (const char *)table + table->texts;
    const fdn_calls_place *place = fdn_calls_place_at(frame, frame->line);
    fdn_frame shown = *frame;
    for (; index > 0; --index) place = fdn_calls_place_at(frame, place->caller);
    const fdn_calls_function *function =
        (const fdn_calls_function *)(const void *)((const char *)table + table->functions) +
        place->function;
    shown.package_name = function->package_name == 0 ? NULL : texts + function->package_name - 1;
    shown.function_name = texts + function->function_name;
    shown.source_file = texts + function->source_file;
    shown.line = place->line;
    shown.column = place->column;
    shown.native_boundary = function->package_name == 0;
    return shown;
}

/* Finds the call that returns to an address. The addresses rise within a section. */
static const fdn_calls_entry *fdn_calls_find(const fdn_calls *table, const char *address) {
    const uint32_t *counts = (const uint32_t *)(const void *)(table + 1);
    const fdn_calls_entry *entries =
        (const fdn_calls_entry *)(const void *)((const char *)table + table->calls);
    for (uint32_t section = 0; section < table->sections; entries += counts[section], ++section) {
        uint32_t low = 0;
        uint32_t high = counts[section];
        while (low < high) {
            const uint32_t middle = low + (high - low) / 2;
            const uintptr_t found =
                (uintptr_t)&entries[middle] + (uintptr_t)(intptr_t)entries[middle].address;
            if (found == (uintptr_t)address) return &entries[middle];
            if (found < (uintptr_t)address) {
                low = middle + 1;
            } else {
                high = middle;
            }
        }
    }
    return NULL;
}

#if defined(FDN_FRAME_OUTSIDE)
void fdn_frame_enter_generated(fdn_frame *frame) {
    frame->previous = fdn_frame_current_slot;
    frame->package_name = NULL;
    frame->function_name = fdn_frame_outside_slot;
    frame->native_boundary = FDN_FRAME_ENTERED;
    fdn_frame_outside_slot = NULL;
    fdn_frame_current_slot = frame;
}

void fdn_frame_leave_generated(fdn_frame *frame) {
    fdn_frame_leave(frame);
    fdn_frame_outside_slot = frame->function_name;
}
#endif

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

static bool fdn_frame_recorded(const fdn_frame *frame) {
    return frame->native_boundary == FDN_FRAME_RECORDED ||
           frame->native_boundary == FDN_FRAME_STACKED;
}

static uint32_t fdn_frame_count(const fdn_frame *frame) {
    fdn_frame_place place;
    fdn_frame_function function;
    uint32_t distance = frame->line;
    uint32_t count = 1;
    if (frame->native_boundary == FDN_FRAME_LISTED) return fdn_calls_count(frame);
    if (!fdn_frame_recorded(frame)) {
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
    if (frame->native_boundary == FDN_FRAME_LISTED) return fdn_calls_read(frame, index);
    if (frame->native_boundary == FDN_FRAME_NAMED) {
        shown.package_name = NULL;
        shown.native_boundary = 1;
    } else if (fdn_frame_recorded(frame)) {
        fdn_frame_place place;
        fdn_frame_function function;
        const char *at = fdn_frame_entry(frame, frame->line, &place, &function);
        while (index > 0) {
            at = fdn_frame_entry(frame, function.caller, &place, &function);
            --index;
        }
        shown.package_name =
            (function.native_boundary & FDN_FRAME_NATIVE) != 0
                ? NULL
                : fdn_frame_text(at + offsetof(fdn_frame_function, package_name));
        shown.function_name = fdn_frame_text(at + offsetof(fdn_frame_function, function_name));
        shown.source_file = fdn_frame_text(at + offsetof(fdn_frame_function, source_file));
        shown.line = place.line;
        shown.column = place.column;
        shown.native_boundary = (uint8_t)(function.native_boundary & FDN_FRAME_NATIVE);
    }
    return shown;
}

/* Follows the frames of a thread, those that no one linked included. */
typedef struct fdn_frame_walk {
    fdn_frame shown;
    /* The next linked frame. */
    const fdn_frame *linked;
    /* The saved RBP of the function shown last, when its callers can be followed from there. */
    const char *base;
    /* Where the stack ended at a call into C whose function was not shown yet. */
    const char *outside;
    /* The table of the code that the saved RBP belongs to, if it lists its calls. */
    const fdn_calls *calls;
} fdn_frame_walk;

/* What a function leaves at the place that its RBP points to. */
typedef struct fdn_frame_return {
    const char *base;
    const char *address;
} fdn_frame_return;

#if defined(__linux__) && defined(__x86_64__)
/* The calls of a module that leave no frame, in a table that its linker gathers between two names
   of the module: for each one the distance from the entry to the address that the call returns
   to, and the distance from there to its place. A module without the table has both names at one
   address. */
typedef struct fdn_frame_listed {
    int32_t address;
    uint32_t distance;
} fdn_frame_listed;

extern const fdn_frame_listed __start_fdn_returns[] __attribute__((weak, visibility("hidden")));
extern const fdn_frame_listed __stop_fdn_returns[] __attribute__((weak, visibility("hidden")));

/* The table of the program, when the runtime is a library that programs share. */
static const fdn_frame_listed *fdn_lent_returns;
static const fdn_frame_listed *fdn_lent_returns_end;

void fdn_frame_lend_returns(const void *start, const void *stop) {
    fdn_lent_returns = start;
    fdn_lent_returns_end = stop;
}

static uintptr_t fdn_frame_listed_address(const fdn_frame_listed *entry) {
    return (uintptr_t)entry + (uintptr_t)(intptr_t)entry->address;
}

/* The distance that the table holds for a return address, or zero. A panic reads it, also where
   nothing can be allocated or locked, so the only state is whether the entries were found in
   the order of their addresses: 1 when they are, 2 when a search has to try each one. */
static uint32_t fdn_frame_listed_distance(const char *address) {
    static atomic_int ordered;
    const bool lent = fdn_lent_returns != NULL;
    const uintptr_t start = (uintptr_t)(lent ? fdn_lent_returns : __start_fdn_returns);
    const uintptr_t stop = (uintptr_t)(lent ? fdn_lent_returns_end : __stop_fdn_returns);
    const uintptr_t wanted = (uintptr_t)address;
    const fdn_frame_listed *entries = (const fdn_frame_listed *)start;
    size_t count;
    size_t low = 0;
    size_t high;
    size_t index;
    int order;
    if (start >= stop || start % _Alignof(fdn_frame_listed) != 0 ||
        (stop - start) % sizeof(*entries) != 0) {
        return 0;
    }
    count = (stop - start) / sizeof(*entries);
    high = count;
    order = atomic_load_explicit(&ordered, memory_order_relaxed);
    if (order == 0) {
        order = 1;
        for (index = 1; index < count; ++index) {
            if (fdn_frame_listed_address(&entries[index - 1]) >=
                fdn_frame_listed_address(&entries[index])) {
                order = 2;
                break;
            }
        }
        atomic_store_explicit(&ordered, order, memory_order_relaxed);
    }
    if (order == 2) {
        for (index = 0; index < count; ++index) {
            if (fdn_frame_listed_address(&entries[index]) == wanted) {
                return entries[index].distance;
            }
        }
        return 0;
    }
    while (low < high) {
        const size_t middle = low + (high - low) / 2;
        const uintptr_t found = fdn_frame_listed_address(&entries[middle]);
        if (found == wanted) {
            return entries[middle].distance;
        }
        if (found < wanted) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    return 0;
}
#else
static uint32_t fdn_frame_listed_distance(const char *address) {
    (void)address;
    return 0;
}
#endif

/* The distance that a caller left for its call, in the table or behind the call, or zero.
   Padding never holds one. */
static uint32_t fdn_frame_returned(const char *address) {
    static const unsigned char mark[3] = {0x0f, 0x1f, 0x80};
    uint32_t distance = fdn_frame_listed_distance(address);
    size_t index;
    if (distance != 0) {
        return distance;
    }
    for (index = 0; index < sizeof(mark); ++index) {
        if ((unsigned char)address[index] != mark[index]) {
            return 0;
        }
    }
    (void)memcpy(&distance, address + sizeof(mark), sizeof(distance));
    return distance;
}

/* Take the next linked frame, and where the stack ended before C entered its function. */
static const fdn_frame *fdn_frame_take(fdn_frame_walk *walk) {
    const fdn_frame *frame = walk->linked;
    walk->linked = frame->previous;
#if defined(FDN_FRAME_OUTSIDE)
    if (frame->native_boundary >= FDN_FRAME_RECORDED &&
        frame->native_boundary != FDN_FRAME_LISTED) {
        walk->outside = frame->native_boundary == FDN_FRAME_NAMED ? frame->package_name
                                                                  : frame->function_name;
    }
#endif
    return frame;
}

/* Show the place of a call that left no frame, or return NULL when there is none. The function
   that calls has its saved RBP at the base, or lies in the frame of a task. */
static const fdn_frame *fdn_frame_show(fdn_frame_walk *walk, const char *address,
                                       uint32_t distance, const char *base) {
    fdn_frame_place place;
    fdn_frame_function function;
    const char *start;
    (void)memcpy(&place, address + distance, sizeof(place));
    /* The table of a place lies behind the code that calls: anything else is no place. */
    if (place.distance >= distance) {
        return NULL;
    }
    start = address + distance - place.distance;
    (void)memcpy(&function, start + sizeof(place), sizeof(function));
    walk->base = base;
    if ((function.native_boundary & FDN_FRAME_TASK) != 0) {
        walk->base = NULL;
        if (walk->linked != NULL && walk->linked->native_boundary == FDN_FRAME_RECORDED &&
            walk->linked->package_name == start) {
            (void)fdn_frame_take(walk);
        }
    } else if (walk->linked != NULL &&
               (const char *)walk->linked == base - sizeof(*walk->linked)) {
        /* The frame that this function linked for other calls says less than its place. */
        (void)fdn_frame_take(walk);
    }
#if defined(FDN_FRAME_OUTSIDE)
    /* A function that C enters keeps the note where the frame would, and may link none. */
    if ((function.native_boundary & FDN_FRAME_NATIVE) != 0) {
        (void)memcpy(&walk->outside, base - 32, sizeof(walk->outside));
    }
#endif
    memset(&walk->shown, 0, sizeof(walk->shown));
    walk->shown.package_name = start;
    walk->shown.line = place.distance;
    walk->shown.native_boundary = FDN_FRAME_STACKED;
    return &walk->shown;
}

/* The function that called C last, whose address of return lies right below the end of its
   stack. */
static const fdn_frame *fdn_frame_caller(fdn_frame_walk *walk) {
    const char *end = walk->outside;
    const char *address;
    uint32_t distance;
    fdn_frame_place place;
    fdn_frame_function function;
    walk->outside = NULL;
    (void)memcpy(&address, end - sizeof(address), sizeof(address));
    distance = fdn_frame_listed_distance(address);
    if (distance == 0 || distance == FDN_FRAME_PASSED) {
        return NULL;
    }
    end += (size_t)(distance >> 24) * 16;
    distance &= FDN_FRAME_DISTANCE;
    (void)memcpy(&place, address + distance, sizeof(place));
    if (place.distance >= distance) {
        return NULL;
    }
    (void)memcpy(&function, address + distance - place.distance + sizeof(place),
                 sizeof(function));
    return fdn_frame_show(walk, address, distance,
                          end + (function.native_boundary & ~(uint32_t)15));
}

/* The next caller that lists its calls, or NULL where C called. */
static const fdn_frame *fdn_calls_next(fdn_frame_walk *walk) {
    const fdn_calls *table = walk->calls;
    const char *base = walk->base;
    walk->calls = NULL;
    walk->base = NULL;
    for (;;) {
        fdn_frame_return caller;
        (void)memcpy(&caller, base, sizeof(caller));
        const fdn_calls_entry *entry = fdn_calls_find(table, caller.address);
        uint32_t place;
        /* The stack of a caller lies above. */
        if (entry == NULL || (uintptr_t)caller.base <= (uintptr_t)base) return NULL;
        base = caller.base;
        place = entry->place & ~FDN_CALLS_LAST;
        if ((entry->place & FDN_CALLS_LAST) != 0) {
            base = NULL;
            if (place == 0) return NULL;
        }
        if (place == 0) continue;
        walk->calls = base == NULL ? NULL : table;
        walk->base = base;
        memset(&walk->shown, 0, sizeof(walk->shown));
        walk->shown.package_name = (const char *)table;
        walk->shown.line = place;
        walk->shown.native_boundary = FDN_FRAME_LISTED;
        return &walk->shown;
    }
}

static const fdn_frame *fdn_frame_next(fdn_frame_walk *walk) {
    const fdn_frame *frame;
    if (walk->calls != NULL) {
        frame = fdn_calls_next(walk);
        if (frame != NULL) return frame;
    }
    while (walk->base != NULL) {
        fdn_frame_return caller;
        uint32_t distance;
        (void)memcpy(&caller, walk->base, sizeof(caller));
        distance = fdn_frame_returned(caller.address);
        if (distance == 0) {
            break;
        }
        walk->base = caller.base;
        if (distance == FDN_FRAME_PASSED) {
            if (walk->linked != NULL &&
                (const char *)walk->linked == walk->base - sizeof(*walk->linked)) {
                (void)fdn_frame_take(walk);
            }
            continue;
        }
        frame = fdn_frame_show(walk, caller.address, distance & FDN_FRAME_DISTANCE, walk->base);
        if (frame != NULL) {
            return frame;
        }
        break;
    }
    walk->base = NULL;
    for (;;) {
        /* C links its own frames after the call that entered it. */
        if (walk->outside != NULL &&
            (walk->linked == NULL || walk->linked->native_boundary >= FDN_FRAME_RECORDED)) {
            frame = fdn_frame_caller(walk);
            if (frame != NULL) {
                return frame;
            }
        }
        if (walk->linked == NULL) {
            return NULL;
        }
        frame = fdn_frame_take(walk);
        if (frame->native_boundary == FDN_FRAME_ENTERED) {
            continue;
        }
        if (frame->native_boundary == FDN_FRAME_STACKED) {
            walk->base = (const char *)frame + sizeof(*frame);
        }
        if (frame->native_boundary == FDN_FRAME_LISTED && frame->function_name != NULL) {
            walk->calls = (const fdn_calls *)(const void *)frame->package_name;
            walk->base = frame->function_name;
        }
        return frame;
    }
}

static const fdn_frame *fdn_frame_first(fdn_frame_walk *walk) {
    walk->linked = fdn_frame_current_slot;
    walk->base = NULL;
    walk->outside = NULL;
    walk->calls = NULL;
#if defined(FDN_FRAME_OUTSIDE)
    /* What C was called from lies above everything that runs now. */
    if ((uintptr_t)fdn_frame_outside_slot > (uintptr_t)__builtin_frame_address(0)) {
        walk->outside = fdn_frame_outside_slot;
    }
#endif
    return fdn_frame_next(walk);
}

typedef struct fdn_frame_copies {
    fdn_frame *frames;
    size_t capacity;
} fdn_frame_copies;

static _Thread_local FDN_RUNTIME_TLS_MODEL fdn_frame_copies fdn_copied_frames;

static void fdn_copied_frames_release(fdn_frame_copies *copies) {
    free(copies->frames);
    copies->frames = NULL;
    copies->capacity = 0;
}

/* Free the copies when the thread ends. */
#if defined(_WIN32)
static INIT_ONCE fdn_copied_frames_once = INIT_ONCE_STATIC_INIT;
static DWORD fdn_copied_frames_key = FLS_OUT_OF_INDEXES;

static void WINAPI fdn_copied_frames_destroy(void *value) {
    if (value != NULL) {
        fdn_copied_frames_release(value);
    }
}

static BOOL CALLBACK fdn_copied_frames_initialize(PINIT_ONCE once, void *parameter,
                                                  void **context) {
    (void)once;
    (void)parameter;
    (void)context;
    fdn_copied_frames_key = FlsAlloc(fdn_copied_frames_destroy);
    return fdn_copied_frames_key != FLS_OUT_OF_INDEXES;
}

static void fdn_copied_frames_keep(fdn_frame_copies *copies) {
    if (!InitOnceExecuteOnce(&fdn_copied_frames_once, fdn_copied_frames_initialize, NULL, NULL) ||
        !FlsSetValue(fdn_copied_frames_key, copies)) {
        fdn_panic_cstr("cannot create the key of the frame copies");
    }
}
#else
static pthread_once_t fdn_copied_frames_once = PTHREAD_ONCE_INIT;
static pthread_key_t fdn_copied_frames_key;

static void fdn_copied_frames_destroy(void *value) {
    fdn_copied_frames_release(value);
}

static void fdn_copied_frames_initialize(void) {
    if (pthread_key_create(&fdn_copied_frames_key, fdn_copied_frames_destroy) != 0) {
        fdn_panic_cstr("cannot create the key of the frame copies");
    }
}

static void fdn_copied_frames_keep(fdn_frame_copies *copies) {
    (void)pthread_once(&fdn_copied_frames_once, fdn_copied_frames_initialize);
    (void)pthread_setspecific(fdn_copied_frames_key, copies);
}
#endif

/* A chain with one frame for every call, for native code that follows it. It lasts until the
   thread asks again. */
static fdn_frame *fdn_frame_copy(void) {
    fdn_frame_copies *copies = &fdn_copied_frames;
    const fdn_frame *frame;
    fdn_frame_walk walk;
    size_t count = 0;
    size_t at = 0;
    for (frame = fdn_frame_first(&walk); frame != NULL; frame = fdn_frame_next(&walk)) {
        count += fdn_frame_count(frame);
    }
    if (count == 0) {
        return NULL;
    }
    if (count > copies->capacity) {
        fdn_frame *frames = realloc(copies->frames, count * sizeof(*frames));
        if (frames == NULL) {
            fdn_panic_cstr("out of memory");
        }
        copies->frames = frames;
        copies->capacity = count;
        fdn_copied_frames_keep(copies);
    }
    for (frame = fdn_frame_first(&walk); frame != NULL; frame = fdn_frame_next(&walk)) {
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
typedef struct fdn_frame_walk {
    const fdn_frame *linked;
} fdn_frame_walk;

static const fdn_frame *fdn_frame_first(fdn_frame_walk *walk) {
    walk->linked = fdn_frame_current_slot;
    return walk->linked;
}

static const fdn_frame *fdn_frame_next(fdn_frame_walk *walk) {
    walk->linked = walk->linked->previous;
    return walk->linked;
}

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
#if defined(FDN_FRAME_OUTSIDE)
    if (fdn_frame_outside_slot != NULL) {
        return fdn_frame_copy();
    }
#endif
    for (frame = fdn_frame_current_slot; frame != NULL; frame = frame->previous) {
        if (frame->native_boundary >= FDN_FRAME_RECORDED) {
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
#if defined(FDN_FRAME_OUTSIDE)
    frame->package_name = fdn_frame_outside_slot;
    frame->native_boundary = FDN_FRAME_NAMED;
    fdn_frame_outside_slot = NULL;
#else
    frame->native_boundary = 1;
#endif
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
#if defined(FDN_FRAME_OUTSIDE)
    if (frame->native_boundary == FDN_FRAME_NAMED) {
        fdn_frame_outside_slot = frame->package_name;
    }
#endif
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
#if defined(FDN_STACK_WATCHED) && defined(__GLIBC__)
/* Defined with the stack watch below; a panic writes what stdout holds before its message. */
static void fdn_stack_save_text(void);
#endif
FDN_PANIC_PATH _Noreturn void fdn_panic(fdn_string message) {
    const fdn_frame *frame;
    fdn_frame_walk walk;
#if defined(FDN_STACK_WATCHED) && defined(__GLIBC__)
    {
        /* A closed pipe raises SIGPIPE, which would end the program by a signal instead of with
           its exit code, so the save runs while SIGPIPE is ignored, and the disposition goes back
           before the message is written. The bytes are cleared one by one so that the compiler
           emits no library call. */
        struct sigaction action;
        struct sigaction previous;
        volatile unsigned char *bytes = (volatile unsigned char *)&action;
        for (size_t index = 0; index < sizeof action; ++index) {
            bytes[index] = 0;
        }
        action.sa_handler = SIG_IGN;
        if (sigaction(SIGPIPE, &action, &previous) == 0) {
            fdn_stack_save_text();
            (void)sigaction(SIGPIPE, &previous, NULL);
        }
    }
#endif
    fputs("foundation panic: ", stderr);
    if (message.data == NULL) {
        fputs("panic", stderr);
    } else if (message.length != 0) {
        (void)fwrite(message.data, 1, message.length, stderr);
    }
    fputc('\n', stderr);
    for (frame = fdn_frame_first(&walk); frame != NULL; frame = fdn_frame_next(&walk)) {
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
#if defined(_WIN32)
    /* _Exit still runs the cleanup of this thread, which would find the values in use and panic. */
    TerminateProcess(GetCurrentProcess(), EXIT_FAILURE);
#endif
    _Exit(EXIT_FAILURE);
}
#endif

#if defined(FDN_STACK_WATCHED)
enum {
    /* The handler has a stack of its own, and no page of it is in use before. */
    FDN_STACK_SPARE = 65536,
    /* How far below the stack pointer code may reach before it moves the pointer. */
    FDN_STACK_REACH = 65536,
};

static _Alignas(16) unsigned char fdn_stack_spare[FDN_STACK_SPARE];
/* One that a thread left for the next. */
static _Atomic(void *) fdn_stack_left;
static bool fdn_stack_watched;
static _Thread_local FDN_RUNTIME_TLS_MODEL uintptr_t fdn_stack_top;

static void fdn_stack_write(int file, const char *data, size_t length) {
    while (length != 0) {
        const ssize_t count = write(file, data, length);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return;
        data += count;
        length -= (size_t)count;
    }
}

/* Writes what stdout holds without a call into stdio, which may be what ran out of stack. What it
   holds is whole at every instruction: a byte counts once it is in there, and as long as the write
   did not happen. Another thread that is at work in there has the lock, and then the text stays. */
static void fdn_stack_save_text(void) {
#if defined(__GLIBC__)
    for (int turn = 0; ftrylockfile(stdout) != 0; ++turn) {
        if (turn == 100000) return;
    }
    if (stdout->_IO_write_ptr > stdout->_IO_write_base) {
        fdn_stack_write(stdout->_fileno, stdout->_IO_write_base,
                        (size_t)(stdout->_IO_write_ptr - stdout->_IO_write_base));
    }
#endif
}

/* No stack is larger, and a stack pointer further from where the thread began is broken. */
#define FDN_STACK_LONGEST (UINT64_C(1) << 36)

/* Whether the access failed because the stack ended: it was at the stack pointer, which went down
   from where this thread began. Everything above the pointer is mapped, and below it the system
   would have let the stack grow. */
static bool fdn_stack_ended(const siginfo_t *info, const ucontext_t *state) {
#if defined(__APPLE__) && defined(__x86_64__)
    const uintptr_t code = (uintptr_t)state->uc_mcontext->__ss.__rip;
    const uintptr_t stack = (uintptr_t)state->uc_mcontext->__ss.__rsp;
#elif defined(__APPLE__)
    const uintptr_t code = (uintptr_t)__darwin_arm_thread_state64_get_pc(state->uc_mcontext->__ss);
    const uintptr_t stack = (uintptr_t)__darwin_arm_thread_state64_get_sp(state->uc_mcontext->__ss);
#elif defined(__x86_64__)
    const uintptr_t code = (uintptr_t)state->uc_mcontext.gregs[REG_RIP];
    const uintptr_t stack = (uintptr_t)state->uc_mcontext.gregs[REG_RSP];
#else
    const uintptr_t code = (uintptr_t)state->uc_mcontext.pc;
    const uintptr_t stack = (uintptr_t)state->uc_mcontext.sp;
#endif
    const uintptr_t at = (uintptr_t)info->si_addr;
    const uintptr_t top = fdn_stack_top;
    return info->si_code > 0 && at != code && at < top && stack < top &&
        top - stack <= FDN_STACK_LONGEST && at + FDN_STACK_REACH >= stack;
}

static void fdn_stack_fault(int number, siginfo_t *info, void *context) {
    static const char message[] = "foundation panic: stack is used up\n";
    if (fdn_stack_ended(info, context)) {
        fdn_stack_save_text();
        fdn_stack_write(STDERR_FILENO, message, sizeof(message) - 1);
        _Exit(EXIT_FAILURE);
    }
    /* Any other access happens again after this and ends the program as it would without us. */
    const struct sigaction standard = {.sa_handler = SIG_DFL};
    (void)sigaction(number, &standard, NULL);
    if (info->si_code <= 0) {
        /* Nothing would happen again after a signal that somebody sent. */
        volatile uintptr_t nowhere = 0;
        *(volatile unsigned char *)nowhere = 0;
    }
}

static bool fdn_stack_handle(int number) {
    struct sigaction previous;
    struct sigaction watch = {.sa_flags = SA_SIGINFO | SA_ONSTACK};
    watch.sa_sigaction = fdn_stack_fault;
    if (sigaction(number, &watch, &previous) != 0) return false;
    if ((previous.sa_flags & SA_SIGINFO) == 0 && previous.sa_handler == SIG_DFL) return true;
    /* A sanitizer or a library was first. */
    (void)sigaction(number, &previous, NULL);
    return false;
}

static void fdn_stack_lend(void *spare) {
    const stack_t own = {.ss_sp = spare, .ss_size = FDN_STACK_SPARE};
    stack_t previous;
    fdn_stack_top = (uintptr_t)__builtin_frame_address(0);
    if (sigaltstack(&own, &previous) == 0 && (previous.ss_flags & SS_DISABLE) == 0) {
        (void)sigaltstack(&previous, NULL);
    }
}

void fdn_stack_watch(void) {
    fdn_stack_watched = fdn_stack_handle(SIGSEGV);
#if defined(__APPLE__)
    fdn_stack_watched = fdn_stack_handle(SIGBUS) || fdn_stack_watched;
#endif
    if (fdn_stack_watched) fdn_stack_lend(fdn_stack_spare);
}

void *fdn_stack_thread_enter(void) {
    if (!fdn_stack_watched) return NULL;
    void *spare = atomic_exchange_explicit(&fdn_stack_left, NULL, memory_order_acquire);
    if (spare == NULL) {
        spare = mmap(NULL, FDN_STACK_SPARE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if (spare == MAP_FAILED) return NULL;
    }
    fdn_stack_lend(spare);
    return spare;
}

void fdn_stack_thread_leave(void *spare) {
    if (spare == NULL) return;
    const stack_t none = {.ss_flags = SS_DISABLE, .ss_size = FDN_STACK_SPARE};
    stack_t current;
    if (sigaltstack(NULL, &current) == 0 && current.ss_sp == spare) (void)sigaltstack(&none, NULL);
    spare = atomic_exchange_explicit(&fdn_stack_left, spare, memory_order_acq_rel);
    if (spare != NULL) (void)munmap(spare, FDN_STACK_SPARE);
}
#else
void fdn_stack_watch(void) {}
#if !defined(FOUNDATION_FREESTANDING)
void *fdn_stack_thread_enter(void) { return NULL; }
void fdn_stack_thread_leave(void *spare) { (void)spare; }
#endif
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

/* The first bytes of a text as a little-endian number, up to eight of them. */
static FDN_ALWAYS_INLINE uint64_t fdn_load_few(const char *data, size_t length) {
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    uint64_t word = 0;
    for (size_t index = 0; index < length; index += 1U) {
        word |= (uint64_t)(unsigned char)data[index] << (8U * index);
    }
    return word;
#else
    if (length == 8U) {
        uint64_t word = 0;
        memcpy(&word, data, sizeof(word));
        return word;
    }
    if (length >= 4U) {
        uint32_t low = 0;
        uint32_t high = 0;
        memcpy(&low, data, sizeof(low));
        memcpy(&high, data + length - 4U, sizeof(high));
        return (uint64_t)low | ((uint64_t)high << (8U * (length - 4U)));
    }
    if (length == 0U) return 0;
    const size_t middle = length >> 1U;
    return (uint64_t)(unsigned char)data[0] |
           ((uint64_t)(unsigned char)data[middle] << (8U * middle)) |
           ((uint64_t)(unsigned char)data[length - 1U] << (8U * (length - 1U)));
#endif
}

int fdn_string_equal(fdn_string left, fdn_string right) {
    const size_t length = left.length;
    if (length != right.length) return 0;
    if (length <= 8U) return fdn_load_few(left.data, length) == fdn_load_few(right.data, length);
    if (length <= 16U) {
        return fdn_load_few(left.data, 8U) == fdn_load_few(right.data, 8U) &&
               fdn_load_few(left.data + length - 8U, 8U) ==
                   fdn_load_few(right.data + length - 8U, 8U);
    }
    return memcmp(left.data, right.data, length) == 0;
}

void fdn_abi_string_concat(fdn_string *result, const fdn_string *left,
                           const fdn_string *right) {
    *result = fdn_string_concat(*left, *right);
}

int fdn_abi_string_equal(const fdn_string *left, const fdn_string *right) {
    return fdn_string_equal(*left, *right);
}

_Static_assert(sizeof(fdn_text) == sizeof(fdn_string) &&
                   offsetof(fdn_text, state) == offsetof(fdn_string, owned),
               "a String takes the same place on both sides of a call");

static inline fdn_text fdn_text_open(char **bytes, size_t length) {
    fdn_text result = {NULL, 0, 0};
    if (length <= FDN_TEXT_INSIDE) {
        result.state = FDN_TEXT_MARK | (length << FDN_TEXT_SHIFT);
        *bytes = NULL;
        return result;
    }
    *bytes = fdn_alloc(length);
    result.data = *bytes;
    result.length = length;
    result.state = 1;
    return result;
}

#if UINTPTR_MAX <= 0xffffffffU
/* Copy up to 11 bytes with two loads of a fixed width that may overlap. */
static inline void fdn_text_fill(fdn_text *value, const char *data, size_t length) {
    char *bytes = (char *)value;
    if (length >= 8U) {
        (void)memcpy(bytes, data, 8U);
        (void)memcpy(bytes + length - 8U, data + length - 8U, 8U);
    } else if (length >= 4U) {
        (void)memcpy(bytes, data, 4U);
        (void)memcpy(bytes + length - 4U, data + length - 4U, 4U);
    } else if (length != 0) {
        bytes[0] = data[0];
        bytes[length / 2U] = data[length / 2U];
        bytes[length - 1U] = data[length - 1U];
    }
}
#else
/* The bytes of a text that a value holds as its three words, with zeros behind them. Whoever reads
   the value next waits for nothing then, as it would for words that were written in pieces. */
static FDN_ALWAYS_INLINE void fdn_text_words(uint64_t words[3], const char *data, size_t length) {
    words[1] = 0;
    words[2] = 0;
    if (length <= 8U) {
        words[0] = fdn_load_few(data, length);
        return;
    }
    words[0] = fdn_load_few(data, 8U);
    const uint64_t last = fdn_load_few(data + length - 8U, 8U);
    if (length <= 16U) {
        words[1] = last >> (8U * (16U - length));
        return;
    }
    words[1] = fdn_load_few(data + 8U, 8U);
    words[2] = last >> (8U * (24U - length));
}

static FDN_ALWAYS_INLINE fdn_text fdn_text_short(const uint64_t words[3], size_t length) {
    const fdn_text result = {(const char *)(uintptr_t)words[0], (size_t)words[1],
                             (size_t)words[2] | FDN_TEXT_MARK | (length << FDN_TEXT_SHIFT)};
    return result;
}
#endif

static FDN_ALWAYS_INLINE fdn_text fdn_text_new(const char *data, size_t length) {
    char *bytes;
#if UINTPTR_MAX > 0xffffffffU
    if (length <= FDN_TEXT_INSIDE) {
        uint64_t words[3];
        fdn_text_words(words, data, length);
        return fdn_text_short(words, length);
    }
    const fdn_text result = fdn_text_open(&bytes, length);
    (void)memcpy(bytes, data, length);
#else
    fdn_text result = fdn_text_open(&bytes, length);
    if (bytes == NULL) {
        fdn_text_fill(&result, data, length);
    } else {
        (void)memcpy(bytes, data, length);
    }
#endif
    return result;
}

fdn_text fdn_text_copy(const char *data, size_t length) {
    return fdn_text_new(data, length);
}

#if defined(__GNUC__) && !defined(__clang__)
/* Folded into the function above, it would be one more call. */
__attribute__((no_icf))
#endif
fdn_text foundation_text_from(const uint8_t *data, uint64_t length) {
    return fdn_text_new((const char *)data, (size_t)length);
}

fdn_text fdn_text_take(fdn_string value) {
    if (value.owned != 0 && value.length <= FDN_TEXT_INSIDE) {
        const fdn_text result = fdn_text_copy(value.data, value.length);
        fdn_dealloc((void *)value.data);
        return result;
    }
    const fdn_text result = {value.data, value.length, value.owned != 0};
    return result;
}

void fdn_text_drop(fdn_text *value) {
    if (value->state == 1) fdn_dealloc((void *)value->data);
    *value = fdn_text_static(NULL, 0);
}

fdn_text fdn_text_concat(const fdn_text *left, const fdn_text *right) {
    const fdn_string first = fdn_text_lend(left);
    const fdn_string second = fdn_text_lend(right);
    char *bytes;
    if (SIZE_MAX - first.length < second.length) {
        fdn_panic_cstr("string length overflow");
    }
#if UINTPTR_MAX > 0xffffffffU
    if (first.length + second.length <= FDN_TEXT_INSIDE) {
        uint64_t words[3];
        uint64_t behind[3];
        const size_t bits = 8U * (first.length % 8U);
        size_t to = first.length / 8U;
        fdn_text_words(words, first.data, first.length);
        if (second.length <= 8U) {
            const uint64_t word = fdn_load_few(second.data, second.length);
            words[to] |= word << bits;
            if (bits != 0 && to != 2U) words[to + 1U] |= word >> (64U - bits);
            return fdn_text_short(words, first.length + second.length);
        }
        fdn_text_words(behind, second.data, second.length);
        for (size_t from = 0; to < 3U; ++from, ++to) {
            words[to] |= behind[from] << bits;
            if (bits != 0 && to != 2U) words[to + 1U] |= behind[from] >> (64U - bits);
        }
        return fdn_text_short(words, first.length + second.length);
    }
#endif
    fdn_text result = fdn_text_open(&bytes, first.length + second.length);
    if (bytes == NULL) bytes = (char *)&result;
    if (first.length != 0) (void)memcpy(bytes, first.data, first.length);
    if (second.length != 0) (void)memcpy(bytes + first.length, second.data, second.length);
    return result;
}

int fdn_text_equal(const fdn_text *left, const fdn_text *right) {
    return fdn_string_equal(fdn_text_lend(left), fdn_text_lend(right));
}

fdn_string fdn_text_give(fdn_text value) {
    if (fdn_text_inside(&value)) {
        const fdn_string lent = fdn_text_lend(&value);
        return fdn_string_concat(lent, fdn_string_static("", 0));
    }
    return fdn_text_lend(&value);
}

FDN_PANIC_PATH void fdn_text_panic(const fdn_text *message) {
    fdn_panic(fdn_text_lend(message));
}

const fdn_string *fdn_abi_text_view(fdn_string *room, const fdn_text *value) {
    return fdn_text_view(room, value);
}

void fdn_abi_text_take(fdn_text *value) {
    fdn_string found;
    (void)memcpy(&found, value, sizeof(found));
    *value = fdn_text_take(found);
}

void fdn_abi_text_give(fdn_text *value) {
    const fdn_string given = fdn_text_give(*value);
    *value = (fdn_text){given.data, given.length, given.owned};
}

void fdn_abi_text_concat(fdn_text *result, const fdn_text *left, const fdn_text *right) {
    *result = fdn_text_concat(left, right);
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

#if defined(FDN_MEMORY_THREAD_CACHE)
/* What a thread allocates from its cache and releases into it. Only the thread writes these, and
   it never releases more than it allocates here: a block from elsewhere counts globally. */
typedef struct fdn_memory_counts {
    atomic_size_t allocated;
    atomic_size_t released;
    struct fdn_memory_counts *next;
    struct fdn_memory_counts **link;
} fdn_memory_counts;

static pthread_mutex_t fdn_memory_counts_mutex = PTHREAD_MUTEX_INITIALIZER;
static fdn_memory_counts *fdn_memory_counts_first;

static void fdn_memory_counts_lock(void) {
    if (pthread_mutex_lock(&fdn_memory_counts_mutex) != 0) fdn_panic_cstr("mutex lock failed");
}

static void fdn_memory_counts_unlock(void) {
    if (pthread_mutex_unlock(&fdn_memory_counts_mutex) != 0) {
        fdn_panic_cstr("mutex unlock failed");
    }
}

static void fdn_memory_counts_enter(fdn_memory_counts *counts) {
    fdn_memory_counts_lock();
    counts->next = fdn_memory_counts_first;
    counts->link = &fdn_memory_counts_first;
    if (counts->next != NULL) counts->next->link = &counts->next;
    fdn_memory_counts_first = counts;
    fdn_memory_counts_unlock();
}

static void fdn_memory_counts_leave(fdn_memory_counts *counts) {
    const size_t allocated = atomic_load_explicit(&counts->allocated, memory_order_relaxed);
    const size_t released = atomic_load_explicit(&counts->released, memory_order_relaxed);
    fdn_memory_counts_lock();
    atomic_fetch_add_explicit(&fdn_allocation_count, allocated, memory_order_relaxed);
    atomic_fetch_add_explicit(&fdn_deallocation_count, released, memory_order_acq_rel);
    atomic_store_explicit(&counts->allocated, 0, memory_order_relaxed);
    atomic_store_explicit(&counts->released, 0, memory_order_relaxed);
    *counts->link = counts->next;
    if (counts->next != NULL) counts->next->link = counts->link;
    fdn_memory_counts_unlock();
}

static size_t fdn_memory_allocated(void) {
    size_t total = atomic_load_explicit(&fdn_allocation_count, memory_order_relaxed);
    const fdn_memory_counts *counts = fdn_memory_counts_first;
    for (; counts != NULL; counts = counts->next) {
        total += atomic_load_explicit(&counts->allocated, memory_order_relaxed);
    }
    return total;
}

static size_t fdn_memory_released(void) {
    size_t total = atomic_load_explicit(&fdn_deallocation_count, memory_order_acquire);
    const fdn_memory_counts *counts = fdn_memory_counts_first;
    for (; counts != NULL; counts = counts->next) {
        total += atomic_load_explicit(&counts->released, memory_order_acquire);
    }
    return total;
}

/* The global counters alone can show more releases than allocations. */
FDN_COLD_PATH static bool fdn_memory_covered(void) {
    fdn_memory_counts_lock();
    const size_t released = fdn_memory_released();
    const bool covered = released <= fdn_memory_allocated();
    fdn_memory_counts_unlock();
    return covered;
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
    if (FDN_LIKELY(released < atomic_load_explicit(&fdn_allocation_count, memory_order_relaxed))) {
        return true;
    }
#if defined(FDN_MEMORY_THREAD_CACHE)
    return fdn_memory_covered();
#else
    return false;
#endif
#endif
}

#if !defined(FOUNDATION_FREESTANDING)
enum { FDN_CACHE_LINE = 64, FDN_LARGE_BLOCK = 4096, FDN_HUGE_BLOCK = 4194304,
       FDN_PAGE_STEP = 65536 };

/* The size to ask the C library for. A large block of whole pages has a part of itself on the last
   page of its mapping, whatever the library adds in front of it. The step holds whole pages of
   every size. A sanitizer needs the exact end. */
static size_t fdn_block_room(size_t size) {
#if defined(__linux__) && !defined(FDN_MEMORY_SANITIZED)
    if (size >= FDN_HUGE_BLOCK && size <= SIZE_MAX - FDN_PAGE_STEP) {
        return (size + FDN_PAGE_STEP - 1) / FDN_PAGE_STEP * FDN_PAGE_STEP;
    }
#endif
    return size;
}

/* Many systems hand out huge pages only on request. A new block then costs one fault for each 2 MB
   instead of one for each 4 KB. A system without them refuses, and nothing changes. The request
   covers every page with a part of the block: a mapping with two kinds of pages cannot move, and
   realloc would copy it.
   A large block of which a program uses few places takes more memory and time with them, so only
   blocks that grow ask, and those of programs that say they will fill them. */
static void *fdn_block_advise(void *value, size_t size) {
#if defined(__linux__) && defined(MADV_HUGEPAGE)
    if (value != NULL && size >= FDN_HUGE_BLOCK) {
        const uintptr_t page = (uintptr_t)sysconf(_SC_PAGESIZE);
        const uintptr_t start = (uintptr_t)value / page * page;
        const uintptr_t end = ((uintptr_t)value + size + page - 1) / page * page;
        const int error = errno;
        (void)madvise((void *)start, end - start, MADV_HUGEPAGE);
        errno = error;
    }
#else
    (void)size;
#endif
    return value;
}

/* malloc starts a large block 16 bytes into a line, and then half of the vectors in it lie on two
   lines. free takes both kinds of blocks. */
static void *fdn_block_alloc(size_t size) {
#if defined(__linux__)
    if (size >= FDN_LARGE_BLOCK) {
        void *value;
        return posix_memalign(&value, FDN_CACHE_LINE, size) == 0 ? value : NULL;
    }
#endif
    return malloc(size == 0 ? 1 : size);
}

/* The C library gives a large block back to the system as soon as it is free, and asks for zeroed
   pages again when the next one comes. Work that is done many times spends half its time there. It
   keeps up to this much from the first large block on. Larger blocks still go straight back. */
enum { FDN_KEPT_FROM = 65536, FDN_KEPT_BYTES = 32 * 1024 * 1024 };

static void fdn_memory_keep(size_t size) {
#if defined(__GLIBC__)
    static _Atomic bool kept = false;
    if (size < FDN_KEPT_FROM || atomic_load_explicit(&kept, memory_order_relaxed) ||
        atomic_exchange_explicit(&kept, true, memory_order_relaxed)) {
        return;
    }
    /* What the user of the program asked for stays. */
    if (getenv("MALLOC_TRIM_THRESHOLD_") != NULL || getenv("MALLOC_MMAP_THRESHOLD_") != NULL ||
        getenv("GLIBC_TUNABLES") != NULL) {
        return;
    }
    (void)mallopt(M_MMAP_THRESHOLD, FDN_KEPT_BYTES);
    (void)mallopt(M_TRIM_THRESHOLD, FDN_KEPT_BYTES);
#else
    (void)size;
#endif
}

/* realloc keeps the place in the line only while the block stays where it is. The way of the small
   blocks has no use for what this keeps on the stack. */
FDN_COLD_PATH static void *fdn_block_resize(void *value, size_t previous, size_t size) {
    fdn_memory_keep(size);
    const bool grows = fdn_block_room(size) > fdn_block_room(previous);
    if (size > previous) size = fdn_block_room(size);
    void *moved = realloc(value, size);
#if defined(__linux__)
    if (moved != NULL && size >= FDN_LARGE_BLOCK && (uintptr_t)moved % FDN_CACHE_LINE != 0) {
        void *placed = fdn_block_alloc(size);
        if (placed != NULL) {
            /* The copy takes the first pages, so the request comes before it. */
            if (grows) (void)fdn_block_advise(placed, size);
            (void)memcpy(placed, moved, previous < size ? previous : size);
            free(moved);
            return placed;
        }
    }
#endif
    return grows ? fdn_block_advise(moved, size) : moved;
}
#endif

#if defined(__linux__) && defined(FDN_MEMORY_THREAD_CACHE) && UINTPTR_MAX > 0xffffffffU
#define FDN_MEMORY_FIELD 1
/* Small blocks are cut from one range of addresses that the process takes once and never gives
   back. A run of the range holds blocks of one class, so the place of a block tells its class and
   nobody asks the C library. The system gives memory to a page of the range when a block on it is
   first written. Where the range cannot be had, every block comes from malloc as before. */
enum { FDN_FIELD_RUN_SHIFT = 16, FDN_FIELD_CLASSES = 64 };
#define FDN_FIELD_BYTES ((size_t)1 << 36)
#define FDN_FIELD_RUN ((size_t)1 << FDN_FIELD_RUN_SHIFT)
/* No block of a program lies in the upper half of the addresses. */
#define FDN_FIELD_CLOSED ((uintptr_t)1 << 63)

typedef struct fdn_field_run {
    char *next;
    char *end;
} fdn_field_run;

/* The released blocks of a class that no thread keeps, each with the next one in its first word. */
typedef struct fdn_field_spare {
    atomic_flag busy;
    _Atomic(void *) first;
} fdn_field_spare;

/* The never assigned tail of a run. Its descriptor fits in the first block, whose class has at
   least 32 bytes. The following pointer is read before that block goes back to the program. */
typedef struct fdn_field_rest {
    char *next;
    char *end;
    struct fdn_field_rest *following;
} fdn_field_rest;

_Static_assert(sizeof(fdn_field_rest) <= 32U, "a rest descriptor fits in the smallest block");

typedef struct fdn_field_rest_spare {
    atomic_flag busy;
    _Atomic(fdn_field_rest *) first;
} fdn_field_rest_spare;

static _Atomic(uintptr_t) fdn_field_base = FDN_FIELD_CLOSED;
static uint8_t *fdn_field_kinds;
static _Atomic(uintptr_t) fdn_field_used;
static _Atomic(uintptr_t) fdn_field_shown;
static pthread_once_t fdn_field_once = PTHREAD_ONCE_INIT;
static fdn_field_spare fdn_field_spares[FDN_FIELD_CLASSES];
static fdn_field_rest_spare fdn_field_rest_spares[FDN_FIELD_CLASSES];
static _Thread_local FDN_RUNTIME_TLS_MODEL fdn_field_run fdn_field_runs[FDN_FIELD_CLASSES];

static bool fdn_blocks_may_stay(void);
FDN_COLD_PATH static bool fdn_memory_cache_register(void);

static FDN_ALWAYS_INLINE bool fdn_field_holds(const void *value) {
    return (uintptr_t)value - atomic_load_explicit(&fdn_field_base, memory_order_relaxed) <
        FDN_FIELD_BYTES;
}

/* The class of a block of the range. */
static FDN_ALWAYS_INLINE size_t fdn_field_kind(const void *value) {
    const uintptr_t at =
        (uintptr_t)value - atomic_load_explicit(&fdn_field_base, memory_order_relaxed);
    return (size_t)fdn_field_kinds[at >> FDN_FIELD_RUN_SHIFT] - 1U;
}

/* A crash report writes every page that a mapping could hold, also the ones that nothing touched,
   so only the part of the range that is in use belongs to it. The part at least doubles, and it
   ends where a huge page does, which could not lie on both sides. */
static void fdn_field_show(uintptr_t base, uintptr_t end) {
#if defined(MADV_DODUMP)
    uintptr_t shown = atomic_load_explicit(&fdn_field_shown, memory_order_relaxed);
    while (end > shown) {
        const uintptr_t huge = (uintptr_t)1 << 21;
        uintptr_t next = ((base + end * 2U + huge - 1U) & ~(huge - 1U)) - base;
        if (next > FDN_FIELD_BYTES) next = FDN_FIELD_BYTES;
        if (atomic_compare_exchange_weak_explicit(&fdn_field_shown, &shown, next,
                                                  memory_order_relaxed, memory_order_relaxed)) {
            const int error = errno;
            (void)madvise((void *)(base + shown), next - shown, MADV_DODUMP);
            errno = error;
            return;
        }
    }
#else
    (void)base;
    (void)end;
#endif
}

static void fdn_field_open(void) {
    /* A program that looks for misused memory has to see every block, and the range of an object
       that the process unloads would stay behind. */
    if (!fdn_blocks_may_stay()) return;
    const int flags = MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE;
    void *kinds = mmap(NULL, FDN_FIELD_BYTES >> FDN_FIELD_RUN_SHIFT, PROT_READ | PROT_WRITE, flags,
                       -1, 0);
    if (kinds == MAP_FAILED) return;
    void *range = mmap(NULL, FDN_FIELD_BYTES, PROT_READ | PROT_WRITE, flags, -1, 0);
    if (range == MAP_FAILED) {
        (void)munmap(kinds, FDN_FIELD_BYTES >> FDN_FIELD_RUN_SHIFT);
        return;
    }
#if defined(MADV_DONTDUMP)
    const int error = errno;
    (void)madvise(range, FDN_FIELD_BYTES, MADV_DONTDUMP);
    errno = error;
#endif
    fdn_field_kinds = kinds;
    atomic_store_explicit(&fdn_field_base, (uintptr_t)range, memory_order_release);
}

/* A block that another thread released, the first one of a saved rest, or the first one of a new
   run. */
FDN_COLD_PATH static void *fdn_field_more(size_t bin, size_t stride) {
    if (pthread_once(&fdn_field_once, fdn_field_open) != 0) return NULL;
    const uintptr_t base = atomic_load_explicit(&fdn_field_base, memory_order_acquire);
    if (base == FDN_FIELD_CLOSED) return NULL;
    /* A run without its thread destructor would lose the rest at the exit. */
    if (!fdn_memory_cache_register()) return NULL;
    fdn_field_spare *spare = &fdn_field_spares[bin];
    if (atomic_load_explicit(&spare->first, memory_order_relaxed) != NULL) {
        while (atomic_flag_test_and_set_explicit(&spare->busy, memory_order_acquire)) {}
        void **found = atomic_load_explicit(&spare->first, memory_order_relaxed);
        if (found != NULL) atomic_store_explicit(&spare->first, found[0], memory_order_relaxed);
        atomic_flag_clear_explicit(&spare->busy, memory_order_release);
        if (found != NULL) {
            found[1] = NULL;
            return found;
        }
    }
    fdn_field_rest_spare *rest_spare = &fdn_field_rest_spares[bin];
    char *rested = NULL;
    if (atomic_load_explicit(&rest_spare->first, memory_order_relaxed) != NULL) {
        while (atomic_flag_test_and_set_explicit(&rest_spare->busy, memory_order_acquire)) {}
        fdn_field_rest *rest = atomic_load_explicit(&rest_spare->first, memory_order_relaxed);
        if (rest != NULL) {
            rested = rest->next;
            char *end = rest->end;
            atomic_store_explicit(&rest_spare->first, rest->following, memory_order_relaxed);
            fdn_field_run *run = &fdn_field_runs[bin];
            run->next = rested + stride;
            run->end = end;
            ((void **)rested)[1] = NULL;
        }
        atomic_flag_clear_explicit(&rest_spare->busy, memory_order_release);
        if (rested != NULL) return rested;
    }
    const uintptr_t at = atomic_fetch_add_explicit(&fdn_field_used, FDN_FIELD_RUN,
                                                   memory_order_relaxed);
    if (at >= FDN_FIELD_BYTES) {
        atomic_store_explicit(&fdn_field_used, FDN_FIELD_BYTES, memory_order_relaxed);
        return NULL;
    }
    if (at + FDN_FIELD_RUN > atomic_load_explicit(&fdn_field_shown, memory_order_relaxed)) {
        fdn_field_show(base, at + FDN_FIELD_RUN);
    }
    fdn_field_kinds[at >> FDN_FIELD_RUN_SHIFT] = (uint8_t)(bin + 1U);
    fdn_field_run *run = &fdn_field_runs[bin];
    run->next = (char *)(base + at) + stride;
    run->end = (char *)(base + at) + FDN_FIELD_RUN;
    return (void *)(base + at);
}

/* The bytes of a class and the word that malloc would put before them. */
static FDN_ALWAYS_INLINE size_t fdn_field_stride(size_t bin) { return 32U + 16U * bin; }

/* The next block of the run of a class, or null when it is used up. */
static FDN_ALWAYS_INLINE void *fdn_field_cut(size_t bin) {
    fdn_field_run *run = &fdn_field_runs[bin];
    const size_t stride = fdn_field_stride(bin);
    if (!FDN_LIKELY((size_t)(run->end - run->next) >= stride)) return NULL;
    void *value = run->next;
    run->next += stride;
    return value;
}

/* A new block of a class, or null where the range cannot give one. */
static FDN_ALWAYS_INLINE void *fdn_field_take(size_t bin) {
    void *value = fdn_field_cut(bin);
    return FDN_LIKELY(value != NULL) ? value : fdn_field_more(bin, fdn_field_stride(bin));
}

/* Leave a block of the range to whichever thread asks for its class next. */
FDN_COLD_PATH static void fdn_field_spare_put(void *value) {
    fdn_field_spare *spare = &fdn_field_spares[fdn_field_kind(value)];
    void **block = value;
    while (atomic_flag_test_and_set_explicit(&spare->busy, memory_order_acquire)) {}
    block[0] = atomic_load_explicit(&spare->first, memory_order_relaxed);
    atomic_store_explicit(&spare->first, value, memory_order_relaxed);
    atomic_flag_clear_explicit(&spare->busy, memory_order_release);
}

/* Save only the part that no allocation has ever held. A shorter tail cannot hold a whole block
   and stays unused. Clearing the thread run first prevents a second donation of the same range. */
FDN_COLD_PATH static void fdn_field_rest_give(size_t bin) {
    fdn_field_run *run = &fdn_field_runs[bin];
    char *next = run->next;
    char *end = run->end;
    run->next = NULL;
    run->end = NULL;
    if (next == NULL || end == NULL || (size_t)(end - next) < fdn_field_stride(bin)) return;
    fdn_field_rest *rest = (void *)next;
    rest->next = next;
    rest->end = end;
    fdn_field_rest_spare *spare = &fdn_field_rest_spares[bin];
    while (atomic_flag_test_and_set_explicit(&spare->busy, memory_order_acquire)) {}
    rest->following = atomic_load_explicit(&spare->first, memory_order_relaxed);
    atomic_store_explicit(&spare->first, rest, memory_order_relaxed);
    atomic_flag_clear_explicit(&spare->busy, memory_order_release);
}

FDN_COLD_PATH static void fdn_field_runs_release(void) {
    for (size_t bin = 0; bin < FDN_FIELD_CLASSES; ++bin) fdn_field_rest_give(bin);
}
#endif

#if !defined(FOUNDATION_FREESTANDING)
/* Give a block back to where it came from. */
static void fdn_block_free(void *value) {
#if defined(FDN_MEMORY_FIELD)
    if (fdn_field_holds(value)) {
        fdn_field_spare_put(value);
        return;
    }
#endif
    free(value);
}
#endif

static int32_t fdn_try_alloc_fresh(size_t size, void **result) {
#if defined(FOUNDATION_FREESTANDING)
    void *value = fdn_hook_alloc(size == 0 ? 1 : size);
#else
    void *value = fdn_block_alloc(size);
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

fdn_text *fdn_text_arguments(int32_t argc, char **argv, size_t *count) {
    fdn_string *values = fdn_program_arguments(argc, argv, count);
    for (size_t index = 0; index < *count; ++index) {
        fdn_text *place = (fdn_text *)(void *)&values[index];
        const fdn_text argument = {values[index].data, values[index].length, 0};
        (void)memcpy(place, &argument, sizeof(argument));
    }
    return (fdn_text *)(void *)values;
}
#endif

static void fdn_dealloc_fresh(void *value) {
    if (!fdn_record_deallocation()) {
        fdn_panic_cstr("allocation counter underflow");
    }
#if defined(FOUNDATION_FREESTANDING)
    fdn_hook_free(value);
#else
    fdn_block_free(value);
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
    if (box->drop != NULL) FDN_ENTER_GENERATED(box->drop(box->environment));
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

/* A lock for a few instructions that never wait inside: one word in the memory it guards. Zero is
   free. */
void foundation_runtime_lock_enter(uint64_t *word) {
#if defined(_WIN32) && !defined(FOUNDATION_FREESTANDING)
    while (InterlockedExchange64((volatile LONG64 *)word, 1) != 0) (void)SwitchToThread();
#else
    while (__atomic_exchange_n(word, 1, __ATOMIC_ACQUIRE) != 0) {
#if !defined(FOUNDATION_FREESTANDING)
        (void)sched_yield();
#endif
    }
#endif
}

void foundation_runtime_lock_leave(uint64_t *word) {
#if defined(_WIN32) && !defined(FOUNDATION_FREESTANDING)
    (void)InterlockedExchange64((volatile LONG64 *)word, 0);
#else
    __atomic_store_n(word, 0, __ATOMIC_RELEASE);
#endif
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
    if (shared->drop != NULL) FDN_ENTER_GENERATED(shared->drop(shared->environment));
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
    for (unsigned index = 0; index < FDN_BYTE_CACHE_COUNT; ++index) {
        if (pending[index] != NULL) fdn_block_free(pending[index]);
    }
}

/* Whether the loader keeps the object of this map until the process ends. */
static bool fdn_runtime_stays_loaded(const struct link_map *map) {
    for (const ElfW(Dyn) *entry = map->l_ld; entry->d_tag != DT_NULL; ++entry) {
        if (entry->d_tag == DT_FLAGS_1) return (entry->d_un.d_val & DF_1_NODELETE) != 0;
    }
    return false;
}

/* The loader lists the program itself before every other object. */
static int fdn_runtime_in_program(struct dl_phdr_info *program, size_t size, void *result) {
    const uintptr_t at = (uintptr_t)&fdn_byte_cache_key;
    (void)size;
    for (size_t index = 0; index < program->dlpi_phnum; ++index) {
        const ElfW(Phdr) *part = &program->dlpi_phdr[index];
        if (part->p_type == PT_LOAD &&
            at - (uintptr_t)(program->dlpi_addr + part->p_vaddr) < part->p_memsz) {
            *(bool *)result = true;
        }
    }
    return 1;
}

static pthread_once_t fdn_runtime_once = PTHREAD_ONCE_INIT;
static bool fdn_runtime_permanent;
static bool fdn_runtime_watched;

static void fdn_runtime_look(void) {
    Dl_info info;
    void *map = NULL;
    (void)dl_iterate_phdr(fdn_runtime_in_program, &fdn_runtime_permanent);
    if (!fdn_runtime_permanent) {
        fdn_runtime_permanent =
            dladdr1(&fdn_byte_cache_key, &info, &map, RTLD_DL_LINKMAP) != 0 &&
            fdn_runtime_stays_loaded(map);
    }
    fdn_runtime_watched = dlsym(RTLD_DEFAULT, "__asan_init") != NULL;
}

/* A destructor registered by an unloadable shared object could outlive its code. */
static bool fdn_runtime_is_permanent(void) {
    return pthread_once(&fdn_runtime_once, fdn_runtime_look) == 0 && fdn_runtime_permanent;
}

#if defined(FDN_MEMORY_THREAD_CACHE)
/* A program that looks for misused memory has to see every block. */
static bool fdn_blocks_may_stay(void) {
    return fdn_runtime_is_permanent() && !fdn_runtime_watched;
}
#endif

static void fdn_byte_cache_init(void) {
    fdn_byte_cache_available = fdn_runtime_is_permanent() &&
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

/* The classes follow the blocks of malloc, which hold 24 bytes and then 16 more each. */
enum {
    FDN_MEMORY_STEP = 16,
    FDN_MEMORY_CLASSES = 64,
    FDN_MEMORY_SMALLEST = 24,
    FDN_MEMORY_LARGEST = FDN_MEMORY_SMALLEST + FDN_MEMORY_STEP * (FDN_MEMORY_CLASSES - 1),
    /* The bytes of released blocks that a thread keeps at first, and at most. */
    FDN_MEMORY_ROOM = 64 * 1024 * 1024,
    FDN_MEMORY_ROOM_LIMIT = 1024 * 1024 * 1024,
};

static inline size_t fdn_memory_class(size_t size) {
    return size <= FDN_MEMORY_SMALLEST
        ? 0 : (size - FDN_MEMORY_SMALLEST + FDN_MEMORY_STEP - 1) / FDN_MEMORY_STEP;
}

static inline size_t fdn_memory_capacity(size_t bin) {
    return FDN_MEMORY_SMALLEST + FDN_MEMORY_STEP * bin;
}

#if defined(FDN_MEMORY_THREAD_CACHE)
/* A released block says so in its second word. No value that a program stores there is the
   complement of its own address, and if one is, the block is only looked up in the cache. */
typedef struct fdn_memory_block {
    void *data;
    uintptr_t mark;
} fdn_memory_block;

/* The released blocks of one class: the last one, which the next request takes without a detour,
   and a stack of the others that grows towards its end. The lowest place of a stack in use holds
   a null pointer, and a shelf without blocks has no last one. */
typedef struct fdn_memory_shelf {
    void *last;
    void **top;
    void **end;
} fdn_memory_shelf;

/* The room is what the shelves of the thread may still add to their length, in bytes of blocks,
   and zero until the thread has registered its cache. Blocks that found no room are refused.
   When the thread asks for new ones after that, it could have used them, and the cache grows by
   as much. The code of a program reaches the shelves and the first two counts by their place. */
typedef struct fdn_memory_cache {
    fdn_memory_shelf shelves[FDN_MEMORY_CLASSES];
    fdn_memory_counts counts;
    size_t room;
    size_t limit;
    size_t refused;
    bool registered;
    /* The first place of each shelf, and how many it has memory for. */
    void **bases[FDN_MEMORY_CLASSES];
    size_t places[FDN_MEMORY_CLASSES];
} fdn_memory_cache;

_Static_assert(sizeof(fdn_memory_shelf) == 3U * sizeof(void *) &&
                   offsetof(fdn_memory_cache, counts) ==
                       FDN_MEMORY_CLASSES * sizeof(fdn_memory_shelf) &&
                   offsetof(fdn_memory_counts, released) == sizeof(void *),
               "the compiler knows the layout of the cache");

/* Every cached block came from malloc, so another runtime or thread may free it. */
extern FDN_FRAME_SLOT_VISIBILITY _Thread_local FDN_RUNTIME_TLS_MODEL
    fdn_memory_cache fdn_cached_memory;
_Thread_local FDN_RUNTIME_TLS_MODEL fdn_memory_cache fdn_cached_memory;
static pthread_once_t fdn_memory_cache_once = PTHREAD_ONCE_INIT;
static pthread_key_t fdn_memory_cache_key;
static bool fdn_memory_cache_available;

static inline uintptr_t fdn_memory_mark(const void *value) { return ~(uintptr_t)value; }

static void fdn_memory_cache_destroy(void *context) {
    fdn_memory_cache *cache = context;
    fdn_memory_counts_leave(&cache->counts);
    cache->registered = false;
    cache->room = 0;
    for (size_t bin = 0; bin < FDN_MEMORY_CLASSES; ++bin) {
        void **base = cache->bases[bin];
        void **top = cache->shelves[bin].top;
        fdn_memory_block *block = cache->shelves[bin].last;
        cache->shelves[bin] = (fdn_memory_shelf){0};
        cache->bases[bin] = NULL;
        cache->places[bin] = 0;
        while (block != NULL) {
            fdn_memory_block *next = *--top;
            block->mark = 0;
            fdn_block_free(block);
            block = next;
        }
        free(base);
    }
#if defined(FDN_MEMORY_FIELD)
    /* Released blocks go to their own list first; only then the unused run rests are shared. */
    fdn_field_runs_release();
#endif
}

static void fdn_memory_cache_init(void) {
    /* A program that looks for misused memory has to see every release. */
    fdn_memory_cache_available = fdn_blocks_may_stay() &&
        pthread_key_create(&fdn_memory_cache_key, fdn_memory_cache_destroy) == 0;
}

FDN_COLD_PATH static bool fdn_memory_cache_register(void) {
    if (fdn_cached_memory.registered) return true;
    if (pthread_once(&fdn_memory_cache_once, fdn_memory_cache_init) != 0 ||
        !fdn_memory_cache_available ||
        pthread_setspecific(fdn_memory_cache_key, &fdn_cached_memory) != 0) {
        return false;
    }
    fdn_memory_counts_enter(&fdn_cached_memory.counts);
    fdn_cached_memory.registered = true;
    fdn_cached_memory.room = FDN_MEMORY_ROOM;
    fdn_cached_memory.limit = FDN_MEMORY_ROOM;
    return true;
}

/* Make a full shelf up to twice as long, as far as there is room. */
FDN_COLD_PATH static bool fdn_memory_shelf_grow(fdn_memory_cache *cache, size_t bin) {
    enum { FDN_FIRST_PLACES = 16 };
    fdn_memory_shelf *shelf = &cache->shelves[bin];
    void **base = cache->bases[bin];
    const size_t held = base == NULL ? 0 : (size_t)(shelf->top - base);
    const size_t most = cache->room / fdn_memory_capacity(bin);
    size_t more = held < FDN_FIRST_PLACES ? (size_t)FDN_FIRST_PLACES : held;
    if (more > most) more = most;
    if (more == 0) return false;
    if (held + more > cache->places[bin]) {
        void **moved = realloc(base, (held + more) * sizeof(*moved));
        if (moved == NULL) return false;
        base = moved;
        cache->bases[bin] = base;
        cache->places[bin] = held + more;
        shelf->top = base + held;
    }
    shelf->end = base + held + more;
    cache->room -= more * fdn_memory_capacity(bin);
    return true;
}

/* Take the empty places of the other shelves back, and return what they stood for. */
static size_t fdn_memory_shelves_trim(fdn_memory_cache *cache, size_t wanted) {
    size_t bytes = 0;
    for (size_t bin = 0; bin < FDN_MEMORY_CLASSES; ++bin) {
        fdn_memory_shelf *shelf = &cache->shelves[bin];
        if (bin == wanted) continue;
        bytes += (size_t)(shelf->end - shelf->top) * fdn_memory_capacity(bin);
        shelf->end = shelf->top;
    }
    cache->room += bytes;
    return bytes;
}

/* Put a block on a shelf that has a place for it. */
static inline void fdn_memory_shelve(fdn_memory_shelf *shelf, fdn_memory_block *block) {
    void **top = shelf->top;
    block->mark = fdn_memory_mark(block);
    *top = shelf->last;
    shelf->last = block;
    shelf->top = top + 1;
}

/* Let the last block of a shelf go to the program. */
static inline void fdn_memory_unshelve(fdn_memory_shelf *shelf, fdn_memory_block *block) {
    void **top = shelf->top - 1;
    shelf->last = *top;
    shelf->top = top;
    block->mark = 0;
}

static FDN_ALWAYS_INLINE void fdn_memory_count_allocation(fdn_memory_cache *cache) {
    const size_t allocated = atomic_load_explicit(&cache->counts.allocated, memory_order_relaxed);
    atomic_store_explicit(&cache->counts.allocated, allocated + 1, memory_order_relaxed);
}

/* A block of the cache, or null. */
static FDN_ALWAYS_INLINE void *fdn_memory_take(size_t bin) {
    fdn_memory_cache *cache = &fdn_cached_memory;
    fdn_memory_block *block = cache->shelves[bin].last;
    if (!FDN_LIKELY(block != NULL)) return NULL;
    fdn_memory_count_allocation(cache);
    fdn_memory_unshelve(&cache->shelves[bin], block);
    return block;
}

/* A block of the cache or the next one of the run, or null. */
static FDN_ALWAYS_INLINE void *fdn_memory_quick(size_t bin) {
    void *value = fdn_memory_take(bin);
#if defined(FDN_MEMORY_FIELD)
    if (value != NULL || !fdn_cached_memory.registered || fdn_cached_memory.refused != 0) {
        return value;
    }
    value = fdn_field_cut(bin);
    if (FDN_LIKELY(value != NULL)) fdn_memory_count_allocation(&fdn_cached_memory);
#endif
    return value;
}

FDN_COLD_PATH static bool fdn_memory_cached(size_t bin, const void *value) {
    void **place = fdn_cached_memory.shelves[bin].top;
    const void *block = fdn_cached_memory.shelves[bin].last;
    while (block != NULL && block != value) block = *--place;
    return block != NULL;
}

/* Double releases, a full shelf, blocks that the thread did not take from its cache and the first
   release of a thread. */
FDN_COLD_PATH static void fdn_memory_put_slow(void *value, size_t bin) {
    fdn_memory_block *block = value;
    fdn_memory_shelf *shelf = &fdn_cached_memory.shelves[bin];
    if (block->mark == fdn_memory_mark(value) && fdn_memory_cached(bin, value)) {
        fdn_panic_cstr("memory released twice");
    }
    if (fdn_memory_cache_register()) {
        if (shelf->top != shelf->end || fdn_memory_shelf_grow(&fdn_cached_memory, bin)) {
            if (!fdn_record_deallocation()) fdn_panic_cstr("allocation counter underflow");
            fdn_memory_shelve(shelf, block);
            return;
        }
        if (fdn_cached_memory.refused < FDN_MEMORY_ROOM_LIMIT) {
            fdn_cached_memory.refused += fdn_memory_capacity(bin);
        }
    }
    fdn_dealloc_fresh(value);
}

static FDN_ALWAYS_INLINE void fdn_memory_put(void *value, size_t bin) {
    fdn_memory_block *block = value;
    fdn_memory_cache *cache = &fdn_cached_memory;
    fdn_memory_shelf *shelf = &cache->shelves[bin];
    const size_t released = atomic_load_explicit(&cache->counts.released, memory_order_relaxed);
    if (FDN_LIKELY(block->mark != fdn_memory_mark(value) && shelf->top != shelf->end &&
                   released !=
                       atomic_load_explicit(&cache->counts.allocated, memory_order_relaxed))) {
        /* Whoever reads this count has to see the allocation too. */
        atomic_store_explicit(&cache->counts.released, released + 1, memory_order_release);
        fdn_memory_shelve(shelf, block);
        return;
    }
    fdn_memory_put_slow(value, bin);
}
#elif !defined(_WIN32) && !defined(FOUNDATION_FREESTANDING)
/* The code of a program looks here first, and finds nothing. */
struct fdn_memory_shelves {
    void *places[3 * FDN_MEMORY_CLASSES];
    size_t counts[2];
};
extern FDN_FRAME_SLOT_VISIBILITY _Thread_local FDN_RUNTIME_TLS_MODEL
    struct fdn_memory_shelves fdn_cached_memory;
_Thread_local FDN_RUNTIME_TLS_MODEL struct fdn_memory_shelves fdn_cached_memory;
#endif

FDN_COLD_PATH static int32_t fdn_memory_allocate_slow(size_t size, void **result) {
    if (size <= FDN_MEMORY_LARGEST) {
        const size_t bin = fdn_memory_class(size);
        size = fdn_memory_capacity(bin);
#if defined(FDN_MEMORY_THREAD_CACHE)
        if (fdn_cached_memory.refused != 0) {
            const size_t found = fdn_memory_shelves_trim(&fdn_cached_memory, bin);
            const size_t left = FDN_MEMORY_ROOM_LIMIT - fdn_cached_memory.limit;
            size_t more = fdn_cached_memory.refused > found ? fdn_cached_memory.refused - found : 0;
            if (more > left) more = left;
            fdn_cached_memory.limit += more;
            fdn_cached_memory.room += more;
            fdn_cached_memory.refused = 0;
        }
#endif
#if defined(FDN_MEMORY_FIELD)
        void *cut = fdn_field_take(bin);
        if (FDN_LIKELY(cut != NULL)) {
            /* A thread that counts its own blocks can take them back without asking again. */
            if (fdn_memory_cache_register()) {
                fdn_memory_count_allocation(&fdn_cached_memory);
            } else if (!fdn_record_allocation()) {
                return FDN_ALLOCATION_OVERFLOW;
            }
            *result = cut;
            return FDN_ALLOCATION_OK;
        }
#endif
    }
#if !defined(FOUNDATION_FREESTANDING)
    fdn_memory_keep(size);
#endif
    return fdn_try_alloc_fresh(size, result);
}

static FDN_ALWAYS_INLINE int32_t fdn_memory_try_allocate(size_t size, void **result) {
#if defined(FDN_MEMORY_THREAD_CACHE)
    if (FDN_LIKELY(size <= FDN_MEMORY_LARGEST)) {
        void *cached = fdn_memory_quick(fdn_memory_class(size));
        if (FDN_LIKELY(cached != NULL)) {
            *result = cached;
            return FDN_ALLOCATION_OK;
        }
    }
#endif
    return fdn_memory_allocate_slow(size, result);
}

int32_t fdn_try_alloc(size_t size, void **result) {
    return fdn_memory_try_allocate(size, result);
}

FDN_COLD_PATH static void *fdn_alloc_slow(size_t size) {
    void *value;
    const int32_t status = fdn_memory_allocate_slow(size, &value);
    if (FDN_LIKELY(status == FDN_ALLOCATION_OK)) return value;
    fdn_panic_allocation(status);
}

void *fdn_alloc(size_t size) {
#if defined(FDN_MEMORY_THREAD_CACHE)
    if (FDN_LIKELY(size <= FDN_MEMORY_LARGEST)) {
        void *cached = fdn_memory_quick(fdn_memory_class(size));
        if (FDN_LIKELY(cached != NULL)) return cached;
    }
#endif
    return fdn_alloc_slow(size);
}

void fdn_dealloc(void *value) {
    if (value == NULL) return;
#if defined(FDN_MEMORY_FIELD)
    if (FDN_LIKELY(fdn_field_holds(value))) {
        fdn_memory_put(value, fdn_field_kind(value));
        return;
    }
#endif
#if defined(FDN_MEMORY_THREAD_CACHE)
    const size_t usable = malloc_usable_size(value);
    if (FDN_LIKELY(usable >= FDN_MEMORY_SMALLEST &&
                   usable < FDN_MEMORY_LARGEST + FDN_MEMORY_STEP)) {
        fdn_memory_put(value, (usable - FDN_MEMORY_SMALLEST) / FDN_MEMORY_STEP);
        return;
    }
#endif
    fdn_dealloc_fresh(value);
}

#if !defined(FOUNDATION_FREESTANDING)
/* The size to ask for a text that grows. It depends on the length alone and changes eight times
   until the length has doubled, so most calls of realloc leave the block where it is. */
static size_t fdn_text_room(size_t length) {
    size_t step = FDN_MEMORY_STEP;
    while (step < length / 16U) step *= 2U;
    if (length > SIZE_MAX - step) return length;
    const size_t room = (length + step - 1U) / step * step;
    return room <= FDN_MEMORY_LARGEST ? fdn_memory_capacity(fdn_memory_class(room)) : room;
}
#endif

/* Adds bytes at the end of a text, which may be its own. */
void fdn_text_append(fdn_text *value, const fdn_text *more) {
    const fdn_string first = fdn_text_lend(value);
    const fdn_string second = fdn_text_lend(more);
    if (SIZE_MAX - first.length < second.length) {
        fdn_panic_cstr("string length overflow");
    }
    if (second.length == 0) return;
#if !defined(FOUNDATION_FREESTANDING)
    const size_t length = first.length + second.length;
    if (value->state == 1 && length > FDN_TEXT_INSIDE) {
        char *bytes = (char *)(uintptr_t)value->data;
        const size_t from = (size_t)((uintptr_t)second.data - (uintptr_t)bytes);
        const bool own = from < first.length;
#if defined(FDN_MEMORY_FIELD)
        if (fdn_field_holds(bytes)) {
            char *grown = fdn_alloc(fdn_text_room(length));
            (void)memcpy(grown, bytes, first.length);
            (void)memcpy(grown + first.length, own ? grown + from : second.data, second.length);
            fdn_dealloc(bytes);
            value->data = grown;
            value->length = length;
            return;
        }
#endif
        /* The block may come from C code, so only realloc knows how large it is. */
        bytes = realloc(bytes, fdn_text_room(length));
        if (bytes == NULL) fdn_panic_allocation(FDN_ALLOCATION_FAILED);
        (void)memcpy(bytes + first.length, own ? bytes + from : second.data, second.length);
        value->data = bytes;
        value->length = length;
        return;
    }
#endif
    const fdn_text joined = fdn_text_concat(value, more);
    fdn_text_drop(value);
    *value = joined;
}

FDN_COLD_PATH static void *fdn_memory_allocate_fresh(size_t size) {
    void *value;
    return fdn_memory_allocate_slow(size, &value) == FDN_ALLOCATION_OK ? value : NULL;
}

static FDN_ALWAYS_INLINE void *fdn_memory_allocate(size_t size) {
#if defined(FDN_MEMORY_THREAD_CACHE)
    if (FDN_LIKELY(size <= FDN_MEMORY_LARGEST)) {
        void *cached = fdn_memory_quick(fdn_memory_class(size));
        if (FDN_LIKELY(cached != NULL)) return cached;
    }
#endif
    return fdn_memory_allocate_fresh(size);
}

void *foundation_runtime_memory_allocate(size_t size) {
    return fdn_memory_allocate(size);
}

static FDN_ALWAYS_INLINE void fdn_memory_release(void *value, size_t size) {
    if (value == NULL) return;
#if defined(FDN_MEMORY_THREAD_CACHE)
    if (FDN_LIKELY(size <= FDN_MEMORY_LARGEST)) {
        fdn_memory_put(value, fdn_memory_class(size));
        return;
    }
#else
    (void)size;
#endif
    fdn_dealloc_fresh(value);
}

void foundation_runtime_memory_release(void *value, size_t size) {
    fdn_memory_release(value, size);
}

void *foundation_runtime_memory_take(size_t bin) {
#if defined(FDN_MEMORY_THREAD_CACHE)
    void *cached = fdn_memory_quick(bin);
    if (FDN_LIKELY(cached != NULL)) return cached;
#endif
    return fdn_memory_allocate_fresh(fdn_memory_capacity(bin));
}

void foundation_runtime_memory_give(void *value, size_t bin) {
#if defined(FDN_MEMORY_THREAD_CACHE)
    fdn_memory_put(value, bin);
#else
    (void)bin;
    fdn_dealloc_fresh(value);
#endif
}

#if defined(FDN_MEMORY_THREAD_CACHE)
/* Trade a small block for a cached one. Like realloc, this neither adds nor
 * removes an allocation, so the counters stay as they are. */
static FDN_ALWAYS_INLINE void *fdn_memory_exchange(void *value, size_t previous, size_t size) {
    fdn_memory_shelf *source = &fdn_cached_memory.shelves[fdn_memory_class(size)];
    fdn_memory_shelf *target = &fdn_cached_memory.shelves[fdn_memory_class(previous)];
    fdn_memory_block *replacement = source->last;
    fdn_memory_block *block = value;
    if (replacement == NULL || block->mark == fdn_memory_mark(value) ||
        target->top == target->end) {
        return NULL;
    }
    fdn_memory_unshelve(source, replacement);
    size_t length = previous < size ? previous : size;
    if (FDN_LIKELY(length <= FDN_MEMORY_SMALLEST + FDN_MEMORY_STEP)) {
        /* Both blocks have at least the bytes of the class of the length, and copying them all
           takes less than a call. */
        memcpy(replacement, value, FDN_MEMORY_SMALLEST);
        if (length > FDN_MEMORY_SMALLEST) {
            memcpy((uint8_t *)replacement + FDN_MEMORY_SMALLEST,
                   (const uint8_t *)value + FDN_MEMORY_SMALLEST, FDN_MEMORY_STEP);
        }
        fdn_memory_shelve(target, block);
        return replacement;
    }
    /* A known upper bound makes GCC copy with REP MOVS, which starts slowly. */
    __asm__("" : "+r"(length));
    memcpy(replacement, value, length);
    fdn_memory_shelve(target, block);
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
    if (previous > FDN_MEMORY_LARGEST && size > FDN_MEMORY_LARGEST) {
        return fdn_block_resize(value, previous, size);
    }
#endif
#if defined(FDN_MEMORY_THREAD_CACHE)
    if (FDN_LIKELY(previous <= FDN_MEMORY_LARGEST && size <= FDN_MEMORY_LARGEST)) {
        void *exchanged = fdn_memory_exchange(value, previous, size);
        if (FDN_LIKELY(exchanged != NULL)) return exchanged;
    }
#endif
    void *replacement;
#if !defined(FOUNDATION_FREESTANDING)
    if (size >= FDN_HUGE_BLOCK) {
        const size_t room = fdn_block_room(size);
        replacement = fdn_block_advise(fdn_memory_allocate(room), room);
    } else
#endif
    {
        replacement = fdn_memory_allocate(size);
    }
    if (replacement == NULL) return NULL;
    memcpy(replacement, value, previous < size ? previous : size);
    fdn_memory_release(value, previous);
    return replacement;
}

/* The system hands out new pages with zeros in them. Blocks from this size on often consist of
   such pages, and copies of this size stay in the closest cache. */
enum { FDN_ZEROED_BLOCK = 65536, FDN_FILL_STEP = 16384 };

/* The reads are volatile because bytes between two fields hold no value. */
static bool fdn_memory_zero(const void *value, size_t size) {
    const volatile uint8_t *bytes = value;
    for (size_t index = 0; index < size; ++index) {
        if (bytes[index] != 0) return false;
    }
    return true;
}

/* A few bytes are two words that may lie over each other. Both are read before one is written. */
void foundation_runtime_memory_copy(void *to, const void *from, size_t size) {
    uint8_t *target = to;
    const uint8_t *source = from;
    if (size - 8U <= 8U) {
        uint64_t first;
        uint64_t last;
        (void)memcpy(&first, source, sizeof(first));
        (void)memcpy(&last, source + size - sizeof(last), sizeof(last));
        (void)memcpy(target, &first, sizeof(first));
        (void)memcpy(target + size - sizeof(last), &last, sizeof(last));
        return;
    }
    if (size < 8U) {
        if (size >= 4U) {
            uint32_t first;
            uint32_t last;
            (void)memcpy(&first, source, sizeof(first));
            (void)memcpy(&last, source + size - sizeof(last), sizeof(last));
            (void)memcpy(target, &first, sizeof(first));
            (void)memcpy(target + size - sizeof(last), &last, sizeof(last));
            return;
        }
        if (size == 0) return;
        const uint8_t first = source[0];
        const uint8_t middle = source[size / 2U];
        const uint8_t last = source[size - 1U];
        target[0] = first;
        target[size / 2U] = middle;
        target[size - 1U] = last;
        return;
    }
    (void)memcpy(to, from, size);
}

static void *fdn_memory_fill(const void *value, size_t size, size_t count, bool dense) {
    if (size != 0 && count > SIZE_MAX / size) return NULL;
    const size_t length = size * count;
    const bool zero = fdn_memory_zero(value, size);
    uint8_t *block;
#if !defined(FOUNDATION_FREESTANDING)
    if (zero && length >= FDN_ZEROED_BLOCK) {
        const size_t room = dense ? fdn_block_room(length) : length;
        void *zeroed = calloc(1, room);
        if (dense) (void)fdn_block_advise(zeroed, room);
        return zeroed != NULL && fdn_record_allocation() ? zeroed : NULL;
    }
    if (dense) {
        const size_t room = fdn_block_room(length);
        block = fdn_block_advise(foundation_runtime_memory_allocate(room), room);
    } else {
        block = foundation_runtime_memory_allocate(length);
    }
#else
    (void)dense;
    block = foundation_runtime_memory_allocate(length);
#endif
    if (block == NULL || length == 0) return block;
    if (zero || size == 1) {
        memset(block, *(const uint8_t *)value, length);
        return block;
    }
    memcpy(block, value, size);
    size_t filled = size;
    while (filled < length) {
        size_t more = filled < length - filled ? filled : length - filled;
        /* The copies start at the first value, so only whole values can limit a step. */
        if (size <= FDN_FILL_STEP && more > FDN_FILL_STEP) more = FDN_FILL_STEP / size * size;
        memcpy(block + filled, block, more);
        filled += more;
    }
    return block;
}

void *foundation_runtime_memory_fill(const void *value, size_t size, size_t count) {
    return fdn_memory_fill(value, size, count, false);
}

void *foundation_runtime_memory_fill_dense(const void *value, size_t size, size_t count) {
    return fdn_memory_fill(value, size, count, true);
}

#if !defined(FOUNDATION_FREESTANDING)
/* A block adds up without a check for each number: none of them needs more than 53 bits, so the
   sum of a block stays far from the end of the type. */
enum { FDN_SUM_BLOCK = 512, FDN_SUM_STEP = 16, FDN_SUM_BITS = 53 };

typedef struct fdn_sum_part {
    uint64_t total;
    uint64_t seen;
} fdn_sum_part;

/* The bias moves the numbers that fit with a sign to those that fit without one. */
static FDN_ALWAYS_INLINE fdn_sum_part fdn_sum_plain(const uint64_t *items, size_t count,
                                                    uint64_t bias) {
    fdn_sum_part part = {0, 0};
    for (size_t index = 0; index < count; index += 1U) {
        part.total += items[index];
        part.seen |= items[index] + bias;
    }
    return part;
}

#if defined(FDN_UTF8_AVX2)
__attribute__((target("avx2")))
static fdn_sum_part fdn_sum_wide(const uint64_t *items, size_t count, uint64_t bias) {
    const __m256i offset = _mm256_set1_epi64x((long long)bias);
    __m256i total[4] = {_mm256_setzero_si256(), _mm256_setzero_si256(), _mm256_setzero_si256(),
                        _mm256_setzero_si256()};
    __m256i seen = _mm256_setzero_si256();
    for (size_t index = 0; index < count; index += FDN_SUM_STEP) {
        const __m256i *place = (const __m256i *)(const void *)(items + index);
        const __m256i first = _mm256_loadu_si256(place);
        const __m256i second = _mm256_loadu_si256(place + 1);
        const __m256i third = _mm256_loadu_si256(place + 2);
        const __m256i fourth = _mm256_loadu_si256(place + 3);
        total[0] = _mm256_add_epi64(total[0], first);
        total[1] = _mm256_add_epi64(total[1], second);
        total[2] = _mm256_add_epi64(total[2], third);
        total[3] = _mm256_add_epi64(total[3], fourth);
        const __m256i lower = _mm256_or_si256(_mm256_add_epi64(first, offset),
                                              _mm256_add_epi64(second, offset));
        const __m256i upper = _mm256_or_si256(_mm256_add_epi64(third, offset),
                                              _mm256_add_epi64(fourth, offset));
        seen = _mm256_or_si256(seen, _mm256_or_si256(lower, upper));
    }
    uint64_t lanes[4];
    fdn_sum_part part = {0, 0};
    const __m256i sum = _mm256_add_epi64(_mm256_add_epi64(total[0], total[1]),
                                         _mm256_add_epi64(total[2], total[3]));
    _mm256_storeu_si256((__m256i *)(void *)lanes, sum);
    for (size_t lane = 0; lane < 4U; lane += 1U) part.total += lanes[lane];
    _mm256_storeu_si256((__m256i *)(void *)lanes, seen);
    for (size_t lane = 0; lane < 4U; lane += 1U) part.seen |= lanes[lane];
    return part;
}
#endif

/* Add the numbers from one position on to a sum, as long as no step can overflow. The limit is
   signed: one below zero adds nothing. Return the position of the first number that is left. */
static FDN_ALWAYS_INLINE size_t fdn_sum_items(const uint64_t *items, size_t count, size_t from,
                                              size_t limit, uint64_t *sum, bool is_signed) {
    const size_t end = limit < count ? limit : count;
    const uint64_t bias = is_signed ? UINT64_C(1) << (FDN_SUM_BITS - 1) : 0;
    /* What the sum has to keep free at both ends for one block. */
    const uint64_t margin = UINT64_C(1) << 62U;
    if ((int64_t)limit < 0) return from;
#if defined(FDN_UTF8_AVX2)
    const bool wide = fdn_utf8_has_avx2();
#endif
    while (from < end && end - from >= FDN_SUM_STEP) {
        const size_t left = end - from;
        const size_t size =
            left < FDN_SUM_BLOCK ? left & ~(size_t)(FDN_SUM_STEP - 1) : (size_t)FDN_SUM_BLOCK;
        const uint64_t held = is_signed ? *sum + margin : *sum;
        if (held >= margin * 2U) break;
#if defined(FDN_UTF8_AVX2)
        const fdn_sum_part part = wide ? fdn_sum_wide(items + from, size, bias)
                                       : fdn_sum_plain(items + from, size, bias);
#else
        const fdn_sum_part part = fdn_sum_plain(items + from, size, bias);
#endif
        if (part.seen >> FDN_SUM_BITS != 0) break;
        *sum += part.total;
        from += size;
    }
    return from;
}

size_t fdn_abi_sum_i64(const int64_t *items, size_t count, size_t from, size_t limit,
                       int64_t *sum) {
    uint64_t total = (uint64_t)*sum;
    const size_t next =
        fdn_sum_items((const uint64_t *)(const void *)items, count, from, limit, &total, true);
    *sum = (int64_t)total;
    return next;
}

size_t fdn_abi_sum_u64(const uint64_t *items, size_t count, size_t from, size_t limit,
                       uint64_t *sum) {
    return fdn_sum_items(items, count, from, limit, sum, false);
}
#endif

/* SipHash with one round for each word and three to finish. */
typedef struct fdn_hash_state {
    uint64_t v0;
    uint64_t v1;
    uint64_t v2;
    uint64_t v3;
} fdn_hash_state;

static FDN_ALWAYS_INLINE uint64_t fdn_hash_turn(uint64_t value, unsigned int count) {
    return (value << count) | (value >> (64U - count));
}

static FDN_ALWAYS_INLINE void fdn_hash_round(fdn_hash_state *state) {
    state->v0 += state->v1;
    state->v2 += state->v3;
    state->v1 = fdn_hash_turn(state->v1, 13U) ^ state->v0;
    state->v3 = fdn_hash_turn(state->v3, 16U) ^ state->v2;
    state->v0 = fdn_hash_turn(state->v0, 32U);
    state->v2 += state->v1;
    state->v0 += state->v3;
    state->v1 = fdn_hash_turn(state->v1, 17U) ^ state->v2;
    state->v3 = fdn_hash_turn(state->v3, 21U) ^ state->v0;
    state->v2 = fdn_hash_turn(state->v2, 32U);
}

static FDN_ALWAYS_INLINE fdn_hash_state fdn_hash_open(uint64_t first, uint64_t second) {
    const fdn_hash_state state = {
        first ^ UINT64_C(0x736f6d6570736575),
        second ^ UINT64_C(0x646f72616e646f6d),
        first ^ UINT64_C(0x6c7967656e657261),
        second ^ UINT64_C(0x7465646279746573),
    };
    return state;
}

static FDN_ALWAYS_INLINE void fdn_hash_take(fdn_hash_state *state, uint64_t word) {
    state->v3 ^= word;
    fdn_hash_round(state);
    state->v0 ^= word;
}

static FDN_ALWAYS_INLINE uint64_t fdn_hash_close(fdn_hash_state *state) {
    state->v2 ^= UINT64_C(0xff);
    fdn_hash_round(state);
    fdn_hash_round(state);
    fdn_hash_round(state);
    return state->v0 ^ state->v1 ^ state->v2 ^ state->v3;
}

uint64_t foundation_runtime_hash_text(const fdn_string *value, uint64_t first, uint64_t second) {
    fdn_hash_state state = fdn_hash_open(first, second);
    const char *data = value->data;
    size_t left = value->length;
    const uint64_t length = (uint64_t)left << 56U;
    while (left >= 8U) {
        fdn_hash_take(&state, fdn_load_few(data, 8U));
        data += 8;
        left -= 8U;
    }
    fdn_hash_take(&state, length | fdn_load_few(data, left));
    return fdn_hash_close(&state);
}

uint64_t foundation_runtime_text_word(const fdn_string *value) {
    const size_t length = value->length;
    if (length > 7U) return UINT64_MAX;
    return ((uint64_t)length << 56U) | fdn_load_few(value->data, length);
}

#if defined(FOUNDATION_FREESTANDING)
void foundation_runtime_hash_seed(uint64_t *first, uint64_t *second) {
    *first = UINT64_C(0x9e3779b97f4a7c15);
    *second = UINT64_C(0xc2b2ae3d27d4eb4f);
}
#endif

/* Hide the number with a secret word, multiply it by an odd factor and join both halves of the
   product. Which numbers meet depends on the secret. The upper half of the result is the better
   one. The compiler does the same steps in place. */
uint64_t foundation_runtime_hash_word(uint64_t value, uint64_t first, uint64_t second) {
    const uint64_t hidden = value ^ first;
#if defined(__SIZEOF_INT128__)
    __extension__ typedef unsigned __int128 fdn_wide_word;
    const fdn_wide_word product = (fdn_wide_word)hidden * second;
    return (uint64_t)product ^ (uint64_t)(product >> 64U);
#else
    const uint64_t half = UINT32_MAX;
    const uint64_t low = (hidden & half) * (second & half);
    const uint64_t left = (hidden >> 32U) * (second & half) + (low >> 32U);
    const uint64_t right = (hidden & half) * (second >> 32U) + (left & half);
    const uint64_t high = (hidden >> 32U) * (second >> 32U) + (left >> 32U) + (right >> 32U);
    return ((right << 32U) | (low & half)) ^ high;
#endif
}

uint64_t foundation_runtime_hash_number(int64_t value, uint64_t first, uint64_t second) {
    return foundation_runtime_hash_word((uint64_t)value, first, second);
}

/* A bit for each of sixteen bytes that is the same as the lowest one of the word. They start at a
   multiple of sixteen. The compiler does the same in place. */
uint64_t foundation_runtime_same_bytes(const void *bytes, uint64_t byte) {
#if !defined(FOUNDATION_FREESTANDING) && \
    (defined(__SSE2__) || (defined(_M_X64) && !defined(_M_ARM64EC)))
    const __m128i group = _mm_load_si128((const __m128i *)bytes);
    const __m128i same = _mm_cmpeq_epi8(group, _mm_set1_epi8((char)(unsigned char)byte));
    return (uint64_t)(unsigned)_mm_movemask_epi8(same);
#elif defined(FDN_NEON)
    static const uint8_t places[16] = {1, 2, 4, 8, 16, 32, 64, 128, 1, 2, 4, 8, 16, 32, 64, 128};
    const uint8x16_t same = vceqq_u8(vld1q_u8(bytes), vdupq_n_u8((uint8_t)byte));
    /* Three sums of neighbors gather the bits of each half in one byte. */
    uint8x16_t bits = vandq_u8(same, vld1q_u8(places));
    bits = vpaddq_u8(bits, bits);
    bits = vpaddq_u8(bits, bits);
    bits = vpaddq_u8(bits, bits);
    return vgetq_lane_u16(vreinterpretq_u16_u8(bits), 0);
#else
    const uint64_t low = UINT64_C(0x0101010101010101);
    const uint64_t high = UINT64_C(0x8080808080808080);
    const uint64_t spread = (byte & 255U) * low;
    uint64_t mask = 0;
    for (unsigned half = 0; half < 2U; half += 1U) {
        uint64_t word = 0;
        for (unsigned at = 0; at < 8U; at += 1U) {
            word |= (uint64_t)((const unsigned char *)bytes)[half * 8U + at] << (8U * at);
        }
        /* The highest bit of a byte stays zero only where the byte is the same. */
        const uint64_t other = word ^ spread;
        const uint64_t differs = ((other & ~high) + ~high) | other;
        const uint64_t same = (~differs & high) >> 7U;
        mask |= ((same * UINT64_C(0x0102040810204080)) >> 56U) << (8U * half);
    }
    return mask;
#endif
}

size_t fdn_total_allocations(void) {
#if defined(_WIN32) && !defined(FOUNDATION_FREESTANDING)
    return (size_t)InterlockedCompareExchange64(&fdn_allocation_count, 0, 0);
#elif defined(FDN_MEMORY_THREAD_CACHE)
    fdn_memory_counts_lock();
    const size_t total = fdn_memory_allocated();
    fdn_memory_counts_unlock();
    return total;
#else
    return atomic_load_explicit(&fdn_allocation_count, memory_order_relaxed);
#endif
}

size_t fdn_total_deallocations(void) {
#if defined(_WIN32) && !defined(FOUNDATION_FREESTANDING)
    return (size_t)InterlockedCompareExchange64(&fdn_deallocation_count, 0, 0);
#elif defined(FDN_MEMORY_THREAD_CACHE)
    fdn_memory_counts_lock();
    const size_t total = fdn_memory_released();
    fdn_memory_counts_unlock();
    return total;
#else
    return atomic_load_explicit(&fdn_deallocation_count, memory_order_relaxed);
#endif
}

size_t fdn_live_allocations(void) {
#if defined(_WIN32) && !defined(FOUNDATION_FREESTANDING)
    return (size_t)InterlockedCompareExchange64(&fdn_live_allocation_count, 0, 0);
#elif defined(FDN_MEMORY_THREAD_CACHE)
    size_t released;
    size_t allocated;
    fdn_memory_counts_lock();
    /* Read the allocation total while the deallocation total is stable. */
    do {
        released = fdn_memory_released();
        allocated = fdn_memory_allocated();
        atomic_thread_fence(memory_order_acquire);
    } while (released != fdn_memory_released());
    fdn_memory_counts_unlock();
    return allocated - released;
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

fdn_string foundation_runtime_string_from(const uint8_t *data, uint64_t length) {
    return foundation_runtime_string_copy(&(fdn_string){(const char *)data, (size_t)length, 0});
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

/* Where a part that is not empty starts, or NULL. Its last byte is compared before the others. */
static const char *fdn_find_part(const char *data, size_t length, const fdn_string *part) {
    const size_t last = part->length - 1U;
    while (length > last) {
        const char *found = fdn_find_byte(data, part->data[0], length - last);
        if (found == NULL) return NULL;
        if (found[last] == part->data[last] && memcmp(found, part->data, last) == 0) return found;
        length -= (size_t)(found - data) + 1U;
        data = found + 1;
    }
    return NULL;
}

bool foundation_runtime_string_contains(const fdn_string *value, const fdn_string *part) {
    if (value == NULL || part == NULL) {
        fdn_panic_cstr("invalid String value");
    }
    return part->length == 0 || fdn_find_part(value->data, value->length, part) != NULL;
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

#if defined(FDN_NEON)
/* The highest bit of each byte that ends a run of plain characters in a JSON string. Only the
   lowest one that is set is sure. */
static FDN_ALWAYS_INLINE uint64_t fdn_json_string_stops(uint64_t word) {
    const uint64_t low = UINT64_C(0x0101010101010101);
    const uint64_t quote = word ^ (low * '"');
    const uint64_t slash = word ^ (low * '\\');
    return (((quote - low) & ~quote) | ((slash - low) & ~slash) | ((word - low * 32U) & ~word)) &
           (low << 7U);
}
#endif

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
#elif defined(FDN_NEON)
    /* Most strings end within a few bytes. A word tells the place sooner than a vector does, so
       two words come before the blocks. */
    if (value->length - index >= 40) {
        const size_t bytes_end = index + 8;
        const size_t words_end = index + 24;
        for (; index < bytes_end; ++index) {
            const unsigned char byte = (unsigned char)value->data[index];
            if (byte == '"' || byte == '\\' || byte < 32) {
                *offset = (uint64_t)index;
                return byte;
            }
        }
        for (; index < words_end; index += 8) {
            uint64_t word;
            memcpy(&word, value->data + index, sizeof(word));
            const uint64_t stops = fdn_json_string_stops(word);
            if (stops != 0) {
                index += (unsigned)__builtin_ctzll(stops) / 8U;
                *offset = (uint64_t)index;
                return (unsigned char)value->data[index];
            }
        }
        while (value->length - index >= 16) {
            const uint8x16_t bytes = vld1q_u8((const uint8_t *)value->data + index);
            const uint8x16_t delimiters = vorrq_u8(vceqq_u8(bytes, vdupq_n_u8('"')),
                                                   vceqq_u8(bytes, vdupq_n_u8('\\')));
            const uint64_t mask =
                fdn_neon_mask(vorrq_u8(delimiters, vcltq_u8(bytes, vdupq_n_u8(32))));
            if (mask != 0) {
                index += (unsigned)__builtin_ctzll(mask) / 4U;
                *offset = (uint64_t)index;
                return (unsigned char)value->data[index];
            }
            index += 16;
        }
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

fdn_text foundation_text_copy(const fdn_string *value) {
    if (value == NULL || (value->data == NULL && value->length != 0)) {
        fdn_panic_cstr("invalid String value");
    }
    return fdn_text_copy(value->data, value->length);
}

int32_t foundation_text_slice(const fdn_string *value, uint64_t start, uint64_t end,
                              fdn_text *result) {
    if (value == NULL || result == NULL || (value->data == NULL && value->length != 0)) {
        fdn_panic_cstr("invalid String slice arguments");
    }
    if (start > end || end > (uint64_t)value->length) {
        fdn_text_drop(result);
        return 1;
    }
    if (!fdn_string_boundary(value, (size_t)start) || !fdn_string_boundary(value, (size_t)end)) {
        fdn_text_drop(result);
        return 2;
    }
    const fdn_text part = fdn_text_copy(value->data + start, (size_t)(end - start));
    fdn_text_drop(result);
    *result = part;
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

bool foundation_runtime_string_find_from(const fdn_string *value, const fdn_string *part,
                                         uint64_t start, uint64_t *result) {
    if (value == NULL || part == NULL || result == NULL) {
        fdn_panic_cstr("invalid String find argument");
    }
    *result = 0;
    if (start > (uint64_t)value->length) {
        return false;
    }
    const size_t offset = (size_t)start;
    if (part->length == 0) {
        *result = start;
        return true;
    }
    const char *found = fdn_find_part(value->data + offset, value->length - offset, part);
    if (found == NULL) {
        return false;
    }
    *result = (uint64_t)(found - value->data);
    return true;
}

bool foundation_runtime_string_find(const fdn_string *value, const fdn_string *part,
                                    uint64_t *result) {
    return foundation_runtime_string_find_from(value, part, 0, result);
}

/* The bytes of eight letters from first on in the other case. */
static uint64_t fdn_change_eight(uint64_t bytes, unsigned char first) {
    const uint64_t ones = UINT64_C(0x0101010101010101);
    const uint64_t low = bytes & (ones * 0x7fU);
    const uint64_t from = low + ones * (0x80U - first);
    const uint64_t behind = low + ones * (0x80U - first - 26U);
    return bytes ^ ((from & ~behind & ~bytes & (ones * 0x80U)) >> 2U);
}

/* Write the 16 hexadecimal digits of a word, the highest first. */
static FDN_ALWAYS_INLINE void fdn_write_hex(char *data, uint64_t word) {
    /* Spread the digits of each half over eight bytes, then turn them into letters at once. */
    for (unsigned int half = 0; half < 2; ++half) {
        uint64_t spread = half == 0 ? word >> 32U : word & UINT64_C(0xffffffff);
        spread = (spread | spread << 16U) & UINT64_C(0x0000ffff0000ffff);
        spread = (spread | spread << 8U) & UINT64_C(0x00ff00ff00ff00ff);
        spread = (spread | spread << 4U) & UINT64_C(0x0f0f0f0f0f0f0f0f);
        const uint64_t letters =
            ((spread + UINT64_C(0x0606060606060606)) >> 4U) & UINT64_C(0x0101010101010101);
        spread += UINT64_C(0x3030303030303030) + letters * ('a' - '0' - 10);
#if !defined(__BYTE_ORDER__) || __BYTE_ORDER__ != __ORDER_BIG_ENDIAN__
        /* The highest digit lies first in memory. */
        spread = (spread >> 32U) | (spread << 32U);
        spread = ((spread >> 16U) & UINT64_C(0x0000ffff0000ffff)) |
                 ((spread & UINT64_C(0x0000ffff0000ffff)) << 16U);
        spread = ((spread >> 8U) & UINT64_C(0x00ff00ff00ff00ff)) |
                 ((spread & UINT64_C(0x00ff00ff00ff00ff)) << 8U);
#endif
        (void)memcpy(data + 8U * half, &spread, 8);
    }
}

fdn_string foundation_runtime_uuid_text(uint64_t high, uint64_t low) {
    char digits[32];
    char *data = fdn_alloc(36);
    fdn_write_hex(digits, high);
    fdn_write_hex(digits + 16, low);
    (void)memcpy(data, digits, 8);
    data[8] = '-';
    (void)memcpy(data + 9, digits + 8, 4);
    data[13] = '-';
    (void)memcpy(data + 14, digits + 12, 4);
    data[18] = '-';
    (void)memcpy(data + 19, digits + 16, 4);
    data[23] = '-';
    (void)memcpy(data + 24, digits + 20, 12);
    return (fdn_string){data, 36, 1};
}

fdn_string foundation_runtime_string_change_case(const fdn_string *value, bool upper) {
    const unsigned char first = upper ? (unsigned char)'a' : (unsigned char)'A';
    if (value == NULL || (value->data == NULL && value->length != 0)) {
        fdn_panic_cstr("invalid String value");
    }
    const size_t length = value->length;
    if (length == 0) {
        return fdn_string_static("", 0);
    }
    char *data = fdn_alloc(length);
    const char *text = value->data;
    size_t index = 0;
    uint64_t bytes = 0;
#if !defined(FOUNDATION_FREESTANDING) && \
    (defined(__SSE2__) || (defined(_M_X64) && !defined(_M_ARM64EC)))
    /* The letters move to the lowest signed numbers, where one comparison finds them. */
    const __m128i down = _mm_set1_epi8((char)(0x80U - first));
    const __m128i behind = _mm_set1_epi8((char)(0x80U + 26U));
    const __m128i other = _mm_set1_epi8(0x20);
    for (; length - index >= sizeof(__m128i); index += sizeof(__m128i)) {
        __m128i block;
        (void)memcpy(&block, text + index, sizeof(block));
        const __m128i letters = _mm_cmpgt_epi8(behind, _mm_add_epi8(block, down));
        block = _mm_xor_si128(block, _mm_and_si128(letters, other));
        (void)memcpy(data + index, &block, sizeof(block));
    }
#endif
    for (; length - index >= sizeof(bytes); index += sizeof(bytes)) {
        (void)memcpy(&bytes, text + index, sizeof(bytes));
        bytes = fdn_change_eight(bytes, first);
        (void)memcpy(data + index, &bytes, sizeof(bytes));
    }
    if (index != length && length >= sizeof(bytes)) {
        /* The last eight bytes are there again in part. */
        index = length - sizeof(bytes);
        (void)memcpy(&bytes, text + index, sizeof(bytes));
        bytes = fdn_change_eight(bytes, first);
        (void)memcpy(data + index, &bytes, sizeof(bytes));
        index = length;
    }
    for (; index < length; index += 1U) {
        data[index] = (char)fdn_change_eight((unsigned char)text[index], first);
    }
    return (fdn_string){data, length, 1};
}

/* A text with every part in it replaced. The places of the first parts are kept, so that most
   texts are searched once. */
fdn_string foundation_runtime_string_replace(const fdn_string *value, const fdn_string *part,
                                             const fdn_string *fresh) {
    if (value == NULL || part == NULL || fresh == NULL) {
        fdn_panic_cstr("invalid String value");
    }
    const char *places[16];
    const char *end = value->data + value->length;
    const char *found = part->length == 0 ? NULL : fdn_find_part(value->data, value->length, part);
    size_t count = 0;
    size_t length = value->length;
    if (found == NULL) {
        return foundation_runtime_string_copy(value);
    }
    while (found != NULL) {
        if (count < sizeof(places) / sizeof(places[0])) places[count] = found;
        count += 1U;
        length -= part->length;
        found += part->length;
        found = fdn_find_part(found, (size_t)(end - found), part);
    }
    if (fresh->length != 0 && count > (SIZE_MAX - length) / fresh->length) {
        fdn_panic_cstr("string length overflow");
    }
    length += count * fresh->length;
    if (length == 0) {
        return fdn_string_static("", 0);
    }
    char *data = fdn_alloc(length);
    char *next = data;
    const char *from = value->data;
    for (size_t index = 0; index < count; index += 1U) {
        found = index < sizeof(places) / sizeof(places[0])
                    ? places[index]
                    : fdn_find_part(from, (size_t)(end - from), part);
        const size_t kept = (size_t)(found - from);
        (void)memcpy(next, from, kept);
        next += kept;
        if (fresh->length != 0) (void)memcpy(next, fresh->data, fresh->length);
        next += fresh->length;
        from = found + part->length;
    }
    if (from != end) (void)memcpy(next, from, (size_t)(end - from));
    return (fdn_string){data, length, 1};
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
    /* All bytes that came in alone, joined. The parts of whole texts are not among them. */
    unsigned char loose;
} fdn_string_builder;

static fdn_string_builder *fdn_builder(uint64_t handle) {
    fdn_string_builder *builder = (fdn_string_builder *)(uintptr_t)handle;
    if (builder == NULL) {
        fdn_panic_cstr("string builder is closed");
    }
    return builder;
}

FDN_COLD_PATH static void fdn_builder_grow(fdn_string_builder *builder, size_t required) {
    size_t capacity;
    char *data;
    capacity = builder->capacity == 0 ? 64 : builder->capacity;
    while (capacity < required) {
        if (capacity > SIZE_MAX / 2) {
            capacity = required;
            break;
        }
        capacity *= 2;
    }
    data = foundation_runtime_memory_resize(builder->data, builder->capacity, capacity);
    if (data == NULL) fdn_panic_allocation(FDN_ALLOCATION_FAILED);
    builder->data = data;
    builder->capacity = capacity;
}

static FDN_ALWAYS_INLINE void fdn_builder_reserve(fdn_string_builder *builder, size_t required) {
    if (!FDN_LIKELY(required <= builder->capacity)) fdn_builder_grow(builder, required);
}

uint64_t foundation_runtime_string_builder_open(void) {
    return foundation_runtime_string_builder_open_with(0);
}

uint64_t foundation_runtime_string_builder_open_with(uint64_t capacity) {
    if (capacity > SIZE_MAX) fdn_panic_cstr("string length overflow");
    fdn_string_builder *builder = fdn_alloc(sizeof(*builder));
    builder->data = capacity == 0 ? NULL : fdn_alloc((size_t)capacity);
    builder->length = 0;
    builder->capacity = (size_t)capacity;
    builder->loose = 0;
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

void foundation_runtime_json_write_sign(uint64_t handle, uint8_t before, uint8_t sign) {
    fdn_string_builder *builder = fdn_builder(handle);
    fdn_builder_reserve(builder, builder->length + 2U);
    if (before != 0) builder->data[builder->length++] = (char)before;
    builder->data[builder->length++] = (char)sign;
    builder->loose |= before | sign;
}

/* Copies a few bytes with two moves that may overlap. */
static FDN_ALWAYS_INLINE void fdn_copy_short(char *to, const char *from, size_t length) {
    if (length > 16U) {
        (void)memcpy(to, from, length);
        return;
    }
    if (length >= 8U) {
        uint64_t words[2];
        (void)memcpy(&words[0], from, 8);
        (void)memcpy(&words[1], from + length - 8U, 8);
        (void)memcpy(to, &words[0], 8);
        (void)memcpy(to + length - 8U, &words[1], 8);
        return;
    }
    if (length >= 4U) {
        uint32_t words[2];
        (void)memcpy(&words[0], from, 4);
        (void)memcpy(&words[1], from + length - 4U, 4);
        (void)memcpy(to, &words[0], 4);
        (void)memcpy(to + length - 4U, &words[1], 4);
        return;
    }
    for (size_t at = 0; at < length; ++at) to[at] = from[at];
}

void foundation_runtime_json_write_word(uint64_t handle, uint8_t before, const fdn_string *value) {
    fdn_string_builder *builder = fdn_builder(handle);
    if (SIZE_MAX - builder->length - 1U < value->length) {
        fdn_panic_cstr("string length overflow");
    }
    fdn_builder_reserve(builder, builder->length + value->length + 1U);
    char *to = builder->data + builder->length;
    *to = (char)before;
    to += before != 0;
    fdn_copy_short(to, value->data, value->length);
    builder->length = (size_t)(to - builder->data) + value->length;
    builder->loose |= before;
}

/* Room for some bytes at the end of a text, and the count of those that were written there. */
char *foundation_runtime_string_builder_room(uint64_t handle, size_t size) {
    fdn_string_builder *builder = fdn_builder(handle);
    if (SIZE_MAX - builder->length < size) fdn_panic_cstr("string length overflow");
    fdn_builder_reserve(builder, builder->length + size);
    return builder->data + builder->length;
}

void foundation_runtime_string_builder_take(uint64_t handle, size_t size) {
    fdn_builder(handle)->length += size;
}

uint64_t foundation_runtime_string_builder_length(uint64_t handle) {
    return fdn_builder(handle)->length;
}

void foundation_runtime_string_builder_cut(uint64_t handle, uint64_t length) {
    fdn_string_builder *builder = fdn_builder(handle);
    if (length > builder->length) fdn_panic_cstr("string builder cut is out of bounds");
    builder->length = (size_t)length;
    /* It may end inside a character. */
    builder->loose = 0x80;
}

static size_t fdn_write_integer(char *data, uint64_t value, bool negative);

void foundation_runtime_json_write_whole(uint64_t handle, uint8_t before, uint64_t size,
                                         bool negative) {
    fdn_string_builder *builder = fdn_builder(handle);
    /* A comma, a minus and twenty digits. */
    fdn_builder_reserve(builder, builder->length + 22U);
    if (before != 0) builder->data[builder->length++] = (char)before;
    builder->length += fdn_write_integer(builder->data + builder->length, size, negative);
    builder->loose |= before;
}

/* Whether a word of a text has a quote, a backslash or a control character. */
static FDN_ALWAYS_INLINE bool fdn_json_marked(uint64_t word) {
    const uint64_t ones = UINT64_C(0x0101010101010101);
    const uint64_t quote = word ^ (ones * '"');
    const uint64_t slash = word ^ (ones * '\\');
    /* A byte is marked wrongly at most behind one that is marked rightly. */
    const uint64_t found = ((quote - ones) & ~quote) | ((slash - ones) & ~slash) |
                           ((word - ones * 32U) & ~word);
    return (found & (ones * 0x80U)) != 0;
}

/* Count the bytes up to the first one that JSON wants escaped: a quote, a backslash or a control
   character. */
static size_t fdn_json_plain_run(const char *data, size_t length) {
    size_t at = 0;
#if !defined(FOUNDATION_FREESTANDING) && \
    (defined(__SSE2__) || (defined(_M_X64) && !defined(_M_ARM64EC)))
    while (length - at >= 16) {
        const __m128i block = _mm_loadu_si128((const __m128i *)(const void *)(data + at));
        const __m128i found = _mm_or_si128(
            _mm_or_si128(_mm_cmpeq_epi8(block, _mm_set1_epi8('"')),
                         _mm_cmpeq_epi8(block, _mm_set1_epi8('\\'))),
            _mm_cmpeq_epi8(_mm_max_epu8(block, _mm_set1_epi8(31)), _mm_set1_epi8(31)));
        if (_mm_movemask_epi8(found) != 0) break;
        at += 16;
    }
#endif
    while (length - at >= 8) {
        uint64_t word;
        (void)memcpy(&word, data + at, sizeof(word));
        if (fdn_json_marked(word)) break;
        at += 8;
    }
    while (at < length) {
        const unsigned char byte = (unsigned char)data[at];
        if (byte == '"' || byte == '\\' || byte < 32) break;
        ++at;
    }
    return at;
}

/* Copy a text and report whether it needs no escapes. The last block may go over bytes that were
   copied before. */
static FDN_ALWAYS_INLINE bool fdn_json_copy_plain(char *to, const char *from, size_t length) {
    if (length >= 16) {
        const size_t last = length - 16;
        size_t at = 0;
        while (true) {
            uint64_t words[2];
#if !defined(FOUNDATION_FREESTANDING) && \
    (defined(__SSE2__) || (defined(_M_X64) && !defined(_M_ARM64EC)))
            (void)words;
            const __m128i block = _mm_loadu_si128((const __m128i *)(const void *)(from + at));
            const __m128i found = _mm_or_si128(
                _mm_or_si128(_mm_cmpeq_epi8(block, _mm_set1_epi8('"')),
                             _mm_cmpeq_epi8(block, _mm_set1_epi8('\\'))),
                _mm_cmpeq_epi8(_mm_max_epu8(block, _mm_set1_epi8(31)), _mm_set1_epi8(31)));
            _mm_storeu_si128((__m128i *)(void *)(to + at), block);
            if (_mm_movemask_epi8(found) != 0) return false;
#else
            (void)memcpy(words, from + at, sizeof(words));
            (void)memcpy(to + at, words, sizeof(words));
            if (fdn_json_marked(words[0]) || fdn_json_marked(words[1])) return false;
#endif
            if (at == last) return true;
            at = last - at > 16 ? at + 16 : last;
        }
    }
    if (length >= 8) {
        uint64_t first;
        uint64_t last;
        (void)memcpy(&first, from, 8);
        (void)memcpy(&last, from + length - 8, 8);
        (void)memcpy(to, &first, 8);
        (void)memcpy(to + length - 8, &last, 8);
        return !fdn_json_marked(first) && !fdn_json_marked(last);
    }
    if (length >= 4) {
        uint32_t first;
        uint32_t last;
        (void)memcpy(&first, from, 4);
        (void)memcpy(&last, from + length - 4, 4);
        (void)memcpy(to, &first, 4);
        (void)memcpy(to + length - 4, &last, 4);
        return !fdn_json_marked((uint64_t)first << 32 | last);
    }
    for (size_t at = 0; at < length; ++at) {
        const unsigned char byte = (unsigned char)from[at];
        to[at] = (char)byte;
        if (byte == '"' || byte == '\\' || byte < 32) return false;
    }
    return true;
}

static void fdn_json_write_escape(fdn_string_builder *builder, unsigned char byte) {
    static const char digits[] = "0123456789abcdef";
    char letter = 0;
    switch (byte) {
        case '"': letter = '"'; break;
        case '\\': letter = '\\'; break;
        case 8: letter = 'b'; break;
        case 9: letter = 't'; break;
        case 10: letter = 'n'; break;
        case 12: letter = 'f'; break;
        case 13: letter = 'r'; break;
        default: break;
    }
    char *out = builder->data + builder->length;
    out[0] = '\\';
    if (letter != 0) {
        out[1] = letter;
        builder->length += 2;
        return;
    }
    out[1] = 'u';
    out[2] = '0';
    out[3] = '0';
    out[4] = digits[byte >> 4];
    out[5] = digits[byte & 15];
    builder->length += 6;
}

void foundation_runtime_json_write_text(uint64_t handle, uint8_t before, const fdn_string *value,
                                        uint8_t after) {
    fdn_string_builder *builder = fdn_builder(handle);
    const char *data = value->data;
    size_t left = value->length;
    /* The four signs around the text and one escape always have room. */
    if (SIZE_MAX - builder->length < 10U || SIZE_MAX - builder->length - 10U < left) {
        fdn_panic_cstr("string length overflow");
    }
    fdn_builder_reserve(builder, builder->length + left + 10U);
    if (before != 0) builder->data[builder->length++] = (char)before;
    builder->data[builder->length++] = '"';
    builder->loose |= before | after;
    if (FDN_LIKELY(fdn_json_copy_plain(builder->data + builder->length, data, left))) {
        builder->length += left;
        left = 0;
    }
    while (left != 0) {
        const size_t run = fdn_json_plain_run(data, left);
        if (run != 0) {
            (void)memcpy(builder->data + builder->length, data, run);
            builder->length += run;
            data += run;
            left -= run;
        }
        if (left != 0) {
            fdn_json_write_escape(builder, (unsigned char)*data);
            ++data;
            --left;
            if (SIZE_MAX - builder->length - 10U < left) fdn_panic_cstr("string length overflow");
            fdn_builder_reserve(builder, builder->length + left + 10U);
        }
    }
    builder->data[builder->length++] = '"';
    if (after != 0) builder->data[builder->length++] = (char)after;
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
    /* Whole texts and single ASCII bytes make a valid text. */
    if ((builder->loose & 0x80) != 0 && !fdn_utf8_valid(builder->data, builder->length)) {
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

/* Find a JSON string without escapes. The result is a quote, and the part names its bytes, or
   what stands in the way of such a string. */
static FDN_ALWAYS_INLINE uint64_t fdn_json_plain_string(const fdn_string *value, uint64_t *offset,
                                                        fdn_string *part) {
    if (value == NULL || offset == NULL) {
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
    *part = (fdn_string){value->data + start, (size_t)*offset - start, 0};
    ++*offset;
    return byte;
}

uint64_t foundation_runtime_json_read_plain_string(const fdn_string *value, uint64_t *offset,
                                                   fdn_string *result) {
    fdn_string part;
    if (result == NULL) fdn_panic_cstr("invalid JSON scan argument");
    const uint64_t byte = fdn_json_plain_string(value, offset, &part);
    if (byte == '"') {
        const fdn_string copy = foundation_runtime_string_copy(&part);
        fdn_string_drop(result);
        *result = copy;
    }
    return byte;
}

#if !defined(FOUNDATION_FREESTANDING) && defined(__SSE2__) && UINTPTR_MAX > 0xffffffffU && \
    (defined(__GNUC__) || defined(__clang__))
/* Read a string that ends within sixteen bytes, as most do. The bytes that were compared are the
   text already once those behind the quote are cleared. Nothing here needs a frame, so the common
   case does not pay for the one of the others. */
static FDN_ALWAYS_INLINE bool fdn_json_short_string(const fdn_string *value, uint64_t *offset,
                                                    fdn_text *result) {
    static const _Alignas(16) unsigned char quote[16] = {
        34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34, 34};
    static const _Alignas(16) unsigned char slash[16] = {
        92, 92, 92, 92, 92, 92, 92, 92, 92, 92, 92, 92, 92, 92, 92, 92};
    static const _Alignas(16) unsigned char control[16] = {
        31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31};
    static const unsigned char kept[32] = {255, 255, 255, 255, 255, 255, 255, 255,
                                           255, 255, 255, 255, 255, 255, 255, 255};
    const uint64_t start = *offset;
    if (start >= value->length || value->length - (size_t)start < 16U) return false;
    const char *data = value->data + (size_t)start;
    const __m128i bytes = _mm_loadu_si128((const __m128i *)(const void *)data);
    const __m128i ends = _mm_or_si128(
        _mm_or_si128(_mm_cmpeq_epi8(bytes, *(const __m128i *)(const void *)quote),
                     _mm_cmpeq_epi8(bytes, *(const __m128i *)(const void *)slash)),
        _mm_cmpeq_epi8(_mm_min_epu8(bytes, *(const __m128i *)(const void *)control), bytes));
    const unsigned mask = (unsigned)_mm_movemask_epi8(ends);
    if (mask == 0) return false;
    const size_t length = (unsigned)__builtin_ctz(mask);
    if (data[length] != '"' || ((unsigned char)*data & 0xc0U) == 0x80U || result->state == 1) {
        return false;
    }
    const __m128i clear = _mm_loadu_si128((const __m128i *)(const void *)(kept + 16U - length));
    const uint64_t last = fdn_text_short((const uint64_t[3]){0, 0, 0}, length).state;
    _mm_storeu_si128((__m128i *)(void *)result, _mm_and_si128(bytes, clear));
    memcpy((char *)result + sizeof(bytes), &last, sizeof(last));
    *offset = start + length + 1U;
    return true;
}

/* Read a number that ends within fifteen bytes in the same way. Every other one, also one that is
   wrong or has an exponent, is left to the scan. */
static FDN_ALWAYS_INLINE bool fdn_json_short_number(const fdn_string *value, uint64_t *offset,
                                                    fdn_text *result) {
    static const _Alignas(16) unsigned char zero[16] = {
        48, 48, 48, 48, 48, 48, 48, 48, 48, 48, 48, 48, 48, 48, 48, 48};
    static const _Alignas(16) unsigned char nine[16] = {
        9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9};
    static const unsigned char kept[32] = {255, 255, 255, 255, 255, 255, 255, 255,
                                           255, 255, 255, 255, 255, 255, 255, 255};
    const uint64_t start = *offset;
    if (start >= value->length || value->length - (size_t)start < 16U) return false;
    const char *data = value->data + (size_t)start;
    const __m128i bytes = _mm_loadu_si128((const __m128i *)(const void *)data);
    const __m128i digits = _mm_sub_epi8(bytes, *(const __m128i *)(const void *)zero);
    const __m128i found = _mm_cmpeq_epi8(
        _mm_min_epu8(digits, *(const __m128i *)(const void *)nine), digits);
    /* The bits above the sixteen bytes end every run of digits. */
    const unsigned others = ~(unsigned)_mm_movemask_epi8(found);
    const size_t first = *data == '-' ? 1U : 0U;
    size_t length = first + (unsigned)__builtin_ctz(others >> first);
    if (length == first || (data[first] == '0' && length != first + 1U) || length >= 16U) {
        return false;
    }
    if (data[length] == '.') {
        const size_t part = (unsigned)__builtin_ctz(others >> (length + 1U));
        if (part == 0) return false;
        length += part + 1U;
        if (length >= 16U) return false;
    }
    if (((unsigned char)data[length] | 0x20U) == 'e' || result->state == 1) return false;
    const __m128i clear = _mm_loadu_si128((const __m128i *)(const void *)(kept + 16U - length));
    const uint64_t last = fdn_text_short((const uint64_t[3]){0, 0, 0}, length).state;
    _mm_storeu_si128((__m128i *)(void *)result, _mm_and_si128(bytes, clear));
    memcpy((char *)result + sizeof(bytes), &last, sizeof(last));
    *offset = start + length;
    return true;
}
#define FDN_JSON_SHORT_STRING 1
#endif

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static uint64_t fdn_json_long_string(const fdn_string *value, uint64_t *offset, fdn_text *result) {
    fdn_string part;
    if (result == NULL) fdn_panic_cstr("invalid JSON scan argument");
    const uint64_t byte = fdn_json_plain_string(value, offset, &part);
    if (byte == '"') {
        const fdn_text copy = fdn_text_copy(part.data, part.length);
        fdn_text_drop(result);
        *result = copy;
    }
    return byte;
}

uint64_t foundation_text_json_plain(const fdn_string *value, uint64_t *offset, fdn_text *result) {
#if defined(FDN_JSON_SHORT_STRING)
    if (value != NULL && offset != NULL && result != NULL &&
        fdn_json_short_string(value, offset, result)) {
        return '"';
    }
#endif
    return fdn_json_long_string(value, offset, result);
}

bool foundation_runtime_json_read_number(const fdn_string *value, uint64_t *offset,
                                         fdn_string *result) {
    if (offset == NULL || result == NULL) fdn_panic_cstr("invalid JSON number argument");
    uint64_t end = *offset;
    const bool found = foundation_runtime_json_scan_number(value, &end);
    if (found) {
        const fdn_string part = {value->data + (size_t)*offset, (size_t)(end - *offset), 0};
        const fdn_string copy = foundation_runtime_string_copy(&part);
        fdn_string_drop(result);
        *result = copy;
    }
    *offset = end;
    return found;
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static bool fdn_json_long_number(const fdn_string *value, uint64_t *offset, fdn_text *result) {
    if (offset == NULL || result == NULL) fdn_panic_cstr("invalid JSON number argument");
    uint64_t end = *offset;
    const bool found = foundation_runtime_json_scan_number(value, &end);
    if (found) {
        const fdn_text copy = fdn_text_copy(value->data + (size_t)*offset, (size_t)(end - *offset));
        fdn_text_drop(result);
        *result = copy;
    }
    *offset = end;
    return found;
}

bool foundation_text_json_number(const fdn_string *value, uint64_t *offset, fdn_text *result) {
#if defined(FDN_JSON_SHORT_STRING)
    if (value != NULL && offset != NULL && result != NULL &&
        fdn_json_short_number(value, offset, result)) {
        return true;
    }
#endif
    return fdn_json_long_number(value, offset, result);
}

#include "number_internal.h"

fdn_string foundation_runtime_format_bool(bool value) {
    const char *text = value ? "true" : "false";
    return foundation_runtime_string_copy(
        &(fdn_string){text, value ? (size_t)4 : (size_t)5, 0});
}

fdn_text foundation_text_bool(bool value) {
    return value ? fdn_text_copy("true", 4) : fdn_text_copy("false", 5);
}

/* Write a number from its last digit, two digits for each division. */
#if defined(_MSC_VER) || ((defined(__GNUC__) || defined(__clang__)) && \
    defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__)
/* The eight decimal digits of a number below 10^8, the first one in the lowest byte. Each step
   splits every group of digits into its upper and lower half. */
static uint64_t fdn_decimal_digits(uint64_t value) {
    const uint64_t fours = value / 10000U | (value % 10000U) << 32U;
    const uint64_t hundreds = ((fours * 10486U) >> 20U) & UINT64_C(0x0000007f0000007f);
    const uint64_t pairs = hundreds | (fours - hundreds * 100U) << 16U;
    const uint64_t tens = ((pairs * 103U) >> 10U) & UINT64_C(0x000f000f000f000f);
    return tens | (pairs - tens * 10U) << 8U;
}

static unsigned fdn_lowest_bit(uint64_t value) {
#if defined(_MSC_VER) && !defined(__clang__)
    unsigned long index;
    (void)_BitScanForward64(&index, value);
    return (unsigned)index;
#else
    return (unsigned)__builtin_ctzll(value);
#endif
}

/* Every group of eight digits is written with one store. A processor that reads the text right
   after waits when a read spans several stores. */
static size_t fdn_write_integer(char *data, uint64_t value, bool negative) {
    const uint64_t zeros = UINT64_C(0x3030303030303030);
    const uint64_t group = UINT64_C(100000000);
    uint64_t rest[2];
    size_t groups = 0;
    while (value >= group) {
        rest[groups++] = value % group;
        value /= group;
    }
    const uint64_t digits = fdn_decimal_digits(value);
    /* The last digit stays, also when it is a zero. */
    const unsigned leading = fdn_lowest_bit(digits | UINT64_C(1) << 56U) / 8U;
    uint64_t word = (digits | zeros) >> (8U * leading);
    size_t length = 8U - leading;
    char last = 0;
    if (negative) {
        last = (char)(word >> 56U);
        word = word << 8U | (uint64_t)'-';
        length += 1U;
    }
    memcpy(data, &word, sizeof(word));
    if (length > 8U) data[8] = last;
    while (groups != 0) {
        word = fdn_decimal_digits(rest[--groups]) | zeros;
        memcpy(data + length, &word, sizeof(word));
        length += 8U;
    }
    return length;
}

#else
static size_t fdn_write_integer(char *data, uint64_t value, bool negative) {
    char buffer[24];
    size_t start = sizeof(buffer);
    do {
        buffer[--start] = (char)('0' + (char)(value % 10U));
        value /= 10U;
    } while (value != 0);
    if (negative) buffer[--start] = '-';
    memcpy(data, buffer + start, sizeof(buffer) - start);
    return sizeof(buffer) - start;
}
#endif

static fdn_string fdn_format_integer(uint64_t value, bool negative) {
    char *data = fdn_alloc(value < (negative ? UINT64_C(10000000) : UINT64_C(100000000)) ? 8U : 24U);
    const size_t length = fdn_write_integer(data, value, negative);
    return (fdn_string){data, length, 1};
}

static fdn_text fdn_text_integer(uint64_t value, bool negative) {
#if UINTPTR_MAX > 0xffffffffU
    /* The longest number has 20 bytes, and the last byte of the value holds the length. */
    fdn_text result = {NULL, 0, 0};
    const size_t length = fdn_write_integer((char *)&result, value, negative);
    result.state |= FDN_TEXT_MARK | (length << FDN_TEXT_SHIFT);
    return result;
#else
    char bytes[24];
    const size_t length = fdn_write_integer(bytes, value, negative);
    return fdn_text_copy(bytes, length);
#endif
}

#define FDN_DEFINE_SIGNED_FORMAT(TYPE, NAME)                                              \
    fdn_string foundation_runtime_format_##NAME(TYPE value) {                            \
        const uint64_t bits = (uint64_t)(int64_t)value;                                  \
        return fdn_format_integer(value < 0 ? UINT64_C(0) - bits : bits, value < 0);      \
    }                                                                                    \
    fdn_text foundation_text_##NAME(TYPE value) {                                        \
        const uint64_t bits = (uint64_t)(int64_t)value;                                  \
        return fdn_text_integer(value < 0 ? UINT64_C(0) - bits : bits, value < 0);        \
    }

#define FDN_DEFINE_UNSIGNED_FORMAT(TYPE, NAME)                                            \
    fdn_string foundation_runtime_format_##NAME(TYPE value) {                            \
        return fdn_format_integer((uint64_t)value, false);                                \
    }                                                                                    \
    fdn_text foundation_text_##NAME(TYPE value) {                                        \
        return fdn_text_integer((uint64_t)value, false);                                  \
    }

FDN_DEFINE_SIGNED_FORMAT(int8_t, i8)
FDN_DEFINE_SIGNED_FORMAT(int16_t, i16)
FDN_DEFINE_SIGNED_FORMAT(int32_t, i32)
FDN_DEFINE_SIGNED_FORMAT(int64_t, i64)
FDN_DEFINE_SIGNED_FORMAT(intptr_t, isize)
FDN_DEFINE_UNSIGNED_FORMAT(uint8_t, u8)
FDN_DEFINE_UNSIGNED_FORMAT(uint16_t, u16)
FDN_DEFINE_UNSIGNED_FORMAT(uint32_t, u32)
FDN_DEFINE_UNSIGNED_FORMAT(uint64_t, u64)
FDN_DEFINE_UNSIGNED_FORMAT(size_t, usize)

#undef FDN_DEFINE_SIGNED_FORMAT
#undef FDN_DEFINE_UNSIGNED_FORMAT

fdn_string foundation_runtime_format_u64_base(uint64_t value, uint32_t base) {
    if (base < 2 || base > 36) {
        fdn_panic_cstr("number base must be from 2 to 36");
    }
    char buffer[64];
    size_t start = sizeof(buffer);
    do {
        buffer[--start] = "0123456789abcdefghijklmnopqrstuvwxyz"[value % base];
        value /= base;
    } while (value != 0);
    return foundation_runtime_string_copy(
        &(fdn_string){buffer + start, sizeof(buffer) - start, 0});
}

int32_t foundation_runtime_parse_u64(const fdn_string *value, uint64_t *result) {
    if (value == NULL || result == NULL || (value->data == NULL && value->length != 0)) {
        return FDN_PARSE_INVALID;
    }
    if (value->length == 0) {
        return FDN_PARSE_EMPTY;
    }
    return fdn_parse_decimal(value, 0, UINT64_MAX / 10, UINT64_MAX % 10, result);
}

int32_t foundation_runtime_parse_i64(const fdn_string *value, int64_t *result) {
    uint64_t magnitude;
    if (value == NULL || result == NULL || (value->data == NULL && value->length != 0)) {
        return FDN_PARSE_INVALID;
    }
    if (value->length == 0) {
        return FDN_PARSE_EMPTY;
    }
    const bool negative = value->data[0] == '-';
    const uint64_t maximum = (uint64_t)INT64_MAX;
    const int32_t status = fdn_parse_decimal(value, negative ? 1 : 0, maximum / 10,
                                             (unsigned)(maximum % 10) + negative, &magnitude);
    if (status != FDN_PARSE_OK) {
        return status;
    }
    if (negative && magnitude == maximum + 1) {
        *result = INT64_MIN;
    } else {
        *result = negative ? -(int64_t)magnitude : (int64_t)magnitude;
    }
    return FDN_PARSE_OK;
}
