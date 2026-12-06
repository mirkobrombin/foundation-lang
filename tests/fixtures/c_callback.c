#include <stdint.h>

static int32_t drops;

void callback_record_drop(void) {
    drops++;
}

int32_t callback_read_drops(void) {
    return drops;
}

int32_t callback_invoke_and_destroy(int32_t (*callback)(int32_t, void *), void *data,
                                    void (*destroy)(void *)) {
    const int32_t result = callback(24, data);
    destroy(data);
    return result;
}
