#include <stdint.h>

typedef double (*mixed_callback)(
    int32_t, int32_t, void *, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t,
    double, double, double, double, double, double, double, double, double);

double invoke_mixed(mixed_callback callback, void *data) {
    return callback(1, 2, data, 3, 4, 5, 6, 7, 8,
                    1.5, 2.5, 3.5, 4.5, 5.5, 6.5, 7.5, 8.5, 9.5);
}

typedef float (*repeat_callback)(
    int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, void *, int32_t, float);

float repeat_mixed(repeat_callback callback, void *data, void (*destroy)(void *)) {
    const float first = callback(1, 2, 3, 4, 5, 6, data, 7, 1.5f);
    const float second = callback(1, 2, 3, 4, 5, 6, data, 7, 2.5f);
    destroy(data);
    return first + second;
}
