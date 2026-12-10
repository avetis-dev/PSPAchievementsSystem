/* psp_libc.h - see psp_libc.c */
#ifndef PSP_LIBC_H
#define PSP_LIBC_H

#include <stddef.h>
#include <stdint.h>

/* Makes the heap (as big as partition 1 allows, up to 256 KB). Its size, or 0. */
uint32_t heap_open(void);
void heap_close(void);

void* malloc(size_t n);
void* calloc(size_t n, size_t size);
void* realloc(void* p, size_t n);
void  free(void* p);

#endif
