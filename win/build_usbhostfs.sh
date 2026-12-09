#!/bin/bash
# Builds usbhostfs_pc.exe for Windows under Cygwin, with libusb (from the
# bundled source in mac/) linked in statically. Needs only cygwin1.dll next
# to it at run time.
#   win/build_usbhostfs.sh <output folder>
set -eo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$(mkdir -p "$1" && cd "$1" && pwd)"
WORK="$(mktemp -d)"
LIBUSB=libusb-1.0.30

tar xjf "$ROOT/mac/$LIBUSB.tar.bz2" -C "$WORK"
( cd "$WORK/$LIBUSB"
  EXTRA=""
  [ "$(uname -s)" = "Linux" ] && EXTRA="--disable-udev"   # only for a test build on Linux
  ./configure --prefix="$WORK/deps" --disable-shared --enable-static $EXTRA
  make -j4
  make install )

# libusb and what it links against, read straight from its .pc file
# (no pkg-config: on the GitHub runner another one shadows Cygwin's)
LIBS="-lusb-1.0 $(sed -n 's/^Libs.private: *//p' "$WORK/deps/lib/pkgconfig/libusb-1.0.pc")"
gcc -O2 -Wall -DPC_SIDE -DNO_UID_CHECK -D_FILE_OFFSET_BITS=64 \
    -I"$ROOT/mac/usbhostfs" -I"$ROOT/mac/usbhostfs_pc" -I"$WORK/deps/include/libusb-1.0" \
    "$ROOT/mac/usbhostfs_pc/main.c" -o "$OUT/usbhostfs_pc.exe" \
    -L"$WORK/deps/lib" $LIBS -lpthread
rm -rf "$WORK"
echo "$OUT/usbhostfs_pc.exe"
