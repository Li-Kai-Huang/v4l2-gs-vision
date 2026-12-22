# V4L2 零拷貝機制與全域快門相機之高幀率低延遲視覺驅動系統

**Design of a High-FPS, Low-Latency Vision Driver System Based on V4L2 Zero-Copy Mechanism and Global Shutter Cameras**

本專案為 Linux Kernel 期末專題，於 **NVIDIA Jetson Nano（L4T R32.4.4 / Linux Kernel 4.9.140-tegra）** 與 **ThriftyCam 全域快門相機（OmniVision OG02B1B 2MP, `05c8:0a00`）** 上，實作 Out-of-Tree 零拷貝核心驅動模組 `uvcvideo_zc.ko`，整合 `videobuf2-dma-contig`（CMA 連續實體記憶體）、`VIDIOC_EXPBUF` DMA-BUF 零拷貝導出、NVIDIA NVJPG 硬體解碼、VIC 轉換、EGL/CUDA 零拷貝前處理與 AprilTag 36h11 即時定位管線。

---

## 實機核心成果一覽

| 驗證項目 | 對比組別 | 實機量測成果 |
| :--- | :--- | :--- |
| **DEMO 1：硬體 MJPEG 壓縮與 1 ms 短曝光** | `1600×1304` 未壓縮 `YUYV` vs. 硬體 `MJPG` | 頻寬自理論 238.8 MB/s 降至 **13.38 MB/s（17.9× 壓縮）**，FPS 由 **2.52 → 60.23 FPS（23.9× 提升）** |
| **DEMO 2：`read()` vs. CMA DMA-BUF 零拷貝** | `1600×1304 @ 60 FPS`（`VB2_READ` vs. `VIDIOC_EXPBUF`） | DMA-BUF 鎖定 **60.23 FPS**（`read()` 因單緩衝區 `copy_to_user` 腰斬至 **30.57 FPS**）、抖動降 **55%**、單幀 CPU 成本降 **14.5×** |
| **DEMO 3 & 4：NVJPG + CUDA 零拷貝 AprilTag** | Zero-Copy（CMA→NVJPG→VIC→CUDA→Cached Unified Mem→AprilTag）vs. CPU Baseline | **`640×480 @ 60.24 FPS`**：端對端總延遲 **Mean 3.80 ms、P95 4.21 ms、P99 4.65 ms（全數 < 5 ms）**<br>**`1280×720 @ 59.39 FPS`**：總延遲 **8.72 ms**（較 CPU `15.17 ms` 降 **42.5%**，NVJPG 解碼快 **3.28×**，單幀 CPU 降 **37.2%**） |

### 實測圖表與實機偵測畫面

![DEMO 2 read vs DMA-BUF](results/charts/chart2_read_vs_dmabuf.png)
![DEMO 3 & 4 Latency Breakdown](results/charts/chart4_pipeline_latency_breakdown.png)
![實機 AprilTag 零拷貝偵測畫面](results/snapshot_zc_1280x720.png)

---

## 專案目錄結構

```text
v4l2-gs-vision/
├── driver/
│   ├── uvcvideo_zc/              # 自建 Out-of-Tree V4L2 CMA/DMA-BUF 零拷貝核心驅動原始碼與 Makefile
│   └── uvcvideo_zc.patch         # 相對於 L4T R32.4.4 原廠 uvcvideo 的 373 行標準統一差異檔
├── apps/
│   ├── Makefile                  # 編譯 v4l2_bench、apriltag_pipeline、apriltag_cpu_baseline
│   ├── v4l2_bench.c              # DEMO 1 & 2：YUYV vs MJPG 頻寬與 read() vs DMA-BUF 基準測試程式
│   ├── cuda_preprocess.cu/.h     # GPU 零拷貝 EGLImage Y-plane 前處理與 2x 下採樣 CUDA Kernel
│   ├── apriltag_pipeline.cpp     # DEMO 3 & 4：零拷貝硬體加速管線（含非同步顯示與 CPU/GPU HUD）
│   └── apriltag_cpu_baseline.cpp # 對照組：傳統 read() + OpenCV CPU 解碼 + AprilTag 管線
├── demo/
│   ├── run_all_demos.sh          # 現場 DEMO 1~4 一鍵互動總控選單（按鍵 0~6 / a / r）
│   ├── 00_prepare.sh             # 環境、USB 速度與 MAXN 時脈檢查
│   ├── 01_demo1_driver_and_mjpg.sh
│   ├── 02_demo2_read_vs_dmabuf.sh
│   ├── 03_demo3_live_apriltag.sh
│   ├── 04_demo4_latency_benchmark.sh
│   ├── 05_show_kernel_stats.sh   # 核心資訊查詢：modinfo / debugfs zc_stats / CMA dmesg / patch diff
│   ├── 06_monitor_cpu_gpu.sh     # 即時 CPU / GPU / NVJPG / 溫度 / 功耗監控 (tegrastats)
│   └── 99_restore_stock.sh       # 還原系統原廠 uvcvideo
├── scripts/
│   ├── load_zc_driver.sh / restore_stock_driver.sh
│   ├── v4l2_info_ctl.py          # 免相依 V4L2 裝置查詢與 MJPEG / 短曝光設定工具
│   ├── plot_benchmarks.py        # 5 張高解析度 Benchmark 圖表繪製腳本
│   └── build_presentation.py     # 12 頁 PowerPoint 簡報自動產生腳本
├── results/
│   ├── *.csv                     # 實機基準量測數據
│   ├── charts/                   # 5 張高解析度 Benchmark 圖表
│   └── snapshot_zc_*.png         # 實機 AprilTag 偵測截圖
└── docs/
    ├── FINAL_REPORT.md           # 完整期末專題報告
    └── V4L2_ZeroCopy_Presentation.pptx # 專題簡報投影片
```

---

## 快速開始（Jetson Nano 實機指令）

### 1. 編譯核心驅動模組與應用程式
```bash
cd ~/v4l2-gs-vision/driver/uvcvideo_zc && make -j4
cd ~/v4l2-gs-vision/apps && make -j4
```

### 2. 一鍵啟動現場互動 DEMO 選單
```bash
cd ~/v4l2-gs-vision/demo && ./run_all_demos.sh
```

### 3. 查看核心層 `debugfs` CMA / DMA-BUF 遙測統計
```bash
sudo sh -c 'cat /sys/kernel/debug/usb/uvcvideo_zc/*/zc_stats'
dmesg | grep "uvcvideo_zc" | tail -n 15
```
