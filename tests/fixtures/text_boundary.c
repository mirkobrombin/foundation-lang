#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif
#include "foundation/runtime.h"

#include <stdint.h>
#include <string.h>
#if !defined(_WIN32)
#include <pthread.h>
#include <time.h>
#endif

/* The functions of Foundation that this file calls. */
size_t text_measure(const fdn_string *value);
void text_shout(fdn_string *value);
fdn_string text_twice(const fdn_string *value);

typedef fdn_string (*text_label)(const fdn_string *, fdn_string *, void *);

/* A checksum of what C sees, with the length and with the flag that only has two values. */
uint64_t text_sum(const fdn_string *value) {
    uint64_t sum = value->length * 1000003U;
    for (size_t index = 0; index < value->length; ++index) {
        sum = sum * 31U + (unsigned char)value->data[index];
    }
    return value->owned > 1 ? 0 : sum;
}

fdn_string text_make(uint64_t length) {
    if (length == 0) return fdn_string_static("", 0);
    char *data = fdn_alloc(length);
    for (uint64_t index = 0; index < length; ++index) data[index] = (char)('a' + index % 26U);
    fdn_string result;
    memset(&result, 0xa5, sizeof(result));
    result.data = data;
    result.length = length;
    result.owned = 1;
    return result;
}

fdn_string text_fixed(void) { return fdn_string_static("fixed", 5); }

void text_grow(fdn_string *value) {
    char *data = fdn_alloc(value->length + 1U);
    if (value->length != 0) memcpy(data, value->data, value->length);
    data[value->length] = '+';
    const size_t length = value->length + 1U;
    fdn_string_drop(value);
    memset(value, 0x5a, sizeof(*value));
    value->data = data;
    value->length = length;
    value->owned = 1;
}

uint64_t text_pair(const fdn_string *left, fdn_string *middle, const fdn_string *right) {
    const uint64_t sum = text_sum(left) ^ text_sum(right);
    text_grow(middle);
    return sum + middle->length;
}

/* C calls Foundation. */
fdn_string text_back(uint64_t length) {
    fdn_string value = text_make(length);
    const size_t before = text_measure(&value);
    text_shout(&value);
    fdn_string twice = text_twice(&value);
    if (before + 1U != value.length || twice.length != 2U * value.length || twice.owned > 1 ||
        value.owned > 1) {
        fdn_panic_cstr("wrong text from Foundation");
    }
    fdn_string_drop(&value);
    return twice;
}

fdn_string text_describe(uint64_t length, void *data, text_label label) {
    fdn_string value = text_make(length);
    fdn_string name = text_make(length / 2U);
    fdn_string result = label(&value, &name, data);
    text_grow(&result);
    if (text_sum(&name) == 0 && name.length != 0) fdn_panic_cstr("wrong text from a callback");
    fdn_string_drop(&value);
    fdn_string_drop(&name);
    return result;
}

typedef struct text_wait {
    const fdn_string *value;
    fdn_string *result;
    fdn_reactor_operation *operation;
} text_wait;

/* The texts are read and written long after the call that started the operation. */
static void *text_finish(void *raw) {
    text_wait *wait = raw;
#if !defined(_WIN32)
    nanosleep(&(struct timespec){0, 2000000}, NULL);
#endif
    fdn_string made = text_make(wait->value->length);
    if (text_sum(wait->value) == 0 && wait->value->length != 0) made.length = 0;
    fdn_string_drop(wait->result);
    *wait->result = made;
    const int32_t length = (int32_t)(text_sum(wait->value) % 1000003U);
    /* The program may end as soon as the operation is complete. */
    fdn_reactor_operation *operation = wait->operation;
    fdn_dealloc(wait);
    fdn_reactor_complete(operation, length);
    return NULL;
}

void text_later(const fdn_string *value, fdn_string *result, fdn_reactor_operation *operation) {
    text_wait *wait = fdn_alloc(sizeof(*wait));
    *wait = (text_wait){value, result, operation};
#if defined(_WIN32)
    (void)text_finish(wait);
#else
    pthread_t thread;
    if (pthread_create(&thread, NULL, text_finish, wait) != 0) fdn_panic_cstr("no thread");
    (void)pthread_detach(thread);
#endif
}

/* The same work on a thread of the pool. */
uint64_t text_slow_sum(const fdn_string *value) { return text_sum(value); }

fdn_string text_slow_make(uint64_t length) { return text_make(length); }

void text_slow_grow(fdn_string *value) { text_grow(value); }
