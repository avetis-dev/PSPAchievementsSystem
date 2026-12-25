/*
 * psp_libc.c - the bits of a C library rcheevos needs inside the plugin.
 *
 * The plugin has no C library heap. rcheevos (offline cards only) needs
 * malloc/calloc/realloc/free while it parses rules: a small heap is made for
 * the time of loading a set, and deleted right after. The parsed rules live in
 * their own block (see offach_alloc() in main.c). No heap = malloc returns 0 =
 * no offline cards, never a crash.
 */
#include <pspkernel.h>
#include <pspsysmem_kernel.h>
#include <string.h>

#include "psp_libc.h"
#include "offline_ach.h"

static SceUID s_heap = -1;
static uint32_t s_size;

uint32_t heap_open(void)
{
  static const uint32_t sizes[] = { 48 * 1024, 32 * 1024, 24 * 1024, 16 * 1024 };
  int i;
  heap_close();
  for (i = 0; i < 4; i++) {
    s_heap = sceKernelCreateHeap(1, sizes[i], 1, "PSPforxeRAboraHeap");
    if (s_heap >= 0) {
      s_size = sizes[i];
      return s_size;
    }
  }
  s_heap = -1;
  return 0;
}

uint32_t heap_open_user(uint32_t size, uint32_t keep_free)
{
  heap_close();
  if (sceKernelPartitionMaxFreeMemSize(2) < size + keep_free)
    return 0;
  s_heap = sceKernelCreateHeap(2, size, 1, "PSPforxeRAboraHeapU");
  if (s_heap < 0) {
    s_heap = -1;
    return 0;
  }
  s_size = size;
  return s_size;
}

void heap_close(void)
{
  if (s_heap >= 0)
    sceKernelDeleteHeap(s_heap);
  s_heap = -1;
  s_size = 0;
}

/* every block starts with its size, for realloc */
void* malloc(size_t n)
{
  uint32_t* b;
  if (s_heap < 0 || n == 0)
    return 0;
  b = (uint32_t*)sceKernelAllocHeapMemory(s_heap, (SceSize)(n + 8));
  if (!b) {
    offach_out_of_memory();         /* ends the loading; see offline_ach.c */
    return 0;
  }
  b[0] = (uint32_t)n;
  return b + 2;
}

void free(void* p)
{
  if (p && s_heap >= 0)
    sceKernelFreeHeapMemory(s_heap, (uint32_t*)p - 2);
}

void* calloc(size_t n, size_t size)
{
  void* p = malloc(n * size);
  if (p)
    memset(p, 0, n * size);
  return p;
}

void* realloc(void* p, size_t n)
{
  void* q;
  uint32_t old;
  if (!p)
    return malloc(n);
  if (n == 0) {
    free(p);
    return 0;
  }
  old = ((uint32_t*)p - 2)[0];
  q = malloc(n);
  if (!q)
    return 0;
  memcpy(q, p, old < n ? old : n);
  free(p);
  return q;
}

/* newlib's ctype macros (isalpha, isalnum...) read this table: index c + 1,
 * entry 0 is EOF. ASCII only; rcheevos tests only ASCII. */
const char _ctype_[1 + 256] = {
  0, 32, 32, 32, 32, 32, 32, 32, 32, 32, 40, 40, 40, 40, 40, 32,
  32, 32, 32, 32, 32, 32, 32, 32, 32, 32, 32, 32, 32, 32, 32, 32,
  32, 136, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
  16, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 16, 16, 16, 16, 16,
  16, 16, 65, 65, 65, 65, 65, 65, 1, 1, 1, 1, 1, 1, 1, 1,
  1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 16, 16, 16, 16,
  16, 16, 66, 66, 66, 66, 66, 66, 2, 2, 2, 2, 2, 2, 2, 2,
  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 16, 16, 16, 16,
  32, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  0
};

/* fmod() reports errors here */
int* __errno(void)
{
  static int e;
  return &e;
}
