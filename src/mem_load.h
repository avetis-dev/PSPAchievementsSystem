/*
 * mem_load.h - reads a little-endian value of 1..4 bytes, in one load when the
 * address allows it (a wider load on an odd address faults on the PSP).
 */
#ifndef MEM_LOAD_H
#define MEM_LOAD_H

#include <stdint.h>

static inline uint32_t mem_load(const volatile uint8_t* p, uint32_t n)
{
  uintptr_t a = (uintptr_t)p;
  uint32_t v, i;
  if (n == 1)
    return *p;
  if (n == 2 && !(a & 1))
    return *(const volatile uint16_t*)a;
  if ((n == 3 || n == 4) && !(a & 3)) {
    v = *(const volatile uint32_t*)a;
    return n == 3 ? v & 0x00FFFFFFu : v;
  }
  for (v = 0, i = 0; i < n && i < 4; i++)
    v |= (uint32_t)p[i] << (8 * i);
  return v;
}

#endif /* MEM_LOAD_H */
