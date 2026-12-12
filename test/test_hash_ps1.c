/*
 * PC test: the PS1 hash of a disc packed as a PSP EBOOT.PBP must equal what
 * rcheevos computes for the same disc as a .bin/.cue.
 *
 * Disc images come from rcheevos' own test helpers (generate_psx_bin ...);
 * the PBP packing follows the PSISOIMG0000 layout: block index at 0x4000,
 * blocks of 16 raw sectors from 0x100000, raw deflate or stored.
 */
#include "../src/ra_hash_ps1.h"
#include "../src/ra_hash.h"
#include "rc_hash.h"
#include "rc_consoles.h"
#include "hash_data.h"

#include <zlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

static int pc_inflate(uint8_t* dst, uint32_t dst_size, const uint8_t* src, uint32_t src_size)
{
  z_stream z;
  int rc, out;
  memset(&z, 0, sizeof(z));
  if (inflateInit2(&z, -15) != Z_OK)
    return -1;
  z.next_in = (Bytef*)src;
  z.avail_in = src_size;
  z.next_out = dst;
  z.avail_out = dst_size;
  rc = inflate(&z, Z_FINISH);
  out = (int)(dst_size - z.avail_out);
  inflateEnd(&z);
  return (rc == Z_STREAM_END || rc == Z_OK || rc == Z_BUF_ERROR) ? out : -1;
}

static void wr32(uint8_t* p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

/* 2048-byte sectors -> raw 2352 sectors with the data at `header` (16 or 24) */
static uint8_t* to_raw(const uint8_t* iso, size_t iso_size, uint32_t header, size_t* raw_size)
{
  size_t n = (iso_size + 2047) / 2048, i;
  uint8_t* raw = calloc(n, 2352);
  static const uint8_t sync[12] = { 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0 };
  for (i = 0; i < n; i++) {
    uint8_t* s = raw + i * 2352;
    uint32_t a = (uint32_t)i + 150;   /* address as minutes:seconds:frames, BCD */
    uint32_t m = a / 4500, sec = (a / 75) % 60, fr = a % 75;
    memcpy(s, sync, 12);
    s[12] = (uint8_t)(((m / 10) << 4) | (m % 10));
    s[13] = (uint8_t)(((sec / 10) << 4) | (sec % 10));
    s[14] = (uint8_t)(((fr / 10) << 4) | (fr % 10));
    s[15] = header == 24 ? 2 : 1;
    memcpy(s + header, iso + i * 2048, 2048);
  }
  *raw_size = n * 2352;
  return raw;
}

/* raw 2352 image -> EBOOT.PBP; every `store_every`-th block is stored, not deflated */
static void write_pbp(const char* path, const uint8_t* raw, size_t raw_size, int multi, int store_every)
{
  const uint32_t B = RA_PS1_BLOCK_BYTES;
  uint32_t nblocks = (uint32_t)((raw_size + B - 1) / B), i;
  uint32_t psar = 0x2000, disc = multi ? psar + 0x8000 : psar;
  uint8_t* blk = calloc(1, B);
  uint8_t* comp = malloc(B + 1024);
  uint8_t hdr[0x28] = { 0, 'P', 'B', 'P', 0, 0, 1, 0 };
  uint32_t data_off = 0;
  FILE* f = fopen(path, "wb");

  for (i = 0; i < 8; i++)
    wr32(hdr + 8 + i * 4, 0x28);
  wr32(hdr + 0x24, psar);
  fwrite(hdr, 1, sizeof(hdr), f);

  if (multi) {
    uint8_t t[0x210];
    memset(t, 0, sizeof(t));
    memcpy(t, "PSTITLEIMG0000", 14);
    wr32(t + 0x200, disc - psar);
    fseek(f, psar, SEEK_SET);
    fwrite(t, 1, sizeof(t), f);
  }
  fseek(f, disc, SEEK_SET);
  fwrite("PSISOIMG0000", 1, 12, f);
  fseek(f, disc + 0x400, SEEK_SET);
  fwrite("_SLUS_00745", 1, 11, f);

  for (i = 0; i < nblocks; i++) {
    size_t take = raw_size - (size_t)i * B;
    uint8_t e[32];
    uLongf clen = B + 1024;
    const uint8_t* out;
    uint32_t len;
    z_stream z;

    memset(blk, 0, B);
    memcpy(blk, raw + (size_t)i * B, take > B ? B : take);

    memset(&z, 0, sizeof(z));
    deflateInit2(&z, 9, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY);
    z.next_in = blk; z.avail_in = B; z.next_out = comp; z.avail_out = (uInt)clen;
    deflate(&z, Z_FINISH);
    clen = z.total_out;
    deflateEnd(&z);

    if ((store_every && i % store_every == 0) || clen >= B) {
      out = blk; len = B;
    } else {
      out = comp; len = (uint32_t)clen;
    }
    memset(e, 0, sizeof(e));
    wr32(e, data_off);
    e[4] = len & 0xFF; e[5] = len >> 8; e[6] = 1;
    fseek(f, disc + 0x4000 + i * 32, SEEK_SET);
    fwrite(e, 1, 32, f);
    fseek(f, disc + 0x100000 + data_off, SEEK_SET);
    fwrite(out, 1, len, f);
    data_off += len;
  }
  fclose(f);
  free(blk);
  free(comp);
}

static void write_file(const char* path, const void* data, size_t n)
{
  FILE* f = fopen(path, "wb");
  fwrite(data, 1, n, f);
  fclose(f);
}

static void on_error(const char* m) { printf("        rcheevos: %s\n", m); }
static void on_log(const char* m) { printf("        log: %s\n", m); }

static uint8_t s_work[RA_PS1_WORK_BYTES] __attribute__((aligned(64)));

static void check(const char* name, uint8_t* iso, size_t iso_size, uint32_t header, int multi,
                  int store_every, const char* known)
{
  size_t raw_size;
  uint8_t* raw = to_raw(iso, iso_size, header, &raw_size);
  char want[33] = "", got[33] = "";
  ra_ps1_info info;
  int rc;

  write_file("/tmp/ps1test.bin", raw, raw_size);
  {
    static const char cue[] = "FILE \"ps1test.bin\" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n";
    write_file("/tmp/ps1test.cue", cue, sizeof(cue) - 1);
  }
  if (!rc_hash_generate_from_file(want, RC_CONSOLE_PLAYSTATION, "/tmp/ps1test.bin"))
    strcpy(want, "(rcheevos failed)");

  write_pbp("/tmp/ps1test.pbp", raw, raw_size, multi, store_every);
  rc = ra_hash_ps1_pbp("/tmp/ps1test.pbp", pc_inflate, s_work, got, &info);

  if (rc == 0 && strcmp(got, want) == 0 && (!known || strcmp(got, known) == 0)) {
    printf("  OK    %-34s %s  (%s, %u bytes, id %s)\n", name, got, info.exe_name, info.exe_bytes, info.disc_id);
  } else {
    printf("  FAIL  %-34s rc %d step %d\n        got  %s\n        want %s%s%s\n", name, rc, info.step, got, want,
           known ? "\n        known " : "", known ? known : "");
    failures++;
  }
  free(raw);
}

int main(void)
{
  size_t sz;
  uint8_t* img;
  uint8_t* exe;
  uint32_t bin;

  rc_hash_init_default_cdreader();
  rc_hash_init_error_message_callback(on_error);
  if (getenv("PS1LOG")) ra_hash_ps1_set_log(on_log);

  printf("PS1 EBOOT.PBP hash vs rcheevos:\n");

  img = generate_psx_bin("SLUS_007.45", 0x07D800, &sz);
  check("BOOT=cdrom:\\SLUS_007.45;1", img, sz, 16, 0, 0, "db433fb038cde4fb15c144e8c7dea6e3");
  check("same, Mode 2 sectors (data at 24)", img, sz, 24, 0, 0, NULL);
  check("same, some blocks stored", img, sz, 24, 0, 3, NULL);
  check("same, PSTITLEIMG (two discs)", img, sz, 24, 1, 0, NULL);
  free(img);

  bin = 0x12000;
  img = generate_iso9660_bin((bin + 2047) / 2048 + 20, "HOMEBREW", &sz);
  exe = generate_iso9660_file(img, "PSX.EXE", NULL, bin);
  memcpy(exe, "PS-X EXE", 8);
  bin -= 2048;
  exe[28] = bin; exe[29] = bin >> 8; exe[30] = bin >> 16; exe[31] = bin >> 24;
  check("no SYSTEM.CNF, PSX.EXE", img, sz, 24, 0, 0, "e494c79a7315be0dc3e8571c45df162c");
  free(img);

  img = generate_psx_bin("bin\\SCES_012.37", 0x07D800, &sz);
  check("executable in a subfolder", img, sz, 24, 0, 0, NULL);
  free(img);

  img = generate_psx_bin("\\SLUS_007.45", 0x07D800, &sz);
  check("extra slash", img, sz, 24, 0, 0, NULL);
  free(img);

  {
    /* a big executable full of varied data, across many blocks */
    uint32_t big = 0x1A0000, i;
    img = generate_psx_bin("SCUS_942.28", big, &sz);
    exe = NULL;
    for (i = 0; i + 8 < sz; i += 2048)
      if (memcmp(img + i, "PS-X EXE", 8) == 0) { exe = img + i; break; }
    if (exe) {
      srand(7);
      for (i = 2048; i < big; i++)
        exe[i] = (uint8_t)rand();
    }
    check("big executable, random contents", img, sz, 24, 0, 5, NULL);
    free(img);
  }

  printf(failures ? "PS1 HASH TESTS FAILED\n" : "PS1 hash: all tests passed\n");
  return failures ? 1 : 0;
}
