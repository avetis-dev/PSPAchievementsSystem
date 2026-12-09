/*
 * usb_link.h - data channel between the PSP and the computer over the USB cable.
 *
 * Uses usbhostfs.prx from PSPLINK (BSD license, pspdev/psplinkusb).
 * On the computer, usbhostfs_pc turns async channel N into TCP port 10000+N,
 * so the computer side just connects to 127.0.0.1:10004 for our channel 4.
 */
#ifndef USB_LINK_H
#define USB_LINK_H

#define USB_LINK_CHANNEL 4  /* ASYNC_USER: channels 0..3 are reserved for psplink */

/* Loads usbhostfs.prx, starts USB and registers our channel.
 * Writes a short report of every step into report (for the log file).
 * Returns 0 on success, < 0 on error. */
int usb_link_start(char* report, int report_size);

/* Blocks until usbhostfs_pc on the computer is connected. */
void usb_link_wait_connect(void);

/* Returns bytes written, < 0 when the computer is not connected. */
int usb_link_write(const void* data, int len);

/* Reads what the computer sent. timeout_us < 0 waits forever.
 * Returns bytes read (0 if nothing arrived), < 0 on error. */
int usb_link_read(void* data, int len, int timeout_us);

#endif /* USB_LINK_H */
