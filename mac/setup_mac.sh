#!/bin/bash
# Builds usbhostfs_pc (PSPLINK, BSD license) for this Mac. Run once.
# Needs only Xcode Command Line Tools: libusb is built from the source bundled here,
# so no Homebrew is needed (works on Intel and Apple Silicon).
set -e
cd "$(dirname "$0")"

LIBUSB=libusb-1.0.30
DEPS="$PWD/deps"

if [ "$(uname)" = "Darwin" ] && ! xcode-select -p >/dev/null 2>&1; then
  echo ">>> Xcode Command Line Tools are missing. A window will open: click Install."
  echo ">>> When it has finished, run this script again:  bash setup_mac.sh"
  xcode-select --install || true
  exit 1
fi

if [ ! -f "$DEPS/lib/libusb-1.0.a" ]; then
  echo ">>> Building libusb (1-2 minutes)..."
  EXTRA=""
  [ "$(uname)" = "Linux" ] && EXTRA="--disable-udev"
  # libtool breaks on spaces in paths ("PSP-RA-Agent 3"): build in a temp folder without them
  WORK="$(mktemp -d /tmp/psp-ra-libusb.XXXXXX)"
  LOGS="$PWD/build-libusb"
  rm -rf "$LOGS" && mkdir -p "$LOGS"
  tar xjf "$LIBUSB.tar.bz2" -C "$WORK"
  (
    cd "$WORK/$LIBUSB"
    ./configure --prefix="$WORK/deps" --disable-shared --enable-static $EXTRA > "$LOGS/configure.log" 2>&1
    make -j4 > "$LOGS/make.log" 2>&1
    make install > "$LOGS/install.log" 2>&1
  ) || { echo ">>> libusb build FAILED. Send me the files in mac/build-libusb/*.log"; rm -rf "$WORK"; exit 1; }
  rm -rf "$DEPS"
  cp -R "$WORK/deps" "$DEPS"
  rm -rf "$WORK"
fi

echo ">>> Building usbhostfs_pc..."
LIBS_PRIVATE=$(sed -n 's/^Libs.private: //p' "$DEPS/lib/pkgconfig/libusb-1.0.pc")
if [ "$(uname)" = "Darwin" ]; then
  LIBS_PRIVATE="$LIBS_PRIVATE -lobjc -framework IOKit -framework CoreFoundation -framework Security"
fi
cc -O2 -w -DPC_SIDE -D_FILE_OFFSET_BITS=64 \
   -I usbhostfs -I usbhostfs_pc -I "$DEPS/include/libusb-1.0" \
   usbhostfs_pc/main.c -o usbhostfs_pc_bin \
   "$DEPS/lib/libusb-1.0.a" $LIBS_PRIVATE -lpthread

echo ""
echo ">>> Done! Now run:  bash start_usb_test.sh"
