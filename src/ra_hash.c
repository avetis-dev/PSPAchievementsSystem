/*
 * ra_hash.c - RetroAchievements game hash for PSP (see ra_hash.h).
 */
#include "ra_hash.h"
#include "ra_io.h"
#include "md5.h"

#include <string.h>

/* rcheevos: #define MAX_BUFFER_SIZE 64 * 1024 * 1024 */
#define RA_MAX_HASH_BYTES (64u * 1024u * 1024u)

/* Static buffers: no malloc needed, which keeps a kernel plugin simple.
 * 64-byte alignment is friendlier for UMD / Memory Stick DMA reads. */
static uint8_t s_io_buf[8 * 1024] __attribute__((aligned(64)));
static uint8_t s_sfo_buf[4096]     __attribute__((aligned(64)));

static const char s_hex[] = "0123456789abcdef";

static void ra_digest_to_hex(const md5_byte_t digest[16], char out_hash[33])
{
  int i;
  for (i = 0; i < 16; ++i) {
    out_hash[i * 2]     = s_hex[digest[i] >> 4];
    out_hash[i * 2 + 1] = s_hex[digest[i] & 0x0F];
  }
  out_hash[32] = '\0';
}

/* Adds the first (up to) 64 MB of a file to the running MD5. */
static int ra_md5_append_file(md5_state_t* md5, const char* path)
{
  uint32_t total = 0;
  ra_fd fd = ra_open_read(path);
  if (fd < 0)
    return RA_HASH_ERR_OPEN;

  while (total < RA_MAX_HASH_BYTES) {
    uint32_t want = (uint32_t)sizeof(s_io_buf);
    int got;

    if (RA_MAX_HASH_BYTES - total < want)
      want = RA_MAX_HASH_BYTES - total;

    got = ra_read(fd, s_io_buf, (int)want);
    if (got < 0) {
      ra_close(fd);
      return RA_HASH_ERR_READ;
    }
    if (got == 0)
      break; /* end of file */

    md5_append(md5, s_io_buf, got);
    total += (uint32_t)got;
  }

  ra_close(fd);
  return RA_HASH_OK;
}

int ra_hash_disc(const char* param_sfo_path, const char* eboot_bin_path, char out_hash[33])
{
  md5_state_t md5;
  md5_byte_t digest[16];
  int rc;

  out_hash[0] = '\0';
  md5_init(&md5);

  rc = ra_md5_append_file(&md5, param_sfo_path);
  if (rc != RA_HASH_OK)
    return rc;

  rc = ra_md5_append_file(&md5, eboot_bin_path);
  if (rc != RA_HASH_OK)
    return rc;

  md5_finish(&md5, digest);
  ra_digest_to_hex(digest, out_hash);
  return RA_HASH_OK;
}

int ra_hash_pbp(const char* pbp_path, char out_hash[33])
{
  md5_state_t md5;
  md5_byte_t digest[16];
  int rc;

  out_hash[0] = '\0';
  md5_init(&md5);

  rc = ra_md5_append_file(&md5, pbp_path);
  if (rc != RA_HASH_OK)
    return rc;

  md5_finish(&md5, digest);
  ra_digest_to_hex(digest, out_hash);
  return RA_HASH_OK;
}

/* ---------- PARAM.SFO reader ---------- */

static uint32_t rd16(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
static uint32_t rd32(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

/* Reads exactly len bytes (or fewer at EOF). Returns bytes read or <0. */
static int ra_read_full(ra_fd fd, uint8_t* buf, int len)
{
  int done = 0;
  while (done < len) {
    int got = ra_read(fd, buf + done, len - done);
    if (got < 0)
      return got;
    if (got == 0)
      break;
    done += got;
  }
  return done;
}

int ra_sfo_read_string(const char* path, int is_pbp, const char* key, char* out, int out_size)
{
  uint32_t sfo_offset = 0, sfo_size = sizeof(s_sfo_buf);
  uint32_t key_table, data_table, count, i;
  int got;
  ra_fd fd;

  if (out_size <= 0)
    return RA_HASH_ERR_FORMAT;
  out[0] = '\0';

  fd = ra_open_read(path);
  if (fd < 0)
    return RA_HASH_ERR_OPEN;

  if (is_pbp) {
    /* PBP header: "\0PBP", version, then 8 offsets; offset[0] = PARAM.SFO, offset[1] = ICON0 */
    uint8_t hdr[40];
    if (ra_read_full(fd, hdr, 40) != 40 || rd32(hdr) != 0x50425000u) {
      ra_close(fd);
      return RA_HASH_ERR_FORMAT;
    }
    sfo_offset = rd32(hdr + 8);
    if (rd32(hdr + 12) > sfo_offset && rd32(hdr + 12) - sfo_offset < sfo_size)
      sfo_size = rd32(hdr + 12) - sfo_offset;
    if (ra_seek(fd, sfo_offset) < 0) {
      ra_close(fd);
      return RA_HASH_ERR_READ;
    }
  }

  got = ra_read_full(fd, s_sfo_buf, (int)sfo_size);
  ra_close(fd);
  if (got < 20)
    return RA_HASH_ERR_FORMAT;

  /* SFO header: "\0PSF", version, key_table_start, data_table_start, entry_count */
  if (rd32(s_sfo_buf) != 0x46535000u)
    return RA_HASH_ERR_FORMAT;

  key_table  = rd32(s_sfo_buf + 8);
  data_table = rd32(s_sfo_buf + 12);
  count      = rd32(s_sfo_buf + 16);

  for (i = 0; i < count; ++i) {
    const uint8_t* e = s_sfo_buf + 20 + i * 16;
    uint32_t key_off, fmt, data_len, data_off;
    const char* k;

    if ((int)(20 + i * 16 + 16) > got)
      break;

    key_off  = key_table + rd16(e);
    fmt      = rd16(e + 2);
    data_len = rd32(e + 4);
    data_off = data_table + rd32(e + 12);

    if ((int)key_off >= got)
      continue;
    k = (const char*)s_sfo_buf + key_off;
    if (strncmp(k, key, (size_t)(got - (int)key_off)) != 0)
      continue;

    /* 0x0004 = utf8 (not terminated), 0x0204 = utf8 string */
    if (fmt != 0x0204 && fmt != 0x0004)
      return RA_HASH_ERR_FORMAT;
    if ((int)(data_off + data_len) > got)
      return RA_HASH_ERR_FORMAT;

    {
      uint32_t n = data_len;
      if (n >= (uint32_t)out_size)
        n = (uint32_t)out_size - 1;
      memcpy(out, s_sfo_buf + data_off, n);
      out[n] = '\0';
    }
    return RA_HASH_OK;
  }

  return RA_HASH_ERR_FORMAT;
}
