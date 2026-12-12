# popstest: PS1 (POPS) feasibility test

A one-off plugin for PS1 games on a real PSP. Load it with
`pops, ms0:/SEPLUGINS/popstest/popstest.prx, on`. Build: `make` here.

Results on a PSP-3000, ARK-5, Spyro the Dragon (SCUS-94228), Dec 2026:

- The plugin runs under POPS (key config 0x300) and sees the game's
  EBOOT.PBP (DATA.PSAR starts with `PSISOIMG0000`).
- Free memory under POPS: about 1.3 MB kernel, 21 MB user.
- PS1 RAM (2 MB) is at PSP 0x09800000: the gem counter at PS1 0x075860
  went 4 -> 7 between two dumps; the PS1 kernel stub is at the start.
- USB: the system does not load the USB bus driver under POPS
  (sceUsbStart fails with 0x8002013A). After loading `flash0:/kd/usb.prx`
  first, usbhostfs starts and host0: can be written.
- Dumping user memory straight from the game's pages with sceIoWrite hung
  the PSP; copying through a kernel buffer first works (24 MB in ~4 s).
