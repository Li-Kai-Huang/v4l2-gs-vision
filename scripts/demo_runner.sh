#!/usr/bin/env bash
# Interactive live DEMO runner for Jetson Nano
set -e

ROOT="$HOME/v4l2-gs-vision"

echo "================================================================"
echo " Linux Kernel Final Project — V4L2 Zero-Copy Global Shutter DEMO"
echo "================================================================"
echo "1) DEMO 1: Load uvcvideo_zc.ko, verify /dev/video0 & short exposure"
echo "2) DEMO 2: Compare Traditional read() vs VIDIOC_EXPBUF DMA-BUF"
echo "3) DEMO 3: Live HDMI AprilTag Detection (Zero-Copy NVJPG + CUDA)"
echo "4) DEMO 4: Run Latency Benchmark (Zero-Copy vs CPU Baseline)"
echo "5) Inspect Kernel debugfs (zc_stats) & dmesg CMA addresses"
echo "6) Restore stock uvcvideo driver"
echo "================================================================"
read -p "Select demo [1-6]: " choice

case "$choice" in
  1)
    bash "$ROOT/scripts/load_zc_driver.sh"
    python3 "$ROOT/scripts/v4l2_info_ctl.py" --set-mjpg --width 1280 --height 720 --fps 60 --exposure 10 --gain 1
    ;;
  2)
    echo "--- [A] DMA-BUF Zero-Copy (VIDIOC_EXPBUF, CMA) ---"
    "$ROOT/apps/v4l2_bench" --mode dmabuf --format MJPG --width 1280 --height 720 --fps 60 --exposure 10 --gain 1 --frames 200
    echo "--- [B] Traditional read() (copy_to_user) ---"
    "$ROOT/apps/v4l2_bench" --mode read --format MJPG --width 1280 --height 720 --fps 60 --exposure 10 --gain 1 --frames 150
    ;;
  3)
    echo "Press 'q' in the video window to exit."
    sudo jetson_clocks 2>/dev/null || true
    DISPLAY=:0 "$ROOT/apps/apriltag_pipeline" --mode zc --width 1280 --height 720 --fps 60 --exposure 10 --gain 1 --contrast 1.5 --tag-decimate 2.0 --frames 0 --display
    ;;
  4)
    sudo jetson_clocks 2>/dev/null || true
    echo "--- [A] Zero-Copy HW Pipeline (640x480 @ 60fps) ---"
    "$ROOT/apps/apriltag_pipeline" --mode zc --width 640 --height 480 --fps 60 --exposure 10 --gain 1 --tag-decimate 2.0 --frames 180
    echo "--- [B] CPU Baseline (640x480 @ 60fps) ---"
    "$ROOT/apps/apriltag_cpu_baseline" --width 640 --height 480 --fps 60 --exposure 10 --gain 1 --tag-decimate 2.0 --frames 100
    ;;
  5)
    echo "=== /sys/kernel/debug/usb/uvcvideo_zc/*/zc_stats ==="
    sudo sh -c 'cat /sys/kernel/debug/usb/uvcvideo_zc/*/zc_stats'
    echo "=== Recent uvcvideo_zc dmesg ==="
    dmesg | grep "uvcvideo_zc" | tail -n 15
    ;;
  6)
    bash "$ROOT/scripts/restore_stock_driver.sh"
    ;;
  *)
    echo "Invalid selection."
    ;;
esac
