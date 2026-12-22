#!/usr/bin/env bash
# 04_demo4_latency_benchmark.sh - DEMO 4: End-to-End Capture-to-Detection Latency & Charts
set -e

ROOT="$HOME/v4l2-gs-vision"
GREEN='\033[1;32m'; YELLOW='\033[1;33m'; CYAN='\033[1;36m'; NC='\033[0m'

echo -e "${CYAN}================================================================${NC}"
echo -e "${CYAN} DEMO 4: Capture-to-Detection Latency Benchmark (<5ms Target)   ${NC}"
echo -e "${CYAN}================================================================${NC}"

if ! lsmod | grep -q "^uvcvideo_zc "; then
    bash "$ROOT/scripts/load_zc_driver.sh"
fi
sudo jetson_clocks 2>/dev/null || true

# Ensure EGL connects to Jetson's local HDMI Xorg (:0) even over SSH
if [ -r "/run/user/$(id -u)/gdm/Xauthority" ]; then
    export DISPLAY=":0"
    export XAUTHORITY="/run/user/$(id -u)/gdm/Xauthority"
else
    export DISPLAY="${DISPLAY:-:0}"
fi

echo -e "${YELLOW}[1/4] Zero-Copy HW Pipeline (640x480 @ 60fps — Target < 5ms)...${NC}"
"$ROOT/apps/apriltag_pipeline" --mode zc --width 640 --height 480 --fps 60 --exposure 10 --gain 1 --tag-decimate 2.0 --frames 180

echo -e "\n${YELLOW}[2/4] Traditional CPU Baseline (640x480 — read() + OpenCV CPU)...${NC}"
"$ROOT/apps/apriltag_cpu_baseline" --width 640 --height 480 --fps 60 --exposure 10 --gain 1 --tag-decimate 2.0 --frames 90

echo -e "\n${YELLOW}[3/4] Zero-Copy HW Pipeline (1280x720 @ 60fps)...${NC}"
"$ROOT/apps/apriltag_pipeline" --mode zc --width 1280 --height 720 --fps 60 --exposure 10 --gain 1 --tag-decimate 2.0 --frames 180

echo -e "\n${YELLOW}[4/4] Traditional CPU Baseline (1280x720 — read() + OpenCV CPU)...${NC}"
"$ROOT/apps/apriltag_cpu_baseline" --width 1280 --height 720 --fps 60 --exposure 10 --gain 1 --tag-decimate 2.0 --frames 90

echo -e "\n${GREEN}================================================================${NC}"
echo -e "${GREEN} Pre-generated Benchmark Charts located in:                     ${NC}"
echo -e "${GREEN}   $ROOT/results/charts/                                        ${NC}"
echo -e "${GREEN}================================================================${NC}"
ls -lh "$ROOT/results/charts/"*.png 2>/dev/null || true

# Open charts on HDMI desktop if image viewer is available
if [ -n "${DISPLAY:-:0}" ] && command -v eog >/dev/null 2>&1; then
    echo -e "${YELLOW}[*] Opening benchmark charts in Eye of GNOME (close window to return)...${NC}"
    DISPLAY="${DISPLAY:-:0}" eog "$ROOT/results/charts/"*.png >/dev/null 2>&1 &
fi
