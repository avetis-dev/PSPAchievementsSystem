/* A pretend vsh_module for xmb.c: make -C app -f Makefile.test TEST=xmb */
#define module_start plugin_start
#define sctrlHENSetStartModuleHandler fake_handler
#define sctrlFlushCache fake_flush
#include <pspkernel.h>
#undef PSP_MODULE_INFO
#define PSP_MODULE_INFO(a, b, c, d) extern int none
#include "xmb.c"
#undef PSP_MODULE_INFO
#define PSP_MODULE_INFO(name, attributes, major_version, minor_version) __asm__ (".set push\n.section .lib.ent.top, \"a\", @progbits\n.align 2\n.word 0\n__lib_ent_top:\n.section .lib.ent.btm, \"a\", @progbits\n.align 2\n__lib_ent_bottom:\n.word 0\n.section .lib.stub.top, \"a\", @progbits\n.align 2\n.word 0\n__lib_stub_top:\n.section .lib.stub.btm, \"a\", @progbits\n.align 2\n__lib_stub_bottom:\n.word 0\n.set pop\n.text\n"); extern char __lib_ent_top[], __lib_ent_bottom[], __lib_stub_top[], __lib_stub_bottom[]; extern char _gp[]; SceModuleInfo module_info __attribute__((section(".rodata.sceModuleInfo"), aligned(16), unused)) = { attributes, { minor_version, major_version }, name, 0, _gp, __lib_ent_top, __lib_ent_bottom, __lib_stub_top, __lib_stub_bottom }
PSP_MODULE_INFO("xmb_test", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(256);

static STMOD_HANDLER handler;
STMOD_HANDLER fake_handler(STMOD_HANDLER h) { handler = h; return NULL; }
void fake_flush(void) { sceKernelDcacheWritebackAll(); sceKernelIcacheInvalidateAll(); }

static int added, ran;
static char names[4][40];
static int real_add(void* a, int c, vsh_item* i) { strcpy(names[added++], i->text); return 7; }
static int real_exec(int a, int b) { ran++; return 9; }
static const uint16_t other[] = { 'x', 0 };
static const uint16_t* real_text(void* a, const char* n) { return other; }
static int ark_exec(int a, int b) { return real_exec(a, b); }

static uint32_t code[2048];
static uint32_t stub[4];
static unsigned nids[2] = { 0x11111111, 0x3874A5F8 };

int main(void) {
  int ok = 1;
#define CHECK(c) do { if (!(c)) { ok = 0; say("FAILED: %s\n", #c); } } while (0)
  code[100] = 0x00063100; code[103] = jump(3, real_add);
  code[500] = 0x3A14000F; code[500 - 27] = jump(3, real_exec); code[900] = jump(3, real_exec);
  stub[0] = 0x03E00008; stub[2] = jump(2, real_text);
  SceLibraryStubTable t = { "scePaf", { 0x11, 0 }, 9, 5, 0, 2, nids, stub };
  static char names_in_vsh[64] __attribute__((aligned(4)));
  strcpy(names_in_vsh + 5, s_their_icons);
  SceModule m;
  memset(&m, 0, sizeof(m));
  strcpy(m.modname, "vsh_module");
  m.text_addr = (uint32_t)code; m.text_size = sizeof(code); m.stub_top = &t; m.stub_size = 20;
  char path[] = "ms0:/SEPLUGINS/pspforxerabora/xmb.prx";
  CHECK(plugin_start(sizeof(path), path) == 0);
  SceIoStat st;
  CHECK(sceIoGetstat("ms0:/SEPLUGINS/pspforxerabora/xmb.boot", &st) >= 0);
  CHECK(s_cup == 1);
  handler(&m);
  SceModule paf;
  memset(&paf, 0, sizeof(paf));
  strcpy(paf.modname, "scePaf_Module");
  paf.text_addr = (uint32_t)names_in_vsh; paf.text_size = 32; paf.data_size = 32;
  handler(&paf);
  CHECK(s_cup == 2 && !strcmp(names_in_vsh + 5, s_our_icons));
  CHECK(s_patched && s_add == real_add && target((uint32_t)&code[103]) == (uint32_t)my_add);
  /* ARK comes after us and takes the calls for itself */
  code[500 - 27] = code[900] = jump(3, ark_exec);
  vsh_item it;
  memset(&it, 0, sizeof(it));
  strcpy(it.text, "msgtop_game_savedata");
  int (*add)(void*, int, vsh_item*) = (void*)target((uint32_t)&code[103]);
  CHECK(add(0, 5, &it) == 7 && added == 2 && !strcmp(names[0], ITEM_NAME) && !strcmp(names[1], "msgtop_game_savedata"));
  CHECK(add(0, 5, &it) == 7 && added == 3);
  CHECK(target((uint32_t)&code[900]) == (uint32_t)my_exec && s_exec == ark_exec);
  const uint16_t* (*txt)(void*, const char*) = (void*)target((uint32_t)&stub[2]);
  CHECK(txt(0, ITEM_NAME)[0] == 'A' && txt(0, "msg_x") == other);
  int (*ex)(int, int) = (void*)target((uint32_t)&code[900]);
  CHECK(ex(2, 5) == 9 && ran == 1);
  static uint32_t __attribute__((aligned(64))) fb[512 * 272];
  for (int y = 0; y < 272; y++) for (int x = 0; x < 512; x++) fb[y * 512 + x] = (x + y) % 40 < 3 ? 0xFFFFFFFF : 0xFF000000 | (150 - y / 3) << 16 | (60 + x / 8) << 8 | 30;
  sceKernelDcacheWritebackAll();
  sceDisplaySetMode(0, 480, 272);
  sceDisplaySetFrameBuf(fb, 512, 3, 1);
  sceDisplayWaitVblankStart();
  ex(s_item.action, s_item.action_arg);
  sceKernelDelayThread(5000000);
  int free0 = sceKernelTotalFreeMemSize();
  for (int i = 0; i < 2; i++) CHECK(ex(s_item.action, s_item.action_arg) == 0);
  CHECK(ran == 1 && free0 == sceKernelTotalFreeMemSize());
  void* top; int w, f;
  sceDisplayGetFrameBuf(&top, &w, &f, 1);
  CHECK(((uint32_t)top & 0x0FFFFFFF) == ((uint32_t)fb & 0x0FFFFFFF) && w == 512 && f == 3);
  sceKernelDelayThread(5000000);
  CHECK(sceIoGetstat("ms0:/SEPLUGINS/pspforxerabora/xmb.boot", &st) < 0);
  /* a start that did not get through */
  say("so far %s\n", ok ? "OK" : "FAILED");
  sceIoRename("ms0:/SEPLUGINS/pspforxerabora/xmb.log", "ms0:/SEPLUGINS/pspforxerabora/xmb1.log");
  s_added = 0;
  for (int i = 0; i < 3; i++) CHECK(plugin_start(sizeof(path), path) == 0);
  CHECK(plugin_start(sizeof(path), path) == 1 && plugin_start(sizeof(path), path) == 0);
  say("%s\n", ok ? "ALL OK" : "SOMETHING FAILED");
  sceIoClose(sceIoOpen("ms0:/shot9.req", PSP_O_WRONLY | PSP_O_CREAT, 0777));
  sceKernelSleepThread();
  return 0;
}
