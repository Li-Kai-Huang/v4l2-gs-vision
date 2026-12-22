#!/usr/bin/env bash
# 02_demo2_read_vs_dmabuf.sh - DEMO 2: Traditional read() vs VIDIOC_EXPBUF CMA DMA-BUF
set -e

ROOT="$HOME/v4l2-gs-vision"
W="${1:-1600}"
H="${2:-1304}"
FPS="${3:-60}"
GREEN='\033[1;32m'; YELLOW='\033[1;33m'; CYAN='\033[1;36m'; NC='\033[0m'

echo -e "${CYAN}================================================================${NC}"
echo -e "${CYAN} DEMO 2: Traditional read() vs V4L2 CMA DMA-BUF (${W}x${H})      ${NC}"
echo -e "${CYAN}================================================================${NC}"

if ! lsmod | grep -q "^uvcvideo_zc "; then
    echo -e "${YELLOW}[*] uvcvideo_zc not loaded; loading now...${NC}"
    bash "$ROOT/scripts/load_zc_driver.sh"
fi

echo -e "${YELLOW}[A] DMA-BUF Zero-Copy (VIDIOC_EXPBUF + vb2_dma_contig CMA Ring)...${NC}"
"$ROOT/apps/v4l2_bench" --mode dmabuf --format MJPG --width "$W" --height "$H" --fps "$FPS" --exposure 10 --gain 1 --frames 200

echo -e "\n${YELLOW}[B] Traditional read() Syscall (VB2_READ copy_to_user memcpy)...${NC}"
"$ROOT/apps/v4l2_bench" --mode read --format MJPG --width "$W" --height "$H" --fps "$FPS" --exposure 10 --gain 1 --frames 120

echo -e "\n${YELLOW}[C] Kernel Evidence: CMA Physical DMA Addresses & debugfs zc_stats${NC}"
dmesg | grep "uvcvideo_zc: VIDIOC_EXPBUF" | tail -n 4
echo "----------------------------------------------------------------"
sudo sh -c 'cat /sys/kernel/debug/usb/uvcvideo_zc/*/zc_stats'

echo -e "\n${GREEN}[DONE] DEMO 2 completed!${NC}"
