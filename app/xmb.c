/* Achievements in the XMB: an item in the Game column that opens the achievements screen over
 * the XMB, without leaving it. A plugin of its own, for the vsh line of PLUGINS.TXT.
 *
 * The XMB (vsh_module) is patched in three places, found by what the code looks like:
 *   where it adds an item to a column, where it starts what an item stands for, and where it
 *   looks up an item's name. ARK's own XmbControl does the same; whoever comes second calls the
 *   first. If anything looks different from what is expected, nothing is patched. */
#include <pspdisplay.h>
#include <pspkernel.h>
#include <pspsdk.h>
#include <psploadcore.h>
#include <pspsuspend.h>
#include <systemctrl.h>
#include <string.h>

#include "icon.h"
#include "panel.h"

PSP_MODULE_INFO("pspx_xmb", 0x0007, 1, 0);

#define W32(a) (*(volatile uint32_t*)(a))
#define ITEM_NAME "pspx_achievements"
#define ITEM_ARG  0x58524131

typedef struct {
  int id, relocate, action, action_arg;
  void* context;
  char* subtitle;
  int unk;
  char play_sound, memstick, umd_icon, image[4], image_shadow[4], image_glow[4], text[37];
} vsh_item;

static int (*s_add)(void* a0, int column, vsh_item* item);
static int (*s_exec)(int action, int arg);
static const uint16_t* (*s_text)(void* a0, const char* name);
static STMOD_HANDLER s_before;

static uint32_t s_vsh, s_vsh_end, s_vsh_all, s_add_at, s_exec_at, s_text_at;
static int s_patched, s_added, s_dead;
static vsh_item s_item __attribute__((aligned(16)));
static char s_dir[96] = "ms0:/SEPLUGINS/pspforxerabora";
static const uint16_t s_title[] = { 'A','c','h','i','e','v','e','m','e','n','t','s',0 };

/* ---- the log ---- */

static int say(const char* fmt, ...) {
  char b[256], p[128];
  va_list ap;
  va_start(ap, fmt);
  int n = x_vsnprintf(b, sizeof(b), fmt, ap);
  va_end(ap);
  if (n > (int)sizeof(b) - 1) n = sizeof(b) - 1;
  snprintf(p, sizeof(p), "%s/xmb.log", s_dir);
  SceUID f = sceIoOpen(p, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777);
  if (f >= 0) { sceIoWrite(f, b, n); sceIoClose(f); }
  return n;
}

/* ---- the screen ---- */

static uint32_t s_snap[60 * 34];

static void snapshot(void) {
  void* top = NULL;
  int width = 0, format = 0;
  for (int i = 0; i < 60 * 34; i++) s_snap[i] = 0xFF604030;
  sceDisplayGetFrameBuf(&top, &width, &format, PSP_DISPLAY_SETBUF_IMMEDIATE);
  if (!top || width < 480) return;
  uint32_t a = (uint32_t)top | 0x40000000;
  for (int y = 0; y < 34; y++)
    for (int x = 0; x < 60; x++) {
      uint32_t r = 0, g = 0, b = 0;
      for (int k = 0; k < 4; k++) {
        int o = (y * 8 + 1 + (k >> 1) * 4) * width + x * 8 + 1 + (k & 1) * 4;
        if (format == PSP_DISPLAY_PIXEL_FORMAT_8888) {
          uint32_t p = ((volatile uint32_t*)a)[o];
          r += p & 255; g += p >> 8 & 255; b += p >> 16 & 255;
        } else {
          uint32_t p = ((volatile uint16_t*)a)[o];
          if (format == PSP_DISPLAY_PIXEL_FORMAT_565) { r += (p & 31) << 3; g += (p >> 5 & 63) << 2; b += (p >> 11) << 3; }
          else if (format == PSP_DISPLAY_PIXEL_FORMAT_5551) { r += (p & 31) << 3; g += (p >> 5 & 31) << 3; b += (p >> 10 & 31) << 3; }
          else { r += (p & 15) << 4; g += (p >> 4 & 15) << 4; b += (p >> 8 & 15) << 4; }
        }
      }
      s_snap[y * 60 + x] = r >> 2 | g >> 2 << 8 | b >> 2 << 16 | 0xFF000000;
    }
}

static int screen_thread(SceSize args, void* argp) {
  pspSdkDisableFPUExceptions();
  int r = panel_run(s_snap);
  sceKernelExitThread(r);
  return 0;
}

/* The memory of xio.c has one user at a time: the screen, or the making of the cup. */
static volatile int s_heap_used;

static void heap_take(void) {
  for (;;) {
    int i = sceKernelCpuSuspendIntr();
    int was = s_heap_used;
    s_heap_used = 1;
    sceKernelCpuResumeIntr(i);
    if (!was) return;
    sceKernelDelayThread(20000);
  }
}

/* Runs in the XMB's main thread: the XMB stands still meanwhile and goes on afterwards. */
static void show_screen(void) {
  void *old = NULL, *block = NULL;
  int width = 0, format = 0, vol = 0, status = 0;
  if (s_dead) return;
  sceDisplayGetFrameBuf(&old, &width, &format, PSP_DISPLAY_SETBUF_IMMEDIATE);
  snapshot();

  uint32_t size = sceKernelMaxFreeMemSize();
  say("open: %d KB in one piece, %d KB in all; display %x %d %d\n", size >> 10, sceKernelTotalFreeMemSize() >> 10, (uint32_t)old, width, format);
  if (size > PANEL_MEM) size = PANEL_MEM;
  SceUID mem = size > 2100 * 1024 ? sceKernelAllocPartitionMemory(2, "pspx_xmb", PSP_SMEM_High, size, NULL) : -1;
  if (mem >= 0) block = sceKernelGetBlockHeadAddr(mem);
  else {
    int vsize = 0;
    int r = sceKernelVolatileMemTryLock(0, &block, &vsize);
    say("open: the system's 4 MB: %x, %d KB\n", r, vsize >> 10);
    if (r != 0 || vsize < 2100 * 1024) { if (!r) sceKernelVolatileMemUnlock(0); return; }
    vol = 1;
    size = vsize;
  }
  x_heap(block, size);
  g_panel_quit = 0;
  g_panel_log = say;

  SceUID th = sceKernelCreateThread("pspx_screen", screen_thread, 0x20, 0x8000, 0, NULL);
  if (th >= 0 && sceKernelStartThread(th, 0, NULL) >= 0) {
    uint32_t beat = g_panel_beat;
    for (int still = 0;;) {
      SceUInt t = 500000;
      if (sceKernelWaitThreadEndCB(th, &t) >= 0) break;     /* CB: the XMB still hears of the power switch */
      still = g_panel_beat == beat ? still + 1 : 0;
      beat = g_panel_beat;
      if (still == 30) g_panel_quit = 1;          /* 15 seconds without a sign of life */
      if (still == 36) {
        sceKernelTerminateThread(th);
        s_dead = 1;                               /* its memory stays: something may still use it */
        break;
      }
    }
    status = sceKernelGetThreadExitStatus(th);
  }
  if (th >= 0) sceKernelDeleteThread(th);
  sceDisplaySetFrameBuf(old, width, format, PSP_DISPLAY_SETBUF_NEXTFRAME);
  sceDisplayWaitVblankStart();
  if (!s_dead) {
    x_heap(NULL, 0);
    if (vol) sceKernelVolatileMemUnlock(0); else sceKernelFreePartitionMemory(mem);
  }
  say("closed: %x%s\n", status, s_dead ? ", it hung" : "");
}

static void open_screen(void) {
  if (s_dead) return;
  heap_take();
  show_screen();
  if (!s_dead) s_heap_used = 0;
}

/* ---- the XMB's three places ---- */

static int is_jal(uint32_t a) { return W32(a) >> 26 == 3; }
static uint32_t target(uint32_t a) { return (W32(a) & 0x03FFFFFF) << 2 | (a & 0xF0000000); }
static uint32_t jump(int op, const void* f) { return (uint32_t)op << 26 | ((uint32_t)f >> 2 & 0x03FFFFFF); }

static int my_exec(int action, int arg) {
  if (arg == ITEM_ARG) {
    open_screen();
    return 0;
  }
  return s_exec(action, arg);
}

static const uint16_t* my_text(void* a0, const char* name) {
  if (name && !strcmp(name, ITEM_NAME)) return s_title;
  return s_text(a0, name);
}

/* All calls to what the known place calls now go to us; it is called by us. Done again when
 * somebody else has patched the place in the meantime. */
static void hook_exec_and_text(void) {
  if (is_jal(s_exec_at) && target(s_exec_at) != (uint32_t)my_exec) {
    uint32_t t = target(s_exec_at);
    s_exec = (void*)t;
    for (uint32_t a = s_vsh; a < s_vsh_end; a += 4) if (is_jal(a) && target(a) == t) W32(a) = jump(3, my_exec);
  }
  if (W32(s_text_at) >> 26 == 2 && target(s_text_at) != (uint32_t)my_text) {
    s_text = (void*)target(s_text_at);
    W32(s_text_at) = jump(2, my_text);
  }
  sctrlFlushCache();
}

static int s_cup;

static int my_add(void* a0, int column, vsh_item* item) {
  if (!s_added && item && (!strcmp(item->text, "msgtop_game_savedata") || !strcmp(item->text, "msgtop_game_gamedl"))) {
    s_added = 1;
    hook_exec_and_text();
    if (target(s_exec_at) == (uint32_t)my_exec && target(s_text_at) == (uint32_t)my_text) {
      memcpy(&s_item, item, sizeof(s_item));
      s_item.id = 86;
      s_item.action_arg = ITEM_ARG;
      s_item.context = NULL;
      s_item.subtitle = NULL;
      s_item.play_sound = 1;
      strcpy(s_item.text, ITEM_NAME);
      if (s_cup == 2) {
        memcpy(s_item.image, "FW\0", 4);
        memcpy(s_item.image_shadow, "GA\0", 4);
        memcpy(s_item.image_glow, "GE\0", 4);
      }
      s_add(a0, column, &s_item);
      s_added = 2;
    }
  }
  return s_add(a0, column, item);
}

static void patch_vsh(SceModule* mod) {
  s_vsh = mod->text_addr;
  s_vsh_end = s_vsh + mod->text_size;
  s_vsh_all = s_vsh_end + mod->data_size;
  for (uint32_t a = s_vsh + 0x80; a < s_vsh_end - 0x80; a += 4) {
    uint32_t w = W32(a);
    if (w == 0x00063100 && is_jal(a + 12) && !s_add_at) s_add_at = a + 12;
    else if (w == 0x3A14000F && is_jal(a - 108) && !s_exec_at) s_exec_at = a - 108;
  }
  for (uint8_t *p = mod->stub_top, *e = p + mod->stub_size; p < e;) {
    SceLibraryStubTable* t = (SceLibraryStubTable*)p;
    if (!t->len) break;
    if (t->libname && !strcmp(t->libname, "scePaf"))
      for (int i = 0; i < t->stubcount; i++) if (t->nidtable[i] == 0x3874A5F8) s_text_at = (uint32_t)t->stubtable + i * 8;
    p += t->len * 4;
  }
  if (!s_add_at || !s_exec_at || !s_text_at || W32(s_text_at) >> 26 != 2) return;
  s_add = (void*)target(s_add_at);
  W32(s_add_at) = jump(3, my_add);
  sctrlFlushCache();
  s_patched = 1;
}

/* ---- the cup ---- */

/* The XMB loads its icons from this file; ours is a copy with the cup in it (icon.c). Both names
 * have the same length, so one can be written over the other. */
static const char s_their_icons[] = "flash0:/vsh/resource/topmenu_icon.rco";
static const char s_our_icons[] = "ms0:/SEPLUGINS/pspforxerabora/cup.rco";
_Static_assert(sizeof(s_their_icons) == sizeof(s_our_icons), "the names must be equally long");

static int s_cup;                     /* 1 = the copy is there and may be used, 2 = the XMB uses it */
static int s_cup_after_trouble;       /* the last start with the cup did not get through */
static uint32_t s_cup_at;
static SceUID (*s_open)(const char*, int, SceMode) = sceIoOpen;

static int cup_build(void) {
  char to[128];
  uint32_t size = 1024 * 1024;
  SceUID m = sceKernelAllocPartitionMemory(2, "pspx_cup", PSP_SMEM_High, size, NULL);
  if (m < 0) return m;
  heap_take();
  x_heap(sceKernelGetBlockHeadAddr(m), size);
  snprintf(to, sizeof(to), "%s/cup.rco", s_dir);
  int r = icon_build(s_their_icons, to);
  x_heap(NULL, 0);
  s_heap_used = 0;
  sceKernelFreePartitionMemory(m);
  return r;
}

static SceUID my_open(const char* path, int flags, SceMode mode) {
  if (path && !strcmp(path, s_their_icons)) { s_cup = 2; path = s_our_icons; }
  return s_open(path, flags, mode);
}

/* The name is in one of the XMB's modules; if it is not (another firmware), the module's own way to
 * open files goes through us. */
static void cup_use(SceModule* mod) {
  uint32_t end = mod->text_addr + mod->text_size + mod->data_size - sizeof(s_their_icons);
  if (!s_cup) return;
  for (uint32_t a = mod->text_addr; a < end; a++)
    if (*(char*)a == 'f' && !memcmp((void*)a, s_their_icons, sizeof(s_their_icons))) {
      memcpy((void*)a, s_our_icons, sizeof(s_our_icons));
      s_cup = 2;
      s_cup_at = a;
    }
  if (s_cup != 2)
    for (uint8_t *p = mod->stub_top, *e = p + mod->stub_size; p < e;) {
      SceLibraryStubTable* t = (SceLibraryStubTable*)p;
      if (!t->len) break;
      if (t->libname && !strcmp(t->libname, "IoFileMgrForUser"))
        for (int i = 0; i < t->stubcount; i++)
          if (t->nidtable[i] == 0x109F50BC) {
            uint32_t at = (uint32_t)t->stubtable + i * 8;
            W32(at) = jump(2, my_open);
            W32(at + 4) = 0;
          }
      p += t->len * 4;
    }
  sctrlFlushCache();
}

static int on_module(SceModule* mod) {
  if (!strcmp(mod->modname, "scePaf_Module")) cup_use(mod);
  else if (!s_vsh && !strcmp(mod->modname, "vsh_module")) {
    cup_use(mod);
    patch_vsh(mod);
  }
  return s_before ? s_before(mod) : 0;
}

/* ---- start ---- */

/* xmb.boot is there while the XMB starts. It grows by a letter a start; after three starts
 * that did not get through the plugin stays away once. */
static int boot_thread(SceSize args, void* argp) {
  char p[128];
  for (int i = 0; i < 80 && !s_added; i++) sceKernelDelayThread(250000);
  sceKernelDelayThread(2000000);
  snprintf(p, sizeof(p), "%s/xmb.boot", s_dir);
  sceIoRemove(p);
  say("vsh_module %x; add %x -> %x, start %x -> %x, name %x -> %x; patched %d, item %d\n", s_vsh, s_add_at, (uint32_t)s_add, s_exec_at,
      (uint32_t)s_exec, s_text_at, (uint32_t)s_text, s_patched, s_added);
  if (s_cup_after_trouble && s_added == 2) {
    /* without the cup it works: so the cup it was. Deleting cup.bad gives it another chance. */
    char bad[128];
    snprintf(p, sizeof(p), "%s/cup.rco", s_dir);
    snprintf(bad, sizeof(bad), "%s/cup.bad", s_dir);
    sceIoRename(p, bad);
    say("cup: the last start with it did not get through, it is put away\n");
  } else if (s_cup) {
    say("cup: %s, name at %x\n", s_cup == 2 ? "in use" : "the XMB did not ask for it", s_cup_at);
    int r = cup_build();                  /* another theme since then? The next start has the new copy */
    if (r) say("cup: made again: %d\n", r);
  }
  static const char* const old[2] = { "topmenu_icon.rco", "topmenu_plugin.rco" };
  for (int i = 0; i < 2; i++) { snprintf(p, sizeof(p), "%s/%s", s_dir, old[i]); sceIoRemove(p); }   /* copies test 3 made */
  sceKernelExitDeleteThread(0);
  return 0;
}

int module_start(SceSize args, void* argp) {
  char p[128];
  SceIoStat st;
  if (args > 0 && argp && strchr(argp, '/')) {
    snprintf(s_dir, sizeof(s_dir), "%s", (const char*)argp);
    *strrchr(s_dir, '/') = 0;
  }
  snprintf(p, sizeof(p), "%s/xmb.log", s_dir);
  sceIoRemove(p);
  say("=== Achievements in the XMB, 1.3.0-beta1, firmware %x\n", sceKernelDevkitVersion());
  snprintf(p, sizeof(p), "%s/xmb.boot", s_dir);
  memset(&st, 0, sizeof(st));
  if (sceIoGetstat(p, &st) >= 0 && st.st_size >= 3) {
    sceIoRemove(p);
    say("three starts did not get through: staying away this time\n");
    return 1;
  }
  int trouble = st.st_size > 0;
  SceUID f = sceIoOpen(p, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777);
  if (f >= 0) { sceIoWrite(f, "x", 1); sceIoClose(f); }
  if (!strcmp(s_dir, "ms0:/SEPLUGINS/pspforxerabora")) {
    SceIoStat c;
    int here = sceIoGetstat(s_our_icons, &c) >= 0;
    if (trouble) s_cup_after_trouble = here;
    else if (here) s_cup = 1;
    else if (sceIoGetstat("ms0:/SEPLUGINS/pspforxerabora/cup.bad", &c) < 0) {
      int r = cup_build();
      say("cup: made: %d\n", r);
      s_cup = r >= 0;
    }
  }
  s_before = sctrlHENSetStartModuleHandler(on_module);
  SceUID th = sceKernelCreateThread("pspx_boot", boot_thread, 0x60, 0x2000, 0, NULL);
  if (th >= 0) sceKernelStartThread(th, 0, NULL);
  return 0;
}
