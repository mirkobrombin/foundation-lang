/* The part of the C library that the letters need, for a program that has none. */
#ifndef FOUNDATION_WINDOW_PAGE_H
#define FOUNDATION_WINDOW_PAGE_H

#include <stddef.h>

void* malloc(size_t size);
void* calloc(size_t count, size_t size);
void* realloc(void* value, size_t size);
void free(void* value);
void* memcpy(void* restrict to, const void* restrict from, size_t size);
void* memset(void* to, int value, size_t size);
size_t strlen(const char* text);
double page_modulo(double value, double by);

#define floorf __builtin_floorf
#define fminf(a, b) ((a) < (b) ? (a) : (b))
#define fmaxf(a, b) ((a) > (b) ? (a) : (b))

/* The letters use only straight and curved outlines, which need these. */
#define STBTT_ifloor(x) ((int)__builtin_floor(x))
#define STBTT_iceil(x) ((int)__builtin_ceil(x))
#define STBTT_sqrt(x) __builtin_sqrt(x)
#define STBTT_fabs(x) __builtin_fabs(x)
#define STBTT_fmod(x, y) page_modulo(x, y)
/* Distance fields use these, and a window makes none. */
#define STBTT_pow(x, y) (__builtin_trap(), 0.0)
#define STBTT_cos(x) (__builtin_trap(), 0.0)
#define STBTT_acos(x) (__builtin_trap(), 0.0)
#define STBTT_malloc(size, data) ((void)(data), malloc(size))
#define STBTT_free(value, data) ((void)(data), free(value))
#define STBTT_assert(condition) ((void)(condition))
#define STBTT_strlen(text) strlen(text)
#define STBTT_memcpy memcpy
#define STBTT_memset memset

#endif
