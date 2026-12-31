#include <unistd.h>

extern unsigned char fdn_processor_wide;

/* The linker puts this behind the constructor of the runtime that fills the byte. */
__attribute__((constructor)) static void choose_steps(void) { fdn_processor_wide = 0; }

__attribute__((destructor)) static void check_steps(void) {
    if (fdn_processor_wide != 0) _exit(70);
}
