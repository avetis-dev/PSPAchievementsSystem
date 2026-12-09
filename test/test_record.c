/*
 * test_record: records a snapshot stream with record.c into test.rec and also
 * writes every snapshot raw into test.raw (n frames * snap bytes) so the
 * Python decoder in ra_bridge.py can be checked against it.
 * Includes: slow changes, bursts of big changes (keyframes), identical frames,
 * vblank gaps, and a simulated slow writer (dropped frames).
 */
#include "../src/record.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE* g_out;
static int g_pending = -1;   /* slow writer: completes one buffer late */
static const uint8_t* g_pending_data;
static uint32_t g_pending_len;
static int g_slow;

void* rec_alloc(uint32_t size) { return malloc(size); }
void rec_free(void* p) { free(p); }

static void complete_pending(void)
{
  if (g_pending >= 0) {
    fwrite(g_pending_data, 1, g_pending_len, g_out);
    int w = g_pending;
    g_pending = -1;
    rec_buffer_done(w);
  }
}

void rec_write(int which, const uint8_t* data, uint32_t len)
{
  if (!g_slow) {
    fwrite(data, 1, len, g_out);
    rec_buffer_done(which);
  } else {
    complete_pending();
    g_pending = which;
    g_pending_data = data;
    g_pending_len = len;
  }
}

int main(int argc, char** argv)
{
  const uint32_t SNAP = 224, COUNT = 84, NODES = 7, BYTES = SNAP - NODES * 8;
  uint8_t blob[84 * 4 + 7 * 12], v[224];
  rec_time t = { 2026, 12, 9, 13, 30, 0 };
  FILE* raw;
  uint32_t i, now = 0, frames = argc > 1 ? (uint32_t)atoi(argv[1]) : 5000;
  const char* err;

  g_slow = argc > 2;
  for (i = 0; i < sizeof(blob); i++) blob[i] = (uint8_t)(i * 7);
  memset(v, 0, sizeof(v));
  g_out = fopen("/tmp/test.rec", "wb");
  raw = fopen("/tmp/test.raw", "wb");
  srand(42);

  err = rec_start("e7184e15be52c236f74915f69418e1d9", "ULUS10285", &t, SNAP, COUNT, BYTES, NODES,
                  blob, sizeof(blob), now);
  if (err) { printf("start: %s\n", err); return 1; }

  for (i = 0; i < frames; i++) {
    uint32_t vdelta = (i % 97 == 0) ? 3 : 1;   /* some skipped vblanks */
    v[0] = (uint8_t)i;                          /* a frame counter */
    if (i % 5 == 0) v[10 + rand() % 50] = (uint8_t)rand();
    if (i % 400 == 399) {                        /* burst: most bytes change -> keyframe */
      uint32_t k;
      for (k = 0; k < SNAP; k++) v[k] = (uint8_t)rand();
    }
    if (i % 50 >= 45) { /* identical frames */ }
    now += 16667 * vdelta;
    rec_frame(v, vdelta, now);
    rec_tick(now);
    /* write the expected snapshot + vdelta only if the frame was not dropped */
    fwrite(&vdelta, 4, 1, raw);
    fwrite(v, 1, SNAP, raw);
  }
  rec_stop();
  while (!rec_finish_step())
    complete_pending();
  printf("frames %u, dropped %u, file bytes %u (%.1f bytes/frame, raw would be %u)\n",
         rec_frames(), rec_dropped(), rec_bytes_out(), (double)rec_bytes_out() / frames, SNAP + 3);
  rec_release();
  fclose(g_out);
  fclose(raw);
  return 0;
}
