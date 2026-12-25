/* The screen as an ordinary app, to look at it in an emulator: make -C app test */
#include <pspdisplay.h>
#include <pspkernel.h>
#include <stdio.h>
#include <string.h>
#include "panel.h"

PSP_MODULE_INFO("panel_test", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(256);

static int say(const char* fmt, ...) {
  char b[256];
  va_list ap;
  va_start(ap, fmt);
  int n = x_vsnprintf(b, sizeof(b), fmt, ap);
  va_end(ap);
  SceUID f = sceIoOpen("ms0:/xmb.log", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777);
  if (f >= 0) { sceIoWrite(f, b, n); sceIoClose(f); }
  return n;
}

int main(void) {
  static uint32_t snap[60 * 34];
  for (int y = 0; y < 34; y++) for (int x = 0; x < 60; x++) snap[y * 60 + x] = ((x * 7 + y * 11) % 23 == 0 ? 0xFFFFFF : (0x30 + y * 2) << 16 | (0x40 + x * 2) << 8 | (40 + y * 4)) | 0xFF000000;
  SceUID m = sceKernelAllocPartitionMemory(2, "t", 0, PANEL_MEM, NULL);
  sceDisplaySetMode(0, 480, 272);
  g_panel_log = say;
  for (;;) {
    x_heap(sceKernelGetBlockHeadAddr(m), PANEL_MEM);
    uint32_t t = sceKernelGetSystemTimeLow();
    int r = panel_run(snap);
    say("panel_run %d, %d ms\n", r, (sceKernelGetSystemTimeLow() - t) / 1000);
    sceIoClose(sceIoOpen("ms0:/closed.req", PSP_O_WRONLY | PSP_O_CREAT, 0777));
  }
}
