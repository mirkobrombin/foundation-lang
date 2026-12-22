#include "foundation/runtime.h"

int32_t seven(int a, int b, int c, int d, int e, int f, int g) {
    return a == 1 && b == 2 && c == 3 && d == 4 && e == 5 && f == 6 && g == 7 ? 42 : -1;
}

fdn_string nine(int a, int b, int c, int d, int e, int f, int g, int h, int i) {
    if (seven(a, b, c, d, e, f, g) != 42 || h != 8 || i != 9) {
        return fdn_string_static("bad", 3);
    }
    return fdn_string_static("stack", 5);
}
