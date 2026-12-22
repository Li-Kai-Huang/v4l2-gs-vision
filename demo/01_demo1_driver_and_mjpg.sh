#!/usr/bin/env bash
# 01_demo1_driver_and_mjpg.sh - DEMO 1: Load uvcvideo_zc.ko, set MJPG + 1ms exposure, prove bandwidth reduction
set -e

ROOT="$HOME/v4l2-gs-vision"
GREEN='\033[1;32m'; YELLOW='\033[1;33m'; CYAN='\033[1;36m'; NC='\033[0m'

# Auto-detect max MJPG FPS supported by current USB link (60 on USB2, 120 if unlocked on USB3)
MAX_FPS=$(python3 - << 'PYEOF'
import fcntl, os, struct
try:
    fd = os.open("/dev/video0", os.O_RDWR)
    mjpg = struct.unpack("<I", b"MJPG")[0]
    best = 60
    for fidx in range(16):
        fb = bytearray(52)
        struct.pack_into("IIII", fb, 0, fidx, mjpg, 1280, 720)
        try:
            fcntl.ioctl(fd, 0xc034564b, fb)
        except OSError:
            break
        itype, num, den = struct.unpack_from("III", fb, 16)
        if itype == 1 and num > 0:
            best = max(best, int(round(den / num)))
    os.close(fd)
    print(best)
except Exception:
    print(60)
PYEOF
)

echo -e "${CYAN}================================================================${NC}"
echo -e "${CYAN} DEMO 1: V4L2 Zero-Copy Driver Load & HW MJPEG / Short Exposure ${NC}"
echo -e "${CYAN}================================================================${NC}"

echo -e "${YELLOW}[Step 1] Loading custom kernel module uvcvideo_zc.ko...${NC}"
bash "$ROOT/scripts/load_zc_driver.sh"

echo -e "\n${YELLOW}[Step 2] Querying /dev/video0 & setting MJPG + 1.0ms manual exposure...${NC}"
python3 "$ROOT/scripts/v4l2_info_ctl.py" \
    --set-mjpg --width 1280 --height 720 --fps "$MAX_FPS" --exposure 10 --gain 1

echo -e "\n${YELLOW}[Step 3A] Uncompressed YUYV 1600x1304 (USB Bandwidth Bottleneck)...${NC}"
"$ROOT/apps/v4l2_bench" --mode dmabuf --format YUYV --width 1600 --height 1304 --fps 5 --exposure 10 --gain 1 --frames 12

echo -e "\n${YELLOW}[Step 3B] Hardware MJPEG 1600x1304 @ ${MAX_FPS}fps (17.9x Compression)...${NC}"
"$ROOT/apps/v4l2_bench" --mode dmabuf --format MJPG --width 1600 --height 1304 --fps "$MAX_FPS" --exposure 10 --gain 1 --frames 120

echo -e "\n${GREEN}[DONE] DEMO 1 completed!${NC}"
