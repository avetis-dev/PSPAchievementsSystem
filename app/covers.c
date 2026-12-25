#include "covers.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <zlib.h>

#define SECTOR   2048
#define MAX_ICON (512 * 1024)

cover_t g_covers[COVERS];
volatile int g_covers_stop, g_cover_focus;
static uint8_t s_has[MAX_GAMES];      /* 1 = icons/<serial>.png is there, 2 = it cannot be read */

static voidpf z_alloc(voidpf o, uInt n, uInt s) { return malloc(n * s); }
static void z_free(voidpf o, voidpf p) { free(p); }

static uint32_t le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

/* ---- disc images: ISO, CSO (deflate), ZSO (LZ4) ---- */

typedef struct {
  FILE* f;
  int kind;                 /* 0 = ISO, 1 = CSO, 2 = ZSO */
  uint32_t block, align, blocks, cached;
  uint8_t buf[SECTOR], raw[SECTOR + 512];
} disc_t;

static int lz4(const uint8_t* s, int n, uint8_t* d, int size) {
  const uint8_t* end = s + n;
  int o = 0;
  while (s < end && o < size) {
    int tok = *s++, len = tok >> 4, c;
    if (len == 15) do { if (s >= end) return 0; len += c = *s++; } while (c == 255);
    if (len > end - s || len > size - o) return 0;
    memcpy(d + o, s, len);
    s += len;
    o += len;
    if (o >= size || end - s < 2) break;
    int back = s[0] | s[1] << 8;
    s += 2;
    len = tok & 15;
    if (len == 15) do { if (s >= end) return 0; len += c = *s++; } while (c == 255);
    len += 4;
    if (!back || back > o || len > size - o) return 0;
    for (; len; len--, o++) d[o] = d[o - back];
  }
  return o == size;
}

static int disc_open(disc_t* d, const char* path) {
  uint8_t h[24];
  memset(d, 0, sizeof(*d));
  d->cached = 0xFFFFFFFF;
  if (!(d->f = fopen(path, "rb"))) return 0;
  setvbuf(d->f, NULL, _IONBF, 0);
  if (fread(h, 1, 24, d->f) != 24) return 0;
  if (!memcmp(h, "CISO", 4) || !memcmp(h, "ZISO", 4)) {
    d->kind = h[0] == 'C' ? 1 : 2;
    d->block = le32(h + 16);
    d->align = h[21];
    if (d->block != SECTOR || d->align > 16 || h[20] > 1) return 0;
    d->blocks = (le32(h + 8) + SECTOR - 1) / SECTOR;
  }
  return 1;
}

static const uint8_t* disc_sector(disc_t* d, uint32_t lba) {
  if (d->cached == lba) return d->buf;
  d->cached = 0xFFFFFFFF;
  if (!d->kind) {
    if (lba > 0xFFFFF || fseek(d->f, (long)lba * SECTOR, SEEK_SET) || fread(d->buf, 1, SECTOR, d->f) != SECTOR) return NULL;
  } else {
    uint8_t ix[8];
    if (lba >= d->blocks || fseek(d->f, 24 + (long)lba * 4, SEEK_SET) || fread(ix, 1, 8, d->f) != 8) return NULL;
    uint32_t a = le32(ix), b = le32(ix + 4), plain = a >> 31;
    a = (a & 0x7FFFFFFF) << d->align;
    b = (b & 0x7FFFFFFF) << d->align;
    uint32_t n = b - a;
    if (plain) n = SECTOR;
    if (!n || n > sizeof(d->raw)) n = sizeof(d->raw);
    if (fseek(d->f, a, SEEK_SET)) return NULL;
    n = fread(d->raw, 1, n, d->f);
    if (plain) {
      if (n != SECTOR) return NULL;
      memcpy(d->buf, d->raw, SECTOR);
    } else if (d->kind == 1) {
      z_stream z;
      memset(&z, 0, sizeof(z));
      z.zalloc = z_alloc;
      z.zfree = z_free;
      if (inflateInit2(&z, -15) != Z_OK) return NULL;
      z.next_in = d->raw;
      z.avail_in = n;
      z.next_out = d->buf;
      z.avail_out = SECTOR;
      inflate(&z, Z_FINISH);
      int ok = z.total_out == SECTOR;
      inflateEnd(&z);
      if (!ok) return NULL;
    } else if (!lz4(d->raw, n, d->buf, SECTOR)) {
      return NULL;
    }
  }
  d->cached = lba;
  return d->buf;
}

/* Finds `name` in the directory at lba. */
static int disc_find(disc_t* d, uint32_t lba, uint32_t size, const char* name, uint32_t* out_lba, uint32_t* out_size) {
  int len = strlen(name);
  if (size > 64 * SECTOR) size = 64 * SECTOR;
  for (uint32_t s = 0; s * SECTOR < size; s++) {
    const uint8_t* p = disc_sector(d, lba + s);
    if (!p) return 0;
    for (int o = 0; o + 33 < SECTOR && p[o]; o += p[o]) {
      int n = p[o + 32];
      if (o + 33 + n > SECTOR) break;
      if (n >= len && !strncasecmp((const char*)p + o + 33, name, len) && (n == len || p[o + 33 + len] == ';')) {
        *out_lba = le32(p + o + 2);
        *out_size = le32(p + o + 10);
        return 1;
      }
    }
  }
  return 0;
}

static uint8_t* icon_from_disc(const char* path, char* serial, uint32_t* size, int (*want)(const char*)) {
  static disc_t d;
  uint8_t* icon = NULL;
  uint32_t root, rsize, lba, n;
  if (disc_open(&d, path)) {
    const uint8_t* p = disc_sector(&d, 16);
    if (p && !memcmp(p + 1, "CD001", 5)) {
      root = le32(p + 156 + 2);
      rsize = le32(p + 156 + 10);
      if (disc_find(&d, root, rsize, "UMD_DATA.BIN", &lba, &n) && (p = disc_sector(&d, lba))) {
        char id[16];
        int i = 0;
        for (; i < 15 && p[i] != '|' && p[i]; i++) id[i] = p[i];
        id[i] = 0;
        serial_clean(serial, 16, id);
        if (want(serial) && disc_find(&d, root, rsize, "PSP_GAME", &lba, &n) &&
            disc_find(&d, lba, n, "ICON0.PNG", &lba, &n) && n > 8 && n <= MAX_ICON && (icon = malloc(n))) {
          for (uint32_t o = 0; o < n; o += SECTOR) {
            if (!(p = disc_sector(&d, lba + o / SECTOR))) { free(icon); icon = NULL; break; }
            memcpy(icon + o, p, n - o < SECTOR ? n - o : SECTOR);
          }
          *size = n;
        }
      }
    }
  }
  if (d.f) fclose(d.f);
  return icon;
}

/* EBOOT.PBP: PS1 games carry the disc's name, "_SLUS_00875", in the image; others DISC_ID in PARAM.SFO. */
static uint8_t* icon_from_pbp(const char* path, char* serial, uint32_t* size, int (*want)(const char*)) {
  uint8_t h[40], *icon = NULL, *sfo = NULL, m[16];
  FILE* f = fopen(path, "rb");
  serial[0] = 0;
  if (!f) return NULL;
  if (fread(h, 1, 40, f) != 40 || memcmp(h, "\0PBP", 4)) goto out;
  uint32_t at_sfo = le32(h + 8), at_icon = le32(h + 12), after = le32(h + 16), psar = le32(h + 36);
  if (!fseek(f, psar, SEEK_SET) && fread(m, 1, 12, f) == 12 && !memcmp(m, "PSISOIMG0000", 12) &&
      !fseek(f, psar + 0x400, SEEK_SET) && fread(m, 1, 11, f) == 11) {
    m[11] = 0;
    serial_clean(serial, 16, (char*)m);
  }
  if (!want(serial) && at_icon > at_sfo && at_icon - at_sfo < 16384) {
    uint32_t n = at_icon - at_sfo;
    if ((sfo = calloc(1, n + 1)) && !fseek(f, at_sfo, SEEK_SET) && fread(sfo, 1, n, f) == n && !memcmp(sfo, "\0PSF", 4)) {
      uint32_t keys = le32(sfo + 8), data = le32(sfo + 12), cnt = le32(sfo + 16);
      for (uint32_t i = 0; i < cnt && 20 + i * 16 + 16 <= n; i++) {
        uint32_t k = keys + (sfo[20 + i * 16] | sfo[21 + i * 16] << 8), v = data + le32(sfo + 20 + i * 16 + 12);
        if (k < n && v < n && !strcmp((char*)sfo + k, "DISC_ID")) serial_clean(serial, 16, (char*)sfo + v);
      }
    }
  }
  if (want(serial) && after > at_icon && after - at_icon <= MAX_ICON && (icon = malloc(after - at_icon))) {
    *size = after - at_icon;
    if (fseek(f, at_icon, SEEK_SET) || fread(icon, 1, *size, f) != *size) { free(icon); icon = NULL; }
  }
out:
  free(sfo);
  fclose(f);
  return icon;
}

/* ---- PNG: 8 bits a channel, not interlaced, as the games' icons are ---- */

static uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static int iabs(int v) { return v < 0 ? -v : v; }

/* Decodes to w x h RGBA pixels in malloc memory. */
static uint32_t* png_read(const uint8_t* p, uint32_t size, int* ow, int* oh) {
  uint8_t pal[1024], *raw = NULL;
  uint32_t* px = NULL;
  z_stream z;
  if (size < 45 || memcmp(p, "\x89PNG\r\n\x1a\n", 8)) return NULL;
  uint32_t w = be32(p + 16), h = be32(p + 20), type = p[25];
  int ch = type == 2 ? 3 : type == 6 ? 4 : type == 4 ? 2 : type == 0 || type == 3 ? 1 : 0;
  if (!w || !h || w > 480 || h > 272 || p[24] != 8 || !ch || p[28]) return NULL;
  uint32_t row = w * ch, total = (row + 1) * h;
  memset(pal, 255, sizeof(pal));
  memset(&z, 0, sizeof(z));
  z.zalloc = z_alloc;
  z.zfree = z_free;
  if (!(raw = malloc(total)) || inflateInit(&z) != Z_OK) { free(raw); return NULL; }
  z.next_out = raw;
  z.avail_out = total;
  for (uint32_t o = 8; o + 12 <= size;) {
    uint32_t n = be32(p + o);
    const uint8_t *id = p + o + 4, *d = p + o + 8;
    if (n > size - o - 12) break;
    if (!memcmp(id, "PLTE", 4)) for (uint32_t i = 0; i < n / 3 && i < 256; i++) memcpy(pal + i * 4, d + i * 3, 3);
    else if (!memcmp(id, "tRNS", 4)) { if (type == 3) for (uint32_t i = 0; i < n && i < 256; i++) pal[i * 4 + 3] = d[i]; }
    else if (!memcmp(id, "IDAT", 4)) { z.next_in = (Bytef*)d; z.avail_in = n; inflate(&z, Z_NO_FLUSH); }
    else if (!memcmp(id, "IEND", 4)) break;
    o += n + 12;
  }
  int ok = z.total_out == total;
  inflateEnd(&z);
  if (ok && (px = malloc(w * h * 4))) {
    uint8_t* up = NULL;
    for (uint32_t y = 0; y < h; y++) {
      uint8_t* c = raw + y * (row + 1);
      int f = *c++;
      for (uint32_t i = 0; i < row; i++) {
        int a = i >= (uint32_t)ch ? c[i - ch] : 0, b = up ? up[i] : 0, k = up && i >= (uint32_t)ch ? up[i - ch] : 0;
        if (f == 1) c[i] += a;
        else if (f == 2) c[i] += b;
        else if (f == 3) c[i] += (a + b) >> 1;
        else if (f == 4) {
          int e = a + b - k, pa = iabs(e - a), pb = iabs(e - b), pc = iabs(e - k);
          c[i] += pa <= pb && pa <= pc ? a : pb <= pc ? b : k;
        }
      }
      up = c;
      for (uint32_t x = 0; x < w; x++) {
        const uint8_t* s = c + x * ch;
        uint32_t v;
        if (type == 3) { s = pal + s[0] * 4; v = s[0] | s[1] << 8 | s[2] << 16 | (uint32_t)s[3] << 24; }
        else if (ch >= 3) v = s[0] | s[1] << 8 | s[2] << 16 | (uint32_t)(ch == 4 ? s[3] : 255) << 24;
        else v = s[0] * 0x10101u | (uint32_t)(ch == 2 ? s[1] : 255) << 24;
        px[y * w + x] = v;
      }
    }
    *ow = w;
    *oh = h;
  }
  free(raw);
  return px;
}

/* ---- the games' files -> icons/ ---- */

static int missing(const char* serial) {
  for (int i = 0; serial[0] && i < g_count; i++)
    if (!s_has[i] && !strcmp(g_games[i].serial, serial)) return 1;
  return 0;
}

static int left(void) {
  for (int i = 0; i < g_count; i++) if (!s_has[i] && g_games[i].serial[0]) return 1;
  return 0;
}

static void show_near(const char* root);

static void try_file(const char* root, const char* path) {
  const char* dot = strrchr(path, '.');
  char serial[16] = "", out[160];
  uint32_t size = 0;
  uint8_t* png = NULL;
  if (!dot) return;
  if (!strcasecmp(dot, ".iso") || !strcasecmp(dot, ".cso") || !strcasecmp(dot, ".zso")) png = icon_from_disc(path, serial, &size, missing);
  else if (!strcasecmp(dot, ".pbp")) png = icon_from_pbp(path, serial, &size, missing);
  if (png) {
    snprintf(out, sizeof(out), "%s/icons/%s.png", root, serial);
    FILE* f = fopen(out, "wb");
    if (f) {
      int ok = fwrite(png, 1, size, f) == size;
      fclose(f);
      if (!ok) remove(out);
      for (int i = 0; i < g_count; i++) if (!strcmp(g_games[i].serial, serial)) s_has[i] = ok ? 1 : 2;
    }
    free(png);
  }
  show_near(root);
}

static void walk(const char* root, const char* dir, int depth, int pbp) {
  char path[256];
  struct dirent* e;
  DIR* d = opendir(dir);
  if (!d) return;
  while (!g_covers_stop && left() && (e = readdir(d))) {
    struct stat st;
    if (e->d_name[0] == '.' || strlen(dir) + strlen(e->d_name) + 2 > sizeof(path)) continue;
    snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
    if (stat(path, &st)) continue;
    if (S_ISDIR(st.st_mode)) {
      if (depth) walk(root, path, depth - 1, pbp);
    } else if (!pbp || !strcasecmp(e->d_name, "EBOOT.PBP")) {
      try_file(root, path);
    }
  }
  closedir(d);
}

/* ---- icons/ -> the few pictures kept in memory ---- */

static uint8_t* read_all(const char* path, uint32_t* size) {
  FILE* f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  uint8_t* b = n > 8 && n <= MAX_ICON ? malloc(n) : NULL;
  if (b && fread(b, 1, n, f) != (size_t)n) { free(b); b = NULL; }
  fclose(f);
  *size = n;
  return b;
}

static int show_one(const char* root, int g) {
  char path[160];
  uint32_t size;
  int w, h, slot = -1, far = 0;
  for (int i = 0; i < COVERS; i++) {
    int d = g_covers[i].ready ? iabs(g_covers[i].game - g_cover_focus) : 1000;
    if (d > far) { far = d; slot = i; }
  }
  if (slot < 0 || (far != 1000 && far <= 5)) return 0;
  snprintf(path, sizeof(path), "%s/icons/%s.png", root, g_games[g].serial);
  uint8_t* b = read_all(path, &size);
  uint32_t* px = b ? png_read(b, size, &w, &h) : NULL;
  free(b);
  if (!px) { s_has[g] = 2; return 0; }
  cover_t* c = &g_covers[slot];
  c->ready = 0;
  g_covers_wait();                                  /* until the screen no longer uses it */
  for (int y = 0; y < COVER_H; y++)                 /* area average to the size shown */
    for (int x = 0; x < COVER_W; x++) {
      int x0 = x * w / COVER_W, x1 = (x + 1) * w / COVER_W, y0 = y * h / COVER_H, y1 = (y + 1) * h / COVER_H;
      uint32_t r = 0, gr = 0, bl = 0, al = 0, n = 0;
      if (x1 <= x0) x1 = x0 + 1;
      if (y1 <= y0) y1 = y0 + 1;
      for (int v = y0; v < y1; v++)
        for (int u = x0; u < x1; u++, n++) {
          uint32_t p = px[v * w + u];
          r += p & 255; gr += p >> 8 & 255; bl += p >> 16 & 255; al += p >> 24;
        }
      c->px[y * COVER_W + x] = r / n | gr / n << 8 | bl / n << 16 | (al / n) << 24;
    }
  free(px);
  c->game = g;
  c->ready = 1;
  g_covers_new = 1;
  return 1;
}

static void show_near(const char* root) {
  for (int again = 1; again && !g_covers_stop;) {
    again = 0;
    for (int k = 0; k < 9 && !again; k++) {
      int g = g_cover_focus + (k & 1 ? -(k + 1) / 2 : k / 2), have = 0;
      if (g < 0 || g >= g_count || s_has[g] != 1) continue;
      for (int i = 0; i < COVERS; i++) have |= g_covers[i].ready && g_covers[i].game == g;
      if (!have) again = show_one(root, g);
    }
  }
}

int covers_init(void) {
  memset(s_has, 0, sizeof(s_has));
  g_covers_stop = 0;
  g_covers_new = 0;
  g_cover_focus = 0;
  for (int i = 0; i < COVERS; i++) {
    g_covers[i].ready = 0;
    if (!(g_covers[i].px = malloc(COVER_W * COVER_H * 4))) return 0;
  }
  return 1;
}

volatile int g_covers_new;

void covers_run(const char* root) {
  char path[160];
  struct stat st;
  for (int i = 0; i < g_count && !g_covers_stop; i++) {
    if (!g_games[i].serial[0]) continue;
    snprintf(path, sizeof(path), "%s/icons/%s.png", root, g_games[i].serial);
    if (!stat(path, &st)) s_has[i] = 1;
  }
  show_near(root);
  if (left() && !g_covers_stop) {
    snprintf(path, sizeof(path), "%s/icons", root);
    mkdir(path, 0777);
#ifdef APP_HOST
    extern const char* host_dir;
    const char* const devs[1] = { host_dir };
#else
    const char* const devs[2] = { "ms0:", "ef0:" };
#endif
    for (unsigned k = 0; k < sizeof(devs) / sizeof(*devs) && !g_covers_stop; k++) {
      snprintf(path, sizeof(path), "%s/ISO", devs[k]);
      walk(root, path, 1, 0);
      snprintf(path, sizeof(path), "%s/PSP/GAME", devs[k]);
      walk(root, path, 2, 1);
    }
  }
  while (!g_covers_stop) {
    show_near(root);
    g_covers_idle();
  }
}
