/* The XMB's icon file is an RCO: a header, a table of contents (packed with RLZ), and the pictures,
 * each a packed GIM. The copy has the table unpacked and three more pictures at its end. */
#include "icon.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "rlz.h"

extern const uint8_t icon_picture[47 * 47], icon_shadow[26 * 26], icon_glow[72 * 72];

static const struct { const char* name; int size, light; const uint8_t* px; } pictures[3] = {
  { "FW", 47, 0, icon_picture }, { "GA", 26, 1, icon_shadow }, { "GE", 72, 0, icon_glow },
};

#ifdef APP_TEST
#define fopen_theirs(n) fopen("ms0:/icon.rco", "rb")
#else
#define fopen_theirs(n) fopen(n, "rb")
#endif

#define HEAD 0xA4
#define TAIL 16      /* "PSPXCUP1", size and sum of the original */

static uint32_t g32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t g16(const uint8_t* p) { return p[0] | p[1] << 8; }
static void p32(uint8_t* p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

static voidpf z_alloc(voidpf o, uInt n, uInt s) { return malloc(n * s); }
static void z_free(voidpf o, voidpf p) { free(p); }

/* Paints the cup into an unpacked GIM: 8 bits a pixel with 256 colours, in blocks of 16 x 8. */
static int paint(uint8_t* b, uint32_t n, int i) {
  int done = 0, size = pictures[i].size, wide = (size + 15) & ~15;
  if (n < 32 || memcmp(b, "MIG.00.1PSP", 11)) return 0;
  for (uint32_t o = 16; o + 16 <= n;) {
    uint32_t id = g16(b + o), len = g32(b + o + 4), next = g32(b + o + 8), at = o + g32(b + o + 12);
    if (id == 4 || id == 5) {
      if (at + 64 > n) return 0;
      uint8_t* px = b + at + g32(b + at + 28);
      if (id == 4) {
        if (g16(b + at + 4) != 5 || g16(b + at + 6) != 1 || (int)g16(b + at + 8) != size || (int)g16(b + at + 10) != size) return 0;
        if (px + wide * ((size + 7) & ~7) > b + n) return 0;
        memset(px, 0, wide * ((size + 7) & ~7));
        for (int y = 0; y < size; y++)
          for (int x = 0; x < size; x++) px[y / 8 * wide * 8 + x / 16 * 128 + y % 8 * 16 + x % 16] = pictures[i].px[y * size + x];
      } else {
        if (g16(b + at + 4) != 3 || g16(b + at + 8) != 256 || px + 1024 > b + n) return 0;
        for (int c = 0; c < 256; c++) p32(px + c * 4, pictures[i].light ? c * 0x10101u | 0xFF000000 : 0xFFFFFF | (uint32_t)c << 24);
      }
      done |= id - 3;
    }
    if (id == 2 || id == 3) o += g32(b + o + 12);
    else if (next) o += next;
    else if (len) o += len;
    else break;
  }
  return done == 3;
}

int icon_build(const char* from, const char* to) {
  uint8_t tail[TAIL], *in = NULL, *toc = NULL, *work = NULL, *pic = NULL, *zip = NULL;
  int result = -1;
  FILE* f = fopen_theirs(from);
  if (!f) return -1;
  fseek(f, 0, SEEK_END);
  uint32_t n = ftell(f), sum = 1;
  fseek(f, 0, SEEK_SET);
  if (n < 1024 || n > 1024 * 1024 || !(in = malloc(n)) || fread(in, 1, n, f) != n) { fclose(f); free(in); return -2; }
  fclose(f);
  for (uint32_t i = 0; i < n; i++) sum = sum * 31 + in[i];

  if ((f = fopen(to, "rb"))) {
    int same = !fseek(f, -TAIL, SEEK_END) && fread(tail, 1, TAIL, f) == TAIL && !memcmp(tail, "PSPXCUP1", 8) && g32(tail + 8) == n && g32(tail + 12) == sum;
    fclose(f);
    if (same) { free(in); return 0; }
  }

  uint32_t packed = g32(in + HEAD), size = g32(in + HEAD + 4), lang = g32(in + HEAD + 8), data = g32(in + 0x80), data_n = g32(in + 0x84);
  int pack = in[12] >> 4;
  result = -3;
  if (memcmp(in, "\0PRF", 4) || g32(in + 4) != 0x100) goto out;
  if (pack == 2) {
    if (lang || size > 256 * 1024 || packed > n - HEAD - 12) goto out;
  } else if (pack == 0) size = data - HEAD;                     /* a theme may have it unpacked */
  else goto out;
  if (data > n || data_n > n - data || size < 0x100) goto out;

  /* the first part of the new file: header and table */
  result = -4;
  if (!(toc = malloc(HEAD + size)) || !(work = malloc(RLZ_WORK)) || !(pic = malloc(65536)) || !(zip = malloc(65536))) goto out;
  memcpy(toc, in, HEAD);
  if (pack == 0) memcpy(toc + HEAD, in + HEAD, size);
  else if (rlz_unpack(in + HEAD + 12, packed, toc + HEAD, size, work) != (int)size) goto out;
  uint32_t whole = HEAD + size, labels = g32(in + 0x40), labels_n = g32(in + 0x44), table = g32(in + 0x24);
  result = -5;
  if (labels > whole || labels_n > whole - labels || table > whole - 0x28) goto out;
  p32(toc + 12, g32(toc + 12) & ~0xF0u);
  p32(toc + 0x80, whole);

  if (!(f = fopen(to, "wb"))) goto out;
  int ok = fwrite(toc, 1, whole, f) == whole && fwrite(in + data, 1, data_n, f) == data_n;   /* the table once more at the end */
  uint32_t end = data_n;
  for (int i = 0; i < 3 && ok; i++) {
    uint32_t e = table + 0x28, found = 0;
    for (uint32_t left = g32(toc + table + 0x10); left && e + 0x38 <= whole; left--) {
      uint32_t l = g32(toc + e + 4), next = g32(toc + e + 0x14);
      if (l < labels_n - 2 && !strcmp((char*)toc + labels + l, pictures[i].name)) { found = e + 0x28; break; }
      if (!next) break;
      e += next;
    }
    ok = 0;
    result = -6 - i;
    if (!found || g16(toc + found) != 5) break;
    uint32_t p = g32(toc + found + 4), o = g32(toc + found + 8), u = g32(toc + found + 12);
    int how = g16(toc + found + 2);
    if (o > data_n || p > data_n - o || u > 65536) break;
    if (how == 2) { if (rlz_unpack(in + data + o, p, pic, u, work) != (int)u) break; }
    else if (how == 1) {
      z_stream z;
      memset(&z, 0, sizeof(z));
      z.zalloc = z_alloc; z.zfree = z_free;
      z.next_in = in + data + o; z.avail_in = p; z.next_out = pic; z.avail_out = u;
      if (inflateInit(&z) != Z_OK) break;
      inflate(&z, Z_FINISH);
      int whole_pic = z.total_out == u;
      inflateEnd(&z);
      if (!whole_pic) break;
    } else break;
    if (!paint(pic, u, i)) break;
    z_stream z;
    memset(&z, 0, sizeof(z));
    z.zalloc = z_alloc; z.zfree = z_free;
    z.next_in = pic; z.avail_in = u; z.next_out = zip; z.avail_out = 65536 - 4;
    if (deflateInit(&z, 9) != Z_OK) break;
    int done = deflate(&z, Z_FINISH) == Z_STREAM_END;
    uint32_t zn = z.total_out;
    deflateEnd(&z);
    if (!done) break;
    toc[found + 2] = 1;
    toc[found + 3] = 0;
    p32(toc + found + 4, zn);
    p32(toc + found + 8, end);
    while (zn & 3) zip[zn++] = 0;
    ok = fwrite(zip, 1, zn, f) == zn;
    end += zn;
  }
  p32(toc + 0x84, end);
  if (ok) {
    result = -10;
    memcpy(tail, "PSPXCUP1", 8);
    p32(tail + 8, n);
    p32(tail + 12, sum);
    ok = fwrite(tail, 1, TAIL, f) == TAIL && !fseek(f, 0, SEEK_SET) && fwrite(toc, 1, whole, f) == whole;
  }
  if (fclose(f)) ok = 0;
  if (ok) result = 1; else remove(to);
out:
  free(in); free(toc); free(work); free(pic); free(zip);
  return result;
}
