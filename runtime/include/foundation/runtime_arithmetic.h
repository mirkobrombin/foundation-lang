#ifndef FOUNDATION_RUNTIME_ARITHMETIC_H
#define FOUNDATION_RUNTIME_ARITHMETIC_H

/* Checked integer arithmetic called by generated C. A translation unit that
   includes this header gets static inline definitions, so the check compiles
   into the caller. The runtime defines FDN_RUNTIME_EXPORTS_ARITHMETIC before
   including it to emit the same functions as the ABI 1 entry points that
   earlier archives and the LLVM backend call by name. */

#include <limits.h>
#include <stdint.h>

#if defined(FDN_RUNTIME_EXPORTS_ARITHMETIC)
#define FDN_ARITHMETIC_SCOPE
#else
#define FDN_ARITHMETIC_SCOPE static inline
#endif

#define FDN_ARITHMETIC_PANIC(message) \
    do { \
        FDN_ARITHMETIC_LOCATE(); \
        fdn_panic_cstr("arithmetic error: " message); \
    } while (0)

#if defined(__clang__) || (defined(__GNUC__) && __GNUC__ >= 5)
#define FDN_HAS_OVERFLOW_BUILTINS 1
#else
#define FDN_HAS_OVERFLOW_BUILTINS 0
#endif

#if FDN_HAS_OVERFLOW_BUILTINS
#define FDN_CHECKED_ADD(TYPE, NAME, MINIMUM, MAXIMUM) \
    TYPE result; \
    if (__builtin_add_overflow(left, right, &result)) { \
        FDN_ARITHMETIC_PANIC(#NAME " overflow"); \
    } \
    return result;
#define FDN_CHECKED_SUBTRACT(TYPE, NAME, MINIMUM, MAXIMUM) \
    TYPE result; \
    if (__builtin_sub_overflow(left, right, &result)) { \
        FDN_ARITHMETIC_PANIC(#NAME " overflow"); \
    } \
    return result;
#define FDN_CHECKED_SIGNED_MULTIPLY(TYPE, NAME, MINIMUM, MAXIMUM) \
    TYPE result; \
    if (__builtin_mul_overflow(left, right, &result)) { \
        FDN_ARITHMETIC_PANIC(#NAME " overflow"); \
    } \
    return result;
#define FDN_CHECKED_UNSIGNED_ADD(TYPE, NAME, MAXIMUM) \
    TYPE result; \
    if (__builtin_add_overflow(left, right, &result)) { \
        FDN_ARITHMETIC_PANIC(#NAME " overflow"); \
    } \
    return result;
#define FDN_CHECKED_UNSIGNED_SUBTRACT(TYPE, NAME, MAXIMUM) \
    TYPE result; \
    if (__builtin_sub_overflow(left, right, &result)) { \
        FDN_ARITHMETIC_PANIC(#NAME " overflow"); \
    } \
    return result;
#define FDN_CHECKED_UNSIGNED_MULTIPLY(TYPE, NAME, MAXIMUM) \
    TYPE result; \
    if (__builtin_mul_overflow(left, right, &result)) { \
        FDN_ARITHMETIC_PANIC(#NAME " overflow"); \
    } \
    return result;
#else
#define FDN_CHECKED_ADD(TYPE, NAME, MINIMUM, MAXIMUM) \
    if ((right > 0 && left > (TYPE)((MAXIMUM) - right)) || \
        (right < 0 && left < (TYPE)((MINIMUM) - right))) { \
        FDN_ARITHMETIC_PANIC(#NAME " overflow"); \
    } \
    return (TYPE)(left + right);
#define FDN_CHECKED_SUBTRACT(TYPE, NAME, MINIMUM, MAXIMUM) \
    if ((right < 0 && left > (TYPE)((MAXIMUM) + right)) || \
        (right > 0 && left < (TYPE)((MINIMUM) + right))) { \
        FDN_ARITHMETIC_PANIC(#NAME " overflow"); \
    } \
    return (TYPE)(left - right);
#define FDN_CHECKED_SIGNED_MULTIPLY(TYPE, NAME, MINIMUM, MAXIMUM) \
    if (left == 0 || right == 0) { \
        return 0; \
    } \
    if ((left == -1 && right == (MINIMUM)) || (right == -1 && left == (MINIMUM))) { \
        FDN_ARITHMETIC_PANIC(#NAME " overflow"); \
    } \
    if ((left > 0 && right > 0 && left > (TYPE)((MAXIMUM) / right)) || \
        (left > 0 && right < 0 && right < (TYPE)((MINIMUM) / left)) || \
        (left < 0 && right > 0 && left < (TYPE)((MINIMUM) / right)) || \
        (left < 0 && right < 0 && left < (TYPE)((MAXIMUM) / right))) { \
        FDN_ARITHMETIC_PANIC(#NAME " overflow"); \
    } \
    return (TYPE)(left * right);
#define FDN_CHECKED_UNSIGNED_ADD(TYPE, NAME, MAXIMUM) \
    if (right > (TYPE)((MAXIMUM) - left)) { \
        FDN_ARITHMETIC_PANIC(#NAME " overflow"); \
    } \
    return (TYPE)(left + right);
#define FDN_CHECKED_UNSIGNED_SUBTRACT(TYPE, NAME, MAXIMUM) \
    if (right > left) { \
        FDN_ARITHMETIC_PANIC(#NAME " overflow"); \
    } \
    return (TYPE)(left - right);
#define FDN_CHECKED_UNSIGNED_MULTIPLY(TYPE, NAME, MAXIMUM) \
    if (left != 0 && right > (TYPE)((MAXIMUM) / left)) { \
        FDN_ARITHMETIC_PANIC(#NAME " overflow"); \
    } \
    return (TYPE)(left * right);
#endif

#define FDN_DEFINE_SIGNED_ARITHMETIC(TYPE, UNSIGNED, NAME, MINIMUM, MAXIMUM, SCOPE, SUFFIX, \
                                     PARAMETERS) \
    SCOPE TYPE fdn_##NAME##_add##SUFFIX(TYPE left, TYPE right PARAMETERS) { \
        FDN_CHECKED_ADD(TYPE, NAME, MINIMUM, MAXIMUM) \
    } \
    SCOPE TYPE fdn_##NAME##_subtract##SUFFIX(TYPE left, TYPE right PARAMETERS) { \
        FDN_CHECKED_SUBTRACT(TYPE, NAME, MINIMUM, MAXIMUM) \
    } \
    SCOPE TYPE fdn_##NAME##_multiply##SUFFIX(TYPE left, TYPE right PARAMETERS) { \
        FDN_CHECKED_SIGNED_MULTIPLY(TYPE, NAME, MINIMUM, MAXIMUM) \
    } \
    SCOPE TYPE fdn_##NAME##_divide##SUFFIX(TYPE left, TYPE right PARAMETERS) { \
        if (right == 0) { \
            FDN_ARITHMETIC_PANIC("division by zero"); \
        } \
        if (left == (MINIMUM) && right == -1) { \
            FDN_ARITHMETIC_PANIC(#NAME " overflow"); \
        } \
        return (TYPE)(left / right); \
    } \
    SCOPE TYPE fdn_##NAME##_remainder##SUFFIX(TYPE left, TYPE right PARAMETERS) { \
        if (right == 0) { \
            FDN_ARITHMETIC_PANIC("remainder by zero"); \
        } \
        if (left == (MINIMUM) && right == -1) { \
            return 0; \
        } \
        return (TYPE)(left % right); \
    } \
    SCOPE TYPE fdn_##NAME##_shift_left##SUFFIX(TYPE left, TYPE right PARAMETERS) { \
        const unsigned int width = (unsigned int)(sizeof(TYPE) * CHAR_BIT); \
        UNSIGNED factor; \
        if (right < 0 || (uintmax_t)right >= (uintmax_t)width) { \
            FDN_ARITHMETIC_PANIC("shift count out of range"); \
        } \
        if (right == 0) { \
            return left; \
        } \
        if ((unsigned int)right == width - 1) { \
            if (left == 0) { \
                return 0; \
            } \
            if (left == (TYPE)-1) { \
                return (MINIMUM); \
            } \
            FDN_ARITHMETIC_PANIC(#NAME " overflow"); \
        } \
        factor = (UNSIGNED)1 << (unsigned int)right; \
        if ((left > 0 && left > (TYPE)((MAXIMUM) / (TYPE)factor)) || \
            (left < 0 && left < (TYPE)((MINIMUM) / (TYPE)factor))) { \
            FDN_ARITHMETIC_PANIC(#NAME " overflow"); \
        } \
        return (TYPE)(left * (TYPE)factor); \
    } \
    SCOPE TYPE fdn_##NAME##_shift_right##SUFFIX(TYPE left, TYPE right PARAMETERS) { \
        const unsigned int width = (unsigned int)(sizeof(TYPE) * CHAR_BIT); \
        if (right < 0 || (uintmax_t)right >= (uintmax_t)width) { \
            FDN_ARITHMETIC_PANIC("shift count out of range"); \
        } \
        if (left >= 0) { \
            return (TYPE)((UNSIGNED)left >> (unsigned int)right); \
        } \
        { \
            const UNSIGNED magnitude = (UNSIGNED)(-(left + 1)); \
            const TYPE shifted = (TYPE)(magnitude >> (unsigned int)right); \
            return (TYPE)(-shifted - 1); \
        } \
    } \
    SCOPE TYPE fdn_##NAME##_negate##SUFFIX(TYPE value PARAMETERS) { \
        if (value == (MINIMUM)) { \
            FDN_ARITHMETIC_PANIC(#NAME " overflow"); \
        } \
        return (TYPE)-value; \
    }

#define FDN_DEFINE_UNSIGNED_ARITHMETIC(TYPE, NAME, MAXIMUM, SCOPE, SUFFIX, PARAMETERS) \
    SCOPE TYPE fdn_##NAME##_add##SUFFIX(TYPE left, TYPE right PARAMETERS) { \
        FDN_CHECKED_UNSIGNED_ADD(TYPE, NAME, MAXIMUM) \
    } \
    SCOPE TYPE fdn_##NAME##_subtract##SUFFIX(TYPE left, TYPE right PARAMETERS) { \
        FDN_CHECKED_UNSIGNED_SUBTRACT(TYPE, NAME, MAXIMUM) \
    } \
    SCOPE TYPE fdn_##NAME##_multiply##SUFFIX(TYPE left, TYPE right PARAMETERS) { \
        FDN_CHECKED_UNSIGNED_MULTIPLY(TYPE, NAME, MAXIMUM) \
    } \
    SCOPE TYPE fdn_##NAME##_divide##SUFFIX(TYPE left, TYPE right PARAMETERS) { \
        if (right == 0) { \
            FDN_ARITHMETIC_PANIC("division by zero"); \
        } \
        return (TYPE)(left / right); \
    } \
    SCOPE TYPE fdn_##NAME##_remainder##SUFFIX(TYPE left, TYPE right PARAMETERS) { \
        if (right == 0) { \
            FDN_ARITHMETIC_PANIC("remainder by zero"); \
        } \
        return (TYPE)(left % right); \
    } \
    SCOPE TYPE fdn_##NAME##_shift_left##SUFFIX(TYPE left, TYPE right PARAMETERS) { \
        const unsigned int width = (unsigned int)(sizeof(TYPE) * CHAR_BIT); \
        if ((uintmax_t)right >= (uintmax_t)width) { \
            FDN_ARITHMETIC_PANIC("shift count out of range"); \
        } \
        if (right != 0 && left > (TYPE)((MAXIMUM) >> (unsigned int)right)) { \
            FDN_ARITHMETIC_PANIC(#NAME " overflow"); \
        } \
        return (TYPE)(left << (unsigned int)right); \
    } \
    SCOPE TYPE fdn_##NAME##_shift_right##SUFFIX(TYPE left, TYPE right PARAMETERS) { \
        const unsigned int width = (unsigned int)(sizeof(TYPE) * CHAR_BIT); \
        if ((uintmax_t)right >= (uintmax_t)width) { \
            FDN_ARITHMETIC_PANIC("shift count out of range"); \
        } \
        return (TYPE)(left >> (unsigned int)right); \
    }

#define FDN_ARITHMETIC_LOCATE() ((void)0)
FDN_DEFINE_SIGNED_ARITHMETIC(int8_t, uint8_t, i8, INT8_MIN, INT8_MAX, FDN_ARITHMETIC_SCOPE, , )
FDN_DEFINE_SIGNED_ARITHMETIC(int16_t, uint16_t, i16, INT16_MIN, INT16_MAX, FDN_ARITHMETIC_SCOPE, , )
FDN_DEFINE_SIGNED_ARITHMETIC(int32_t, uint32_t, i32, INT32_MIN, INT32_MAX, FDN_ARITHMETIC_SCOPE, , )
FDN_DEFINE_SIGNED_ARITHMETIC(int64_t, uint64_t, i64, INT64_MIN, INT64_MAX, FDN_ARITHMETIC_SCOPE, , )
FDN_DEFINE_SIGNED_ARITHMETIC(intptr_t, uintptr_t, isize, INTPTR_MIN, INTPTR_MAX, FDN_ARITHMETIC_SCOPE, , )
FDN_DEFINE_UNSIGNED_ARITHMETIC(uint8_t, u8, UINT8_MAX, FDN_ARITHMETIC_SCOPE, , )
FDN_DEFINE_UNSIGNED_ARITHMETIC(uint16_t, u16, UINT16_MAX, FDN_ARITHMETIC_SCOPE, , )
FDN_DEFINE_UNSIGNED_ARITHMETIC(uint32_t, u32, UINT32_MAX, FDN_ARITHMETIC_SCOPE, , )
FDN_DEFINE_UNSIGNED_ARITHMETIC(uint64_t, u64, UINT64_MAX, FDN_ARITHMETIC_SCOPE, , )
FDN_DEFINE_UNSIGNED_ARITHMETIC(size_t, usize, SIZE_MAX, FDN_ARITHMETIC_SCOPE, , )
#undef FDN_ARITHMETIC_LOCATE

/* These operations take a linked frame and the source location, which is stored only when
   the operation fails, immediately before the panic. The bootstrap source calls them. */
#define FDN_ARITHMETIC_LOCATE() fdn_frame_location(fdn_location_frame, fdn_location_line, \
                                                   fdn_location_column)
#define FDN_ARITHMETIC_LOCATION_PARAMETERS \
    , fdn_frame *fdn_location_frame, uint32_t fdn_location_line, uint32_t fdn_location_column
FDN_DEFINE_SIGNED_ARITHMETIC(int8_t, uint8_t, i8, INT8_MIN, INT8_MAX, static inline, _at, FDN_ARITHMETIC_LOCATION_PARAMETERS)
FDN_DEFINE_SIGNED_ARITHMETIC(int16_t, uint16_t, i16, INT16_MIN, INT16_MAX, static inline, _at, FDN_ARITHMETIC_LOCATION_PARAMETERS)
FDN_DEFINE_SIGNED_ARITHMETIC(int32_t, uint32_t, i32, INT32_MIN, INT32_MAX, static inline, _at, FDN_ARITHMETIC_LOCATION_PARAMETERS)
FDN_DEFINE_SIGNED_ARITHMETIC(int64_t, uint64_t, i64, INT64_MIN, INT64_MAX, static inline, _at, FDN_ARITHMETIC_LOCATION_PARAMETERS)
FDN_DEFINE_SIGNED_ARITHMETIC(intptr_t, uintptr_t, isize, INTPTR_MIN, INTPTR_MAX, static inline, _at, FDN_ARITHMETIC_LOCATION_PARAMETERS)
FDN_DEFINE_UNSIGNED_ARITHMETIC(uint8_t, u8, UINT8_MAX, static inline, _at, FDN_ARITHMETIC_LOCATION_PARAMETERS)
FDN_DEFINE_UNSIGNED_ARITHMETIC(uint16_t, u16, UINT16_MAX, static inline, _at, FDN_ARITHMETIC_LOCATION_PARAMETERS)
FDN_DEFINE_UNSIGNED_ARITHMETIC(uint32_t, u32, UINT32_MAX, static inline, _at, FDN_ARITHMETIC_LOCATION_PARAMETERS)
FDN_DEFINE_UNSIGNED_ARITHMETIC(uint64_t, u64, UINT64_MAX, static inline, _at, FDN_ARITHMETIC_LOCATION_PARAMETERS)
FDN_DEFINE_UNSIGNED_ARITHMETIC(size_t, usize, SIZE_MAX, static inline, _at, FDN_ARITHMETIC_LOCATION_PARAMETERS)
#undef FDN_ARITHMETIC_LOCATION_PARAMETERS
#undef FDN_ARITHMETIC_LOCATE

/* These operations also take the site of a frame that is not linked yet. */
#define FDN_ARITHMETIC_LOCATE() fdn_frame_fail(fdn_location_frame, fdn_location_site, \
                                               fdn_location_line, fdn_location_column)
#define FDN_ARITHMETIC_LOCATION_PARAMETERS \
    , fdn_frame *fdn_location_frame, const fdn_frame_site *fdn_location_site, \
        uint32_t fdn_location_line, uint32_t fdn_location_column
FDN_DEFINE_SIGNED_ARITHMETIC(int8_t, uint8_t, i8, INT8_MIN, INT8_MAX, static inline, _from, FDN_ARITHMETIC_LOCATION_PARAMETERS)
FDN_DEFINE_SIGNED_ARITHMETIC(int16_t, uint16_t, i16, INT16_MIN, INT16_MAX, static inline, _from, FDN_ARITHMETIC_LOCATION_PARAMETERS)
FDN_DEFINE_SIGNED_ARITHMETIC(int32_t, uint32_t, i32, INT32_MIN, INT32_MAX, static inline, _from, FDN_ARITHMETIC_LOCATION_PARAMETERS)
FDN_DEFINE_SIGNED_ARITHMETIC(int64_t, uint64_t, i64, INT64_MIN, INT64_MAX, static inline, _from, FDN_ARITHMETIC_LOCATION_PARAMETERS)
FDN_DEFINE_SIGNED_ARITHMETIC(intptr_t, uintptr_t, isize, INTPTR_MIN, INTPTR_MAX, static inline, _from, FDN_ARITHMETIC_LOCATION_PARAMETERS)
FDN_DEFINE_UNSIGNED_ARITHMETIC(uint8_t, u8, UINT8_MAX, static inline, _from, FDN_ARITHMETIC_LOCATION_PARAMETERS)
FDN_DEFINE_UNSIGNED_ARITHMETIC(uint16_t, u16, UINT16_MAX, static inline, _from, FDN_ARITHMETIC_LOCATION_PARAMETERS)
FDN_DEFINE_UNSIGNED_ARITHMETIC(uint32_t, u32, UINT32_MAX, static inline, _from, FDN_ARITHMETIC_LOCATION_PARAMETERS)
FDN_DEFINE_UNSIGNED_ARITHMETIC(uint64_t, u64, UINT64_MAX, static inline, _from, FDN_ARITHMETIC_LOCATION_PARAMETERS)
FDN_DEFINE_UNSIGNED_ARITHMETIC(size_t, usize, SIZE_MAX, static inline, _from, FDN_ARITHMETIC_LOCATION_PARAMETERS)
#undef FDN_ARITHMETIC_LOCATION_PARAMETERS
#undef FDN_ARITHMETIC_LOCATE

#undef FDN_DEFINE_SIGNED_ARITHMETIC
#undef FDN_DEFINE_UNSIGNED_ARITHMETIC
#undef FDN_CHECKED_ADD
#undef FDN_CHECKED_SUBTRACT
#undef FDN_CHECKED_SIGNED_MULTIPLY
#undef FDN_CHECKED_UNSIGNED_ADD
#undef FDN_CHECKED_UNSIGNED_SUBTRACT
#undef FDN_CHECKED_UNSIGNED_MULTIPLY
#undef FDN_HAS_OVERFLOW_BUILTINS
#undef FDN_ARITHMETIC_PANIC
#undef FDN_ARITHMETIC_SCOPE

#endif
