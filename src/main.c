/*
 * PSP for xeRAbora: RetroAchievements on a real PSP through the xeRAbora client
 *
 * GAME plugin for custom firmware (ARK-4/5, PRO, ME).
 *  1. computes the RetroAchievements hash of the running game
 *  2. opens a USB channel to the Mac (usbhostfs.prx, channel 4)
 *  3. sends HELO (serial + hash); the Mac bridge asks the xeRAbora client
 *     for the watch list and sends it back
 *  4. every vblank: reads the watched addresses and sends a SNAP frame;
 *     the bridge turns it into xeRAbora RA15 telemetry
 *
 *  5. offline: with no Mac for 5 s and a watch list cached from an earlier
 *     session, records the snapshots to ms0:/SEPLUGINS/pspforxerabora/rec/; at the
 *     next connection the files are copied to the Mac (host0:/recordings/)
 *     and the bridge replays them into the xeRAbora client
 *
 * Log: ms0:/SEPLUGINS/pspforxerabora/log.txt
 */
#include <pspsdk.h>
#include <pspkernel.h>
#include <pspinit.h>
#include <pspiofilemgr.h>
#include <pspdisplay.h>
#include <pspge.h>
#include <pspsysmem_kernel.h>
#include <psputilsforkernel.h>
#include <psprtc.h>
#include <systemctrl.h>
#include <string.h>
#include <math.h>
#include <stdio.h>

#include "ra_hash.h"
#include "ra_hash_ps1.h"
#include "usb_link.h"
#include "agent.h"
#include "notice.h"
#include "record.h"
#include "offline_ach.h"
#include "psp_libc.h"
#include "mem_load.h"

PSP_MODULE_INFO("PSPforxeRAbora", 0x1007, 1, 0);

#define VERSION_STR "1.2.3b"

#define DISC_SFO   "disc0:/PSP_GAME/PARAM.SFO"
#define DISC_EBOOT "disc0:/PSP_GAME/SYSDIR/EBOOT.BIN"

#define PRIO_STREAM 0x18  /* while streaming: wake right at vblank (mostly asleep) */
#define PRIO_NORMAL 0x40  /* otherwise: below the game */

static char s_log[2048];
static int  s_log_len;
static char s_title[128], s_serial[32], s_version[16], s_hash[33];
static char s_line[256];
static uint8_t s_rx[1024];
/* Readable memory, in RA addresses (RA 0 = PSP 0x08000000): user RAM only,
 * [0x00800000, 0x02000000) = PSP 0x08800000..0x09FFFFFF.
 * Kernel RAM (RA below 0x00800000) must NOT be read through 0x08xxxxxx: on
 * real hardware that powers the console off (found with 0.3.3: a null
 * pointer + 0x350 -> PSP 0x08000350). PPSSPP returns zeros there, and so do
 * we: the read counts as "outside memory" and the client answers zeros. */
#define USER_RAM_START 0x00800000u
static const uint32_t s_mem_end = 0x02000000u;
static uint32_t s_rejected;

/* PS1 games (POPS): the 2 MB of PS1 RAM are at PSP 0x09800000
 * (found on a PSP-3000 with ARK-5: tools/popstest/README.md). */
#define PS1_RAM      0x09800000u
#define PS1_RAM_SIZE 0x00200000u
static int s_ps1;
static ra_ps1_info s_ps1_info;
static uint8_t s_tx[4096] __attribute__((aligned(64))); /* header + payload in one USB write */

/* ---------------- our folder ----------------
 * ms0:/SEPLUGINS/pspforxerabora, or the same on ef0: (the PSP Go's internal
 * storage) when the plugin is only there. */
static char s_dir[] = "ms0:/SEPLUGINS/pspforxerabora";

static int file_exists(const char* path)
{
  SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
  if (fd < 0)
    return 0;
  sceIoClose(fd);
  return 1;
}

static void find_dir(void)
{
  if (!file_exists("ms0:/SEPLUGINS/pspforxerabora/pspforxerabora.prx") &&
      file_exists("ef0:/SEPLUGINS/pspforxerabora/pspforxerabora.prx"))
    memcpy(s_dir, "ef0", 3);
}

/* an option: an empty file with this name in our folder */
static int option(const char* name)
{
  char path[96];
  sprintf(path, "%s/%s", s_dir, name);
  return file_exists(path);
}

/* ---------------- log file ---------------- */

static SceUID s_log_sema = -1;   /* one log write at a time */

static void log_str(const char* s)
{
  unsigned intr = pspSdkDisableInterrupts();   /* several threads write log lines */
  while (*s && s_log_len < (int)sizeof(s_log) - 1)
    s_log[s_log_len++] = *s++;
  s_log[s_log_len] = '\0';
  pspSdkEnableInterrupts(intr);
}

static void log_line(const char* key, const char* value)
{
  log_str(key);
  log_str(value);
  log_str("\r\n");
}

/* ---- the game's save screen: no memory stick writes of ours meanwhile ----
 * sceUtilitySavedata writes the Memory Stick; our appends to the recording,
 * the log or the set at the same time froze a PSP (Gran Turismo, issue #9). */
static volatile int s_savedata;            /* the save utility is running */
static volatile unsigned s_savedata_end;   /* when it was shut down */
static int (*s_orig_sd_init)(void*);
static int (*s_orig_sd_shut)(void);

static volatile int s_ms_ops;              /* our writes under way right now */
static volatile unsigned s_savedata_start;

static int sd_init_hook(void* params)
{
  int before = s_savedata, rc, i;
  s_savedata_start = sceKernelGetSystemTimeLow();
  s_savedata = 1;           /* no new write of ours starts from here on */
  for (i = 0; i < 200 && s_ms_ops > 0; i++)
    sceKernelDelayThread(10 * 1000);        /* one may be half done: let it finish, 2 s at most */
  rc = s_orig_sd_init(params);
  if (rc < 0)
    s_savedata = before;    /* it did not start: nothing will ever shut it down */
  return rc;
}

static int sd_shut_hook(void)
{
  int rc = s_orig_sd_shut();
  s_savedata_end = sceKernelGetSystemTimeLow();
  s_savedata = 0;
  return rc;
}

/* true while the game saves, and 3 s after */
static int ms_busy(void)
{
  return s_savedata || (s_savedata_end && sceKernelGetSystemTimeLow() - s_savedata_end < 3u * 1000 * 1000);
}

/* Around every change we make on the memory stick. ms_try() is 0 while the game
 * saves; ms_begin() waits for the end of it, so never call it in the frame loop. */
static const char* volatile s_ms_what = "nothing";   /* the last one, for the report */

static int ms_try(const char* what)
{
  unsigned intr = pspSdkDisableInterrupts();
  int ok = !ms_busy();
  if (ok) {
    s_ms_ops++;
    s_ms_what = what;
  }
  pspSdkEnableInterrupts(intr);
  return ok;
}

static void ms_begin(const char* what)
{
  while (!ms_try(what))
    sceKernelDelayThread(100 * 1000);
}

static void ms_end(void)
{
  unsigned intr = pspSdkDisableInterrupts();
  s_ms_ops--;
  pspSdkEnableInterrupts(intr);
}

static int hook_savedata(void)
{
  u32 init = sctrlHENFindFunction("sceUtility_Driver", "sceUtility", 0x50C4CD57);
  u32 shut = sctrlHENFindFunction("sceUtility_Driver", "sceUtility", 0x9790B33C);
  if (!init || !shut)
    return 0;
  s_orig_sd_init = (int (*)(void*))init;
  s_orig_sd_shut = (int (*)(void))shut;
  sctrlHENPatchSyscall((void*)init, sd_init_hook);
  sctrlHENPatchSyscall((void*)shut, sd_shut_hook);
  return 1;
}

/* Writes the log now. In the frame loop use log_later(): a memory stick write
 * takes long enough to lose frames. */
static void log_flush(void)
{
  static char out[sizeof(s_log)];
  char path[96];
  unsigned intr;
  SceUID fd;
  int n;

  if (s_log_len == 0 || !ms_try("log"))
    return;               /* keep the lines; they go out after the save */
  if (s_log_sema >= 0)
    sceKernelWaitSema(s_log_sema, 1, NULL);
  intr = pspSdkDisableInterrupts();
  n = s_log_len;
  memcpy(out, s_log, n);
  s_log_len = 0;
  s_log[0] = '\0';
  pspSdkEnableInterrupts(intr);
  sprintf(path, "%s/log.txt", s_dir);
  fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777);
  if (fd >= 0) {
    sceIoWrite(fd, out, n);
    sceIoClose(fd);
  }
  if (s_log_sema >= 0)
    sceKernelSignalSema(s_log_sema, 1);
  ms_end();
}

/* the log only ever grew: past 256 KB it starts over, the last one is kept */
#define LOG_MAX_BYTES (256 * 1024)
static void rotate_log(void)
{
  char path[96], old[96];
  SceIoStat st;
  sprintf(path, "%s/log.txt", s_dir);
  sprintf(old, "%s/log.old.txt", s_dir);
  memset(&st, 0, sizeof(st));
  if (sceIoGetstat(path, &st) >= 0 && st.st_size > LOG_MAX_BYTES) {
    sceIoRemove(old);
    sceIoRename(path, old);
  }
}

/* ---------------- platform hooks for agent.c ---------------- */

/* The PSP address of n bytes at an RA address, or 0 when they are not readable. */
static const volatile uint8_t* ra_ptr(uint32_t ra_addr, uint32_t n)
{
  if (s_ps1) {
    /* PS1 RAM only; the scratchpad (RA 0x200000) is not mapped yet */
    if (n == 0 || n > 16 || ra_addr >= PS1_RAM_SIZE || n > PS1_RAM_SIZE - ra_addr) {
      s_rejected++;
      return 0;
    }
    return (const volatile uint8_t*)(PS1_RAM + ra_addr);
  }

  /* Pointer chains in PSP sets often add an offset to a raw game pointer
   * (0x08xxxxxx / 0x09xxxxxx) without masking it: emulators read such an
   * address as a PSP address. Do the same: an address with bit 27 set is
   * already a PSP address (cached, uncached 0x48.. or kernel 0x88.. mirror). */
  if (ra_addr & 0x08000000u)
    ra_addr = (ra_addr & 0x3FFFFFFFu) - 0x08000000u;

  if (n == 0 || n > 16 || ra_addr < USER_RAM_START || ra_addr >= s_mem_end ||
      n > s_mem_end - ra_addr) {
    s_rejected++;
    return 0;
  }
  /* RA address 0 = PSP 0x08000000 (rcheevos rc_consoleinfo.c, PSP memory map) */
  return (const volatile uint8_t*)(0x08000000u + ra_addr);
}

int agent_mem_read(uint32_t ra_addr, uint8_t* dst, uint32_t n)
{
  /* Byte reads: sets use addresses that a wider load would fault on. */
  const volatile uint8_t* src = ra_ptr(ra_addr, n);
  uint32_t i;
  if (!src)
    return 0;
  for (i = 0; i < n; i++)
    dst[i] = src[i];
  return 1;
}

uint32_t agent_mem_peek(uint32_t ra_addr, uint32_t n)
{
  const volatile uint8_t* src = ra_ptr(ra_addr, n);
  return src ? mem_load(src, n) : 0;
}

int agent_send(const char tag[4], const void* payload, uint32_t len)
{
  uint8_t hdr[8];
  int rc;

  memcpy(hdr, tag, 4);
  hdr[4] = (uint8_t)len; hdr[5] = (uint8_t)(len >> 8); hdr[6] = (uint8_t)(len >> 16); hdr[7] = (uint8_t)(len >> 24);

  /* one USB transfer per frame when it fits: every write is a round trip */
  if (8 + len <= sizeof(s_tx)) {
    memcpy(s_tx, hdr, 8);
    if (len)
      memcpy(s_tx + 8, payload, len);
    return usb_link_write(s_tx, (int)(8 + len));
  }
  rc = usb_link_write(hdr, 8);
  if (rc >= 0 && len > 0)
    rc = usb_link_write(payload, (int)len);
  return rc;
}

static uint8_t s_off_badge[OFFACH_BADGE_BYTES];
static uint32_t s_off_badge_id;

static void chime(void);

const uint8_t* notice_badge(uint32_t id)
{
  if (id && id == s_off_badge_id)
    return s_off_badge;
  return agent_badge(id);
}

/* The card buffer comes from the kernel partition while a card shows,
 * then goes back: the plugin itself stays as small as before. */
static SceUID s_card_block = -1;

void* notice_alloc(uint32_t size)
{
  static const int parts[] = { 1, 2 }; /* kernel first, then user */
  int i;
  for (i = 0; i < 2; i++) {
    s_card_block = sceKernelAllocPartitionMemory(parts[i], "RAAgentCard", PSP_SMEM_Low, size, NULL);
    if (s_card_block >= 0)
      return sceKernelGetBlockHeadAddr(s_card_block);
  }
  log_str("notice: no memory for the card\r\n");
  return 0;
}

void notice_free(void* p)
{
  (void)p;
  if (s_card_block >= 0)
    sceKernelFreePartitionMemory(s_card_block);
  s_card_block = -1;
}

void agent_on_unlock(uint32_t id, uint32_t points, const char* title, const char* desc)
{
  notice_push(id, points, title, desc);
  chime();
  snprintf(s_line, sizeof(s_line), "achievement unlocked: id %u, %u points, %.150s\r\n", (unsigned)id, (unsigned)points, title);
  log_str(s_line);
}

static uint32_t clock_us(void)
{
  return sceKernelGetSystemTimeLow();
}

/* ---------------- game identification ---------------- */

static int ends_with_pbp(const char* path)
{
  int n = (int)strlen(path);
  if (n < 4)
    return 0;
  path += n - 4;
  return path[0] == '.' && (path[1] == 'P' || path[1] == 'p') &&
         (path[2] == 'B' || path[2] == 'b') && (path[3] == 'P' || path[3] == 'p');
}

static int ps1_inflate(uint8_t* dst, uint32_t dst_size, const uint8_t* src, uint32_t src_size)
{
  (void)src_size;
  return sceKernelDeflateDecompress(dst, dst_size, src, NULL);
}

static void ps1_hash_log(const char* line)
{
  log_str(line);
  log_str("\r\n");
}

/* A PS1 game started from an EBOOT.PBP under POPS. */
static void identify_ps1(const char* file)
{
  unsigned t0 = sceKernelGetSystemTimeLow(), t1;
  int rc = RA_HASH_ERR_OPEN;
  SceUID blk = sceKernelAllocPartitionMemory(2, "RAAgentPs1Hash", PSP_SMEM_High, RA_PS1_WORK_BYTES, NULL);

  ra_sfo_read_string(file, 1, "DISC_ID", s_serial, sizeof(s_serial));
  ra_sfo_read_string(file, 1, "TITLE", s_title, sizeof(s_title));
  ra_sfo_read_string(file, 1, "DISC_VERSION", s_version, sizeof(s_version));

  log_line("=== PSP for xeRAbora v", VERSION_STR " (PS1 game) ===");
  log_line("title:    ", s_title);
  log_line("serial:   ", s_serial);
  log_line("file:     ", file);
  if (blk >= 0) {
    ra_hash_ps1_set_log(ps1_hash_log);
    rc = ra_hash_ps1_pbp(file, ps1_inflate, (uint8_t*)sceKernelGetBlockHeadAddr(blk), s_hash, &s_ps1_info);
    ra_hash_ps1_set_log(NULL);
    sceKernelFreePartitionMemory(blk);
  } else {
    sprintf(s_line, "PS1 hash: no memory (0x%08X)\r\n", blk);
    log_str(s_line);
  }
  t1 = sceKernelGetSystemTimeLow();
  if (!s_serial[0])
    strcpy(s_serial, s_ps1_info.disc_id);
  if (rc == RA_HASH_OK) {
    log_line("RA hash:  ", s_hash);
    sprintf(s_line, "boot file: %s, %u bytes hashed\r\n", s_ps1_info.exe_name, (unsigned)s_ps1_info.exe_bytes);
    log_str(s_line);
  } else {
    sprintf(s_line, "RA hash:  ERROR %d at step %d\r\n", rc, s_ps1_info.step);
    log_str(s_line);
    strcpy(s_hash, "error");
  }
  sprintf(s_line, "hash time: %u ms, model: %d\r\n", (t1 - t0) / 1000, sceKernelGetModel());
  log_str(s_line);
}

/* Achievements must not see what the PS1 loader leaves in memory: wait
 * until the game's own code is where its header says it goes. */
static void wait_ps1_code(void)
{
  unsigned t0 = sceKernelGetSystemTimeLow(), waited;
  uint32_t at = s_ps1_info.text_addr & 0x001FFFFFu;
  int seen = 0;

  if (!s_ps1_info.have_text || at + sizeof(s_ps1_info.text_head) > PS1_RAM_SIZE) {
    log_str("PS1: no code to wait for, waiting 20 s\r\n");
    sceKernelDelayThread(20 * 1000 * 1000);
    return;
  }
  while (sceKernelGetSystemTimeLow() - t0 < 60u * 1000 * 1000) {
    const volatile uint8_t* p = (const volatile uint8_t*)(PS1_RAM + at);
    uint32_t i;
    for (i = 0; i < sizeof(s_ps1_info.text_head); i++)
      if (p[i] != s_ps1_info.text_head[i])
        break;
    if (i == sizeof(s_ps1_info.text_head)) {
      seen = 1;
      break;
    }
    sceKernelDelayThread(250 * 1000);
  }
  waited = (sceKernelGetSystemTimeLow() - t0) / 1000;
  sprintf(s_line, seen ? "PS1: game code in memory after %u ms (0x%06X)\r\n"
                       : "PS1: game code not seen in %u ms (0x%06X), starting anyway\r\n",
          waited, (unsigned)at);
  log_str(s_line);
  sceKernelDelayThread(2 * 1000 * 1000);   /* let it set up its data */
}

/* ---- the GPU hooks, and diagnostics of how the game draws (GE calls, redrawn screen areas) ---- */

#define GE_FUNCS 5
static const uint32_t s_ge_nid[GE_FUNCS] = { 0xAB49E76A, 0x1C0D95A6, 0xB287BD61, 0x03444EB4, 0xE0D68148 };
static const char* const s_ge_name[GE_FUNCS] = { "ListEnQueue", "ListEnQueueHead", "DrawSync", "ListSync", "ListUpdateStallAddr" };
static volatile uint32_t s_ge_calls[GE_FUNCS];
static int (*s_ge_orig[GE_FUNCS])(void*, void*, void*, void*);

static volatile uint32_t s_setfb_calls;  /* frames the game showed through sceDisplaySetFrameBuf */

static volatile int s_ovl_on;
static int s_gpu_tricks;               /* PS1 always; PSP games only with gpucard.txt (they froze GTA VCS) */
static int s_gpu_cbid = -1;            /* our own GE callback id for the lists we queue */
static int ovl_busy(void);
static void ovl_enqueue(void);

static int ge_hook0(void* a, void* b, void* c, void* d)
{
  int r;
  s_ge_calls[0]++;
  r = s_ge_orig[0](a, b, c, d);
  if (s_ovl_on && r >= 0) {
    unsigned k1 = pspSdkSetK1(0);          /* our list is in kernel memory */
    if (!ovl_busy())
      ovl_enqueue();                       /* the card goes in right after the game's drawing */
    pspSdkSetK1(k1);
  }
  return r;
}

static int ge_hook1(void* a, void* b, void* c, void* d)
{
  int r;
  s_ge_calls[1]++;
  r = s_ge_orig[1](a, b, c, d);
  return r;
}

static int ge_hook4(void* a, void* b, void* c, void* d) { s_ge_calls[4]++; return s_ge_orig[4](a, b, c, d); }

/* sceGeDrawSync(mode) / sceGeListSync(qid, mode): with mode 0 the game waits
 * until the GPU has finished drawing. Right after that the picture on screen
 * is complete, so the card goes back on top of it if the GPU covered it.
 * This is what keeps the card steady in games that never flip buffers
 * (GTA VCS, and possibly POPS). */
static int ge_hook2(void* a, void* b, void* c, void* d)
{
  int r;
  s_ge_calls[2]++;
  r = s_ge_orig[2](a, b, c, d);
  if ((int)a == 0)
    notice_after_gpu();
  return r;
}

static int ge_hook3(void* a, void* b, void* c, void* d)
{
  int r;
  s_ge_calls[3]++;
  r = s_ge_orig[3](a, b, c, d);
  if ((int)b == 0)
    notice_after_gpu();
  return r;
}

static void hook_ge(void)
{
  static int (*const hooks[GE_FUNCS])(void*, void*, void*, void*) = { ge_hook0, ge_hook1, ge_hook2, ge_hook3, ge_hook4 };
  int i, found = 0;
  for (i = 0; i < GE_FUNCS; i++) {
    u32 f = sctrlHENFindFunction("sceGE_Manager", "sceGe_user", s_ge_nid[i]);
    if (f) {
      s_ge_orig[i] = (int (*)(void*, void*, void*, void*))f;
      sctrlHENPatchSyscall((void*)f, hooks[i]);
      found++;
    }
  }
  sprintf(s_line, "display: %d of %d GPU functions hooked (card redrawn after the GPU finishes)\r\n", found, GE_FUNCS);
  log_str(s_line);
}

static uint32_t px_get(void* fb, int bw, int fmt, int x, int y)
{
  uint32_t a = ((uint32_t)fb & 0x1FFFFFFFu) | 0x40000000u;
  if (fmt == PSP_DISPLAY_PIXEL_FORMAT_8888)
    return ((volatile uint32_t*)a)[y * bw + x];
  return ((volatile uint16_t*)a)[y * bw + x];
}

static void px_set(void* fb, int bw, int fmt, int x, int y, uint32_t v)
{
  uint32_t a = ((uint32_t)fb & 0x1FFFFFFFu) | 0x40000000u;
  if (fmt == PSP_DISPLAY_PIXEL_FORMAT_8888)
    ((volatile uint32_t*)a)[y * bw + x] = v;
  else
    ((volatile uint16_t*)a)[y * bw + x] = (uint16_t)v;
}

/* Marks pixels across a row and reports which ones POPS left alone after 500 ms. */
static void diag_row(void* fb, int bw, int fmt, int y)
{
  static const short xs[] = { 2, 20, 40, 56, 60, 64, 72, 80, 120, 240, 360, 400, 408, 416, 420, 424, 440, 460, 477 };
  enum { N = sizeof(xs) / sizeof(xs[0]) };
  uint32_t old[N], mark = (fmt == PSP_DISPLAY_PIXEL_FORMAT_8888) ? 0xFF13A5C7u : 0x5A3Cu;
  int i, n = 0;
  char* p;
  for (i = 0; i < N; i++) {
    old[i] = px_get(fb, bw, fmt, xs[i], y);
    px_set(fb, bw, fmt, xs[i], y, mark);
  }
  sceKernelDelayThread(500 * 1000);
  n = sprintf(s_line, "diag: row %d kept (Y) / redrawn (n):", y);
  p = s_line + n;
  for (i = 0; i < N; i++) {
    int kept = px_get(fb, bw, fmt, xs[i], y) == mark;
    if (kept)
      px_set(fb, bw, fmt, xs[i], y, old[i]);
    p += sprintf(p, " %d:%c", xs[i], kept ? 'Y' : 'n');
  }
  strcpy(p, "\r\n");
  log_str(s_line);
}

static int diag_thread(SceSize args, void* argp)
{
  void* fb = 0;
  int bw = 0, fmt = 0, i;
  uint32_t before[GE_FUNCS], setfb_before;
  (void)args; (void)argp;

  sceKernelDelayThread(20 * 1000 * 1000);
  sceDisplayGetFrameBuf(&fb, &bw, &fmt, PSP_DISPLAY_SETBUF_IMMEDIATE);
  sprintf(s_line, "diag: screen buffer 0x%08X, width %d, format %d\r\n", (unsigned)fb, bw, fmt);
  log_str(s_line);
  for (i = 0; i < GE_FUNCS; i++)
    before[i] = s_ge_calls[i];
  setfb_before = s_setfb_calls;
  sceKernelDelayThread(5 * 1000 * 1000);
  sprintf(s_line, "diag: sceDisplaySetFrameBuf: %u calls per second\r\n", (unsigned)((s_setfb_calls - setfb_before) / 5));
  log_str(s_line);
  for (i = 0; i < GE_FUNCS; i++) {
    sprintf(s_line, "diag: sceGe%s: %u calls per second\r\n", s_ge_name[i], (unsigned)((s_ge_calls[i] - before[i]) / 5));
    log_str(s_line);
  }
  if (fb && bw >= 480 && bw <= 1024) {
    diag_row(fb, bw, fmt, 4);
    diag_row(fb, bw, fmt, 136);
    diag_row(fb, bw, fmt, 268);
  }
  log_flush();
  return 0;
}

static void start_diag(void)
{
  SceUID th;
  hook_ge();
  /* 1.2.1: the screen copy for PS1 games is opt-in (copy.txt). It keeps the
   * card steady, but PS1 games could still freeze with it (Spyro 2 after a
   * few cards, FF VII); without it the card blinks but nothing freezes. */
  s_gpu_tricks = option("gpucard.txt") || (s_ps1 && option("copy.txt"));
  if (s_gpu_tricks) {
    static PspGeCallbackData cb;           /* no handlers: only a valid id for our lists */
    int (*setcb)(PspGeCallbackData*) =
        (int (*)(PspGeCallbackData*))sctrlHENFindFunction("sceGE_Manager", "sceGe_user", 0xA4FC06A4);
    memset(&cb, 0, sizeof(cb));
    s_gpu_cbid = (setcb && !s_ps1) ? setcb(&cb) : -1;   /* PS1 works as tested with -1 */
    sprintf(s_line, "display: no-flip games get a screen copy while a card shows (GE callback %d)%s\r\n",
            s_gpu_cbid, s_ps1 ? "" : " [gpucard.txt]");
    log_str(s_line);
  }
  /* the screen diagnostics (GE call rates, marked pixels) only on request */
  if (!option("diag.txt"))
    return;
  th = sceKernelCreateThread("RAAgentDiag", diag_thread, 0x30, 0x2000, 0, NULL);
  if (th >= 0)
    sceKernelStartThread(th, 0, NULL);
}

/* PS1: a fast thread keeps the card on screen between vblanks */
static int card_poll_thread(SceSize args, void* argp)
{
  (void)args; (void)argp;
  for (;;) {
    if (notice_active()) {
      notice_poll();
      sceKernelDelayThread(1000);
    } else {
      sceKernelDelayThread(20 * 1000);
    }
  }
  return 0;
}

static void start_card_poll(void)
{
  SceUID th = sceKernelCreateThread("RAAgentCardPoll", card_poll_thread, 0x11, 0x1000, 0, NULL);
  if (th >= 0)
    sceKernelStartThread(th, 0, NULL);
  log_str(th >= 0 ? "PS1: card kept on screen by a fast thread\r\n" : "PS1: no card thread\r\n");
}

/* Under POPS the system does not load the USB bus driver. */
static void load_usb_driver(void)
{
  int rc, status = 0;
  SceUID mod;
  if (sceKernelFindModuleByName("sceUSB_Driver") != NULL)
    return;
  mod = sceKernelLoadModule("flash0:/kd/usb.prx", 0, NULL);
  rc = mod < 0 ? mod : sceKernelStartModule(mod, 0, NULL, &status, NULL);
  sprintf(s_line, "usb: load flash0:/kd/usb.prx -> 0x%08X\r\n", rc);
  log_str(s_line);
}

static void identify_game(void)
{
  const char* init_file = sceKernelInitFileName();
  int is_pbp, rc = RA_HASH_ERR_OPEN, tries;
  unsigned t0, t1;

  if (!init_file)
    init_file = "";
  if (s_ps1) {
    identify_ps1(init_file);
    return;
  }
  is_pbp = ends_with_pbp(init_file) && strncmp(init_file, "disc0:", 6) != 0;

  sceKernelDelayThread(1000 * 1000); /* let the game mount disc0: */

  t0 = sceKernelGetSystemTimeLow();
  for (tries = 0; tries < 30; tries++) {
    rc = is_pbp ? ra_hash_pbp(init_file, s_hash) : ra_hash_disc(DISC_SFO, DISC_EBOOT, s_hash);
    if (rc != RA_HASH_ERR_OPEN)
      break;
    sceKernelDelayThread(500 * 1000);
  }
  t1 = sceKernelGetSystemTimeLow();

  {
    const char* sfo = is_pbp ? init_file : DISC_SFO;
    ra_sfo_read_string(sfo, is_pbp, "DISC_ID", s_serial, sizeof(s_serial));
    ra_sfo_read_string(sfo, is_pbp, "TITLE", s_title, sizeof(s_title));
    ra_sfo_read_string(sfo, is_pbp, "DISC_VERSION", s_version, sizeof(s_version));
  }

  log_line("=== PSP for xeRAbora v", VERSION_STR " ===");
  log_line("title:    ", s_title);
  log_line("serial:   ", s_serial);
  log_line("version:  ", s_version);
  log_line("file:     ", init_file);
  if (rc == RA_HASH_OK) {
    log_line("RA hash:  ", s_hash);
  } else {
    log_line("RA hash:  ", "ERROR");
    strcpy(s_hash, "error");
  }
  sprintf(s_line, "hash time: %u ms, model: %d\r\n", (t1 - t0) / 1000, sceKernelGetModel());
  log_str(s_line);
}


/* ---------------- offline mode ---------------- */

/* in our folder: lists/ (cached watch lists), rec/ (recordings), sets/ (offline cards) */
#define WL_MAGIC  0x43574152u /* "RAWC": cached watch list */
#define OFFLINE_GRACE_US (5 * 1000 * 1000)

static volatile int s_connected;   /* set by the connector thread */
static char s_rec_path[128];


/* ---- the card on top of each finished game frame: hook sceDisplaySetFrameBuf ---- */

static int (*s_orig_setfb)(void* top, int bw, int fmt, int sync);

static int setfb_hook(void* top, int bw, int fmt, int sync)
{
  s_setfb_calls++;
  if (top)
    notice_on_frame(top, bw, fmt, sync);
  return s_orig_setfb(top, bw, fmt, sync);
}

static void hook_display(void)
{
  u32 f = sctrlHENFindFunction("sceDisplay_Service", "sceDisplay", 0x289D82FE);
  if (f) {
    s_orig_setfb = (int (*)(void*, int, int, int))f;
    sctrlHENPatchSyscall((void*)f, setfb_hook);
  }
  log_str(f ? "display: card drawn into each finished frame\r\n" : "display: hook not found, card at vblank\r\n");
}

/* ---- games that never flip buffers (GTA VCS, PS1 under POPS) ----
 * They redraw the one buffer on screen all the time, so a card drawn into it
 * blinks. While a card shows, the screen shows our own copy instead: the GPU
 * copies each game frame into it around the card's rectangle (a block
 * transfer queued after the game's own drawing), and the card sits in that
 * rectangle where nothing draws over it. */

#define OWN_W   512
#define OWN_H   272
#define OWN_LIST_WORDS 64

static SceUID s_own_blk = -1;
static void* s_own_fb;                  /* our screen copy (user RAM) */
static uint32_t* s_own_full;            /* GPU list: copy the whole screen */
static uint32_t* s_own_parts;           /* GPU list: copy around the card */
static void* s_own_src;                 /* the game's screen buffer */
static int s_own_bw, s_own_fmt, s_own_state, s_own_qid = -1, s_own_tick, s_own_wait, s_own_failed;
static unsigned s_own_copies, s_own_shown;
static int s_own_err;

static uint32_t* ge_copy(uint32_t* p, uint32_t src, uint32_t dst, int bw, int fmt, int x, int y, int w, int h)
{
  src &= 0x0FFFFFFFu;
  dst &= 0x0FFFFFFFu;
  *p++ = (0xB2u << 24) | (src & 0xFFFFFFu);
  *p++ = (0xB3u << 24) | ((src & 0xFF000000u) >> 8) | (uint32_t)bw;
  *p++ = (0xEBu << 24) | ((uint32_t)y << 10) | (uint32_t)x;
  *p++ = (0xB4u << 24) | (dst & 0xFFFFFFu);
  *p++ = (0xB5u << 24) | ((dst & 0xFF000000u) >> 8) | (uint32_t)bw;
  *p++ = (0xECu << 24) | ((uint32_t)y << 10) | (uint32_t)x;
  *p++ = (0xEEu << 24) | ((uint32_t)(h - 1) << 10) | (uint32_t)(w - 1);
  *p++ = (0xEAu << 24) | (fmt == PSP_DISPLAY_PIXEL_FORMAT_8888 ? 1u : 0u);
  return p;
}

static uint32_t* ge_end(uint32_t* p)
{
  *p++ = 0x0F000000u;   /* FINISH */
  *p++ = 0x0C000000u;   /* END */
  return p;
}

/* The screen copy (512 x 272, 2 or 4 bytes a pixel) lives only in the game's
 * own user memory. Never in the 4 MB "volatile" memory: the PS1 emulator uses
 * it without locking it, and a copy there crashed the PSP (Spyro 2 offline,
 * FF VII), which is why 1.2.1 dropped it. Not enough user memory: no copy,
 * the card is drawn the usual way (it may blink). */
static int s_own_kind;                  /* 1: user memory block */
static int s_own_used;                  /* the memory the last copy used, for the log */
static uint32_t s_own_size;             /* bytes of our screen copy */
static char s_own_mem[160];             /* what was free, for the log */

static uint32_t own_bytes(int fmt)
{
  return OWN_W * OWN_H * (fmt == PSP_DISPLAY_PIXEL_FORMAT_8888 ? 4u : 2u);
}

static int own_alloc(int fmt)
{
  /* the copy and, right after it, the two GPU lists: one block of the game's
   * user memory, the layout of beta7, which PS1 games ran fine with (beta9
   * moved the lists into the plugin's kernel memory; PS1 games crashed since) */
  uint32_t need = own_bytes(fmt) + 2 * OWN_LIST_WORDS * 4 + 128, base;

  s_own_kind = 0;
  s_own_blk = sceKernelAllocPartitionMemory(2, "RAAgentScreen", PSP_SMEM_High, need, NULL);
  snprintf(s_own_mem, sizeof(s_own_mem), "screen copy memory: needs %u KB, user memory free %u KB%s\r\n",
           (unsigned)(need / 1024), (unsigned)sceKernelPartitionMaxFreeMemSize(2) / 1024,
           s_own_blk >= 0 ? "" : " (not enough: no copy)");
  if (s_own_blk < 0) {
    s_own_err = s_own_blk;
    s_own_blk = -1;
    return 0;
  }
  base = (uint32_t)sceKernelGetBlockHeadAddr(s_own_blk);
  s_own_kind = s_own_used = 1;
  s_own_size = own_bytes(fmt);
  s_own_err = 0;
  base = (base + 63) & ~63u;
  s_own_fb = (void*)base;
  s_own_full = (uint32_t*)(base + s_own_size);
  s_own_parts = s_own_full + OWN_LIST_WORDS;
  return 1;
}

static void own_free(void)
{
  if (s_own_kind == 1)
    sceKernelFreePartitionMemory(s_own_blk);
  s_own_kind = 0;
  s_own_blk = -1;
  s_own_size = 0;
}

static void own_build(void* src, int bw, int fmt)
{
  int cx, cy, cw, ch;
  uint32_t* p;
  uint32_t s = (uint32_t)src, d = (uint32_t)s_own_fb;
  notice_card_rect(&cx, &cy, &cw, &ch);
  s_own_src = src;
  s_own_bw = bw;
  s_own_fmt = fmt;
  p = ge_end(ge_copy(s_own_full, s, d, bw, fmt, 0, 0, 480, 272));
  (void)p;
  p = s_own_parts;
  if (cy > 0)
    p = ge_copy(p, s, d, bw, fmt, 0, 0, 480, cy);                          /* above the card */
  p = ge_copy(p, s, d, bw, fmt, 0, cy, cx, ch);                            /* left of it */
  p = ge_copy(p, s, d, bw, fmt, cx + cw, cy, 480 - cx - cw, ch);           /* right of it */
  p = ge_copy(p, s, d, bw, fmt, 0, cy + ch, 480, 272 - cy - ch);           /* below it */
  ge_end(p);
  sceKernelDcacheWritebackInvalidateRange(s_own_fb, s_own_size + 2 * OWN_LIST_WORDS * 4);
}

/* our last GPU list is still queued or drawing */
static int own_busy(void)
{
  if (s_own_qid < 0)
    return 0;
  return s_ge_orig[3]((void*)s_own_qid, (void*)1, 0, 0) > 0;   /* sceGeListSync(qid, peek) */
}

static int own_enqueue(uint32_t* list)
{
  int qid = s_ge_orig[0](list, NULL, (void*)s_gpu_cbid, NULL);           /* sceGeListEnQueue, no callback */
  if (qid < 0) {
    s_own_err = qid;
    s_own_failed = 1;
    return 0;
  }
  s_own_qid = qid;
  s_own_copies++;
  return 1;
}

/* every vblank, before notice_draw() */
static void own_tick(void)
{
  void* top = 0;
  int bw = 0, fmt = 0;
  int want = s_gpu_tricks && notice_active() && notice_hook_age() > 8 && !s_own_failed &&
             s_ge_orig[0] && s_ge_orig[3] && s_orig_setfb;

  sceDisplayGetFrameBuf(&top, &bw, &fmt, PSP_DISPLAY_SETBUF_IMMEDIATE);
  if (!want) {
    if (s_own_fb && top == s_own_fb && s_own_src)
      s_orig_setfb(s_own_src, s_own_bw, s_own_fmt, PSP_DISPLAY_SETBUF_NEXTFRAME);  /* the game's screen again */
    s_own_state = 0;
    if (s_own_blk >= 0 && !notice_active() && !own_busy() && ++s_own_wait > 3) {
      own_free();
      s_own_qid = -1;
      s_own_wait = 0;
    }
    return;
  }
  s_own_wait = 0;

  switch (s_own_state) {
  case 0:                                   /* start: copy the whole game screen once */
    if (!top || bw != OWN_W || fmt < 0 || fmt > 3 || top == s_own_fb || own_busy())
      return;
    if (s_own_blk >= 0 && s_own_size < own_bytes(fmt))
      own_free();                           /* the game switched to 32-bit colour */
    if (s_own_blk < 0) {
      int ok = own_alloc(fmt);
      log_str(s_own_mem);                   /* written now: if anything goes wrong next, it is in the log */
      log_flush();
      s_own_mem[0] = 0;
      if (!ok) {
        s_own_failed = 1;
        return;
      }
    }
    own_build(top, bw, fmt);
    if (own_enqueue(s_own_full))
      s_own_state = 1;
    return;
  case 1:                                   /* first copy done: show it, with the card */
    if (top != s_own_src) {
      s_own_state = 0;
      return;
    }
    if (own_busy())
      return;
    notice_put_into(s_own_fb, s_own_bw, s_own_fmt);
    s_orig_setfb(s_own_fb, s_own_bw, s_own_fmt, PSP_DISPLAY_SETBUF_NEXTFRAME);
    s_own_state = 2;
    s_own_tick = 0;
    s_own_shown++;
    return;
  default:                                  /* showing: refresh around the card */
    s_own_tick++;
    if (top != s_own_fb && !(top == s_own_src && s_own_tick <= 3)) {
      s_own_state = 0;                      /* the game showed another buffer: start over */
      return;
    }
    if ((s_own_tick & 1) == 0 && !own_busy())
      own_enqueue(s_own_parts);
    return;
  }
}

/* ---- when there is no memory for a screen copy (GTA VCS): the GPU draws the
 * card itself. A picture of the card (rows 0..card bottom, screen layout) is
 * block-copied into the game's screen by a short GPU list queued right after
 * each list the game queues, so the card is the last thing drawn into every
 * frame. ~140 KB instead of ~550 KB. */

#define OVL_WORDS (8 * 48 + 4)
static SceUID s_ovl_blk = -1;
static void* s_ovl_img;
static void* s_ovl_dst;
static int s_ovl_failed, s_ovl_qid = -1, s_ovl_fmt, s_ovl_wait, s_ovl_kind, s_ovl_err;
static unsigned s_ovl_runs;
static uint32_t s_ovl_list[OVL_WORDS] __attribute__((aligned(64)));

static int ovl_busy(void)
{
  if (s_ovl_qid < 0)
    return 0;
  return s_ge_orig[3]((void*)s_ovl_qid, (void*)1, 0, 0) > 0;
}

static void ovl_enqueue(void)
{
  int qid = s_ge_orig[0](s_ovl_list, NULL, (void*)s_gpu_cbid, NULL);
  if (qid >= 0) {
    s_ovl_qid = qid;
    s_ovl_runs++;
  } else {
    s_ovl_err = qid;
    s_ovl_on = 0;
    s_ovl_failed = 1;
  }
}

static int ovl_alloc(void)
{
  int cx, cy, cw, ch, k;
  uint32_t size;
  notice_card_rect(&cx, &cy, &cw, &ch);
  size = OWN_W * (cy + ch) * 4 + 64;
  for (k = 0; k < 2; k++) {
    s_ovl_blk = sceKernelAllocPartitionMemory(k == 0 ? 2 : 1, "RAAgentCardPic", PSP_SMEM_High, size, NULL);
    if (s_ovl_blk >= 0)
      break;
  }
  if (s_ovl_blk < 0) {
    s_ovl_err = s_ovl_blk;
    s_ovl_blk = -1;
    return 0;
  }
  s_ovl_kind = k + 1;
  s_ovl_img = (void*)(((uint32_t)sceKernelGetBlockHeadAddr(s_ovl_blk) + 63) & ~63u);
  sceKernelDcacheWritebackInvalidateRange(s_ovl_img, size - 64);
  return 1;
}

static void ovl_build(void* dst, int bw, int fmt)
{
  int cx, cy, cw, ch, y = 0;
  uint32_t* p = s_ovl_list;
  notice_card_rect(&cx, &cy, &cw, &ch);
  while (y < ch) {
    int x0, x1, a, b, n = 1;
    if (!notice_card_span(y, &x0, &x1)) {
      y++;
      continue;
    }
    while (y + n < ch && notice_card_span(y + n, &a, &b) && a == x0 && b == x1)
      n++;                                  /* rows with the same visible columns: one copy */
    if (p + 8 + 2 > s_ovl_list + OVL_WORDS)
      break;
    p = ge_copy(p, (uint32_t)s_ovl_img, (uint32_t)dst, bw, fmt, cx + x0, cy + y, x1 - x0, n);
    y += n;
  }
  ge_end(p);
  sceKernelDcacheWritebackInvalidateRange(s_ovl_list, sizeof(s_ovl_list));
  s_ovl_dst = dst;
  s_ovl_fmt = fmt;
}

/* every vblank, after own_tick(): only when the screen copy could not start */
static void ovl_tick(void)
{
  void* top = 0;
  int bw = 0, fmt = 0;
  int want = s_gpu_tricks && notice_active() && notice_hook_age() > 8 && s_own_failed && !s_ovl_failed &&
             s_ge_orig[0] && s_ge_orig[3];

  if (!want) {
    s_ovl_on = 0;
    if (s_ovl_blk >= 0 && !ovl_busy() && ++s_ovl_wait > 3) {
      sceKernelFreePartitionMemory(s_ovl_blk);
      s_ovl_blk = -1;
      s_ovl_qid = -1;
      s_ovl_wait = 0;
    }
    return;
  }
  s_ovl_wait = 0;
  sceDisplayGetFrameBuf(&top, &bw, &fmt, PSP_DISPLAY_SETBUF_IMMEDIATE);
  if (!top || bw != OWN_W || fmt < 0 || fmt > 3) {
    s_ovl_on = 0;
    return;
  }
  if (s_ovl_on && top != s_ovl_dst)
    s_ovl_on = 0;                           /* the game moved its screen: rebuild */
  if (!s_ovl_on) {
    if (ovl_busy())
      return;
    if (s_ovl_blk < 0 && !ovl_alloc()) {
      s_ovl_failed = 1;
      return;
    }
    notice_put_into(s_ovl_img, OWN_W, fmt);   /* the picture of the card */
    ovl_build(top, bw, fmt);
    s_ovl_on = 1;
  }
  notice_refresh_into(s_ovl_img, OWN_W, fmt); /* keep the time bar moving */
  if (!ovl_busy())
    ovl_enqueue();                          /* at least once per vblank */
}

/* one line in the log after each card: how it reached the screen */
static void card_report(void)
{
  char line[240];
  if (notice_report(line, sizeof(line))) {
    log_str(line);
    if (s_own_copies || s_own_failed) {
      static const char* const kinds[] = { "-", "user" };
      if (s_own_mem[0]) {
        log_str(s_own_mem);
        s_own_mem[0] = 0;
      }
      sprintf(line, "screen copy: shown %u times, %u GPU copies, memory %s, error 0x%08X%s\r\n",
              s_own_shown, s_own_copies, kinds[s_own_used == 1 ? 1 : 0],
              (unsigned)s_own_err, s_own_failed ? ", off" : "");
      log_str(line);
      if (s_ovl_runs || s_ovl_failed) {
        sprintf(line, "card by GPU: %u draws, memory %s, error 0x%08X%s\r\n", s_ovl_runs,
                s_ovl_kind == 1 ? "user" : s_ovl_kind == 2 ? "kernel" : "-", (unsigned)s_ovl_err,
                s_ovl_failed ? ", off" : "");
        log_str(line);
        s_ovl_runs = 0;
      }
      s_own_copies = s_own_shown = 0;
    }
  }
}

/* every vblank: the card, however this game needs it */
static void draw_step(void)
{
  sceDisplayWaitVblankStart();
  own_tick();                       /* no-flip games: show our own screen copy with the card */
  ovl_tick();                       /* ...or, without memory for it, let the GPU draw the card */
  notice_draw();                    /* first: the card is near the top of the screen */
}

/* Waits; a card on screen keeps its timer. (It stood there for as long as we
 * waited: until the sync was over, or the cable was plugged in again.) */
static void idle_delay(unsigned us)
{
  unsigned t0 = sceKernelGetSystemTimeLow();
  if (notice_count() == 0) {
    sceKernelDelayThread(us);
    return;
  }
  do {
    draw_step();
    card_report();
  } while (sceKernelGetSystemTimeLow() - t0 < us);
}

/* ---- a short chime with each achievement card ---- */

#define CHIME_RATE   44100
#define CHIME_BLOCK  1024     /* samples per output call (multiple of 64) */

static int (*s_audio_reserve)(int ch, int samples, int format);
static int (*s_audio_release)(int ch);
static int (*s_audio_output)(int ch, int vol, void* buf);
static SceUID s_chime_sema = -1;
static int s_chime_off;
static short s_chime_buf[CHIME_BLOCK * 2];

/* two bright notes, a fifth apart, each fading out */
static void chime_fill(int start)
{
  static const float f1 = 1318.5f, f2 = 1975.5f;      /* E6, B6 */
  const int n1 = CHIME_RATE * 11 / 100, total = CHIME_RATE * 42 / 100;
  int i;
  for (i = 0; i < CHIME_BLOCK; i++) {
    int t = start + i;
    float v = 0.0f;
    if (t < n1) {
      float e = 1.0f - (float)t / (float)n1;
      v = sinf(6.2831853f * f1 * (float)t / CHIME_RATE) * e * e;
    } else if (t < total) {
      int u = t - n1;
      float e = 1.0f - (float)u / (float)(total - n1);
      v = sinf(6.2831853f * f2 * (float)u / CHIME_RATE) * e * e;
    }
    if (t < 64)
      v *= (float)t / 64.0f;                              /* no click at the start */
    s_chime_buf[2 * i] = s_chime_buf[2 * i + 1] = (short)(v * 9000.0f);
  }
}

static int chime_thread(SceSize args, void* argp)
{
  (void)args; (void)argp;
  for (;;) {
    int ch, t;
    sceKernelWaitSema(s_chime_sema, 1, NULL);
    ch = s_audio_reserve(-1, CHIME_BLOCK, 0);           /* any free channel, stereo */
    if (ch < 0)
      continue;                                           /* the game holds them all: stay quiet */
    for (t = 0; t < CHIME_RATE * 42 / 100; t += CHIME_BLOCK) {
      chime_fill(t);
      s_audio_output(ch, 0x8000, s_chime_buf);
    }
    s_audio_release(ch);
  }
  return 0;
}

static void chime_start(void)
{
  if (option("nosound.txt")) {
    s_chime_off = 1;
    log_str("sound: off (nosound.txt)\r\n");
    return;
  }
  s_audio_reserve = (int (*)(int, int, int))sctrlHENFindFunction("sceAudio_Driver", "sceAudio", 0x5EC81C55);
  s_audio_release = (int (*)(int))sctrlHENFindFunction("sceAudio_Driver", "sceAudio", 0x6FC46853);
  s_audio_output = (int (*)(int, int, void*))sctrlHENFindFunction("sceAudio_Driver", "sceAudio", 0x136CAF51);
  if ((!s_audio_reserve || !s_audio_release || !s_audio_output) && s_ps1 &&
      sceKernelFindModuleByName("sceAudio_Driver") == NULL && option("ps1sound.txt")) {
    /* experiment: POPS plays sound its own way; try loading the audio driver */
    int rc, status = 0;
    SceUID mod;
    log_str("sound: ps1sound.txt - loading flash0:/kd/audio.prx\r\n");
    log_flush();
    mod = sceKernelLoadModule("flash0:/kd/audio.prx", 0, NULL);
    rc = mod < 0 ? mod : sceKernelStartModule(mod, 0, NULL, &status, NULL);
    sprintf(s_line, "sound: load flash0:/kd/audio.prx -> 0x%08X\r\n", rc);
    log_str(s_line);
    s_audio_reserve = (int (*)(int, int, int))sctrlHENFindFunction("sceAudio_Driver", "sceAudio", 0x5EC81C55);
    s_audio_release = (int (*)(int))sctrlHENFindFunction("sceAudio_Driver", "sceAudio", 0x6FC46853);
    s_audio_output = (int (*)(int, int, void*))sctrlHENFindFunction("sceAudio_Driver", "sceAudio", 0x136CAF51);
  }
  if (!s_audio_reserve || !s_audio_release || !s_audio_output) {
    s_chime_off = 1;
    sprintf(s_line, "sound: audio functions not found (sceAudio_Driver module %s)\r\n",
            sceKernelFindModuleByName("sceAudio_Driver") ? "loaded" : "not loaded");
    log_str(s_line);
    return;
  }
  s_chime_sema = sceKernelCreateSema("PSPforxeRAboraChime", 0, 0, 4, NULL);
  {
    SceUID t = sceKernelCreateThread("PSPforxeRAboraChime", chime_thread, 0x20, 0x1000, 0, NULL);
    if (t >= 0)
      sceKernelStartThread(t, 0, NULL);
    else
      s_chime_off = 1;
  }
}

static void chime(void)
{
  if (!s_chime_off && s_chime_sema >= 0)
    sceKernelSignalSema(s_chime_sema, 1);
}

static void make_dirs(void)
{
  static const char* const sub[] = { "", "/lists", "/rec", "/sets" };
  char path[96];
  int i;
  for (i = 0; i < 4; i++) {
    sprintf(path, "%s%s", s_dir, sub[i]);
    sceIoMkdir(path, 0777);
  }
}

static void list_path(char* out)
{
  sprintf(out, "%s/lists/%s.wl", s_dir, s_hash);
}

/* Saves the list the bridge just sent, for the next offline session. */
static void save_list_cache(void)
{
  char path[96];
  uint32_t hdr[5];
  SceUID fd;

  make_dirs();
  list_path(path);
  fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
  if (fd < 0)
    return;
  hdr[0] = WL_MAGIC;
  hdr[1] = agent_watch_count();
  hdr[2] = agent_snap_bytes() - agent_node_count() * 8; /* bytes of direct values */
  hdr[3] = agent_node_count();
  hdr[4] = agent_snap_bytes();
  sceIoWrite(fd, hdr, sizeof(hdr));
  sceIoWrite(fd, agent_list_entries(), agent_watch_count() * 4);
  sceIoWrite(fd, agent_list_nodes(), agent_node_count() * 12);
  sceIoClose(fd);
  log_line("watch list cached for offline play: ", path);
}

/* Loads the cached list into the agent. Returns 1 on success. */
static int load_list_cache(void)
{
  char path[96];
  uint32_t hdr[5], len;
  uint8_t* blob;
  const char* err;
  SceUID fd;
  int ok = 0;

  list_path(path);
  fd = sceIoOpen(path, PSP_O_RDONLY, 0);
  if (fd < 0)
    return 0;
  if (sceIoRead(fd, hdr, sizeof(hdr)) == (int)sizeof(hdr) && hdr[0] == WL_MAGIC &&
      hdr[1] > 0 && hdr[1] <= AGENT_WATCH_MAX && hdr[3] <= AGENT_NODE_MAX) {
    len = hdr[1] * 4 + hdr[3] * 12;
    blob = (uint8_t*)rec_alloc(len);
    if (blob) {
      if (sceIoRead(fd, blob, len) == (int)len) {
        err = agent_load_list(blob, hdr[1], hdr[2], hdr[3]);
        if (err)
          log_line("cached list rejected: ", err);
        else
          ok = 1;
      }
      rec_free(blob);
    }
  }
  sceIoClose(fd);
  return ok;
}

/* ---- recorder platform hooks: memory and a low-priority writer thread ---- */

static SceUID s_blocks[8];

/* Kernel partition only: taking memory from the game's partition could make
 * the game itself run out later. No memory = no recording, never a crash. */
void* rec_alloc(uint32_t size)
{
  int k;
  SceUID b;
  for (k = 0; k < 8 && s_blocks[k] > 0; k++)
    ;
  if (k == 8)
    return 0;
  b = sceKernelAllocPartitionMemory(1, "RAAgentRec", PSP_SMEM_Low, size, NULL);
  if (b < 0)
    return 0;
  s_blocks[k] = b;
  return sceKernelGetBlockHeadAddr(b);
}

void rec_free(void* p)
{
  int k;
  for (k = 0; k < 8; k++) {
    if (s_blocks[k] > 0 && sceKernelGetBlockHeadAddr(s_blocks[k]) == p) {
      sceKernelFreePartitionMemory(s_blocks[k]);
      s_blocks[k] = 0;
      return;
    }
  }
}

static SceUID s_write_sema = -1;
static volatile int s_job_which[2] = { -1, -1 };
static const uint8_t* volatile s_job_data[2];
static volatile uint32_t s_job_len[2];

void rec_write(int which, const uint8_t* data, uint32_t len)
{
  s_job_data[which] = data;
  s_job_len[which] = len;
  s_job_which[which] = which;
  sceKernelSignalSema(s_write_sema, 1);
}

/* A failed or short write (memory stick full) leaves a hole in the file. What
 * comes after it would be read as wrong values, and wrong values can unlock
 * achievements: so nothing more is written, the file simply ends there. */
static volatile int s_rec_failed;
static volatile int s_rec_error;

static void write_recording(const uint8_t* data, uint32_t len)
{
  SceUID fd = -1;
  int tries, w;
  if (s_rec_failed)
    return;
  /* open, append, close: a power-off loses at most this buffer */
  for (tries = 0; tries < 5 && fd < 0; tries++) {
    if (tries)
      sceKernelDelayThread(200 * 1000);
    fd = sceIoOpen(s_rec_path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777);
  }
  w = fd < 0 ? fd : sceIoWrite(fd, data, len);
  if (fd >= 0)
    sceIoClose(fd);
  if (w != (int)len) {
    s_rec_error = w;
    s_rec_failed = 1;
  }
}

static int writer_thread(SceSize args, void* argp)
{
  (void)args; (void)argp;
  for (;;) {
    int w;
    sceKernelWaitSema(s_write_sema, 1, NULL);
    for (w = 0; w < 2; w++) {
      if (s_job_which[w] == w) {
        ms_begin("recording");   /* the game is saving: the buffers wait (frames may drop) */
        write_recording(s_job_data[w], s_job_len[w]);
        ms_end();
        s_job_which[w] = -1;
        rec_buffer_done(w);
      }
    }
  }
  return 0;
}

static int connector_thread(SceSize args, void* argp)
{
  (void)args; (void)argp;
  for (;;) {
    usb_link_wait_connect();
    s_connected = 1;
    while (s_connected)
      sceKernelDelayThread(100 * 1000);
    sceKernelDelayThread(500 * 1000);
  }
  return 0;
}

/* Records until the Mac connects. Returns 0 if there is no cached list. */

/* ---- offline cards: the set's rules, checked on the PSP while it records ---- */

#define SHOWN_MAX 512
static char s_set_path[96];
static uint32_t s_cards_frames, s_cards_us, s_cards_max_us;
static uint32_t s_win_frames, s_win_us, s_win_slow, s_win_missed, s_cards_missed, s_rec_us;

void* offach_alloc_temp(uint32_t size) { return malloc(size); }
void offach_free_temp(void* p) { free(p); }

/* The rules' block: kernel memory if there is enough, else the game's memory,
 * as long as the game keeps a good part of what it has free. */
#define KERNEL_KEEP (24u * 1024)
/* a PS1 game lives in its own fixed block; what is free beside it stays free */
#define GAME_KEEP   (s_ps1 ? 64u * 1024 : 512u * 1024)
static SceUID s_rules_block = -1;
static int s_rules_part;            /* 1 kernel, 2 the game's memory */

void* offach_alloc(uint32_t size)
{
  s_rules_part = 0;
  if (sceKernelPartitionMaxFreeMemSize(1) >= size + KERNEL_KEEP) {
    s_rules_block = sceKernelAllocPartitionMemory(1, "RAAgentRules", PSP_SMEM_Low, size, NULL);
    if (s_rules_block >= 0)
      s_rules_part = 1;
  }
  if (!s_rules_part && sceKernelPartitionMaxFreeMemSize(2) >= size + GAME_KEEP) {
    s_rules_block = sceKernelAllocPartitionMemory(2, "RAAgentRules", PSP_SMEM_High, size, NULL);
    if (s_rules_block >= 0)
      s_rules_part = 2;
  }
  return s_rules_part ? sceKernelGetBlockHeadAddr(s_rules_block) : 0;
}

void offach_free(void* p)
{
  (void)p;
  if (s_rules_block >= 0)
    sceKernelFreePartitionMemory(s_rules_block);
  s_rules_block = -1;
}

static void shown_path(char* out)
{
  sprintf(out, "%s/sets/%s.shown", s_dir, s_hash);
}

/* ---- small memory stick jobs, off the frame loop ----
 * Reading a badge or writing a log line takes tens of milliseconds, sometimes
 * most of a second. In the frame loop that lost the frames right after an
 * unlock, from the recording and from live play. A low-priority thread does it. */

static SceUID s_io_sema = -1;
static int s_io_ok;
static volatile int s_io_log, s_io_list;
static volatile int s_io_unlock;            /* 1: read the badge, 2: the badge step is done */
static volatile uint32_t s_io_shown;        /* id to add to the .shown file */
static uint32_t s_io_id;
static int s_io_badge;

static void io_badge(void)
{
  SceUID fd;
  s_off_badge_id = 0;
  if (s_io_badge < 0 || ms_busy())
    return;                                 /* the card shows a trophy instead */
  fd = sceIoOpen(s_set_path, PSP_O_RDONLY, 0);
  if (fd < 0)
    return;
  if (sceIoLseek32(fd, (int)(offach_badges_offset() + (uint32_t)s_io_badge * OFFACH_BADGE_BYTES), PSP_SEEK_SET) >= 0 &&
      sceIoRead(fd, s_off_badge, OFFACH_BADGE_BYTES) == OFFACH_BADGE_BYTES)
    s_off_badge_id = s_io_id;
  sceIoClose(fd);
}

/* remember the id, so the card does not show again before the next sync */
static void io_shown(void)
{
  char path[96];
  uint32_t id = s_io_shown;
  SceUID fd;
  shown_path(path);
  fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777);
  if (fd >= 0) {
    sceIoWrite(fd, &id, 4);
    sceIoClose(fd);
  }
}

static int io_thread(SceSize args, void* argp)
{
  (void)args; (void)argp;
  for (;;) {
    sceKernelWaitSema(s_io_sema, 1, NULL);
    while (s_io_unlock == 1 || s_io_shown || s_io_list || s_io_log) {
      if (s_io_unlock == 1) {
        io_badge();
        s_io_unlock = 2;
      }
      if (ms_busy()) {                      /* the game saves: the rest waits */
        sceKernelDelayThread(100 * 1000);
        continue;
      }
      if (s_io_shown) {
        ms_begin("shown list");
        io_shown();
        ms_end();
        s_io_shown = 0;
      }
      if (s_io_list) {
        s_io_list = 0;
        ms_begin("watch list");
        save_list_cache();
        ms_end();
      }
      if (s_io_log) {
        s_io_log = 0;
        log_flush();
      }
    }
  }
  return 0;
}

static void io_start(void)
{
  SceUID th;
  s_io_sema = sceKernelCreateSema("RAAgentIoSema", 0, 0, 32, NULL);
  th = sceKernelCreateThread("RAAgentIo", io_thread, 0x50, 0x2000, 0, NULL);
  s_io_ok = s_io_sema >= 0 && th >= 0 && sceKernelStartThread(th, 0, NULL) >= 0;
}

static void log_later(void)
{
  if (!s_io_ok) {
    log_flush();
  } else if (!s_io_log) {
    s_io_log = 1;
    sceKernelSignalSema(s_io_sema, 1);
  }
}

static void save_list_later(void)
{
  if (!s_io_ok) {
    save_list_cache();
  } else {
    s_io_list = 1;
    sceKernelSignalSema(s_io_sema, 1);
  }
}

/* ---- offline unlocks: one card at a time, each with its own badge ---- */

#define PEND_MAX 32
static offach_info s_pend[PEND_MAX];        /* the texts belong to the loaded set */
static int s_pend_n;

static void on_offline_unlock(const offach_info* a)
{
  if (s_pend_n < PEND_MAX)
    s_pend[s_pend_n++] = *a;
  snprintf(s_line, sizeof(s_line), "offline card: id %u, %u points, %.150s\r\n", (unsigned)a->id, (unsigned)a->points, a->title);
  log_str(s_line);
  log_later();
}

/* every frame */
static void offline_unlock_step(void)
{
  if (s_pend_n == 0)
    return;
  if (s_io_unlock == 2) {
    notice_push(s_pend[0].id, s_pend[0].points, s_pend[0].title, s_pend[0].desc);   /* the same card as online */
    chime();
    s_pend_n--;
    memmove(s_pend, s_pend + 1, (size_t)s_pend_n * sizeof(s_pend[0]));
    s_io_unlock = 0;
  } else if (s_io_unlock == 0 && !s_io_shown && notice_count() == 0) {
    s_io_id = s_pend[0].id;
    s_io_badge = s_pend[0].badge_index;
    s_io_shown = s_pend[0].id;
    s_io_unlock = 1;
    if (s_io_ok) {
      sceKernelSignalSema(s_io_sema, 1);
    } else {
      io_badge();
      if (!ms_busy())
        io_shown();
      s_io_shown = 0;
      s_io_unlock = 2;
    }
  }
}

static int read_set(void* ud, uint32_t pos, void* dst, uint32_t n)
{
  SceUID fd = *(SceUID*)ud;
  if (sceIoLseek32(fd, (int)pos, PSP_SEEK_SET) < 0)
    return -1;
  return sceIoRead(fd, dst, n);
}

/* Loads this game's set if the bridge ever sent it. Rules now checked, 0, or OFFACH_ERR_*. */
static int offline_cards_load(void)
{
  static char line[256];            /* s_line belongs to the frame loop */
  static uint32_t shown[SHOWN_MAX];
  uint32_t need = 0;
  int n_shown = 0, n = OFFACH_ERR_MEMORY, tries, unreadable, error = 0;
  unsigned t0;
  SceUID fd;
  char path[96];

  sprintf(s_set_path, "%s/sets/%s.set", s_dir, s_hash);
  if (option("nocards.txt")) {
    log_str("offline cards: off (nocards.txt)\r\n");
    return 0;
  }
  shown_path(path);
  fd = sceIoOpen(path, PSP_O_RDONLY, 0);
  if (fd >= 0) {
    int got = sceIoRead(fd, shown, sizeof(shown));
    n_shown = got > 0 ? got / 4 : 0;
    sceIoClose(fd);
  }
  fd = sceIoOpen(s_set_path, PSP_O_RDONLY, 0);
  if (fd < 0) {
    log_str("offline cards: no set for this game yet (play it once connected, with xeRAbora 2.5.0+)\r\n");
    return 0;
  }
  /* the heap is only for the loading: kernel memory, or else the game's */
  t0 = sceKernelGetSystemTimeLow();
  for (tries = 0; tries < 4 && n == OFFACH_ERR_MEMORY; tries++) {
    static const uint32_t user_kb[] = { 0, 64, 256, 768 };
    if (tries == 0 ? heap_open() : heap_open_user(user_kb[tries] * 1024, GAME_KEEP))
      n = offach_load(read_set, &fd, shown, n_shown, &need);
    heap_close();
  }
  sceIoClose(fd);
  unreadable = offach_unreadable(&error);

  if (n > 0)
    sprintf(line, "offline cards: %d rules checked each frame (%u already shown), %u KB of %s memory, loaded in %u ms\r\n",
            n, (unsigned)n_shown, (unsigned)((need + 1023) / 1024), s_rules_part == 1 ? "kernel" : "game",
            (sceKernelGetSystemTimeLow() - t0) / 1000);
  else if (n == OFFACH_ERR_MEMORY)
    sprintf(line, "offline cards: no memory for the rules (%u KB needed; free: kernel %u KB, game %u KB)\r\n",
            (unsigned)((need + 1023) / 1024), (unsigned)(sceKernelPartitionMaxFreeMemSize(1) / 1024),
            (unsigned)(sceKernelPartitionMaxFreeMemSize(2) / 1024));
  else
    sprintf(line, "offline cards: %s\r\n", n < 0 ? "the set file is unreadable" :
            unreadable ? "no rule could be read" : "nothing left to earn");
  log_str(line);
  if (unreadable) {
    sprintf(line, "offline cards: %d rules left out, first error %d (heap: try %d; free: kernel %u KB, game %u KB)\r\n",
            unreadable, error, tries, (unsigned)(sceKernelPartitionMaxFreeMemSize(1) / 1024),
            (unsigned)(sceKernelPartitionMaxFreeMemSize(2) / 1024));
    log_str(line);
  }
  log_flush();   /* quitting with HOME ends the plugin without a goodbye */
  return n;
}

static void offline_cards_stop(void);

/* ---- checking the rules without disturbing the game ----
 * Our frame loop runs above the game's threads, its sound included. Checking a
 * big set there in one go kept the sound waiting for milliseconds (Toy Story 3
 * crackled). So the frame loop only reads the values, and this thread checks the
 * rules on them in short slices with a pause after each. A frame that comes while
 * it still works is left out; if that is most of them, the cards go off: they are
 * only a preview, the game comes first. */
#define SLICE_US      400u
#define SLICE_REST_US 250u
#define WIN_FRAMES    60
#define WIN_READ_US   (WIN_FRAMES * 5000u)

static volatile int s_load_state;           /* 0 none, 1 loading, 2 done */
static volatile int s_load_result;
static SceUID s_check_sema = -1;
static int s_check_ok;
static volatile int s_check_busy;
static volatile uint32_t s_check_us, s_check_runs, s_check_max;

static int check_thread(SceSize args, void* argp)
{
  (void)args; (void)argp;
  for (;;) {
    uint32_t start, sum = 0;
    int i;
    sceKernelWaitSema(s_check_sema, 1, NULL);
    start = clock_us();
    for (i = 0; offach_check(i); i++) {
      uint32_t t = clock_us() - start;
      if (t >= SLICE_US) {
        sum += t;
        sceKernelDelayThread(SLICE_REST_US);
        start = clock_us();
      }
    }
    sum += clock_us() - start;
    s_check_us += sum;
    s_check_runs++;
    if (sum > s_check_max)
      s_check_max = sum;
    s_check_busy = 0;
  }
  return 0;
}

static void check_start(void)
{
  SceUID th;
  s_check_sema = sceKernelCreateSema("RAAgentCheckSema", 0, 0, 1, NULL);
  th = sceKernelCreateThread("RAAgentCheck", check_thread, 0x1C, 0x2000, 0, NULL);
  s_check_ok = s_check_sema >= 0 && th >= 0 && sceKernelStartThread(th, 0, NULL) >= 0;
}

static void cards_log(const char* what)
{
  uint32_t f = s_cards_frames ? s_cards_frames : 1, r = s_check_runs ? s_check_runs : 1;
  snprintf(s_line, sizeof(s_line),
           "offline cards: %s%u frames, %u left out; per frame: reading %u us (max %u), checking %u us (max %u), recording %u us; %d rules left\r\n",
           what, (unsigned)s_cards_frames, (unsigned)s_cards_missed, (unsigned)(s_cards_us / f), (unsigned)s_cards_max_us,
           (unsigned)(s_check_us / r), (unsigned)s_check_max, (unsigned)(s_rec_us / f), offach_active());
  log_str(s_line);
}

static void offline_cards_frame(void)
{
  uint32_t t0, dt = 0;
  int missed = 0;
  if (s_load_state == 1)
    return;
  if (s_load_state == 2) {
    s_load_state = 0;
    s_rec_us = 0;
    if (s_load_result == OFFACH_ERR_MEMORY)
      notice_push_info("RETROACHIEVEMENTS - OFFLINE", "No banners: too little free memory",
                       "Still recording; achievements unlock at the sync");
  }
  if (!offach_active())
    return;
  s_cards_frames++;
  if (s_check_busy) {
    s_cards_missed++;
    missed = 1;
  } else {
    offach_collect(on_offline_unlock);
    t0 = clock_us();
    offach_update();
    dt = clock_us() - t0;
    s_cards_us += dt;
    if (dt > s_cards_max_us)
      s_cards_max_us = dt;
    if (s_check_ok) {
      s_check_busy = 1;
      sceKernelSignalSema(s_check_sema, 1);
    } else {
      int i;
      for (i = 0; offach_check(i); i++)
        ;
    }
  }

  s_win_us += dt;
  s_win_missed += missed;
  if (++s_win_frames >= WIN_FRAMES) {
    s_win_slow = s_win_missed > WIN_FRAMES * 3 / 4 || s_win_us > WIN_READ_US ? s_win_slow + 1 : 0;
    s_win_frames = s_win_us = s_win_missed = 0;
    if (s_win_slow >= 5) {
      cards_log("off, the set is too big for this game; ");
      s_cards_frames = 0;
      offline_cards_stop();
      notice_push_info("RETROACHIEVEMENTS - OFFLINE", "No banners in this game: too many rules",
                       "Still recording; achievements unlock at the sync");
      log_later();
      return;
    }
  }
  if (s_cards_frames % 3600 == 0) {   /* about once a minute */
    cards_log("");
    log_later();
  }
}

/* Loading a big set takes seconds (Toy Story 3: six). It runs beside the frame
 * loop, so the recording has no gap at the start; the cards begin when it is done. */
static int load_thread(SceSize args, void* argp)
{
  (void)args; (void)argp;
  s_load_result = offline_cards_load();
  s_load_state = 2;
  sceKernelExitDeleteThread(0);
  return 0;
}

static void offline_cards_start(void)
{
  SceUID th;
  s_cards_frames = s_cards_us = s_cards_max_us = 0;
  s_win_frames = s_win_us = s_win_slow = s_win_missed = s_cards_missed = s_rec_us = 0;
  s_check_us = s_check_runs = s_check_max = 0;
  s_load_state = 1;
  th = sceKernelCreateThread("RAAgentLoad", load_thread, PRIO_NORMAL, 0x4000, 0, NULL);
  if (th < 0 || sceKernelStartThread(th, 0, NULL) < 0) {
    if (th >= 0)
      sceKernelDeleteThread(th);
    s_load_state = 0;
    log_str("offline cards: no thread to load them\r\n");
  }
}

static void offline_cards_stop(void)
{
  while (s_load_state == 1)         /* cannot be cut short */
    idle_delay(20 * 1000);
  s_load_state = 0;
  while (s_check_busy)              /* it works on the rules we are about to free */
    sceKernelDelayThread(1000);
  if (s_cards_frames)
    cards_log("");
  s_cards_frames = 0;
  while (s_io_unlock == 1)
    sceKernelDelayThread(10 * 1000);
  s_io_unlock = 0;
  s_pend_n = 0;                     /* their texts go away with the set */
  offach_unload();
}

/* ---- the set, from the computer (host0:/sets) to the memory stick ---- */

static char s_set_hash[33];
static volatile int s_set_pending, s_set_busy;
static volatile uint32_t s_set_done;   /* bytes copied, reported with SETK */
static volatile int s_set_step, s_set_rc;  /* where a failed copy stopped, and the error */

void agent_on_set_ready(const char* hash)
{
  if (strlen(hash) != 32 || s_set_busy)
    return;
  strcpy(s_set_hash, hash);
  s_set_pending = 1;
}

static int set_copy_thread(SceSize args, void* argp)
{
  char src[96], dst[96];
  uint8_t* buf;
  SceUID in, out = -1;
  uint32_t copied = 0;
  int n = 0, ok = 0, flags = PSP_O_TRUNC;

  (void)args; (void)argp;
  sprintf(src, "host0:/sets/%s.set", s_set_hash);
  sprintf(dst, "%s/sets/%s.set", s_dir, s_set_hash);
  s_set_step = s_set_rc = 0;
  buf = (uint8_t*)rec_alloc(16 * 1024);
  in = sceIoOpen(src, PSP_O_RDONLY, 0);
  if (!buf)
    s_set_step = 1;                          /* no memory for the copy buffer */
  else if (in < 0)
    s_set_step = 2, s_set_rc = in;           /* the computer's file did not open */
  else
    ok = 1;
  /* straight over the old file: a copy cut short fails the size check when the
     cards start, and the next connection writes it again */
  while (ok && (n = sceIoRead(in, buf, 16 * 1024)) > 0) {
    int w;
    if (out < 0) {
      ms_begin("achievement set");           /* not while the game saves */
      if (flags == PSP_O_TRUNC)
        make_dirs();
      out = sceIoOpen(dst, PSP_O_WRONLY | PSP_O_CREAT | flags, 0777);
      flags = PSP_O_APPEND;
      if (out < 0) {
        ms_end();
        s_set_step = 3, s_set_rc = out;      /* the memory stick file did not open */
        ok = 0;
        break;
      }
    }
    w = sceIoWrite(out, buf, n);
    if (w != n) {
      s_set_step = 4, s_set_rc = w;          /* writing to the memory stick failed */
      ok = 0;
    }
    copied += n;
    if (ms_busy()) {                         /* the game wants to save: hand it the stick */
      sceIoClose(out);
      out = -1;
      ms_end();
    }
    sceKernelDelayThread(1000);              /* let the game breathe */
  }
  if (out >= 0) {
    sceIoClose(out);
    ms_end();
  }
  if (in >= 0)
    sceIoClose(in);
  if (buf)
    rec_free(buf);
  if (ok && n < 0)
    s_set_step = 5, s_set_rc = n, ok = 0;    /* reading from the computer failed */
  if (ok && copied < OFFACH_HEADER)
    s_set_step = 6, s_set_rc = (int)copied, ok = 0;
  if (ok) {
    /* the new set already knows what was unlocked: start the shown list over */
    sprintf(dst, "%s/sets/%s.shown", s_dir, s_set_hash);
    ms_begin("shown list");
    sceIoRemove(dst);
    ms_end();
  }
  s_set_done = ok ? copied : 0xFFFFFFFFu;
  s_set_busy = 0;
  return sceKernelExitDeleteThread(0);
}

/* Tells the computer when the memory stick is held up. The log cannot: it is on
 * that memory stick (God of War: Chains of Olympus froze with an empty log). */
static void ms_report(void)
{
  static unsigned last, stuck_since;
  static int was_open;
  unsigned now = sceKernelGetSystemTimeLow();
  char msg[128];
  int open = s_savedata, ops = s_ms_ops;

  if (ops <= 0 || !stuck_since)
    stuck_since = now;
  if (open != was_open) {
    sprintf(msg, "the game %s its save screen", open ? "opened" : "closed");
  } else if (now - last > 10u * 1000 * 1000 &&
             ((open && now - s_savedata_start > 10u * 1000 * 1000) || now - stuck_since > 5u * 1000 * 1000)) {
    sprintf(msg, "memory stick held up: save screen %s for %u s; our writes under way: %d for %u s (last: %s)",
            open ? "open" : "closed", open ? (now - s_savedata_start) / 1000000 : 0,
            ops, (now - stuck_since) / 1000000, s_ms_what);
  } else {
    return;
  }
  was_open = open;
  last = now;
  agent_send("NOTE", msg, (uint32_t)strlen(msg));
}

/* called by the session loop each frame: start a copy, report a finished one */
static void set_sync_step(void)
{
  if (s_set_pending && !s_set_busy) {
    SceUID t;
    s_set_pending = 0;
    s_set_busy = 1;
    s_set_done = 0;
    t = sceKernelCreateThread("PSPforxeRAboraSet", set_copy_thread, 0x60, 0x2000, 0, NULL);
    if (t < 0 || sceKernelStartThread(t, 0, NULL) < 0)
      s_set_busy = 0;
  }
  if (!s_set_busy && s_set_done) {
    char msg[48];
    if (s_set_done == 0xFFFFFFFFu)
      sprintf(msg, "failed at step %d, error 0x%08X", s_set_step, (unsigned)s_set_rc);
    else
      sprintf(msg, "%u bytes", (unsigned)s_set_done);
    agent_send("SETK", msg, (uint32_t)strlen(msg));
    sprintf(s_line, "offline cards: set %s\r\n", msg);
    log_str(s_line);
    s_set_done = 0;
  }
}

static int record_offline(SceUID thid)
{
  ScePspDateTime now;
  rec_time t;
  const char* err;
  unsigned last_vc = 0;
  int told = 0;

  if (!load_list_cache())
    return 0;

  memset(&now, 0, sizeof(now));
  sceRtcGetCurrentClockLocalTime(&now);
  t.year = (uint16_t)now.year; t.month = (uint8_t)now.month; t.day = (uint8_t)now.day;
  t.hour = (uint8_t)now.hour; t.minute = (uint8_t)now.minute; t.second = (uint8_t)now.second;
  make_dirs();
  sprintf(s_rec_path, "%s/rec/%.8s_%04u%02u%02u-%02u%02u%02u.rec", s_dir, s_hash,
          (unsigned)t.year, t.month, t.day, t.hour, t.minute, t.second);

  {
    /* the list blob straight from the agent: entries then nodes, contiguous in a temp buffer */
    uint32_t len = agent_list_bytes();
    uint8_t* blob = (uint8_t*)rec_alloc(len);
    if (!blob)
      return 0;
    memcpy(blob, agent_list_entries(), agent_watch_count() * 4);
    memcpy(blob + agent_watch_count() * 4, agent_list_nodes(), agent_node_count() * 12);
    err = rec_start(s_hash, s_serial, &t, agent_snap_bytes(), agent_watch_count(),
                    agent_snap_bytes() - agent_node_count() * 8, agent_node_count(), blob, len, clock_us());
    rec_free(blob);
  }
  s_rec_failed = 0;
  if (err) {
    log_line("offline recording not started: ", err);
    log_flush();
    return 0;
  }
  log_line("offline: recording to ", s_rec_path);
  log_flush();
  offline_cards_start();
  notice_push_info("RETROACHIEVEMENTS - OFFLINE", "Recording for RetroAchievements",
                   "Achievements unlock when you connect to your computer");

  sceKernelChangeThreadPriority(thid, PRIO_STREAM);
  while (!s_connected) {
    unsigned vc;
    uint32_t t0;
    draw_step();
    vc = (unsigned)sceDisplayGetVcount();
    t0 = clock_us();
    agent_capture(vc, clock_us, 0);
    rec_frame(agent_captured_values(), last_vc ? vc - last_vc : 0, clock_us());
    s_rec_us += clock_us() - t0;
    offline_cards_frame();
    offline_unlock_step();
    last_vc = vc;
    card_report();
    if (s_rec_failed && !told) {
      told = 1;
      sprintf(s_line, "offline: the recording ended, writing failed (0x%08X)\r\n", (unsigned)s_rec_error);
      log_str(s_line);
      offline_cards_stop();         /* no cards for play that is not recorded */
      notice_push_info("RETROACHIEVEMENTS - OFFLINE", "Recording stopped: memory stick error",
                       "Is it full? Play on with the cable to earn achievements");
      log_later();
    }
    rec_tick(clock_us());
  }
  sceKernelChangeThreadPriority(thid, PRIO_NORMAL);

  offline_cards_stop();
  rec_stop();
  while (!rec_finish_step())
    sceKernelDelayThread(20 * 1000);
  sprintf(s_line, "offline: stopped, %u frames, %u dropped, %u bytes\r\n",
          (unsigned)rec_frames(), (unsigned)rec_dropped(), (unsigned)rec_bytes_out());
  log_str(s_line);
  log_flush();
  rec_release();
  agent_reset();
  return 1;
}

/* Sent recordings stay here as "<name>.sent", in case the computer loses its copy.
 * Only the last few: the oldest names go first. */
#define SENT_KEEP 20

static void keep_sent(const char* src)
{
  char dst[192];
  sprintf(dst, "%s", src);
  strcpy(dst + strlen(dst) - 4, ".sent");
  sceIoRemove(dst);
  if (sceIoRename(src, dst) < 0)
    sceIoRemove(src);               /* it must not be sent again every time */
}

static void prune_sent(void)
{
  char path[192], oldest[128];
  SceIoDirent e;
  int count, rounds;
  for (rounds = 0; rounds < 8; rounds++) {
    SceUID dir;
    sprintf(path, "%s/rec", s_dir);
    dir = sceIoDopen(path);
    if (dir < 0)
      return;
    count = 0;
    oldest[0] = 0;
    memset(&e, 0, sizeof(e));
    while (sceIoDread(dir, &e) > 0) {
      int n = (int)strlen(e.d_name);
      if (n > 5 && n < (int)sizeof(oldest) && strcmp(e.d_name + n - 5, ".sent") == 0) {
        /* "<hash8>_<date>-<time>": compare from the date on */
        count++;
        if (!oldest[0] || (n > 9 && strcmp(e.d_name + 9, oldest + 9) < 0))
          strcpy(oldest, e.d_name);
      }
      memset(&e, 0, sizeof(e));
    }
    sceIoDclose(dir);
    if (count <= SENT_KEEP)
      return;
    sprintf(path, "%s/rec/%s", s_dir, oldest);
    if (sceIoRemove(path) < 0)
      return;
  }
}

/* Copies every recording to the Mac (host0:/recordings/) and keeps it here as sent. */
static void upload_recordings(void)
{
  SceUID dir;
  SceIoDirent e;
  uint8_t* buf;
  char path[96];
  int sent = 0;

  sprintf(path, "%s/rec", s_dir);
  dir = sceIoDopen(path);
  if (dir < 0)
    return;
  buf = (uint8_t*)rec_alloc(16 * 1024);
  if (!buf) {
    sceIoDclose(dir);
    log_str("upload: no memory now, the recordings stay on the PSP\r\n");
    log_flush();
    return;
  }
  sceIoMkdir("host0:/recordings", 0777);

  memset(&e, 0, sizeof(e));
  while (sceIoDread(dir, &e) > 0) {
    char src[192], part[192], dst[192];
    int n = (int)strlen(e.d_name), ok = 1;
    SceUID in, out;

    if (n < 5 || strcmp(e.d_name + n - 4, ".rec") != 0) {
      memset(&e, 0, sizeof(e));
      continue;
    }
    sprintf(src, "%s/rec/%s", s_dir, e.d_name);
    sprintf(part, "host0:/recordings/%s.part", e.d_name);
    sprintf(dst, "host0:/recordings/%s", e.d_name);
    in = sceIoOpen(src, PSP_O_RDONLY, 0);
    out = sceIoOpen(part, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (in < 0 || out < 0) {
      ok = 0;
    } else {
      int r;
      while ((r = sceIoRead(in, buf, 16 * 1024)) > 0) {
        if (sceIoWrite(out, buf, r) != r) {
          ok = 0;
          break;
        }
        while (ms_busy())
          idle_delay(100 * 1000);
        if (notice_count())
          notice_draw();            /* a card on screen must not stand still meanwhile */
      }
      if (r < 0)
        ok = 0;
    }
    if (in >= 0) sceIoClose(in);
    if (out >= 0) sceIoClose(out);
    if (ok && sceIoRename(part, dst) >= 0) {
      ms_begin("sent recording");
      keep_sent(src);
      ms_end();
      sent++;
      log_line("uploaded to the Mac: ", e.d_name);
    } else {
      log_line("upload failed (kept on the PSP): ", e.d_name);
    }
    memset(&e, 0, sizeof(e));
  }
  sceIoDclose(dir);
  rec_free(buf);
  if (sent) {
    ms_begin("old recordings");
    prune_sent();
    ms_end();
  }
  log_flush();
  if (sent)
    notice_push_info("RETROACHIEVEMENTS - SYNC", "Offline play sent to your Mac",
                     "The Mac bridge replays it into xeRAbora now");
}


/* ---------------- main loop ---------------- */

static int send_hello(void)
{
  sprintf(s_line, "PSP for xeRAbora %s%s\n%s\n%s\n%s\n%s", VERSION_STR, s_ps1 ? " PS1" : "", s_serial, s_hash,
          s_title, s_version);
  return agent_send("HELO", s_line, (uint32_t)strlen(s_line));
}

static void poll_rx(void)
{
  int n;
  /* drain everything the Mac has sent */
  while ((n = usb_link_read(s_rx, (int)sizeof(s_rx), 0)) > 0)
    agent_rx(s_rx, n);
}

static void session(SceUID thid)
{
  unsigned last_hello, last_vc = 0, skipped = 0;
  int was_streaming = 0, first_frame = 0;

  agent_reset();
  send_hello();
  last_hello = sceKernelGetSystemTimeLow();

  for (;;) {
    poll_rx();
    set_sync_step();
    ms_report();
    if (s_log_len > 0)
      log_later(); /* e.g. an unlock line from agent_on_unlock() */

    if (agent_streaming() != was_streaming) {
      was_streaming = agent_streaming();
      first_frame = was_streaming;
      s_rejected = 0;               /* the log line below counts from here */
      /* high priority only while streaming: the thread sleeps until vblank,
         reads ~30 us of memory, then sleeps in the USB write */
      sceKernelChangeThreadPriority(thid, was_streaming ? PRIO_STREAM : PRIO_NORMAL);
      if (was_streaming)
        sprintf(s_line, "watch list loaded: %u entries, %u pointer nodes, %u bytes per snapshot\r\n",
                (unsigned)agent_watch_count(), (unsigned)agent_node_count(), (unsigned)agent_snap_bytes());
      else
        sprintf(s_line, "streaming stopped\r\n");
      log_str(s_line);
      log_later();
      if (was_streaming)
        save_list_later();
    }

    if (!agent_streaming()) {
      /* no watch list yet: repeat HELO every 2 s (the bridge may start later) */
      if (sceKernelGetSystemTimeLow() - last_hello > 2000 * 1000) {
        if (send_hello() < 0)
          return; /* the Mac went away */
        last_hello = sceKernelGetSystemTimeLow();
      }
      idle_delay(50 * 1000);
      continue;
    }

    draw_step();
    {
      unsigned vc = (unsigned)sceDisplayGetVcount();
      if (last_vc != 0 && vc > last_vc + 1)
        skipped += vc - last_vc - 1;
      last_vc = vc;
      agent_capture(vc, clock_us, skipped);
    }
    card_report();

    if (agent_send_captured() < 0)
      return; /* the Mac went away */

    if (first_frame) {
      sprintf(s_line, "first snapshot sent (%u reads outside user RAM -> zeros)\r\n", (unsigned)s_rejected);
      log_str(s_line);
      log_later();
      first_frame = 0;
    }
  }
}

static int agent_thread(SceSize args, void* argp)
{
  char report[512];
  int rc;
  SceUID thid = sceKernelGetThreadId();

  (void)args; (void)argp;

  find_dir();
  rotate_log();
  s_log_sema = sceKernelCreateSema("RAAgentLogSema", 0, 1, 1, NULL);
  s_ps1 = agent_ps1 = (sceKernelInitKeyConfig() == PSP_INIT_KEYCONFIG_POPS);
  identify_game();
  log_flush();
  if (s_ps1) {
    wait_ps1_code();
    log_str("readable RA range: 0x000000 - 0x1FFFFF (PS1 RAM at 0x09800000)\r\n");
  } else {
    log_str("readable RA range: 0x00800000 - 0x02000000 (user RAM)\r\n");
  }
  hook_display();
  log_str(hook_savedata() ? "savedata: memory stick writes pause while the game saves\r\n"
                          : "savedata: hook not found\r\n");
  chime_start();
  if (s_ps1)
    start_card_poll();
  start_diag();                    /* GPU hooks for every game; one diag report after 20 s */
  log_flush();

  if (s_ps1)
    load_usb_driver();
  if (option("nousb.txt")) {
    /* e.g. a PSP Go with Bluetooth on: play offline, sync later without the file */
    rc = -1;
    log_str("USB: off (nousb.txt), offline recording only\r\n");
  } else {
    rc = usb_link_start(report, sizeof(report));
    log_str(report);
    log_str(rc < 0 ? "USB: FAILED (offline recording still works)\r\n" : "USB: ready, waiting for the Mac\r\n");
  }
  log_flush();

  io_start();
  check_start();
  s_write_sema = sceKernelCreateSema("RAAgentRecSema", 0, 0, 2, NULL);
  {
    SceUID w = sceKernelCreateThread("RAAgentRecWriter", writer_thread, 0x50, 0x2000, 0, NULL);
    if (w >= 0)
      sceKernelStartThread(w, 0, NULL);
    if (rc >= 0) {
      SceUID c = sceKernelCreateThread("RAAgentConnect", connector_thread, PRIO_NORMAL, 0x1000, 0, NULL);
      if (c >= 0)
        sceKernelStartThread(c, 0, NULL);
    }
  }

  for (;;) {
    unsigned since = sceKernelGetSystemTimeLow();

    /* wait for the Mac; after OFFLINE_GRACE_US without it, record if we can */
    while (!s_connected && sceKernelGetSystemTimeLow() - since < OFFLINE_GRACE_US)
      idle_delay(100 * 1000);
    if (!s_connected) {
      if (!record_offline(thid)) {
        /* no cached list for this game: just wait for the Mac */
        while (!s_connected)
          idle_delay(200 * 1000);
      }
    }

    log_str("Mac connected\r\n");
    log_flush();
    sceKernelDelayThread(200 * 1000);
    upload_recordings();
    session(thid);
    sceKernelChangeThreadPriority(thid, PRIO_NORMAL);
    log_str("Mac disconnected\r\n");
    log_flush();
    s_connected = 0; /* the connector thread waits for the next connection */
    sceKernelDelayThread(500 * 1000);
  }
  return 0;
}

int module_start(SceSize args, void* argp)
{
  SceUID th = sceKernelCreateThread("RAAgent", agent_thread, PRIO_NORMAL, 0x8000, 0, NULL);
  if (th >= 0)
    sceKernelStartThread(th, args, argp);
  return 0;
}

int module_stop(SceSize args, void* argp)
{
  (void)args; (void)argp;
  return 0;
}
