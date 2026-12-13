/* psp_libc.h - see psp_libc.c */
#ifndef PSP_LIBC_H
#define PSP_LIBC_H

#include <stddef.h>
#include <stdint.h>

/* Makes the heap (as big as partition 1 allows, up to 256 KB). Its size, or 0. */
uint32_t heap_open(void);
/* Fallback: a heap of `size` in the game's own (user) memory, only if at
 * least `keep_free` bytes stay free for the game. Returns the size or 0. */
uint32_t heap_open_user(uint32_t size, uint32_t keep_free);
void heap_close(void);

void* malloc(size_t n);
void* calloc(size_t n, size_t size);
void* realloc(void* p, size_t n);
void  free(void* p);

#endif
