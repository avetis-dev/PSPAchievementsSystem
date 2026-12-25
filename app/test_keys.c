#include <pspctrl.h>
#include <pspkernel.h>
/* test.txt: one letter a step (UDLRXOS), '.' waits 10 frames, '!' waits for a picture to be taken */
unsigned test_keys(void) {
  static char s[512];
  static int at = -1, wait;
  if (at < 0) { SceUID f = sceIoOpen("ms0:/test.txt", PSP_O_RDONLY, 0); at = 0; if (f >= 0) { sceIoRead(f, s, 511); sceIoClose(f); } }
  if (wait) { wait--; return 0; }
  SceIoStat st;
  if (!s[at]) return 0;
  if (s[at] == '.') { wait = 10; at++; return 0; }
  if (s[at] == '!') {
    static int asked, n;
    char p[32];
    snprintf(p, sizeof(p), "ms0:/shot%d.req", n);
    if (!asked) { SceUID f = sceIoOpen(p, PSP_O_WRONLY | PSP_O_CREAT, 0777); if (f >= 0) sceIoClose(f); asked = 1; }
    else if (sceIoGetstat(p, &st) < 0) { asked = 0; n++; at++; }
    return 0;
  }
  if (s[at] == 'P') {                        /* the power switch */
    extern SceUID g_panel_power;
    sceKernelNotifyCallback(g_panel_power, 0x80000000);
    at++;
    return 0;
  }
  static const char k[] = "UDLRXOS";
  static const unsigned b[] = { PSP_CTRL_UP, PSP_CTRL_DOWN, PSP_CTRL_LEFT, PSP_CTRL_RIGHT, PSP_CTRL_CROSS, PSP_CTRL_CIRCLE, PSP_CTRL_SQUARE };
  const char* p = strchr(k, s[at++]);
  wait = 1;
  return p ? b[p - k] : 0;
}

