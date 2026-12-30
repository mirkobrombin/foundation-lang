#include <stdio.h>

/* Numbers of one and two bytes that are compared with others in memory. */
__attribute__((noinline)) int bytes(const unsigned char *left, const unsigned char *right, int count) {
    unsigned char last = right[0];
    int found = 0;
    for (int i = 0; i < count; i++) {
        if (left[i] < last) { found += 1; }
        if (left[i] == right[i]) { found += 16; }
        if (last >= left[count - 1 - i]) { found += 256; }
        last = right[i];
    }
    return found;
}

__attribute__((noinline)) int shorts(const unsigned short *left, unsigned short limit, int count) {
    unsigned number = limit;
    int found = 0;
    do {
        count--;
        if ((int)left[count] > (int)number) { found += count; }
        if (left[count] != (number & 0xff)) { continue; }
        found += 1000;
        number = left[(count + 3) & 7];
    } while (count != 0);
    return found;
}

/* The larger number has more bits than the ones in memory. */
__attribute__((noinline)) int wide(const unsigned char *left, unsigned number, int count) {
    int found = 0;
    for (int i = 0; i < count; i++) {
        if (left[i] < number) { found += 1; }
        number -= 100;
    }
    return found;
}

__attribute__((noinline)) int signs(const signed char *left, const signed char *right, int count) {
    int found = 0;
    for (int i = 0; i < count; i++) {
        if (left[i] < right[i]) { found += 1 << i; }
    }
    return found;
}

int main(void) {
    const unsigned char left[8] = {1, 200, 3, 255, 0, 128, 127, 9};
    const unsigned char right[8] = {2, 100, 3, 254, 128, 0, 129, 9};
    const unsigned short many[8] = {1, 40000, 3, 65535, 0, 32768, 32767, 9};
    printf("%d %d\n", bytes(left, right, 8), bytes(right, left, 8));
    printf("%d %d %d\n", shorts(many, 9, 8), shorts(many, 40000, 8), shorts(many, 32767, 8));
    printf("%d %d\n", wide(left, 256, 8), wide(right, 700, 8));
    printf("%d\n", signs((const signed char *)left, (const signed char *)right, 8));
    return 0;
}
