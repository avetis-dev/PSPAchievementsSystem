#!/bin/bash
# Step 3: usbhostfs_pc in the background + the bridge to the xeRAbora client.
# Start the xeRAbora client first (and log in to RetroAchievements there).
cd "$(dirname "$0")"

if [ ! -x ./usbhostfs_pc_bin ]; then
  echo "Сначала выполни:  bash setup_mac.sh"
  exit 1
fi

mkdir -p host0
./usbhostfs_pc_bin "$PWD/host0" < /dev/null > usbhostfs.log 2>&1 &
HOSTFS_PID=$!
trap 'kill $HOSTFS_PID 2>/dev/null' EXIT

sleep 1
python3 ra_bridge.py "$@"
