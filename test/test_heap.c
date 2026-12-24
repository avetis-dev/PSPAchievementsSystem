/* Loading a set with little memory: the loader must say "no memory" or load every
 * rule. It must never take a failed allocation for a rule it cannot read (that
 * looked like "nothing left to earn": no cards in a PS1 game), and never crash.
 *   test_heap [seed] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include "offline_ach.h"

#define RULES 60
static size_t limit, now, peak;
static int failed;
void* __real_malloc(size_t n); void __real_free(void* p); void* __real_calloc(size_t a, size_t b);
static int counting;
void* __wrap_malloc(size_t n)
{
  void* p;
  if (!counting) return __real_malloc(n);
  if (now + n + 16 > limit) { failed++; offach_out_of_memory(); return 0; }
  p = __real_malloc(n);
  now += malloc_usable_size(p) + 16;
  if (now > peak) peak = now;
  return p;
}
void* __wrap_calloc(size_t a, size_t b) { void* p = __wrap_malloc(a * b); if (p) memset(p, 0, a * b); return p; }
void __wrap_free(void* p) { if (p && counting) now -= malloc_usable_size(p) + 16; __real_free(p); }
uint32_t agent_mem_peek(uint32_t a, uint32_t n) { (void)a; (void)n; return 0; }
void* offach_alloc(uint32_t n) { return __real_malloc(n); }
void offach_free(void* p) { __real_free(p); }
void* offach_alloc_temp(uint32_t n) { return __wrap_malloc(n); }
void offach_free_temp(void* p) { __wrap_free(p); }
static uint8_t file[1 << 18]; static uint32_t file_len;
static int rd(void* u, uint32_t pos, void* d, uint32_t n)
{ (void)u; if (pos > file_len) return -1; if (n > file_len - pos) n = file_len - pos; memcpy(d, file + pos, n); return (int)n; }

int main(int argc, char** argv)
{
  uint8_t* q = file + OFFACH_HEADER;
  uint32_t need;
  int i, c, n, bad = 0, oom = 0, all = 0;
  size_t enough = 0;
  srand(argc > 1 ? atoi(argv[1]) : 1);
  memcpy(file, "RAS1", 4);
  *(uint32_t*)(file + 4) = RULES;
  for (i = 0; i < RULES; i++) {
    char t[2048] = "";
    int ml;
    for (c = 0; c < 10; c++)
      sprintf(t + strlen(t), rand() % 3 ? "%s%s0xH%06x=%d" : "%sI:0xX%06x&2097151_d0x %04x!=%d.3.", c ? (rand() % 5 ? "_" : "S") : "",
              rand() % 3 ? "" : "d", rand() % 0x1ffff0, rand() % 200);
    for (c = 0; t[c]; c++) ;
    ml = c + 1;
    *(uint32_t*)q = (uint32_t)(i + 1); q[4] = 5; q[8] = 1; q[10] = 12; q[12] = 60; q[14] = (uint8_t)ml; q[15] = (uint8_t)(ml >> 8);
    memcpy(q + 16 + 72, t, ml);
    q += 16 + 72 + ml;
  }
  file_len = (uint32_t)(q - file);
  *(uint32_t*)(file + 8) = file_len - OFFACH_HEADER;
  counting = 1;
  limit = 1 << 24;
  n = offach_load(rd, 0, 0, 0, &need);
  printf("%d of %d rules, %u bytes; temporary peak %u bytes\n", n, RULES, (unsigned)need, (unsigned)peak);
  if (n != RULES) return 1;
  offach_unload();
  for (limit = 256; limit < 200000; limit += 97) {
    now = 0; failed = 0;
    n = offach_load(rd, 0, 0, 0, &need);
    if (n == RULES) { all++; if (!enough) enough = limit; }
    else if (n == OFFACH_ERR_MEMORY) oom++;
    else { if (!bad++) printf("BAD: %d with %u bytes\n", n, (unsigned)limit); }
    offach_unload();
  }
  printf("all rules %d times (from %u bytes), no memory %d times, wrong %d times\n", all, (unsigned)enough, oom, bad);
  return bad != 0;
}
