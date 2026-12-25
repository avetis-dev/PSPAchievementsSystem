/* Loads the finished xmb.prx the way the system does: make -C app -f Makefile.test TEST=load */
#include <pspkernel.h>
#include <string.h>
PSP_MODULE_INFO("load_test", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(256);
int main(void) {
  char path[] = "ms0:/SEPLUGINS/pspforxerabora/xmb.prx", b[96];
  int st = -1;
  SceUID m = sceKernelLoadModule(path, 0, NULL);
  int r = m >= 0 ? sceKernelStartModule(m, sizeof(path), path, &st, NULL) : -1;
  sceKernelDelayThread(1000000);
  snprintf(b, sizeof(b), "load %x start %x\n", m, r);
  SceUID f = sceIoOpen("ms0:/load.log", PSP_O_WRONLY | PSP_O_CREAT, 0777);
  sceIoWrite(f, b, strlen(b));
  sceIoClose(f);
  sceIoClose(sceIoOpen("ms0:/shot0.req", PSP_O_WRONLY | PSP_O_CREAT, 0777));
  sceKernelSleepThread();
  return 0;
}
