/* build: gcc -DNOTICE_HOST -I test/host -I src test/card_sim.c src/notice.c src/font_data.c -o card_sim; run: ./card_sim 0|1|2|3|4 */
/* 3: single-buffer game with the GPU hook, 4: the same without it */
/* host simulation: double-buffered game, hook on each swap; sometimes the game
 * paints over the shown buffer after the swap (what GTA may do) */
#include "notice.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
static uint32_t A[512 * 272], B[512 * 272];
static void* shown = A;
int sceDisplayGetFrameBuf(void** top, int* bw, int* fmt, int sync)
{ (void)sync; *top = shown; *bw = 512; *fmt = 3; return 0; }
const uint8_t* notice_badge(uint32_t id) { (void)id; return 0; }
void* notice_alloc(uint32_t n) { return malloc(n); }
void notice_free(void* p) { free(p); }
static int has_card(void* buf) { return ((uint32_t*)buf)[(8 + 30) * 512 + 56 + 180] != 0x00123456; }
int main(int argc, char** argv)
{
  int mode = atoi(argv[1]), v, missing = 0;
  char line[240];
  notice_push(1, 10, "Title", "Description");
  for (v = 0; v < 260; v++) {
    void* back = shown == A ? B : A;
    if (mode >= 3) {                         /* one buffer, never flipped: the GPU redraws it */
      if (v % 2 == 0) {
        for (int i = 0; i < 512 * 272; i++) ((uint32_t*)shown)[i] = 0x00123456;
        if (mode == 3) notice_after_gpu();    /* game waits for the GPU: sceGeDrawSync hook */
      }
      if (v > 2 && v < 235 && !has_card(shown)) missing++;   /* the screen is read here */
      notice_draw();
      if (notice_report(line, sizeof line)) printf("%s", line);
      continue;
    }
    if (v % 2 == 0) {                        /* 30 fps game: new frame every 2nd vblank */
      for (int i = 0; i < 512 * 272; i++) ((uint32_t*)back)[i] = 0x00123456;
      if (mode != 2) notice_on_frame(back, 512, 3, 1);  /* mode 2: no hook */
      shown = back;
      if (mode == 1 && v % 4 == 0)            /* game paints over the shown frame */
        for (int i = 0; i < 512 * 272; i++) ((uint32_t*)shown)[i] = 0x00123456;
    }
    notice_draw();                            /* our thread at vblank */
    if (v > 2 && v < 235 && !has_card(shown)) missing++;
    if (notice_report(line, sizeof line)) printf("%s", line);
  }
  printf("mode %d: vblanks without the card on screen: %d\n", mode, missing);
  return 0;
}
