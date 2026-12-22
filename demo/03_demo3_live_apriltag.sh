#!/usr/bin/env bash
# 03_demo3_live_apriltag.sh - DEMO 3: Live HDMI Zero-Copy NVJPG + CUDA + AprilTag Detection
# Usage: ./03_demo3_live_apriltag.sh [width] [height] [exposure_100us] [contrast]
#   Example (default 1280x720, 1.0ms exposure): ./03_demo3_live_apriltag.sh
#   Example (brighter 2.0ms indoor exposure):   ./03_demo3_live_apriltag.sh 1280 720 20 1.8
set -e

ROOT="$HOME/v4l2-gs-vision"
W="${1:-1280}"
H="${2:-720}"
EXP="${3:-10}"
CONTRAST="${4:-1.6}"
FPS="${5:-60}"
GREEN='\033[1;32m'; YELLOW='\033[1;33m'; CYAN='\033[1;36m'; NC='\033[0m'

echo -e "${CYAN}================================================================${NC}"
echo -e "${CYAN} DEMO 3: Live Zero-Copy NVJPG + CUDA + AprilTag 36h11           ${NC}"
echo -e "${CYAN}================================================================${NC}"

if ! lsmod | grep -q "^uvcvideo_zc "; then
    bash "$ROOT/scripts/load_zc_driver.sh"
fi

sudo jetson_clocks 2>/dev/null || true

# Ensure EGL & OpenCV connect to Jetson's local HDMI Xorg (:0) even over SSH
if [ -r "/run/user/$(id -u)/gdm/Xauthority" ]; then
    export DISPLAY=":0"
    export XAUTHORITY="/run/user/$(id -u)/gdm/Xauthority"
else
    export DISPLAY="${DISPLAY:-:0}"
fi

echo -e "${YELLOW}Resolution : ${W}x${H} @ ${FPS} FPS (MJPG)${NC}"
echo -e "${YELLOW}Exposure   : ${EXP} (x100us) | Contrast Gain: ${CONTRAST}${NC}"
echo -e "${YELLOW}Display    : DISPLAY=${DISPLAY} XAUTHORITY=${XAUTHORITY:-auto}${NC}"
echo -e "${GREEN}>>> Hold AprilTag (tag36h11) in front of camera & wave fast!${NC}"
echo -e "${GREEN}>>> Press 'q' in the video window (or Ctrl+C) to exit.${NC}\n"

"$ROOT/apps/apriltag_pipeline" \
    --mode zc --width "$W" --height "$H" --fps "$FPS" \
    --exposure "$EXP" --gain 1 --contrast "$CONTRAST" \
    --tag-decimate 2.0 --frames 0 --display
