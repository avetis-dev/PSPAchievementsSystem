/*
 * PC test of src/offline_ach.c: loads a .set file made by the bridge
 * (ra_bridge.build_set_file) and plays a scripted memory over a few frames.
 *   test_offline_ach <file.set>
 * Expected unlocks are printed; the Python side checks them.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "offline_ach.h"
#include "mem_load.h"

#define MEM_BASE 0x00800000u
#define MEM_SIZE 0x00800000u
static uint8_t* s_mem;
static int s_frame;

static uint32_t s_limit = 0xFFFFFFFFu;   /* a PSP with little memory */
void* offach_alloc(uint32_t size) { return size > s_limit ? 0 : malloc(size); }
void offach_free(void* p) { free(p); }
static uint32_t s_temp_max;
void* offach_alloc_temp(uint32_t size) { if (size > s_temp_max) s_temp_max = size; return malloc(size); }
void offach_free_temp(void* p) { free(p); }
static int read_file(void* ud, uint32_t pos, void* dst, uint32_t n)
{
  if (fseek((FILE*)ud, (long)pos, SEEK_SET)) return -1;
  return (int)fread(dst, 1, n, (FILE*)ud);
}

/* the same rule as the plugin: an address with bit 27 is a PSP address */
uint32_t agent_mem_peek(uint32_t a, uint32_t n)
{
  if (a & 0x08000000u)
    a = (a & 0x3FFFFFFFu) - 0x08000000u;
  if (a < MEM_BASE || a + n > MEM_BASE + MEM_SIZE)
    return 0;
  return mem_load(s_mem + (a - MEM_BASE), n);
}

static void on_unlock(const offach_info* i)
{
  printf("UNLOCK frame=%d id=%u points=%u badge=%d title=%s\n", s_frame, (unsigned)i->id,
         (unsigned)i->points, i->badge_index, i->title);
}

int main(int argc, char** argv)
{
  FILE* f;
  uint32_t need;
  uint32_t skip[1] = { 1003 };
  int n;

  if (argc < 2) return 2;
  f = fopen(argv[1], "rb");
  if (!f) return 2;
  s_mem = (uint8_t*)calloc(1, MEM_SIZE);
  s_limit = 100;
  n = offach_load(read_file, f, skip, 1, &need);
  if (n != OFFACH_ERR_MEMORY || need <= 100 || offach_active()) return 3;
  s_limit = need;                        /* exactly what it asked for is enough */
  n = offach_load(read_file, f, skip, 1, &need);
  printf("NEED %u TEMP %u\n", (unsigned)need, (unsigned)s_temp_max);
  printf("LOADED %d badges_at=%u\n", n, (unsigned)offach_badges_offset());

  /* a pointer at RA 0x900000 to PSP 0x08A00000 (= RA 0xA00000), like PSP games */
  s_mem[0x100000] = 0x00; s_mem[0x100001] = 0x00; s_mem[0x100002] = 0xA0; s_mem[0x100003] = 0x08;
  for (s_frame = 0; s_frame < 12; s_frame++) {
    s_mem[0x000010] = (uint8_t)s_frame;           /* RA 0x800010 counts frames */
    if (s_frame == 8) s_mem[0x200004] = 7;        /* RA 0xA00004 (through the pointer) */
    offach_frame(on_unlock);
  }
  printf("ACTIVE %d\n", offach_active());
  offach_unload();
  return 0;
}
