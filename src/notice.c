/*
 * notice.c - see notice.h
 *
 *   +--------------------------------------------------------------+
 *   | [badge] ACHIEVEMENT UNLOCKED                          +3 PTS |
 *   | [48x48] Title of the achievement                             |
 *   |         Description, cut with "..." when too long            |
 *   |         ==============================-------- (time left)   |
 *   +--------------------------------------------------------------+
 */
#include "notice.h"
#include "font_data.h"

#include <pspdisplay.h>
#ifndef NOTICE_HOST
#include <pspsdk.h>
#endif
#include <string.h>
#include <stdio.h>

#define QUEUE_MAX    8
#define SHOW_FRAMES  (60 * 4)
#define TEXT_MAX     96

#define CARD_W  368
#define CARD_H  60
#define CARD_X  ((480 - CARD_W) / 2)
#define CARD_Y  8
#define RADIUS  6
#define BADGE_X (CARD_X + 6)
#define BADGE_Y (CARD_Y + 6)
#define TEXT_X  (CARD_X + 64)
#define TEXT_R  (CARD_X + CARD_W - 10)

/* colours, 0xRRGGBB */
#define C_BG      0x121827
#define C_BG2     0x1F2945
#define C_BORDER  0x8A6D1E
#define C_GOLD    0xF2B90C
#define C_WHITE   0xFFFFFF
#define C_GREY    0xA9B1C6
#define C_TRACK   0x262D42
#define C_BADGE_BG 0x0D1220

struct notice {
  uint32_t id, points;
  int info;            /* 1: information card (no points, no badge) */
  char label[32];
  char title[TEXT_MAX];
  char desc[TEXT_MAX];
};

static struct notice s_queue[QUEUE_MAX];
static int s_head, s_count, s_frames_left;

/* ---------------- queue ---------------- */

static void copy_ascii(char* dst, const char* src, int max)
{
  int i = 0;
  while (src && *src && i < max - 1) {
    unsigned char c = (unsigned char)*src++;
    if (c >= 0x80) {
      /* one '?' per UTF-8 character; a few common ones get a look-alike */
      unsigned char c2 = (unsigned char)*src;
      if (c == 0xE2 && c2 == 0x80) {                 /* U+2000..U+203F */
        unsigned char c3 = (unsigned char)src[1];
        c = (c3 == 0x98 || c3 == 0x99) ? '\'' : (c3 == 0x9C || c3 == 0x9D) ? '"' :
            (c3 == 0x93 || c3 == 0x94) ? '-' : (c3 == 0xA6) ? '.' : '?';
      } else if (c == 0xE2 && c2 == 0x84) {          /* (TM) and friends: drop */
        c = 0;
      } else {
        c = '?';
      }
      while (((unsigned char)*src & 0xC0) == 0x80)
        src++;
      if (c == 0)
        continue;
    } else if (c < 0x20) {
      c = ' ';
    }
    if (c == ' ' && (i == 0 || dst[i - 1] == ' '))
      continue; /* no double or leading spaces */
    dst[i++] = (char)c;
  }
  dst[i] = '\0';
}

void notice_push(uint32_t id, uint32_t points, const char* title, const char* desc)
{
  struct notice* n;

  if (s_count == QUEUE_MAX)
    return;
  n = &s_queue[(s_head + s_count) % QUEUE_MAX];
  n->id = id;
  n->points = points;
  n->info = 0;
  strcpy(n->label, "ACHIEVEMENT UNLOCKED");
  copy_ascii(n->title, title && title[0] ? title : "Achievement", TEXT_MAX);
  copy_ascii(n->desc, desc, TEXT_MAX);
  s_count++;
  if (s_count == 1)
    s_frames_left = SHOW_FRAMES;
}

void notice_push_label(uint32_t id, uint32_t points, const char* label, const char* title, const char* desc)
{
  struct notice* n;
  int before = s_count;
  notice_push(id, points, title, desc);
  if (s_count == before)
    return;
  n = &s_queue[(s_head + s_count - 1) % QUEUE_MAX];
  copy_ascii(n->label, label, sizeof(n->label));
}

void notice_push_info(const char* label, const char* title, const char* desc)
{
  struct notice* n;
  int before = s_count;
  notice_push(0, 0, title, desc);
  if (s_count == before)
    return;                         /* queue full: leave the card before it alone */
  n = &s_queue[(s_head + s_count - 1) % QUEUE_MAX];
  n->info = 1;
  copy_ascii(n->label, label, sizeof(n->label));
}

/* ---------------- pixels ----------------
 * The card is rendered ONCE per notice into s_card (RGB565, card-relative
 * coordinates). Every frame it is only copied to the screen: rendering it
 * from scratch each frame (blending, rounded corners, anti-aliased text)
 * cost most of a frame on the PSP CPU and dropped games to 2 fps. */

/* 44 KB, borrowed only while a card is on screen (keeps the plugin small) */
static uint16_t (*s_card)[CARD_W];
static uint16_t s_span0[CARD_H], s_span1[CARD_H]; /* visible columns per row (rounded corners) */
static int s_rendered;                            /* s_card holds the current notice */
static void* s_last_top;                          /* buffer we last copied the card to */
static int s_need_copy;

static void* s_fb;
static int s_bw, s_fmt;
static volatile int s_busy;      /* someone is drawing or changing the card */
static volatile int s_hook_age = 1000; /* vblanks since the game last showed a frame through the hook */

int notice_count(void) { return s_count; }

/* one drawer at a time: our thread (vblank) or the game's thread (the hook) */
static int lock_card(void)
{
#ifdef NOTICE_HOST
  if (s_busy) return 0;
  s_busy = 1;
  return 1;
#else
  int ok;
  unsigned intr = pspSdkDisableInterrupts();
  ok = !s_busy;
  if (ok)
    s_busy = 1;
  pspSdkEnableInterrupts(intr);
  return ok;
#endif
}

static void unlock_card(void) { s_busy = 0; }

/* lock_card(), and there is a card to draw. Checked again under the lock: our
 * thread may have ended the card (and freed its memory) since the caller looked. */
static int lock_active_card(void)
{
  if (!notice_active() || !lock_card())
    return 0;
  if (notice_active())
    return 1;
  unlock_card();
  return 0;
}

static uint32_t pack(uint32_t rgb)
{
  uint32_t r = (rgb >> 16) & 0xFF, g = (rgb >> 8) & 0xFF, b = rgb & 0xFF;
  switch (s_fmt) {
    case PSP_DISPLAY_PIXEL_FORMAT_565:  return ((b >> 3) << 11) | ((g >> 2) << 5) | (r >> 3);
    case PSP_DISPLAY_PIXEL_FORMAT_5551: return 0x8000 | ((b >> 3) << 10) | ((g >> 3) << 5) | (r >> 3);
    case PSP_DISPLAY_PIXEL_FORMAT_4444: return 0xF000 | ((b >> 4) << 8) | ((g >> 4) << 4) | (r >> 4);
    default:                            return 0xFF000000u | (b << 16) | (g << 8) | r;
  }
}

static uint16_t to565(uint32_t rgb)
{
  return (uint16_t)((((rgb >> 16) & 0xF8) << 8) | (((rgb >> 8) & 0xFC) << 3) | ((rgb & 0xFF) >> 3));
}

/* RGB565 -> screen pixel in the current frame buffer format (shifts only) */
static uint32_t from565(uint32_t c)
{
  uint32_t r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
  switch (s_fmt) {
    case PSP_DISPLAY_PIXEL_FORMAT_565:  return (b << 11) | (g << 5) | r;               /* PSP stores BGR */
    case PSP_DISPLAY_PIXEL_FORMAT_5551: return 0x8000 | (b << 10) | ((g >> 1) << 5) | r;
    case PSP_DISPLAY_PIXEL_FORMAT_4444: return 0xF000 | ((b >> 1) << 8) | ((g >> 2) << 4) | (r >> 1);
    default:
      r = (r << 3) | (r >> 2); g = (g << 2) | (g >> 4); b = (b << 3) | (b >> 2);
      return 0xFF000000u | (b << 16) | (g << 8) | r;
  }
}

static uint32_t mix(uint32_t a, uint32_t b, int t, int t_max)
{
  uint32_t r = (((a >> 16) & 0xFF) * (uint32_t)(t_max - t) + ((b >> 16) & 0xFF) * (uint32_t)t) / (uint32_t)t_max;
  uint32_t g = (((a >> 8) & 0xFF) * (uint32_t)(t_max - t) + ((b >> 8) & 0xFF) * (uint32_t)t) / (uint32_t)t_max;
  uint32_t bl = ((a & 0xFF) * (uint32_t)(t_max - t) + (b & 0xFF) * (uint32_t)t) / (uint32_t)t_max;
  return (r << 16) | (g << 8) | bl;
}

/* pset() takes screen coordinates and writes into the card buffer */
static void pset(int x, int y, uint32_t rgb)
{
  x -= CARD_X;
  y -= CARD_Y;
  if (x < 0 || x >= CARD_W || y < 0 || y >= CARD_H)
    return;
  s_card[y][x] = to565(rgb);
}

/* screen pixel, used per frame for the time bar only */
static void screen_pset(int x, int y, uint32_t packed)
{
  if (s_fmt == PSP_DISPLAY_PIXEL_FORMAT_8888)
    ((volatile uint32_t*)s_fb)[y * s_bw + x] = packed;
  else
    ((volatile uint16_t*)s_fb)[y * s_bw + x] = (uint16_t)packed;
}

static void fill(int x, int y, int w, int h, uint32_t rgb)
{
  int i, j;
  for (j = 0; j < h; j++)
    for (i = 0; i < w; i++)
      pset(x + i, y + j, rgb);
}

/* 1 if (x, y) of a w*h box with corner radius r lies inside it */
static int inside_round(int x, int y, int w, int h, int r)
{
  int cx = x < r ? r - 1 - x : (x >= w - r ? x - (w - r) : -1);
  int cy = y < r ? r - 1 - y : (y >= h - r ? y - (h - r) : -1);
  if (cx < 0 || cy < 0)
    return 1;
  return cx * cx + cy * cy <= (r - 1) * (r - 1) + r / 2;
}

static void card_background(void)
{
  int x, y;
  for (y = 0; y < CARD_H; y++) {
    s_span0[y] = CARD_W;
    s_span1[y] = 0;
    for (x = 0; x < CARD_W; x++) {
      if (!inside_round(x, y, CARD_W, CARD_H, RADIUS))
        continue; /* leave the game visible behind the corners */
      if (x < s_span0[y]) s_span0[y] = (uint16_t)x;
      if (x + 1 > s_span1[y]) s_span1[y] = (uint16_t)(x + 1);
      /* 1-px border: a pixel is border if a neighbour is outside */
      if (!inside_round(x - 1, y, CARD_W, CARD_H, RADIUS) || !inside_round(x + 1, y, CARD_W, CARD_H, RADIUS) ||
          !inside_round(x, y - 1, CARD_W, CARD_H, RADIUS) || !inside_round(x, y + 1, CARD_W, CARD_H, RADIUS) ||
          x == 0 || y == 0 || x == CARD_W - 1 || y == CARD_H - 1)
        pset(CARD_X + x, CARD_Y + y, C_BORDER);
      else
        pset(CARD_X + x, CARD_Y + y, mix(C_BG, C_BG2, CARD_H - y, CARD_H)); /* soft vertical gradient */
    }
  }
}

/* ---------------- text ---------------- */

static const notice_glyph* glyph(const notice_font* f, char c)
{
  unsigned char u = (unsigned char)c;
  if (u < 32 || u > 126)
    u = '?';
  return &f->glyphs[u - 32];
}

static int text_width(const notice_font* f, const char* s, int spacing)
{
  int w = 0;
  for (; *s; s++)
    w += glyph(f, *s)->adv + spacing;
  return w;
}

/* the card's own background colour on screen row sy (same gradient as card_background) */
static uint32_t bg_at(int sy)
{
  return mix(C_BG, C_BG2, CARD_H - (sy - CARD_Y), CARD_H);
}

/* Draws s at (x, y = top of line), anti-aliased against the card background. */
static void draw_text(const notice_font* f, int x, int y, const char* s, uint32_t fg, int spacing)
{
  for (; *s; s++) {
    const notice_glyph* g = glyph(f, *s);
    const uint8_t* bits = f->bits + g->off;
    int i, j, k = 0;
    for (j = 0; j < g->h; j++) {
      for (i = 0; i < g->w; i++, k++) {
        int a = (bits[k >> 1] >> ((k & 1) * 4)) & 15;
        if (a)
          pset(x + g->x + i, y + g->y + j, mix(bg_at(y + g->y + j), fg, a, 15));
      }
    }
    x += g->adv + spacing;
  }
}

/* Cuts s so it fits max_w, adding "..." */
static void fit(const notice_font* f, char* s, int max_w)
{
  int n = (int)strlen(s);
  if (text_width(f, s, 0) <= max_w)
    return;
  while (n > 0) {
    s[--n] = '\0';
    while (n > 0 && s[n - 1] == ' ')
      s[--n] = '\0';
    if (text_width(f, s, 0) + text_width(f, "...", 0) <= max_w)
      break;
  }
  strcat(s, "...");
}

/* ---------------- badge ---------------- */

static void draw_trophy(int x0, int y0)
{
  /* a simple gold cup, 48x48, when there is no badge picture */
  static const char* art[] = {
    "                ",
    "   XXXXXXXXXX   ",
    " XXXXXXXXXXXXXX ",
    "X  XXXXXXXXXX  X",
    "X  XXXXXXXXXX  X",
    " X XXXXXXXXXX X ",
    "  XXXXXXXXXXXX  ",
    "    XXXXXXXX    ",
    "      XXXX      ",
    "       XX       ",
    "       XX       ",
    "     XXXXXX     ",
    "    XXXXXXXX    ",
    "    XXXXXXXX    ",
    "                ",
    "                ",
  };
  int x, y;
  for (y = 0; y < 48; y++)
    for (x = 0; x < 48; x++) {
      char c = art[y / 3][x / 3];
      pset(x0 + x, y0 + y, c == 'X' ? mix(C_GOLD, 0xFFE89A, (47 - y), 47) : C_BADGE_BG);
    }
}

static void draw_badge(uint32_t id)
{
  const uint8_t* px = notice_badge(id);
  int x, y;

  /* frame */
  fill(BADGE_X - 1, BADGE_Y - 1, 50, 1, C_BORDER);
  fill(BADGE_X - 1, BADGE_Y + 48, 50, 1, C_BORDER);
  fill(BADGE_X - 1, BADGE_Y, 1, 48, C_BORDER);
  fill(BADGE_X + 48, BADGE_Y, 1, 48, C_BORDER);

  if (!px) {
    draw_trophy(BADGE_X, BADGE_Y);
    return;
  }
  for (y = 0; y < 48; y++)
    for (x = 0; x < 48; x++, px += 3)
      pset(BADGE_X + x, BADGE_Y + y, ((uint32_t)px[0] << 16) | ((uint32_t)px[1] << 8) | px[2]);
}

/* ---------------- card ---------------- */

static void render_card(const struct notice* n)
{
  char pts[24], title[TEXT_MAX + 4], desc[TEXT_MAX + 4];   /* + 4: fit() adds "..." */

  card_background();
  if (n->info)
    draw_trophy(BADGE_X, BADGE_Y);
  else
    draw_badge(n->id);

  draw_text(&font_label, TEXT_X, CARD_Y + 6, n->label, C_GOLD, 1);
  if (!n->info) {
    sprintf(pts, "+%u PTS", (unsigned)n->points);
    draw_text(&font_label, TEXT_R - text_width(&font_label, pts, 1), CARD_Y + 6, pts, C_GREY, 1);
  }

  strcpy(title, n->title);
  fit(&font_title, title, TEXT_R - TEXT_X);
  draw_text(&font_title, TEXT_X, CARD_Y + 17, title, C_WHITE, 0);

  strcpy(desc, n->desc);
  fit(&font_desc, desc, TEXT_R - TEXT_X);
  draw_text(&font_desc, TEXT_X, CARD_Y + 36, desc, C_GREY, 0);
  s_rendered = 1;
}

static void blit_card(void)
{
  int x, y;
  if (s_fmt == PSP_DISPLAY_PIXEL_FORMAT_8888) {
    for (y = 0; y < CARD_H; y++) {
      volatile uint32_t* dst = (volatile uint32_t*)s_fb + (CARD_Y + y) * s_bw + CARD_X;
      const uint16_t* src = s_card[y];
      int x1 = s_span1[y];
      for (x = s_span0[y]; x < x1; x++) {
        uint32_t c = src[x], r = c >> 11, g = (c >> 5) & 63, b = c & 31;
        dst[x] = 0xFF000000u | (((b << 3) | (b >> 2)) << 16) | (((g << 2) | (g >> 4)) << 8) | ((r << 3) | (r >> 2));
      }
    }
  } else if (s_fmt == PSP_DISPLAY_PIXEL_FORMAT_565) {
    for (y = 0; y < CARD_H; y++) {
      volatile uint16_t* dst = (volatile uint16_t*)s_fb + (CARD_Y + y) * s_bw + CARD_X;
      const uint16_t* src = s_card[y];
      int x1 = s_span1[y];
      for (x = s_span0[y]; x < x1; x++) {
        uint32_t c = src[x];
        dst[x] = (uint16_t)(((c & 31) << 11) | (c & 0x07E0) | (c >> 11)); /* RGB -> BGR */
      }
    }
  } else {
    for (y = 0; y < CARD_H; y++) {
      volatile uint16_t* dst = (volatile uint16_t*)s_fb + (CARD_Y + y) * s_bw + CARD_X;
      const uint16_t* src = s_card[y];
      for (x = s_span0[y]; x < s_span1[y]; x++)
        dst[x] = (uint16_t)from565(src[x]);
    }
  }
}

/* the card and its time-left bar into one frame buffer */
static void set_target(void* top, int bw, int fmt)
{
#ifdef NOTICE_HOST
  s_fb = top;                       /* PC preview (test/render_card.c) */
#else
  s_fb = (void*)(((uint32_t)top & 0x1FFFFFFFu) | 0x40000000u); /* uncached: visible at once */
#endif
  s_bw = bw;
  s_fmt = fmt;
}

static void put_bar(void)
{
  int bar_w = TEXT_R - TEXT_X, filled = bar_w * s_frames_left / SHOW_FRAMES, x;
  uint32_t gold = pack(C_GOLD), track = pack(C_TRACK);
  for (x = 0; x < bar_w; x++) {
    screen_pset(TEXT_X + x, CARD_Y + CARD_H - 7, x < filled ? gold : track);
    screen_pset(TEXT_X + x, CARD_Y + CARD_H - 6, x < filled ? gold : track);
  }
}

/* A few pixels of the card (not the time bar) as they are in the frame buffer
 * right after drawing: later they tell whether a buffer still shows the card. */
#define SIG_N 9
static const uint16_t s_sig_x[SIG_N] = { 20, 180, 340, 20, 180, 340, 20, 180, 340 };
static const uint8_t s_sig_y[SIG_N] = { 10, 10, 10, 30, 30, 30, 46, 46, 46 };
static uint32_t s_sig[SIG_N];
static int s_sig_fmt = -1;

static uint32_t fb_pixel(int x, int y)
{
  if (s_fmt == PSP_DISPLAY_PIXEL_FORMAT_8888)
    return ((volatile uint32_t*)s_fb)[(CARD_Y + y) * s_bw + CARD_X + x];
  return ((volatile uint16_t*)s_fb)[(CARD_Y + y) * s_bw + CARD_X + x];
}

static int card_present(void* top, int bw, int fmt)
{
  int i;
  if (fmt != s_sig_fmt)
    return 0;
  set_target(top, bw, fmt);
  for (i = 0; i < SIG_N; i++)
    if (fb_pixel(s_sig_x[i], s_sig_y[i]) != s_sig[i])
      return 0;
  return 1;
}

static void put_card(void* top, int bw, int fmt)
{
  int i;
  set_target(top, bw, fmt);
  blit_card();
  put_bar();
  for (i = 0; i < SIG_N; i++)
    s_sig[i] = fb_pixel(s_sig_x[i], s_sig_y[i]);
  s_sig_fmt = fmt;
}

/* what happened to the card, for the log (one line per card) */
static struct {
  unsigned hook, hook_busy, vblank_draw, repaired, frames, sync_mask, tops, polled, top_changes, gpu, gpu_put;
  void* top[3];
  int fmt;
} s_st;
static char s_report[240];
static volatile int s_report_ready;

static void stat_top(void* top)
{
  unsigned i;
  for (i = 0; i < s_st.tops && i < 3; i++)
    if (s_st.top[i] == top)
      return;
  if (s_st.tops < 3)
    s_st.top[s_st.tops] = top;
  s_st.tops++;
}

static void stat_finish(void)
{
  if (s_report_ready)
    return;                         /* the last line was not taken yet */
  snprintf(s_report, sizeof(s_report),
           "card: %u vblanks, game frames %u (busy %u, sync mask %u, buffers %u, fmt %d), "
           "drawn at vblank %u, repaired %u, between frames %u, screen moved %u, gpu done %u (put %u)\r\n",
           s_st.frames, s_st.hook, s_st.hook_busy, s_st.sync_mask, s_st.tops, s_st.fmt,
           s_st.vblank_draw, s_st.repaired, s_st.polled, s_st.top_changes, s_st.gpu, s_st.gpu_put);
  s_report_ready = 1;
}

int notice_report(char* out, int n)
{
  if (!s_report_ready)
    return 0;
  strncpy(out, s_report, n - 1);
  out[n - 1] = 0;
  s_report_ready = 0;
  return 1;
}

/* The game hands a finished frame to the display (sceDisplaySetFrameBuf):
 * the card goes on top of it right then, so it is the last thing drawn into
 * that frame and nothing the game draws later can cover or blink it. */
void notice_on_frame(void* top, int bw, int fmt, int sync)
{
  s_hook_age = 0;
  if (s_count == 0 || !s_card || !s_rendered || !top || bw < 480 || bw > 1024)
    return;
  s_st.hook++;
  s_st.sync_mask |= 1u << (sync & 7);
  s_st.fmt = fmt;
  stat_top(top);
  if (!lock_active_card()) {
    s_st.hook_busy++;               /* the vblank check puts it in if it is missing */
    return;
  }
  put_card(top, bw, fmt);
  s_last_top = top;
  unlock_card();
}

/* PS1 (POPS): the emulator redraws the screen by itself, not through the
 * hook. Called often from a fast thread: put the card back as soon as a
 * redraw removed it, instead of once per vblank. */
static void* s_poll_top;

int notice_active(void)
{
  return s_count > 0 && s_card != 0 && s_rendered;
}

void notice_poll(void)
{
  void* top = 0;
  int bw = 0, fmt = 0;

  if (!lock_active_card())
    return;
  sceDisplayGetFrameBuf(&top, &bw, &fmt, PSP_DISPLAY_SETBUF_IMMEDIATE);
  if (top != s_poll_top) {
    s_poll_top = top;
    s_st.top_changes++;
  }
  if (top != 0 && bw >= 480 && bw <= 1024 && !card_present(top, bw, fmt)) {
    s_st.polled++;
    put_card(top, bw, fmt);
    s_last_top = top;
  }
  unlock_card();
}

/* The game waited for the GPU to finish (sceGeDrawSync / sceGeListSync):
 * the screen picture is complete now. If the GPU drew over the card, put
 * it back at once, instead of waiting for the next vblank. */
void notice_after_gpu(void)
{
  void* top = 0;
  int bw = 0, fmt = 0;
#ifndef NOTICE_HOST
  unsigned k1;
#endif

  if (!notice_active())
    return;
  s_st.gpu++;
  if (!lock_active_card())
    return;
#ifndef NOTICE_HOST
  /* we are inside the game's system call: without this the display driver
   * refuses our (kernel) pointers and the card is never put back here */
  k1 = pspSdkSetK1(0);
#endif
  sceDisplayGetFrameBuf(&top, &bw, &fmt, PSP_DISPLAY_SETBUF_IMMEDIATE);
#ifndef NOTICE_HOST
  pspSdkSetK1(k1);
#endif
  if (top != 0 && bw >= 480 && bw <= 1024 && !card_present(top, bw, fmt)) {
    s_st.gpu_put++;
    put_card(top, bw, fmt);
    s_last_top = top;
  }
  unlock_card();
}

int notice_hook_age(void) { return s_hook_age; }

int notice_card_span(int y, int* x0, int* x1)
{
  if (y < 0 || y >= CARD_H || s_span1[y] <= s_span0[y])
    return 0;
  *x0 = s_span0[y];
  *x1 = s_span1[y];
  return 1;
}

void notice_refresh_into(void* top, int bw, int fmt)
{
  if (!lock_active_card())
    return;
  if (!card_present(top, bw, fmt))
    put_card(top, bw, fmt);
  else {
    set_target(top, bw, fmt);
    put_bar();
  }
  unlock_card();
}

void notice_card_rect(int* x, int* y, int* w, int* h)
{
  *x = CARD_X; *y = CARD_Y; *w = CARD_W; *h = CARD_H;
}

void notice_put_into(void* top, int bw, int fmt)
{
  if (!lock_active_card())
    return;
  put_card(top, bw, fmt);
  s_last_top = top;
  unlock_card();
}

void notice_draw(void)
{
  void* top = 0;
  int bw = 0, fmt = 0;

  if (s_hook_age < 1000)
    s_hook_age++;
  if (s_count == 0)
    return;
  if (!lock_card())
    return;                       /* the game is drawing the card right now */

  if (s_card == 0) {
    s_card = (uint16_t (*)[CARD_W])notice_alloc(sizeof(uint16_t) * CARD_W * CARD_H);
    if (s_card == 0) {
      /* no memory right now: drop this notice rather than slow the game */
      s_head = (s_head + 1) % QUEUE_MAX;
      s_count--;
      unlock_card();
      return;
    }
  }

  /* render once per notice (one slow frame), then only copy */
  if (!s_rendered) {
    render_card(&s_queue[s_head]);
    s_need_copy = 1;
  }

  /* Every vblank: the buffer on screen now must show the card. The game
   * normally gets it through the hook; when it did not (the game drew over it
   * later, the hook was busy, or there is no hook), put it in right away. */
  s_st.frames++;
  sceDisplayGetFrameBuf(&top, &bw, &fmt, PSP_DISPLAY_SETBUF_IMMEDIATE);
  if (top != 0 && bw >= 480 && bw <= 1024) {
    if (s_need_copy || !card_present(top, bw, fmt)) {
      if (s_hook_age > 8 || s_need_copy)
        s_st.vblank_draw++;
      else
        s_st.repaired++;
      s_need_copy = 0;
      put_card(top, bw, fmt);
      s_last_top = top;
    } else {
      put_bar();                    /* card intact: only the time bar moves */
    }
  }

  if (--s_frames_left <= 0) {
    s_head = (s_head + 1) % QUEUE_MAX;
    s_count--;
    s_frames_left = SHOW_FRAMES;
    s_rendered = 0;
    stat_finish();
    memset(&s_st, 0, sizeof(s_st));
    s_sig_fmt = -1;
    if (s_count == 0) {
      notice_free(s_card);
      s_card = 0;
    }
  }
  unlock_card();
}
