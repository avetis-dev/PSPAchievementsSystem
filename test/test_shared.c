/* The shared address list of offline_ach.c against rcheevos' plain way (every rule
 * on its own): random rules on random memory must fire on the same frames.
 *   test_shared [seed] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "offline_ach.h"
#include "rc_runtime_types.h"

#define RULES 120
static uint8_t mem[4096];
static unsigned long reads;
static int frame_no, fired_at[RULES], want_at[RULES];
uint32_t agent_mem_peek(uint32_t a, uint32_t n)
{ uint32_t v = 0, i; reads++; for (i = 0; i < n; i++) v |= (uint32_t)mem[(a + i) & 4095] << (8 * i); return v; }
static uint32_t peek(uint32_t a, uint32_t n, void* u) { (void)u; return agent_mem_peek(a, n); }
static size_t temp_now, temp_peak;
void* offach_alloc(uint32_t n) { return malloc(n); }
void offach_free(void* p) { free(p); }
void* offach_alloc_temp(uint32_t n) { return malloc(n); }
void offach_free_temp(void* p) { free(p); }
static uint8_t* file; static uint32_t file_len;
static int rd(void* u, uint32_t pos, void* d, uint32_t n)
{ (void)u; if (pos > file_len) return -1; if (n > file_len - pos) n = file_len - pos; memcpy(d, file + pos, n); return (int)n; }
static void on(const offach_info* i) { if (fired_at[i->id] < 0) fired_at[i->id] = frame_no; }

static char* put(char* q, const char* s) { while (*s) *q++ = *s++; return q; }
static char* operand(char* q)
{
  static const char* const size[] = { "0xH", "0x ", "0xX", "0xM", "0xT", "0xL", "0xW", "0xI", "0xG", "fF" };
  char b[32];
  int k = rand() % 10;
  sprintf(b, "%s%s%x", k < 5 ? "" : k < 8 ? "d" : "p", size[rand() % 10], rand() % 48);
  return put(q, b);
}
static void make_rule(char* q)
{
  static const char* const op[] = { "=", "!=", "<", "<=", ">", ">=" };
  int groups = 1 + rand() % 3, g, c;
  for (g = 0; g < groups; g++) {
    int conds = 1 + rand() % 5;
    if (g) *q++ = 'S';
    for (c = 0; c < conds; c++) {
      int kind = rand() % 14;
      char b[32];
      if (c) *q++ = '_';
      if (kind < 4) {                        /* a pointer, sometimes two deep */
        int deep = 1 + rand() % 2;
        while (deep--) { q = put(q, "I:"); sprintf(b, "0xX%x&%d_", rand() % 12 * 4, 4095); q = put(q, b); }
      } else if (kind == 4) { q = put(q, "A:"); q = operand(q); *q++ = '_'; }
      else if (kind == 5) { q = put(q, "B:"); q = operand(q); *q++ = '_'; }
      else if (kind == 6 && c) q = put(q, "R:");
      else if (kind == 7 && c) q = put(q, "P:");
      else if (kind == 8) { q = put(q, "K:"); q = operand(q); q = put(q, "*2_"); }
      q = operand(q);
      q = put(q, op[rand() % 6]);
      if (rand() % 3) { sprintf(b, "%d", rand() % 200); q = put(q, b); } else q = operand(q);
      if (rand() % 3 == 0) { sprintf(b, ".%d.", 1 + rand() % 6); q = put(q, b); }
    }
  }
  *q = 0;
}
int main(int argc, char** argv)
{
  int seed = argc > 1 ? atoi(argv[1]) : 1, i, f, n, bad = 0, fired = 0, valid = 0;
  static char text[RULES][2048];
  rc_trigger_t* t[RULES];
  uint8_t* q;
  uint32_t need, alone = 0;
  unsigned long r_alone, r_shared;
  (void)temp_now; (void)temp_peak;
  srand(seed);
  file = (uint8_t*)calloc(1, 1 << 20);
  memcpy(file, "RAS1", 4);
  *(uint32_t*)(file + 4) = RULES;
  q = file + OFFACH_HEADER;
  for (i = 0; i < RULES; i++) {
    int ml, size;
    if (i && rand() % 4 == 0) { strcpy(text[i], text[rand() % i]); strcat(text[i], "_0xH0<250"); } else make_rule(text[i]);
    ml = (int)strlen(text[i]) + 1;
    *(uint32_t*)q = i; q[10] = 2; q[12] = 2; q[14] = (uint8_t)ml; q[15] = (uint8_t)(ml >> 8);
    memcpy(q + 16, "T\0D\0", 4); memcpy(q + 20, text[i], ml); q += 20 + ml;
    size = rc_trigger_size(text[i]);
    t[i] = size > 0 ? rc_parse_trigger(malloc(size), text[i], NULL, 0) : 0;
    if (t[i]) { valid++; alone += size; }
    fired_at[i] = want_at[i] = -1;
  }
  file_len = (uint32_t)(q - file);
  *(uint32_t*)(file + 8) = file_len - OFFACH_HEADER;
  n = offach_load(rd, 0, 0, 0, &need);
  if (n != valid) { printf("seed %d: loaded %d of %d\n", seed, n, valid); return 1; }
  r_alone = r_shared = 0;
  for (f = 0; f < 1500; f++) {
    frame_no = f;
    for (i = 0; i < 3; i++) mem[rand() % (rand() % 2 ? 64 : 4096)] = (uint8_t)rand();
    reads = 0;
    for (i = 0; i < RULES; i++)
      if (t[i] && want_at[i] < 0 && rc_evaluate_trigger(t[i], peek, NULL, NULL) == RC_TRIGGER_STATE_TRIGGERED) want_at[i] = f;
    if (f == 0) r_alone = reads;
    reads = 0;
    offach_frame(on);
    if (f == 0) r_shared = reads;
  }
  for (i = 0; i < RULES; i++) {
    if (want_at[i] >= 0) fired++;
    if (fired_at[i] != want_at[i]) { bad++; printf("seed %d rule %d: frame %d, must be %d: %s\n", seed, i, fired_at[i], want_at[i], text[i]); }
  }
  if (seed <= 2 || bad)
    printf("seed %d: %d rules, %d fired, %d differ; memory %u -> %u bytes, reads per frame %lu -> %lu\n",
           seed, valid, fired, bad, (unsigned)alone, (unsigned)need, r_alone, r_shared);
  offach_unload();
  return bad != 0;
}
