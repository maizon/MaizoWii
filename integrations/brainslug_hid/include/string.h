/* Minimal freestanding string.h for the Brainslug module: only the two
 * functions maizo_report.h/maizo_pad_map.h use, implemented in main.c.
 * The game process has no libc we can rely on. */
#ifndef MAIZO_BSLUG_STRING_H
#define MAIZO_BSLUG_STRING_H
#include <stddef.h>
void *memset(void *dst, int c, size_t n);
void *memcpy(void *dst, const void *src, size_t n);
#endif
