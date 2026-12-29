/* Finds the font of the system that has a letter. */
#ifndef FOUNDATION_WINDOW_FONTS_H
#define FOUNDATION_WINDOW_FONTS_H

#include <stdbool.h>
#include <stdint.h>

#define FONTS_PATH 1024

typedef struct fonts_wish {
    uint32_t letter;
    int32_t weight;
    bool mono;
    /* Asks for a picture with colors. */
    bool emoji;
} fonts_wish;

/* Gives the file of a font and its number in the file. */
bool fonts_find(const fonts_wish* wish, char path[FONTS_PATH], uint32_t* index);
/* The language of the person, as "ja" or "zh-TW", or an empty text. */
const char* fonts_language(void);

#endif
