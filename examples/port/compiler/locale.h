#include_next <locale.h>
#include <stdlib.h>

static inline float strtof_l(const char *text, char **end, locale_t locale) {
    (void)locale;
    return strtof(text, end);
}
static inline double strtod_l(const char *text, char **end, locale_t locale) {
    (void)locale;
    return strtod(text, end);
}
