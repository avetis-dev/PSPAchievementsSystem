#!/bin/bash
# Packs one zip per system from a built plugin:
#   dist/PSP-for-xeRAbora-<version>-Mac.zip       SEPLUGINS/ + mac/
#   dist/PSP-for-xeRAbora-<version>-Windows.zip   SEPLUGINS/ + windows/   (when WIN_DIR holds the Windows build)
#   dist/PSP-for-xeRAbora-<version>-Linux.zip     SEPLUGINS/ + linux/
# SEPLUGINS/pspforxerabora/ goes to the root of the memory stick (ms0:/SEPLUGINS).
# Usage: [WIN_DIR=<folder>] scripts/make_release.sh <version>
set -e
VERSION="${1:?usage: make_release.sh <version>}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"

[ -f "$ROOT/pspforxerabora.prx" ] || { echo "build the plugin first (make)"; exit 1; }
[ -f "$ROOT/app/xmb.prx" ] || { echo "build the XMB part first (make -C app)"; exit 1; }

# common part: the SEPLUGINS folder, licenses, a short README
common() {  # <folder> <system> <steps>
  local out="$1"
  mkdir -p "$out/SEPLUGINS/pspforxerabora"
  cp "$ROOT/pspforxerabora.prx" "$ROOT/third_party/psplink/usbhostfs.prx" "$ROOT/app/xmb.prx" "$out/SEPLUGINS/pspforxerabora/"
  cp "$ROOT/LICENSE" "$ROOT/THIRD_PARTY.md" "$out/"
  cp "$ROOT/third_party/psplink/LICENSE" "$out/LICENSE-PSPLINK.txt"
  cp "$ROOT/app/OFL-MPLUS1p.txt" "$out/LICENSE-MPLUS1p.txt"
  cat > "$out/README.txt" <<EOF
PSP for xeRAbora $VERSION for $2
RetroAchievements on a real PSP, through the xeRAbora client.

Easiest: start the app, put the PSP in USB mode (Settings -> USB Connection)
and press "Install on PSP" (Linux: bash linux/psp-for-xerabora.sh install).
It does steps 1 and 2 for you.

1. Copy the SEPLUGINS folder to the root of your memory stick, next to the
   PSP folder (not inside it), so that ms0:/SEPLUGINS/pspforxerabora/ holds
   pspforxerabora.prx and usbhostfs.prx.
2. Add this line to ms0:/SEPLUGINS/PLUGINS.TXT and restart the PSP:
     game, ms0:/SEPLUGINS/pspforxerabora/pspforxerabora.prx, on
   For PS1 games (EBOOT.PBP), add this line too:
     pops, ms0:/SEPLUGINS/pspforxerabora/pspforxerabora.prx, on
   For your achievements in the XMB (ARK only; new, so far tested on a
   PSP-3000 with ARK-5), add:
     vsh, ms0:/SEPLUGINS/pspforxerabora/xmb.prx, on
   If the PSP then does not start normally, hold START while turning it on
   and delete that line.
$3

Full guide: https://github.com/avetis-dev/PSPAchievementsSystem
EOF
}

pack() {  # <name>
  ( cd "$ROOT/dist" && rm -f "$1.zip" && zip -qr -X "$1.zip" "$1" )
  echo "dist/$1.zip"
}

mkdir -p "$ROOT/dist"

# ---- Mac
NAME="PSP-for-xeRAbora-$VERSION-Mac"
OUT="$ROOT/dist/$NAME"
rm -rf "$OUT"
common "$OUT" "Mac" "3. Put xerabora-macos 2.5.0 (from github.com/hacan359/xerabora/releases)
   into the mac folder and double-click \"PSP for xeRAbora\"."
mkdir -p "$OUT/mac"
( cd "$ROOT/mac" && cp -R "PSP for xeRAbora.app" ra_bridge.py lang.py psp_install.py setup_mac.sh \
    usbhostfs usbhostfs_pc libusb-1.0.30.tar.bz2 "$OUT/mac/" )
chmod +x "$OUT/mac/setup_mac.sh" "$OUT/mac/PSP for xeRAbora.app/Contents/MacOS/launcher"
pack "$NAME"

# ---- Linux: the bridge and the USB link's source; setup_linux.sh builds it on the user's computer
NAME="PSP-for-xeRAbora-$VERSION-Linux"
OUT="$ROOT/dist/$NAME"
rm -rf "$OUT"
common "$OUT" "Linux" "3. Put xerabora-linux-x86_64 (or xerabora-linux-aarch64 on ARM), 2.5.0,
   from github.com/hacan359/xerabora/releases into the linux folder.
4. Run:  bash linux/psp-for-xerabora.sh
   The first start builds the USB link (needs gcc and make) and offers to
   install a udev rule so the PSP works without root."
mkdir -p "$OUT/linux"
( cd "$ROOT/mac" && cp -R ra_bridge.py lang.py psp_install.py usbhostfs usbhostfs_pc libusb-1.0.30.tar.bz2 "$OUT/linux/" )
( cd "$ROOT/linux" && cp psp-for-xerabora.sh setup_linux.sh 99-psp-for-xerabora.rules "$OUT/linux/" )
chmod +x "$OUT/linux/psp-for-xerabora.sh" "$OUT/linux/setup_linux.sh"
pack "$NAME"

# ---- Windows
if [ -n "$WIN_DIR" ]; then
  NAME="PSP-for-xeRAbora-$VERSION-Windows"
  OUT="$ROOT/dist/$NAME"
  rm -rf "$OUT"
  common "$OUT" "Windows" "3. Start \"PSP for xeRAbora.exe\" in the windows folder. The xeRAbora
   client (xerabora.exe 2.5.0) is included; a newer one from
   github.com/hacan359/xerabora/releases can replace it.
   Keep the _internal folder next to the exe: the app needs it.
4. The USB driver sets itself up the first time a game runs with the cable
   in (Windows says \"Setting up a device\"). No Zadig needed."
  mkdir -p "$OUT/windows"
  for f in "PSP for xeRAbora.exe" _internal usbhostfs_pc.exe cygwin1.dll app.ico; do
    cp -R "$WIN_DIR/$f" "$OUT/windows/" || { echo "missing $WIN_DIR/$f"; exit 1; }
  done
  cp "$ROOT/win/bundled/xerabora.exe" "$OUT/windows/"
  cp "$ROOT/win/bundled/LICENSE-xeRAbora.txt" "$OUT/"
  pack "$NAME"
fi
