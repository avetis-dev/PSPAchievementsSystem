#!/bin/bash
# Builds usbhostfs_pc (PSPLINK, BSD license) for this computer and, if you
# agree, installs the udev rule that lets you use the PSP without root.
# Needs a C compiler and make. Uses the system libusb-1.0 when its headers are
# installed (pkg-config libusb-1.0), otherwise builds the bundled copy.
set -e
cd "$(dirname "$0")"

LIBUSB=libusb-1.0.30
DEPS="$PWD/deps"
SRC="-I usbhostfs -I usbhostfs_pc"
FLAGS="-O2 -w -DPC_SIDE -D_FILE_OFFSET_BITS=64"

command -v cc >/dev/null 2>&1 || { echo ">>> No C compiler: install gcc (or clang) and make, then run this again."; exit 1; }

if pkg-config --exists libusb-1.0 2>/dev/null; then
  echo ">>> Building usbhostfs_pc with the system libusb-1.0..."
  cc $FLAGS $SRC $(pkg-config --cflags libusb-1.0) usbhostfs_pc/main.c -o usbhostfs_pc_bin \
     $(pkg-config --libs libusb-1.0) -lpthread
else
  if [ ! -f "$DEPS/lib/libusb-1.0.a" ]; then
    echo ">>> libusb-1.0 headers not found: building the bundled $LIBUSB (1-2 minutes)..."
    WORK="$(mktemp -d /tmp/psp-xerabora-libusb.XXXXXX)"
    LOGS="$PWD/logs"
    mkdir -p "$LOGS"
    tar xjf "$LIBUSB.tar.bz2" -C "$WORK"
    (
      cd "$WORK/$LIBUSB"
      ./configure --prefix="$WORK/deps" --disable-shared --enable-static --disable-udev > "$LOGS/libusb-configure.log" 2>&1
      make -j4 > "$LOGS/libusb-make.log" 2>&1
      make install > "$LOGS/libusb-install.log" 2>&1
    ) || { echo ">>> libusb build FAILED. See logs/libusb-*.log"; rm -rf "$WORK"; exit 1; }
    rm -rf "$DEPS"
    cp -R "$WORK/deps" "$DEPS"
    rm -rf "$WORK"
  fi
  echo ">>> Building usbhostfs_pc with the bundled libusb..."
  LIBS_PRIVATE=$(sed -n 's/^Libs.private: //p' "$DEPS/lib/pkgconfig/libusb-1.0.pc")
  cc $FLAGS $SRC -I "$DEPS/include/libusb-1.0" usbhostfs_pc/main.c -o usbhostfs_pc_bin \
     "$DEPS/lib/libusb-1.0.a" $LIBS_PRIVATE -lpthread
fi
echo ">>> usbhostfs_pc is ready."

RULE=99-psp-for-xerabora.rules
if [ -f "/etc/udev/rules.d/$RULE" ] || [ "$(id -u)" = "0" ]; then
  exit 0
fi
echo ""
echo "To use the PSP without root, Linux needs a udev rule (one file in /etc/udev/rules.d)."
read -r -p "Install it now with sudo? [Y/n] " ans
case "$ans" in
  [nN]*)
    echo "Skipped. Later:  sudo cp $RULE /etc/udev/rules.d/ && sudo udevadm control --reload-rules && sudo udevadm trigger" ;;
  *)
    sudo cp "$RULE" /etc/udev/rules.d/ && sudo udevadm control --reload-rules && sudo udevadm trigger \
      && echo ">>> Rule installed. If the PSP is plugged in, unplug it and plug it in again." ;;
esac
