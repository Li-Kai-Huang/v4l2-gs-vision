#!/usr/bin/env bash
# 06_monitor_cpu_gpu.sh - Real-time Jetson Nano CPU / GPU (GR3D) / NVJPG / Temp / Power monitor
# Uses NVIDIA tegrastats with clean formatted live output. Press Ctrl+C to exit.

CYAN='\033[1;36m'; GREEN='\033[1;32m'; YELLOW='\033[1;33m'; NC='\033[0m'

echo -e "${CYAN}================================================================${NC}"
echo -e "${CYAN} Live Jetson Nano Hardware Monitor (CPU / GPU / NVJPG / Power)  ${NC}"
echo -e "${CYAN} Press Ctrl+C to exit. Run in a 2nd terminal during DEMO 2 & 3! ${NC}"
echo -e "${CYAN}================================================================${NC}"
echo -e "${YELLOW}Key fields:${NC}"
echo -e "  ${GREEN}CPU [...]${NC}    = 4-core ARM Cortex-A57 usage % @ MHz"
echo -e "  ${GREEN}GR3D_FREQ${NC}    = 128-core Maxwell GPU usage % @ MHz (CUDA Kernel)"
echo -e "  ${GREEN}NVJPG${NC}        = Hardware MJPEG Decoder clock (MHz, active during decode!)"
echo -e "  ${GREEN}EMC_FREQ${NC}     = LPDDR4 Memory bus usage % @ MHz"
echo -e "  ${GREEN}POM_5V_IN${NC}    = Total board power (mW)  |  CPU/GPU = Temp (°C)"
echo -e "${CYAN}----------------------------------------------------------------${NC}\n"

sudo tegrastats --interval 500
