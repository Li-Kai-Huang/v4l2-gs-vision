#!/usr/bin/env bash
# run_all_demos.sh - One-key interactive live DEMO launcher
ROOT="$HOME/v4l2-gs-vision/demo"
CYAN='\033[1;36m'; GREEN='\033[1;32m'; YELLOW='\033[1;33m'; NC='\033[0m'

while true; do
    echo ""
    echo -e "${CYAN}================================================================${NC}"
    echo -e "${CYAN}   Linux Kernel Final Project — One-Key Live DEMO Console       ${NC}"
    echo -e "${CYAN}================================================================${NC}"
    echo -e "  ${GREEN}0${NC}) Pre-Flight Check (USB 3.0 speed, MAXN clocks, binaries)"
    echo -e "  ${GREEN}1${NC}) DEMO 1: Load uvcvideo_zc.ko + HW MJPEG + 1ms Exposure"
    echo -e "  ${GREEN}2${NC}) DEMO 2: Traditional read() vs CMA DMA-BUF Zero-Copy"
    echo -e "  ${GREEN}3${NC}) DEMO 3: Live HDMI AprilTag Detection (NVJPG + CUDA)"
    echo -e "  ${GREEN}4${NC}) DEMO 4: End-to-End Latency Benchmark (<5ms) & Charts"
    echo -e "  ${GREEN}5${NC}) Kernel Telemetry: debugfs zc_stats, CMA addr & Patch Diff"
    echo -e "  ${GREEN}6${NC}) Live CPU / GPU / NVJPG / Temp / Power Monitor (tegrastats)"
    echo -e "  ${YELLOW}a${NC}) Auto-Run DEMO 1 -> DEMO 2 -> DEMO 4 sequentially"
    echo -e "  ${YELLOW}r${NC}) Restore stock uvcvideo driver"
    echo -e "  ${YELLOW}q${NC}) Quit"
    echo -e "${CYAN}================================================================${NC}"
    read -rp "Select [0-5 / a / r / q]: " ch
    echo ""
    case "$ch" in
        0) bash "$ROOT/00_prepare.sh" ;;
        1) bash "$ROOT/01_demo1_driver_and_mjpg.sh" ;;
        2) bash "$ROOT/02_demo2_read_vs_dmabuf.sh" ;;
        3) bash "$ROOT/03_demo3_live_apriltag.sh" ;;
        4) bash "$ROOT/04_demo4_latency_benchmark.sh" ;;
        5) bash "$ROOT/05_show_kernel_stats.sh" ;;
        6) bash "$ROOT/06_monitor_cpu_gpu.sh" ;;
        a|A)
            bash "$ROOT/01_demo1_driver_and_mjpg.sh"
            bash "$ROOT/02_demo2_read_vs_dmabuf.sh"
            bash "$ROOT/04_demo4_latency_benchmark.sh"
            ;;
        r|R) bash "$ROOT/99_restore_stock.sh" ;;
        q|Q) echo "Bye!"; exit 0 ;;
        *) echo "Invalid option." ;;
    esac
done
