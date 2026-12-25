# Third-party work

PSP for xeRAbora is a small part of a bigger picture. It stands on these
projects, and thanks every one of them.

| Project | What we use | License |
|---|---|---|
| [xeRAbora](https://github.com/hacan359/xerabora) by hacan359 | The client that talks to RetroAchievements, and its console protocol. The PSP speaks it; nothing works without it. The Windows zip includes its client, `xerabora.exe` 2.5.0 | MIT (`LICENSE-xeRAbora.txt` in the zip) |
| [rcheevos](https://github.com/RetroAchievements/rcheevos) | The PSP hash (our `src/ra_hash.c` follows `rc_hash_psp`), the MD5 code in `src/md5.c` (from Aladdin Enterprises), and the rule checks for offline cards: the trigger files in `third_party/rcheevos`, at the same commit as the xeRAbora client | MIT; MD5: zlib-style (header of `src/md5.c`) |
| [PSPLINK](https://github.com/pspdev/psplinkusb) | `usbhostfs.prx` on the PSP and `usbhostfs_pc` on the computer: the USB link | BSD, see `third_party/psplink/LICENSE` and `mac/usbhostfs_pc/LICENSE_PSPLINK` |
| [libusb](https://libusb.info) | USB access for `usbhostfs_pc`; the source ships as `mac/libusb-1.0.30.tar.bz2`, built on your Mac and, for Windows, by `win/build_usbhostfs.sh` (rebuild it with your own libusb the same way) | LGPL 2.1 |
| [Cygwin](https://cygwin.com) | `cygwin1.dll`, which runs `usbhostfs_pc.exe` on Windows; source at cygwin.com | LGPL 3 |
| [Python](https://python.org), Tcl/Tk and [PyInstaller](https://pyinstaller.org) | `PSP for xeRAbora.exe` is the bridge and its window, packed into one file | PSF license; Tcl/Tk BSD-style; PyInstaller's bootloader exception |
| [Inter](https://rsms.me/inter/) by Rasmus Andersson | The typeface of the unlock banner, rendered to bitmaps in `src/font_data.c` by `tools/make_fonts.py` | SIL Open Font License 1.1, https://openfontlicense.org |
| [M PLUS 1p](https://github.com/google/fonts/tree/main/ofl/mplus1p) by The M+ Project Authors | The typeface of the achievements screen in the XMB, rendered to bitmaps in `app/fonts.c` by `tools/make_xmb_fonts.py` | SIL Open Font License 1.1, `app/OFL-MPLUS1p.txt` |
| [zlib](https://zlib.net) | Unpacks the games' icons and packs the trophy icon, linked into `xmb.prx` | zlib license |
| [ARK](https://github.com/PSP-Arkfive/ARK-5) (XmbControl, by Total_Noob, Frostegater and the ARK team) and [RCOMage](https://github.com/kakaroto/RCOMage) by ZiNgA BuRgA | No code of theirs is here. Reading them showed how items are added to the XMB and how its icon file is built. Thank you! | GPL 3; LGPL 2.1 |
| [PSPSDK / pspdev](https://github.com/pspdev) | The toolchain that builds the plugin | BSD and others |

Achievement data, titles and badges come from
[RetroAchievements](https://retroachievements.org) through the xeRAbora
client. This repository holds none of it.
