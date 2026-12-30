#include <stdint.h>
#include <stdio.h>

/* Statements that keep an optimizer from knowing a value, and a few instructions. */
__attribute__((noinline)) static uint64_t hide(uint64_t value) {
    __asm__("" : "+r"(value));
    return value;
}

__attribute__((noinline)) static int kept(int *place) {
    *place = 5;
    __asm__ volatile("" : : "r"(place) : "memory");
    const int first = *place;
    *place = first + 1;
    __asm__ volatile("" : : : "memory");
    return first * 10 + *place;
}

__attribute__((noinline)) static const char *greater(uint32_t a, uint32_t b, const char *x, const char *y) {
    __asm__("cmp %1, %2\n\tcmova %3, %0\n" : "+r"(y) : "r"(a), "r"(b), "r"(x));
    return y;
}

__attribute__((noinline)) static int64_t least(int64_t a, int64_t b) {
    __asm__("cmpq %1, %0; cmovgq %1, %0" : "+r"(a) : "r"(b) : "cc");
    return a;
}

__attribute__((noinline)) static unsigned mixed(unsigned a, unsigned b) {
    unsigned sum;
    unsigned other = b;
    __asm__("movl %2, %0\n addl %1, %0\n xorl $255, %1\n subl %2, %1\n andl $4095, %1\n orl $4096, %1"
            : "=&r"(sum), "+r"(other)
            : "r"(a)
            : "cc");
    return sum * 3 + other;
}

int main(void) {
    int place = 0;
    printf("%llu %d\n", (unsigned long long)hide(77), kept(&place));
    const char *names[] = {"one", "two"};
    for (unsigned i = 0; i < 4; ++i) printf("%s ", greater(i * 0x40000000u, 0x7fffffffu, names[0], names[1]));
    printf("%lld %lld\n", (long long)least(-5, 7), (long long)least(1ll << 40, -(1ll << 41)));
    printf("%u %u\n", mixed(100, 30), mixed(0xfffffff0u, 0x1234));
    unsigned a = 0;
    unsigned b;
    unsigned c = 0;
    unsigned d;
    __asm__("cpuid" : "+a"(a), "=b"(b), "+c"(c), "=d"(d));
    unsigned most;
    __asm__("cpuid" : "=a"(most) : "a"(0), "c"(0) : "ebx", "edx");
    /* The names of the makers are twelve letters. */
    const unsigned letters[] = {b, d, c};
    int plain = 1;
    for (int i = 0; i < 12; ++i) plain &= ((letters[i / 4] >> i % 4 * 8) & 255) >= 32;
    printf("%d %d %d\n", a == most, a > 0, plain);
    __asm__(".p2align 4");
    __asm__ volatile("nop");
    __asm__ volatile("pause");
    __atomic_signal_fence(__ATOMIC_SEQ_CST);
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    return 0;
}
