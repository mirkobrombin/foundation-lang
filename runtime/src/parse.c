#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#if !defined(_WIN32) && !defined(__FreeBSD__) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "foundation/runtime.h"

#include <locale.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#if defined(__FreeBSD__)
#include <xlocale.h>
#endif

#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__)) && !defined(_MSC_VER)
#define FDN_PARSE_X86 1
#include <cpuid.h>
#include <stdatomic.h>
#include <tmmintrin.h>
#endif

#if defined(__x86_64__) && defined(__SSE2__)
#include <emmintrin.h>
#endif

#if defined(__aarch64__) && defined(__ARM_NEON) && \
    (defined(__GNUC__) || defined(__clang__)) && !defined(_MSC_VER) && \
    defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define FDN_PARSE_NEON 1
#include <arm_neon.h>
#endif

#if defined(__APPLE__)
#include <xlocale.h>
#endif

enum {
    FDN_PARSE_OK = 0,
    FDN_PARSE_EMPTY = 1,
    FDN_PARSE_INVALID = 2,
    FDN_PARSE_OUT_OF_RANGE = 3,
};

#if defined(__MINGW32__)
extern float __cdecl fdn_mingw_strtof_l(const char *value, char **end, _locale_t locale)
    __asm__("_strtof_l");
#endif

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
#if defined(__x86_64__) && defined(__SSE2__)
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

int32_t foundation_runtime_parse_u64(const fdn_string *value, uint64_t *result) {
    if (value == NULL || result == NULL || (value->data == NULL && value->length != 0)) {
        return FDN_PARSE_INVALID;
    }
    if (value->length == 0) {
        return FDN_PARSE_EMPTY;
    }
    return fdn_parse_decimal(value, 0, UINT64_MAX / 10, UINT64_MAX % 10, result);
}

#if defined(FDN_PARSE_X86)
static bool fdn_decimal_records_has_x86(void) {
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
static size_t fdn_decimal_records_x86(const char *data, size_t length, uint8_t separator,
                                      uint64_t results[8], size_t *consumed) {
    size_t digits = 0;
    while (digits < 8 && (unsigned char)data[digits] != separator) {
        ++digits;
    }
    if (digits == 0 || digits == 8) {
        return 0;
    }
    const size_t width = digits + 1;
    const unsigned lane = (1u << digits) - 1;
    const unsigned mask = lane | (lane << 8);
    const __m128i shift = _mm_cvtsi32_si128((int)((8 - digits) * 8));
    size_t offset = 0;
    size_t count = 0;
    while (count < 8 && length - offset >= width + 8) {
        const char *pair = data + offset;
        if ((unsigned char)pair[digits] != separator ||
            (unsigned char)pair[width + digits] != separator) {
            break;
        }
        uint64_t left, right;
        memcpy(&left, pair, sizeof(left));
        memcpy(&right, pair + width, sizeof(right));
        const __m128i bytes = _mm_unpacklo_epi64(_mm_cvtsi64_si128((long long)left),
                                                  _mm_cvtsi64_si128((long long)right));
        const __m128i decimal = _mm_sub_epi8(bytes, _mm_set1_epi8('0'));
        const __m128i valid = _mm_cmpeq_epi8(decimal,
            _mm_min_epu8(decimal, _mm_set1_epi8(9)));
        if (((unsigned)_mm_movemask_epi8(valid) & mask) != mask) {
            break;
        }
        const __m128i aligned = _mm_sll_epi64(decimal, shift);
        const __m128i pairs = _mm_maddubs_epi16(aligned, _mm_set1_epi16(0x010a));
        const __m128i groups = _mm_madd_epi16(pairs, _mm_set1_epi32(0x00010064));
        uint32_t values[4];
        memcpy(values, &groups, sizeof(values));
        results[count++] = values[0] * 10000u + values[1];
        results[count++] = values[2] * 10000u + values[3];
        offset += width * 2;
    }
    *consumed = offset;
    return count;
}
#elif defined(FDN_PARSE_NEON)
/* Read pairs of records as wide as the first one, which has at most seven digits. */
static size_t fdn_decimal_records_neon(const char *data, size_t length, uint8_t separator,
                                       uint64_t results[8], size_t *consumed) {
    /* Find the first separator in a word, a loop would leave at another place in every list. */
    uint64_t word;
    memcpy(&word, data, sizeof(word));
    const uint64_t low = UINT64_C(0x0101010101010101);
    const uint64_t other = word ^ (low * separator);
    const uint64_t same = (other - low) & ~other & (low << 7U);
    const size_t digits = same == 0 ? 8U : (size_t)__builtin_ctzll(same) / 8U;
    const size_t width = digits + 1;
    if (digits == 0 || digits == 8 || length < width + 8 ||
        (unsigned char)data[width + digits] != separator) {
        return 0;
    }
    const int64x2_t shift = vdupq_n_s64((int64_t)(8 - digits) * 8);
    const uint8x16_t tens = vreinterpretq_u8_u16(vdupq_n_u16(0x010a));
    const uint16x8_t hundreds = vreinterpretq_u16_u32(vdupq_n_u32(UINT32_C(0x00010064)));
    const uint32x4_t myriads =
        vreinterpretq_u32_u64(vdupq_n_u64(UINT64_C(0x0000000100002710)));
    size_t offset = 0;
    size_t count = 0;
    while (count < 8 && length - offset >= width + 8) {
        const uint8_t *pair = (const uint8_t *)data + offset;
        if (pair[digits] != separator || pair[width + digits] != separator) {
            break;
        }
        const uint8x16_t bytes = vcombine_u8(vld1_u8(pair), vld1_u8(pair + width));
        const uint8x16_t values = vsubq_u8(bytes, vdupq_n_u8('0'));
        // The shift drops the bytes behind a record and puts zeros in front of it.
        const uint8x16_t aligned =
            vreinterpretq_u8_u64(vshlq_u64(vreinterpretq_u64_u8(values), shift));
        if (vmaxvq_u8(aligned) > 9) {
            break;
        }
        const uint16x8_t pairs = vpaddlq_u8(vmulq_u8(aligned, tens));
        const uint32x4_t groups = vpaddlq_u16(vmulq_u16(pairs, hundreds));
        vst1q_u64(results + count, vpaddlq_u32(vmulq_u32(groups, myriads)));
        count += 2;
        offset += width * 2;
    }
    *consumed = offset;
    return count;
}
#endif

int32_t foundation_runtime_parse_u64_records(const fdn_string *value, uint8_t separator,
                                             uint64_t *offset, uint64_t *results,
                                             size_t *count) {
    if (value == NULL || offset == NULL || results == NULL || count == NULL ||
        *offset > (uint64_t)value->length || (value->data == NULL && value->length != 0) ||
        separator >= 0x80 || (separator >= '0' && separator <= '9')) {
        return FDN_PARSE_INVALID;
    }
    size_t limit = 8;
    size_t index = (size_t)*offset;
    *count = 0;
    if (index == value->length) {
        return FDN_PARSE_OK;
    }
#if defined(FDN_PARSE_X86)
    if (value->length - index >= 10 && fdn_decimal_records_has_x86()) {
        // On a width change, consume one scalar record before trying the next pair.
        limit = 1;
        size_t consumed = 0;
        const size_t parsed = fdn_decimal_records_x86(value->data + index,
            value->length - index, separator, results, &consumed);
        if (parsed != 0) {
            *count = parsed;
            *offset = index + consumed;
            return FDN_PARSE_OK;
        }
    }
#endif
    size_t parsed = 0;
#if defined(FDN_PARSE_NEON)
    if (value->length - index >= 10) {
        size_t consumed = 0;
        parsed = fdn_decimal_records_neon(value->data + index, value->length - index, separator,
                                          results, &consumed);
        index += consumed;
    }
#endif
    int32_t status = FDN_PARSE_OK;
    while (parsed < limit && index < value->length) {
        const char *start = value->data + index;
        const size_t length = value->length - index;
        const char *delimiter = memchr(start, separator, length);
        const size_t width = delimiter == NULL ? length : (size_t)(delimiter - start);
        const fdn_string record = fdn_string_static(start, width);
        status = fdn_parse_decimal(&record, 0, UINT64_MAX / 10, UINT64_MAX % 10, results + parsed);
        if (status != FDN_PARSE_OK) {
            break;
        }
        index += width + (delimiter != NULL);
        ++parsed;
    }
    *count = parsed;
    *offset = index;
    return parsed == 0 ? status : FDN_PARSE_OK;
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

static unsigned char fdn_ascii_lower(unsigned char value) {
    return value >= 'A' && value <= 'Z' ? (unsigned char)(value + ('a' - 'A')) : value;
}

static bool fdn_ascii_equal(const fdn_string *value, const char *expected) {
    const size_t length = strlen(expected);
    if (value->length != length) {
        return false;
    }
    for (size_t index = 0; index < length; ++index) {
        if (fdn_ascii_lower((unsigned char)value->data[index]) !=
            (unsigned char)expected[index]) {
            return false;
        }
    }
    return true;
}

static bool fdn_float_digit(unsigned char value, bool hexadecimal) {
    return (value >= '0' && value <= '9') ||
           (hexadecimal && fdn_ascii_lower(value) >= 'a' && fdn_ascii_lower(value) <= 'f');
}

static bool fdn_float_digits(const fdn_string *value, size_t *offset, bool hexadecimal,
                             bool prefix_allows_separator, bool *saw_digit) {
    bool previous_digit = prefix_allows_separator;
    while (*offset < value->length) {
        const unsigned char current = (unsigned char)value->data[*offset];
        if (fdn_float_digit(current, hexadecimal)) {
            *saw_digit = true;
            previous_digit = true;
            ++*offset;
            continue;
        }
        if (current != '_') {
            break;
        }
        if (!previous_digit || *offset + 1 >= value->length ||
            !fdn_float_digit((unsigned char)value->data[*offset + 1], hexadecimal)) {
            return false;
        }
        previous_digit = false;
        ++*offset;
    }
    return true;
}

static bool fdn_float_syntax(const fdn_string *value) {
    size_t offset = 0;
    bool hexadecimal = false;
    bool saw_digit = false;
    if (offset < value->length &&
        (value->data[offset] == '+' || value->data[offset] == '-')) {
        ++offset;
    }
    if (offset + 2 <= value->length && value->data[offset] == '0' &&
        fdn_ascii_lower((unsigned char)value->data[offset + 1]) == 'x') {
        hexadecimal = true;
        offset += 2;
    }
    if (!fdn_float_digits(value, &offset, hexadecimal, hexadecimal, &saw_digit)) {
        return false;
    }
    if (offset < value->length && value->data[offset] == '.') {
        ++offset;
        if (!fdn_float_digits(value, &offset, hexadecimal, false, &saw_digit)) {
            return false;
        }
    }
    if (!saw_digit) {
        return false;
    }
    const unsigned char exponent = hexadecimal ? 'p' : 'e';
    if (offset < value->length &&
        fdn_ascii_lower((unsigned char)value->data[offset]) == exponent) {
        bool exponent_digit = false;
        ++offset;
        if (offset < value->length &&
            (value->data[offset] == '+' || value->data[offset] == '-')) {
            ++offset;
        }
        if (!fdn_float_digits(value, &offset, false, false, &exponent_digit) ||
            !exponent_digit) {
            return false;
        }
    } else if (hexadecimal) {
        return false;
    }
    return offset == value->length;
}

static char *fdn_float_copy(const fdn_string *value) {
    if (value->length == SIZE_MAX) {
        return NULL;
    }
    char *copy = fdn_alloc(value->length + 1);
    size_t output = 0;
    for (size_t input = 0; input < value->length; ++input) {
        if (value->data[input] != '_') {
            copy[output++] = value->data[input];
        }
    }
    copy[output] = '\0';
    return copy;
}

typedef struct {
    const char *source;
    size_t exponent_offset;
    size_t first_nonzero;
    size_t digit_count;
    size_t integer_digits;
    unsigned first_value;
    unsigned first_bits;
    int64_t exponent;
    bool negative;
} fdn_hex_number;

static unsigned fdn_hex_digit(unsigned char value) {
    if (value >= '0' && value <= '9') {
        return (unsigned)(value - '0');
    }
    return (unsigned)(fdn_ascii_lower(value) - 'a' + 10);
}

static int64_t fdn_saturating_add_i64(int64_t left, int64_t right) {
    if (right > 0 && left > INT64_MAX - right) {
        return INT64_MAX;
    }
    if (right < 0 && left < INT64_MIN - right) {
        return INT64_MIN;
    }
    return left + right;
}

static int64_t fdn_hex_exponent(const char *source, size_t offset) {
    bool negative = false;
    if (source[offset] == '+' || source[offset] == '-') {
        negative = source[offset] == '-';
        ++offset;
    }
    uint64_t magnitude = 0;
    while (source[offset] != '\0') {
        const uint64_t digit = (uint64_t)(source[offset] - '0');
        if (magnitude > ((uint64_t)INT64_MAX - digit) / UINT64_C(10)) {
            return negative ? INT64_MIN : INT64_MAX;
        }
        magnitude = magnitude * UINT64_C(10) + digit;
        ++offset;
    }
    return negative ? -(int64_t)magnitude : (int64_t)magnitude;
}

static fdn_hex_number fdn_hex_read(const char *source) {
    fdn_hex_number number = {0};
    number.source = source;
    number.first_nonzero = SIZE_MAX;
    size_t offset = 0;
    if (source[offset] == '+' || source[offset] == '-') {
        number.negative = source[offset] == '-';
        ++offset;
    }
    offset += 2;
    bool fractional = false;
    while (fdn_ascii_lower((unsigned char)source[offset]) != 'p') {
        if (source[offset] == '.') {
            fractional = true;
            ++offset;
            continue;
        }
        const unsigned digit = fdn_hex_digit((unsigned char)source[offset]);
        if (digit != 0 && number.first_nonzero == SIZE_MAX) {
            number.first_nonzero = number.digit_count;
            number.first_value = digit;
            number.first_bits = digit >= 8 ? 4U : digit >= 4 ? 3U : digit >= 2 ? 2U : 1U;
        }
        ++number.digit_count;
        if (!fractional) {
            ++number.integer_digits;
        }
        ++offset;
    }
    number.exponent_offset = offset;
    number.exponent = fdn_hex_exponent(source, offset + 1);
    return number;
}

static unsigned fdn_hex_digit_at(const fdn_hex_number *number, size_t ordinal) {
    size_t current = 0;
    size_t offset = number->negative || number->source[0] == '+' ? 3 : 2;
    while (offset < number->exponent_offset) {
        if (number->source[offset] != '.') {
            if (current == ordinal) {
                return fdn_hex_digit((unsigned char)number->source[offset]);
            }
            ++current;
        }
        ++offset;
    }
    return 0;
}

static bool fdn_hex_bit_at(const fdn_hex_number *number, size_t index) {
    if (index < number->first_bits) {
        return (number->first_value & (1U << (number->first_bits - index - 1))) != 0;
    }
    const size_t remaining = index - number->first_bits;
    const size_t ordinal = number->first_nonzero + 1 + remaining / 4;
    const unsigned bit = 3U - (unsigned)(remaining % 4);
    return (fdn_hex_digit_at(number, ordinal) & (1U << bit)) != 0;
}

static uint64_t fdn_hex_prefix(const fdn_hex_number *number, size_t count) {
    uint64_t result = 0;
    for (size_t index = 0; index < count; ++index) {
        result = (result << 1) | (fdn_hex_bit_at(number, index) ? UINT64_C(1) : UINT64_C(0));
    }
    return result;
}

static bool fdn_hex_any_from(const fdn_hex_number *number, size_t index, size_t bit_count) {
    if (index >= bit_count) {
        return false;
    }
    size_t ordinal = number->first_nonzero;
    unsigned bit = number->first_bits - 1U;
    if (index >= number->first_bits) {
        const size_t remaining = index - number->first_bits;
        ordinal += 1 + remaining / 4;
        bit = 3U - (unsigned)(remaining % 4);
    } else {
        bit -= (unsigned)index;
    }
    const unsigned first = fdn_hex_digit_at(number, ordinal);
    const unsigned mask = (1U << (bit + 1U)) - 1U;
    if ((first & mask) != 0) {
        return true;
    }
    size_t current = 0;
    size_t offset = number->negative || number->source[0] == '+' ? 3 : 2;
    while (offset < number->exponent_offset) {
        if (number->source[offset] != '.') {
            if (current > ordinal && fdn_hex_digit((unsigned char)number->source[offset]) != 0) {
                return true;
            }
            ++current;
        }
        ++offset;
    }
    return false;
}

static int64_t fdn_hex_binary_exponent(const fdn_hex_number *number) {
    int64_t position = 0;
    if (number->integer_digits > number->first_nonzero) {
        const size_t digits = number->integer_digits - number->first_nonzero - 1;
        position = digits > (size_t)(INT64_MAX / 4) ? INT64_MAX : (int64_t)digits * 4;
    } else {
        const size_t digits = number->first_nonzero + 1 - number->integer_digits;
        position = digits > (size_t)(INT64_MAX / 4) ? INT64_MIN : -(int64_t)digits * 4;
    }
    int64_t exponent = fdn_saturating_add_i64(number->exponent, position);
    exponent = fdn_saturating_add_i64(exponent, (int64_t)number->first_bits - 1);
    return exponent;
}

static size_t fdn_hex_bit_count(const fdn_hex_number *number) {
    const size_t remaining = number->digit_count - number->first_nonzero - 1;
    if (remaining > (SIZE_MAX - number->first_bits) / 4) {
        return SIZE_MAX;
    }
    return number->first_bits + remaining * 4;
}

static int32_t fdn_hex_bits(const char *source, unsigned precision, int64_t minimum_exponent,
                            int64_t maximum_exponent, uint64_t exponent_bias,
                            unsigned sign_bit, uint64_t *result) {
    const fdn_hex_number number = fdn_hex_read(source);
    const uint64_t sign = number.negative ? UINT64_C(1) << sign_bit : UINT64_C(0);
    if (number.first_nonzero == SIZE_MAX) {
        *result = sign;
        return FDN_PARSE_OK;
    }
    const size_t bit_count = fdn_hex_bit_count(&number);
    int64_t exponent = fdn_hex_binary_exponent(&number);
    const uint64_t leading = UINT64_C(1) << (precision - 1U);
    uint64_t significand = 0;
    if (exponent >= minimum_exponent) {
        if (exponent > maximum_exponent) {
            return FDN_PARSE_OUT_OF_RANGE;
        }
        if (bit_count <= precision) {
            significand = fdn_hex_prefix(&number, bit_count) << (precision - bit_count);
        } else {
            significand = fdn_hex_prefix(&number, precision);
            const bool round = fdn_hex_bit_at(&number, precision);
            const bool sticky = fdn_hex_any_from(&number, precision + 1U, bit_count);
            if (round && (sticky || (significand & UINT64_C(1)) != 0)) {
                ++significand;
            }
            if (significand == (leading << 1U)) {
                significand = leading;
                ++exponent;
                if (exponent > maximum_exponent) {
                    return FDN_PARSE_OUT_OF_RANGE;
                }
            }
        }
        const uint64_t exponent_field = (uint64_t)(exponent + (int64_t)exponent_bias);
        *result = sign | (exponent_field << (precision - 1U)) | (significand - leading);
        return FDN_PARSE_OK;
    }
    const int64_t keep = fdn_saturating_add_i64(
        fdn_saturating_add_i64(exponent, -minimum_exponent), (int64_t)precision);
    bool round = false;
    bool sticky = false;
    if (keep > 0) {
        const size_t kept = (size_t)keep;
        if (kept >= bit_count) {
            significand = fdn_hex_prefix(&number, bit_count) << (kept - bit_count);
        } else {
            significand = fdn_hex_prefix(&number, kept);
            round = fdn_hex_bit_at(&number, kept);
            sticky = fdn_hex_any_from(&number, kept + 1U, bit_count);
        }
    } else if (keep == 0) {
        round = true;
        sticky = fdn_hex_any_from(&number, 1, bit_count);
    }
    if (round && (sticky || (significand & UINT64_C(1)) != 0)) {
        ++significand;
    }
    if (significand == leading) {
        *result = sign | (UINT64_C(1) << (precision - 1U));
    } else {
        *result = sign | significand;
    }
    return FDN_PARSE_OK;
}

static int32_t fdn_hex_f32(const char *source, float *result) {
    uint64_t parsed = 0;
    const int32_t status = fdn_hex_bits(source, 24, -126, 127, 127, 31, &parsed);
    const uint32_t bits = (uint32_t)parsed;
    memcpy(result, &bits, sizeof(bits));
    return status;
}

static int32_t fdn_hex_f64(const char *source, double *result) {
    uint64_t bits = 0;
    const int32_t status = fdn_hex_bits(source, 53, -1022, 1023, 1023, 63, &bits);
    memcpy(result, &bits, sizeof(bits));
    return status;
}

static bool fdn_float_is_hexadecimal(const char *value) {
    size_t offset = value[0] == '+' || value[0] == '-' ? 1 : 0;
    return value[offset] == '0' && fdn_ascii_lower((unsigned char)value[offset + 1]) == 'x';
}

static float fdn_strtof_c(const char *value, char **end) {
#if defined(_WIN32)
    _locale_t locale = _create_locale(LC_NUMERIC, "C");
    if (locale == NULL) {
        fdn_panic_cstr("C numeric locale is unavailable");
    }
#if defined(__MINGW32__)
    const float result = fdn_mingw_strtof_l(value, end, locale);
#else
    const float result = _strtof_l(value, end, locale);
#endif
    _free_locale(locale);
    return result;
#else
    locale_t locale = newlocale(LC_NUMERIC_MASK, "C", (locale_t)0);
    if (locale == (locale_t)0) {
        fdn_panic_cstr("C numeric locale is unavailable");
    }
    const float result = strtof_l(value, end, locale);
    freelocale(locale);
    return result;
#endif
}

static double fdn_strtod_c(const char *value, char **end) {
#if defined(_WIN32)
    _locale_t locale = _create_locale(LC_NUMERIC, "C");
    if (locale == NULL) {
        fdn_panic_cstr("C numeric locale is unavailable");
    }
    const double result = _strtod_l(value, end, locale);
    _free_locale(locale);
    return result;
#else
    locale_t locale = newlocale(LC_NUMERIC_MASK, "C", (locale_t)0);
    if (locale == (locale_t)0) {
        fdn_panic_cstr("C numeric locale is unavailable");
    }
    const double result = strtod_l(value, end, locale);
    freelocale(locale);
    return result;
#endif
}

static int32_t fdn_float_special_f32(const fdn_string *value, float *result) {
    if (fdn_ascii_equal(value, "nan")) {
        *result = NAN;
        return FDN_PARSE_OK;
    }
    if (fdn_ascii_equal(value, "inf") || fdn_ascii_equal(value, "+inf") ||
        fdn_ascii_equal(value, "infinity") || fdn_ascii_equal(value, "+infinity")) {
        *result = INFINITY;
        return FDN_PARSE_OK;
    }
    if (fdn_ascii_equal(value, "-inf") || fdn_ascii_equal(value, "-infinity")) {
        *result = -INFINITY;
        return FDN_PARSE_OK;
    }
    return FDN_PARSE_INVALID;
}

static int32_t fdn_float_special_f64(const fdn_string *value, double *result) {
    if (fdn_ascii_equal(value, "nan")) {
        *result = NAN;
        return FDN_PARSE_OK;
    }
    if (fdn_ascii_equal(value, "inf") || fdn_ascii_equal(value, "+inf") ||
        fdn_ascii_equal(value, "infinity") || fdn_ascii_equal(value, "+infinity")) {
        *result = INFINITY;
        return FDN_PARSE_OK;
    }
    if (fdn_ascii_equal(value, "-inf") || fdn_ascii_equal(value, "-infinity")) {
        *result = -INFINITY;
        return FDN_PARSE_OK;
    }
    return FDN_PARSE_INVALID;
}

int32_t foundation_runtime_parse_f32(const fdn_string *value, float *result) {
    if (value == NULL || result == NULL ||
        (value->data == NULL && value->length != 0)) {
        return FDN_PARSE_INVALID;
    }
    if (value->length == 0) {
        return FDN_PARSE_EMPTY;
    }
    const int32_t special = fdn_float_special_f32(value, result);
    if (special == FDN_PARSE_OK) {
        return FDN_PARSE_OK;
    }
    if (!fdn_float_syntax(value)) {
        return FDN_PARSE_INVALID;
    }
    char *copy = fdn_float_copy(value);
    if (copy == NULL) {
        return FDN_PARSE_OUT_OF_RANGE;
    }
    char *end = NULL;
    if (fdn_float_is_hexadecimal(copy)) {
        const int32_t status = fdn_hex_f32(copy, result);
        fdn_dealloc(copy);
        return status;
    }
    const float parsed = fdn_strtof_c(copy, &end);
    const bool complete = end != NULL && *end == '\0';
    fdn_dealloc(copy);
    if (!complete) {
        return FDN_PARSE_INVALID;
    }
    if (isinf(parsed)) {
        return FDN_PARSE_OUT_OF_RANGE;
    }
    *result = parsed;
    return FDN_PARSE_OK;
}

int32_t foundation_runtime_parse_f64(const fdn_string *value, double *result) {
    if (value == NULL || result == NULL ||
        (value->data == NULL && value->length != 0)) {
        return FDN_PARSE_INVALID;
    }
    if (value->length == 0) {
        return FDN_PARSE_EMPTY;
    }
    const int32_t special = fdn_float_special_f64(value, result);
    if (special == FDN_PARSE_OK) {
        return FDN_PARSE_OK;
    }
    if (!fdn_float_syntax(value)) {
        return FDN_PARSE_INVALID;
    }
    char *copy = fdn_float_copy(value);
    if (copy == NULL) {
        return FDN_PARSE_OUT_OF_RANGE;
    }
    char *end = NULL;
    if (fdn_float_is_hexadecimal(copy)) {
        const int32_t status = fdn_hex_f64(copy, result);
        fdn_dealloc(copy);
        return status;
    }
    const double parsed = fdn_strtod_c(copy, &end);
    const bool complete = end != NULL && *end == '\0';
    fdn_dealloc(copy);
    if (!complete) {
        return FDN_PARSE_INVALID;
    }
    if (isinf(parsed)) {
        return FDN_PARSE_OUT_OF_RANGE;
    }
    *result = parsed;
    return FDN_PARSE_OK;
}

uint64_t foundation_runtime_parse_f64_prefix(const fdn_string *value, double *result) {
    if (value == NULL || result == NULL || value->data == NULL || value->length == 0) {
        return 0;
    }
    char *copy = fdn_float_copy(value);
    if (copy == NULL) {
        return 0;
    }
    char *end = copy;
    *result = fdn_strtod_c(copy, &end);
    const uint64_t length = (uint64_t)(end - copy);
    fdn_dealloc(copy);
    return length;
}

static bool fdn_duration_unit(const char *value, size_t length, uint64_t *unit) {
    if (length == 2 && value[0] == 'n' && value[1] == 's') {
        *unit = UINT64_C(1);
    } else if (length == 2 && value[0] == 'u' && value[1] == 's') {
        *unit = UINT64_C(1000);
    } else if (length == 3 && (unsigned char)value[0] == UINT8_C(0xc2) &&
               (unsigned char)value[1] == UINT8_C(0xb5) && value[2] == 's') {
        *unit = UINT64_C(1000);
    } else if (length == 3 && (unsigned char)value[0] == UINT8_C(0xce) &&
               (unsigned char)value[1] == UINT8_C(0xbc) && value[2] == 's') {
        *unit = UINT64_C(1000);
    } else if (length == 2 && value[0] == 'm' && value[1] == 's') {
        *unit = UINT64_C(1000000);
    } else if (length == 1 && value[0] == 's') {
        *unit = UINT64_C(1000000000);
    } else if (length == 1 && value[0] == 'm') {
        *unit = UINT64_C(60000000000);
    } else if (length == 1 && value[0] == 'h') {
        *unit = UINT64_C(3600000000000);
    } else {
        return false;
    }
    return true;
}

static bool fdn_duration_integer(const fdn_string *value, size_t *offset, uint64_t *result,
                                 bool *consumed) {
    const uint64_t limit = UINT64_C(1) << 63;
    uint64_t parsed = 0;
    *consumed = false;
    while (*offset < value->length) {
        const unsigned char current = (unsigned char)value->data[*offset];
        if (current < '0' || current > '9') {
            break;
        }
        const uint64_t digit = (uint64_t)(current - '0');
        if (parsed > (limit - digit) / UINT64_C(10)) {
            return false;
        }
        parsed = parsed * UINT64_C(10) + digit;
        *consumed = true;
        ++*offset;
    }
    *result = parsed;
    return true;
}

static void fdn_duration_fraction(const fdn_string *value, size_t *offset, uint64_t *result,
                                  double *scale, bool *consumed) {
    const uint64_t limit = UINT64_C(1) << 63;
    bool overflow = false;
    *result = 0;
    *scale = 1.0;
    *consumed = false;
    while (*offset < value->length) {
        const unsigned char current = (unsigned char)value->data[*offset];
        if (current < '0' || current > '9') {
            break;
        }
        *consumed = true;
        ++*offset;
        if (overflow) {
            continue;
        }
        const uint64_t digit = (uint64_t)(current - '0');
        if (*result > (limit - digit) / UINT64_C(10)) {
            overflow = true;
            continue;
        }
        *result = *result * UINT64_C(10) + digit;
        *scale *= 10.0;
    }
}

int32_t foundation_runtime_time_parse_duration(const fdn_string *value, int64_t *result) {
    if (value == NULL || result == NULL ||
        (value->data == NULL && value->length != 0)) {
        return FDN_PARSE_INVALID;
    }
    if (value->length == 0) {
        return FDN_PARSE_EMPTY;
    }
    size_t offset = 0;
    bool negative = false;
    if (value->data[offset] == '+' || value->data[offset] == '-') {
        negative = value->data[offset] == '-';
        ++offset;
    }
    if (offset + 1 == value->length && value->data[offset] == '0') {
        *result = 0;
        return FDN_PARSE_OK;
    }
    if (offset == value->length) {
        return FDN_PARSE_INVALID;
    }
    uint64_t total = 0;
    while (offset < value->length) {
        if (value->data[offset] != '.' &&
            (value->data[offset] < '0' || value->data[offset] > '9')) {
            return FDN_PARSE_INVALID;
        }
        uint64_t integer = 0;
        bool before_point = false;
        if (!fdn_duration_integer(value, &offset, &integer, &before_point)) {
            return FDN_PARSE_OUT_OF_RANGE;
        }
        uint64_t fraction = 0;
        double scale = 1.0;
        bool after_point = false;
        if (offset < value->length && value->data[offset] == '.') {
            ++offset;
            fdn_duration_fraction(value, &offset, &fraction, &scale, &after_point);
        }
        if (!before_point && !after_point) {
            return FDN_PARSE_INVALID;
        }
        const size_t unit_start = offset;
        while (offset < value->length && value->data[offset] != '.' &&
               (value->data[offset] < '0' || value->data[offset] > '9')) {
            ++offset;
        }
        if (unit_start == offset) {
            return FDN_PARSE_INVALID;
        }
        uint64_t unit = 0;
        if (!fdn_duration_unit(value->data + unit_start, offset - unit_start, &unit)) {
            return FDN_PARSE_INVALID;
        }
        const uint64_t limit = UINT64_C(1) << 63;
        if (integer > limit / unit) {
            return FDN_PARSE_OUT_OF_RANGE;
        }
        uint64_t part = integer * unit;
        if (fraction != 0) {
            part += (uint64_t)((double)fraction * ((double)unit / scale));
            if (part > limit) {
                return FDN_PARSE_OUT_OF_RANGE;
            }
        }
        if (total > limit - part) {
            return FDN_PARSE_OUT_OF_RANGE;
        }
        total += part;
    }
    if (!negative && total > (uint64_t)INT64_MAX) {
        return FDN_PARSE_OUT_OF_RANGE;
    }
    if (negative && total == (UINT64_C(1) << 63)) {
        *result = INT64_MIN;
    } else {
        *result = negative ? -(int64_t)total : (int64_t)total;
    }
    return FDN_PARSE_OK;
}
