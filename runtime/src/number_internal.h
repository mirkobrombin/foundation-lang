#ifndef FOUNDATION_NUMBER_INTERNAL_H
#define FOUNDATION_NUMBER_INTERNAL_H

/* Reading decimal integers, for the core and for the records of the hosted runtime. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#if !defined(FOUNDATION_FREESTANDING)
#include <string.h>
#if defined(__x86_64__) && defined(__SSE2__)
#include <emmintrin.h>
#endif
#endif

enum {
    FDN_PARSE_OK = 0,
    FDN_PARSE_EMPTY = 1,
    FDN_PARSE_INVALID = 2,
    FDN_PARSE_OUT_OF_RANGE = 3,
};

#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
static bool fdn_decimal_eight(const char *data, uint32_t *result) {
    uint64_t word;
    memcpy(&word, data, sizeof(word));
    if ((word & UINT64_C(0xf0f0f0f0f0f0f0f0)) != UINT64_C(0x3030303030303030)) {
        return false;
    }
    const uint64_t digits = word & UINT64_C(0x0f0f0f0f0f0f0f0f);
    if (((digits + UINT64_C(0x0606060606060606)) & UINT64_C(0x1010101010101010)) != 0) {
        return false;
    }
#if defined(__x86_64__) && defined(__SSE2__) && !defined(FOUNDATION_FREESTANDING)
    const __m128i bytes = _mm_cvtsi64_si128((long long)digits);
    const __m128i lanes = _mm_unpacklo_epi8(bytes, _mm_setzero_si128());
    const __m128i pairs = _mm_madd_epi16(lanes, _mm_setr_epi16(10, 1, 10, 1, 10, 1, 10, 1));
    const __m128i packed = _mm_packs_epi32(pairs, _mm_setzero_si128());
    const __m128i groups = _mm_madd_epi16(packed, _mm_setr_epi16(100, 1, 100, 1, 0, 0, 0, 0));
    *result = (uint32_t)_mm_cvtsi128_si32(groups) * 10000 +
        (uint32_t)_mm_cvtsi128_si32(_mm_srli_si128(groups, 4));
#else
    // Reduce byte lanes to decimal pairs, then groups of four digits.
    const uint64_t pair_mask = UINT64_C(0x00ff00ff00ff00ff);
    const uint64_t pairs = (digits & pair_mask) * 10 + ((digits >> 8) & pair_mask);
    const uint64_t group_mask = UINT64_C(0x0000ffff0000ffff);
    const uint64_t groups = (pairs & group_mask) * 100 + ((pairs >> 16) & group_mask);
    *result = (uint32_t)groups * 10000 + (uint32_t)(groups >> 32);
#endif
    return true;
}
#endif

static int32_t fdn_parse_decimal(const fdn_string *value, size_t start, uint64_t cutoff,
                                 unsigned last, uint64_t *result) {
    size_t index = start;
    uint64_t number = 0;
    const size_t available = value->length - start;
    // Eighteen decimal digits fit in every supported 64-bit magnitude.
    const size_t fast_end = start + (available < 18 ? available : 18);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    while (fast_end - index >= 8) {
        uint32_t group;
        if (!fdn_decimal_eight(value->data + index, &group)) {
            return FDN_PARSE_INVALID;
        }
        number = number * UINT64_C(100000000) + group;
        index += 8;
    }
#endif
    while (index < fast_end) {
        const unsigned digit = (unsigned)((unsigned char)value->data[index++] - '0');
        if (digit > 9) {
            return FDN_PARSE_INVALID;
        }
        number = number * 10 + digit;
    }
    while (index < value->length) {
        const unsigned digit = (unsigned)((unsigned char)value->data[index++] - '0');
        if (digit > 9) {
            return FDN_PARSE_INVALID;
        }
        if (number > cutoff || (number == cutoff && digit > last)) {
            return FDN_PARSE_OUT_OF_RANGE;
        }
        number = number * 10 + digit;
    }
    if (index == start) {
        return FDN_PARSE_INVALID;
    }
    *result = number;
    return FDN_PARSE_OK;
}

#endif
