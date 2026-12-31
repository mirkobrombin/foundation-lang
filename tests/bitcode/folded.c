#include <stdio.h>

// The lower half of an address is a constant that only the linked program knows.
static const char text[] = "lower half";

__attribute__((noinline)) static unsigned bucket(void) {
    return (unsigned)(unsigned long)text % 53u;
}

__attribute__((noinline)) static unsigned short narrow(void) {
    return (unsigned short)((unsigned long)(text + 3) >> 0) ^ 0x5a5a;
}

int main(void) {
    volatile unsigned long whole = (unsigned long)text;
    const unsigned long seen = whole;
    printf("%d\n", bucket() == (unsigned)seen % 53u);
    printf("%d\n", narrow() == (unsigned short)((unsigned short)(seen + 3) ^ 0x5a5a));
    return 0;
}
