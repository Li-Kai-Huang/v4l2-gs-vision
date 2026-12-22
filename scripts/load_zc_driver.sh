#!/usr/bin/env bash
set -e
KO="$HOME/v4l2-gs-vision/driver/uvcvideo_zc/uvcvideo_zc.ko"
if [ ! -f "$KO" ]; then
    echo "Error: $KO not found. Run make in driver/uvcvideo_zc first."
    exit 1
fi
if lsmod | grep -q "^uvcvideo_zc "; then
    echo "[*] Reloading uvcvideo_zc..."
    sudo rmmod uvcvideo_zc
fi
if lsmod | grep -q "^uvcvideo "; then
    echo "[*] Unloading stock uvcvideo..."
    sudo rmmod uvcvideo
fi
echo "[*] Loading custom uvcvideo_zc.ko..."
sudo insmod "$KO" zc_debug=1
sleep 1
echo "[*] Loaded module:"
lsmod | grep uvcvideo_zc
echo "[*] Video devices:"
ls -la /dev/video*
echo "[*] Recent kernel log:"
dmesg | grep -iE "uvcvideo_zc|Zero-Copy" | tail -n 10
