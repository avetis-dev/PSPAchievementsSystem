/*
 * record.c - see record.h
 */
#include "record.h"

#include <string.h>

static uint8_t* s_prev;          /* last values written to the file */
static uint8_t* s_buf[2];
static uint32_t s_len[2];
static volatile int s_busy[2];   /* buffer handed to the platform, not written yet */
static int s_cur;                /* buffer being filled */
static uint32_t s_snap, s_since_key, s_last_flush, s_pending_vdelta;
static uint32_t s_frames, s_dropped, s_out;
static int s_active, s_have_prev;

static void put16(uint8_t* p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t* p, uint32_t v) { put16(p, v & 0xFFFF); put16(p + 2, v >> 16); }

int rec_active(void) { return s_active; }
uint32_t rec_frames(void) { return s_frames; }
uint32_t rec_dropped(void) { return s_dropped; }
uint32_t rec_bytes_out(void) { return s_out; }

void rec_buffer_done(int which)
{
  s_len[which] = 0;
  s_busy[which] = 0;
}

int rec_idle(void)
{
  return !s_busy[0] && !s_busy[1];
}

/* Hands the filling buffer over and switches to the other one.
 * Returns 0 if the other one is still being written. */
static int handoff(uint32_t now_us)
{
  int other = s_cur ^ 1;
  s_last_flush = now_us;
  if (s_len[s_cur] == 0)
    return 1;
  if (s_busy[other])
    return 0;
  s_busy[s_cur] = 1;
  s_out += s_len[s_cur];
  rec_write(s_cur, s_buf[s_cur], s_len[s_cur]);
  s_cur = other;
  return 1;
}

const char* rec_start(const char* hash, const char* serial, const rec_time* t,
                      uint32_t snap_bytes, uint32_t count, uint32_t bytes, uint32_t nodes,
                      const uint8_t* blob, uint32_t blob_len, uint32_t now_us)
{
  uint8_t* h;

  if (s_active)
    return "already recording";
  if (snap_bytes == 0 || snap_bytes + 8 > REC_BUF_BYTES || REC_HEADER_BYTES + blob_len > REC_BUF_BYTES)
    return "snapshot too big for offline recording";

  s_prev = (uint8_t*)rec_alloc(snap_bytes);
  s_buf[0] = (uint8_t*)rec_alloc(REC_BUF_BYTES);
  s_buf[1] = (uint8_t*)rec_alloc(REC_BUF_BYTES);
  if (!s_prev || !s_buf[0] || !s_buf[1]) {
    rec_release();
    return "no memory for recording";
  }

  s_snap = snap_bytes;
  s_cur = 0;
  s_len[0] = s_len[1] = 0;
  s_busy[0] = s_busy[1] = 0;
  s_since_key = 0;
  s_have_prev = 0;
  s_pending_vdelta = 0;
  s_frames = s_dropped = s_out = 0;
  s_last_flush = now_us;

  /* header + list go first into the buffer */
  h = s_buf[0];
  memset(h, 0, REC_HEADER_BYTES);
  put32(h, REC_MAGIC);
  put32(h + 4, REC_VERSION);
  strncpy((char*)h + 8, hash, 35);
  strncpy((char*)h + 44, serial, 15);
  put32(h + 60, snap_bytes);
  put32(h + 64, count);
  put32(h + 68, bytes);
  put32(h + 72, nodes);
  if (t) {
    put16(h + 76, t->year);
    h[78] = t->month; h[79] = t->day; h[80] = t->hour; h[81] = t->minute; h[82] = t->second;
  }
  memcpy(h + REC_HEADER_BYTES, blob, blob_len);
  s_len[0] = REC_HEADER_BYTES + blob_len;

  s_active = 1;
  return 0;
}

void rec_frame(const uint8_t* values, uint32_t vdelta, uint32_t now_us)
{
  uint32_t i, n = 0, need;
  int key;
  uint8_t* p;

  if (!s_active)
    return;

  vdelta += s_pending_vdelta;
  if (vdelta > 0xFFFF)
    vdelta = 0xFFFF;

  if (s_have_prev)
    for (i = 0; i < s_snap; i++)
      n += values[i] != s_prev[i];

  key = !s_have_prev || s_since_key >= REC_KEY_EVERY || n * 3 > s_snap;
  need = key ? 3 + s_snap : 5 + n * 3;

  if (s_len[s_cur] + need > REC_BUF_BYTES && !handoff(now_us)) {
    /* both buffers full: skip this frame; prev stays the last written state */
    s_dropped++;
    s_pending_vdelta = vdelta;
    return;
  }
  s_pending_vdelta = 0;

  p = s_buf[s_cur] + s_len[s_cur];
  if (key) {
    p[0] = 0x01;
    put16(p + 1, vdelta);
    memcpy(p + 3, values, s_snap);
    s_since_key = 0;
  } else {
    uint8_t* q = p + 5;
    p[0] = 0x02;
    put16(p + 1, vdelta);
    put16(p + 3, n);
    for (i = 0; i < s_snap; i++) {
      if (values[i] != s_prev[i]) {
        put16(q, i);
        q[2] = values[i];
        q += 3;
      }
    }
    s_since_key++;
  }
  s_len[s_cur] += need;
  memcpy(s_prev, values, s_snap);
  s_have_prev = 1;
  s_frames++;
}

void rec_tick(uint32_t now_us)
{
  if (s_active && now_us - s_last_flush >= REC_FLUSH_US)
    handoff(now_us);
}

void rec_stop(void)
{
  s_active = 0; /* no more frames; then call rec_finish_step() until it returns 1 */
}

int rec_finish_step(void)
{
  if (s_buf[s_cur] && s_len[s_cur] != 0 && !s_busy[s_cur] && !s_busy[s_cur ^ 1]) {
    int which = s_cur;
    s_busy[which] = 1;
    s_out += s_len[which];
    s_cur ^= 1;
    rec_write(which, s_buf[which], s_len[which]);
  }
  return s_len[0] == 0 && s_len[1] == 0 && rec_idle();
}

void rec_release(void)
{
  if (s_prev) rec_free(s_prev);
  if (s_buf[0]) rec_free(s_buf[0]);
  if (s_buf[1]) rec_free(s_buf[1]);
  s_prev = s_buf[0] = s_buf[1] = 0;
  s_active = 0;
}
