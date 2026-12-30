/* What a window needs from its system without SDL. */
#ifndef FOUNDATION_WINDOW_SYSTEM_H
#define FOUNDATION_WINDOW_SYSTEM_H

#include <stdbool.h>

/* A window opens, before SDL starts, or is closed. While one is open, Ctrl+C and the request of the
   system to end the program close it. */
void system_window(bool open);

#endif
