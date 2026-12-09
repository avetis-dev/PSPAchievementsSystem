/*
 * PC test: our PSP hash code must give the same results as real rcheevos.
 *  1) official rcheevos test vectors (test_rc_hash_disc.c)
 *  2) random ISOs hashed by rcheevos itself vs. our code on the extracted files
 *  3) PARAM.SFO reader
 */
#include "../src/ra_hash.h"
#include "rc_hash.h"
#include "rc_consoles.h"
#include "hash_data.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

static void check_str(const char* what, const char* got, const char* want)
{
  if (strcmp(got, want) == 0) {
    printf("  OK    %s = %s\n", what, got);
  } else {
    printf("  FAIL  %s\n        got  %s\n        want %s\n", what, got, want);
    failures++;
  }
}

static void write_file(const char* path, const uint8_t* data, size_t size)
{
  FILE* f = fopen(path, "wb");
  fwrite(data, 1, size, f);
  fclose(f);
}

static void random_fill(uint8_t* p, size_t n, unsigned seed)
{
  size_t i;
  srand(seed);
  for (i = 0; i < n; i++) p[i] = (uint8_t)rand();
}

static void test_official_vectors(void)
{
  char hash[33];
  uint8_t* sfo = generate_generic_file(690);
  uint8_t* eboot = generate_generic_file(273470);
  uint8_t* pbp = generate_generic_file(3532124);

  printf("[1] official rcheevos test vectors\n");
  write_file("/tmp/ra_t_PARAM.SFO", sfo, 690);
  write_file("/tmp/ra_t_EBOOT.BIN", eboot, 273470);
  write_file("/tmp/ra_t_EBOOT.PBP", pbp, 3532124);

  ra_hash_disc("/tmp/ra_t_PARAM.SFO", "/tmp/ra_t_EBOOT.BIN", hash);
  check_str("disc (test_hash_psp)", hash, "27ec2f9b7238b2ef29af31ddd254f201");

  ra_hash_pbp("/tmp/ra_t_EBOOT.PBP", hash);
  check_str("pbp  (test_hash_psp_homebrew)", hash, "fcde8760893b09e508e5f4fe642eb132");

  free(sfo); free(eboot); free(pbp);
}

static void test_random_iso(unsigned seed, size_t sfo_size, size_t eboot_size)
{
  char ours[33], theirs[33], label[96];
  size_t image_size;
  uint32_t sectors = (uint32_t)((sfo_size + eboot_size) / 2048 + 64);
  uint8_t* sfo = malloc(sfo_size);
  uint8_t* eboot = malloc(eboot_size);
  uint8_t* image = generate_iso9660_bin(sectors, "TEST", &image_size);

  random_fill(sfo, sfo_size, seed);
  random_fill(eboot, eboot_size, seed * 31 + 7);
  generate_iso9660_file(image, "PSP_GAME\\PARAM.SFO", sfo, sfo_size);
  generate_iso9660_file(image, "PSP_GAME\\SYSDIR\\EBOOT.BIN", eboot, eboot_size);

  /* rcheevos' test ISO generator only writes 3 bytes of the file size (max 16 MB).
   * Write the 4th byte ourselves so files > 16 MB are described correctly. */
  {
    size_t i;
    for (i = 33; i + 9 < image_size; i++) {
      if (image[i - 1] >= 9 && memcmp(&image[i], "EBOOT.BIN", 9) == 0) {
        image[i - 33 + 13] = (uint8_t)((eboot_size >> 24) & 0xFF);
        break;
      }
    }
  }

  write_file("/tmp/ra_t_game.iso", image, image_size);
  write_file("/tmp/ra_t_PARAM.SFO", sfo, sfo_size);
  write_file("/tmp/ra_t_EBOOT.BIN", eboot, eboot_size);

  memset(theirs, 0, sizeof(theirs));
  rc_hash_generate_from_file(theirs, RC_CONSOLE_PSP, "/tmp/ra_t_game.iso");
  ra_hash_disc("/tmp/ra_t_PARAM.SFO", "/tmp/ra_t_EBOOT.BIN", ours);

  snprintf(label, sizeof(label), "ISO seed=%u sfo=%zu eboot=%zu", seed, sfo_size, eboot_size);
  check_str(label, ours, theirs);

  free(sfo); free(eboot); free(image);
}

static void put16(uint8_t* p, unsigned v) { p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF; }
static void put32(uint8_t* p, unsigned v) { put16(p, v & 0xFFFF); put16(p + 2, v >> 16); }

static void test_sfo(void)
{
  /* a minimal PARAM.SFO with 3 entries */
  uint8_t sfo[256] = { 0 };
  uint8_t pbp[40 + 256] = { 0 };
  const char* keys = "DISC_ID\0DISC_VERSION\0TITLE\0";
  unsigned keys_len = 27, key_table = 20 + 3 * 16, data_table = key_table + 28;
  char out[64];

  printf("[3] PARAM.SFO reader\n");
  put32(sfo, 0x46535000); put32(sfo + 4, 0x101);
  put32(sfo + 8, key_table); put32(sfo + 12, data_table); put32(sfo + 16, 3);
  memcpy(sfo + key_table, keys, keys_len);
  /* entry: key_off, fmt, len, max_len, data_off */
  put16(sfo + 20, 0);  put16(sfo + 22, 0x0204); put32(sfo + 24, 10); put32(sfo + 28, 16); put32(sfo + 32, 0);
  put16(sfo + 36, 8);  put16(sfo + 38, 0x0204); put32(sfo + 40, 5);  put32(sfo + 44, 8);  put32(sfo + 48, 16);
  put16(sfo + 52, 21); put16(sfo + 54, 0x0204); put32(sfo + 56, 16); put32(sfo + 60, 128); put32(sfo + 64, 24);
  memcpy(sfo + data_table, "UCES01264", 10);
  memcpy(sfo + data_table + 16, "1.00", 5);
  memcpy(sfo + data_table + 24, "LittleBigPlanet", 16);
  write_file("/tmp/ra_t_sfotest.SFO", sfo, sizeof(sfo));

  ra_sfo_read_string("/tmp/ra_t_sfotest.SFO", 0, "DISC_ID", out, sizeof(out));
  check_str("SFO DISC_ID", out, "UCES01264");
  ra_sfo_read_string("/tmp/ra_t_sfotest.SFO", 0, "TITLE", out, sizeof(out));
  check_str("SFO TITLE", out, "LittleBigPlanet");

  /* same SFO inside a PBP */
  put32(pbp, 0x50425000); put32(pbp + 4, 0x10000);
  put32(pbp + 8, 40); put32(pbp + 12, 40 + 256);
  memcpy(pbp + 40, sfo, 256);
  write_file("/tmp/ra_t_sfotest.PBP", pbp, sizeof(pbp));
  ra_sfo_read_string("/tmp/ra_t_sfotest.PBP", 1, "DISC_VERSION", out, sizeof(out));
  check_str("PBP DISC_VERSION", out, "1.00");
}

int main(void)
{
  test_official_vectors();
  printf("[2] random ISOs: rcheevos vs ours\n");
  test_random_iso(1, 690, 273470);
  test_random_iso(2, 1544, 4 * 1024 * 1024 + 123);
  test_random_iso(3, 2048, 16384);               /* exact buffer-size edge */
  test_random_iso(4, 800, 70 * 1024 * 1024 + 5); /* bigger than the 64 MB cap */
  test_sfo();
  printf(failures ? "\n%d FAILURE(S)\n" : "\nALL TESTS PASSED\n", failures);
  return failures ? 1 : 0;
}
