#!/usr/bin/env bash
# 05_show_kernel_stats.sh - Kernel Module, debugfs Telemetry & Patch Inspector
set -e

ROOT="$HOME/v4l2-gs-vision"
CYAN='\033[1;36m'; YELLOW='\033[1;33m'; NC='\033[0m'

echo -e "${CYAN}=== 1. Loaded Module & modinfo ===${NC}"
lsmod | grep -E "uvcvideo" || true
modinfo "$ROOT/driver/uvcvideo_zc/uvcvideo_zc.ko" | head -n 8

echo -e "\n${CYAN}=== 2. Kernel debugfs Telemetry (zc_stats) ===${NC}"
sudo sh -c 'cat /sys/kernel/debug/usb/uvcvideo_zc/*/zc_stats' 2>/dev/null || echo "(uvcvideo_zc not loaded)"

echo -e "\n${CYAN}=== 3. Kernel Log: CMA Buffer Setup & VIDIOC_EXPBUF ===${NC}"
dmesg | grep "uvcvideo_zc:" | tail -n 12

echo -e "\n${CYAN}=== 4. Kernel Patch Diff Summary (driver/uvcvideo_zc.patch) ===${NC}"
grep -E "^(\+\+\+|---)" "$ROOT/driver/uvcvideo_zc.patch"
echo "Total patch lines: $(wc -l < "$ROOT/driver/uvcvideo_zc.patch")"
