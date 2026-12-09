# Third-party work

PSP for xeRAbora is a small part of a bigger picture. It stands on these
projects, and thanks every one of them.

| Project | What we use | License |
|---|---|---|
| [xeRAbora](https://github.com/hacan359/xerabora) by hacan359 | The client that talks to RetroAchievements, and its console protocol. The PSP speaks it; nothing works without it. | see its repository |
| [rcheevos](https://github.com/RetroAchievements/rcheevos) | The PSP hash (our `src/ra_hash.c` follows `rc_hash_psp`) and the MD5 code in `src/md5.c`, which rcheevos ships from Aladdin Enterprises | MIT; MD5: zlib-style (header of `src/md5.c`) |
| [PSPLINK](https://github.com/pspdev/psplinkusb) | `usbhostfs.prx` on the PSP and `usbhostfs_pc` on the computer: the USB link | BSD, see `third_party/psplink/LICENSE` and `mac/usbhostfs_pc/LICENSE_PSPLINK` |
| [libusb](https://libusb.info) | USB access for `usbhostfs_pc`; the source ships as `mac/libusb-1.0.30.tar.bz2` and is built on your Mac | LGPL 2.1 |
| [Inter](https://rsms.me/inter/) by Rasmus Andersson | The typeface of the unlock banner, rendered to bitmaps in `src/font_data.c` by `tools/make_fonts.py` | SIL Open Font License 1.1, https://openfontlicense.org |
| [PSPSDK / pspdev](https://github.com/pspdev) | The toolchain that builds the plugin | BSD and others |

Achievement data, titles and badges come from
[RetroAchievements](https://retroachievements.org) through the xeRAbora
client. This repository holds none of it.
