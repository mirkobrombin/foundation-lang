#include <stdarg.h>
#include <stdint.h>
#include <string.h>

int64_t variadic_mix(const uint8_t *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    int64_t total = 0;
    int64_t weight = 1;
    for (const uint8_t *letter = format; *letter != '\0'; ++letter, ++weight) {
        int64_t value = 0;
        switch (*letter) {
        case 'i':
            value = va_arg(arguments, int);
            break;
        case 'u':
            value = (int64_t)va_arg(arguments, unsigned int);
            break;
        case 'l':
            value = va_arg(arguments, int64_t);
            break;
        case 'd':
            value = (int64_t)(va_arg(arguments, double) * 1000.0);
            break;
        case 's':
            value = (int64_t)strlen((const char *)va_arg(arguments, const uint8_t *));
            break;
        default:
            va_end(arguments);
            return -1;
        }
        total += value * weight;
    }
    va_end(arguments);
    return total;
}

int32_t variadic_count(int32_t first, ...) {
    va_list arguments;
    va_start(arguments, first);
    int32_t count = 0;
    for (int32_t value = first; value != 0; value = va_arg(arguments, int32_t)) {
        ++count;
    }
    va_end(arguments);
    return count;
}
