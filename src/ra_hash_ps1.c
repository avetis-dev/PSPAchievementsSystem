/*
 * ra_hash_ps1.c - RetroAchievements hash of a PS1 EBOOT.PBP (see ra_hash_ps1.h).
 *
 * The disc logic follows rcheevos (src/hash/rc_hash_disc.c, MIT license):
 * the same SYSTEM.CNF parsing, ISO 9660 lookup and executable size rule, so
 * that the result matches rc_hash_psx() byte for byte.
 */
#include "ra_hash_ps1.h"
#include "ra_hash.h"
#include "ra_io.h"
#include "md5.h"

#include <string.h>
#include <stdio.h>

static ra_ps1_log_fn s_log;
static char s_msg[200];
void ra_hash_ps1_set_log(ra_ps1_log_fn fn) { s_log = fn; }
#define LOG(...) do { if (s_log) { snprintf(s_msg, sizeof(s_msg), __VA_ARGS__); s_log(s_msg); } } while (0)

#define RA_MAX_HASH_BYTES (64u * 1024u * 1024u)
#define RAW_SECTOR 2352u

static uint32_t rd16(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
static uint32_t rd32(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

/* ---------------- the disc image inside the PBP ---------------- */

typedef struct {
  ra_fd fd;
  uint32_t index_pos;    /* block index: 32 bytes per block */
  uint32_t data_pos;     /* where block offsets count from */
  uint8_t* comp;
  uint8_t* block;
  int32_t cur_block;
  uint32_t block_bytes;  /* valid bytes in block */
  uint32_t header;       /* bytes before the 2048 data bytes in a raw sector */
  ra_inflate_fn inflate;
} disc;

static int read_at(ra_fd fd, uint32_t pos, uint8_t* buf, int len)
{
  int done = 0;
  if (ra_seek(fd, pos) < 0)
    return -1;
  while (done < len) {
    int got = ra_read(fd, buf + done, len - done);
    if (got <= 0)
      break;
    done += got;
  }
  return done;
}

static int load_block(disc* d, uint32_t n)
{
  uint8_t e[8];
  uint32_t off, len;
  int got;

  if (d->cur_block == (int32_t)n)
    return 1;
  d->cur_block = -1;
  if (read_at(d->fd, d->index_pos + n * 32u, e, 8) != 8) {
    LOG("ps1: block %u: no index entry in the file", (unsigned)n);
    return 0;
  }
  off = rd32(e);
  len = rd16(e + 4);
  if (len == 0 || len > RA_PS1_BLOCK_BYTES) {
    LOG("ps1: block %u: bad index entry (offset 0x%08X, length %u)", (unsigned)n, (unsigned)off, (unsigned)len);
    return 0;
  }
  if (len == RA_PS1_BLOCK_BYTES) {      /* stored as is */
    if (read_at(d->fd, d->data_pos + off, d->block, (int)len) != (int)len)
      return 0;
    d->block_bytes = len;
  } else {
    if (read_at(d->fd, d->data_pos + off, d->comp, (int)len) != (int)len) {
      LOG("ps1: block %u: not in the file (offset 0x%08X, length %u)", (unsigned)n, (unsigned)off, (unsigned)len);
      return 0;
    }
    got = d->inflate(d->block, RA_PS1_BLOCK_BYTES, d->comp, len);
    if (got <= 0) {
      LOG("ps1: block %u: inflate failed (%d, %u bytes in)", (unsigned)n, got, (unsigned)len);
      return 0;
    }
    if ((uint32_t)got != RA_PS1_BLOCK_BYTES)
      LOG("ps1: block %u: inflated to %d bytes", (unsigned)n, got);
    d->block_bytes = (uint32_t)got;
  }
  d->cur_block = (int32_t)n;
  return 1;
}

/* Like rcheevos cdreader read_sector: up to 2048 data bytes of a sector. */
static uint32_t read_sector(disc* d, uint32_t lba, void* buf, uint32_t want)
{
  uint32_t at;
  if (want > 2048)
    want = 2048;
  if (!load_block(d, lba / 16u))
    return 0;
  at = (lba % 16u) * RAW_SECTOR + d->header;
  if (at + want > d->block_bytes)
    return 0;
  memcpy(buf, d->block + at, want);
  return want;
}

/* rcheevos: "CD001" in sector 16 tells where the data starts (Mode 2: 24, Mode 1: 16). */
static int detect_header(disc* d)
{
  const uint8_t* raw;
  if (!load_block(d, 1))
    return 0;
  raw = d->block;   /* sector 16 is the first one of block 1 */
  if (memcmp(raw + 25, "CD001", 5) == 0)
    d->header = 24;
  else if (memcmp(raw + 17, "CD001", 5) == 0)
    d->header = 16;
  else {
    LOG("ps1: no CD001 in sector 16");
    return 0;
  }
  LOG("ps1: data at byte %u of each sector", (unsigned)d->header);
  return 1;
}

/* ---------------- ISO 9660, as rcheevos reads it ---------------- */

typedef struct {
  const char* filename;
  uint32_t filename_length;
  uint32_t logical_block_size;
  uint32_t sector_index;
  uint32_t remaining_size;
  const uint8_t* read_ptr;
  uint8_t sector_buffer[2048];
} file_info;

static int lower(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
static int is_space(int c) { return c == ' ' || (c >= '\t' && c <= '\r'); }

static int ncasecmp(const char* a, const char* b, uint32_t n)
{
  while (n--) {
    int x = lower((unsigned char)*a++), y = lower((unsigned char)*b++);
    if (x != y)
      return x - y;
    if (x == 0)
      return 0;
  }
  return 0;
}

static void get_sector_and_size(const file_info* info, uint32_t* sector, uint32_t* size)
{
  const uint8_t* entry = (const uint8_t*)info->filename - 33;
  if (sector)
    *sector = entry[2] | (entry[3] << 8) | (entry[4] << 16);
  if (size)
    *size = rd32(entry + 10);
}

static int find_next_file(file_info* info, disc* d)
{
  if (info->read_ptr == NULL) {
    if (!read_sector(d, info->sector_index, info->sector_buffer, sizeof(info->sector_buffer)))
      return 0;
    info->read_ptr = info->sector_buffer;
  }

  for (;;) {
    if (info->read_ptr >= info->sector_buffer + sizeof(info->sector_buffer) - 34 || !*info->read_ptr) {
      if (info->remaining_size > info->logical_block_size) {
        info->remaining_size -= info->logical_block_size;
        if (read_sector(d, ++info->sector_index, info->sector_buffer, sizeof(info->sector_buffer))) {
          info->read_ptr = info->sector_buffer;
          continue;
        }
      }
      break;
    }

    info->filename = (const char*)&info->read_ptr[33];
    info->filename_length = info->read_ptr[32];
    info->read_ptr += *info->read_ptr;
    if (info->read_ptr > &info->sector_buffer[sizeof(info->sector_buffer)])
      continue;
    return 1;
  }
  return 0;
}

static int init_file_info(file_info* info, disc* d)
{
  if (!read_sector(d, 16, info->sector_buffer, 256))
    return 0;
  if (memcmp(info->sector_buffer, "\1CD001", 6) != 0)
    return 0;
  info->logical_block_size = rd16(info->sector_buffer + 128);
  info->sector_index = info->sector_buffer[156 + 2] | (info->sector_buffer[156 + 3] << 8) | (info->sector_buffer[156 + 4] << 16);
  info->remaining_size = rd32(info->sector_buffer + 156 + 10);
  info->read_ptr = NULL;
  return 1;
}

static file_info s_info;   /* 2 KB: keep it off the thread stack */
static int s_listed;

static uint32_t find_file_sector(disc* d, const char* path, uint32_t* size)
{
  file_info* info = &s_info;
  uint32_t filename_length;
  const char* slash;

  if (!init_file_info(info, d))
    return 0;
  if (*path == '\\')
    ++path;

  slash = strchr(path, '\\');
  while (slash) {
    int found = 0;
    filename_length = (uint32_t)(slash - path);
    while (find_next_file(info, d)) {
      if (info->filename_length == filename_length && ncasecmp(info->filename, path, filename_length) == 0) {
        get_sector_and_size(info, &info->sector_index, NULL);
        info->read_ptr = NULL;
        found = 1;
        break;
      }
    }
    if (!found)
      return 0;
    path = slash + 1;
    slash = strchr(path, '\\');
  }

  filename_length = (uint32_t)strlen(path);
  if (s_log && !s_listed) {
    file_info save = *info;
    char names[160];
    uint32_t used = 0, count = 0;
    names[0] = 0;
    s_listed = 1;
    while (find_next_file(info, d)) {
      uint32_t k = info->filename_length;
      count++;
      if (k == 1 && (unsigned char)info->filename[0] <= 1)
        continue;
      if (used + k + 2 < sizeof(names)) {
        memcpy(names + used, info->filename, k);
        used += k;
        names[used++] = ' ';
        names[used] = 0;
      }
    }
    LOG("ps1: directory has %u entries: %s", (unsigned)count, names);
    *info = save;
    info->read_ptr = NULL;
  }
  while (find_next_file(info, d)) {
    if ((info->filename_length == filename_length || info->filename[filename_length] == ';') &&
        ncasecmp(info->filename, path, filename_length) == 0) {
      uint32_t sector;
      get_sector_and_size(info, &sector, size);
      LOG("ps1: %s at sector %u", path, (unsigned)sector);
      return sector;
    }
  }
  LOG("ps1: %s not found", path);
  return 0;
}

/* rcheevos rc_hash_find_playstation_executable(), BOOT / "cdrom:" */
static uint32_t find_executable(disc* d, char exe_name[], uint32_t exe_name_size, uint32_t* exe_size)
{
  static uint8_t buffer[2048];
  uint32_t size, sector;
  char* ptr;
  char* start;

  sector = find_file_sector(d, "SYSTEM.CNF", NULL);
  if (!sector)
    return 0;

  size = read_sector(d, sector, buffer, sizeof(buffer) - 1);
  buffer[size] = '\0';
  {
    char first[64];
    uint32_t k;
    for (k = 0; k < sizeof(first) - 1 && buffer[k] && buffer[k] != '\n'; k++)
      first[k] = (buffer[k] >= ' ' && buffer[k] < 127) ? (char)buffer[k] : '?';
    first[k] = 0;
    LOG("ps1: SYSTEM.CNF (%u bytes read) starts: %s", (unsigned)size, first);
  }

  sector = 0;
  for (ptr = (char*)buffer; *ptr; ++ptr) {
    if (strncmp(ptr, "BOOT", 4) == 0) {
      ptr += 4;
      while (is_space((unsigned char)*ptr))
        ++ptr;
      if (*ptr == '=') {
        ++ptr;
        while (is_space((unsigned char)*ptr))
          ++ptr;
        if (strncmp(ptr, "cdrom:", 6) == 0)
          ptr += 6;
        while (*ptr == '\\')
          ++ptr;
        start = ptr;
        while (!is_space((unsigned char)*ptr) && *ptr != ';' && *ptr)
          ++ptr;
        size = (uint32_t)(ptr - start);
        if (size >= exe_name_size)
          size = exe_name_size - 1;
        memcpy(exe_name, start, size);
        exe_name[size] = '\0';
        sector = find_file_sector(d, exe_name, exe_size);
        break;
      }
    }
    while (*ptr && *ptr != '\n')
      ++ptr;
    if (!*ptr)
      break;
  }
  return sector;
}

/* rcheevos rc_hash_cd_file() */
static int hash_cd_file(md5_state_t* md5, disc* d, uint32_t sector, uint32_t size)
{
  static uint8_t buffer[2048];
  uint32_t num_read;

  if ((num_read = read_sector(d, sector, buffer, sizeof(buffer))) < sizeof(buffer))
    return 0;
  if (size > RA_MAX_HASH_BYTES)
    size = RA_MAX_HASH_BYTES;
  if (size < num_read)
    num_read = size;

  do {
    md5_append(md5, buffer, (int)num_read);
    if (size <= num_read)
      break;
    size -= num_read;
    ++sector;
    num_read = read_sector(d, sector, buffer, size >= sizeof(buffer) ? sizeof(buffer) : size);
  } while (num_read > 0);
  return 1;
}

static void to_hex(const md5_byte_t digest[16], char out[33])
{
  static const char hex[] = "0123456789abcdef";
  int i;
  for (i = 0; i < 16; ++i) {
    out[i * 2] = hex[digest[i] >> 4];
    out[i * 2 + 1] = hex[digest[i] & 15];
  }
  out[32] = '\0';
}

int ra_hash_ps1_pbp(const char* pbp_path, ra_inflate_fn inflate, uint8_t* work,
                    char out_hash[33], ra_ps1_info* info)
{
  uint8_t hdr[0x30];
  uint8_t id[16];
  disc d;
  uint32_t psar, sector, size = 0, i, n;
  md5_state_t md5;
  md5_byte_t digest[16];
  int rc = RA_HASH_ERR_FORMAT;

  memset(info, 0, sizeof(*info));
  memset(&d, 0, sizeof(d));
  s_listed = 0;
  d.comp = work;
  d.block = work + RA_PS1_BLOCK_BYTES;
  d.cur_block = -1;
  d.inflate = inflate;

  d.fd = ra_open_read(pbp_path);
  if (d.fd < 0) {
    info->step = 1;
    return RA_HASH_ERR_OPEN;
  }

  /* PBP header: "\0PBP", version, 8 section offsets; DATA.PSAR is the last */
  info->step = 2;
  if (read_at(d.fd, 0, hdr, 0x28) != 0x28 || memcmp(hdr, "\0PBP", 4) != 0)
    goto out;
  psar = rd32(hdr + 0x24);

  info->step = 3;
  if (read_at(d.fd, psar, hdr, 0x10) != 0x10)
    goto out;
  if (memcmp(hdr, "PSTITLEIMG0000", 14) == 0) {
    /* several discs: offsets of each PSISOIMG at 0x200; hash the first disc */
    uint8_t o[4];
    if (read_at(d.fd, psar + 0x200, o, 4) != 4 || rd32(o) == 0)
      goto out;
    if (memcmp(o, "\0PGD", 4) == 0) {
      LOG("ps1: encrypted EBOOT (a PlayStation Store game): its disc cannot be read here");
      goto out;
    }
    psar += rd32(o);
    if (read_at(d.fd, psar, hdr, 0x10) != 0x10)
      goto out;
  }
  if (memcmp(hdr, "PSISOIMG0000", 12) != 0)
    goto out;

  /* disc id, e.g. "_SCUS_94228" at 0x400: keep letters and digits */
  if (read_at(d.fd, psar + 0x400, id, sizeof(id)) == (int)sizeof(id)) {
    if (memcmp(id, "\0PGD", 4) == 0) {
      LOG("ps1: encrypted EBOOT (a PlayStation Store game): its disc cannot be read here");
      goto out;
    }
    for (i = 0, n = 0; i < sizeof(id) && n < sizeof(info->disc_id) - 1; i++) {
      char c = (char)id[i];
      if (c == 0)
        break;
      if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z'))
        info->disc_id[n++] = c;
    }
  }

  d.index_pos = psar + 0x4000;
  d.data_pos = psar + 0x100000;

  info->step = 4;
  if (!detect_header(&d))
    goto out;

  info->step = 5;
  sector = find_executable(&d, info->exe_name, sizeof(info->exe_name), &size);
  if (!sector) {
    sector = find_file_sector(&d, "PSX.EXE", &size);
    if (sector)
      memcpy(info->exe_name, "PSX.EXE", 8);
  }
  if (!sector)
    goto out;

  info->step = 6;
  {
    uint8_t buffer[32];
    if (read_sector(&d, sector, buffer, sizeof(buffer)) < sizeof(buffer)) {
      rc = RA_HASH_ERR_READ;
      goto out;
    }
    if (memcmp(buffer, "PS-X EXE", 7) == 0) {
      size = rd32(buffer + 28) + 2048;
      info->text_addr = rd32(buffer + 24);
      if (read_sector(&d, sector + 1, info->text_head, sizeof(info->text_head)) == sizeof(info->text_head))
        info->have_text = 1;
    }
  }

  info->step = 7;
  md5_init(&md5);
  md5_append(&md5, (const md5_byte_t*)info->exe_name, (int)strlen(info->exe_name));
  if (!hash_cd_file(&md5, &d, sector, size)) {
    rc = RA_HASH_ERR_READ;
    goto out;
  }
  md5_finish(&md5, digest);
  to_hex(digest, out_hash);
  info->exe_bytes = size > RA_MAX_HASH_BYTES ? RA_MAX_HASH_BYTES : size;
  info->step = 0;
  rc = RA_HASH_OK;

out:
  ra_close(d.fd);
  return rc;
}
