#!/bin/bash
# Starts usbhostfs_pc in the background and the monitor in this window.
cd "$(dirname "$0")"

if [ ! -x ./usbhostfs_pc_bin ]; then
  echo "Run ./setup_mac.sh first."
  exit 1
fi

mkdir -p host0
./usbhostfs_pc_bin "$PWD/host0" < /dev/null > usbhostfs.log 2>&1 &
HOSTFS_PID=$!
trap 'kill $HOSTFS_PID 2>/dev/null' EXIT

sleep 1
echo "usbhostfs_pc is running (log: mac/usbhostfs.log)."
python3 ra_usb_monitor.py
