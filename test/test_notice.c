/* PC test of the card queue and of mem_load.h:
 * gcc -DNOTICE_HOST -I test/host -I src test/test_notice.c src/notice.c src/font_data.c && ./a.out */
#include "notice.h"
#include "mem_load.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t A[512 * 272];
int sceDisplayGetFrameBuf(void** top, int* bw, int* fmt, int sync)
{ (void)sync; *top = A; *bw = 512; *fmt = 3; return 0; }
static uint32_t asked[64];
static int n_asked;
const uint8_t* notice_badge(uint32_t id) { asked[n_asked++ & 63] = id; return 0; }
void* notice_alloc(uint32_t n) { return malloc(n); }
void notice_free(void* p) { free(p); }

int main(void)
{
  int i, n, a;
  char big[400];
  uint8_t m[32];

  /* a full queue: an information card must not turn the last achievement into one */
  for (i = 0; i < 40; i++)
    notice_push(100 + i, 5, "Title", "Desc");
  n = notice_count();
  assert(n >= 4 && n < 40);
  notice_push_info("INFO", "Info", "Info");
  assert(notice_count() == n);
  for (i = 0; notice_count(); i++) {
    notice_draw();
    notice_on_frame(A, 512, 3, 1);
    notice_after_gpu();
  }
  assert(n_asked == n);                      /* every one was drawn as an achievement... */
  for (i = 0; i < n; i++)
    assert(asked[i] == (uint32_t)(100 + i)); /* ...in order */
  notice_on_frame(A, 512, 3, 1);             /* no card: nothing happens */
  notice_poll();

  /* long texts are cut inside their buffers (run with -fsanitize=address) */
  for (n = 1; n < 200; n++)
    for (a = 0; a < 3; a++) {
      memset(big, "iWm"[a], n);
      big[n] = 0;
      notice_push(1, 4000000000u, big, big);
      while (notice_count())
        notice_draw();
    }

  /* mem_load: the same as reading byte by byte, at every alignment */
  for (i = 0; i < 32; i++)
    m[i] = (uint8_t)(i * 37 + 200);
  for (i = 0; i < 24; i++)
    for (n = 1; n <= 4; n++) {
      uint32_t want = 0;
      for (a = 0; a < n; a++)
        want |= (uint32_t)m[i + a] << (8 * a);
      assert(mem_load(m + i, n) == want);
    }
  printf("notice queue and mem_load: all tests passed\n");
  return 0;
}
