/*
 * Draws the unlock card exactly as the plugin does, over a picture, and
 * writes a PPM: the screenshot in the README comes from here.
 *   cc -DNOTICE_HOST -I test/host -I src test/render_card.c src/notice.c src/font_data.c -o render_card
 *   ./render_card background.ppm(480x272, P6) out.ppm badge.rgb(48x48x3) "Title" "Description" points
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "notice.h"

static uint32_t s_screen[512 * 272];
static uint8_t s_badge[48 * 48 * 3];
static int s_have_badge;

int sceDisplayGetFrameBuf(void** top, int* bw, int* fmt, int sync)
{
  (void)sync;
  *top = s_screen; *bw = 512; *fmt = 3; /* 8888 */
  return 0;
}
const uint8_t* notice_badge(uint32_t id) { (void)id; return s_have_badge ? s_badge : 0; }
void* notice_alloc(uint32_t size) { return malloc(size); }
void notice_free(void* p) { free(p); }

int main(int argc, char** argv)
{
  FILE* f;
  int x, y, w, h, max, i;
  if (argc < 7) { fprintf(stderr, "usage: see the top of render_card.c\n"); return 1; }
  f = fopen(argv[1], "rb");
  if (!f || fscanf(f, "P6 %d %d %d", &w, &h, &max) != 3 || w != 480 || h != 272) { fprintf(stderr, "background: 480x272 P6\n"); return 1; }
  fgetc(f);
  for (y = 0; y < 272; y++)
    for (x = 0; x < 480; x++) {
      int r = fgetc(f), g = fgetc(f), b = fgetc(f);
      s_screen[y * 512 + x] = 0xFF000000u | (b << 16) | (g << 8) | r; /* PSP: ABGR */
    }
  fclose(f);
  f = fopen(argv[3], "rb");
  if (f) { s_have_badge = fread(s_badge, 1, sizeof(s_badge), f) == sizeof(s_badge); fclose(f); }

  if (argc > 7)
    notice_push_label(1, (uint32_t)atoi(argv[6]), argv[7], argv[4], argv[5]);
  else
    notice_push(1, (uint32_t)atoi(argv[6]), argv[4], argv[5]);
  for (i = 0; i < 40; i++) notice_draw(); /* a moment into the card's life */

  f = fopen(argv[2], "wb");
  fprintf(f, "P6\n480 272\n255\n");
  for (y = 0; y < 272; y++)
    for (x = 0; x < 480; x++) {
      uint32_t p = s_screen[y * 512 + x];
      fputc(p & 0xFF, f); fputc((p >> 8) & 0xFF, f); fputc((p >> 16) & 0xFF, f);
    }
  fclose(f);
  return 0;
}
