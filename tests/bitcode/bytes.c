#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define HIDDEN __attribute__((noinline)) static

typedef unsigned char byte;

/* Numbers whose highest byte comes first. */
HIDDEN unsigned get2(const byte *p) { return (p[0] << 8) | p[1]; }
HIDDEN int get2Signed(const signed char *p) { return (p[0] * 256) | (byte)p[1]; }
HIDDEN unsigned get2Sum(const byte *p, int at) { return p[at + 3] * 256u + p[at + 4]; }
HIDDEN uint16_t get2Short(const byte *p) { return (uint16_t)(p[0] << 8 | p[1]); }
HIDDEN unsigned get4(const byte *p) { return ((unsigned)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }
HIDDEN uint64_t get4Wide(const byte *p) { return ((uint64_t)p[4] << 24) | (p[5] << 16) | (p[6] << 8) | p[7]; }
HIDDEN uint64_t get8(const byte *p) { return ((uint64_t)get4(p) << 32) | get4(p + 4); }
HIDDEN uint64_t get8Flat(const byte *p) {
    return (uint64_t)p[0] << 56 | (uint64_t)p[1] << 48 | (uint64_t)p[2] << 40 | (uint64_t)p[3] << 32 |
           (uint64_t)p[4] << 24 | (uint64_t)p[5] << 16 | (uint64_t)p[6] << 8 | (uint64_t)p[7];
}

/* And those with the lowest one first. */
HIDDEN unsigned low2(const byte *p) { return p[0] | p[1] << 8; }
HIDDEN unsigned low4(const byte *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }
HIDDEN uint64_t low8(const byte *p) {
    uint64_t value = 0;
    value |= p[7]; value <<= 8; value |= p[6]; value <<= 8; value |= p[5]; value <<= 8; value |= p[4]; value <<= 8;
    value |= p[3]; value <<= 8; value |= p[2]; value <<= 8; value |= p[1]; value <<= 8; value |= p[0];
    return value;
}
HIDDEN unsigned halves(const uint16_t *p) { return (unsigned)p[1] << 16 | p[0]; }

/* Close, but not one number. */
HIDDEN unsigned get3(const byte *p) { return (p[0] << 16) | (p[1] << 8) | p[2]; }
HIDDEN unsigned mixed(const byte *p) { return ((unsigned)p[1] << 24) | (p[0] << 16) | (p[2] << 8) | p[3]; }
HIDDEN unsigned twice(const byte *p) { return (p[0] << 8) | p[0]; }
HIDDEN unsigned apart(const byte *p) { return (p[0] << 8) | p[2]; }
HIDDEN unsigned overlap(const byte *p) { return (p[0] << 8) + (p[1] << 8); }
HIDDEN unsigned lost(const byte *p) { return ((unsigned)p[0] << 28) | (p[1] << 8); }
HIDDEN unsigned swappedHalves(const uint16_t *p) { return (unsigned)p[0] << 16 | p[1]; }
HIDDEN unsigned between(byte *p, byte *q) {
    const unsigned high = p[0] << 8;
    q[1] = 77;
    return high | p[1];
}
HIDDEN unsigned kept(const byte *p) {
    const unsigned high = p[0] << 8;
    return (high | p[1]) + high;
}

/* The same with stores. */
HIDDEN void put2(byte *p, unsigned v) { p[0] = (byte)(v >> 8), p[1] = (byte)v; }
HIDDEN void put4(byte *p, unsigned v) { p[0] = (byte)(v >> 24), p[1] = (byte)(v >> 16), p[2] = (byte)(v >> 8), p[3] = (byte)v; }
HIDDEN void put4Signed(byte *p, int v) { p[3] = (byte)(v >> 24), p[2] = (byte)(v >> 16), p[1] = (byte)(v >> 8), p[0] = (byte)v; }
HIDDEN void put8(byte *p, uint64_t v) { put4(p, (unsigned)(v >> 32)), put4(p + 4, (unsigned)v); }
HIDDEN void put8Flat(byte *p, uint64_t v) {
    p[0] = (byte)(v >> 56), p[1] = (byte)(v >> 48), p[2] = (byte)(v >> 40), p[3] = (byte)(v >> 32);
    p[4] = (byte)(v >> 24), p[5] = (byte)(v >> 16), p[6] = (byte)(v >> 8), p[7] = (byte)v;
}
HIDDEN void put8Low(byte *p, uint64_t v) {
    for (int i = 0; i < 8; i++) p[i] = (byte)(v >> (i * 8));
}
HIDDEN void put3(byte *p, unsigned v) { p[0] = (byte)(v >> 16), p[1] = (byte)(v >> 8), p[2] = (byte)v; }
HIDDEN void putMixed(byte *p, unsigned v) { p[0] = (byte)(v >> 8), p[1] = (byte)(v >> 24), p[2] = (byte)(v >> 16), p[3] = (byte)v; }
HIDDEN void putTwo(byte *p, unsigned v, unsigned w) { p[0] = (byte)(v >> 8), p[1] = (byte)w; }
HIDDEN void putChanged(byte *p, unsigned v) {
    p[0] = (byte)(v >> 8);
    v += 5;
    p[1] = (byte)v;
}
HIDDEN unsigned putRead(byte *p, unsigned v, const byte *q) {
    p[0] = (byte)(v >> 8);
    const unsigned found = *q;
    p[1] = (byte)v;
    return found;
}
HIDDEN void putMore(byte *p, unsigned v) {
    p[0] = 9, p[1] = (byte)(v >> 24), p[2] = (byte)(v >> 16), p[3] = (byte)(v >> 8), p[4] = (byte)v, p[5] = 8;
}

HIDDEN uint64_t turned(uint64_t v) {
    return __builtin_bswap64(v) + __builtin_bswap32((unsigned)v) * 3ull + __builtin_bswap16((uint16_t)(v + 1));
}

int main(void) {
    byte memory[64];
    unsigned state = 12345;
    for (int round = 0; round < 40; round++) {
        for (int i = 0; i < 64; i++) state = state * 1103515245 + 12345, memory[i] = (byte)(state >> 16 | (round & 4 ? 0x80 : 0));
        const byte *p = memory + round % 7;
        uint16_t pair[2];
        memcpy(pair, p, 4);
        printf("%x %x %x %x %x %llx %llx %llx ", get2(p), (unsigned)get2Signed((const signed char *)p), get2Sum(p, round), get2Short(p), get4(p),
               (unsigned long long)get4Wide(p), (unsigned long long)get8(p), (unsigned long long)get8Flat(p));
        printf("%x %x %llx %x ", low2(p), low4(p), (unsigned long long)low8(p), halves(pair));
        printf("%x %x %x %x %x %x %x %x ", get3(p), mixed(p), twice(p), apart(p), overlap(p), lost(p), swappedHalves(pair), kept(p));
        printf("%x %x ", between(memory, memory + (round & 1)), between(memory + 20, memory));
        const uint64_t v = get8(p) * 6364136223846793005u;
        put2(memory, (unsigned)v), put4(memory + 2, (unsigned)v), put4Signed(memory + 6, (int)v), put8(memory + 10, v);
        put8Flat(memory + 18, v), put8Low(memory + 26, v), put3(memory + 34, (unsigned)v), putMixed(memory + 37, (unsigned)v);
        putTwo(memory + 41, (unsigned)v, (unsigned)(v >> 9)), putChanged(memory + 43, (unsigned)v);
        printf("%x %x ", putRead(memory + 45, (unsigned)v, memory + 45), putRead(memory + 47, (unsigned)v, memory + 48));
        putMore(memory + 50, (unsigned)v);
        for (int i = 0; i < 60; i++) printf("%02x", memory[i]);
        printf(" %llx\n", (unsigned long long)turned(v));
    }
    return 0;
}
