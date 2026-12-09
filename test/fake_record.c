/*
 * fake_record: makes an offline recording the way the PSP does (real agent.c +
 * record.c over fake memory), with the same watch list as fake_client.c:
 *   0x00800000 u8 frame counter, 0x00800010 u32 0x11223344,
 *   0x00900000 u32 pointer -> node (ptr - 0x08000000 + 4) u32 0xDEADBEEF
 * usage: fake_record <out.rec> <frames>
 */
#include "../src/agent.h"
#include "../src/record.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MEM_LIMIT 0x04000000u
static uint8_t* g_mem;
static FILE* g_out;

int agent_mem_read(uint32_t ra, uint8_t* dst, uint32_t n)
{
  if (n == 0 || ra < 0x00800000u || ra >= MEM_LIMIT || n > MEM_LIMIT - ra)
    return 0;
  memcpy(dst, g_mem + ra, n);
  return 1;
}
int agent_send(const char tag[4], const void* p, uint32_t len) { (void)tag; (void)p; return (int)len; }
void agent_on_unlock(uint32_t id, uint32_t points, const char* t, const char* d) { (void)id; (void)points; (void)t; (void)d; }
void* rec_alloc(uint32_t size) { return malloc(size); }
void rec_free(void* p) { free(p); }
void rec_write(int which, const uint8_t* data, uint32_t len) { fwrite(data, 1, len, g_out); rec_buffer_done(which); }

static void put32(uint32_t ra, uint32_t v) { memcpy(g_mem + ra, &v, 4); }

int main(int argc, char** argv)
{
  /* the same list fake_client.c serves: 3 entries + 1 node */
  uint32_t blob[3 + 3] = {
    (1u << 28) | 0x00800000u, (4u << 28) | 0x00800010u, (4u << 28) | 0x00900000u,
    /* node: parent entry 2, 32-bit read; RA_NODE_PACK(2,0,4,0,0) = 2 | (4 << 13) */
    2u | (4u << 13), 0xF8000004u, 1u,
  };
  rec_time t = { 2026, 12, 9, 8, 15, 0 };
  uint32_t i, frames = argc > 2 ? (uint32_t)atoi(argv[2]) : 3000, now = 0;
  const char* err;

  g_mem = calloc(1, MEM_LIMIT);
  put32(0x00800010, 0x11223344);
  put32(0x00900000, 0x08A00010);
  put32(0x00A00014, 0xDEADBEEF);
  g_out = fopen(argv[1], "wb");

  agent_reset();
  err = agent_load_list((const uint8_t*)blob, 3, 9, 1);
  if (err) { printf("load: %s\n", err); return 1; }
  err = rec_start("a8703172016952d001c5a4ef61a14625", "UCUS98744", &t, agent_snap_bytes(), 3, 9, 1,
                  (const uint8_t*)blob, sizeof(blob), now);
  if (err) { printf("start: %s\n", err); return 1; }
  for (i = 1; i <= frames; i++) {
    g_mem[0x00800000] = (uint8_t)i;
    agent_capture(i, 0, 0);
    now += 16667;
    rec_frame(agent_captured_values(), 1, now);
    rec_tick(now);
  }
  rec_stop();
  while (!rec_finish_step())
    ;
  printf("[fake record] %u frames -> %u bytes\n", rec_frames(), rec_bytes_out());
  rec_release();
  fclose(g_out);
  return 0;
}
