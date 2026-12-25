#include "panel.h"

#include <pspctrl.h>
#include <pspdisplay.h>
#include <pspkernel.h>
#include <psppower.h>
#include <psprtc.h>
#include <pspsdk.h>
#include <psputility.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "covers.h"
#include "fonts.h"

#define W 480
#define H 272
#define LINE 512
#define RGB(r, g, b) ((uint32_t)(r) | (uint32_t)(g) << 8 | (uint32_t)(b) << 16)
#define WHITE RGB(255, 255, 255)
#define DIM   RGB(222, 228, 238)
#define GOLD  RGB(255, 208, 84)

volatile uint32_t g_panel_beat;
volatile int g_panel_quit;
int (*g_panel_log)(const char* fmt, ...);

static const char* s_root;
static uint32_t *s_fb[2], *s_px, *s_bg;
static int s_draws;
static volatile int s_drawing;

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float mix(float a, float b, float t) { return a + (b - a) * t; }
static float ease(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }
static float absf(float v) { return v < 0 ? -v : v; }
static int alpha(float a) { return (int)(clampf(a, 0, 1) * 255); }

/* ---- drawing: a = 0..255 ---- */

static inline uint32_t blend(uint32_t d, uint32_t s, uint32_t a) {
  a += a >> 7;
  uint32_t rb = d & 0xFF00FF, g = d & 0xFF00;
  rb += ((s & 0xFF00FF) - rb) * a >> 8;
  g += ((s & 0xFF00) - g) * a >> 8;
  return (rb & 0xFF00FF) | (g & 0xFF00);
}

static void rect(int x, int y, int w, int h, uint32_t c, int a) {
  int x1 = x + w > W ? W : x + w, y1 = y + h > H ? H : y + h;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  if (a <= 0) return;
  for (; y < y1; y++) for (uint32_t *p = s_px + y * LINE + x, *e = s_px + y * LINE + x1; p < e; p++) *p = blend(*p, c, a);
}

/* RGBA pixels scaled into x, y, w, h; dim: 0..256 brightness */
static void picture(const uint32_t* src, int sw, int sh, int x, int y, int w, int h, int a, int dim) {
  if (w <= 0 || h <= 0 || a <= 0) return;
  int du = (sw << 8) / w, dv = (sh << 8) / h;
  for (int j = 0; j < h; j++) {
    if (y + j < 0 || y + j >= H) continue;
    int v = j * dv + (dv - 256) / 2;
    if (v < 0) v = 0;
    if (v > (sh - 1) << 8) v = (sh - 1) << 8;
    int fv = v & 255;
    const uint32_t *r0 = src + (v >> 8) * sw, *r1 = (v >> 8) + 1 < sh ? r0 + sw : r0;
    uint32_t* d = s_px + (y + j) * LINE + x;
    for (int i = 0; i < w; i++) {
      if (x + i < 0 || x + i >= W) continue;
      uint32_t p;
      if (sw == w && sh == h) p = r0[i];
      else {
        int u = i * du + (du - 256) / 2;
        if (u < 0) u = 0;
        if (u > (sw - 1) << 8) u = (sw - 1) << 8;
        int fu = u & 255, k = u >> 8, k1 = k + 1 < sw ? k + 1 : k;
        uint32_t w3 = fu * fv >> 8, w2 = fv - w3, w1 = fu - w3, w0 = 256 - w1 - w2 - w3;
        uint32_t A = r0[k], B = r0[k1], C = r1[k], D = r1[k1];
        uint32_t rb = ((A & 0xFF00FF) * w0 + (B & 0xFF00FF) * w1 + (C & 0xFF00FF) * w2 + (D & 0xFF00FF) * w3) >> 8 & 0xFF00FF;
        uint32_t ag = ((A >> 8 & 0xFF00FF) * w0 + (B >> 8 & 0xFF00FF) * w1 + (C >> 8 & 0xFF00FF) * w2 + (D >> 8 & 0xFF00FF) * w3) & 0xFF00FF00;
        p = rb | ag;
      }
      if (dim < 256) p = (p & 0xFF000000) | ((p & 0xFF00FF) * dim >> 8 & 0xFF00FF) | ((p & 0xFF00) * dim >> 8 & 0xFF00);
      d[i] = blend(d[i], p, (p >> 24) * a / 255);
    }
  }
}

static void cup(int cx, int cy, int size, uint32_t c, int a) {
  int step = (64 << 8) / size;
  for (int j = 0; j < size; j++)
    for (int i = 0; i < size; i++) {
      int x = cx - size / 2 + i, y = cy - size / 2 + j, m = 0, n = 0;
      if (x < 0 || y < 0 || x >= W || y >= H) continue;
      for (int v = j * step >> 8; v < ((j + 1) * step + 255) >> 8 && v < 64; v++)
        for (int u = i * step >> 8; u < ((i + 1) * step + 255) >> 8 && u < 64; u++, n++) m += cup_mask[v * 64 + u];
      if (n && m) s_px[y * LINE + x] = blend(s_px[y * LINE + x], c, m / n * a / 255);
    }
}

static uint32_t next_char(const char** s) {
  const uint8_t* p = (const uint8_t*)*s;
  uint32_t c = *p++;
  int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
  if (more) c &= 0x3F >> more;
  while (more-- && (*p & 0xC0) == 0x80) c = c << 6 | (*p++ & 0x3F);
  *s = (const char*)p;
  return c;
}

static const glyph_t* glyph(const font_t* f, uint32_t c) {
  for (int again = 0; again < 2; again++, c = '?') {
    int a = 0, b = f->n - 1;
    while (a <= b) {
      int m = (a + b) / 2;
      if (f->g[m].code == c) return &f->g[m];
      if (f->g[m].code < c) a = m + 1; else b = m - 1;
    }
  }
  return &f->g[0];
}

static int text_w(const font_t* f, const char* s) {
  int w = 0;
  while (*s) w += glyph(f, next_char(&s))->adv;
  return w;
}

enum { LEFT, CENTER, RIGHT };

/* y is the baseline. Returns where the text ends. */
static int text(int x, int y, const font_t* f, uint32_t c, int a, int align, const char* s) {
  if (align) x -= align == CENTER ? text_w(f, s) / 2 : text_w(f, s);
  if (a <= 0) return x + text_w(f, s);
  while (*s) {
    const glyph_t* g = glyph(f, next_char(&s));
    const uint8_t* b = f->bits + g->off;
    for (int pass = 0; pass < 2; pass++) {                    /* shadow, then the letter */
      int gx = x + g->x + !pass, gy = y + g->y + !pass, k = 0, pa = pass ? a : a * 5 / 8;
      for (int j = 0; j < g->h; j++)
        for (int i = 0; i < g->w; i++, k++) {
          int m = b[k >> 1] >> (k & 1 ? 4 : 0) & 15, px = gx + i, py = gy + j;
          if (!m || px < 0 || py < 0 || px >= W || py >= H) continue;
          uint32_t* d = &s_px[py * LINE + px];
          *d = blend(*d, pass ? c : 0, m * 17 * pa / 255);
        }
    }
    x += g->adv;
  }
  return x;
}

static void chop(char* s) {
  int n = strlen(s);
  while (n > 0 && (s[--n] & 0xC0) == 0x80);
  s[n] = 0;
}

static const char* fit(char* out, int size, const char* s, const font_t* f, int w) {
  char cut[256];
  snprintf(cut, sizeof(cut), "%s", s);
  snprintf(out, size, "%s", cut);
  while (cut[0] && text_w(f, out) > w) {
    chop(cut);
    snprintf(out, size, "%s...", cut);
  }
  return out;
}

/* Up to max lines of words; the last gets "..." when there is more. */
static int wrap(char l[][160], int max, const char* s, const font_t* f, int w) {
  int n = 0;
  for (; n < max; n++) {
    int len = 0, last = 0;
    while (*s == ' ' || *s == '\n') s++;
    if (!*s) break;
    if (n == max - 1) { fit(l[n], 160, s, f, w); return max; }
    while (s[len] && len < 150) {
      int e = len + 1;
      while ((s[e] & 0xC0) == 0x80) e++;
      memcpy(l[n], s, e);
      l[n][e] = 0;
      if (text_w(f, l[n]) > w) break;
      len = e;
      if (s[len] == ' ' || !s[len]) last = len;
    }
    if (s[len] && last) len = last;
    if (!len) len = 1;
    memcpy(l[n], s, len);
    l[n][len] = 0;
    s += len;
  }
  return n;
}

/* ---- pictures ---- */

typedef struct { int game, index, ok; uint32_t used; uint32_t* px; } badge_t;
#define BADGES 16
static badge_t s_badge[BADGES];
static int s_budget, s_more;           /* s_more: something is still to be loaded, draw again */

static const uint32_t* cover(int g) {
  for (int i = 0; i < COVERS; i++) if (g_covers[i].ready && g_covers[i].game == g) return g_covers[i].px;
  return NULL;
}

static const uint32_t* badge(int g, int index) {
  static uint8_t rgb[BADGE_PX * BADGE_PX * 3];
  badge_t* old = &s_badge[0];
  if (index < 0) return NULL;
  for (int i = 0; i < BADGES; i++) {
    badge_t* b = &s_badge[i];
    if (b->used && b->game == g && b->index == index) {
      b->used = s_draws;
      return b->ok ? b->px : NULL;
    }
    if (b->used < old->used) old = b;
  }
  if (s_budget <= 0) { s_more = 1; return NULL; }
  s_budget--;
  old->ok = old->px && sets_badge(&g_games[g], index, rgb);
  if (old->ok) for (int i = 0; i < BADGE_PX * BADGE_PX; i++) old->px[i] = RGB(rgb[i * 3], rgb[i * 3 + 1], rgb[i * 3 + 2]) | 0xFF000000;
  old->game = g;
  old->index = index;
  old->used = s_draws;
  return old->ok ? old->px : NULL;
}

void g_covers_wait(void) { while (s_drawing) sceKernelDelayThread(500); }
void g_covers_idle(void) { sceKernelDelayThread(20000); }

static void shadow(int x, int y, int w, int h, int a) {
  rect(x + 1, y + h, w + 1, 2, 0, a * 2 / 5);
  rect(x + w, y + 2, 2, h - 2, 0, a * 2 / 5);
}

/* ---- the screen ---- */

static int s_detail, s_dm;
static float s_more_info;                 /* 0 = the list, 1 = one achievement */
static int s_game, s_shown, s_gsel, s_asel, s_filter, s_nrows, s_swap;
static float s_gpos, s_apos, s_open, s_in;
static int* s_rows;
static char s_clock[32];
static int s_level, s_charging;

static void backdrop(const uint32_t* snap) {
  /* the XMB behind the screen, blurred: it keeps the colours of the player's own theme */
  uint32_t a[34 * 60], b[34 * 60];
  memcpy(a, snap, sizeof(a));
  for (int pass = 0; pass < 6; pass++) {
    for (int y = 0; y < 34; y++)
      for (int x = 0; x < 60; x++) {
        uint32_t r = 0, g = 0, bl = 0, n = 0;
        for (int v = y - 1; v <= y + 1; v++)
          for (int u = x - 2; u <= x + 2; u++) {
            if (u < 0 || v < 0 || u >= 60 || v >= 34) continue;
            uint32_t p = a[v * 60 + u];
            r += p & 255; g += p >> 8 & 255; bl += p >> 16 & 255; n++;
          }
        b[y * 60 + x] = RGB(r / n, g / n, bl / n) | 0xFF000000;
      }
    memcpy(a, b, sizeof(a));
  }
  uint32_t* keep = s_px;
  s_px = s_bg;
  picture(a, 60, 34, 0, 0, W, H, 255, 256);
  for (int y = 0; y < H; y++) {                    /* darker at the top and the bottom, for the letters */
    int d = y < 70 ? 110 - y * 40 / 70 : y > 200 ? 70 + (y - 200) * 60 / 72 : 70;
    rect(0, y, W, 1, 0, d);
  }
  s_px = keep;
}

static int status(void) {
  char s[32];
  ScePspDateTime t;
  int v, f24 = 1, dm = 1;
  if (!sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_TIME_FORMAT, &v)) f24 = v == PSP_SYSTEMPARAM_TIME_FORMAT_24HR;
  if (!sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_DATE_FORMAT, &v)) dm = v == PSP_SYSTEMPARAM_DATE_FORMAT_DDMMYYYY;
  sceRtcGetCurrentClockLocalTime(&t);
  s_dm = dm;
  int a = dm ? t.day : t.month, b = dm ? t.month : t.day, h = t.hour;
  if (f24) snprintf(s, sizeof(s), "%d/%d  %d:%02d", a, b, h, t.minute);
  else snprintf(s, sizeof(s), "%d/%d  %d:%02d %s", a, b, h % 12 ? h % 12 : 12, t.minute, h < 12 ? "AM" : "PM");
  int level = scePowerIsBatteryExist() > 0 ? scePowerGetBatteryLifePercent() : -1, ch = scePowerIsBatteryCharging() > 0;
  if (!strcmp(s, s_clock) && level == s_level && ch == s_charging) return 0;
  strcpy(s_clock, s);
  s_level = level;
  s_charging = ch;
  return 1;
}

static void clock_battery(int a) {
  int x = W - 16;
  if (s_level >= 0) {
    uint32_t c = s_level <= 12 && !s_charging ? RGB(255, 96, 80) : WHITE;
    int bars = s_level > 66 ? 3 : s_level > 33 ? 2 : s_level > 8 ? 1 : 0;
    x -= 24;
    rect(x, 12, 22, 1, c, a); rect(x, 22, 22, 1, c, a); rect(x, 13, 1, 9, c, a); rect(x + 21, 13, 1, 9, c, a); rect(x - 2, 15, 2, 5, c, a);
    for (int i = 0; i < bars; i++) rect(x + 15 - i * 6, 14, 5, 7, s_charging ? GOLD : c, a);
    x -= 10;
  }
  text(x, 22, &font_small, WHITE, a, RIGHT, s_clock);
}

static void progress(int x, int y, int w, int h, int part, int all, int a) {
  rect(x - 1, y - 1, w + 2, h + 2, 0, a / 4);
  rect(x, y, w, h, WHITE, a / 4);
  if (all) rect(x, y, w * part / all, h, part == all ? GOLD : WHITE, a);
}

enum { CROSS, CIRCLE, SQUARE };

static int key(int x, int y, int kind, const char* label, int a) {
  uint32_t c = kind == CROSS ? RGB(150, 190, 255) : kind == CIRCLE ? RGB(255, 140, 130) : RGB(240, 160, 210);
  for (int j = -6; j <= 6; j++)
    for (int i = -6; i <= 6; i++) {
      int m = 0;                                   /* 4 x 4 samples a pixel */
      for (int k = 0; k < 16; k++) {
        int u = i * 8 + (k & 3) * 2 - 3, v = j * 8 + (k >> 2) * 2 - 3, au = u < 0 ? -u : u, av = v < 0 ? -v : v, d = au > av ? au - av : av - au, r = u * u + v * v;
        m += kind == CROSS ? d <= 8 && au <= 38 && av <= 38 : kind == CIRCLE ? r >= 32 * 32 && r <= 44 * 44 : (au > av ? au : av) >= 30 && (au > av ? au : av) <= 40;
      }
      if (m) rect(x + 6 + i, y + j, 1, 1, c, a * m / 16);
    }
  return text(x + 17, y + 5, &font_small, WHITE, a, LEFT, label) + 14;
}

static void filter_rows(void) {
  const game_t* g = &g_games[s_game];
  s_nrows = 0;
  for (int i = 0; i < g->n; i++) if (!s_filter || (s_filter == 1) == (g->a[i].unlocked != 0)) s_rows[s_nrows++] = i;
  s_asel = 0;
  s_apos = 0;
}

static void draw_cover(int i, int x, int y, int w, int h, int a) {
  const uint32_t* p = cover(i);
  shadow(x, y, w, h, a);
  if (p) picture(p, COVER_W, COVER_H, x, y, w, h, a, 256);
  else {
    rect(x, y, w, h, RGB(20, 24, 34), a * 3 / 5);
    cup(x + w / 2, y + h / 2, h * 5 / 8, DIM, a * 4 / 5);
  }
}

/* the list slides under a fixed place, like the XMB's columns */
static void draw_games(float a, int shift) {
  char b[128], s[64];
  for (int i = 0; i < g_count; i++) {
    float d = i - s_gpos, ad = absf(d), t = 1 - clampf(ad, 0, 1);
    float y = 122 + (d < 0 ? -1 : 1) * (clampf(ad, 0, 1) * 62 + (ad > 1 ? (ad - 1) * 46 : 0));
    if (y < 10 || y > H) continue;
    float e = a * clampf((y - 26) / 24, 0, 1) * clampf((H - 34 - y) / 14, 0, 1);
    if (e <= 0) continue;
    const game_t* g = &g_games[i];
    int w = (int)(mix(65, COVER_W, ease(t)) + 0.5f), h = w * 5 / 9, x = 164 + shift, iy = (int)(y + 0.5f);
    draw_cover(i, 92 - w / 2 + shift, iy - h / 2, w, h, alpha(e * mix(0.75f, 1, t)));
    snprintf(s, sizeof(s), "%d / %d", g->unlocked, g->n);
    uint32_t c = g->unlocked == g->n ? GOLD : WHITE;
    if (t > 0.5f) {
      int k = alpha(e * (t * 2 - 1));
      text(x, iy - 8, &font_big, WHITE, k, LEFT, fit(b, sizeof(b), g->title, &font_big, W - x - 20));
      rect(x, iy - 1, W - x - 16, 1, WHITE, k * 2 / 5);
      int nx = text(x, iy + 17, &font_mid, c, k, LEFT, s);
      snprintf(s, sizeof(s), g->points == 1 ? "%d point" : "%d points", g->points);
      text(nx + 14, iy + 17, &font_small, DIM, k, LEFT, s);
      progress(x, iy + 25, 200, 4, g->unlocked, g->n, k);
    } else {
      int k = alpha(e * (1 - t * 2) * 0.85f);
      text(W - 18 + shift, iy + 5, &font_small, c, k, RIGHT, s);
      text(x, iy + 6, &font_mid, WHITE, k, LEFT, fit(b, sizeof(b), g->title, &font_mid, W - x - 90));
    }
  }
}

/* one achievement, with everything the memory stick knows about it */
static void draw_detail(float a, int shift) {
  const game_t* g = &g_games[s_shown];
  const ach_t* c = &g->a[s_rows[s_asel]];
  static char l[6][160];
  char s[96];
  int k = alpha(a), x = 156 + shift, w = W - 20 - 156, y = 90;
  const uint32_t* p = badge(s_shown, c->badge);
  shadow(36 + shift, 76, 96, 96, k);
  if (p) picture(p, BADGE_PX, BADGE_PX, 36 + shift, 76, 96, 96, k, c->unlocked ? 256 : 120);
  else {
    rect(36 + shift, 76, 96, 96, RGB(20, 24, 34), k * 3 / 5);
    cup(84 + shift, 124, 64, c->unlocked ? GOLD : RGB(150, 156, 168), k);
  }
  if (c->unlocked) {
    rect(35 + shift, 75, 98, 1, GOLD, k); rect(35 + shift, 172, 98, 1, GOLD, k);
    rect(35 + shift, 76, 1, 96, GOLD, k); rect(132 + shift, 76, 1, 96, GOLD, k);
  }
  snprintf(s, sizeof(s), c->points == 1 ? "%d point" : "%d points", c->points);
  text(84 + shift, 194, &font_mid, c->unlocked ? GOLD : DIM, k, CENTER, s);
  snprintf(s, sizeof(s), "%d / %d", s_asel + 1, s_nrows);
  text(84 + shift, 213, &font_small, DIM, k, CENTER, s);

  int n = wrap(l, 2, c->title, &font_big, w);
  for (int i = 0; i < n; i++, y += 24) text(x, y, &font_big, WHITE, k, LEFT, l[i]);
  y -= 17;
  rect(x, y, w, 1, WHITE, k * 2 / 5);
  y += 19;
  n = wrap(l, n > 1 ? 4 : 5, c->desc, &font_small, w);
  for (int i = 0; i < n; i++, y += 17) text(x, y, &font_small, WHITE, k, LEFT, l[i]);

  if (c->unlocked) cup(x + 7, 208, 15, GOLD, k);
  text(x + (c->unlocked ? 20 : 0), 213, &font_small, c->unlocked ? GOLD : DIM, k, LEFT,
       c->unlocked == 2 ? "Unlocked offline, waiting for sync" : c->unlocked ? "Unlocked" : "Locked");
  if (g->time) {
    /* days since 1970 to a date */
    int z = g->time / 86400 + 719468, era = z / 146097, doe = z - era * 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153, d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9;
    snprintf(s, sizeof(s), "Last sync  %d/%d/%d", s_dm ? d : m, s_dm ? m : d, yoe + era * 400 + (m <= 2));
    text(x, 232, &font_small, DIM, k, LEFT, s);
  }
}

static void draw_achievements(float a, float list, int shift) {
  const game_t* g = &g_games[s_shown];
  char b[160], s[64], l[2][160];
  for (int i = 0; i < s_nrows; i++) {
    float d = i - s_apos, ad = absf(d), t = 1 - clampf(ad, 0, 1);
    float y = 122 + (d < 0 ? -1 : 1) * (clampf(ad, 0, 1) * (d < 0 ? 46 : 58) + (ad > 1 ? (ad - 1) * 36 : 0));
    if (y < 40 || y > H) continue;
    float e = list * clampf((y - 58) / 16, 0, 1) * clampf((H - 34 - y) / 12, 0, 1);
    if (e <= 0) continue;
    const ach_t* c = &g->a[s_rows[i]];
    int w = (int)(mix(28, 52, ease(t)) + 0.5f), x = 112 + shift, right = W - 18 + shift, iy = (int)(y + 0.5f);
    int bx = 70 - w / 2 + shift, by = iy - w / 2, k = alpha(e * mix(0.85f, 1, t));
    const uint32_t* p = badge(s_shown, c->badge);
    shadow(bx, by, w, w, k);
    if (p) picture(p, BADGE_PX, BADGE_PX, bx, by, w, w, k, c->unlocked ? 256 : 120);
    else {
      rect(bx, by, w, w, RGB(20, 24, 34), k * 3 / 5);
      cup(bx + w / 2, iy, w * 2 / 3, c->unlocked ? GOLD : RGB(150, 156, 168), k);
    }
    if (t > 0.5f) {
      k = alpha(e * (t * 2 - 1));
      snprintf(s, sizeof(s), c->points == 1 ? "%d point" : "%d points", c->points);
      int pw = text_w(&font_small, s);
      text(right, iy - 12, &font_small, c->unlocked ? GOLD : DIM, k, RIGHT, s);
      text(x, iy - 11, &font_mid, WHITE, k, LEFT, fit(b, sizeof(b), c->title, &font_mid, right - pw - 14 - x));
      rect(x, iy - 5, right - x, 1, WHITE, k * 2 / 5);
      int n = wrap(l, 2, c->desc, &font_small, right - x);
      for (int j = 0; j < n; j++) text(x, iy + 10 + j * 15, &font_small, DIM, k, LEFT, l[j]);
      if (c->unlocked) cup(x + 6, iy + 6 + n * 15, 13, GOLD, k);
      text(x + (c->unlocked ? 17 : 0), iy + 10 + n * 15, &font_small, c->unlocked ? GOLD : DIM, k, LEFT, c->unlocked == 2 ? "Unlocked, waiting for sync" : c->unlocked ? "Unlocked" : "Locked");
    } else {
      k = alpha(e * (1 - t * 2) * (c->unlocked ? 0.95f : 0.65f));
      snprintf(s, sizeof(s), "%d", c->points);
      text(right, iy + 5, &font_small, c->unlocked ? GOLD : WHITE, k, RIGHT, s);
      text(x, iy + 5, &font_small, WHITE, k, LEFT, fit(b, sizeof(b), c->title, &font_small, right - 40 - x));
    }
  }
  int k = alpha(a);
  if (!s_nrows) text(W / 2, 140, &font_mid, WHITE, k, CENTER, s_filter == 1 ? "Nothing unlocked yet" : "Everything is unlocked");
  draw_cover(s_shown, 34 + shift, 12, 72, 40, k);
  text(116 + shift, 26, &font_mid, WHITE, k, LEFT, fit(b, sizeof(b), g->title, &font_mid, 220));
  snprintf(s, sizeof(s), "%d / %d   %d of %d points", g->unlocked, g->n, g->points, g->points_all);
  text(116 + shift, 42, &font_small, DIM, k, LEFT, s);
  progress(116 + shift, 48, 200, 3, g->unlocked, g->n, k);
}

/* what: 0 = please wait, 1 = the screen */
static void draw(int what) {
  int back = s_swap ? CROSS : CIRCLE, enter = s_swap ? CIRCLE : CROSS, in = alpha(s_in);
  s_drawing = 1;
  s_draws++;
  s_budget = 1;
  s_more = 0;
  s_px = s_fb[s_draws & 1];
  memcpy(s_px, s_bg, LINE * H * 4);
  if (!what) text(W / 2, 140, &font_mid, WHITE, 255, CENTER, "Please wait...");
  else if (!g_count) {
    cup(W / 2, 92, 56, WHITE, in * 4 / 5);
    text(W / 2, 148, &font_big, WHITE, in, CENTER, "There are no achievements yet.");
    text(W / 2, 172, &font_small, DIM, in, CENTER, "Play a game once with the PSP for xeRAbora plugin");
    text(W / 2, 188, &font_small, DIM, in, CENTER, "and the USB cable: its achievements are saved here.");
    key(24, 254, back, "Back", in);
  } else {
    float o = ease(s_open);
    if (o < 1) {
      char s[64];
      int un = 0, all = 0, k = alpha((1 - o) * s_in);
      draw_games((1 - o) * s_in, (int)(-60 * o + 50 * (1 - ease(s_in))));
      for (int i = 0; i < g_count; i++) { un += g_games[i].unlocked; all += g_games[i].n; }
      snprintf(s, sizeof(s), "Achievements   %d / %d", un, all);
      cup(30, 18, 20, GOLD, k);
      text(46, 24, &font_mid, WHITE, k, LEFT, s);
      int x = key(24, 256, enter, "Enter", k);
      key(x, 256, back, "Back", k);
    }
    if (o > 0 && s_shown >= 0) {
      static const char* const names[3] = { "All", "Unlocked", "Locked" };
      char s[48];
      int k = alpha(o);
      float m = ease(s_more_info);
      draw_achievements(o, o * (1 - m), (int)(60 * (1 - o)));
      if (m > 0 && s_nrows) draw_detail(o * m, (int)(40 * (1 - m)));
      int x = key(24, 256, back, "Back", k);
      if (s_nrows) x = key(x, 256, enter, "Details", alpha(o * (1 - m)));
      snprintf(s, sizeof(s), "%s (%d)", names[s_filter], s_nrows);
      key(x, 256, SQUARE, s, alpha(o * (1 - m)));
    }
  }
  clock_battery(what ? in : 255);
  sceKernelDcacheWritebackInvalidateRange(s_px, LINE * H * 4);
  s_drawing = 0;
  sceDisplaySetFrameBuf(s_px, LINE, PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_NEXTFRAME);
  sceDisplayWaitVblankStartCB();
}

/* ---- running ---- */

static int covers_thread(SceSize args, void* argp) {
  covers_run(s_root);
  sceKernelExitThread(0);
  return 0;
}

/* The power switch: the XMB puts the PSP to sleep or turns it off, but it stands still while this
 * screen is open. So the screen closes at once, and the XMB goes on with it. */
SceUID g_panel_power = -1;
static volatile int s_power;

static int power_changed(int count, int what, void* common) {
  if ((uint32_t)what & (PSP_POWER_CB_POWER_SWITCH | PSP_POWER_CB_SUSPENDING | PSP_POWER_CB_STANDBY)) s_power = 1;
  return 0;
}

static void alive(void) { g_panel_beat++; }

static int moved(int cur, int step, int n, int fresh) {
  int next = cur + step;
  if (n <= 0) return 0;
  if (step == 1 || step == -1) return next < 0 ? (fresh ? n - 1 : 0) : next >= n ? (fresh ? 0 : n - 1) : next;
  return next < 0 ? 0 : next >= n ? n - 1 : next;
}

#ifdef APP_TEST
unsigned test_keys(void);
#endif

static unsigned buttons(void) {
  SceCtrlData pad;
  pad.Buttons = 0;
  pad.Ly = 128;
  sceCtrlPeekBufferPositive(&pad, 1);
  unsigned b = pad.Buttons;
  if (pad.Ly < 50) b |= PSP_CTRL_UP;
  if (pad.Ly > 205) b |= PSP_CTRL_DOWN;
#ifdef APP_TEST
  b = test_keys();
#endif
  return b & 0xFFFF;
}

/* 1 while x still has to go to `to` */
static int chase(float* x, float to, float dt) {
  float d = to - *x;
  if (d == 0) return 0;
  if (absf(d) < 0.004f) *x = to;
  else *x += d * (dt * 15 / (1 + dt * 15));
  return 1;
}

int panel_run(const uint32_t* snap) {
  int v, why = -1;
  SceUID th = -1;
  g_covers_stop = 0;
  g_covers_new = 0;
  g_games = NULL;
  g_count = s_draws = s_drawing = s_gsel = s_asel = s_filter = s_nrows = 0;
  s_game = s_shown = -1;
  s_gpos = s_apos = s_open = s_in = s_more_info = 0;
  s_detail = 0;
  s_clock[0] = 0;
  s_swap = !sceUtilityGetSystemParamInt(9, &v) && v == 0;       /* 0 = circle is Enter */
  memset(s_badge, 0, sizeof(s_badge));

  int slot = -1;
  const uint32_t frame = LINE * H * 4;
  uint32_t* mem[3];
  for (int i = 0; i < 3; i++) if (!(mem[i] = malloc(frame + 64))) return why;
  s_fb[0] = (uint32_t*)(((uintptr_t)mem[0] + 63) & ~63u);
  s_fb[1] = (uint32_t*)(((uintptr_t)mem[1] + 63) & ~63u);
  s_bg = (uint32_t*)(((uintptr_t)mem[2] + 63) & ~63u);
  if (!(s_rows = malloc(2048 * sizeof(int)))) return why;
  backdrop(snap);
  status();
  draw(0);
  alive();
  g_panel_log("screen: drawn, reading the sets\n");

  if (!sets_load(s_root = "ms0:/SEPLUGINS/pspforxerabora", alive)) sets_load(s_root = "ef0:/SEPLUGINS/pspforxerabora", alive);
  g_panel_log("screen: %d games\n", g_count);
  for (int i = 0; i < BADGES; i++) s_badge[i].px = malloc(BADGE_PX * BADGE_PX * 4);
  if (g_count && covers_init()) {
    th = sceKernelCreateThread("pspx_covers", covers_thread, 0x40, 0x4000, 0, NULL);
    if (th >= 0) sceKernelStartThread(th, 0, NULL);
  }

  s_power = 0;
  g_panel_power = sceKernelCreateCallback("pspx_power", power_changed, NULL);
  if (g_panel_power >= 0) slot = scePowerRegisterCallback(-1, g_panel_power);
  if (slot < 0) g_panel_log("screen: no news from the power switch: %x\n", slot);

  unsigned old = ~0u;
  float hold = 0;
  uint32_t last = sceKernelGetSystemTimeLow();
  for (int leave = 0, dirty = 1, idle = 0; !leave && !g_panel_quit && !s_power;) {
    alive();
    unsigned b = buttons(), hit = b & ~old;
    old = b;
    uint32_t now = sceKernelGetSystemTimeLow();
    float dt = clampf((now - last) * 0.000001f, 0, 0.05f);
    last = now;

    const unsigned dirs = PSP_CTRL_UP | PSP_CTRL_DOWN | PSP_CTRL_LEFT | PSP_CTRL_RIGHT;
    int step = 0, fresh = (hit & dirs) != 0;
    if (fresh) hold = -0.3f;
    else if (b & dirs) hold += dt;
    if (fresh || ((b & dirs) && hold > 0.07f)) {
      if (!fresh) hold = 0;
      step = b & PSP_CTRL_UP ? -1 : b & PSP_CTRL_DOWN ? 1 : b & PSP_CTRL_LEFT ? -5 : 5;
    }
    if (hit) { scePowerTick(PSP_POWER_TICK_ALL); dirty = 1; }
    int ok = (hit & (s_swap ? PSP_CTRL_CIRCLE : PSP_CTRL_CROSS)) != 0, back = (hit & (s_swap ? PSP_CTRL_CROSS : PSP_CTRL_CIRCLE)) != 0;
    if (s_game < 0) {
      if (step) s_gsel = moved(s_gsel, step, g_count, fresh);
      if (back) leave = 1;
      else if (ok && g_count) {
        if (s_shown >= 0) sets_close(&g_games[s_shown]);
        s_shown = -1;
        s_open = 0;
        if (sets_open(&g_games[s_gsel])) {
          s_game = s_shown = s_gsel;
          s_filter = s_detail = 0;
          s_more_info = 0;
          filter_rows();
        } else g_panel_log("screen: cannot open %s\n", g_games[s_gsel].path);
      }
    } else {
      if (step) s_asel = moved(s_asel, step, s_nrows, fresh);
      if (s_detail) { if (back || ok) s_detail = 0; }
      else if (ok && s_nrows) s_detail = 1;
      else if (hit & PSP_CTRL_SQUARE) { s_filter = (s_filter + 1) % 3; filter_rows(); }
      else if (back) s_game = -1;
    }
    g_cover_focus = s_gsel;
    dirty |= chase(&s_gpos, s_gsel, dt) | chase(&s_apos, s_asel, dt);
    float o = clampf(s_open + (s_game >= 0 ? dt : -dt) * 5, 0, 1), in = clampf(s_in + dt * 5, 0, 1), m = clampf(s_more_info + (s_detail ? dt : -dt) * 6, 0, 1);
    dirty |= o != s_open || in != s_in || m != s_more_info;
    s_more_info = m;
    s_open = o;
    s_in = in;
    if (g_covers_new) { g_covers_new = 0; dirty = 1; }
    if (++idle % 30 == 0) dirty |= status();
    if (dirty || s_more) draw(1);
    else sceDisplayWaitVblankStartCB();
    dirty = 0;
  }

  if (slot >= 0) scePowerUnregisterCallback(slot);
  if (g_panel_power >= 0) sceKernelDeleteCallback(g_panel_power);
  g_panel_power = -1;
  if (s_power) g_panel_log("screen: the power switch\n");
  g_covers_stop = 1;
  if (th >= 0) {
    SceUInt t = 5000000;
    if (sceKernelWaitThreadEnd(th, &t) < 0) sceKernelTerminateThread(th);
    sceKernelDeleteThread(th);
  }
  for (int i = 0; i < 120 && (buttons() & 0xF3F9); i++) { alive(); sceDisplayWaitVblankStart(); }   /* the XMB must not see this press */
  return 0;
}
