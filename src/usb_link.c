/*
 * usb_link.c - see usb_link.h
 */
#include <pspsdk.h>
#include <pspkernel.h>
#include <pspmodulemgr.h>
#include <pspusb.h>
#include <systemctrl.h>
#include <string.h>

#include "usb_link.h"

/* from psplinkusb/usbhostfs/usbhostfs.h and usbasync.h */
#define HOSTFS_MODULE_NAME  "USBHostFS"
#define HOSTFS_LIBRARY      "USBHostFS_driver"
#define HOSTFS_DRIVER_NAME  "USBHostFSDriver"
#define HOSTFS_DRIVER_PID   0x1C9
#define MAX_ASYNC_BUFFER    4096

struct AsyncEndpoint
{
  unsigned char buffer[MAX_ASYNC_BUFFER];
  int read_pos;
  int write_pos;
  int size;
};

/* NID = first 4 bytes of SHA-1 of the function name (checked with psp-build-exports) */
#define NID_usbAsyncRegister        0x75246D41
#define NID_usbAsyncWrite           0x5D1F19A0
#define NID_usbAsyncReadWithTimeout 0xE4C00162
#define NID_usbWaitForConnect       0xFF18E862

typedef int (*fn_register)(unsigned int chan, struct AsyncEndpoint* endp);
typedef int (*fn_write)(unsigned int chan, const void* data, int len);
typedef int (*fn_read_timeout)(unsigned int chan, unsigned char* data, int len, int timeout);
typedef int (*fn_wait_connect)(void);

static fn_register     p_register;
static fn_write        p_write;
static fn_read_timeout p_read;
static fn_wait_connect p_wait;

static struct AsyncEndpoint s_endpoint __attribute__((aligned(64)));

/* ---- tiny report helpers (no sprintf needed) ---- */
static char* s_rep;
static int   s_rep_size, s_rep_len;

static void rep(const char* s)
{
  while (*s && s_rep_len < s_rep_size - 1)
    s_rep[s_rep_len++] = *s++;
  s_rep[s_rep_len] = '\0';
}

static void rep_hex(int v)
{
  static const char hex[] = "0123456789ABCDEF";
  char t[11] = "0x00000000";
  int i;
  for (i = 0; i < 8; i++)
    t[9 - i] = hex[((unsigned)v >> (i * 4)) & 0xF];
  rep(t);
}

static void rep_step(const char* what, int rc)
{
  rep("usb: ");
  rep(what);
  rep(" -> ");
  rep_hex(rc);
  rep(rc < 0 ? "  (ERROR)\r\n" : "\r\n");
}

static int load_usbhostfs(void)
{
  static const char* paths[] = { "ms0:/SEPLUGINS/pspforxerabora/usbhostfs.prx", "ef0:/SEPLUGINS/pspforxerabora/usbhostfs.prx",
                                 "ms0:/SEPLUGINS/usbhostfs.prx", "ef0:/SEPLUGINS/usbhostfs.prx" };
  int i, status = 0;
  SceUID mod = -1;

  if (sceKernelFindModuleByName(HOSTFS_MODULE_NAME) != NULL)
    return 0; /* already loaded (for example by PSPLINK) */

  for (i = 0; i < 4 && mod < 0; i++)
    mod = sceKernelLoadModule(paths[i], 0, NULL);
  if (mod < 0)
    return mod;

  return sceKernelStartModule(mod, 0, NULL, &status, NULL);
}

int usb_link_start(char* report, int report_size)
{
  int rc;

  s_rep = report;
  s_rep_size = report_size;
  s_rep_len = 0;
  report[0] = '\0';

  rc = load_usbhostfs();
  rep_step("load usbhostfs.prx", rc);
  if (rc < 0)
    return rc;

  p_register = (fn_register)    sctrlHENFindFunction(HOSTFS_MODULE_NAME, HOSTFS_LIBRARY, NID_usbAsyncRegister);
  p_write    = (fn_write)       sctrlHENFindFunction(HOSTFS_MODULE_NAME, HOSTFS_LIBRARY, NID_usbAsyncWrite);
  p_read     = (fn_read_timeout)sctrlHENFindFunction(HOSTFS_MODULE_NAME, HOSTFS_LIBRARY, NID_usbAsyncReadWithTimeout);
  p_wait     = (fn_wait_connect)sctrlHENFindFunction(HOSTFS_MODULE_NAME, HOSTFS_LIBRARY, NID_usbWaitForConnect);
  rc = (p_register && p_write && p_read && p_wait) ? 0 : -1;
  rep_step("find usbhostfs functions", rc);
  if (rc < 0)
    return rc;

  rc = sceUsbStart(PSP_USBBUS_DRIVERNAME, 0, 0);
  rep_step("sceUsbStart(bus)", rc);
  if (rc < 0)
    return rc;

  rc = sceUsbStart(HOSTFS_DRIVER_NAME, 0, 0);
  rep_step("sceUsbStart(hostfs)", rc);
  if (rc < 0)
    return rc;

  rc = sceUsbActivate(HOSTFS_DRIVER_PID);
  rep_step("sceUsbActivate", rc);
  if (rc < 0)
    return rc;

  memset(&s_endpoint, 0, sizeof(s_endpoint));
  rc = p_register(USB_LINK_CHANNEL, &s_endpoint);
  rep_step("usbAsyncRegister(4)", rc);
  return rc < 0 ? rc : 0;
}

void usb_link_wait_connect(void)
{
  p_wait();
}

int usb_link_write(const void* data, int len)
{
  return p_write(USB_LINK_CHANNEL, data, len);
}

int usb_link_read(void* data, int len, int timeout_us)
{
  return p_read(USB_LINK_CHANNEL, (unsigned char*)data, len, timeout_us);
}
