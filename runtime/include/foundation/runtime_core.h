#ifndef FOUNDATION_RUNTIME_CORE_H
#define FOUNDATION_RUNTIME_CORE_H

#include <float.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
static_assert(sizeof(float) == 4 && FLT_RADIX == 2 && FLT_MANT_DIG == 24,
              "Foundation f32 requires IEEE 754 binary32");
static_assert(sizeof(double) == 8 && FLT_RADIX == 2 && DBL_MANT_DIG == 53,
              "Foundation f64 requires IEEE 754 binary64");
#else
_Static_assert(sizeof(float) == 4 && FLT_RADIX == 2 && FLT_MANT_DIG == 24,
               "Foundation f32 requires IEEE 754 binary32");
_Static_assert(sizeof(double) == 8 && FLT_RADIX == 2 && DBL_MANT_DIG == 53,
               "Foundation f64 requires IEEE 754 binary64");
#endif

#ifndef FOUNDATION_LAYOUT_MACROS_DEFINED
#define FOUNDATION_LAYOUT_MACROS_DEFINED
#ifdef __cplusplus
#define FDN_ALIGNAS(alignment) alignas(alignment)
#else
#define FDN_ALIGNAS(alignment) _Alignas(alignment)
#endif
#if defined(_MSC_VER)
#define FDN_STRUCT_ALIGN(alignment) __declspec(align(alignment))
#define FDN_PACKED_BEGIN __pragma(pack(push, 1))
#define FDN_PACKED_END __pragma(pack(pop))
#define FDN_PACKED
#else
#define FDN_STRUCT_ALIGN(alignment) __attribute__((aligned(alignment)))
#define FDN_PACKED_BEGIN
#define FDN_PACKED_END
#define FDN_PACKED __attribute__((packed))
#endif
#if defined(__GNUC__) || defined(__clang__)
#define FDN_BITFIELD __extension__
#else
#define FDN_BITFIELD
#endif
#endif

/* MSVC 19.52 can return a cleared value from a move that it inlines. */
#if defined(_MSC_VER) && !defined(__clang__)
#define FDN_MOVE static inline __declspec(noinline)
#else
#define FDN_MOVE static inline
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct fdn_frame {
    struct fdn_frame *previous;
    const char *package_name;
    const char *function_name;
    const char *source_file;
    uint32_t line;
    uint32_t column;
    uint8_t native_boundary;
} fdn_frame;

#ifndef FOUNDATION_FDN_STRING_DEFINED
#define FOUNDATION_FDN_STRING_DEFINED
typedef struct fdn_string {
    const char *data;
    size_t length;
    uint8_t owned;
} fdn_string;
#endif

#ifndef FOUNDATION_FDN_STRING_STATIC_DEFINED
#define FOUNDATION_FDN_STRING_STATIC_DEFINED
static inline fdn_string fdn_string_static(const char *data, size_t length) {
    fdn_string value = {data, length, 0};
    return value;
}
#endif

#if defined(__linux__) && (defined(__x86_64__) || defined(__aarch64__)) && \
    !defined(FOUNDATION_FDN_SYSCALL_DEFINED)
#define FOUNDATION_FDN_SYSCALL_DEFINED
#if defined(__x86_64__)
#define FDN_SYSCALL_NR(x86_64, aarch64) (x86_64)
#else
#define FDN_SYSCALL_NR(x86_64, aarch64) (aarch64)
#endif
static inline intptr_t fdn_syscall(intptr_t number, intptr_t a1, intptr_t a2, intptr_t a3,
                                   intptr_t a4, intptr_t a5, intptr_t a6) {
#if defined(__x86_64__)
    register intptr_t r10 __asm__("r10") = a4;
    register intptr_t r8 __asm__("r8") = a5;
    register intptr_t r9 __asm__("r9") = a6;
    intptr_t result;
    __asm__ __volatile__("syscall"
                         : "=a"(result)
                         : "a"(number), "D"(a1), "S"(a2), "d"(a3), "r"(r10), "r"(r8), "r"(r9)
                         : "rcx", "r11", "memory");
    return result;
#else
    register intptr_t x8 __asm__("x8") = number;
    register intptr_t x0 __asm__("x0") = a1;
    register intptr_t x1 __asm__("x1") = a2;
    register intptr_t x2 __asm__("x2") = a3;
    register intptr_t x3 __asm__("x3") = a4;
    register intptr_t x4 __asm__("x4") = a5;
    register intptr_t x5 __asm__("x5") = a6;
    __asm__ __volatile__("svc #0"
                         : "+r"(x0)
                         : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5)
                         : "memory");
    return x0;
#endif
}
#endif

#if defined(__GNUC__) || defined(__clang__)
static inline void fdn_memory_copy(void *destination, const void *source, size_t length) {
    __builtin_memcpy(destination, source, length);
}
static inline void fdn_memory_set(void *destination, uint8_t value, size_t length) {
    __builtin_memset(destination, value, length);
}
#else
void fdn_memory_copy(void *destination, const void *source, size_t length);
void fdn_memory_set(void *destination, uint8_t value, size_t length);
#endif

void fdn_frame_enter(fdn_frame *frame, const char *package_name, const char *function_name,
                     const char *source_file, uint32_t line, uint32_t column);
void fdn_frame_enter_native(fdn_frame *frame, const char *function_name, const char *source_file,
                            uint32_t line, uint32_t column);
/* Enter a frame and return the slot of this thread that names the innermost one. */
fdn_frame **fdn_frame_open(fdn_frame *frame, const char *package_name, const char *function_name,
                           const char *source_file, uint32_t line, uint32_t column);
void fdn_frame_leave(fdn_frame *frame);
static inline void fdn_frame_location(fdn_frame *frame, uint32_t line, uint32_t column) {
    frame->line = line;
    frame->column = column;
}
fdn_frame *fdn_frame_current(void);

#if !defined(FDN_RUNTIME_EXPORTS_STRING_MOVE)
static inline
#endif
fdn_string fdn_string_move(fdn_string *value) {
    const fdn_string result = *value;
    value->data = NULL;
    value->length = 0;
    value->owned = 0;
    return result;
}

/* A String as Foundation code keeps it. The state is 0 for bytes that live as long as the process
   and 1 for a block of fdn_alloc, and both are an fdn_string bit by bit. With the highest bit of
   the state set, the bytes are in the value itself, from its first byte on, and the last byte holds
   that bit and the length. Such a value has no address in it, so it can be moved. C code never
   meets it: the compiler converts it where a call leaves Foundation. */
#if defined(__GNUC__) || defined(__clang__)
#define FDN_TEXT_ALIAS __attribute__((may_alias))
#else
#define FDN_TEXT_ALIAS
#endif
typedef struct FDN_TEXT_ALIAS fdn_text {
    const char *data;
    size_t length;
    size_t state;
} fdn_text;

#define FDN_TEXT_INSIDE (sizeof(fdn_text) - 1U)
#define FDN_TEXT_SHIFT (8U * (sizeof(size_t) - 1U))
#define FDN_TEXT_MARK ((size_t)0x80U << FDN_TEXT_SHIFT)

#if (defined(__BYTE_ORDER__) && __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__)
#error "a short String needs a little-endian target"
#endif

static inline bool fdn_text_inside(const fdn_text *value) {
    return (value->state & FDN_TEXT_MARK) != 0;
}
static inline size_t fdn_text_length(const fdn_text *value) {
    return fdn_text_inside(value) ? (value->state >> FDN_TEXT_SHIFT) & 0x7fU : value->length;
}
static inline fdn_text fdn_text_static(const char *data, size_t length) {
    const fdn_text value = {data, length, 0};
    return value;
}
/* The same text for C code. It names the bytes of the value, which must stay where it is. */
static inline fdn_string fdn_text_lend(const fdn_text *value) {
    fdn_string result;
    if (fdn_text_inside(value)) {
        result.data = (const char *)value;
        result.length = (value->state >> FDN_TEXT_SHIFT) & 0x7fU;
        result.owned = 0;
        return result;
    }
    result.data = value->data;
    result.length = value->length;
    result.owned = value->state != 0;
    return result;
}
static inline fdn_text fdn_text_move(fdn_text *value) {
    const fdn_text result = *value;
    *value = fdn_text_static(NULL, 0);
    return result;
}
/* A new text with the bytes, inside the value where they fit. */
fdn_text fdn_text_copy(const char *data, size_t length);
/* The functions of the runtime that write a short text straight into its value. The compiler
   calls them instead of those that return an fdn_string. */
fdn_text foundation_text_copy(const fdn_string *value);
fdn_text foundation_text_from(const uint8_t *data, uint64_t length);
fdn_string foundation_runtime_format_bool(bool value);
fdn_string foundation_runtime_format_i8(int8_t value);
fdn_string foundation_runtime_format_i16(int16_t value);
fdn_string foundation_runtime_format_i32(int32_t value);
fdn_string foundation_runtime_format_i64(int64_t value);
fdn_string foundation_runtime_format_isize(intptr_t value);
fdn_string foundation_runtime_format_u8(uint8_t value);
fdn_string foundation_runtime_format_u16(uint16_t value);
fdn_string foundation_runtime_format_u32(uint32_t value);
fdn_string foundation_runtime_format_u64(uint64_t value);
fdn_string foundation_runtime_format_usize(size_t value);
fdn_string foundation_runtime_format_u64_base(uint64_t value, uint32_t base);
/* The same texts, written straight into the value that keeps them. */
fdn_text foundation_text_bool(bool value);
fdn_text foundation_text_i8(int8_t value);
fdn_text foundation_text_i16(int16_t value);
fdn_text foundation_text_i32(int32_t value);
fdn_text foundation_text_i64(int64_t value);
fdn_text foundation_text_isize(intptr_t value);
fdn_text foundation_text_u8(uint8_t value);
fdn_text foundation_text_u16(uint16_t value);
fdn_text foundation_text_u32(uint32_t value);
fdn_text foundation_text_u64(uint64_t value);
fdn_text foundation_text_usize(size_t value);
int32_t foundation_runtime_parse_u64(const fdn_string *value, uint64_t *result);
int32_t foundation_runtime_parse_i64(const fdn_string *value, int64_t *result);
int32_t foundation_text_slice(const fdn_string *value, uint64_t start, uint64_t end,
                              fdn_text *result);
bool foundation_text_json(uint64_t handle, uint64_t index, fdn_text *output);
uint64_t foundation_text_json_plain(const fdn_string *value, uint64_t *offset, fdn_text *result);
bool foundation_text_json_number(const fdn_string *value, uint64_t *offset, fdn_text *result);
/* Take over what C code returned. */
fdn_text fdn_text_take(fdn_string value);
void fdn_text_drop(fdn_text *value);
fdn_text fdn_text_concat(const fdn_text *left, const fdn_text *right);
/* Adds the bytes of another text at the end, or its own once more. */
void fdn_text_append(fdn_text *value, const fdn_text *more);
int fdn_text_equal(const fdn_text *left, const fdn_text *right);
/* A String that Foundation code hands to C for good. C releases it with fdn_string_drop. */
fdn_string fdn_text_give(fdn_text value);
void fdn_text_println(const fdn_text *value);

/* The string that a C function reads. Only a text inside its value needs the room for it, which
   has to last as long as the call. */
static inline const fdn_string *fdn_text_view(fdn_string *room, const fdn_text *value) {
    if (!fdn_text_inside(value)) return (const fdn_string *)(const void *)value;
    *room = fdn_text_lend(value);
    return room;
}
/* What C code lends to Foundation. */
static inline fdn_text fdn_text_borrow(const fdn_string *value) {
    return fdn_text_static(value->data, value->length);
}

/* Turn a value where it is: into the form of C before C code changes or receives it, and back. */
void fdn_abi_text_give(fdn_text *value);
void fdn_abi_text_take(fdn_text *value);
static inline fdn_string *fdn_text_open_edit(fdn_text *value) {
    if (fdn_text_inside(value)) fdn_abi_text_give(value);
    return (fdn_string *)(void *)value;
}
/* The same for code that passes every aggregate by its address. */
const fdn_string *fdn_abi_text_view(fdn_string *room, const fdn_text *value);
void fdn_abi_text_concat(fdn_text *result, const fdn_text *left, const fdn_text *right);
#if !defined(FOUNDATION_FREESTANDING)
fdn_text *fdn_text_arguments(int32_t argc, char **argv, size_t *count);
#endif

void fdn_string_drop(fdn_string *value);
fdn_string fdn_string_concat(fdn_string left, fdn_string right);
int fdn_string_equal(fdn_string left, fdn_string right);
void fdn_println(fdn_string value);
void fdn_abi_string_concat(fdn_string *result, const fdn_string *left,
                           const fdn_string *right);
int fdn_abi_string_equal(const fdn_string *left, const fdn_string *right);
void fdn_abi_println(const fdn_string *value);
#if !defined(FOUNDATION_FREESTANDING)
/* Add the numbers from a position to a limit in blocks, as long as no step of the sum can
   overflow. Return the position of the first number that is left for a checked loop. */
size_t fdn_abi_sum_i64(const int64_t *items, size_t count, size_t from, size_t limit,
                       int64_t *sum);
size_t fdn_abi_sum_u64(const uint64_t *items, size_t count, size_t from, size_t limit,
                       uint64_t *sum);
fdn_string *fdn_program_arguments(int32_t argc, char **argv, size_t *count);
#endif
void fdn_abi_panic(const fdn_string *message);
size_t fdn_bounds_check(size_t index, size_t length);
void *fdn_alloc(size_t size);
void fdn_dealloc(void *value);
/* Storage for a value that may need more alignment than malloc promises. The caller passes back
   the same alignment. */
void *fdn_alloc_aligned(size_t size, size_t alignment);
void fdn_dealloc_aligned(void *value, size_t alignment);

/* Raw storage for unsafe code. The caller passes back the size it asked for. Allocation returns
   NULL on failure. */
void *foundation_runtime_memory_allocate(size_t size);
void *foundation_runtime_memory_resize(void *value, size_t previous, size_t size);
void foundation_runtime_memory_release(void *value, size_t size);
/* Copies bytes between two blocks that share none. */
void foundation_runtime_memory_copy(void *to, const void *from, size_t size);
/* A block that holds the bytes of a value count times, one after the other. */
void *foundation_runtime_memory_fill(const void *value, size_t size, size_t count);
/* The same for a block that the program goes on to write almost everywhere. */
void *foundation_runtime_memory_fill_dense(const void *value, size_t size, size_t count);
/* The same for blocks of 24 + 16 * bin bytes, with a bin below 64. */
void *foundation_runtime_memory_take(size_t bin);
void foundation_runtime_memory_give(void *value, size_t bin);

/* Keyed hashes for tables. The seed is drawn once for each process. A freestanding program has no
   source of entropy and gets a fixed seed. */
void foundation_runtime_hash_seed(uint64_t *first, uint64_t *second);
uint64_t foundation_runtime_hash_text(const fdn_string *value, uint64_t first, uint64_t second);
/* A text of up to seven bytes as a number that no other text has, or UINT64_MAX. */
uint64_t foundation_runtime_text_word(const fdn_string *value);
uint64_t foundation_runtime_hash_word(uint64_t value, uint64_t first, uint64_t second);
uint64_t foundation_runtime_hash_number(int64_t value, uint64_t first, uint64_t second);
uint64_t foundation_runtime_same_bytes(const void *bytes, uint64_t byte);
size_t fdn_total_allocations(void);
size_t fdn_total_deallocations(void);
size_t fdn_live_allocations(void);

/* Generated callback trampolines borrow the box during each invocation. Once C takes
   ownership, it must stop all invocations before destroying the box exactly once. */
typedef struct fdn_callback_box {
    void *environment;
    void (*invoke)(void);
    void (*drop)(void *);
} fdn_callback_box;

fdn_callback_box *fdn_callback_box_new(void *environment, void (*invoke)(void),
                                        void (*drop)(void *));
void foundation_runtime_callback_box_destroy(void *data);

typedef void (*fdn_shared_call)(void);
uintptr_t fdn_shared_open(void *environment, fdn_shared_call invoke, void (*drop)(void *));
void *fdn_shared_environment(uintptr_t handle);
fdn_shared_call fdn_shared_invoke(uintptr_t handle);
uintptr_t fdn_local_find(uintptr_t key, bool task_local);
uintptr_t fdn_local_install(uintptr_t key, bool task_local, void *environment,
                            fdn_shared_call invoke, void (*drop)(void *));
void *fdn_local_environment(uintptr_t handle);
fdn_shared_call fdn_local_invoke(uintptr_t handle);
bool foundation_runtime_local_enter(uintptr_t handle, bool exclusive);
void foundation_runtime_local_leave(uintptr_t handle, bool exclusive);
void fdn_local_thread_exit(void);
/* The first call of a program. From then on it ends with a message when it uses up a stack. */
void fdn_stack_watch(void);
void foundation_runtime_lock_enter(uint64_t *word);
void foundation_runtime_lock_leave(uint64_t *word);
uintptr_t foundation_runtime_shared_retain(uintptr_t handle);
void foundation_runtime_shared_release(uintptr_t handle);

bool fdn_utf8_valid(const char *value, size_t length);
#ifdef __cplusplus
[[noreturn]] void fdn_panic(fdn_string message);
[[noreturn]] void fdn_panic_cstr(const char *message);
[[noreturn]] void fdn_text_panic(const fdn_text *message);
[[noreturn]] void fdn_invalid_enum_tag(void);
#else
_Noreturn void fdn_panic(fdn_string message);
_Noreturn void fdn_panic_cstr(const char *message);
_Noreturn void fdn_text_panic(const fdn_text *message);
_Noreturn void fdn_invalid_enum_tag(void);
#endif

/* Hosted code keeps the innermost frame of each executable or shared library in this hidden
   thread-local slot. Generated code links and unlinks frames through it directly; native code
   reads the chain through fdn_frame_current. Freestanding code keeps the chain in the hook
   context, so the inline sequences call the out-of-line functions there. */
#if defined(__GNUC__) || defined(__clang__)
#define FDN_FRAME_UNLIKELY(condition) __builtin_expect(!!(condition), 0)
#else
#define FDN_FRAME_UNLIKELY(condition) (condition)
#endif

#if !defined(FOUNDATION_FREESTANDING)
#if defined(_MSC_VER)
#define FDN_FRAME_SLOT_STORAGE __declspec(thread)
#elif defined(__cplusplus)
#define FDN_FRAME_SLOT_STORAGE thread_local
#else
#define FDN_FRAME_SLOT_STORAGE _Thread_local
#endif
#if (defined(__GNUC__) || defined(__clang__)) && !defined(_WIN32) && \
    !defined(FOUNDATION_SHARED_RUNTIME)
#define FDN_FRAME_SLOT_VISIBILITY __attribute__((visibility("hidden")))
#else
#define FDN_FRAME_SLOT_VISIBILITY
#endif
/* The shared runtime reserves its thread storage when it loads, so no access asks the loader for
   the address. */
#if (defined(__GNUC__) || defined(__clang__)) && defined(__ELF__) && \
    defined(FOUNDATION_SHARED_RUNTIME)
#define FDN_RUNTIME_TLS_MODEL __attribute__((tls_model("initial-exec")))
#else
#define FDN_RUNTIME_TLS_MODEL
#endif
extern FDN_FRAME_SLOT_VISIBILITY FDN_FRAME_SLOT_STORAGE FDN_RUNTIME_TLS_MODEL
    fdn_frame *fdn_frame_current_slot;
/* Where the stack of generated code ended when it last called C. Such a call links no frame. */
#if defined(__linux__) && defined(__x86_64__) && defined(__LP64__)
#define FDN_FRAME_OUTSIDE 1
extern FDN_FRAME_SLOT_VISIBILITY FDN_FRAME_SLOT_STORAGE FDN_RUNTIME_TLS_MODEL
    const char *fdn_frame_outside_slot;
/* Tell a shared runtime where a program keeps the places of its calls, before the first of them. */
void fdn_frame_lend_returns(const void *start, const void *stop);
/* Keep that place while code that calls no trace of its own enters generated code. */
void fdn_frame_enter_generated(fdn_frame *frame);
void fdn_frame_leave_generated(fdn_frame *frame);
#endif
#endif

static inline void fdn_frame_push(fdn_frame *frame, const char *package_name,
                                  const char *function_name, const char *source_file,
                                  uint32_t line, uint32_t column) {
#if defined(FOUNDATION_FREESTANDING)
    fdn_frame_enter(frame, package_name, function_name, source_file, line, column);
#else
    frame->previous = fdn_frame_current_slot;
    frame->package_name = package_name;
    frame->function_name = function_name;
    frame->source_file = source_file;
    frame->line = line;
    frame->column = column;
    frame->native_boundary = 0;
    fdn_frame_current_slot = frame;
#endif
}

static inline void fdn_frame_push_native(fdn_frame *frame, const char *function_name,
                                         const char *source_file, uint32_t line,
                                         uint32_t column) {
#if defined(FOUNDATION_FREESTANDING)
    fdn_frame_enter_native(frame, function_name, source_file, line, column);
#else
    frame->previous = fdn_frame_current_slot;
    frame->package_name = NULL;
    frame->function_name = function_name;
    frame->source_file = source_file;
    frame->line = line;
    frame->column = column;
    frame->native_boundary = 1;
    fdn_frame_current_slot = frame;
#endif
}

/* A function unlinks only a frame that it linked, which filled it. With sanitizers GCC does not
   follow that condition. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif
static inline void fdn_frame_pop(fdn_frame *frame) {
#if defined(FOUNDATION_FREESTANDING)
    fdn_frame_leave(frame);
#else
    if (FDN_FRAME_UNLIKELY(fdn_frame_current_slot != frame)) {
        fdn_panic_cstr("invalid frame chain");
    }
    fdn_frame_current_slot = frame->previous;
#endif
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

/* What a function shows in a trace, for a frame that is linked only when something
   needs it. */
typedef struct fdn_frame_site {
    const char *package_name;
    const char *function_name;
    const char *source_file;
    uint32_t line;
    uint32_t column;
} fdn_frame_site;

/* The function that links the frame unlinks it before it returns, on a condition that the
   compiler does not follow. */
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 12
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdangling-pointer"
#endif
static inline void fdn_frame_need(fdn_frame *frame, bool *linked, const fdn_frame_site *site) {
    if (*linked) return;
#if defined(FOUNDATION_FREESTANDING)
    fdn_frame_enter(frame, site->package_name, site->function_name, site->source_file,
                    site->line, site->column);
#else
    frame->previous = fdn_frame_current_slot;
    frame->package_name = site->package_name;
    frame->function_name = site->function_name;
    frame->source_file = site->source_file;
    frame->line = site->line;
    frame->column = site->column;
    frame->native_boundary = 0;
    fdn_frame_current_slot = frame;
#endif
    *linked = true;
}

#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 12
#pragma GCC diagnostic pop
#endif

/* Locates a failure. The site is null when the frame is linked. */
static inline void fdn_frame_fail(fdn_frame *frame, const fdn_frame_site *site, uint32_t line,
                                  uint32_t column) {
    bool linked = site == NULL;
    fdn_frame_need(frame, &linked, site);
    fdn_frame_location(frame, line, column);
}

static inline size_t fdn_bounds_check_at(size_t index, size_t length, fdn_frame *frame,
                                         uint32_t line, uint32_t column) {
    if (FDN_FRAME_UNLIKELY(index >= length)) {
        fdn_frame_location(frame, line, column);
        return fdn_bounds_check(index, length);
    }
    return index;
}

static inline size_t fdn_bounds_check_from(size_t index, size_t length, fdn_frame *frame,
                                           const fdn_frame_site *site, uint32_t line,
                                           uint32_t column) {
    if (FDN_FRAME_UNLIKELY(index >= length)) {
        fdn_frame_fail(frame, site, line, column);
        return fdn_bounds_check(index, length);
    }
    return index;
}

#include "foundation/runtime_arithmetic.h"
fdn_string foundation_runtime_string_copy(const fdn_string *value);
/* A new String with bytes that the caller knows to be a text. */
fdn_string foundation_runtime_string_from(const uint8_t *data, uint64_t length);
uint64_t foundation_runtime_string_byte_length(const fdn_string *value);
bool foundation_runtime_string_contains(const fdn_string *value, const fdn_string *part);
bool foundation_runtime_string_starts_with(const fdn_string *value, const fdn_string *prefix);
bool foundation_runtime_string_ends_with(const fdn_string *value, const fdn_string *suffix);
bool foundation_runtime_string_matches_at(const fdn_string *value, uint64_t offset,
                                          const fdn_string *part);
// Return the next quote, backslash, or control byte, or zero at end.
uint64_t foundation_runtime_string_next_json_string_byte(const fdn_string *value,
                                                          uint64_t *offset);
// Copy a plain JSON string and advance past the quote. Other bytes stop the
// scan without writing the result. Return 256 at end.
uint64_t foundation_runtime_json_read_plain_string(const fdn_string *value, uint64_t *offset,
                                                   fdn_string *result);
// Skip JSON whitespace and return the byte at the new offset, or 256 at end.
uint64_t foundation_runtime_string_next_json_byte(const fdn_string *value, uint64_t *offset);
// Advance to the delimiter only after reading eight consecutive JSON literals.
bool foundation_runtime_json_literal_block(const fdn_string *value, uint64_t *offset,
                                          uint16_t *tags);
// Advance to the end of the number or the first invalid byte.
bool foundation_runtime_json_scan_number(const fdn_string *value, uint64_t *offset);
bool foundation_runtime_json_read_number(const fdn_string *value, uint64_t *offset,
                                         fdn_string *result);
// Copy eight consecutive numbers and advance to the following delimiter.
bool foundation_runtime_json_read_number_block(const fdn_string *value, uint64_t *offset,
                                               fdn_string *first, fdn_string *second,
                                               fdn_string *third, fdn_string *fourth,
                                               fdn_string *fifth, fdn_string *sixth,
                                               fdn_string *seventh, fdn_string *eighth);
bool foundation_runtime_json_read_string_block(const fdn_string *value, uint64_t *offset,
                                               fdn_string *first, fdn_string *second,
                                               fdn_string *third, fdn_string *fourth,
                                               fdn_string *fifth, fdn_string *sixth,
                                               fdn_string *seventh, fdn_string *eighth);
uint64_t foundation_runtime_json_document_open(const fdn_string *input);
uint64_t foundation_runtime_json_document_entry(uint64_t handle, uint64_t index);
bool foundation_runtime_json_document_text(uint64_t handle, uint64_t index, fdn_string *output);
void foundation_runtime_json_document_close(uint64_t handle);
uint64_t foundation_runtime_string_skip_ascii_digits(const fdn_string *value, uint64_t offset);
int32_t foundation_runtime_string_slice(const fdn_string *value, uint64_t start, uint64_t end,
                                        fdn_string *result);
int32_t foundation_runtime_string_byte_at(const fdn_string *value, uint64_t index,
                                          uint64_t *result);
bool foundation_runtime_string_find(const fdn_string *value, const fdn_string *part,
                                    uint64_t *result);
bool foundation_runtime_string_find_from(const fdn_string *value, const fdn_string *part,
                                         uint64_t start, uint64_t *result);
/* Changes the ASCII letters only. */
/* The canonical text of a UUID: 32 lowercase hexadecimal digits in groups of 8, 4, 4, 4 and 12. */
fdn_string foundation_runtime_uuid_text(uint64_t high, uint64_t low);
fdn_string foundation_runtime_string_change_case(const fdn_string *value, bool upper);
fdn_string foundation_runtime_string_replace(const fdn_string *value, const fdn_string *part,
                                             const fdn_string *fresh);
int32_t foundation_runtime_string_compare(const fdn_string *left, const fdn_string *right);
uint64_t foundation_runtime_string_hash_fnv1a(const fdn_string *value);
uint64_t foundation_runtime_string_builder_open(void);
/* A builder that has room for a number of bytes before it grows. */
uint64_t foundation_runtime_string_builder_open_with(uint64_t capacity);
void foundation_runtime_string_builder_append(uint64_t handle, const fdn_string *value);
/* Add one part of a JSON text. A byte that is not zero goes before it, and one after a String. */
void foundation_runtime_json_write_sign(uint64_t handle, uint8_t before, uint8_t sign);
uint64_t foundation_runtime_string_builder_length(uint64_t handle);
void foundation_runtime_string_builder_cut(uint64_t handle, uint64_t length);
void foundation_runtime_json_write_whole(uint64_t handle, uint8_t before, uint64_t size,
                                         bool negative);
bool foundation_runtime_json_write_real(uint64_t handle, uint8_t before, double value,
                                        uint32_t digits);
void foundation_runtime_json_write_word(uint64_t handle, uint8_t before, const fdn_string *value);
void foundation_runtime_json_write_text(uint64_t handle, uint8_t before, const fdn_string *value,
                                        uint8_t after);
bool foundation_runtime_string_builder_append_code_point(uint64_t handle, uint64_t value);
fdn_string foundation_runtime_string_builder_finish(uint64_t handle);
void foundation_runtime_string_builder_close(uint64_t handle);
uint64_t foundation_runtime_string_builder_live_handles(void);

#if defined(FOUNDATION_FREESTANDING)
/* Freestanding code has no C library headers. These are the memory primitives every C compiler
   may call, and the only C library symbols a freestanding archive may reference. */
void *memcpy(void *destination, const void *source, size_t length);
void *memmove(void *destination, const void *source, size_t length);
void *memset(void *destination, int value, size_t length);
int memcmp(const void *left, const void *right, size_t length);
#if !defined(isfinite)
#define isfinite(value) __builtin_isfinite(value)
#endif
#endif

#ifdef __cplusplus
}
#endif

#endif
