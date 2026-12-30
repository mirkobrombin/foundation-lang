/* functions that run before and after the program, sections with names,
    weak and hidden symbols */
#include <stdio.h>
#include <stdlib.h>
#define ITEM(name, number) static const struct item name __attribute__((used, \
    section("items"))) = {#name, number}
struct item {
    const char *name;
    int number;
};

__attribute__((constructor)) static void plain(void) {
    puts("plain");
}

__attribute__((constructor(300))) static void later(void) {
    puts("later");
}

__attribute__((constructor(200))) static void sooner(void) {
    puts("sooner");
}

__attribute__((constructor)) static void second(void) {
    puts("second");
}

__attribute__((destructor)) static void last(void) {
    puts("last");
}

__attribute__((destructor)) static void almost(void) {
    puts("almost");
}

__attribute__((destructor(400))) static void end(void) {
    puts("end");
}

static void leaves(void) {
    puts("leaves");
}

ITEM(one, 1);
ITEM(two, 22);
ITEM(three, 333);
extern const struct item __start_items[], __stop_items[];
__attribute__((section("counts"))) int count = 5;
__attribute__((section("counts"))) int other[3];
__attribute__((visibility("hidden"))) int inner = 8;
__attribute__((weak)) int soft = 9;
extern char **environ;
int main(void) {
    atexit(leaves);
    int sum = 0;
    for (const struct item *p = __start_items; p < __stop_items; p++) {
        printf("%s %d\n", p->name, p->number);
        sum += p->number;
    }
    count += sum;
    other[1] = count * 2;
    printf("%d %d %d %d %d\n", count, other[0] + other[1], inner, soft, environ != 0);
    return 0;
}
