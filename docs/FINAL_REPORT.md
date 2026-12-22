# Linux Kernel 期末專題報告
## 基於 V4L2 零拷貝機制與全域快門相機之高幀率低延遲視覺驅動系統設計
### Design of a High-FPS, Low-Latency Vision Driver System Based on V4L2 Zero-Copy Mechanism and Global Shutter Cameras

---

## 一、專題摘要

本專題針對高速運動場景下視覺特徵定位（AprilTag）對極低延遲與高幀率穩定度之嚴苛需求，於 **NVIDIA Jetson Nano（Linux Kernel 4.9.140-tegra, L4T R32.4.4）** 平台設計並實作一套基於 Linux V4L2 框架與全域快門（Global Shutter）相機的零拷貝視覺驅動系統。

針對標準 Linux `uvcvideo` 驅動採用 `videobuf2-vmalloc`（實體非連續記憶體）且傳統 `read()` 介面須經由 `copy_to_user()` 複製記憶體所造成之 CPU 開銷與影格遺失問題，本專題開發獨立可載入之 Out-of-Tree 核心模組 **`uvcvideo_zc.ko`**，整合 **`videobuf2-dma-contig`（CMA 連續實體記憶體）**、**`VIDIOC_EXPBUF` DMA-BUF 零拷貝導出**、`VB2_READ` 對照介面與核心層 `debugfs` 即時遙測統計。

在 User Space 視覺管線端，系統透過 V4L2 標準控制介面在不修改相機韌體的前提下啟用硬體 **MJPEG 壓縮** 與 **1.0 ms 極短手動曝光**，將單幀資料量壓縮 **17.9 倍** 以突破 USB 2.0 實體頻寬瓶頸；接著將 CMA DMA-BUF 影像流串接至 NVIDIA **NVJPG** 硬體解碼引擎（`NvJPEGDecoder::decodeToFd`）、**VIC** 轉換（`NvBufferTransform`）與 **EGLImage / CUDA 零拷貝前處理 Kernel**，最終寫入 CPU-cached Tegra Unified Memory 進行多執行緒 AprilTag 36h11 辨識。

實機測試顯示：
- **頻寬突破（DEMO 1）**：`1600×1304` 下開啟硬體 MJPEG 將頻寬自理論 238.8 MB/s 降至 **13.38 MB/s**，實測幀率由未壓縮 YUYV 的 **2.52 FPS** 躍升至 **60.23 FPS（23.9× 提升）**。
- **零拷貝效能（DEMO 2）**：相較於傳統 `read()`（因單緩衝區同步 `copy_to_user` 導致掉幀至 30.57 FPS），本系統之 CMA DMA-BUF 零拷貝在所有解析度皆穩定鎖定 **60.2 FPS**，抖動（Std）降低 **55%**，且在 `1600×1304` 下每幀 CPU 成本降低 **14.5 倍**（`0.017 ms/frame` vs. `0.246 ms/frame`）。
- **低延遲視覺定位（DEMO 3 & 4）**：於 `640×480 @ 60 FPS` 下達成端對端 Capture-to-Detection 平均處理延遲 **3.80 ms**（**P95 = 4.21 ms、P99 = 4.65 ms，全數低於 5 ms 目標**）；於 `1280×720 @ 60 FPS` 下總處理延遲為 **8.72 ms**（較傳統 CPU 管線 `15.17 ms` 降低 **42.5%**），且吞吐量維持 **59.4 FPS**（約為傳統 CPU 管線 `30.6 FPS` 之 **1.94 倍**）。

---

## 二、軟硬體開發與實測環境

| 類別 | 規格與實機參數 |
| :--- | :--- |
| **邊緣運算平台** | NVIDIA Jetson Nano（4-core ARM Cortex-A57 @ 1.43 GHz, 128-core Maxwell GPU, 4 GB LPDDR4 Unified Memory） |
| **作業系統 / 核心** | Ubuntu 18.04 aarch64, L4T R32.4.4（JetPack 4.4.1）, **Linux Kernel `4.9.140-tegra`** |
| **CMA 實體記憶體池** | `CONFIG_CMA=y`, `CONFIG_DMA_CMA=y`, `CONFIG_VIDEOBUF2_DMA_CONTIG=y`；總計 **464 MB**（`CmaTotal: 475,136 kB`） |
| **全域快門相機** | ThriftyCam（OmniVision **OG02B1B** 2MP 全域快門感測器，USB ID `05c8:0a00` `SPCA2630`，硬體支援 USB 3.0 5Gbps；實測以 USB 2.0 High-Speed 480 Mbps 連線驗證頻寬壓縮） |
| **相機實機支援格式** | 硬體 `MJPG`：`1600×1304` / `1280×720` / `640×480` / `320×240` @ 60 FPS；未壓縮 `YUYV`：`1600×1304` @ 5 FPS |
| **相機硬體曝光範圍** | `V4L2_CID_EXPOSURE_AUTO=1`（Manual），`V4L2_CID_EXPOSURE_ABSOLUTE` 範圍 `3`（0.3 ms）〜`8192`（819.2 ms），實測鎖定 `10`（1.0 ms） |
| **視覺加速函式庫** | Jetson Multimedia API（`NvJPEGDecoder` / NVJPG、`nvbuf_utils` / VIC、`NvEGLImageFromFd`）、CUDA 10.2、OpenCV 4.1.1、AprilRobotics `libapriltag`（tag36h11, 4 threads） |

本系統搭配之 ThriftyCam（OmniVision OG02B1B 2MP `1600×1304` 全域快門感測器）硬體輸出上限為 60 FPS；實測顯示本驅動與零拷貝視覺管線於 60 FPS 下可達 100% 滿載零掉幀，且單幀 Capture-to-Detection 僅耗時 3.80 ms（理論可支撐 >200 FPS 資料流），足以應對更高幀率之全域快門感測器。

---

## 三、系統整體架構設計

本系統打通從 USB 實體層、Linux Kernel V4L2/CMA 子系統到 Jetson 硬體加速引擎（NVJPG / VIC / Maxwell GPU）之完整零拷貝資料流：

```mermaid
flowchart LR
    CAM["ThriftyCam Global Shutter\n(1ms Manual Exp + HW MJPEG)"] -->|USB 2.0 Isochronous URB| XUSB["Tegra xHCI Controller\n(70090000.xusb)"]
    XUSB -->|Direct Write| CMA["uvcvideo_zc.ko\nvb2_dma_contig (4x CMA Ring)\n0xff800000..0xff200000"]
    CMA -->|VIDIOC_EXPBUF\nZero-Copy DMA-BUF FD| NVJPG["NVIDIA NVJPG HW Engine\nNvJPEGDecoder::decodeToFd()"]
    NVJPG -->|NVMM DMA-BUF FD| VIC["NVIDIA VIC HW Engine\nNvBufferTransform -> NV12 PitchLinear"]
    VIC -->|NvEGLImageFromFd +\ncuGraphicsEGLRegisterImage| CUDA["CUDA Preprocess Kernel\nFused 2x Downsample + Contrast"]
    CUDA -->|CPU-Cached Unified Memory\nZero cudaMemcpy| TAG["libapriltag (tag36h11)\n4-Thread Detection & Overlay"]
    CMA -.->|Baseline Comparison\nVB2_READ copy_to_user| READ["Traditional read() +\nOpenCV CPU imdecode"]
```

---

## 四、Linux Kernel 驅動設計與實作（`uvcvideo_zc.ko`）

### 4.1 原廠 `uvcvideo` 驅動瓶頸分析
經剖析 L4T R32.4.4 原廠 `drivers/media/usb/uvc/` 核心原始碼，發現三項限制高效率零拷貝與基準對比的結構性問題：
1. **實體非連續記憶體配置**：`uvc_queue.c` 預設採用 `vb2_vmalloc_memops`，其透過 `vmalloc_user()` 配置僅虛擬位址連續、實體頁框離散的記憶體，無法直接提供給需要連續實體記憶體或硬體 DMA 映射的嵌入式加速管線。
2. **缺乏 USB 主控制器 DMA 裝置綁定**：直接切換為 `vb2_dma_contig_memops` 時，因 USB interface device 本身缺乏有效 DMA mask，若未將 `vb2_queue.dev` 指向主控制器 `stream->dev->udev->bus->controller`（即 Tegra `70090000.xusb`），`dma_alloc_coherent()` 將配置失敗。
3. **未實作 `read()` I/O 路徑**：原廠 `uvc_v4l2_read()` 直接回傳 `-EINVAL` 且 `io_modes` 未開啟 `VB2_READ`，導致無法在相同核心驅動與硬體條件下對比傳統 `read()`（`copy_to_user`）與 `VIDIOC_EXPBUF` DMA-BUF 零拷貝之效能差異。

### 4.2 核心模組改造重點（詳見 `driver/uvcvideo_zc.patch`，共 373 行差異）
本專題以 Out-of-Tree Kernel Module 形式建置獨立驅動 **`uvcvideo_zc.ko`**（v1.1.1-zc），可在不重編整體核心與不重開機的情況下動態卸載原廠模組並載入：

1. **CMA 連續記憶體配置（`uvc_queue.c`）**：
   - 引入 `<media/videobuf2-dma-contig.h>`，將 `queue->queue.mem_ops` 改為 `&vb2_dma_contig_memops`。
   - 於 `uvc_queue_init()` 指定 `queue->queue.dev = stream->dev->udev->bus->controller;`，並於 `uvc_queue_setup()` 明確指派 `alloc_devs[0] = vq->dev;`。
   - 於 `uvc_buffer_prepare()` 與 `uvc_export_buffer()` 呼叫 `vb2_dma_contig_plane_dma_addr(vb, 0)` 記錄並印出真實 CMA 實體 DMA 位址。
2. **雙軌 I/O 能力開啟（`uvc_queue.c`、`uvc_v4l2.c`）**：
   - 開啟 `VB2_MMAP | VB2_USERPTR | VB2_DMABUF | VB2_READ`，於 `uvc_ioctl_querycap()` 回報驅動名稱 `"uvcvideo_zc"` 與 `V4L2_CAP_READWRITE`。
   - 實作 `uvc_queue_read()` 並在持有 `queue->mutex` 下安全呼叫 `vb2_read()`（配合 `vb2_ops_wait_prepare/finish` 避免死鎖），於 `uvc_v4l2_read()` 先取得 `uvc_acquire_privileges()` 再進行讀取。
3. **核心層 `debugfs` 即時遙測介面（`uvc_debugfs.c`、`uvcvideo.h`）**：
   - 建立 `/sys/kernel/debug/usb/uvcvideo_zc/<bus>-<dev>/zc_stats`，以 `atomic64_t` 與 `ktime_get_ns()` 即時追蹤 CMA 配置數量、DMA 實體位址、`VIDIOC_EXPBUF` 導出次數、`read()` 呼叫次數與複製位元組數、完成幀數、掉幀數與核心層幀間隔（µs）。

### 4.3 實機核心載入與 CMA 配置驗證截錄
載入 `uvcvideo_zc.ko` 後，實機 `dmesg` 證實成功透過 `70090000.xusb` 配置 **4 組 2 MB 對齊的連續實體 CMA 緩衝區** 並導出為 DMA-BUF FD：

```text
[ 5033.659672] uvcvideo_zc: initialized vb2_dma_contig queue (dma_dev=70090000.xusb, modes=MMAP|USERPTR|DMABUF|READ)
[ 5033.703654] USB Video Class Zero-Copy Driver (V4L2 CMA/DMA-BUF) (1.1.1-zc)
[ 5034.882555] uvcvideo_zc: vb2_dma_contig queue_setup: 4 buffers x 1843200 bytes (dma_dev=70090000.xusb)
[ 5034.888582] uvcvideo_zc: VIDIOC_EXPBUF idx=0 -> dmabuf_fd=4 (cma_dma_addr=0x00000000ff800000)
[ 5034.888983] uvcvideo_zc: VIDIOC_EXPBUF idx=1 -> dmabuf_fd=6 (cma_dma_addr=0x00000000ff600000)
[ 5034.889169] uvcvideo_zc: VIDIOC_EXPBUF idx=2 -> dmabuf_fd=8 (cma_dma_addr=0x00000000ff400000)
[ 5034.889338] uvcvideo_zc: VIDIOC_EXPBUF idx=3 -> dmabuf_fd=10 (cma_dma_addr=0x00000000ff200000)
```

實機讀取 `/sys/kernel/debug/usb/uvcvideo_zc/1-5/zc_stats` 遙測輸出：
```text
driver: uvcvideo_zc (1.1.1-zc)
mem_ops: vb2_dma_contig (CMA)
dma_dev: 70090000.xusb
last_cma_dma_addr: 0x00000000ff800000
dmabuf_exports: 56
read_calls: 975
read_bytes: 100945347
frames_done: 2780
frames_dropped: 1
```

---

## 五、User Space 硬體加速管線與關鍵系統除錯調校

在實機整合 NVJPG、VIC、CUDA 與 AprilTag 的過程中，我們解決了四項嵌入式 Linux 與 Tegra 系統級關鍵問題：

1. **Tegra 統一記憶體快取特性調校（關鍵延遲突破！）**：
   - 初期將 CUDA 下採樣輸出配置於 `cudaHostAlloc(..., cudaHostAllocMapped)`，實測發現該記憶體於 ARM64 CPU 側為 **uncached（Write-Combining）**，導致 `libapriltag` 隨機存取像素時產生大量 L1/L2 Cache Miss，使 `640×480` 偵測耗時達 `3.79 ms`（總延遲 P99 高達 `13.65 ms`）。
   - 改為 **`cudaMallocManaged(..., cudaMemAttachGlobal)`（CPU-Cached Unified Memory）** 後，GPU 寫入完畢即可由 ARM CPU 透過硬體快取高速讀取，且完全免除 `cudaMemcpy`；AprilTag 耗時瞬間降至 **`2.36 ms`**，使 `640×480` 總延遲壓低至 **Mean `3.80 ms`、P99 `4.65 ms`**（全面達成 `< 5 ms` 目標！）。
2. **消除 `libnvjpeg` 與 OpenCV `libjpeg` 動態連結 ABI 衝突**：
   - Jetson Multimedia API 的 `-lnvjpeg` 導出修改版 `libjpeg-8b` 符號，若同一執行檔同時呼叫 OpenCV JPEG 編解碼（`cv::imdecode` / `.jpg` `imwrite`）會導致結構體大小不符而發生 Segmentation Fault。我們將傳統 CPU 對照組獨立編譯為 `apriltag_cpu_baseline`（不連結 `-lnvjpeg`），並於零拷貝管線改用 PNG 輸出截圖，徹底根除衝突。
3. **USB 串流啟動首幀完整性防護**：
   - UVC 相機剛執行 `VIDIOC_STREAMON` 時首張封包可能自影格中段開始（缺乏 JPEG SOI 標頭 `0xFF 0xD8`），會觸發 `libnvjpeg` 預設錯誤處理中止程式。我們於解碼前加入 SOI 標頭檢查並安全跳過殘缺啟動幀，確保長時間連續運作零崩潰。
4. **持久性 EGL/CUDA 映射零重建開銷**：
   - 僅於啟動階段建立一次 PitchLinear NV12 NVMM `NvBuffer`、`NvEGLImageFromFd(NULL, nv12_fd)` 與 `cuGraphicsEGLRegisterImage()`，每幀直接透過 VIC 硬體更新內容並執行 CUDA Kernel，避免每幀反覆註冊 EGL/CUDA 資源之系統呼叫延遲。

---

## 六、實機效能實驗數據與分析

### 6.1 DEMO 1：硬體 MJPEG 壓縮突破 USB 2.0 頻寬限制

| 格式與解析度 | 理論 60 FPS 未壓縮頻寬 | 實測平均單幀大小 | 實測 USB 頻寬 | 實測 FPS | 壓縮比 / 效能倍率 |
| :--- | :---: | :---: | :---: | :---: | :---: |
| `YUYV 1600×1304`（未壓縮） | 238.8 MB/s | 4,075.0 KB | 10.01 MB/s | **2.52 FPS** | 基準（1.0×） |
| **`MJPG 1600×1304`（硬體壓縮）** | 238.8 MB/s | **227.4 KB** | **13.38 MB/s** | **60.23 FPS** | **壓縮 17.9× / FPS 23.9×** |
| **`MJPG 1280×720`（硬體壓縮）** | 105.5 MB/s | **91.3 KB** | **5.37 MB/s** | **60.23 FPS** | **壓縮 19.7× / 滿幀 60 FPS** |

![DEMO 1 頻寬壓縮對比](../results/charts/chart1_bandwidth_compression.png)

### 6.2 DEMO 2：傳統 `read()` vs. V4L2 CMA DMA-BUF 零拷貝對比

| 解析度（MJPG, exp=1.0ms） | 讀取模式 | 實測 FPS | 幀間隔 Mean ± Std (ms) | P99 間隔 (ms) | Process CPU % | 單幀正規化 CPU 成本 |
| :--- | :--- | :---: | :---: | :---: | :---: | :---: |
| `640×480` | 傳統 `read()` | 30.65 | 32.63 ± 2.92 | 35.99 | 0.07% | 0.022 ms/frame |
| **`640×480`** | **CMA DMA-BUF** | **60.29** | **16.59 ± 1.41** | **20.00** | **<0.01%** | **<0.001 ms/frame** |
| `1280×720` | 傳統 `read()` | 30.67 | 32.61 ± 2.90 | 35.96 | 0.21% | 0.067 ms/frame |
| **`1280×720`** | **CMA DMA-BUF** | **60.23** | **16.60 ± 1.40** | **19.95** | **<0.01%** | **<0.001 ms/frame** |
| `1600×1304` | 傳統 `read()` | 30.57 | 32.72 ± 3.13 | 35.96 | 0.75% | 0.246 ms/frame |
| **`1600×1304`** | **CMA DMA-BUF** | **60.23** | **16.60 ± 1.42** | **20.01** | **0.10%** | **0.017 ms/frame（14.5× 省電）** |

**深度核心根因解析**：透過 `dmesg` 可觀察到 `vb2_read()`（`__vb2_init_fileio`）僅配置 1 個緩衝區並執行同步 `copy_to_user()`；在 CPU 搬移 uncached CMA 資料期間，核心 `irqqueue` 處於空窗狀態，導致隔幀 USB SOF 封包直接遺失，FPS 精準腰斬至 ~30.6 FPS。反觀 CMA DMA-BUF 零拷貝以 4 組環狀緩衝區配合 `VIDIOC_EXPBUF`，完全免去 `copy_to_user()`，實現 **2× 吞吐量**、**55% 更低抖動** 與 **最高 14.5× 更低之單幀 CPU 開銷**。

![DEMO 2 read vs DMA-BUF](../results/charts/chart2_read_vs_dmabuf.png)

![DEMO 2 幀間隔穩定度時序圖](../results/charts/chart3_fps_stability_timeseries.png)

### 6.3 DEMO 3 & 4：端對端 Capture-to-Detection 延遲拆解與視覺化

| 解析度 | 管線模式 | 端對端 FPS | 解碼 (ms) | 前處理 (ms) | AprilTag (ms) | **總處理延遲 Mean (ms)** | **P95 / P99 (ms)** | 正規化 CPU / 幀 |
| :--- | :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| **`640×480`** | **Zero-Copy (CMA+NVJPG+CUDA)** | **60.24** | **1.01** | **0.43** | **2.36** | **3.80 ms** | **4.21 / 4.65 ms** | **5.42 ms/frame** |
| `640×480` | CPU Baseline (`read()`+OpenCV) | 30.63 | 2.52 | 0.26 | 2.50 | 5.29 ms | 5.73 / 5.99 ms | 7.60 ms/frame |
| **`1280×720`** | **Zero-Copy (CMA+NVJPG+CUDA)** | **59.39** | **2.42** | **0.56** | **5.74** | **8.72 ms** | **9.76 / 11.82 ms** | **14.13 ms/frame** |
| `1280×720` | CPU Baseline (`read()`+OpenCV) | 30.55 | 7.95 | 0.95 | 6.27 | 15.17 ms | 15.83 / 16.36 ms | 22.49 ms/frame |

- **解碼引擎加速**：NVIDIA NVJPG 硬體解碼在 `1280×720` 僅需 **2.42 ms**，較 ARM Cortex-A57 CPU 軟體解碼（`7.95 ms`）快 **3.28 倍**。
- **達成 < 5 ms 極低延遲目標**：在 `640×480 @ 60 FPS` 模式下，整體 Capture-to-Detection 延遲 **Mean = 3.80 ms、P99 = 4.65 ms**，穩定低於 5 ms 門檻，且吞吐量為傳統 CPU 管線之 **1.97 倍**、單幀 CPU 成本節省 **28.7%**（`1280×720` 節省 **37.2%**）。

![DEMO 3 & 4 延遲拆解與效能對比](../results/charts/chart4_pipeline_latency_breakdown.png)

![DEMO 4 延遲 CDF 與箱型圖](../results/charts/chart5_latency_distribution.png)

#### 實機零拷貝擷取畫面截圖（`1280×720`, 1.0 ms 手動短曝光, NVJPG + CUDA 即時 HUD）
![實機截圖](../results/snapshot_zc_1280x720.png)

---

## 七、結論與未來展望

本專題完整實踐了從 Linux Kernel 驅動改造到邊緣 GPU 零拷貝視覺管線的垂直整合：
1. 成功開發並實機驗證 Out-of-Tree 核心模組 **`uvcvideo_zc.ko`**，解決原廠 `uvcvideo` 無法使用 `videobuf2-dma-contig`（CMA 連續實體記憶體）與缺乏 `read()` 介面之限制，並提供 `debugfs` 核心層即時觀測機制。
2. 透過實機對比實驗明確量化了傳統 `read()` 因單緩衝區 `copy_to_user()` 造成的隔幀遺失與 CPU 開銷，證實 `VIDIOC_EXPBUF` DMA-BUF 零拷貝可帶來 **2× 穩定幀率** 與 **最高 14.5× 單幀 CPU 節省**。
3. 串接 NVJPG 硬體解碼、VIC 轉換、EGL/CUDA 零拷貝前處理與 CPU-cached Unified Memory，成功於 Jetson Nano 達成 **60.24 FPS** 與 **3.80 ms（P99 4.65 ms < 5 ms）** 的極低延遲 AprilTag 視覺管線。

**未來擴充方向**：
- 整合 USB 3.0 120 FPS 全域快門感測器（或 MIPI CSI-2 OV9281 直連 Tegra VI/ISP），進一步消除 USB 2.0 封包化延遲。
- 將 AprilTag 的 `quad_thresh` 與連通元件標記移植至 GPU CUDA（如 971-Robot-Code / Isaac ROS GPU AprilTag 演算法），可望在 `1280×720` 亦壓低至 4 ms 以內。
- 串接硬體 GPIO LED 閃光觸發器與高速攝影機，自動化量測完整光學到顯示器之 Glass-to-Glass 絕對延遲。
