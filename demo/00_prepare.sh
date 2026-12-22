#!/usr/bin/env bash
# 00_prepare.sh - Pre-demo environment check (USB speed, clocks, driver build)
set -e

ROOT="$HOME/v4l2-gs-vision"
GREEN='\033[1;32m'; YELLOW='\033[1;33m'; CYAN='\033[1;36m'; RED='\033[1;31m'; NC='\033[0m'

echo -e "${CYAN}================================================================${NC}"
echo -e "${CYAN} [00] DEMO Pre-Flight Check (USB 3.0 / Clocks / Driver Status)  ${NC}"
echo -e "${CYAN}================================================================${NC}"

echo -e "${YELLOW}[1/4] Checking ThriftyCam USB link speed...${NC}"
FOUND=0
for d in /sys/bus/usb/devices/*; do
    if [ -f "$d/idVendor" ] && [ "$(cat "$d/idVendor")" = "05c8" ]; then
        FOUND=1
        SPD=$(cat "$d/speed")
        VER=$(cat "$d/version")
        PROD=$(cat "$d/product" 2>/dev/null || echo "UVC Camera")
        echo "  Device  : $PROD ($d)"
        echo "  Version : USB $VER | Link Speed: ${SPD} Mbps"
        if [ "$SPD" -ge 5000 ] 2>/dev/null; then
            echo -e "  Status  : ${GREEN}USB 3.0 SuperSpeed (5 Gbps) ACTIVE!${NC}"
        else
            echo -e "  Status  : ${RED}USB 2.0 High-Speed (${SPD} Mbps) - Swap to a 9-pin USB 3.0 cable to unlock 5 Gbps!${NC}"
        fi
    fi
done
if [ "$FOUND" -eq 0 ]; then
    echo -e "  ${RED}Camera (05c8:0a00) not detected! Please check USB cable.${NC}"
    exit 1
fi

echo -e "\n${YELLOW}[2/4] Locking Jetson Nano MAXN power mode & max clocks...${NC}"
sudo nvpmodel -m 0 2>/dev/null || true
sudo jetson_clocks 2>/dev/null || true
sudo nvpmodel -q | head -n 2

echo -e "\n${YELLOW}[3/4] Checking kernel module & user-space binaries...${NC}"
ls -lh "$ROOT/driver/uvcvideo_zc/uvcvideo_zc.ko" \
       "$ROOT/apps/v4l2_bench" \
       "$ROOT/apps/apriltag_pipeline" \
       "$ROOT/apps/apriltag_cpu_baseline"

echo -e "\n${YELLOW}[4/4] Checking loaded driver & /dev/video0...${NC}"
if lsmod | grep -q "^uvcvideo_zc "; then
    echo -e "  ${GREEN}uvcvideo_zc.ko is already loaded.${NC}"
else
    echo -e "  ${YELLOW}uvcvideo_zc.ko not loaded yet (run ./01_demo1_driver_and_mjpg.sh).${NC}"
fi
ls -la /dev/video* 2>/dev/null || true
echo -e "${GREEN}[OK] Pre-flight check complete.${NC}"
