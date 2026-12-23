#include <library_frames.h>
#include <stdio.h>
#include <stdlib.h>

static void values(void) {
    for (int32_t index = 0; index < 7; index++) {
        printf("%.17g\n", frames_mixed(index, index * 1.5, 3.25));
    }
    printf("%d %d\n", frames_sum(20), frames_deep(300, 5));
}

int main(int count, char **arguments) {
    const int mode = count > 1 ? atoi(arguments[1]) : 0;
    setvbuf(stdout, NULL, _IONBF, 0);
    if (mode == 0) values();
    /* A panic before the function has called anything. */
    if (mode == 1) frames_mixed(7, 1, 2);
    /* A panic after a call that returned. */
    if (mode == 2) frames_mixed(17, 1, 2);
    if (mode == 3) frames_deep(0, 3);
    if (mode == 4) frames_sum(2000);
    /* A second entry into the library on the same thread. */
    if (mode == 5) {
        printf("%d\n", frames_deep(200, 5));
        frames_mixed(7, 1, 2);
    }
    return 0;
}
