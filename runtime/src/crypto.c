#include "foundation/runtime.h"
#include "bytes_internal.h"
#include "core_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__)) && \
    !defined(_MSC_VER) && !defined(FOUNDATION_FREESTANDING)
#define FDN_CRYPTO_X86 1
#if !defined(FDN_SHA256_SCALAR_ONLY)
#define FDN_SHA256_X86 1
#endif
#include <cpuid.h>
#include <immintrin.h>
#include <stdatomic.h>
#endif

/* The instructions for SHA-256 are optional on ARM64. A build that cannot count on them asks the
   system, which needs a compiler that offers them to a single function. */
#if defined(__aarch64__) && defined(__ARM_NEON) && \
    (defined(__GNUC__) || defined(__clang__)) && !defined(_MSC_VER) && \
    defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ && \
    !defined(FOUNDATION_FREESTANDING) && !defined(FDN_SHA256_SCALAR_ONLY)
#if defined(__ARM_FEATURE_SHA2)
#define FDN_SHA256_ARM 1
#define FDN_SHA256_ARM_TARGET
#elif defined(__linux__) && ((defined(__clang__) && __clang_major__ >= 17) || \
                             (!defined(__clang__) && __GNUC__ >= 9))
#include <sys/auxv.h>
#if defined(HWCAP_SHA2)
#define FDN_SHA256_ARM 1
#define FDN_SHA256_ARM_DETECT 1
#define FDN_SHA256_ARM_TARGET __attribute__((target("+sha2")))
#endif
#endif
#if defined(FDN_SHA256_ARM)
#include <arm_neon.h>
#endif
#endif

#if defined(__APPLE__)
extern void arc4random_buf(void *buffer, size_t length);
#endif

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#else
#include <pthread.h>
#include <unistd.h>
#if defined(__linux__)
#include <sys/random.h>
#endif
#endif

typedef struct fdn_bytes_builder {
    uint8_t *data;
    size_t length;
    size_t capacity;
    size_t limit;
} fdn_bytes_builder;

typedef struct fdn_sha256 {
    uint32_t state[8];
    uint64_t length;
    uint8_t block[64];
    size_t block_length;
} fdn_sha256;

typedef struct fdn_secret_entry {
    struct fdn_secret_entry *next;
    char *key;
    size_t key_length;
    uint8_t *value;
    size_t value_length;
} fdn_secret_entry;

typedef struct fdn_secret_memory {
#if defined(_WIN32)
    CRITICAL_SECTION lock;
#else
    pthread_mutex_t lock;
#endif
    uint64_t references;
    fdn_secret_entry *entries;
} fdn_secret_memory;

static const uint32_t fdn_sha256_constants[64] = {
    UINT32_C(0x428a2f98), UINT32_C(0x71374491), UINT32_C(0xb5c0fbcf), UINT32_C(0xe9b5dba5),
    UINT32_C(0x3956c25b), UINT32_C(0x59f111f1), UINT32_C(0x923f82a4), UINT32_C(0xab1c5ed5),
    UINT32_C(0xd807aa98), UINT32_C(0x12835b01), UINT32_C(0x243185be), UINT32_C(0x550c7dc3),
    UINT32_C(0x72be5d74), UINT32_C(0x80deb1fe), UINT32_C(0x9bdc06a7), UINT32_C(0xc19bf174),
    UINT32_C(0xe49b69c1), UINT32_C(0xefbe4786), UINT32_C(0x0fc19dc6), UINT32_C(0x240ca1cc),
    UINT32_C(0x2de92c6f), UINT32_C(0x4a7484aa), UINT32_C(0x5cb0a9dc), UINT32_C(0x76f988da),
    UINT32_C(0x983e5152), UINT32_C(0xa831c66d), UINT32_C(0xb00327c8), UINT32_C(0xbf597fc7),
    UINT32_C(0xc6e00bf3), UINT32_C(0xd5a79147), UINT32_C(0x06ca6351), UINT32_C(0x14292967),
    UINT32_C(0x27b70a85), UINT32_C(0x2e1b2138), UINT32_C(0x4d2c6dfc), UINT32_C(0x53380d13),
    UINT32_C(0x650a7354), UINT32_C(0x766a0abb), UINT32_C(0x81c2c92e), UINT32_C(0x92722c85),
    UINT32_C(0xa2bfe8a1), UINT32_C(0xa81a664b), UINT32_C(0xc24b8b70), UINT32_C(0xc76c51a3),
    UINT32_C(0xd192e819), UINT32_C(0xd6990624), UINT32_C(0xf40e3585), UINT32_C(0x106aa070),
    UINT32_C(0x19a4c116), UINT32_C(0x1e376c08), UINT32_C(0x2748774c), UINT32_C(0x34b0bcb5),
    UINT32_C(0x391c0cb3), UINT32_C(0x4ed8aa4a), UINT32_C(0x5b9cca4f), UINT32_C(0x682e6ff3),
    UINT32_C(0x748f82ee), UINT32_C(0x78a5636f), UINT32_C(0x84c87814), UINT32_C(0x8cc70208),
    UINT32_C(0x90befffa), UINT32_C(0xa4506ceb), UINT32_C(0xbef9a3f7), UINT32_C(0xc67178f2),
};

#if defined(FDN_CRYPTO_X86)
static unsigned fdn_crypto_avx_level(void) {
    static atomic_uint capability;
    unsigned selected = atomic_load_explicit(&capability, memory_order_relaxed);
    if (selected == 0) {
        unsigned eax, ebx, ecx, edx;
        selected = 1;
        if (__get_cpuid(1, &eax, &ebx, &ecx, &edx) &&
            (ecx & (bit_AVX | bit_OSXSAVE)) == (bit_AVX | bit_OSXSAVE)) {
            __asm__ __volatile__("xgetbv" : "=a"(eax), "=d"(edx) : "c"(0));
            if ((eax & 6U) == 6U) {
                selected = 2;
                if (__get_cpuid_count(7, 0, &eax, &ebx, &ecx, &edx) &&
                    (ebx & bit_AVX2) != 0) {
                    selected = 3;
                }
            }
        }
        atomic_store_explicit(&capability, selected, memory_order_relaxed);
    }
    return selected;
}

#define FDN_CRYPTO_HAS_AVX() (fdn_crypto_avx_level() >= 2)
#define FDN_CRYPTO_HAS_AVX2() (fdn_crypto_avx_level() == 3)
#endif

static uint32_t fdn_rotate_right(uint32_t value, uint32_t count) {
    return (value >> count) | (value << (32U - count));
}

static uint32_t fdn_load_u32_be(const uint8_t *value) {
    return ((uint32_t)value[0] << 24U) | ((uint32_t)value[1] << 16U) |
           ((uint32_t)value[2] << 8U) | (uint32_t)value[3];
}

static void fdn_store_u32_be(uint8_t *output, uint32_t value) {
    output[0] = (uint8_t)(value >> 24U);
    output[1] = (uint8_t)(value >> 16U);
    output[2] = (uint8_t)(value >> 8U);
    output[3] = (uint8_t)value;
}

static void fdn_secure_zero(void *value, size_t length) {
#if (defined(__GNUC__) || defined(__clang__)) && !defined(_MSC_VER) && \
    !defined(FOUNDATION_FREESTANDING) && !defined(__wasm__)
    if (length != 0) {
        memset(value, 0, length);
        // Keep the writes even when the caller releases the storage immediately.
        __asm__ __volatile__("" : : "r"(value) : "memory");
    }
#else
    volatile uint8_t *bytes = value;
    while (length != 0) {
        *bytes = 0;
        ++bytes;
        --length;
    }
#endif
}

static const uint8_t fdn_aes_sbox[256] = {
    0x63, 0x7c, 0x77, 0x7b, 0xf2, 0x6b, 0x6f, 0xc5, 0x30, 0x01, 0x67, 0x2b, 0xfe, 0xd7,
    0xab, 0x76, 0xca, 0x82, 0xc9, 0x7d, 0xfa, 0x59, 0x47, 0xf0, 0xad, 0xd4, 0xa2, 0xaf,
    0x9c, 0xa4, 0x72, 0xc0, 0xb7, 0xfd, 0x93, 0x26, 0x36, 0x3f, 0xf7, 0xcc, 0x34, 0xa5,
    0xe5, 0xf1, 0x71, 0xd8, 0x31, 0x15, 0x04, 0xc7, 0x23, 0xc3, 0x18, 0x96, 0x05, 0x9a,
    0x07, 0x12, 0x80, 0xe2, 0xeb, 0x27, 0xb2, 0x75, 0x09, 0x83, 0x2c, 0x1a, 0x1b, 0x6e,
    0x5a, 0xa0, 0x52, 0x3b, 0xd6, 0xb3, 0x29, 0xe3, 0x2f, 0x84, 0x53, 0xd1, 0x00, 0xed,
    0x20, 0xfc, 0xb1, 0x5b, 0x6a, 0xcb, 0xbe, 0x39, 0x4a, 0x4c, 0x58, 0xcf, 0xd0, 0xef,
    0xaa, 0xfb, 0x43, 0x4d, 0x33, 0x85, 0x45, 0xf9, 0x02, 0x7f, 0x50, 0x3c, 0x9f, 0xa8,
    0x51, 0xa3, 0x40, 0x8f, 0x92, 0x9d, 0x38, 0xf5, 0xbc, 0xb6, 0xda, 0x21, 0x10, 0xff,
    0xf3, 0xd2, 0xcd, 0x0c, 0x13, 0xec, 0x5f, 0x97, 0x44, 0x17, 0xc4, 0xa7, 0x7e, 0x3d,
    0x64, 0x5d, 0x19, 0x73, 0x60, 0x81, 0x4f, 0xdc, 0x22, 0x2a, 0x90, 0x88, 0x46, 0xee,
    0xb8, 0x14, 0xde, 0x5e, 0x0b, 0xdb, 0xe0, 0x32, 0x3a, 0x0a, 0x49, 0x06, 0x24, 0x5c,
    0xc2, 0xd3, 0xac, 0x62, 0x91, 0x95, 0xe4, 0x79, 0xe7, 0xc8, 0x37, 0x6d, 0x8d, 0xd5,
    0x4e, 0xa9, 0x6c, 0x56, 0xf4, 0xea, 0x65, 0x7a, 0xae, 0x08, 0xba, 0x78, 0x25, 0x2e,
    0x1c, 0xa6, 0xb4, 0xc6, 0xe8, 0xdd, 0x74, 0x1f, 0x4b, 0xbd, 0x8b, 0x8a, 0x70, 0x3e,
    0xb5, 0x66, 0x48, 0x03, 0xf6, 0x0e, 0x61, 0x35, 0x57, 0xb9, 0x86, 0xc1, 0x1d, 0x9e,
    0xe1, 0xf8, 0x98, 0x11, 0x69, 0xd9, 0x8e, 0x94, 0x9b, 0x1e, 0x87, 0xe9, 0xce, 0x55,
    0x28, 0xdf, 0x8c, 0xa1, 0x89, 0x0d, 0xbf, 0xe6, 0x42, 0x68, 0x41, 0x99, 0x2d, 0x0f,
    0xb0, 0x54, 0xbb, 0x16,
};

static uint8_t fdn_aes_xtime(uint8_t value) {
    return (uint8_t)((value << 1U) ^ ((value >> 7U) * UINT8_C(0x1b)));
}

static void fdn_aes_expand_256(const uint8_t key[32], uint8_t round_keys[240]) {
    uint8_t temporary[4];
    uint8_t rcon = 1;
    size_t generated = 32;
    size_t index;
    (void)memcpy(round_keys, key, 32);
    while (generated < 240) {
        (void)memcpy(temporary, round_keys + generated - 4, 4);
        if (generated % 32 == 0) {
            const uint8_t first = temporary[0];
            temporary[0] = fdn_aes_sbox[temporary[1]] ^ rcon;
            temporary[1] = fdn_aes_sbox[temporary[2]];
            temporary[2] = fdn_aes_sbox[temporary[3]];
            temporary[3] = fdn_aes_sbox[first];
            rcon = fdn_aes_xtime(rcon);
        } else if (generated % 32 == 16) {
            for (index = 0; index < 4; ++index) {
                temporary[index] = fdn_aes_sbox[temporary[index]];
            }
        }
        for (index = 0; index < 4 && generated < 240; ++index) {
            round_keys[generated] = round_keys[generated - 32] ^ temporary[index];
            ++generated;
        }
    }
    fdn_secure_zero(temporary, sizeof(temporary));
}

static void fdn_aes_add_round_key(uint8_t state[16], const uint8_t key[16]) {
    size_t index;
    for (index = 0; index < 16; ++index) {
        state[index] ^= key[index];
    }
}

static void fdn_aes_sub_bytes(uint8_t state[16]) {
    size_t index;
    for (index = 0; index < 16; ++index) {
        state[index] = fdn_aes_sbox[state[index]];
    }
}

static void fdn_aes_shift_rows(uint8_t state[16]) {
    uint8_t temporary;
    temporary = state[1];
    state[1] = state[5];
    state[5] = state[9];
    state[9] = state[13];
    state[13] = temporary;

    temporary = state[2];
    state[2] = state[10];
    state[10] = temporary;
    temporary = state[6];
    state[6] = state[14];
    state[14] = temporary;

    temporary = state[15];
    state[15] = state[11];
    state[11] = state[7];
    state[7] = state[3];
    state[3] = temporary;
}

static void fdn_aes_mix_columns(uint8_t state[16]) {
    size_t column;
    for (column = 0; column < 4; ++column) {
        uint8_t *value = state + column * 4;
        const uint8_t total = value[0] ^ value[1] ^ value[2] ^ value[3];
        const uint8_t first = value[0];
        value[0] ^= total ^ fdn_aes_xtime(value[0] ^ value[1]);
        value[1] ^= total ^ fdn_aes_xtime(value[1] ^ value[2]);
        value[2] ^= total ^ fdn_aes_xtime(value[2] ^ value[3]);
        value[3] ^= total ^ fdn_aes_xtime(value[3] ^ first);
    }
}

static void fdn_aes_encrypt_block(const uint8_t input[16], uint8_t output[16],
                                  const uint8_t round_keys[240]) {
    uint8_t state[16];
    size_t round;
    (void)memcpy(state, input, sizeof(state));
    fdn_aes_add_round_key(state, round_keys);
    for (round = 1; round < 14; ++round) {
        fdn_aes_sub_bytes(state);
        fdn_aes_shift_rows(state);
        fdn_aes_mix_columns(state);
        fdn_aes_add_round_key(state, round_keys + round * 16);
    }
    fdn_aes_sub_bytes(state);
    fdn_aes_shift_rows(state);
    fdn_aes_add_round_key(state, round_keys + 224);
    (void)memcpy(output, state, sizeof(state));
    fdn_secure_zero(state, sizeof(state));
}

static void fdn_gcm_shift_right(uint8_t value[16]) {
    uint8_t carry = 0;
    size_t index;
    for (index = 0; index < 16; ++index) {
        const uint8_t next = value[index] & 1U;
        value[index] = (uint8_t)((value[index] >> 1U) | (carry << 7U));
        carry = next;
    }
}

static void fdn_gcm_multiply(uint8_t value[16], const uint8_t hash[16]) {
    uint8_t product[16] = {0};
    uint8_t factor[16];
    size_t bit;
    size_t index;
    (void)memcpy(factor, hash, sizeof(factor));
    for (bit = 0; bit < 128; ++bit) {
        if ((value[bit / 8] & (uint8_t)(UINT8_C(0x80) >> (bit % 8))) != 0) {
            for (index = 0; index < 16; ++index) {
                product[index] ^= factor[index];
            }
        }
        {
            const uint8_t reduced = factor[15] & 1U;
            fdn_gcm_shift_right(factor);
            if (reduced != 0) {
                factor[0] ^= UINT8_C(0xe1);
            }
        }
    }
    (void)memcpy(value, product, sizeof(product));
    fdn_secure_zero(product, sizeof(product));
    fdn_secure_zero(factor, sizeof(factor));
}

static void fdn_gcm_block(uint8_t state[16], const uint8_t block[16],
                          const uint8_t hash[16]) {
    size_t index;
    for (index = 0; index < 16; ++index) {
        state[index] ^= block[index];
    }
    fdn_gcm_multiply(state, hash);
}

static void fdn_gcm_data(uint8_t state[16], const uint8_t *data, size_t length,
                         const uint8_t hash[16]) {
    uint8_t block[16] = {0};
    while (length >= 16) {
        fdn_gcm_block(state, data, hash);
        data += 16;
        length -= 16;
    }
    if (length != 0) {
        (void)memcpy(block, data, length);
        fdn_gcm_block(state, block, hash);
    }
    fdn_secure_zero(block, sizeof(block));
}

static void fdn_store_u64_be(uint8_t output[8], uint64_t value) {
    size_t index;
    for (index = 0; index < 8; ++index) {
        output[7 - index] = (uint8_t)(value >> (index * 8U));
    }
}

static void fdn_gcm_tag(const uint8_t *associated_data, size_t associated_length,
                        const uint8_t *ciphertext, size_t ciphertext_length,
                        const uint8_t hash[16], const uint8_t mask[16], uint8_t tag[16]) {
    uint8_t state[16] = {0};
    uint8_t lengths[16];
    size_t index;
    fdn_gcm_data(state, associated_data, associated_length, hash);
    fdn_gcm_data(state, ciphertext, ciphertext_length, hash);
    fdn_store_u64_be(lengths, (uint64_t)associated_length * 8U);
    fdn_store_u64_be(lengths + 8, (uint64_t)ciphertext_length * 8U);
    fdn_gcm_block(state, lengths, hash);
    for (index = 0; index < 16; ++index) {
        tag[index] = state[index] ^ mask[index];
    }
    fdn_secure_zero(state, sizeof(state));
    fdn_secure_zero(lengths, sizeof(lengths));
}

static void fdn_gcm_increment(uint8_t counter[16]) {
    size_t index = 16;
    while (index > 12) {
        --index;
        ++counter[index];
        if (counter[index] != 0) {
            break;
        }
    }
}

static void fdn_gcm_crypt(const uint8_t *input, uint8_t *output, size_t length,
                          uint8_t counter[16], const uint8_t round_keys[240]) {
    uint8_t stream[16];
    size_t index;
    while (length != 0) {
        const size_t count = length < 16 ? length : 16;
        fdn_gcm_increment(counter);
        fdn_aes_encrypt_block(counter, stream, round_keys);
        for (index = 0; index < count; ++index) {
            output[index] = input[index] ^ stream[index];
        }
        input += count;
        output += count;
        length -= count;
    }
    fdn_secure_zero(stream, sizeof(stream));
}

static bool fdn_crypto_random(uint8_t *output, size_t length) {
#if defined(_WIN32)
    return length <= ULONG_MAX &&
           BCryptGenRandom(NULL, output, (ULONG)length,
                           BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
#elif defined(__APPLE__)
    arc4random_buf(output, length);
    return true;
#else
    size_t offset = 0;
#if defined(__linux__)
    while (offset < length) {
        const ssize_t count = getrandom(output + offset, length - offset, 0);
        if (count > 0) {
            offset += (size_t)count;
        } else if (count < 0 && errno == EINTR) {
            continue;
        } else {
            break;
        }
    }
    if (offset == length) {
        return true;
    }
#endif
    {
        const int source = open("/dev/urandom", O_RDONLY);
        if (source < 0) {
            return false;
        }
        while (offset < length) {
            const ssize_t count = read(source, output + offset, length - offset);
            if (count > 0) {
                offset += (size_t)count;
            } else if (count < 0 && errno == EINTR) {
                continue;
            } else {
                (void)close(source);
                return false;
            }
        }
        if (close(source) != 0) {
            return false;
        }
    }
    return true;
#endif
}

static fdn_bytes *fdn_bytes_value(uint64_t handle) {
    return (fdn_bytes *)(uintptr_t)handle;
}

#if defined(FDN_BYTE_THREAD_CACHE)
static inline fdn_byte_cache_class fdn_bytes_cache_bin(size_t capacity) {
    switch (capacity) {
        case 8: return FDN_BYTE_CACHE_8;
        case 64: return FDN_BYTE_CACHE_64;
        case 256: return FDN_BYTE_CACHE_256;
        case 1024: return FDN_BYTE_CACHE_1024;
        default: return FDN_BYTE_CACHE_COUNT;
    }
}

static inline bool fdn_bytes_cache_uses_alignment(size_t capacity) {
    return capacity == 256 || capacity == 1024;
}

static inline uint8_t *fdn_bytes_cache_payload(fdn_bytes *owner, size_t capacity) {
    uint8_t *payload = (uint8_t *)(owner + 1);
    if (!fdn_bytes_cache_uses_alignment(capacity)) return payload;
    const uintptr_t aligned = ((uintptr_t)payload + 63) & ~(uintptr_t)63;
    return __builtin_assume_aligned((void *)aligned, 64);
}
#endif

static fdn_bytes *fdn_bytes_allocate(size_t length) {
    size_t capacity = length;
#if defined(FDN_BYTE_THREAD_CACHE)
    if (length != 0 && length < 8) capacity = 8;
#endif
    if (length > SIZE_MAX - sizeof(fdn_bytes)) {
        fdn_panic_cstr("byte allocation size overflow");
    }
    fdn_bytes *result;
#if defined(FDN_BYTE_THREAD_CACHE)
    const fdn_byte_cache_class bin = fdn_bytes_cache_bin(capacity);
    if (bin != FDN_BYTE_CACHE_COUNT) {
        void *storage;
        const int32_t status =
            fdn_try_alloc_cached_bytes(sizeof(*result) + capacity +
                (fdn_bytes_cache_uses_alignment(capacity) ? 63 : 0), bin, &storage);
        if (status != FDN_ALLOCATION_OK) fdn_panic_allocation(status);
        result = storage;
    } else
#endif
    {
        result = fdn_alloc(sizeof(*result) + capacity);
    }
#if defined(FDN_BYTE_THREAD_CACHE)
    result->data = length == 0 ? NULL : fdn_bytes_cache_payload(result, capacity);
#else
    result->data = length == 0 ? NULL : (uint8_t *)(result + 1);
#endif
    result->length = length;
    result->capacity = capacity;
    result->inline_data = true;
    return result;
}

static uint64_t fdn_bytes_create(const uint8_t *value, size_t length) {
    fdn_bytes *result = fdn_bytes_allocate(length);
    if (length != 0) {
        (void)memcpy(result->data, value, length);
    }
    return (uint64_t)(uintptr_t)result;
}

static void fdn_bytes_release(fdn_bytes *value) {
    if (value == NULL) {
        return;
    }
#if (defined(__GNUC__) || defined(__clang__)) && !defined(_MSC_VER) && \
    !defined(FOUNDATION_FREESTANDING) && !defined(__wasm__)
#if defined(FDN_BYTE_THREAD_CACHE)
    if (value->inline_data) {
        const size_t capacity = value->capacity;
        switch (capacity) {
            case 8:
                memset(value, 0, sizeof(*value) + 8);
                __asm__ __volatile__("" : : "r"(value) : "memory");
                fdn_dealloc_cached_bytes(value, FDN_BYTE_CACHE_8);
                return;
            case 64:
                memset(value, 0, sizeof(*value) + 64);
                __asm__ __volatile__("" : : "r"(value) : "memory");
                fdn_dealloc_cached_bytes(value, FDN_BYTE_CACHE_64);
                return;
            // A legacy inline payload can be reused only at its existing address.
            case 256: {
                uint8_t *payload = value->data;
                if (((uintptr_t)payload & 63) != 0) break;
                memset(payload, 0, 256);
                memset(value, 0, sizeof(*value));
                __asm__ __volatile__("" : : "r"(value), "r"(payload) : "memory");
                fdn_dealloc_cached_bytes(value, FDN_BYTE_CACHE_256);
                return;
            }
            case 1024: {
                uint8_t *payload = value->data;
                if (((uintptr_t)payload & 63) != 0) break;
                memset(payload, 0, 1024);
                memset(value, 0, sizeof(*value));
                __asm__ __volatile__("" : : "r"(value), "r"(payload) : "memory");
                fdn_dealloc_cached_bytes(value, FDN_BYTE_CACHE_1024);
                return;
            }
        }
    }
#endif
    if (value->inline_data && value->capacity < 128 - sizeof(*value)) {
        const size_t length = sizeof(*value) + value->capacity;
        uint8_t *bytes = (uint8_t *)value;
        if (length >= 64) {
            memset(bytes, 0, 64);
            memset(bytes + length - 64, 0, 64);
        } else if (length >= 32) {
            memset(bytes, 0, 32);
            memset(bytes + length - 32, 0, 32);
        } else {
            fdn_secure_zero(bytes, length);
        }
        // Keep the writes even when the caller releases the storage immediately.
        __asm__ __volatile__("" : : "r"(bytes) : "memory");
        fdn_dealloc(value);
        return;
    }
#endif
    if (value->data != NULL) {
        fdn_secure_zero(value->data, value->capacity);
        if (!value->inline_data) {
            fdn_dealloc(value->data);
        }
    }
    fdn_secure_zero(value, sizeof(*value));
    fdn_dealloc(value);
}

static fdn_bytes_builder *fdn_bytes_builder_value(uint64_t handle) {
    return (fdn_bytes_builder *)(uintptr_t)handle;
}

static bool fdn_bytes_builder_reserve(fdn_bytes_builder *builder, size_t count) {
    size_t required;
    size_t capacity;
    uint8_t *data;
    if (count > builder->limit - builder->length || count > SIZE_MAX - builder->length) {
        return false;
    }
    required = builder->length + count;
    if (required <= builder->capacity) {
        return true;
    }
    capacity = builder->capacity == 0 ? 64 : builder->capacity;
    while (capacity < required) {
        if (capacity > SIZE_MAX / 2) {
            capacity = required;
            break;
        }
        capacity *= 2;
    }
    if (capacity > builder->limit) {
        capacity = builder->limit;
    }
    if (capacity < required) {
        return false;
    }
    data = fdn_alloc(capacity);
    if (builder->length != 0) {
        (void)memcpy(data, builder->data, builder->length);
    }
    if (builder->data != NULL) {
        fdn_secure_zero(builder->data, builder->capacity);
        fdn_dealloc(builder->data);
    }
    builder->data = data;
    builder->capacity = capacity;
    return true;
}

static void fdn_bytes_builder_release(fdn_bytes_builder *builder) {
    if (builder == NULL) {
        return;
    }
    if (builder->data != NULL) {
        fdn_secure_zero(builder->data, builder->capacity);
        fdn_dealloc(builder->data);
    }
    fdn_secure_zero(builder, sizeof(*builder));
    fdn_dealloc(builder);
}

static void fdn_sha256_transform(fdn_sha256 *context, const uint8_t block[64]) {
    uint32_t words[16];
    uint32_t a;
    uint32_t b;
    uint32_t c;
    uint32_t d;
    uint32_t e;
    uint32_t f;
    uint32_t g;
    uint32_t h;
    size_t index;

    for (index = 0; index < 16; ++index) {
        words[index] = fdn_load_u32_be(block + index * 4);
    }

    a = context->state[0];
    b = context->state[1];
    c = context->state[2];
    d = context->state[3];
    e = context->state[4];
    f = context->state[5];
    g = context->state[6];
    h = context->state[7];
    for (size_t group = 0; group < 64; group += 16) {
#if defined(__clang__)
#pragma clang loop unroll(full)
#elif defined(__GNUC__)
#pragma GCC unroll 16
#endif
        for (size_t slot = 0; slot < 16; ++slot) {
            const uint32_t sum1 = fdn_rotate_right(e, 6) ^ fdn_rotate_right(e, 11) ^
                                  fdn_rotate_right(e, 25);
            const uint32_t choice = (e & f) ^ ((~e) & g);
            const uint32_t first =
                h + sum1 + choice + fdn_sha256_constants[group + slot] + words[slot];
            const uint32_t sum0 = fdn_rotate_right(a, 2) ^ fdn_rotate_right(a, 13) ^
                                  fdn_rotate_right(a, 22);
            const uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
            const uint32_t second = sum0 + majority;
            h = g;
            g = f;
            f = e;
            e = d + first;
            d = c;
            c = b;
            b = a;
            a = first + second;
            // Reuse the consumed word to prepare the next group of rounds.
            if (group < 48) {
                const uint32_t older = words[(slot + 1U) & 15U];
                const uint32_t newer = words[(slot + 14U) & 15U];
                const uint32_t left = fdn_rotate_right(older, 7) ^
                                      fdn_rotate_right(older, 18) ^ (older >> 3U);
                const uint32_t right = fdn_rotate_right(newer, 17) ^
                                       fdn_rotate_right(newer, 19) ^ (newer >> 10U);
                words[slot] += left + words[(slot + 9U) & 15U] + right;
            }
        }
    }
    context->state[0] += a;
    context->state[1] += b;
    context->state[2] += c;
    context->state[3] += d;
    context->state[4] += e;
    context->state[5] += f;
    context->state[6] += g;
    context->state[7] += h;
    fdn_secure_zero(words, sizeof(words));
}

static const uint32_t fdn_sha256_initial_state[8] = {
    UINT32_C(0x6a09e667), UINT32_C(0xbb67ae85), UINT32_C(0x3c6ef372),
    UINT32_C(0xa54ff53a), UINT32_C(0x510e527f), UINT32_C(0x9b05688c),
    UINT32_C(0x1f83d9ab), UINT32_C(0x5be0cd19),
};

static void fdn_sha256_init(fdn_sha256 *context) {
    (void)memcpy(context->state, fdn_sha256_initial_state, sizeof(fdn_sha256_initial_state));
    context->length = 0;
    context->block_length = 0;
}

#if defined(FDN_SHA256_X86)
static bool fdn_sha256_has_x86(void) {
    static atomic_uint capability;
    unsigned selected = atomic_load_explicit(&capability, memory_order_relaxed);
    if (selected == 0) {
        unsigned eax, ebx, ecx, edx;
        const bool available = __get_cpuid(1, &eax, &ebx, &ecx, &edx) &&
                               (ecx & bit_SSSE3) != 0 && (ecx & bit_SSE4_1) != 0 &&
                               __get_cpuid_count(7, 0, &eax, &ebx, &ecx, &edx) &&
                               (ebx & bit_SHA) != 0;
        selected = available ? 2 : 1;
        atomic_store_explicit(&capability, selected, memory_order_relaxed);
    }
    return selected == 2;
}

__attribute__((target("sha,ssse3,sse4.1"), always_inline))
static inline void fdn_sha256_schedule(__m128i *left, __m128i *right,
                                     __m128i words[4]) {
    __m128i abef = *left;
    __m128i cdgh = *right;
    const __m128i previous_abef = abef;
    const __m128i previous_cdgh = cdgh;
#if defined(__clang__)
#pragma clang loop unroll(full)
#else
#pragma GCC unroll 16
#endif
    for (size_t group = 0; group < 16; ++group) {
        const size_t slot = group & 3;
        if (group >= 4) {
            const __m128i recent = words[(slot + 3) & 3];
            const __m128i middle = _mm_alignr_epi8(recent, words[(slot + 2) & 3], 4);
            const __m128i first_step = _mm_sha256msg1_epu32(words[slot],
                                                          words[(slot + 1) & 3]);
            words[slot] = _mm_sha256msg2_epu32(_mm_add_epi32(first_step, middle), recent);
        }
        const __m128i constants = _mm_loadu_si128(
            (const __m128i_u *)(fdn_sha256_constants + group * 4));
        const __m128i rounds = _mm_add_epi32(words[slot], constants);
        cdgh = _mm_sha256rnds2_epu32(cdgh, abef, rounds);
        abef = _mm_sha256rnds2_epu32(abef, cdgh, _mm_shuffle_epi32(rounds, 0x0e));
    }
    abef = _mm_add_epi32(abef, previous_abef);
    cdgh = _mm_add_epi32(cdgh, previous_cdgh);
    *left = abef;
    *right = cdgh;
}

__attribute__((target("sha,ssse3,sse4.1"), always_inline))
static inline void fdn_sha256_one_block(const uint8_t value[64], __m128i reverse_words,
                                       __m128i *left, __m128i *right, __m128i words[4]) {
    for (size_t group = 0; group < 4; ++group) {
        const __m128i input = _mm_loadu_si128((const __m128i_u *)(value + group * 16));
        words[group] = _mm_shuffle_epi8(input, reverse_words);
    }
    fdn_sha256_schedule(left, right, words);
}

__attribute__((target("sha,ssse3,sse4.1,avx"), always_inline))
static inline void fdn_sha256_finish_full_block(uint64_t bits, __m128i *left, __m128i *right,
                                             __m128i words[4]) {
    const __m128i zero = _mm_setzero_si128();
    words[0] = _mm_setr_epi32(INT32_MIN, 0, 0, 0);
    words[1] = zero;
    words[2] = zero;
    words[3] = _mm_setr_epi32(0, 0, (int)(uint32_t)(bits >> 32), (int)(uint32_t)bits);
    fdn_sha256_schedule(left, right, words);
}

__attribute__((target("sha,ssse3,sse4.1,avx"), noinline))
static void fdn_sha256_digest_x86(const uint8_t *value, size_t length, uint8_t output[32]) {
    const __m128i reverse_words = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4,
                                               11, 10, 9, 8, 15, 14, 13, 12);
    const __m128i first = _mm_loadu_si128((const __m128i_u *)(fdn_sha256_initial_state));
    const __m128i last = _mm_loadu_si128((const __m128i_u *)(fdn_sha256_initial_state + 4));

    /* SHA256RNDS2 interleaves ABEF with CDGH. */
    const __m128i abcd = _mm_shuffle_epi32(first, 0xb1);
    const __m128i efgh = _mm_shuffle_epi32(last, 0x1b);
    __m128i abef = _mm_alignr_epi8(abcd, efgh, 8);
    __m128i cdgh = _mm_blend_epi16(efgh, abcd, 0xf0);
    __m128i words[4];
    const uint64_t bits = (uint64_t)length * 8U;
    while (length >= 64) {
        fdn_sha256_one_block(value, reverse_words, &abef, &cdgh, words);
        value += 64;
        length -= 64;
    }

    if (length == 0) {
        fdn_sha256_finish_full_block(bits, &abef, &cdgh, words);
    } else {
        uint8_t tail[64] = {0};
        (void)memcpy(tail, value, length);
        tail[length] = UINT8_C(0x80);
        if (length >= 56) {
            fdn_sha256_one_block(tail, reverse_words, &abef, &cdgh, words);
            memset(tail, 0, sizeof(tail));
        }
        fdn_store_u32_be(tail + 56, (uint32_t)(bits >> 32));
        fdn_store_u32_be(tail + 60, (uint32_t)bits);
        fdn_sha256_one_block(tail, reverse_words, &abef, &cdgh, words);
        fdn_secure_zero(tail, sizeof(tail));
    }

    const __m128i first_half = _mm_shuffle_epi32(abef, 0x1b);
    const __m128i last_half = _mm_shuffle_epi32(cdgh, 0xb1);
    const __m128i high = _mm_blend_epi16(first_half, last_half, 0xf0);
    const __m128i low = _mm_alignr_epi8(last_half, first_half, 8);
    _mm_storeu_si128((__m128i_u *)output, _mm_shuffle_epi8(high, reverse_words));
    _mm_storeu_si128((__m128i_u *)(output + 16), _mm_shuffle_epi8(low, reverse_words));
    fdn_secure_zero(words, sizeof(words));
}

__attribute__((target("sha,ssse3,sse4.1")))
static void fdn_sha256_blocks_x86(fdn_sha256 *context, const uint8_t *value, size_t count,
                                 uint8_t *output) {
    const __m128i reverse_words = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4,
                                               11, 10, 9, 8, 15, 14, 13, 12);
    const __m128i first = _mm_loadu_si128((const __m128i_u *)(context->state));
    const __m128i last = _mm_loadu_si128((const __m128i_u *)(context->state + 4));

    /* SHA256RNDS2 interleaves ABEF with CDGH. */
    const __m128i abcd = _mm_shuffle_epi32(first, 0xb1);
    const __m128i efgh = _mm_shuffle_epi32(last, 0x1b);
    __m128i abef = _mm_alignr_epi8(abcd, efgh, 8);
    __m128i cdgh = _mm_blend_epi16(efgh, abcd, 0xf0);
    __m128i words[4];

    for (size_t block = 0; block < count; ++block) {
        fdn_sha256_one_block(value, reverse_words, &abef, &cdgh, words);
        value += 64;
    }

    const __m128i first_half = _mm_shuffle_epi32(abef, 0x1b);
    const __m128i last_half = _mm_shuffle_epi32(cdgh, 0xb1);
    const __m128i high = _mm_blend_epi16(first_half, last_half, 0xf0);
    const __m128i low = _mm_alignr_epi8(last_half, first_half, 8);
    if (output != NULL) {
        _mm_storeu_si128((__m128i_u *)output, _mm_shuffle_epi8(high, reverse_words));
        _mm_storeu_si128((__m128i_u *)(output + 16), _mm_shuffle_epi8(low, reverse_words));
    } else {
        _mm_storeu_si128((__m128i_u *)context->state, high);
        _mm_storeu_si128((__m128i_u *)(context->state + 4), low);
    }
    fdn_secure_zero(words, sizeof(words));
}
#endif

#if defined(FDN_SHA256_ARM)
static bool fdn_sha256_has_arm(void) {
#if defined(FDN_SHA256_ARM_DETECT)
    return (getauxval(AT_HWCAP) & HWCAP_SHA2) != 0;
#else
    return true;
#endif
}

FDN_SHA256_ARM_TARGET
static void fdn_sha256_blocks_arm(fdn_sha256 *context, const uint8_t *value, size_t count) {
    uint32x4_t abcd = vld1q_u32(context->state);
    uint32x4_t efgh = vld1q_u32(context->state + 4);
    uint32x4_t words[4];
    for (size_t block = 0; block < count; ++block) {
        const uint32x4_t previous_abcd = abcd;
        const uint32x4_t previous_efgh = efgh;
        for (size_t group = 0; group < 4; ++group) {
            words[group] = vreinterpretq_u32_u8(vrev32q_u8(vld1q_u8(value + group * 16)));
        }
#if defined(__clang__)
#pragma clang loop unroll(full)
#else
#pragma GCC unroll 16
#endif
        for (size_t group = 0; group < 16; ++group) {
            const size_t slot = group & 3;
            if (group >= 4) {
                words[slot] = vsha256su1q_u32(vsha256su0q_u32(words[slot], words[(slot + 1) & 3]),
                                              words[(slot + 2) & 3], words[(slot + 3) & 3]);
            }
            const uint32x4_t rounds =
                vaddq_u32(words[slot], vld1q_u32(fdn_sha256_constants + group * 4));
            const uint32x4_t before = abcd;
            abcd = vsha256hq_u32(abcd, efgh, rounds);
            efgh = vsha256h2q_u32(efgh, before, rounds);
        }
        abcd = vaddq_u32(abcd, previous_abcd);
        efgh = vaddq_u32(efgh, previous_efgh);
        value += 64;
    }
    vst1q_u32(context->state, abcd);
    vst1q_u32(context->state + 4, efgh);
    fdn_secure_zero(words, sizeof(words));
}
#endif

static void fdn_sha256_blocks(fdn_sha256 *context, const uint8_t *value, size_t count) {
#if defined(FDN_SHA256_X86)
    if (fdn_sha256_has_x86()) {
        fdn_sha256_blocks_x86(context, value, count, NULL);
        return;
    }
#elif defined(FDN_SHA256_ARM)
    if (fdn_sha256_has_arm()) {
        fdn_sha256_blocks_arm(context, value, count);
        return;
    }
#endif
    for (size_t block = 0; block < count; ++block) {
        fdn_sha256_transform(context, value + block * sizeof(context->block));
    }
}

static void fdn_sha256_update(fdn_sha256 *context, const uint8_t *value, size_t length) {
    if (length > (UINT64_MAX - context->length) / 8U) {
        fdn_panic_cstr("SHA-256 input is too large");
    }
    context->length += (uint64_t)length * 8U;
    if (length == 0) {
        return;
    }

    const size_t block_size = sizeof(context->block);
    if (context->block_length != 0) {
        const size_t room = block_size - context->block_length;
        const size_t taken = length < room ? length : room;
        memcpy(context->block + context->block_length, value, taken);
        context->block_length += taken;
        if (context->block_length != block_size) {
            return;
        }
        fdn_sha256_blocks(context, context->block, 1);
        context->block_length = 0;
        value += taken;
        length -= taken;
    }

    const size_t blocks = length / block_size;
    if (blocks != 0) {
        fdn_sha256_blocks(context, value, blocks);
        value += blocks * block_size;
        length %= block_size;
    }
    if (length != 0) {
        memcpy(context->block, value, length);
        context->block_length = length;
    }
}

static void fdn_sha256_store_digest(fdn_sha256 *context, uint8_t output[32]) {
    for (size_t index = 0; index < 8; ++index) {
        fdn_store_u32_be(output + index * 4, context->state[index]);
    }
    fdn_secure_zero(context, sizeof(*context));
}

static void fdn_sha256_final_block(fdn_sha256 *context, uint8_t output[32]) {
#if defined(FDN_SHA256_X86)
    if (fdn_sha256_has_x86()) {
        fdn_sha256_blocks_x86(context, context->block, 1, output);
        fdn_secure_zero(context, sizeof(*context));
        return;
    }
#elif defined(FDN_SHA256_ARM)
    if (fdn_sha256_has_arm()) {
        fdn_sha256_blocks_arm(context, context->block, 1);
        fdn_sha256_store_digest(context, output);
        return;
    }
#endif
    fdn_sha256_transform(context, context->block);
    fdn_sha256_store_digest(context, output);
}

static void fdn_sha256_finish(fdn_sha256 *context, uint8_t output[32]) {
    size_t index;
    context->block[context->block_length++] = UINT8_C(0x80);
    if (context->block_length > 56) {
        (void)memset(context->block + context->block_length, 0,
                     sizeof(context->block) - context->block_length);
        fdn_sha256_blocks(context, context->block, 1);
        context->block_length = 0;
    }
    (void)memset(context->block + context->block_length, 0, 56 - context->block_length);
    for (index = 0; index < 8; ++index) {
        context->block[63 - index] = (uint8_t)(context->length >> (index * 8U));
    }
    fdn_sha256_final_block(context, output);
}

static void fdn_sha256_digest_short(const uint8_t *value, size_t length, uint8_t output[32]) {
    fdn_sha256 context;
    fdn_sha256_init(&context);
    (void)memset(context.block, 0, sizeof(context.block));
    if (length != 0) {
        (void)memcpy(context.block, value, length);
    }
    context.block[length] = UINT8_C(0x80);
    fdn_store_u32_be(context.block + 60, (uint32_t)(length * 8U));
    fdn_sha256_final_block(&context, output);
}

static void fdn_sha256_digest(const uint8_t *value, size_t length, uint8_t output[32]) {
    fdn_sha256 context;
    fdn_sha256_init(&context);
    fdn_sha256_update(&context, value, length);
    fdn_sha256_finish(&context, output);
}

static void fdn_hmac_sha256(const uint8_t *key, size_t key_length, const uint8_t *value,
                            size_t length, uint8_t output[32]) {
    uint8_t normalized[64] = {0};
    uint8_t inner_pad[64];
    uint8_t outer_pad[64];
    uint8_t inner_digest[32];
    fdn_sha256 context;
    size_t index;

    if (key_length > sizeof(normalized)) {
        fdn_sha256_digest(key, key_length, normalized);
    } else if (key_length != 0) {
        (void)memcpy(normalized, key, key_length);
    }
    for (index = 0; index < sizeof(normalized); ++index) {
        inner_pad[index] = normalized[index] ^ UINT8_C(0x36);
        outer_pad[index] = normalized[index] ^ UINT8_C(0x5c);
    }
    fdn_sha256_init(&context);
    fdn_sha256_update(&context, inner_pad, sizeof(inner_pad));
    fdn_sha256_update(&context, value, length);
    fdn_sha256_finish(&context, inner_digest);
    fdn_sha256_init(&context);
    fdn_sha256_update(&context, outer_pad, sizeof(outer_pad));
    fdn_sha256_update(&context, inner_digest, sizeof(inner_digest));
    fdn_sha256_finish(&context, output);
    fdn_secure_zero(normalized, sizeof(normalized));
    fdn_secure_zero(inner_pad, sizeof(inner_pad));
    fdn_secure_zero(outer_pad, sizeof(outer_pad));
    fdn_secure_zero(inner_digest, sizeof(inner_digest));
}

static bool fdn_sha256_accepts(const fdn_sha256 *context, size_t length) {
    return length <= (UINT64_MAX - context->length) / 8U;
}

uint64_t foundation_runtime_bytes_from_text(const fdn_string *value) {
    if (value == NULL || (value->length != 0 && value->data == NULL)) {
        return 0;
    }
    return fdn_bytes_create((const uint8_t *)value->data, value->length);
}

int32_t foundation_runtime_bytes_random(uint64_t length, uint64_t *result) {
    fdn_bytes *value;
    if (result == NULL) {
        return 1;
    }
    *result = 0;
    if (length > UINT64_C(16777216) || length > SIZE_MAX) {
        return 2;
    }
    value = fdn_bytes_allocate((size_t)length);
    if (length != 0) {
        if (!fdn_crypto_random(value->data, (size_t)length)) {
            fdn_bytes_release(value);
            return 3;
        }
    }
    *result = (uint64_t)(uintptr_t)value;
    return 0;
}

#if defined(FDN_CRYPTO_X86)
__attribute__((target("avx2")))
static void fdn_bytes_copy_avx2(uint8_t *destination, const uint8_t *source, size_t length) {
    const size_t head = (32 - ((uintptr_t)source & 31)) & 31;
    if (head != 0) {
        const __m128i first = _mm_loadu_si128((const __m128i_u *)source);
        _mm_storeu_si128((__m128i_u *)destination, first);
        source += head;
        destination += head;
        length -= head;
    }
    while (length >= 128) {
        const __m256i first = _mm256_load_si256((const __m256i *)source);
        const __m256i second = _mm256_load_si256((const __m256i *)(source + 32));
        const __m256i third = _mm256_load_si256((const __m256i *)(source + 64));
        const __m256i fourth = _mm256_load_si256((const __m256i *)(source + 96));
        _mm256_store_si256((__m256i *)destination, first);
        _mm256_store_si256((__m256i *)(destination + 32), second);
        _mm256_store_si256((__m256i *)(destination + 64), third);
        _mm256_store_si256((__m256i *)(destination + 96), fourth);
        source += 128;
        destination += 128;
        length -= 128;
    }
    if (length != 0) {
        const uint8_t *end = source + length;
        uint8_t *output_end = destination + length;
        for (size_t i = 0; i < 128; i += 32) {
            const __m256i tail = _mm256_loadu_si256((const __m256i_u *)(end - 128 + i));
            _mm256_storeu_si256((__m256i_u *)(output_end - 128 + i), tail);
        }
    }
}
#endif

#if defined(FDN_CRYPTO_X86)
__attribute__((noinline))
static uint64_t fdn_bytes_copy_aligned(const fdn_bytes *source) {
    const size_t length = source->length;
    fdn_bytes *result = fdn_alloc(sizeof(*result) + length + 63);
    uint8_t *payload = (uint8_t *)(result + 1);
    const size_t offset = ((uintptr_t)source->data - (uintptr_t)payload) & 63;
    result->data = ((uintptr_t)source->data & 15) == 0 ? payload + offset : payload;
    result->length = length;
    result->capacity = length;
    result->inline_data = true;
    if (((uintptr_t)source->data & 15) == 0) {
        fdn_bytes_copy_avx2(result->data, source->data, length);
    } else {
        memcpy(result->data, source->data, length);
    }
    return (uint64_t)(uintptr_t)result;
}
#endif

int32_t foundation_runtime_bytes_copy(uint64_t handle, uint64_t *result) {
    const fdn_bytes *value = fdn_bytes_value(handle);
    if (result == NULL) {
        return 1;
    }
    *result = 0;
    if (value == NULL) {
        return 1;
    }
#if defined(FDN_CRYPTO_X86)
    if (value->length >= 3072 && value->length <= 16384 &&
        FDN_CRYPTO_HAS_AVX2()) {
        *result = fdn_bytes_copy_aligned(value);
        return 0;
    }
#endif
    *result = fdn_bytes_create(value->data, value->length);
    return 0;
}

int32_t foundation_runtime_bytes_copy_sdk(uint64_t handle, uint64_t *result) {
    return foundation_runtime_bytes_copy(handle, result);
}

#if defined(FDN_BYTE_THREAD_CACHE) && defined(FDN_CRYPTO_X86)
__attribute__((target("avx2")))
static void fdn_bytes_copy_medium_avx2(uint8_t *destination, const uint8_t *source) {
    for (size_t offset = 0; offset < 1024; offset += 128) {
        const __m256i first = _mm256_loadu_si256((const __m256i_u *)(source + offset));
        const __m256i second = _mm256_loadu_si256((const __m256i_u *)(source + offset + 32));
        const __m256i third = _mm256_loadu_si256((const __m256i_u *)(source + offset + 64));
        const __m256i fourth = _mm256_loadu_si256((const __m256i_u *)(source + offset + 96));
        _mm256_store_si256((__m256i *)(destination + offset), first);
        _mm256_store_si256((__m256i *)(destination + offset + 32), second);
        _mm256_store_si256((__m256i *)(destination + offset + 64), third);
        _mm256_store_si256((__m256i *)(destination + offset + 96), fourth);
    }
}
#endif

static inline int32_t fdn_try_copy_bytes(const fdn_bytes *value, size_t length, uint64_t *result) {
    size_t capacity = length;
#if defined(FDN_BYTE_THREAD_CACHE)
    if (length != 0 && length < 8) capacity = 8;
#endif
    size_t size = sizeof(fdn_bytes) + capacity;
#if defined(FDN_BYTE_THREAD_CACHE)
    if (fdn_bytes_cache_uses_alignment(capacity)) size += 63;
#endif
    void *storage;
    const int32_t status =
#if defined(FDN_BYTE_THREAD_CACHE)
        fdn_bytes_cache_bin(capacity) != FDN_BYTE_CACHE_COUNT
            ? fdn_try_alloc_cached_bytes(size, fdn_bytes_cache_bin(capacity), &storage) :
#endif
        fdn_try_alloc(size, &storage);
    if (status != FDN_ALLOCATION_OK) return status;
    fdn_bytes *copy = storage;
#if defined(FDN_BYTE_THREAD_CACHE)
    copy->data = fdn_bytes_cache_payload(copy, capacity);
#else
    copy->data = (uint8_t *)(copy + 1);
#endif
    copy->length = length;
    copy->capacity = capacity;
    copy->inline_data = true;
#if defined(FDN_BYTE_THREAD_CACHE) && defined(FDN_CRYPTO_X86)
    if (length == 1024 && FDN_CRYPTO_HAS_AVX2()) {
        fdn_bytes_copy_medium_avx2(copy->data, value->data);
    } else
#endif
    {
        memcpy(copy->data, value->data, length);
    }
    *result = (uint64_t)(uintptr_t)copy;
    return FDN_ALLOCATION_OK;
}

int32_t foundation_runtime_bytes_try_copy_small(uint64_t handle, uint64_t *result) {
    const fdn_bytes *value = fdn_bytes_value(handle);
    if (value == NULL || result == NULL) return 1;
    const size_t length = value->length;
    if (length == 8) return fdn_try_copy_bytes(value, 8, result);
    if (length == 64) return fdn_try_copy_bytes(value, 64, result);
#if defined(FDN_BYTE_THREAD_CACHE)
    if (length == 256) return fdn_try_copy_bytes(value, 256, result);
    if (length == 1024) return fdn_try_copy_bytes(value, 1024, result);
#endif
    if (length != 0 && length < 64) return fdn_try_copy_bytes(value, length, result);
    return 1;
}

int32_t foundation_runtime_bytes_replace_copy(uint64_t *handle, uint64_t source_handle) {
    const fdn_bytes *source = fdn_bytes_value(source_handle);
    if (handle == NULL || source == NULL) return 1;
    fdn_bytes *previous = fdn_bytes_value(*handle);
#if defined(FDN_BYTE_THREAD_CACHE)
    const size_t length = source->length;
    if ((length == 8 || length == 64) && previous != NULL && previous->inline_data &&
        previous->capacity == length && previous->length == length &&
        previous->data == (uint8_t *)(previous + 1)) {
        void *storage;
        const bool exchanged = length == 8
            ? fdn_try_exchange_cached_bytes_8(previous, source->data, sizeof(*previous), &storage)
            : fdn_try_exchange_cached_bytes_64(previous, source->data, sizeof(*previous), &storage);
        if (exchanged) {
            fdn_bytes *replacement = storage;
            replacement->data = (uint8_t *)(replacement + 1);
            replacement->length = length;
            replacement->capacity = length;
            replacement->inline_data = true;
            *handle = (uint64_t)(uintptr_t)replacement;
            return 0;
        }
    }
#endif
    uint64_t replacement;
    const int32_t status = foundation_runtime_bytes_copy(source_handle, &replacement);
    if (status != 0) return status;
    fdn_bytes_release(previous);
    *handle = replacement;
    return 0;
}

int32_t foundation_runtime_bytes_copy_from_raw(const uint8_t *source,
                                               uint64_t length,
                                               uint64_t *result) {
    if (result == NULL) {
        return 1;
    }
    *result = 0;
    if (length > SIZE_MAX || (source == NULL && length != 0)) {
        return 2;
    }
    *result = fdn_bytes_create(source, (size_t)length);
    return 0;
}

int32_t foundation_runtime_bytes_copy_to_raw(uint64_t handle,
                                             uint8_t *destination,
                                             uint64_t capacity) {
    const fdn_bytes *value = fdn_bytes_value(handle);
    if (value == NULL) {
        return 1;
    }
    if (capacity > SIZE_MAX || value->length > (size_t)capacity ||
        (destination == NULL && value->length != 0)) {
        return 2;
    }
    if (value->length != 0) {
        (void)memcpy(destination, value->data, value->length);
    }
    return 0;
}

const uint8_t *foundation_runtime_bytes_view(uint64_t handle, uint64_t *length) {
    static const uint8_t none[1] = {0};
    const fdn_bytes *value = fdn_bytes_value(handle);
    if (value == NULL || length == NULL) return NULL;
    *length = (uint64_t)value->length;
    return value->data == NULL ? none : value->data;
}

int32_t foundation_runtime_bytes_length(uint64_t handle, uint64_t *result) {
    const fdn_bytes *value = fdn_bytes_value(handle);
    if (result == NULL || value == NULL) {
        return 1;
    }
    *result = (uint64_t)value->length;
    return 0;
}

int32_t foundation_runtime_bytes_at(uint64_t handle, uint64_t index, uint64_t *result) {
    const fdn_bytes *value = fdn_bytes_value(handle);
    if (result == NULL || value == NULL) {
        return 1;
    }
    if (index >= value->length) {
        return 2;
    }
    *result = value->data[index];
    return 0;
}

int32_t foundation_runtime_bytes_to_text(uint64_t handle, fdn_string *result) {
    const fdn_bytes *value = fdn_bytes_value(handle);
    if (result == NULL || value == NULL) {
        return 1;
    }
    fdn_string_drop(result);
    *result = fdn_string_static("", 0);
    if (!fdn_utf8_valid((const char *)value->data, value->length)) {
        return 2;
    }
    if (value->length != 0) {
        char *copy = fdn_alloc(value->length);
        (void)memcpy(copy, value->data, value->length);
        result->data = copy;
        result->length = value->length;
        result->owned = 1;
    }
    return 0;
}

int32_t foundation_runtime_bytes_slice(uint64_t handle, uint64_t start, uint64_t end,
                                       uint64_t *result) {
    const fdn_bytes *value = fdn_bytes_value(handle);
    const uint8_t *source = NULL;
    if (result == NULL || value == NULL) {
        return 1;
    }
    *result = 0;
    if (start > end || end > value->length) {
        return 2;
    }
    if (start != end) {
        source = value->data + (size_t)start;
    }
    *result = fdn_bytes_create(source, (size_t)(end - start));
    return 0;
}

void foundation_runtime_bytes_close(uint64_t *handle) {
    fdn_bytes *value;
    if (handle == NULL) {
        return;
    }
    value = fdn_bytes_value(*handle);
    *handle = 0;
    fdn_bytes_release(value);
}

int32_t foundation_runtime_bytes_builder_open(uint64_t limit, uint64_t *result) {
    fdn_bytes_builder *builder;
    if (result == NULL) {
        return 1;
    }
    *result = 0;
    if (limit > SIZE_MAX) {
        return 2;
    }
    builder = fdn_alloc(sizeof(*builder));
    builder->data = NULL;
    builder->length = 0;
    builder->capacity = 0;
    builder->limit = (size_t)limit;
    *result = (uint64_t)(uintptr_t)builder;
    return 0;
}

int32_t foundation_runtime_bytes_builder_length(uint64_t handle, uint64_t *result) {
    const fdn_bytes_builder *builder = fdn_bytes_builder_value(handle);
    if (result == NULL || builder == NULL) {
        return 1;
    }
    *result = (uint64_t)builder->length;
    return 0;
}

int32_t foundation_runtime_bytes_builder_append_byte(uint64_t handle, uint64_t value) {
    fdn_bytes_builder *builder = fdn_bytes_builder_value(handle);
    if (builder == NULL) {
        return 1;
    }
    if (value > UINT8_MAX) {
        return 3;
    }
    if (!fdn_bytes_builder_reserve(builder, 1)) {
        return 2;
    }
    builder->data[builder->length++] = (uint8_t)value;
    return 0;
}

static int32_t fdn_bytes_builder_put(fdn_bytes_builder *builder, const void *data,
                                     size_t length) {
    if (!fdn_bytes_builder_reserve(builder, length)) {
        return 2;
    }
    if (length != 0) {
        (void)memcpy(builder->data + builder->length, data, length);
        builder->length += length;
    }
    return 0;
}

int32_t foundation_runtime_bytes_builder_append(uint64_t handle, uint64_t value_handle) {
    fdn_bytes_builder *builder = fdn_bytes_builder_value(handle);
    const fdn_bytes *value = fdn_bytes_value(value_handle);
    if (builder == NULL || value == NULL) {
        return 1;
    }
    return fdn_bytes_builder_put(builder, value->data, value->length);
}

int32_t foundation_runtime_bytes_builder_append_text(uint64_t handle, const fdn_string *value) {
    fdn_bytes_builder *builder = fdn_bytes_builder_value(handle);
    if (builder == NULL || value == NULL) {
        return 1;
    }
    return fdn_bytes_builder_put(builder, value->data, value->length);
}

int32_t foundation_runtime_bytes_builder_set_byte(uint64_t handle, uint64_t index,
                                                  uint64_t value) {
    fdn_bytes_builder *builder = fdn_bytes_builder_value(handle);
    if (builder == NULL) {
        return 1;
    }
    if (index >= builder->length) {
        return 2;
    }
    if (value > UINT8_MAX) {
        return 3;
    }
    builder->data[(size_t)index] = (uint8_t)value;
    return 0;
}

int32_t foundation_runtime_bytes_builder_finish(uint64_t *handle, uint64_t *result) {
    fdn_bytes_builder *builder;
    fdn_bytes *value;
    if (handle == NULL || result == NULL) {
        return 1;
    }
    *result = 0;
    builder = fdn_bytes_builder_value(*handle);
    if (builder == NULL) {
        return 1;
    }
    value = fdn_alloc(sizeof(*value));
    value->data = builder->data;
    value->length = builder->length;
    value->capacity = builder->capacity;
    value->inline_data = false;
    builder->data = NULL;
    builder->length = 0;
    builder->capacity = 0;
    *handle = 0;
    fdn_bytes_builder_release(builder);
    *result = (uint64_t)(uintptr_t)value;
    return 0;
}

void foundation_runtime_bytes_builder_close(uint64_t *handle) {
    fdn_bytes_builder *builder;
    if (handle == NULL) {
        return;
    }
    builder = fdn_bytes_builder_value(*handle);
    *handle = 0;
    fdn_bytes_builder_release(builder);
}

#if defined(FDN_CRYPTO_X86)
static bool fdn_base64_has_x86(void) {
    static atomic_uint capability;
    unsigned selected = atomic_load_explicit(&capability, memory_order_relaxed);
    if (selected == 0) {
        unsigned eax, ebx, ecx, edx;
        const bool available = __get_cpuid(1, &eax, &ebx, &ecx, &edx) &&
                               (ecx & bit_SSSE3) != 0;
        selected = available ? 2 : 1;
        atomic_store_explicit(&capability, selected, memory_order_relaxed);
    }
    return selected == 2;
}

__attribute__((target("ssse3")))
static void fdn_base64_encode_x86(const uint8_t *input, size_t length, char *output,
                                  bool url) {
    const __m128i triplets = _mm_setr_epi8(1, 0, 2, 1, 4, 3, 5, 4,
                                           7, 6, 8, 7, 10, 9, 11, 10);
    const __m128i offsets = _mm_setr_epi8('a' - 26,
        '0' - 52, '0' - 52, '0' - 52, '0' - 52, '0' - 52,
        '0' - 52, '0' - 52, '0' - 52, '0' - 52, '0' - 52,
        (url ? '-' : '+') - 62, (url ? '_' : '/') - 63, 'A', 0, 0);
    for (size_t offset = 0; offset < length; offset += 12) {
        const __m128i bytes = _mm_loadu_si128((const __m128i_u *)(input + offset));
        const __m128i arranged = _mm_shuffle_epi8(bytes, triplets);
        // Place the alternating sextets with high and low 16-bit products.
        const __m128i even = _mm_mulhi_epu16(
            _mm_and_si128(arranged, _mm_set1_epi32(0x0fc0fc00)),
            _mm_set1_epi32(0x04000040));
        const __m128i odd = _mm_mullo_epi16(
            _mm_and_si128(arranged, _mm_set1_epi32(0x003f03f0)),
            _mm_set1_epi32(0x01000010));
        const __m128i sextets = _mm_or_si128(even, odd);
        const __m128i upper = _mm_cmpgt_epi8(_mm_set1_epi8(26), sextets);
        const __m128i classes = _mm_or_si128(
            _mm_subs_epu8(sextets, _mm_set1_epi8(51)),
            _mm_and_si128(upper, _mm_set1_epi8(13)));
        const __m128i encoded = _mm_add_epi8(sextets, _mm_shuffle_epi8(offsets, classes));
        _mm_storeu_si128((__m128i_u *)output, encoded);
        output += 16;
    }
}
#endif

static size_t fdn_base64_encode_blocks(const fdn_bytes *value, char *output, bool url) {
#if defined(FDN_CRYPTO_X86)
    if (value->length >= 28 && fdn_base64_has_x86()) {
        // Each 16-byte load consumes 12 bytes and leaves at least four readable bytes.
        const size_t consumed = (value->length - 4) / 12 * 12;
        fdn_base64_encode_x86(value->data, consumed, output, url);
        return consumed;
    }
#else
    (void)value;
    (void)output;
    (void)url;
#endif
    return 0;
}

int32_t foundation_runtime_base64url_encode(uint64_t handle, fdn_string *result) {
    static const char alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    const fdn_bytes *value = fdn_bytes_value(handle);
    size_t output_length;
    size_t source = 0;
    size_t target = 0;
    char *output;
    if (result == NULL || value == NULL) {
        return 1;
    }
    fdn_string_drop(result);
    *result = fdn_string_static("", 0);
    if (value->length / 3 > (SIZE_MAX - 3) / 4) {
        return 2;
    }
    output_length = value->length / 3 * 4;
    if (value->length % 3 == 1) {
        output_length += 2;
    } else if (value->length % 3 == 2) {
        output_length += 3;
    }
    if (output_length == 0) {
        return 0;
    }
    output = fdn_alloc(output_length);
    source = fdn_base64_encode_blocks(value, output, true);
    target = source / 3 * 4;
    while (source + 3 <= value->length) {
        const uint32_t group = ((uint32_t)value->data[source] << 16U) |
                               ((uint32_t)value->data[source + 1] << 8U) |
                               (uint32_t)value->data[source + 2];
        output[target++] = alphabet[(group >> 18U) & 63U];
        output[target++] = alphabet[(group >> 12U) & 63U];
        output[target++] = alphabet[(group >> 6U) & 63U];
        output[target++] = alphabet[group & 63U];
        source += 3;
    }
    if (value->length - source == 1) {
        const uint32_t group = (uint32_t)value->data[source] << 16U;
        output[target++] = alphabet[(group >> 18U) & 63U];
        output[target++] = alphabet[(group >> 12U) & 63U];
    } else if (value->length - source == 2) {
        const uint32_t group = ((uint32_t)value->data[source] << 16U) |
                               ((uint32_t)value->data[source + 1] << 8U);
        output[target++] = alphabet[(group >> 18U) & 63U];
        output[target++] = alphabet[(group >> 12U) & 63U];
        output[target++] = alphabet[(group >> 6U) & 63U];
    }
    result->data = output;
    result->length = target;
    result->owned = 1;
    return 0;
}

int32_t foundation_runtime_base64_encode(uint64_t handle, fdn_string *result) {
    static const char alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const fdn_bytes *value = fdn_bytes_value(handle);
    size_t output_length;
    size_t source = 0;
    size_t target = 0;
    char *output;
    if (result == NULL || value == NULL) {
        return 1;
    }
    fdn_string_drop(result);
    *result = fdn_string_static("", 0);
    if (value->length > (SIZE_MAX - 2) / 3) {
        return 2;
    }
    output_length = (value->length + 2) / 3 * 4;
    if (output_length == 0) {
        return 0;
    }
    output = fdn_alloc(output_length);
    source = fdn_base64_encode_blocks(value, output, false);
    target = source / 3 * 4;
    while (value->length - source >= 3) {
        const uint32_t group = ((uint32_t)value->data[source] << 16U) |
                               ((uint32_t)value->data[source + 1] << 8U) |
                               value->data[source + 2];
        output[target] = alphabet[group >> 18U];
        output[target + 1] = alphabet[(group >> 12U) & 63U];
        output[target + 2] = alphabet[(group >> 6U) & 63U];
        output[target + 3] = alphabet[group & 63U];
        source += 3;
        target += 4;
    }
    if (source < value->length) {
        const uint32_t first = value->data[source];
        const bool pair = value->length - source == 2;
        const uint32_t second = pair ? value->data[source + 1] : 0;
        output[target++] = alphabet[first >> 2U];
        output[target++] = alphabet[((first & 3U) << 4U) | (second >> 4U)];
        output[target++] = pair ? alphabet[(second & 15U) << 2U] : '=';
        output[target++] = '=';
    }
    result->data = output;
    result->length = target;
    result->owned = 1;
    return 0;
}

#define FDN_BASE64_DIGITS(map, invalid, plus, slash, dash, underscore) \
    invalid, invalid, invalid, invalid, invalid, invalid, invalid, invalid, \
    invalid, invalid, invalid, invalid, invalid, invalid, invalid, invalid, \
    invalid, invalid, invalid, invalid, invalid, invalid, invalid, invalid, \
    invalid, invalid, invalid, invalid, invalid, invalid, invalid, invalid, \
    invalid, invalid, invalid, invalid, invalid, invalid, invalid, invalid, \
    invalid, invalid, invalid, plus, invalid, dash, invalid, slash, \
    map(52), map(53), map(54), map(55), map(56), map(57), map(58), map(59), \
    map(60), map(61), invalid, invalid, invalid, invalid, invalid, invalid, \
    invalid, map(0), map(1), map(2), map(3), map(4), map(5), map(6), \
    map(7), map(8), map(9), map(10), map(11), map(12), map(13), map(14), \
    map(15), map(16), map(17), map(18), map(19), map(20), map(21), map(22), \
    map(23), map(24), map(25), invalid, invalid, invalid, invalid, underscore, \
    invalid, map(26), map(27), map(28), map(29), map(30), map(31), map(32), \
    map(33), map(34), map(35), map(36), map(37), map(38), map(39), map(40), \
    map(41), map(42), map(43), map(44), map(45), map(46), map(47), map(48), \
    map(49), map(50), map(51), invalid, invalid, invalid, invalid, invalid, \
    invalid, invalid, invalid, invalid, invalid, invalid, invalid, invalid, \
    invalid, invalid, invalid, invalid, invalid, invalid, invalid, invalid, \
    invalid, invalid, invalid, invalid, invalid, invalid, invalid, invalid, \
    invalid, invalid, invalid, invalid, invalid, invalid, invalid, invalid, \
    invalid, invalid, invalid, invalid, invalid, invalid, invalid, invalid, \
    invalid, invalid, invalid, invalid, invalid, invalid, invalid, invalid, \
    invalid, invalid, invalid, invalid, invalid, invalid, invalid, invalid, \
    invalid, invalid, invalid, invalid, invalid, invalid, invalid, invalid, \
    invalid, invalid, invalid, invalid, invalid, invalid, invalid, invalid, \
    invalid, invalid, invalid, invalid, invalid, invalid, invalid, invalid, \
    invalid, invalid, invalid, invalid, invalid, invalid, invalid, invalid, \
    invalid, invalid, invalid, invalid, invalid, invalid, invalid, invalid, \
    invalid, invalid, invalid, invalid, invalid, invalid, invalid, invalid, \
    invalid, invalid, invalid, invalid, invalid, invalid, invalid, invalid, \
    invalid, invalid, invalid, invalid, invalid, invalid, invalid, invalid, \
    invalid, invalid, invalid, invalid, invalid, invalid, invalid, invalid

#define FDN_BASE64_DIGIT(value) value
static const int8_t fdn_base64_digits[2][256] = {
    {FDN_BASE64_DIGITS(FDN_BASE64_DIGIT, -1, 62, 63, -1, -1)},
    {FDN_BASE64_DIGITS(FDN_BASE64_DIGIT, -1, -1, -1, 62, 63)},
};
#undef FDN_BASE64_DIGIT

#if defined(FDN_BYTE_THREAD_CACHE) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
// Store each sextet in its position in the little-endian decoded word.
#define FDN_BASE64_PACK_FIRST(value) ((uint32_t)(value) << 2U)
#define FDN_BASE64_PACK_SECOND(value) (((uint32_t)(value) >> 4U) | (((uint32_t)(value) & 15U) << 12U))
#define FDN_BASE64_PACK_THIRD(value) ((((uint32_t)(value) & 60U) << 6U) | (((uint32_t)(value) & 3U) << 22U))
#define FDN_BASE64_PACK_FOURTH(value) ((uint32_t)(value) << 16U)
#define FDN_BASE64_BAD_DIGIT UINT32_C(0x80000000)
#define FDN_BASE64_PACK_DIGITS(map) \
    {FDN_BASE64_DIGITS(map, FDN_BASE64_BAD_DIGIT, map(62), map(63), \
                       FDN_BASE64_BAD_DIGIT, FDN_BASE64_BAD_DIGIT)}
static const uint32_t fdn_base64_word_digits[4][256] = {
    FDN_BASE64_PACK_DIGITS(FDN_BASE64_PACK_FIRST),
    FDN_BASE64_PACK_DIGITS(FDN_BASE64_PACK_SECOND),
    FDN_BASE64_PACK_DIGITS(FDN_BASE64_PACK_THIRD),
    FDN_BASE64_PACK_DIGITS(FDN_BASE64_PACK_FOURTH),
};
#undef FDN_BASE64_PACK_DIGITS
#undef FDN_BASE64_BAD_DIGIT
#undef FDN_BASE64_PACK_FOURTH
#undef FDN_BASE64_PACK_THIRD
#undef FDN_BASE64_PACK_SECOND
#undef FDN_BASE64_PACK_FIRST
#endif
#undef FDN_BASE64_DIGITS

#if defined(FDN_CRYPTO_X86)
__attribute__((target("ssse3")))
static bool fdn_base64_decode_x86(const char *input, size_t length, uint8_t *output,
                                 bool url) {
    const __m128i shuffle = _mm_setr_epi8(2, 1, 0, 6, 5, 4, 10, 9, 8, 14, 13, 12,
                                          -1, -1, -1, -1);
    const __m128i symbol62 = _mm_set1_epi8(url ? '-' : '+');
    const __m128i symbol63 = _mm_set1_epi8(url ? '_' : '/');
    for (size_t offset = 0; offset < length; offset += 16) {
        const __m128i bytes = _mm_loadu_si128((const __m128i_u *)(input + offset));
        const __m128i uppercase = _mm_and_si128(
            _mm_cmpgt_epi8(bytes, _mm_set1_epi8('A' - 1)),
            _mm_cmpgt_epi8(_mm_set1_epi8('Z' + 1), bytes));
        const __m128i lowercase = _mm_and_si128(
            _mm_cmpgt_epi8(bytes, _mm_set1_epi8('a' - 1)),
            _mm_cmpgt_epi8(_mm_set1_epi8('z' + 1), bytes));
        const __m128i digits = _mm_and_si128(
            _mm_cmpgt_epi8(bytes, _mm_set1_epi8('0' - 1)),
            _mm_cmpgt_epi8(_mm_set1_epi8('9' + 1), bytes));
        const __m128i plus = _mm_cmpeq_epi8(bytes, symbol62);
        const __m128i slash = _mm_cmpeq_epi8(bytes, symbol63);
        const __m128i letters = _mm_or_si128(uppercase, lowercase);
        const __m128i symbols = _mm_or_si128(plus, slash);
        if (_mm_movemask_epi8(_mm_or_si128(_mm_or_si128(letters, symbols), digits)) != 0xffff) {
            return false;
        }
        const __m128i upper_values = _mm_and_si128(uppercase, _mm_sub_epi8(bytes, _mm_set1_epi8('A')));
        const __m128i lower_values = _mm_and_si128(lowercase, _mm_sub_epi8(bytes, _mm_set1_epi8('a' - 26)));
        const __m128i digit_values = _mm_and_si128(digits, _mm_sub_epi8(bytes, _mm_set1_epi8('0' - 52)));
        const __m128i symbol_values = _mm_or_si128(_mm_and_si128(plus, _mm_set1_epi8(62)),
                                                   _mm_and_si128(slash, _mm_set1_epi8(63)));
        const __m128i sextets = _mm_or_si128(_mm_or_si128(upper_values, lower_values),
                                             _mm_or_si128(digit_values, symbol_values));
        // Combine four six-bit values into each 24-bit group before packing.
        const __m128i pairs = _mm_maddubs_epi16(sextets, _mm_set1_epi16(0x0140));
        const __m128i groups = _mm_madd_epi16(pairs, _mm_set1_epi32(0x00011000));
        const __m128i packed = _mm_shuffle_epi8(groups, shuffle);
        memcpy(output, &packed, 12);
        output += 12;
    }
    return true;
}
#endif

static int32_t fdn_base64_decode_value(const fdn_string *value, size_t full_length,
                                       size_t tail, bool url, uint64_t *result) {
    const int8_t *digits = fdn_base64_digits[url];
    const size_t output_length = full_length / 4 * 3 + (tail == 0 ? 0 : tail - 1);
    fdn_bytes *decoded = fdn_bytes_allocate(output_length);
    uint8_t *output = decoded->data;
    size_t source = 0;
    size_t target = 0;
#if defined(FDN_CRYPTO_X86)
    if (full_length >= 32 && fdn_base64_has_x86()) {
        source = full_length / 16 * 16;
        if (!fdn_base64_decode_x86(value->data, source, output, url)) {
            goto invalid;
        }
        target = source / 4 * 3;
    }
#endif
    for (; source < full_length; source += 4) {
        const int32_t a = digits[(uint8_t)value->data[source]];
        const int32_t b = digits[(uint8_t)value->data[source + 1]];
        const int32_t c = digits[(uint8_t)value->data[source + 2]];
        const int32_t d = digits[(uint8_t)value->data[source + 3]];
        if ((a | b | c | d) < 0) {
            goto invalid;
        }
        const uint32_t group = ((uint32_t)a << 18U) | ((uint32_t)b << 12U) |
                               ((uint32_t)c << 6U) | (uint32_t)d;
        output[target] = (uint8_t)(group >> 16U);
        output[target + 1] = (uint8_t)(group >> 8U);
        output[target + 2] = (uint8_t)group;
        target += 3;
    }
    if (tail != 0) {
        const int32_t a = digits[(uint8_t)value->data[source]];
        const int32_t b = digits[(uint8_t)value->data[source + 1]];
        const int32_t c = tail == 2 ? 0 : digits[(uint8_t)value->data[source + 2]];
        if ((a | b | c) < 0 || (tail == 2 && (b & 15) != 0) || (tail == 3 && (c & 3) != 0)) {
            goto invalid;
        }
        output[target] = (uint8_t)(((uint32_t)a << 2U) | ((uint32_t)b >> 4U));
        if (tail == 3) {
            output[target + 1] = (uint8_t)(((uint32_t)b << 4U) | ((uint32_t)c >> 2U));
        }
    }
    *result = (uint64_t)(uintptr_t)decoded;
    return 0;

invalid:
    fdn_bytes_release(decoded);
    return 2;
}

int32_t foundation_runtime_base64_decode(const fdn_string *value, uint64_t *result) {
    if (result == NULL || value == NULL || (value->length != 0 && value->data == NULL)) {
        return 1;
    }
    *result = 0;
    if (value->length % 4 != 0) {
        return 2;
    }
    if (value->length != 0 && value->data[value->length - 1] == '=') {
        const size_t tail = value->data[value->length - 2] == '=' ? 2 : 3;
        return fdn_base64_decode_value(value, value->length - 4, tail, false, result);
    }
    return fdn_base64_decode_value(value, value->length, 0, false, result);
}

int32_t foundation_runtime_base64_decode_sdk(const fdn_string *value, uint64_t *result) {
    return foundation_runtime_base64_decode(value, result);
}

#if defined(FDN_BYTE_THREAD_CACHE) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
__attribute__((always_inline))
static inline uint32_t fdn_decode_base64_word(const uint8_t *input, unsigned padding) {
    uint32_t word = fdn_base64_word_digits[0][input[0]] |
        fdn_base64_word_digits[1][input[1]];
    if (padding != 2) word |= fdn_base64_word_digits[2][input[2]];
    if (padding == 0) word |= fdn_base64_word_digits[3][input[3]];
    if ((word & UINT32_C(0x80000000)) != 0 ||
        (padding == 2 && (word & UINT32_C(0x0000f000)) != 0) ||
        (padding == 1 && (word & UINT32_C(0x00c00000)) != 0)) return UINT32_MAX;
    return word;
}

#endif

int32_t foundation_runtime_base64_try_decode_small(const fdn_string *value, uint64_t *result) {
#if defined(FDN_BYTE_THREAD_CACHE) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    if (value == NULL || result == NULL) return 1;
    const size_t size = value->length;
    if ((size != 4 && size != 8 && size != 12) || value->data == NULL) return 1;
    const uint8_t *input = (const uint8_t *)value->data;
    const uint8_t *tail = input + size - 4;
    const unsigned padding = tail[3] != '=' ? 0U : (tail[2] == '=' ? 2U : 1U);
    if (size == 12 && padding == 0) return 1;

    const uint32_t last = fdn_decode_base64_word(tail, padding);
    if (last == UINT32_MAX) return 1;
    uint64_t output = last;
    if (size >= 8) {
        const uint32_t first = fdn_decode_base64_word(input, 0);
        if (first == UINT32_MAX) return 1;
        if (size == 8) {
            output = (uint64_t)last << 24U | first;
        } else {
            const uint32_t second = fdn_decode_base64_word(input + 4, 0);
            if (second == UINT32_MAX) return 1;
            output = (uint64_t)last << 48U | (uint64_t)second << 24U | first;
        }
    }

    void *owner;
    const int32_t status = fdn_try_alloc_cached_bytes(sizeof(fdn_bytes) + 8, FDN_BYTE_CACHE_8, &owner);
    if (status != FDN_ALLOCATION_OK) return status;
    fdn_bytes *decoded = owner;
    uint8_t *payload = (uint8_t *)(decoded + 1);
    decoded->data = payload;
    decoded->length = size / 4 * 3 - padding;
    decoded->capacity = 8;
    decoded->inline_data = true;
    memcpy(payload, &output, sizeof(output));
    *result = (uint64_t)(uintptr_t)decoded;
    return FDN_ALLOCATION_OK;
#else
    (void)value;
    (void)result;
    return 1;
#endif
}

int32_t foundation_runtime_base64url_decode(const fdn_string *value, uint64_t *result) {
    if (result == NULL || value == NULL || (value->length != 0 && value->data == NULL)) {
        return 1;
    }
    *result = 0;
    const size_t tail = value->length % 4;
    if (tail == 1) {
        return 2;
    }
    return fdn_base64_decode_value(value, value->length - tail, tail, true, result);
}

int32_t foundation_runtime_hmac_sha256(uint64_t key_handle, uint64_t value_handle,
                                       uint64_t *result) {
    const fdn_bytes *key = fdn_bytes_value(key_handle);
    const fdn_bytes *value = fdn_bytes_value(value_handle);
    uint8_t digest[32];
    if (result == NULL) {
        return 1;
    }
    *result = 0;
    if (key == NULL || value == NULL) {
        return 1;
    }
    fdn_hmac_sha256(key->data, key->length, value->data, value->length, digest);
    *result = fdn_bytes_create(digest, sizeof(digest));
    fdn_secure_zero(digest, sizeof(digest));
    return 0;
}

int32_t foundation_runtime_pbkdf2_sha256(uint64_t password_handle, uint64_t salt_handle,
                                        uint64_t iterations, uint64_t *result) {
    const fdn_bytes *password = fdn_bytes_value(password_handle);
    const fdn_bytes *salt = fdn_bytes_value(salt_handle);
    uint8_t *initial;
    uint8_t digest[32];
    uint8_t next[32];
    uint8_t derived[32];
    uint64_t round;
    size_t index;

    if (result == NULL) {
        return 1;
    }
    *result = 0;
    if (password == NULL || salt == NULL) {
        return 1;
    }
    if (iterations == 0 || iterations > UINT64_C(10000000) ||
        salt->length > SIZE_MAX - 4U) {
        return 2;
    }
    initial = fdn_alloc(salt->length + 4U);
    if (salt->length != 0) {
        (void)memcpy(initial, salt->data, salt->length);
    }
    initial[salt->length] = 0;
    initial[salt->length + 1U] = 0;
    initial[salt->length + 2U] = 0;
    initial[salt->length + 3U] = 1;
    fdn_hmac_sha256(password->data, password->length, initial, salt->length + 4U,
                    digest);
    (void)memcpy(derived, digest, sizeof(derived));
    for (round = 1; round < iterations; ++round) {
        fdn_hmac_sha256(password->data, password->length, digest, sizeof(digest), next);
        for (index = 0; index < sizeof(derived); ++index) {
            derived[index] ^= next[index];
        }
        (void)memcpy(digest, next, sizeof(digest));
    }
    fdn_secure_zero(initial, salt->length + 4U);
    fdn_dealloc(initial);
    *result = fdn_bytes_create(derived, sizeof(derived));
    fdn_secure_zero(digest, sizeof(digest));
    fdn_secure_zero(next, sizeof(next));
    fdn_secure_zero(derived, sizeof(derived));
    return 0;
}

int32_t foundation_runtime_sha256_sum(uint64_t handle, uint8_t *result) {
    const fdn_bytes *value = fdn_bytes_value(handle);
    if (value == NULL || result == NULL) {
        return 1;
    }
    if (value->length < 56) {
        fdn_sha256_digest_short(value->data, value->length, result);
        return 0;
    }
    if (value->length > UINT64_MAX / 8U) return 2;
#if defined(FDN_SHA256_X86)
    if (fdn_sha256_has_x86() && FDN_CRYPTO_HAS_AVX()) {
        fdn_sha256_digest_x86(value->data, value->length, result);
        return 0;
    }
#endif
    fdn_sha256 context;
    fdn_sha256_init(&context);
    fdn_sha256_update(&context, value->data, value->length);
    fdn_sha256_finish(&context, result);
    return 0;
}

int32_t foundation_runtime_sha256_sum_sdk(uint64_t handle, uint8_t *result) {
    return foundation_runtime_sha256_sum(handle, result);
}

uint64_t foundation_runtime_sha256_open(void) {
    fdn_sha256 *context = fdn_alloc(sizeof(*context));
    fdn_sha256_init(context);
    return (uint64_t)(uintptr_t)context;
}

int32_t foundation_runtime_sha256_update_text(uint64_t handle,
                                              const fdn_string *value) {
    fdn_sha256 *context = (fdn_sha256 *)(uintptr_t)handle;
    if (context == NULL || value == NULL ||
        (value->data == NULL && value->length != 0)) {
        return 1;
    }
    if (!fdn_sha256_accepts(context, value->length)) {
        return 2;
    }
    fdn_sha256_update(context, (const uint8_t *)value->data, value->length);
    return 0;
}

int32_t foundation_runtime_sha256_update_bytes(uint64_t handle,
                                               uint64_t value_handle) {
    fdn_sha256 *context = (fdn_sha256 *)(uintptr_t)handle;
    const fdn_bytes *value = fdn_bytes_value(value_handle);
    if (context == NULL || value == NULL) {
        return 1;
    }
    if (!fdn_sha256_accepts(context, value->length)) {
        return 2;
    }
    fdn_sha256_update(context, value->data, value->length);
    return 0;
}

int32_t foundation_runtime_sha256_finish(uint64_t *handle, uint64_t *result) {
    fdn_sha256 *context;
    uint8_t digest[32];
    if (handle == NULL || result == NULL) {
        return 1;
    }
    *result = 0;
    context = (fdn_sha256 *)(uintptr_t)*handle;
    if (context == NULL) {
        return 1;
    }
    *handle = 0;
    fdn_sha256_finish(context, digest);
    fdn_dealloc(context);
    *result = fdn_bytes_create(digest, sizeof(digest));
    fdn_secure_zero(digest, sizeof(digest));
    return 0;
}

void foundation_runtime_sha256_close(uint64_t *handle) {
    fdn_sha256 *context;
    if (handle == NULL) {
        return;
    }
    context = (fdn_sha256 *)(uintptr_t)*handle;
    *handle = 0;
    if (context != NULL) {
        fdn_secure_zero(context, sizeof(*context));
        fdn_dealloc(context);
    }
}

bool foundation_runtime_bytes_constant_time_equal(uint64_t left_handle, uint64_t right_handle) {
    const fdn_bytes *left = fdn_bytes_value(left_handle);
    const fdn_bytes *right = fdn_bytes_value(right_handle);
    size_t index;
    uint8_t difference = 0;
    if (left == NULL || right == NULL || left->length != right->length) {
        return false;
    }
    for (index = 0; index < left->length; ++index) {
        difference |= left->data[index] ^ right->data[index];
    }
    return difference == 0;
}

int32_t foundation_runtime_aes256_gcm_encrypt(uint64_t key_handle,
                                              uint64_t value_handle,
                                              const fdn_string *associated_data,
                                              uint64_t *result) {
    const fdn_bytes *key = fdn_bytes_value(key_handle);
    const fdn_bytes *value = fdn_bytes_value(value_handle);
    uint8_t round_keys[240];
    uint8_t zero[16] = {0};
    uint8_t hash[16];
    uint8_t counter[16] = {0};
    uint8_t mask[16];
    uint8_t tag[16];
    uint8_t *output;
    size_t output_length;
    if (result == NULL) {
        return 1;
    }
    *result = 0;
    if (key == NULL || value == NULL || associated_data == NULL ||
        (associated_data->length != 0 && associated_data->data == NULL)) {
        return 1;
    }
    if (key->length != 32) {
        return 2;
    }
    if (value->length > SIZE_MAX - 28 || value->length > UINT64_MAX / 8U ||
        associated_data->length > UINT64_MAX / 8U) {
        return 3;
    }
    output_length = value->length + 28;
    output = fdn_alloc(output_length);
    if (!fdn_crypto_random(output, 12)) {
        fdn_secure_zero(output, output_length);
        fdn_dealloc(output);
        return 5;
    }
    fdn_aes_expand_256(key->data, round_keys);
    fdn_aes_encrypt_block(zero, hash, round_keys);
    (void)memcpy(counter, output, 12);
    counter[15] = 1;
    fdn_aes_encrypt_block(counter, mask, round_keys);
    fdn_gcm_crypt(value->data, output + 12, value->length, counter, round_keys);
    fdn_gcm_tag((const uint8_t *)associated_data->data, associated_data->length,
                output + 12, value->length, hash, mask, tag);
    (void)memcpy(output + 12 + value->length, tag, sizeof(tag));
    {
        fdn_bytes *bytes = fdn_alloc(sizeof(*bytes));
        bytes->data = output;
        bytes->length = output_length;
        bytes->capacity = output_length;
        bytes->inline_data = false;
        *result = (uint64_t)(uintptr_t)bytes;
    }
    fdn_secure_zero(round_keys, sizeof(round_keys));
    fdn_secure_zero(hash, sizeof(hash));
    fdn_secure_zero(counter, sizeof(counter));
    fdn_secure_zero(mask, sizeof(mask));
    fdn_secure_zero(tag, sizeof(tag));
    return 0;
}

int32_t foundation_runtime_aes256_gcm_decrypt(uint64_t key_handle,
                                              uint64_t value_handle,
                                              const fdn_string *associated_data,
                                              uint64_t *result) {
    const fdn_bytes *key = fdn_bytes_value(key_handle);
    const fdn_bytes *value = fdn_bytes_value(value_handle);
    uint8_t round_keys[240];
    uint8_t zero[16] = {0};
    uint8_t hash[16];
    uint8_t counter[16] = {0};
    uint8_t mask[16];
    uint8_t tag[16];
    uint8_t difference = 0;
    uint8_t *output = NULL;
    size_t plaintext_length;
    size_t index;
    if (result == NULL) {
        return 1;
    }
    *result = 0;
    if (key == NULL || value == NULL || associated_data == NULL ||
        (associated_data->length != 0 && associated_data->data == NULL)) {
        return 1;
    }
    if (key->length != 32) {
        return 2;
    }
    if (value->length < 28 || value->length - 28 > UINT64_MAX / 8U ||
        associated_data->length > UINT64_MAX / 8U) {
        return 3;
    }
    plaintext_length = value->length - 28;
    fdn_aes_expand_256(key->data, round_keys);
    fdn_aes_encrypt_block(zero, hash, round_keys);
    (void)memcpy(counter, value->data, 12);
    counter[15] = 1;
    fdn_aes_encrypt_block(counter, mask, round_keys);
    fdn_gcm_tag((const uint8_t *)associated_data->data, associated_data->length,
                value->data + 12, plaintext_length, hash, mask, tag);
    for (index = 0; index < sizeof(tag); ++index) {
        difference |= tag[index] ^ value->data[12 + plaintext_length + index];
    }
    if (difference != 0) {
        fdn_secure_zero(round_keys, sizeof(round_keys));
        fdn_secure_zero(hash, sizeof(hash));
        fdn_secure_zero(counter, sizeof(counter));
        fdn_secure_zero(mask, sizeof(mask));
        fdn_secure_zero(tag, sizeof(tag));
        return 4;
    }
    if (plaintext_length != 0) {
        output = fdn_alloc(plaintext_length);
    }
    fdn_gcm_crypt(value->data + 12, output, plaintext_length, counter, round_keys);
    {
        fdn_bytes *bytes = fdn_alloc(sizeof(*bytes));
        bytes->data = output;
        bytes->length = plaintext_length;
        bytes->capacity = plaintext_length;
        bytes->inline_data = false;
        *result = (uint64_t)(uintptr_t)bytes;
    }
    fdn_secure_zero(round_keys, sizeof(round_keys));
    fdn_secure_zero(hash, sizeof(hash));
    fdn_secure_zero(counter, sizeof(counter));
    fdn_secure_zero(mask, sizeof(mask));
    fdn_secure_zero(tag, sizeof(tag));
    return 0;
}

static void fdn_secret_memory_lock(fdn_secret_memory *store) {
#if defined(_WIN32)
    EnterCriticalSection(&store->lock);
#else
    if (pthread_mutex_lock(&store->lock) != 0) {
        fdn_panic_cstr("secret memory lock failed");
    }
#endif
}

static void fdn_secret_memory_unlock(fdn_secret_memory *store) {
#if defined(_WIN32)
    LeaveCriticalSection(&store->lock);
#else
    if (pthread_mutex_unlock(&store->lock) != 0) {
        fdn_panic_cstr("secret memory unlock failed");
    }
#endif
}

static bool fdn_secret_key_valid(const fdn_string *key) {
    size_t index;
    if (key == NULL || key->length == 0 || key->data == NULL) {
        return false;
    }
    for (index = 0; index < key->length; ++index) {
        if (key->data[index] == '\0') {
            return false;
        }
    }
    return true;
}

static fdn_secret_entry *fdn_secret_find(fdn_secret_memory *store,
                                         const fdn_string *key) {
    fdn_secret_entry *entry = store->entries;
    while (entry != NULL) {
        if (entry->key_length == key->length &&
            memcmp(entry->key, key->data, key->length) == 0) {
            return entry;
        }
        entry = entry->next;
    }
    return NULL;
}

static void fdn_secret_entry_release(fdn_secret_entry *entry) {
    if (entry == NULL) {
        return;
    }
    if (entry->key != NULL) {
        fdn_secure_zero(entry->key, entry->key_length);
        fdn_dealloc(entry->key);
    }
    if (entry->value != NULL) {
        fdn_secure_zero(entry->value, entry->value_length);
        fdn_dealloc(entry->value);
    }
    fdn_secure_zero(entry, sizeof(*entry));
    fdn_dealloc(entry);
}

uint64_t foundation_runtime_secret_memory_open(void) {
    fdn_secret_memory *store = fdn_alloc(sizeof(*store));
    store->references = 1;
    store->entries = NULL;
#if defined(_WIN32)
    InitializeCriticalSection(&store->lock);
#else
    if (pthread_mutex_init(&store->lock, NULL) != 0) {
        fdn_dealloc(store);
        return 0;
    }
#endif
    return (uint64_t)(uintptr_t)store;
}

uint64_t foundation_runtime_secret_memory_retain(uint64_t handle) {
    fdn_secret_memory *store = (fdn_secret_memory *)(uintptr_t)handle;
    if (store == NULL) {
        return 0;
    }
    fdn_secret_memory_lock(store);
    if (store->references == UINT64_MAX) {
        fdn_secret_memory_unlock(store);
        fdn_panic_cstr("secret memory reference overflow");
    }
    ++store->references;
    fdn_secret_memory_unlock(store);
    return handle;
}

int32_t foundation_runtime_secret_memory_set(uint64_t handle,
                                             const fdn_string *key,
                                             uint64_t value_handle) {
    fdn_secret_memory *store = (fdn_secret_memory *)(uintptr_t)handle;
    const fdn_bytes *value = fdn_bytes_value(value_handle);
    fdn_secret_entry *entry;
    uint8_t *copy;
    if (store == NULL || value == NULL) {
        return 1;
    }
    if (!fdn_secret_key_valid(key)) {
        return 3;
    }
    copy = value->length == 0 ? NULL : fdn_alloc(value->length);
    if (value->length != 0) {
        (void)memcpy(copy, value->data, value->length);
    }
    fdn_secret_memory_lock(store);
    entry = fdn_secret_find(store, key);
    if (entry == NULL) {
        entry = fdn_alloc(sizeof(*entry));
        entry->key = fdn_alloc(key->length);
        (void)memcpy(entry->key, key->data, key->length);
        entry->key_length = key->length;
        entry->value = NULL;
        entry->value_length = 0;
        entry->next = store->entries;
        store->entries = entry;
    }
    if (entry->value != NULL) {
        fdn_secure_zero(entry->value, entry->value_length);
        fdn_dealloc(entry->value);
    }
    entry->value = copy;
    entry->value_length = value->length;
    fdn_secret_memory_unlock(store);
    return 0;
}

int32_t foundation_runtime_secret_memory_get(uint64_t handle,
                                             const fdn_string *key,
                                             uint64_t *result) {
    fdn_secret_memory *store = (fdn_secret_memory *)(uintptr_t)handle;
    fdn_secret_entry *entry;
    if (result == NULL) {
        return 1;
    }
    *result = 0;
    if (store == NULL) {
        return 1;
    }
    if (!fdn_secret_key_valid(key)) {
        return 3;
    }
    fdn_secret_memory_lock(store);
    entry = fdn_secret_find(store, key);
    if (entry == NULL) {
        fdn_secret_memory_unlock(store);
        return 2;
    }
    *result = fdn_bytes_create(entry->value, entry->value_length);
    fdn_secret_memory_unlock(store);
    return 0;
}

int32_t foundation_runtime_secret_memory_delete(uint64_t handle,
                                                const fdn_string *key) {
    fdn_secret_memory *store = (fdn_secret_memory *)(uintptr_t)handle;
    fdn_secret_entry **current;
    fdn_secret_entry *removed;
    if (store == NULL) {
        return 1;
    }
    if (!fdn_secret_key_valid(key)) {
        return 3;
    }
    fdn_secret_memory_lock(store);
    current = &store->entries;
    while (*current != NULL &&
           ((*current)->key_length != key->length ||
            memcmp((*current)->key, key->data, key->length) != 0)) {
        current = &(*current)->next;
    }
    if (*current == NULL) {
        fdn_secret_memory_unlock(store);
        return 0;
    }
    removed = *current;
    *current = removed->next;
    fdn_secret_memory_unlock(store);
    fdn_secret_entry_release(removed);
    return 0;
}

void foundation_runtime_secret_memory_close(uint64_t *handle) {
    fdn_secret_memory *store;
    fdn_secret_entry *entries;
    if (handle == NULL) {
        return;
    }
    store = (fdn_secret_memory *)(uintptr_t)*handle;
    *handle = 0;
    if (store == NULL) {
        return;
    }
    fdn_secret_memory_lock(store);
    --store->references;
    if (store->references != 0) {
        fdn_secret_memory_unlock(store);
        return;
    }
    entries = store->entries;
    store->entries = NULL;
    fdn_secret_memory_unlock(store);
#if defined(_WIN32)
    DeleteCriticalSection(&store->lock);
#else
    if (pthread_mutex_destroy(&store->lock) != 0) {
        fdn_panic_cstr("secret memory lock destroy failed");
    }
#endif
    while (entries != NULL) {
        fdn_secret_entry *next = entries->next;
        fdn_secret_entry_release(entries);
        entries = next;
    }
    fdn_secure_zero(store, sizeof(*store));
    fdn_dealloc(store);
}
