#!/usr/bin/env python3
"""
build_presentation.py - Generate a polished 12-slide widescreen (16:9) PowerPoint
presentation (.pptx) with embedded real benchmark charts, kernel code highlights,
and Traditional Chinese speaker notes for the Linux Kernel Final Project.
"""

import os
from pptx import Presentation
from pptx.util import Inches, Pt
from pptx.dml.color import RGBColor
from pptx.enum.text import PP_ALIGN, MSO_ANCHOR
from pptx.enum.shapes import MSO_SHAPE

# Palette: Deep Navy + NVIDIA/Emerald Green + Crisp Slate White
C_NAVY      = RGBColor(0x0F, 0x17, 0x2A)  # Dark title/header background
C_NAVY_MID  = RGBColor(0x1E, 0x29, 0x3B)  # Dark card / code block
C_BG_LIGHT  = RGBColor(0xF8, 0xFA, 0xFC)  # Clean slide background
C_WHITE     = RGBColor(0xFF, 0xFF, 0xFF)
C_TEXT      = RGBColor(0x1E, 0x29, 0x3B)
C_MUTED     = RGBColor(0x64, 0x74, 0x8B)
C_GREEN     = RGBColor(0x10, 0xB9, 0x81)  # Accent green (zero-copy / pass)
C_GREEN_DK  = RGBColor(0x04, 0x78, 0x57)
C_BLUE      = RGBColor(0x25, 0x63, 0xEB)  # Secondary accent blue
C_AMBER     = RGBColor(0xD9, 0x77, 0x06)  # Highlight amber
C_RED       = RGBColor(0xDC, 0x26, 0x26)  # Bottleneck / baseline red
C_BORDER    = RGBColor(0xCB, 0xD5, 0xE1)
C_CODE_TXT  = RGBColor(0xE2, 0xE8, 0xF0)
C_CODE_GRN  = RGBColor(0x34, 0xD3, 0x99)

FONT_ZH = "Microsoft JhengHei"
FONT_CODE = "Consolas"

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CHARTS = os.path.join(ROOT, "results", "charts")
RESULTS = os.path.join(ROOT, "results")
OUT_PPTX = os.path.join(ROOT, "docs", "V4L2_ZeroCopy_Presentation.pptx")


def set_bg(slide, color):
    bg = slide.background
    fill = bg.fill
    fill.solid()
    fill.fore_color.rgb = color


def add_rect(slide, x, y, w, h, fill_color, border_color=None, border_pt=1.0, rounded=False):
    shape_type = MSO_SHAPE.ROUNDED_RECTANGLE if rounded else MSO_SHAPE.RECTANGLE
    sh = slide.shapes.add_shape(shape_type, Inches(x), Inches(y), Inches(w), Inches(h))
    sh.fill.solid()
    sh.fill.fore_color.rgb = fill_color
    if border_color:
        sh.line.color.rgb = border_color
        sh.line.width = Pt(border_pt)
    else:
        sh.line.fill.background()
    if rounded and len(sh.adjustments) > 0:
        sh.adjustments[0] = 0.06
    return sh


def add_text(slide, x, y, w, h, text, size=14, bold=False, color=C_TEXT,
             font=FONT_ZH, align=PP_ALIGN.LEFT, valign=MSO_ANCHOR.TOP):
    tb = slide.shapes.add_textbox(Inches(x), Inches(y), Inches(w), Inches(h))
    tf = tb.text_frame
    tf.word_wrap = True
    tf.vertical_anchor = valign
    tf.margin_left = Inches(0.05)
    tf.margin_right = Inches(0.05)
    tf.margin_top = Inches(0.03)
    tf.margin_bottom = Inches(0.03)
    p = tf.paragraphs[0]
    p.alignment = align
    run = p.add_run()
    run.text = text
    run.font.name = font
    run.font.size = Pt(size)
    run.font.bold = bold
    run.font.color.rgb = color
    return tb


def add_bullets(slide, x, y, w, h, items, size=13.5, color=C_TEXT, space_after=6, font=FONT_ZH):
    """items: list of str or tuple(bold_prefix, rest_text)"""
    tb = slide.shapes.add_textbox(Inches(x), Inches(y), Inches(w), Inches(h))
    tf = tb.text_frame
    tf.word_wrap = True
    tf.margin_left = Inches(0.06)
    tf.margin_right = Inches(0.06)
    tf.margin_top = Inches(0.04)
    tf.margin_bottom = Inches(0.04)
    for i, item in enumerate(items):
        p = tf.paragraphs[0] if i == 0 else tf.add_paragraph()
        p.space_after = Pt(space_after)
        p.line_spacing = 1.18
        if isinstance(item, tuple):
            r0 = p.add_run()
            r0.text = "▸ " + item[0]
            r0.font.name = font
            r0.font.size = Pt(size)
            r0.font.bold = True
            r0.font.color.rgb = color
            r1 = p.add_run()
            r1.text = item[1]
            r1.font.name = font
            r1.font.size = Pt(size)
            r1.font.bold = False
            r1.font.color.rgb = color
        else:
            r = p.add_run()
            r.text = "▸ " + item
            r.font.name = font
            r.font.size = Pt(size)
            r.font.color.rgb = color
    return tb


def add_header(slide, section_tag, title, page_num, total_pages=12):
    set_bg(slide, C_BG_LIGHT)
    # Top navy header bar
    add_rect(slide, 0, 0, 13.333, 1.05, C_NAVY)
    # Green accent bar on left
    add_rect(slide, 0, 0, 0.12, 1.05, C_GREEN)
    add_text(slide, 0.35, 0.10, 4.5, 0.28, section_tag, size=11, bold=True, color=C_GREEN)
    add_text(slide, 0.35, 0.36, 11.8, 0.58, title, size=24, bold=True, color=C_WHITE)
    # Bottom subtle footer
    add_rect(slide, 0, 7.16, 13.333, 0.34, RGBColor(0xE2, 0xE8, 0xF0))
    add_text(slide, 0.35, 7.19, 9.5, 0.28,
             "Linux Kernel 期末專題｜基於 V4L2 零拷貝機制與全域快門相機之高幀率低延遲視覺驅動系統設計",
             size=9.5, color=C_MUTED)
    add_text(slide, 11.8, 7.19, 1.2, 0.28, f"{page_num} / {total_pages}",
             size=9.5, bold=True, color=C_NAVY, align=PP_ALIGN.RIGHT)


def add_notes(slide, text):
    notes_slide = slide.notes_slide
    tf = notes_slide.notes_text_frame
    tf.text = text


def add_kpi_card(slide, x, y, w, h, label, value, sub, accent=C_GREEN):
    add_rect(slide, x, y, w, h, C_WHITE, border_color=C_BORDER, border_pt=1.0, rounded=True)
    add_rect(slide, x, y, w, 0.08, accent)
    add_text(slide, x + 0.12, y + 0.14, w - 0.24, 0.30, label, size=11, bold=True, color=C_MUTED)
    add_text(slide, x + 0.12, y + 0.44, w - 0.24, 0.52, value, size=22, bold=True, color=accent)
    add_text(slide, x + 0.12, y + 0.96, w - 0.24, 0.36, sub, size=10.5, color=C_TEXT)


def add_code_box(slide, x, y, w, h, title, code_text, font_size=10.5):
    add_rect(slide, x, y, w, h, C_NAVY_MID, border_color=C_NAVY, border_pt=1.0, rounded=True)
    add_rect(slide, x, y, w, 0.34, C_NAVY)
    add_text(slide, x + 0.12, y + 0.04, w - 0.24, 0.26, title, size=10.5, bold=True, color=C_CODE_GRN, font=FONT_CODE)
    add_text(slide, x + 0.12, y + 0.40, w - 0.24, h - 0.46, code_text,
             size=font_size, color=C_CODE_TXT, font=FONT_CODE)


def add_styled_table(slide, x, y, w, h, headers, rows, col_widths=None, font_size=11):
    tbl_shape = slide.shapes.add_table(len(rows) + 1, len(headers), Inches(x), Inches(y), Inches(w), Inches(h))
    tbl = tbl_shape.table
    if col_widths:
        for i, cw in enumerate(col_widths):
            tbl.columns[i].width = Inches(cw)
    # Header row
    for c, h_text in enumerate(headers):
        cell = tbl.cell(0, c)
        cell.fill.solid()
        cell.fill.fore_color.rgb = C_NAVY
        cell.vertical_anchor = MSO_ANCHOR.MIDDLE
        p = cell.text_frame.paragraphs[0]
        p.alignment = PP_ALIGN.CENTER
        r = p.add_run()
        r.text = h_text
        r.font.name = FONT_ZH
        r.font.size = Pt(font_size)
        r.font.bold = True
        r.font.color.rgb = C_WHITE
    # Data rows
    for r_idx, row in enumerate(rows):
        bg = C_WHITE if r_idx % 2 == 0 else RGBColor(0xF1, 0xF5, 0xF9)
        for c, val in enumerate(row):
            cell = tbl.cell(r_idx + 1, c)
            cell.fill.solid()
            cell.fill.fore_color.rgb = bg
            cell.vertical_anchor = MSO_ANCHOR.MIDDLE
            p = cell.text_frame.paragraphs[0]
            p.alignment = PP_ALIGN.LEFT if c == 0 else PP_ALIGN.CENTER
            r = p.add_run()
            r.text = str(val)
            r.font.name = FONT_ZH
            r.font.size = Pt(font_size)
            r.font.bold = (c == 0)
            r.font.color.rgb = C_TEXT
    return tbl_shape


def add_picture_fit(slide, img_path, x, y, max_w, max_h):
    """Add picture preserving aspect ratio centered inside (x, y, max_w, max_h)."""
    from PIL import Image
    with Image.open(img_path) as im:
        iw, ih = im.size
    ratio = min(max_w / iw, max_h / ih)
    pw, ph = iw * ratio, ih * ratio
    px = x + (max_w - pw) / 2.0
    py = y + (max_h - ph) / 2.0
    slide.shapes.add_picture(img_path, Inches(px), Inches(py), width=Inches(pw), height=Inches(ph))


def build_deck():
    prs = Presentation()
    prs.slide_width = Inches(13.333)
    prs.slide_height = Inches(7.5)
    blank = prs.slide_layouts[6]

    # =========================================================================
    # SLIDE 1: Title Slide
    # =========================================================================
    s1 = prs.slides.add_slide(blank)
    set_bg(s1, C_NAVY)
    add_rect(s1, 0, 0, 0.25, 7.5, C_GREEN)
    add_rect(s1, 0.8, 1.05, 2.7, 0.42, C_GREEN_DK, rounded=True)
    add_text(s1, 0.85, 1.10, 2.6, 0.34, "LINUX KERNEL FINAL PROJECT",
             size=12, bold=True, color=C_WHITE, align=PP_ALIGN.CENTER)

    add_text(s1, 0.8, 1.75, 11.8, 1.55,
             "基於 V4L2 零拷貝機制與全域快門相機之\n高幀率低延遲視覺驅動系統設計",
             size=38, bold=True, color=C_WHITE)
    add_text(s1, 0.8, 3.55, 11.6, 0.85,
             "Design of a High-FPS, Low-Latency Vision Driver System Based on\nV4L2 Zero-Copy Mechanism and Global Shutter Cameras",
             size=18, color=RGBColor(0x94, 0xA3, 0xB8))

    add_rect(s1, 0.8, 4.65, 11.7, 0.04, C_GREEN)

    # Bottom info cards on title slide
    specs = [
        ("開發平台", "NVIDIA Jetson Nano\nLinux Kernel 4.9.140-tegra"),
        ("核心驅動模組", "自建 uvcvideo_zc.ko\nvb2_dma_contig (CMA) + DMA-BUF"),
        ("相機硬體", "ThriftyCam (OG02B1B)\n2MP 全域快門 + 硬體 MJPEG"),
        ("實測成果", "60.2 FPS 零掉幀｜3.80 ms 延遲\n單幀 CPU 成本最高降 14.5×"),
    ]
    for idx, (k, v) in enumerate(specs):
        cx = 0.8 + idx * 2.98
        add_rect(s1, cx, 5.05, 2.78, 1.45, C_NAVY_MID, border_color=RGBColor(0x33, 0x41, 0x55), rounded=True)
        add_text(s1, cx + 0.15, 5.18, 2.48, 0.30, k, size=11, bold=True, color=C_GREEN)
        add_text(s1, cx + 0.15, 5.52, 2.48, 0.85, v, size=13, color=C_WHITE)

    add_notes(s1,
        "各位老師、同學大家好，今天要報告我們的 Linux Kernel 期末專題："
        "「基於 V4L2 零拷貝機制與全域快門相機之高幀率低延遲視覺驅動系統設計」。\n"
        "本專題在 NVIDIA Jetson Nano（Linux Kernel 4.9.140-tegra）上，改造並實作獨立可載入核心驅動模組 uvcvideo_zc.ko，"
        "整合 CMA 連續實體記憶體、VIDIOC_EXPBUF DMA-BUF 零拷貝，並串接 NVJPG 硬體解碼與 CUDA 零拷貝前處理，"
        "最終在實機達成 60.2 FPS 滿幀零掉幀與 3.80 ms（P99 4.65 ms < 5 ms）的極低延遲 AprilTag 定位。")

    # =========================================================================
    # SLIDE 2: Motivation & Problem Statement
    # =========================================================================
    s2 = prs.slides.add_slide(blank)
    add_header(s2, "01 / MOTIVATION & PROBLEM", "研究動機與系統三大瓶頸分析", 2)

    problems = [
        ("瓶頸 1：USB 實體頻寬受限", C_RED,
         "• 2MP 1600×1304 未壓縮 YUYV 單幀 4.07 MB\n"
         "• 60 FPS 理論頻寬達 238.8 MB/s，遠超 USB 2.0 有效上限（~24.6 MB/s）\n"
         "• 實測未壓縮僅剩 2.52 FPS，無法用於高速追蹤"),
        ("瓶頸 2：傳統 V4L2 記憶體拷貝", C_AMBER,
         "• 原廠 uvcvideo 採 vb2_vmalloc（實體碎片頁面），不利硬體零拷貝\n"
         "• 傳統 read() 僅配單一緩衝區並同步 copy_to_user()\n"
         "• 搬移期間 USB 佇列空窗，實測 FPS 直接腰斬（60 → 30.6 FPS）"),
        ("瓶頸 3：CPU 解碼與動態模糊", C_BLUE,
         "• ARM Cortex-A57 軟解 720p MJPEG 耗時 ~8 ms，拖垮總延遲\n"
         "• 傳統捲簾快門與長曝光在高速移動下產生斜切果凍效應與模糊\n"
         "• AprilTag 四邊形角點失效，定位中斷"),
    ]
    for i, (ptitle, col, body) in enumerate(problems):
        px = 0.4 + i * 4.25
        add_rect(s2, px, 1.32, 4.02, 3.15, C_WHITE, border_color=C_BORDER, rounded=True)
        add_rect(s2, px, 1.32, 4.02, 0.10, col)
        add_text(s2, px + 0.16, 1.52, 3.70, 0.40, ptitle, size=15.5, bold=True, color=col)
        add_text(s2, px + 0.16, 2.00, 3.70, 2.35, body, size=13, color=C_TEXT)

    # Bottom solution KPI bar
    add_text(s2, 0.4, 4.70, 12.5, 0.35, "本專題設計目標與實機達成指標", size=15, bold=True, color=C_NAVY)
    add_kpi_card(s2, 0.40, 5.12, 2.95, 1.75, "自建核心驅動模組", "uvcvideo_zc.ko", "vb2_dma_contig (CMA) + EXPBUF", C_GREEN)
    add_kpi_card(s2, 3.55, 5.12, 2.95, 1.75, "硬體 MJPEG 頻寬壓縮", "17.9× 壓縮", "238.8 → 13.4 MB/s (60.2 FPS)", C_BLUE)
    add_kpi_card(s2, 6.70, 5.12, 2.95, 1.75, "零拷貝 CPU 效率", "14.5× 省 CPU", "1600×1304 單幀 0.017 vs 0.246ms", C_GREEN_DK)
    add_kpi_card(s2, 9.85, 5.12, 3.05, 1.75, "Capture-to-Detection", "3.80 ms", "640×480 P99 = 4.65 ms (< 5 ms!)", C_AMBER)

    add_notes(s2,
        "在機器人高速移動或無人機追蹤 AprilTag 的場景中，視覺管線會碰到三個典型瓶頸：\n"
        "第一是頻寬瓶頸，高解析度未壓縮影像超過 USB 2.0 負荷，實測只剩 2.5 FPS；\n"
        "第二是核心驅動瓶頸，原廠 uvcvideo 使用實體不連續的 vmalloc，而傳統 read() 介面又因為單緩衝同步 copy_to_user 造成幀率直接掉半；\n"
        "第三是軟體解碼耗時過長加上運動模糊。\n"
        "因此本專題從 Linux Kernel 驅動到 GPU 管線做完整垂直整合，達成下方四項實機指標。")

    # =========================================================================
    # SLIDE 3: System Architecture & Environment
    # =========================================================================
    s3 = prs.slides.add_slide(blank)
    add_header(s3, "02 / SYSTEM ARCHITECTURE", "端對端零拷貝視覺驅動系統架構", 3)

    # 6-stage pipeline diagram
    stages = [
        ("1. 全域快門相機", "ThriftyCam\nOG02B1B 2MP\nHW MJPEG\n1.0 ms 短曝光", C_NAVY),
        ("2. USB 主控制器", "Tegra xHCI\n70090000.xusb\nIsochronous\nURB 傳輸", C_BLUE),
        ("3. 自建核心模組", "uvcvideo_zc.ko\nvb2_dma_contig\n4×CMA 連續區\nVIDIOC_EXPBUF", C_GREEN_DK),
        ("4. 硬體解碼轉換", "NVIDIA NVJPG\ndecodeToFd()\n+ VIC 轉 NV12\nNVMM DMA-BUF", C_BLUE),
        ("5. CUDA 零拷貝", "NvEGLImage\nEGL→CUDA 映射\n2× 下採樣+增亮\n(0.43 ms)", C_AMBER),
        ("6. AprilTag 定位", "CPU-Cached\nUnified Mem\nlibapriltag 4T\n總延遲 3.80ms", C_GREEN),
    ]
    for i, (st_title, st_body, col) in enumerate(stages):
        sx = 0.35 + i * 2.13
        add_rect(s3, sx, 1.35, 1.92, 2.25, C_WHITE, border_color=col, border_pt=2.0, rounded=True)
        add_rect(s3, sx, 1.35, 1.92, 0.42, col)
        add_text(s3, sx + 0.05, 1.40, 1.82, 0.32, st_title, size=11.5, bold=True, color=C_WHITE, align=PP_ALIGN.CENTER)
        add_text(s3, sx + 0.08, 1.85, 1.76, 1.65, st_body, size=11, color=C_TEXT, align=PP_ALIGN.CENTER)
        if i < len(stages) - 1:
            add_text(s3, sx + 1.90, 2.22, 0.25, 0.40, "➜", size=16, bold=True, color=C_NAVY, align=PP_ALIGN.CENTER)

    # Zero-copy highlight banner
    add_rect(s3, 0.35, 3.76, 12.63, 0.48, RGBColor(0xEC, 0xFD, 0xF5), border_color=C_GREEN, rounded=True)
    add_text(s3, 0.50, 3.83, 12.3, 0.34,
             "零拷貝關鍵資料流：CMA DMA-BUF (免 copy_to_user)  ➜  NVMM DMA-BUF (NVJPG/VIC)  ➜  EGLImage/CUDA  ➜  Cached Unified Memory (免 cudaMemcpy)",
             size=12, bold=True, color=C_GREEN_DK, align=PP_ALIGN.CENTER)

    # Hardware/Software spec table
    add_styled_table(
        s3, 0.35, 4.42, 12.63, 2.50,
        headers=["系統層級", "實機軟硬體規格與關鍵參數"],
        rows=[
            ["邊緣運算平台", "NVIDIA Jetson Nano（4-core Cortex-A57 @ 1.43GHz, 128-core Maxwell GPU, 4GB LPDDR4 Unified Memory）"],
            ["核心與 CMA", "L4T R32.4.4 (JetPack 4.4.1)｜Linux Kernel 4.9.140-tegra (aarch64)｜CmaTotal = 464 MB（CONFIG_VIDEOBUF2_DMA_CONTIG=y）"],
            ["全域快門相機", "ThriftyCam（OmniVision OG02B1B 2MP 1600×1304 @ 60 FPS, 05c8:0a00 SPCA2630, 支援 0.3–819ms 手動曝光）"],
            ["視覺與加速 SDK", "Jetson Multimedia API（NvJPEGDecoder / nvbuf_utils / NvEGLImageFromFd）、CUDA 10.2、OpenCV 4.1.1、libapriltag 36h11"],
        ],
        col_widths=[2.4, 10.23],
        font_size=11.5
    )

    add_notes(s3,
        "這張架構圖呈現影像從鏡頭到辨識完成的 6 個階段：\n"
        "最前端由 ThriftyCam 進行硬體 MJPEG 壓縮與 1 ms 短曝光，透過 Tegra xHCI 控制器送進我們自建的 uvcvideo_zc.ko；\n"
        "核心端直接向 CMA 配置 4 塊連續實體記憶體，透過 VIDIOC_EXPBUF 導出 DMA-BUF FD 交給 User Space（完全免除 copy_to_user）；\n"
        "接著丟給 Jetson 的 NVJPG 硬體解碼與 VIC 轉成 PitchLinear NV12，再透過 NvEGLImageFromFd 零拷貝映射給我們寫的 CUDA Kernel 做 2 倍下採樣與對比增強，"
        "直接寫入 CPU-cached Unified Memory 給 4 執行緒 AprilTag 辨識，全程零 cudaMemcpy。")

    # =========================================================================
    # SLIDE 4: Kernel Driver Modification (uvcvideo_zc.ko)
    # =========================================================================
    s4 = prs.slides.add_slide(blank)
    add_header(s4, "03 / LINUX KERNEL DRIVER", "自建核心驅動模組 uvcvideo_zc.ko 改造設計", 4)

    add_styled_table(
        s4, 0.35, 1.28, 6.25, 3.60,
        headers=["核心機制", "原廠 uvcvideo", "自建 uvcvideo_zc.ko"],
        rows=[
            ["記憶體配置器", "vb2_vmalloc_memops\n(實體頁面分散)", "vb2_dma_contig_memops\n(CMA 連續實體記憶體)"],
            ["DMA 裝置綁定", "未指定 queue->dev\n(USB 介面無 DMA mask)", "綁定 udev->bus->controller\n(70090000.xusb) + alloc_devs[0]"],
            ["read() I/O 支援", "uvc_v4l2_read() 直接\nreturn -EINVAL", "開啟 VB2_READ + READWRITE\n實作 uvc_queue_read() 對照組"],
            ["DMA-BUF 追蹤", "無位址與次數紀錄", "VIDIOC_EXPBUF 記錄真實 CMA\n實體位址與導出次數"],
            ["核心遙測介面", "僅基本 URB 封包統計", "新增 debugfs zc_stats\n(atomic64 + ktime_get_ns)"],
        ],
        col_widths=[1.65, 2.20, 2.40],
        font_size=10.5
    )

    add_rect(s4, 0.35, 5.05, 6.25, 1.90, RGBColor(0xEF, 0xF6, 0xFF), border_color=C_BLUE, rounded=True)
    add_text(s4, 0.50, 5.14, 5.95, 0.32, "Out-of-Tree 核心模組優勢（373 行標準 Patch）", size=13, bold=True, color=C_BLUE)
    add_bullets(s4, 0.50, 5.48, 5.95, 1.40, [
        ("免重刷整體核心：", "針對 Kernel 4.9.140-tegra headers 秒速編譯 .ko"),
        ("動態熱切換：", "rmmod uvcvideo → insmod uvcvideo_zc.ko 即刻接管 /dev/video0"),
        ("同節點公平基準：", "同一裝置節點同時支援 read() 與 VIDIOC_EXPBUF"),
    ], size=11.5, space_after=4)

    # Code snippets on right
    code_q = (
        "// uvc_queue.c — 切換 CMA 連續記憶體與綁定 xHCI DMA 控制器\n"
        "#include <media/videobuf2-dma-contig.h>\n\n"
        "queue->queue.io_modes = VB2_MMAP | VB2_USERPTR\n"
        "                      | VB2_DMABUF | VB2_READ;\n"
        "queue->queue.mem_ops  = &vb2_dma_contig_memops;\n"
        "queue->queue.dev      = stream->dev->udev->bus->controller;\n\n"
        "// uvc_queue_setup() 明確指定 DMA 分配裝置\n"
        "alloc_devs[0] = vq->dev;\n\n"
        "// uvc_export_buffer() 記錄實際 CMA 實體位址\n"
        "dma_addr = vb2_dma_contig_plane_dma_addr(vb, 0);\n"
        "atomic64_inc(&queue->zc_stats.dmabuf_exports);"
    )
    add_code_box(s4, 6.82, 1.28, 6.16, 3.60, "driver/uvcvideo_zc/uvc_queue.c (核心修改重點)", code_q, font_size=10.5)

    code_v = (
        "// uvc_v4l2.c — 實作 read() 路徑並正確持鎖呼叫 vb2_read()\n"
        "static ssize_t uvc_v4l2_read(struct file *file,\n"
        "        char __user *data, size_t count, loff_t *ppos) {\n"
        "    if (uvc_acquire_privileges(handle) < 0) return -EBUSY;\n"
        "    return uvc_queue_read(&stream->queue, data, count,\n"
        "                          ppos, file->f_flags & O_NONBLOCK);\n"
        "}"
    )
    add_code_box(s4, 6.82, 5.05, 6.16, 1.90, "driver/uvcvideo_zc/uvc_v4l2.c (開啟 VB2_READ 對照)", code_v, font_size=10.5)

    add_notes(s4,
        "這一頁是我們在 Linux Kernel 層最核心的實作貢獻。我們針對 L4T R32.4.4 原廠 uvcvideo 做了 373 行改造，打包成獨立可載入的 uvcvideo_zc.ko。\n"
        "重點有三個：第一，將 uvc_queue.c 的記憶體配置器從實體分散的 vb2_vmalloc 換成 vb2_dma_contig，並解決 USB 介面缺乏 DMA mask 的問題，"
        "將 queue->dev 指向 Tegra xHCI 主控制器 70090000.xusb；\n"
        "第二，原廠 uvc_v4l2_read 直接回傳 -EINVAL，我們開啟 VB2_READ 並正確透過 queue->mutex 呼叫 vb2_read()，讓同一個 /dev/video0 能公平比較 read() 與 DMA-BUF；\n"
        "第三，在 VIDIOC_EXPBUF 與影格完成中斷裡用 atomic64 與 ktime_get_ns 收集遙測數據，透過 debugfs 匯出。")

    # =========================================================================
    # SLIDE 5: Kernel Verification (dmesg + debugfs + patch)
    # =========================================================================
    s5 = prs.slides.add_slide(blank)
    add_header(s5, "03 / KERNEL VERIFICATION", "核心模組實機載入驗證：CMA 實體位址與 debugfs 遙測", 5)

    dmesg_txt = (
        "[ 5033.659672] uvcvideo_zc: initialized vb2_dma_contig queue\n"
        "               (dma_dev=70090000.xusb, modes=MMAP|USERPTR|DMABUF|READ)\n"
        "[ 5033.703654] USB Video Class Zero-Copy Driver (V4L2 CMA/DMA-BUF) (1.1.1-zc)\n"
        "[ 5034.882555] uvcvideo_zc: vb2_dma_contig queue_setup:\n"
        "               4 buffers x 1843200 bytes (dma_dev=70090000.xusb)\n"
        "[ 5034.888582] uvcvideo_zc: VIDIOC_EXPBUF idx=0 -> dmabuf_fd=4\n"
        "               (cma_dma_addr=0x00000000ff800000)\n"
        "[ 5034.888983] uvcvideo_zc: VIDIOC_EXPBUF idx=1 -> dmabuf_fd=6\n"
        "               (cma_dma_addr=0x00000000ff600000)\n"
        "[ 5034.889169] uvcvideo_zc: VIDIOC_EXPBUF idx=2 -> dmabuf_fd=8\n"
        "               (cma_dma_addr=0x00000000ff400000)\n"
        "[ 5034.889338] uvcvideo_zc: VIDIOC_EXPBUF idx=3 -> dmabuf_fd=10\n"
        "               (cma_dma_addr=0x00000000ff200000)\n"
        "[ 5035.485086] uvcvideo_zc: vb2_dma_contig queue_setup:\n"
        "               1 buffers x 1843200 bytes (dma_dev=70090000.xusb)  <-- read()!"
    )
    add_code_box(s5, 0.35, 1.28, 7.65, 4.15, "實機 dmesg 輸出 — 2 MB 對齊連續 CMA 實體位址證據", dmesg_txt, font_size=10.2)

    zc_txt = (
        "$ sudo cat /sys/kernel/debug/usb/uvcvideo_zc/1-5/zc_stats\n"
        "driver: uvcvideo_zc (1.1.1-zc)\n"
        "mem_ops: vb2_dma_contig (CMA)\n"
        "dma_dev: 70090000.xusb\n"
        "last_cma_dma_addr: 0x00000000ff800000\n"
        "dmabuf_exports: 56\n"
        "read_calls: 975\n"
        "read_bytes: 100945347\n"
        "frames_done: 2780\n"
        "frames_dropped: 1\n"
        "last_frame_bytes: 94514"
    )
    add_code_box(s5, 8.20, 1.28, 4.78, 4.15, "自建核心 debugfs 即時遙測輸出", zc_txt, font_size=10.5)

    # Bottom insight strip
    add_rect(s5, 0.35, 5.62, 12.63, 1.32, C_WHITE, border_color=C_GREEN, border_pt=1.5, rounded=True)
    add_text(s5, 0.55, 5.72, 12.2, 0.32, "實機核心日誌揭露的關鍵證據", size=14, bold=True, color=C_GREEN_DK)
    add_bullets(s5, 0.55, 6.06, 12.2, 0.85, [
        ("真實連續實體 CMA 配置：", "4 組緩衝區位址依序為 0xff800000 → 0xff600000 → 0xff400000 → 0xff200000（精準 2 MB 對齊連續實體空間）。"),
        ("預告 DEMO 2 掉幀真相：", "最後一行 dmesg 清楚拍到傳統 read() 只配置了 1 個緩衝區，這正是後續實驗 FPS 腰斬的根本原因！"),
    ], size=12, space_after=3)

    add_notes(s5,
        "這頁展示我們在 Jetson Nano 上實際載入 uvcvideo_zc.ko 後抓到的 dmesg 與 debugfs 輸出。\n"
        "左邊可以看到透過 70090000.xusb 申請的 4 個 CMA 緩衝區，實體 DMA 位址從 0xff800000 每隔 2 MB 連續往下配置，"
        "並由 VIDIOC_EXPBUF 導出成 DMA-BUF File Descriptor。\n"
        "也請特別留意左邊最後一行：當程式用傳統 read() 讀取時，videobuf2 只配置了 1 個緩衝區！右邊則是我們自建的 debugfs 遙測節點，隨時可監看核心層統計數據。")

    # =========================================================================
    # SLIDE 6: DEMO 1 — Bandwidth Compression & Exposure Control
    # =========================================================================
    s6 = prs.slides.add_slide(blank)
    add_header(s6, "04 / DEMO 1 RESULTS", "DEMO 1：硬體 MJPEG 壓縮突破 USB 頻寬與短曝光控制", 6)

    add_rect(s6, 0.35, 1.25, 12.63, 4.15, C_WHITE, border_color=C_BORDER, rounded=True)
    add_picture_fit(s6, os.path.join(CHARTS, "chart1_bandwidth_compression.png"), 0.45, 1.32, 12.43, 4.00)

    add_kpi_card(s6, 0.35, 5.55, 4.05, 1.42, "未壓縮 YUYV (1600×1304)", "2.52 FPS", "單幀 4,075 KB｜理論 238.8 MB/s 塞爆 USB", C_RED)
    add_kpi_card(s6, 4.64, 5.55, 4.05, 1.42, "硬體 MJPEG (1600×1304)", "60.23 FPS (23.9×)", "單幀 227.4 KB (17.9× 壓縮)｜實測 13.38 MB/s", C_BLUE)
    add_kpi_card(s6, 8.93, 5.55, 4.05, 1.42, "V4L2 極短手動曝光", "1.0 ms (0.3ms 下限)", "不改韌體，EXPOSURE_AUTO=1 / ABS=10 消除模糊", C_GREEN)

    add_notes(s6,
        "接著來看 DEMO 1 的實機量測數據。在不修改任何相機韌體的前提下，我們透過 V4L2 標準介面啟用相機硬體 MJPEG 壓縮與 1.0 ms 手動短曝光。\n"
        "從圖中可以看到，1600×1304 未壓縮 YUYV 若要跑 60 FPS 需要 238.8 MB/s，遠超 USB 2.0 有效上限，實測僅 2.5 FPS；\n"
        "開啟硬體 MJPEG 後壓縮比達 17.9 倍，實測頻寬降到 13.38 MB/s，幀率直接飆升 23.9 倍達到滿載 60.2 FPS。")

    # =========================================================================
    # SLIDE 7: DEMO 2 — Traditional read() vs DMA-BUF Zero-Copy
    # =========================================================================
    s7 = prs.slides.add_slide(blank)
    add_header(s7, "05 / DEMO 2 RESULTS", "DEMO 2：傳統 read() vs. V4L2 CMA DMA-BUF 零拷貝對比", 7)

    add_rect(s7, 0.35, 1.25, 12.63, 4.10, C_WHITE, border_color=C_BORDER, rounded=True)
    add_picture_fit(s7, os.path.join(CHARTS, "chart2_read_vs_dmabuf.png"), 0.45, 1.32, 12.43, 3.96)

    add_rect(s7, 0.35, 5.48, 8.20, 1.50, RGBColor(0xFE, 0xF2, 0xF2), border_color=C_RED, rounded=True)
    add_text(s7, 0.52, 5.56, 7.90, 0.30, "核心根因解析：為什麼傳統 read() 在所有解析度都精準腰斬至 30.6 FPS？", size=13, bold=True, color=C_RED)
    add_text(s7, 0.52, 5.88, 7.90, 1.05,
             "videobuf2 的 vb2_read() 檔案介面僅配置 1 個緩衝區並同步執行 copy_to_user()；"
             "當 CPU 正在搬移 uncached CMA 記憶體至 User Space 時，驅動 irqqueue 無空閒緩衝區承接下一張 USB SOF 影格，導致隔幀遺失！"
             "反觀 DMA-BUF 以 4 組 CMA 環狀緩衝區＋VIDIOC_EXPBUF 消除 copy_to_user，全程零掉幀鎖定 60.2 FPS。",
             size=11.5, color=C_TEXT)

    add_kpi_card(s7, 8.75, 5.48, 4.23, 1.50, "1600×1304 單幀 CPU 成本節省", "14.5× 降低", "DMA-BUF 0.017 ms vs read() 0.246 ms/frame", C_GREEN)

    add_notes(s7,
        "DEMO 2 在同一個 uvcvideo_zc 裝置節點上，公平對比傳統 read() 與 VIDIOC_EXPBUF DMA-BUF 零拷貝。\n"
        "左圖橫跨 640×480、1280×720 到 1600×1304 三種解析度，DMA-BUF 全部穩鎖 60.2 FPS，而傳統 read() 全部腰斬剩 30.6 FPS。\n"
        "這背後的 Linux Kernel 根因非常明確：vb2_read 單緩衝同步 copy_to_user 造成 irqqueue 空窗、每兩張掉一張；"
        "同時右圖顯示在 1600×1304 下，DMA-BUF 每幀消耗的 CPU 時間只有傳統 read() 的 1/14.5。")

    # =========================================================================
    # SLIDE 8: DEMO 2 — Frame Interval Stability Time-Series
    # =========================================================================
    s8 = prs.slides.add_slide(blank)
    add_header(s8, "05 / DEMO 2 STABILITY", "DEMO 2：300 幀到達間隔時序穩定度（Jitter 分析）", 8)

    add_rect(s8, 0.35, 1.25, 12.63, 4.25, C_WHITE, border_color=C_BORDER, rounded=True)
    add_picture_fit(s8, os.path.join(CHARTS, "chart3_fps_stability_timeseries.png"), 0.45, 1.32, 12.43, 4.10)

    add_kpi_card(s8, 0.35, 5.64, 4.05, 1.35, "DMA-BUF 平均幀間隔", "16.60 ms", "緊貼 60 FPS 理想線（16.67 ms）", C_BLUE)
    add_kpi_card(s8, 4.64, 5.64, 4.05, 1.35, "傳統 read() 平均間隔", "32.61 ms", "週期性漏幀，偶發跳回 20 ms 造成高抖動", C_RED)
    add_kpi_card(s8, 8.93, 5.64, 4.05, 1.35, "標準差（Jitter）改善", "-51.7% ~ -55%", "Std 2.90 ms → 1.40 ms（追蹤控制更平順）", C_GREEN)

    add_notes(s8,
        "除了平均 FPS，即時視覺控制更在意幀間隔的穩定度（Jitter）。\n"
        "這張時序圖記錄了連續數百張 1280×720 影格的到達間隔：藍線 DMA-BUF 穩穩貼在 16.67 ms 理想線上，標準差只有 1.40 ms；\n"
        "紅線傳統 read() 不但落在 32.6 ms，還不時劇烈跳動，抖動是零拷貝的兩倍以上。")

    # =========================================================================
    # SLIDE 9: DEMO 3 — NVJPG + CUDA Zero-Copy Pipeline & Real Debug Breakthroughs
    # =========================================================================
    s9 = prs.slides.add_slide(blank)
    add_header(s9, "06 / DEMO 3 PIPELINE & TUNING", "DEMO 3：NVJPG + CUDA 零拷貝管線與系統級除錯突破", 9)

    # Left: Real Hardware Snapshot
    add_rect(s9, 0.35, 1.28, 6.45, 4.30, C_NAVY_MID, border_color=C_NAVY, rounded=True)
    add_text(s9, 0.50, 1.35, 6.15, 0.30, "實機偵測畫面：1280×720 全域快門 + 1.5ms 短曝光 + AprilTag ID:1 鎖定", size=11.2, bold=True, color=C_CODE_GRN)
    add_picture_fit(s9, os.path.join(RESULTS, "snapshot_zc_1280x720.png"), 0.45, 1.70, 6.25, 3.78)

    add_rect(s9, 0.35, 5.72, 6.45, 1.25, C_WHITE, border_color=C_BORDER, rounded=True)
    add_text(s9, 0.50, 5.80, 6.15, 0.28, "CUDA Zero-Copy Kernel（cuda_preprocess.cu）", size=12, bold=True, color=C_NAVY)
    add_text(s9, 0.50, 6.10, 6.15, 0.80,
             "直接操作 NvEGLImageFromFd 映射之 NV12 亮度平面 (Y-Plane)，於 128 顆 GPU 核心一次融合完成「2×2 降採樣＋短曝光對比增益」，僅耗時 0.43 ms（640p）/ 0.56 ms（720p）。",
             size=11, color=C_TEXT)

    # Right: 3 real engineering breakthroughs
    cards = [
        ("突破 1：Tegra 統一記憶體快取調校（壓破 5 ms 關鍵！）", C_GREEN_DK,
         "• 初期用 cudaHostAllocMapped，實測發現 ARM64 側為 Uncached，AprilTag 隨機讀像素爆出大量 Cache Miss（總延遲 5.41ms、P99 13.65ms）\n"
         "• 改用 CPU-Cached cudaMallocManaged 後，維持 0 次 cudaMemcpy，AprilTag 驟降至 2.36ms，總延遲達 3.80ms / P99 4.65ms！"),
        ("突破 2：解決 -lnvjpeg 與 OpenCV libjpeg ABI 衝突", C_BLUE,
         "• Jetson Multimedia API 的 libnvjpeg 與 OpenCV libjpeg-8b 符號衝突會引發 Segfault\n"
         "• 將 CPU 對照組拆為獨立執行檔 apriltag_cpu_baseline 並改以 PNG 輸出快照，徹底根除衝突"),
        ("突破 3：持久性 EGL 映射 + UVC 首幀 SOI 防護", C_AMBER,
         "• EGLImage 與 cuGraphicsEGLRegisterImage 僅啟動註冊一次，消除每幀註冊開銷\n"
         "• 解碼前驗證 JPEG SOI (0xFFD8)，安全略過 STREAMON 殘缺首幀確保零當機"),
    ]
    for i, (ct, col, cb) in enumerate(cards):
        cy = 1.28 + i * 1.92
        add_rect(s9, 7.00, cy, 5.98, 1.78, C_WHITE, border_color=col, border_pt=1.4, rounded=True)
        add_rect(s9, 7.00, cy, 0.10, 1.78, col)
        add_text(s9, 7.22, cy + 0.10, 5.65, 0.34, ct, size=12.5, bold=True, color=col)
        add_text(s9, 7.22, cy + 0.46, 5.65, 1.25, cb, size=11.2, color=C_TEXT)

    add_notes(s9,
        "左邊是實機用 1 ms 短曝光透過 NVJPG + CUDA 零拷貝管線即時擷取並加上效能 HUD 的畫面。\n"
        "右邊是我們在 Jetson Nano 實機整合時親手解決的三個硬派系統坑，特別推薦大家看突破 1：\n"
        "一開始我們用 cudaHostAllocMapped 做 GPU 與 CPU 共享記憶體，結果總延遲卡在 5.41 ms、P99 高達 13.65 ms；"
        "追查發現它在 ARM64 端是 uncached 記憶體，AprilTag 讀像素全部 Cache Miss！"
        "改成 CPU-cached 的 cudaMallocManaged 之後，一樣零 cudaMemcpy，P99 瞬間從 13.65 ms 壓到 4.65 ms，全數低於 5 ms！")

    # =========================================================================
    # SLIDE 10: DEMO 4 — End-to-End Latency Breakdown
    # =========================================================================
    s10 = prs.slides.add_slide(blank)
    add_header(s10, "07 / DEMO 4 LATENCY", "DEMO 4：端對端 Capture-to-Detection 逐階段延遲拆解", 10)

    add_rect(s10, 0.35, 1.25, 12.63, 4.15, C_WHITE, border_color=C_BORDER, rounded=True)
    add_picture_fit(s10, os.path.join(CHARTS, "chart4_pipeline_latency_breakdown.png"), 0.45, 1.32, 12.43, 4.00)

    add_styled_table(
        s10, 0.35, 5.52, 12.63, 1.48,
        headers=["解析度 / 模式", "實測 FPS", "解碼 (ms)", "前處理 (ms)", "AprilTag (ms)", "總處理延遲", "單幀 CPU 成本"],
        rows=[
            ["640×480 Zero-Copy (CMA+NVJPG+CUDA)", "60.24 FPS", "1.01 ms", "0.43 ms", "2.36 ms", "3.80 ms (<5ms!)", "5.42 ms (-28.7%)"],
            ["1280×720 Zero-Copy vs CPU Baseline", "59.39 vs 30.55", "2.42 vs 7.95 (3.28×)", "0.56 vs 0.95", "5.74 vs 6.27", "8.72 vs 15.17 (-42.5%)", "14.13 vs 22.49 (-37.2%)"],
        ],
        col_widths=[3.45, 1.45, 1.75, 1.35, 1.45, 1.65, 1.53],
        font_size=10.5
    )

    add_notes(s10,
        "這張圖是 DEMO 4 的端對端處理延遲拆解與 CPU 效率比較。\n"
        "可以看到在 640×480 下，零拷貝管線 NVJPG 解碼只要 1.01 ms、CUDA 前處理 0.43 ms、AprilTag 2.36 ms，總計僅 3.80 ms，穩穩低於 5 ms 目標紅線，同時維持 60.2 FPS；\n"
        "在 1280×720 下，NVJPG 硬體解碼比 CPU OpenCV 快 3.28 倍，總延遲從 15.17 ms 降到 8.72 ms（降低 42.5%），吞吐量近乎翻倍，而且單幀 CPU 成本反而節省 37.2%！")

    # =========================================================================
    # SLIDE 11: DEMO 4 — Tail Latency CDF & Boxplot
    # =========================================================================
    s11 = prs.slides.add_slide(blank)
    add_header(s11, "07 / DEMO 4 TAIL LATENCY", "DEMO 4：延遲累積分佈（CDF）與 P95 / P99 尾延遲驗證", 11)

    add_rect(s11, 0.35, 1.25, 12.63, 4.25, C_WHITE, border_color=C_BORDER, rounded=True)
    add_picture_fit(s11, os.path.join(CHARTS, "chart5_latency_distribution.png"), 0.45, 1.32, 12.43, 4.10)

    add_kpi_card(s11, 0.35, 5.64, 4.05, 1.35, "640×480 Mean / P95 / P99", "3.80 / 4.21 / 4.65 ms", "99% 以上影格穩定落在 5.0 ms 目標線以內", C_GREEN)
    add_kpi_card(s11, 4.64, 5.64, 4.05, 1.35, "1280×720 P95 尾延遲", "9.76 ms vs 15.83 ms", "較傳統 CPU 管線大幅縮減 6.07 ms", C_BLUE)
    add_kpi_card(s11, 8.93, 5.64, 4.05, 1.35, "理論算力餘裕（120 FPS 潛力）", "> 200 FPS 容量", "3.80 ms 處理時間足以支撐 120 FPS 感測器", C_AMBER)

    add_notes(s11,
        "對於即時機器人控制來說，平均延遲低還不夠，最怕偶發的尾延遲尖峰。\n"
        "從 CDF 與箱型圖可以清楚看到，640×480 零拷貝管線（綠線）極為陡峭集中，P95 為 4.21 ms、P99 為 4.65 ms，代表 99% 以上的影格都在 5 ms 門檻內完成；\n"
        "而且 3.80 ms 的單幀處理速度，意味著即使換上 120 FPS 感測器（每幀預算 8.33 ms），這套驅動與管線也仍有超過兩倍的效能餘裕。")

    # =========================================================================
    # SLIDE 12: Live Demo Plan & Conclusion
    # =========================================================================
    s12 = prs.slides.add_slide(blank)
    add_header(s12, "08 / LIVE DEMO & CONCLUSION", "現場一鍵 DEMO 流程與結論展望", 12)

    # Left: Live Demo Console box
    add_rect(s12, 0.35, 1.28, 6.25, 5.68, C_NAVY_MID, border_color=C_NAVY, rounded=True)
    add_rect(s12, 0.35, 1.28, 6.25, 0.48, C_GREEN_DK)
    add_text(s12, 0.52, 1.35, 5.90, 0.34, "現場一鍵展示流程：cd ~/Desktop/demo && ./run_all_demos.sh",
             size=12, bold=True, color=C_WHITE, font=FONT_CODE)

    demo_steps = [
        ("按鍵 [1]  DEMO 1：驅動載入與硬體壓縮", "卸載原廠 uvcvideo → insmod uvcvideo_zc.ko\n驗證 /dev/video0、1ms 短曝光與 YUYV vs MJPG 頻寬"),
        ("按鍵 [2]  DEMO 2：read() vs DMA-BUF", "現場對比 60.2 FPS vs 30.6 FPS 與 CPU 負載\n即時印出 dmesg CMA 實體位址與 debugfs zc_stats"),
        ("按鍵 [3]  DEMO 3：HDMI 即時 AprilTag 追蹤", "啟動 NVJPG + CUDA 零拷貝即時視窗（含 ms HUD）\n現場快速晃動 AprilTag 驗證全域快門無模糊定位"),
        ("按鍵 [4]  DEMO 4：延遲實測與圖表展示", "現場跑 < 5ms 基準測試並開啟 5 張 Benchmark 圖表"),
        ("按鍵 [5]  核心遙測：modinfo、zc_stats 與 Patch Diff", "一鍵展示核心統計、CMA 位址與 373 行 Patch 清單"),
    ]
    for i, (dt, db) in enumerate(demo_steps):
        dy = 1.92 + i * 0.98
        add_rect(s12, 0.55, dy, 5.85, 0.86, RGBColor(0x16, 0x20, 0x33), border_color=RGBColor(0x33, 0x41, 0x55), rounded=True)
        add_text(s12, 0.70, dy + 0.06, 5.55, 0.28, dt, size=12, bold=True, color=C_CODE_GRN)
        add_text(s12, 0.70, dy + 0.34, 5.55, 0.48, db, size=10.5, color=C_CODE_TXT)

    # Right: Conclusion + Future Work
    add_rect(s12, 6.85, 1.28, 6.13, 3.05, C_WHITE, border_color=C_GREEN, border_pt=1.5, rounded=True)
    add_text(s12, 7.05, 1.40, 5.75, 0.36, "專題總結與核心貢獻", size=15.5, bold=True, color=C_GREEN_DK)
    add_bullets(s12, 7.05, 1.82, 5.75, 2.40, [
        ("Linux Kernel 層：", "成功實作 uvcvideo_zc.ko，突破原廠 vmalloc 限制，驗證 CMA 連續記憶體與 VIDIOC_EXPBUF 零拷貝。"),
        ("實證量化分析：", "揭露 vb2_read 單緩衝 copy_to_user 掉幀根因，達成 2× FPS、55% 低抖動與 14.5× 單幀 CPU 節省。"),
        ("邊緣視覺管線：", "整合 NVJPG + VIC + CUDA + CPU-Cached Unified Memory，達成 3.80 ms（P99 4.65 ms < 5 ms）極低延遲。"),
    ], size=12, space_after=7)

    add_rect(s12, 6.85, 4.50, 6.13, 2.46, C_WHITE, border_color=C_BLUE, border_pt=1.5, rounded=True)
    add_text(s12, 7.05, 4.62, 5.75, 0.36, "未來擴充方向", size=15.5, bold=True, color=C_BLUE)
    add_bullets(s12, 7.05, 5.04, 5.75, 1.80, [
        ("MIPI CSI-2 全硬體 DMA：", "直連 Tegra VI 引擎，消除 USB 封包化與 UVC Header 剝除延遲。"),
        ("全 GPU AprilTag 偵測：", "將連通元件與四邊形搜尋移植至 CUDA，讓 720p 亦可壓低至 4 ms 內。"),
        ("光學 Glass-to-Glass 實測：", "結合硬體 LED 觸發器與高速攝影機量測端對端光子延遲。"),
    ], size=11.8, space_after=5)

    add_notes(s12,
        "最後一頁整理我們的現場 DEMO 流程與專題結論。\n"
        "為了讓現場展示更流暢，我們已經把所有核心載入、基準測試與即時視覺指令全部封裝成一鍵腳本 run_all_demos.sh，現在就可以馬上為大家進行現場 DEMO 1 到 DEMO 4！\n"
        "以上是我們的報告，歡迎老師與同學提問指教，謝謝大家！")

    os.makedirs(os.path.dirname(OUT_PPTX), exist_ok=True)
    prs.save(OUT_PPTX)
    print(f"[OK] Saved 12-slide presentation to: {OUT_PPTX}")


if __name__ == "__main__":
    build_deck()
