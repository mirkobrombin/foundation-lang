#include "foundation/freestanding.h"
#include "website_examples.h"

static _Alignas(16) unsigned char storage[65536];
static size_t used;
static fdn_context context = FDN_CONTEXT_INIT;
static char name[256];

fdn_context *fdn_hook_context(void) { return &context; }

void *fdn_hook_alloc(size_t size) {
    if (size > sizeof(storage) - used) return NULL;
    void *result = storage + used;
    used += (size + 15u) & ~(size_t)15u;
    return result;
}

void fdn_hook_free(void *value) { (void)value; }

_Noreturn void fdn_hook_panic(fdn_string message, const fdn_panic_location *location) {
    (void)message;
    (void)location;
    __builtin_trap();
}

void *memcpy(void *destination, const void *source, size_t length) {
    unsigned char *target = destination;
    const unsigned char *origin = source;
    while (length-- != 0) *target++ = *origin++;
    return destination;
}

__attribute__((export_name("greeting_input"))) char *greeting_input(void) {
    return name;
}

__attribute__((export_name("greeting_run"))) const char *greeting_run(unsigned int length) {
    if (length > sizeof(name)) return NULL;
    used = 0;
    const fdn_string input = fdn_string_static(name, length);
    const fdn_string greeting = example_greeting(&input);
    return greeting.data;
}
