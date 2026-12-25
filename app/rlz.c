/* RLZ, the packing of the XMB's resource files: a range coder with bits of adaptive odds, over
 * literals and (length, distance) pairs. Our own unpacker, written after
 * learning the format from the packer in RCOMage by ZiNgA BuRgA. */
#include "rlz.h"

#include <string.h>

typedef struct { const uint8_t *p, *end; uint32_t range, code; } coder;

static void more(coder* c) {
  if (c->range >> 24) return;
  c->range <<= 8;
  c->code = c->code << 8 | (c->p < c->end ? *c->p++ : 0);
}

static int bit(coder* c, uint8_t* odds) {
  uint32_t part = (c->range >> 8) * *odds;
  int one = c->code < part;
  *odds -= *odds >> 3;
  if (one) { c->range = part; *odds += 31; }
  else { c->range -= part; c->code -= part; }
  more(c);
  return one;
}

/* the bits n..0 below a leading 1; the middle ones of long numbers are plain bits */
static uint32_t number(coder* c, uint8_t* o, int n) {
  uint32_t v = 1;
  if (n >= 3) {
    v = v << 1 | bit(c, o);
    if (--n >= 3) { v = v << 1 | bit(c, o); n--; }
    o++;
    if (n >= 3) {
      for (; n > 2; n--) {
        c->range >>= 1;
        int one = c->code < c->range;
        if (!one) c->code -= c->range;
        v = v << 1 | one;
      }
      more(c);
    }
  }
  for (; n >= 0; n--) v = v << 1 | bit(c, o++);
  return v;
}

int rlz_unpack(const uint8_t* in, int in_size, uint8_t* out, int out_size, uint8_t* work) {
  uint8_t *literal = work, *far = work + 2048, *near = far + 256, *dist = near + 64, *len_of = dist + 640, *len = len_of + 64;
  int pos = 0, run = 0, last = 0;
  if (in_size < 5) return -1;
  int mode = in[0] & 7;
  coder c = { in + 5, in + in_size, 0xFFFFFFFF, (uint32_t)in[1] << 24 | in[2] << 16 | in[3] << 8 | in[4] };
  memset(work, (4 - (in[0] >> 3 & 3)) << 5, RLZ_WORK);
  for (;;) {
    int k = 0;
    while (k < 8 && bit(&c, &len_of[k * 8 + run])) k++;
    if (!k) {
      uint8_t* o = literal + ((((pos & 7) << 8 | last) >> mode) & 7) * 255 - 1;
      uint32_t v = 1;
      while (v < 256) v = v << 1 | bit(&c, o + v);
      if (pos >= out_size) return -1;
      out[pos++] = last = v & 255;
      if (run) run--;
      continue;
    }
    uint32_t n = 1;
    int group = k - 1;
    if (k > 1) n = number(&c, len + (run + (k - 2) * 8) * 4 + ((pos << (k - 2)) & 3), k - 2);
    if (n == 255) return pos;
    n++;
    int steps = n < 4 ? 3 : 5;
    uint8_t* o = n < 4 ? near : far;
    uint32_t v = 1;
    while (steps--) v = v << 1 | bit(&c, &o[v * 8 + group]);
    int top = n < 4 ? (int)v - 8 : (int)v - 32 - 12;
    if (top < 0 || top > 18) return -1;
    uint32_t d = top ? number(&c, dist + (top - 1) * 32, top - 1) : 1;
    if (d > (uint32_t)pos || pos + (int)n > out_size) return -1;
    for (uint32_t i = 0; i < n; i++, pos++) out[pos] = out[pos - d];
    last = out[pos - 1];
    run = 7 - (pos & 1);
  }
}
