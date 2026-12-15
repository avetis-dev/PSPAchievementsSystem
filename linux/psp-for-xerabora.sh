#!/bin/bash
# PSP for xeRAbora on Linux: starts the xeRAbora client (unless it already
# runs), the USB link and the bridge. Ctrl+C stops everything it started.
# "bash psp-for-xerabora.sh install" puts the plugin on the PSP's memory stick
# (PSP in USB mode) instead.
# The log shows here; a copy goes to logs/bridge.log.
DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$DIR" || exit 1
LOGS="$DIR/logs"
mkdir -p "$LOGS" host0

command -v python3 >/dev/null 2>&1 || { echo "python3 is missing: install it and run this again."; exit 1; }

# "install": put the plugin on the PSP's memory stick (PSP in USB mode), then stop
if [ "$1" = "install" ]; then
  shift
  exec python3 psp_install.py "$@"
fi

# first run: build the USB part
if [ ! -x ./usbhostfs_pc_bin ]; then
  echo "First start: preparing the USB link..."
  bash setup_linux.sh || exit 1
fi

if [ ! -f /etc/udev/rules.d/99-psp-for-xerabora.rules ] && [ "$(id -u)" != "0" ]; then
  echo "Note: the udev rule is not installed, so the PSP may not be reachable without root."
  echo "      Install it:  sudo cp 99-psp-for-xerabora.rules /etc/udev/rules.d/ && sudo udevadm control --reload-rules && sudo udevadm trigger"
fi

# leftovers of a previous run
pkill -f "usbhostfs_pc_bin" 2>/dev/null
pkill -f "ra_bridge.py" 2>/dev/null

# the xeRAbora client (Linux build): start it unless it already runs
STARTED_XB=""
if pgrep -f "xerabora-linux" >/dev/null 2>&1 || pgrep -x "xerabora" >/dev/null 2>&1; then
  echo "The xeRAbora client is already running."
else
  # xeRAbora publishes xerabora-linux-x86_64 and xerabora-linux-aarch64: take the one for this CPU
  ARCH="$(uname -m)"
  case "$ARCH" in arm64) ARCH=aarch64 ;; amd64) ARCH=x86_64 ;; esac
  XB=""
  for c in "$DIR/xerabora-linux-$ARCH" "$DIR/../xerabora-linux-$ARCH" "$HOME/Downloads/xerabora-linux-$ARCH" \
           "$DIR"/xerabora-linux "$DIR"/xerabora "$(command -v xerabora 2>/dev/null)"; do
    if [ -f "$c" ]; then XB="$c"; break; fi
  done
  if [ -n "$XB" ]; then
    chmod +x "$XB" 2>/dev/null
    (cd "$(dirname "$XB")" && nohup "$XB" > "$LOGS/xerabora.log" 2>&1 &)
    sleep 1
    STARTED_XB="$(pgrep -f "$XB" | head -1)"
    echo "Started the xeRAbora client: $XB (its page: http://127.0.0.1:18280)"
  else
    echo "The xeRAbora client was not found. Put xerabora-linux-$ARCH (2.5.0, from"
    echo "github.com/hacan359/xerabora/releases) into this folder"
    echo "(or start it yourself), sign in on its page http://127.0.0.1:18280, then run this again."
    exit 1
  fi
fi

./usbhostfs_pc_bin "$DIR/host0" < /dev/null > "$LOGS/usbhostfs.log" 2>&1 &
HOSTFS_PID=$!
cleanup() {
  kill "$HOSTFS_PID" 2>/dev/null
  [ -n "$STARTED_XB" ] && kill "$STARTED_XB" 2>/dev/null
}
trap cleanup EXIT INT TERM
sleep 1

echo "Ready. Plug in the PSP and start a game. Test notification:  touch \"$LOGS/.test\""
python3 -u ra_bridge.py --notify --test-file "$LOGS/.test" "$@" 2>&1 | tee "$LOGS/bridge.log"
