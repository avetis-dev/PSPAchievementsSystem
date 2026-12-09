#!/bin/bash
# Packs dist/PSP-for-xeRAbora-<version>.zip from a built plugin:
#   PSP/SEPLUGINS/pspforxerabora/   -> copy to the root of the memory stick
#   mac/                            -> the Mac app and the bridge
# Usage: scripts/make_release.sh <version>
set -e
VERSION="${1:?usage: make_release.sh <version>}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
NAME="PSP-for-xeRAbora-$VERSION"
OUT="$ROOT/dist/$NAME"

[ -f "$ROOT/pspforxerabora.prx" ] || { echo "build the plugin first (make)"; exit 1; }

rm -rf "$OUT" "$ROOT/dist/$NAME.zip"
mkdir -p "$OUT/PSP/SEPLUGINS/pspforxerabora"
cp "$ROOT/pspforxerabora.prx" "$OUT/PSP/SEPLUGINS/pspforxerabora/"
cp "$ROOT/third_party/psplink/usbhostfs.prx" "$OUT/PSP/SEPLUGINS/pspforxerabora/"

mkdir -p "$OUT/mac"
( cd "$ROOT/mac" && cp -R "PSP for xeRAbora.app" ra_bridge.py lang.py setup_mac.sh \
    usbhostfs usbhostfs_pc libusb-1.0.30.tar.bz2 "$OUT/mac/" )
chmod +x "$OUT/mac/setup_mac.sh" "$OUT/mac/PSP for xeRAbora.app/Contents/MacOS/launcher"

cp "$ROOT/LICENSE" "$ROOT/THIRD_PARTY.md" "$OUT/"
cp "$ROOT/third_party/psplink/LICENSE" "$OUT/LICENSE-PSPLINK.txt"
cat > "$OUT/README.txt" <<EOF
PSP for xeRAbora $VERSION
RetroAchievements on a real PSP, through the xeRAbora client.

1. Copy the PSP folder to the root of your memory stick.
2. Add this line to ms0:/SEPLUGINS/PLUGINS.TXT:
     game, ms0:/SEPLUGINS/pspforxerabora/pspforxerabora.prx, on
3. Put xerabora-macos (from github.com/hacan359/xerabora/releases)
   into the mac folder and double-click "PSP for xeRAbora".

Full guide: https://github.com/avetis-dev/PSPAchievementsSystem
EOF

( cd "$ROOT/dist" && zip -qr -X "$NAME.zip" "$NAME" )
echo "dist/$NAME.zip"
