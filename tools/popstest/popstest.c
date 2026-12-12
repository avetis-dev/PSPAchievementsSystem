/*
 * popstest - a one-off test for PS1 games (POPS) on a real PSP. MIT license.
 *
 * Load it for PS1 games only, in SEPLUGINS/PLUGINS.TXT:
 *   pops, ms0:/SEPLUGINS/popstest/popstest.prx, on
 *
 * It sends nothing to RetroAchievements. It writes ms0:/SEPLUGINS/popstest/log.txt:
 *  1. that it runs under POPS, which game file, how much memory is free;
 *  2. only with an empty usb.txt in its folder: whether the USB link
 *     (usbhostfs.prx from the main plugin's folder) starts in POPS, and
 *     whether the computer's host0: folder can be written;
 *  3. the game's RetroAchievements hash, computed from the EBOOT.PBP;
 *  4. on L + R + SELECT (up to 3 times): a dump of user memory
 *     (0x08800000 - 0x0A000000) and of the scratchpad, to find where POPS
 *     keeps the 2 MB of PS1 RAM.
 */
#include <pspsdk.h>
#include <pspkernel.h>
#include <pspinit.h>
#include <pspiofilemgr.h>
#include <pspctrl.h>
#include <pspsysmem_kernel.h>
#include <psputilsforkernel.h>
#include <string.h>
#include <stdio.h>

#include "usb_link.h"
#include "ra_hash_ps1.h"

PSP_MODULE_INFO("PopsTest", 0x1007, 1, 0);

#define DIR      "ms0:/SEPLUGINS/popstest"
#define DUMP_LO  0x08800000u
#define DUMP_HI  0x0A000000u
#define CHUNK    0x10000u

static char s_log[4096];
static int  s_len;
static char s_line[256];

static void log_str(const char* s)
{
  while (*s && s_len < (int)sizeof(s_log) - 1)
    s_log[s_len++] = *s++;
  s_log[s_len] = '\0';
}

static void log_flush(void)
{
  SceUID fd = sceIoOpen(DIR "/log.txt", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777);
  if (fd >= 0) {
    sceIoWrite(fd, s_log, s_len);
    sceIoClose(fd);
  }
  s_len = 0;
  s_log[0] = '\0';
}

static uint32_t now_ms(void)
{
  return sceKernelGetSystemTimeLow() / 1000;
}

/* the PBP header: magic, version, 8 offsets; DATA.PSAR starts at offset 7 */
static void log_pbp(const char* path)
{
  uint32_t hdr[10];
  char magic[16];
  SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
  if (fd < 0) {
    sprintf(s_line, "pbp: cannot open (0x%08X)\r\n", fd);
    log_str(s_line);
    return;
  }
  memset(magic, 0, sizeof(magic));
  if (sceIoRead(fd, hdr, sizeof(hdr)) == sizeof(hdr)) {
    sceIoLseek32(fd, hdr[9], PSP_SEEK_SET);
    sceIoRead(fd, magic, 15);
    sprintf(s_line, "pbp: DATA.PSAR at 0x%08X starts with \"%.14s\"\r\n", (unsigned)hdr[9], magic);
    log_str(s_line);
  }
  sceIoClose(fd);
}

static void log_bytes(const char* what, uint32_t addr, int n)
{
  const volatile uint8_t* p = (const volatile uint8_t*)addr;
  int i;
  sprintf(s_line, "%s 0x%08X:", what, (unsigned)addr);
  log_str(s_line);
  for (i = 0; i < n; i++) {
    sprintf(s_line, " %02X", p[i]);
    log_str(s_line);
  }
  log_str("\r\n");
}

/* ---- the RetroAchievements hash of the PS1 game ---- */

static int psp_inflate(uint8_t* dst, uint32_t dst_size, const uint8_t* src, uint32_t src_size)
{
  (void)src_size;
  return sceKernelDeflateDecompress(dst, dst_size, src, NULL);
}

static void hash_log_line(const char* line)
{
  log_str(line);
  log_str("\r\n");
  if (s_len > (int)sizeof(s_log) - 512)
    log_flush();
}

static void log_hash(const char* file)
{
  char hash[33] = "";
  ra_ps1_info info;
  uint32_t t0;
  int rc;
  SceUID blk = sceKernelAllocPartitionMemory(2, "PopsTestHash", PSP_SMEM_High, RA_PS1_WORK_BYTES, NULL);
  if (blk < 0) {
    sprintf(s_line, "hash: no memory (0x%08X)\r\n", blk);
    log_str(s_line);
    return;
  }
  ra_hash_ps1_set_log(hash_log_line);
  t0 = now_ms();
  rc = ra_hash_ps1_pbp(file, psp_inflate, (uint8_t*)sceKernelGetBlockHeadAddr(blk), hash, &info);
  sceKernelFreePartitionMemory(blk);
  if (rc == 0)
    sprintf(s_line, "RA hash: %s  (disc %s, %s, %u bytes, %u ms)\r\n", hash, info.disc_id, info.exe_name,
            (unsigned)info.exe_bytes, (unsigned)(now_ms() - t0));
  else
    sprintf(s_line, "RA hash: FAILED rc %d at step %d (disc %s, exe \"%s\")\r\n", rc, info.step, info.disc_id,
            info.exe_name);
  log_str(s_line);
}

/* ---- USB: does the link start under POPS, and can host0: be written? ---- */

static int usb_thread(SceSize args, void* argp)
{
  SceUID fd;
  uint32_t t0 = now_ms();
  (void)args; (void)argp;

  usb_link_wait_connect();
  sprintf(s_line, "usb: the computer connected after %u s\r\n", (unsigned)((now_ms() - t0) / 1000));
  log_str(s_line);
  sceKernelDelayThread(1000 * 1000);
  fd = sceIoOpen("host0:/popstest.txt", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
  if (fd >= 0) {
    static const char msg[] = "PSP for xeRAbora: the USB link works in a PS1 game.\r\n";
    sceIoWrite(fd, msg, sizeof(msg) - 1);
    sceIoClose(fd);
    log_str("usb: host0:/popstest.txt written - USB WORKS IN POPS\r\n");
  } else {
    sprintf(s_line, "usb: host0: write failed (0x%08X)\r\n", fd);
    log_str(s_line);
  }
  log_flush();
  return 0;
}

/* ---- memory dumps ---- */

static uint8_t* s_buf;   /* CHUNK bytes from the kernel partition */

static void dump(int n)
{
  char path[64];
  SceUID fd;
  uint32_t a, t0 = now_ms();
  int ok = 1;

  sprintf(s_line, "dump %d: starting (game time %u s)\r\n", n, (unsigned)(t0 / 1000));
  log_str(s_line);
  log_flush();
  if (!s_buf) {
    log_str("dump: no buffer\r\n");
    log_flush();
    return;
  }

  sprintf(path, DIR "/ram%d.bin", n);
  fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
  if (fd < 0) {
    sprintf(s_line, "dump %d: cannot create (0x%08X)\r\n", n, fd);
    log_str(s_line);
    log_flush();
    return;
  }
  for (a = DUMP_LO; a < DUMP_HI; a += CHUNK) {
    const volatile uint32_t* src = (const volatile uint32_t*)a;
    uint32_t* dst = (uint32_t*)s_buf;
    uint32_t i;
    for (i = 0; i < CHUNK / 4; i++)
      dst[i] = src[i];
    if (sceIoWrite(fd, s_buf, CHUNK) != (int)CHUNK) {
      ok = 0;
      break;
    }
    if (((a + CHUNK - DUMP_LO) & 0x3FFFFF) == 0) {   /* every 4 MB */
      sprintf(s_line, "dump %d: %u MB\r\n", n, (unsigned)((a + CHUNK - DUMP_LO) >> 20));
      log_str(s_line);
      log_flush();
    }
  }
  sceIoClose(fd);

  sprintf(path, DIR "/scratch%d.bin", n);
  fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
  if (fd >= 0) {
    memcpy(s_buf, (const void*)0x00010000u, 0x4000);
    sceIoWrite(fd, s_buf, 0x4000);
    sceIoClose(fd);
  }
  sprintf(s_line, "dump %d: user memory 0x%08X-0x%08X %s in %u ms\r\n", n,
          (unsigned)DUMP_LO, (unsigned)DUMP_HI, ok ? "saved" : "FAILED", (unsigned)(now_ms() - t0));
  log_str(s_line);
  log_bytes("bytes at", 0x09800000u, 32);
  log_flush();
}

/* Under POPS the system does not load the USB bus driver: load it first. */
static int load_usb_driver(void)
{
  int status = 0;
  SceUID mod;
  if (sceKernelFindModuleByName("sceUSB_Driver") != NULL)
    return 1;
  mod = sceKernelLoadModule("flash0:/kd/usb.prx", 0, NULL);
  if (mod < 0)
    return mod;
  return sceKernelStartModule(mod, 0, NULL, &status, NULL);
}

static int file_exists(const char* path)
{
  SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
  if (fd < 0)
    return 0;
  sceIoClose(fd);
  return 1;
}

static int main_thread(SceSize args, void* argp)
{
  char report[512];
  const char* file;
  int rc, dumps = 0;
  SceCtrlData pad;
  (void)args; (void)argp;

  sceIoMkdir(DIR, 0777);
  sceKernelDelayThread(2 * 1000 * 1000);

  log_str("=== popstest ===\r\n");
  file = sceKernelInitFileName();
  sprintf(s_line, "key config: 0x%03X (0x300 = POPS), apitype: 0x%03X, model: %d\r\n",
          sceKernelInitKeyConfig(), sceKernelInitApitype(), sceKernelGetModel());
  log_str(s_line);
  sprintf(s_line, "file: %s\r\n", file ? file : "(none)");
  log_str(s_line);
  if (file) {
    log_pbp(file);
    log_flush();
    log_hash(file);
  }
  sprintf(s_line, "free memory: kernel %u KB (largest %u KB), user %u KB (largest %u KB)\r\n",
          (unsigned)(sceKernelPartitionTotalFreeMemSize(1) / 1024), (unsigned)(sceKernelPartitionMaxFreeMemSize(1) / 1024),
          (unsigned)(sceKernelPartitionTotalFreeMemSize(2) / 1024), (unsigned)(sceKernelPartitionMaxFreeMemSize(2) / 1024));
  log_str(s_line);
  log_flush();

  {
    SceUID blk = sceKernelAllocPartitionMemory(1, "PopsTestBuf", PSP_SMEM_Low, CHUNK, NULL);
    if (blk >= 0)
      s_buf = (uint8_t*)sceKernelGetBlockHeadAddr(blk);
    sprintf(s_line, "dump buffer: %s\r\n", s_buf ? "ok" : "FAILED");
    log_str(s_line);
  }

  rc = -1;
  if (!file_exists(DIR "/usb.txt")) {
    log_str("usb: off (put an empty usb.txt here to test it)\r\n");
  } else {
    rc = load_usb_driver();
    sprintf(s_line, "usb: load flash0:/kd/usb.prx -> 0x%08X\r\n", rc);
    log_str(s_line);
    log_flush();
    if (rc >= 0) {
      rc = usb_link_start(report, sizeof(report));
      log_str(report);
      log_str(rc < 0 ? "usb: FAILED to start under POPS\r\n" : "usb: started, waiting for the computer\r\n");
    }
  }
  log_flush();
  if (rc >= 0) {
    SceUID th = sceKernelCreateThread("PopsTestUsb", usb_thread, 0x40, 0x1000, 0, NULL);
    if (th >= 0)
      sceKernelStartThread(th, 0, NULL);
  }

  log_str("ready: press L + R + SELECT in the game to save a memory dump (3 at most)\r\n");
  log_flush();
  sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
  while (dumps < 3) {
    sceKernelDelayThread(100 * 1000);
    sceCtrlPeekBufferPositive(&pad, 1);
    if ((pad.Buttons & (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER | PSP_CTRL_SELECT)) ==
        (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER | PSP_CTRL_SELECT)) {
      dump(++dumps);
      while (1) { /* wait for release */
        sceKernelDelayThread(100 * 1000);
        sceCtrlPeekBufferPositive(&pad, 1);
        if (!(pad.Buttons & PSP_CTRL_SELECT))
          break;
      }
    }
  }
  log_str("done: 3 dumps saved\r\n");
  log_flush();
  return 0;
}

int module_start(SceSize args, void* argp)
{
  SceUID th = sceKernelCreateThread("PopsTest", main_thread, 0x40, 0x4000, 0, NULL);
  if (th >= 0)
    sceKernelStartThread(th, args, argp);
  return 0;
}

int module_stop(SceSize args, void* argp)
{
  (void)args; (void)argp;
  return 0;
}
