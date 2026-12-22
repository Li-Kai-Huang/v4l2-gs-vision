#!/usr/bin/env python3
"""
plot_benchmarks.py - Generate publication-quality benchmark charts for the
V4L2 Zero-Copy Global Shutter Vision Driver System final project.
"""

import csv
import os
import sys
import numpy as np
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

plt.rcParams.update({
    "figure.dpi": 150,
    "savefig.dpi": 200,
    "font.size": 11,
    "axes.titlesize": 13,
    "axes.titleweight": "bold",
    "axes.labelsize": 11,
    "axes.grid": True,
    "grid.alpha": 0.3,
    "legend.framealpha": 0.9,
})


def load_csv_dicts(path):
    if not os.path.exists(path):
        return []
    with open(path, "r", newline="") as f:
        return list(csv.DictReader(f))


def plot_demo1_bandwidth(v4l2_rows, out_dir):
    """DEMO 1: YUYV uncompressed vs Hardware MJPEG bandwidth & FPS."""
    yuyv = [r for r in v4l2_rows if r["format"] == "YUYV"]
    mjpg_1600 = [r for r in v4l2_rows if r["format"] == "MJPG" and r["mode"] == "dmabuf" and r["width"] == "1600"]
    mjpg_1280 = [r for r in v4l2_rows if r["format"] == "MJPG" and r["mode"] == "dmabuf" and r["width"] == "1280"]

    if not (yuyv and mjpg_1600 and mjpg_1280):
        print("[skip] chart1: missing YUYV/MJPG rows")
        return

    y = yuyv[0]
    m16 = mjpg_1600[0]
    m12 = mjpg_1280[0]

    # Theoretical raw 60fps bandwidth vs actual USB bandwidth
    raw_1600_60fps = (1600 * 1304 * 2 * 60) / (1024 * 1024)  # ~238.8 MB/s
    raw_1280_60fps = (1280 * 720 * 2 * 60) / (1024 * 1024)   # ~105.5 MB/s

    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(12, 4.8))

    labels = ["YUYV 1600x1304\n(Uncompressed)", "MJPG 1600x1304\n(HW Compressed)", "MJPG 1280x720\n(HW Compressed)"]
    fps_vals = [float(y["fps"]), float(m16["fps"]), float(m12["fps"])]
    colors = ["#d9534f", "#2b7bba", "#2ca02c"]
    bars1 = ax1.bar(labels, fps_vals, color=colors, width=0.55, edgecolor="black", linewidth=0.8)
    ax1.set_ylabel("Measured Frame Rate (FPS)")
    ax1.set_title("USB 2.0 Throughput Bottleneck vs HW MJPEG")
    ax1.set_ylim(0, max(fps_vals) * 1.22)
    for b, v in zip(bars1, fps_vals):
        ax1.text(b.get_x() + b.get_width() / 2, v + 1.5, f"{v:.1f} FPS", ha="center", va="bottom", fontweight="bold")

    bw_labels = ["Raw 1600x1304\n@60fps (Theory)", "Raw 1280x720\n@60fps (Theory)",
                 "MJPG 1600x1304\n@60fps (Actual)", "MJPG 1280x720\n@60fps (Actual)"]
    bw_vals = [raw_1600_60fps, raw_1280_60fps, float(m16["bw_mbs"]), float(m12["bw_mbs"])]
    bw_colors = ["#e07b7b", "#f0ad4e", "#2b7bba", "#2ca02c"]
    bars2 = ax2.bar(bw_labels, bw_vals, color=bw_colors, width=0.55, edgecolor="black", linewidth=0.8)
    ax2.axhline(40.0, color="red", linestyle="--", linewidth=1.4, label="USB 2.0 Effective Limit (~40 MB/s)")
    ax2.set_ylabel("Bandwidth (MB/s)")
    ax2.set_title("Bandwidth Reduction via Camera HW MJPEG")
    ax2.set_ylim(0, raw_1600_60fps * 1.18)
    ax2.legend(loc="upper right")
    for b, v in zip(bars2, bw_vals):
        ax2.text(b.get_x() + b.get_width() / 2, v + 4.0, f"{v:.1f} MB/s", ha="center", va="bottom", fontsize=9.5, fontweight="bold")

    fig.suptitle("DEMO 1: Hardware MJPEG Compression Overcoming USB Bandwidth Limit", fontsize=14, fontweight="bold", y=1.02)
    plt.tight_layout()
    out = os.path.join(out_dir, "chart1_bandwidth_compression.png")
    plt.savefig(out, bbox_inches="tight")
    plt.close(fig)
    print("[ok]", out)


def plot_demo2_read_vs_dmabuf(v4l2_rows, out_dir):
    """DEMO 2: Traditional read() vs VIDIOC_EXPBUF CMA DMA-BUF across resolutions."""
    res_order = [("640", "480"), ("1280", "720"), ("1600", "1304")]
    labels, fps_r, fps_d, cpu_r, cpu_d, cpf_r, cpf_d = [], [], [], [], [], [], []

    for w, h in res_order:
        rr = [r for r in v4l2_rows if r["format"] == "MJPG" and r["mode"] == "read" and r["width"] == w and r["height"] == h]
        dd = [r for r in v4l2_rows if r["format"] == "MJPG" and r["mode"] == "dmabuf" and r["width"] == w and r["height"] == h]
        if rr and dd:
            r0, d0 = rr[0], dd[0]
            labels.append(f"{w}x{h}")
            fr, fd = float(r0["fps"]), float(d0["fps"])
            cr, cd = float(r0["proc_cpu_pct"]), float(d0["proc_cpu_pct"])
            fps_r.append(fr)
            fps_d.append(fd)
            cpu_r.append(cr)
            cpu_d.append(cd)
            # CPU ms spent per 100 frames (normalized for FPS difference!)
            cpf_r.append((cr / 100.0) * 1000.0 / fr if fr > 0 else 0)
            cpf_d.append((cd / 100.0) * 1000.0 / fd if fd > 0 else 0)

    if not labels:
        print("[skip] chart2: no paired read/dmabuf rows")
        return

    x = np.arange(len(labels))
    w = 0.35

    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(12.5, 4.8))

    b1 = ax1.bar(x - w / 2, fps_r, w, label="Traditional read() (copy_to_user)", color="#d9534f", edgecolor="black", linewidth=0.8)
    b2 = ax1.bar(x + w / 2, fps_d, w, label="DMA-BUF Zero-Copy (VIDIOC_EXPBUF)", color="#2b7bba", edgecolor="black", linewidth=0.8)
    ax1.axhline(60.0, color="green", linestyle="--", linewidth=1.2, label="Camera Hardware Target (60 FPS)")
    ax1.set_xticks(x)
    ax1.set_xticklabels(labels)
    ax1.set_ylabel("Measured Frame Rate (FPS)")
    ax1.set_title("Achieved FPS Across Resolutions")
    ax1.set_ylim(0, 75)
    ax1.legend(loc="lower right", fontsize=9)
    for bars in (b1, b2):
        for b in bars:
            v = b.get_height()
            ax1.text(b.get_x() + b.get_width() / 2, v + 1.2, f"{v:.1f}", ha="center", va="bottom", fontsize=9.5, fontweight="bold")

    b3 = ax2.bar(x - w / 2, cpf_r, w, label="Traditional read() (copy_to_user)", color="#d9534f", edgecolor="black", linewidth=0.8)
    b4 = ax2.bar(x + w / 2, cpf_d, w, label="DMA-BUF Zero-Copy (VIDIOC_EXPBUF)", color="#2b7bba", edgecolor="black", linewidth=0.8)
    ax2.set_xticks(x)
    ax2.set_xticklabels(labels)
    ax2.set_ylabel("Kernel/Process CPU Time per Frame (ms/frame)")
    ax2.set_title("Normalized CPU Overhead per Captured Frame")
    ax2.set_ylim(0, max(cpf_r + cpf_d) * 1.28 + 0.05)
    ax2.legend(loc="upper left", fontsize=9)
    for bars in (b3, b4):
        for b in bars:
            v = b.get_height()
            ax2.text(b.get_x() + b.get_width() / 2, v + 0.005, f"{v:.3f} ms", ha="center", va="bottom", fontsize=9, fontweight="bold")

    fig.suptitle("DEMO 2: Traditional read() vs V4L2 CMA DMA-BUF Zero-Copy (uvcvideo_zc.ko)", fontsize=14, fontweight="bold", y=1.02)
    plt.tight_layout()
    out = os.path.join(out_dir, "chart2_read_vs_dmabuf.png")
    plt.savefig(out, bbox_inches="tight")
    plt.close(fig)
    print("[ok]", out)


def plot_demo2_stability(results_dir, out_dir):
    """DEMO 2: Frame interval stability time-series (1280x720 MJPG)."""
    dmabuf_csv = os.path.join(results_dir, "frames_dmabuf_1280x720.csv")
    read_csv = os.path.join(results_dir, "frames_read_1280x720.csv")
    d_rows = load_csv_dicts(dmabuf_csv)
    r_rows = load_csv_dicts(read_csv)
    if not (d_rows and r_rows):
        print("[skip] chart3: missing per-frame CSVs")
        return

    df_i = [float(r["interval_ms"]) for r in d_rows]
    rf_i = [float(r["interval_ms"]) for r in r_rows]

    fig, ax = plt.subplots(figsize=(11.5, 4.5))
    ax.plot(range(len(rf_i)), rf_i, color="#d9534f", alpha=0.85, linewidth=1.2, label=f"Traditional read() — mean={np.mean(rf_i):.2f}ms, std={np.std(rf_i):.2f}ms")
    ax.plot(range(len(df_i)), df_i, color="#2b7bba", alpha=0.9, linewidth=1.3, label=f"DMA-BUF Zero-Copy — mean={np.mean(df_i):.2f}ms, std={np.std(df_i):.2f}ms")
    ax.axhline(16.67, color="green", linestyle="--", linewidth=1.2, label="60 FPS Ideal Interval (16.67 ms)")
    ax.set_xlabel("Frame Index")
    ax.set_ylabel("Inter-Frame Interval (ms)")
    ax.set_title("DEMO 2: Frame Arrival Interval Stability (1280x720 MJPG, 300 Frames)")
    ax.set_ylim(0, max(max(rf_i), 45) * 1.1)
    ax.legend(loc="upper right")
    plt.tight_layout()
    out = os.path.join(out_dir, "chart3_fps_stability_timeseries.png")
    plt.savefig(out, bbox_inches="tight")
    plt.close(fig)
    print("[ok]", out)


def plot_demo4_pipeline_latency(pipe_rows, results_dir, out_dir):
    """DEMO 3 & 4: End-to-End Capture-to-Detection Latency Breakdown & CDF."""
    if not pipe_rows:
        print("[skip] chart4/5: no pipeline_summary.csv")
        return

    # Group by resolution and compare cpu vs zc
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(13, 5.0))

    labels = []
    dec_v, pre_v, det_v, fps_v, cpu_v = [], [], [], [], []
    for r in pipe_rows:
        tag = "Zero-Copy\n(NVJPG+CUDA)" if r["mode"] == "zc" else "CPU Baseline\n(read+OpenCV)"
        labels.append(f"{tag}\n{r['width']}x{r['height']}")
        dec_v.append(float(r["decode_ms"]))
        pre_v.append(float(r["preproc_ms"]))
        det_v.append(float(r["detect_ms"]))
        fps_v.append(float(r["fps"]))
        cpu_v.append(float(r["cpu_total_pct"]))

    x = np.arange(len(labels))
    w = 0.52
    ax1.bar(x, dec_v, w, label="MJPEG Decode (NVJPG+VIC vs CPU)", color="#2b7bba", edgecolor="black", linewidth=0.7)
    ax1.bar(x, pre_v, w, bottom=dec_v, label="Preprocess (CUDA Zero-Copy vs CPU)", color="#f0ad4e", edgecolor="black", linewidth=0.7)
    bot2 = [a + b for a, b in zip(dec_v, pre_v)]
    ax1.bar(x, det_v, w, bottom=bot2, label="AprilTag 36h11 Detection", color="#5cb85c", edgecolor="black", linewidth=0.7)
    ax1.axhline(5.0, color="red", linestyle="--", linewidth=1.4, label="Low-Latency Target (5.0 ms)")
    totals = [a + b + c for a, b, c in zip(dec_v, pre_v, det_v)]
    for xi, tot in zip(x, totals):
        ax1.text(xi, tot + 0.4, f"{tot:.2f} ms", ha="center", va="bottom", fontweight="bold", fontsize=9.5)
    ax1.set_xticks(x)
    ax1.set_xticklabels(labels, fontsize=9.5)
    ax1.set_ylabel("Capture-to-Detection Latency (ms)")
    ax1.set_title("Per-Stage Processing Latency Breakdown")
    ax1.set_ylim(0, max(totals) * 1.25)
    ax1.legend(loc="upper left", fontsize=8.5)

    # Right panel: End-to-End FPS vs Normalized CPU Cost per Frame (ms/frame)
    cpu_ms_per_frame = [(c / 100.0) * 1000.0 / f if f > 0 else 0.0 for c, f in zip(cpu_v, fps_v)]
    w2 = 0.35
    b_fps = ax2.bar(x - w2 / 2, fps_v, w2, label="End-to-End FPS (Higher is Better)", color="#2ca02c", edgecolor="black", linewidth=0.7)
    ax2.set_xticks(x)
    ax2.set_xticklabels(labels, fontsize=9.5)
    ax2.set_ylabel("End-to-End Throughput (FPS)", color="#2ca02c")
    ax2.set_ylim(0, max(fps_v) * 1.30)
    for b in b_fps:
        v = b.get_height()
        ax2.text(b.get_x() + b.get_width() / 2, v + 1.2, f"{v:.1f}", ha="center", va="bottom", fontsize=9, fontweight="bold", color="#1b6e1b")

    ax2b = ax2.twinx()
    b_cpu = ax2b.bar(x + w2 / 2, cpu_ms_per_frame, w2, label="CPU Time per Frame (Lower is Better)", color="#d9534f", alpha=0.85, edgecolor="black", linewidth=0.7)
    ax2b.set_ylabel("Normalized CPU Cost (ms / frame)", color="#d9534f")
    ax2b.set_ylim(0, max(cpu_ms_per_frame) * 1.32)
    ax2b.grid(False)
    for b in b_cpu:
        v = b.get_height()
        ax2b.text(b.get_x() + b.get_width() / 2, v + 0.4, f"{v:.1f}ms", ha="center", va="bottom", fontsize=9, fontweight="bold", color="#a12a27")

    h1, l1 = ax2.get_legend_handles_labels()
    h2, l2 = ax2b.get_legend_handles_labels()
    ax2.legend(h1 + h2, l1 + l2, loc="upper left", fontsize=8.3)
    ax2.set_title("End-to-End FPS & Normalized CPU Efficiency")

    fig.suptitle("DEMO 3 & 4: Zero-Copy (CMA+NVJPG+CUDA) vs Traditional CPU Vision Pipeline", fontsize=14, fontweight="bold", y=1.02)
    plt.tight_layout()
    out = os.path.join(out_dir, "chart4_pipeline_latency_breakdown.png")
    plt.savefig(out, bbox_inches="tight")
    plt.close(fig)
    print("[ok]", out)

    # Chart 5: CDF & Boxplot for BOTH 640x480 (<5ms P99!) and 1280x720
    zc640 = load_csv_dicts(os.path.join(results_dir, "pipe_zc_640x480.csv"))
    cpu640 = load_csv_dicts(os.path.join(results_dir, "pipe_cpu_640x480.csv"))
    zc720 = load_csv_dicts(os.path.join(results_dir, "pipe_zc_1280x720.csv"))
    cpu720 = load_csv_dicts(os.path.join(results_dir, "pipe_cpu_1280x720.csv"))
    if zc640 and cpu640 and zc720 and cpu720:
        z6 = np.array([float(r["total_proc_ms"]) for r in zc640])
        c6 = np.array([float(r["total_proc_ms"]) for r in cpu640])
        z7 = np.array([float(r["total_proc_ms"]) for r in zc720])
        c7 = np.array([float(r["total_proc_ms"]) for r in cpu720])

        fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(13.2, 4.8))
        series = [
            (z6, "ZC 640x480 (mean=%.2fms, P99=%.2fms)" % (np.mean(z6), np.percentile(z6, 99)), "#2ca02c", "-"),
            (c6, "CPU 640x480 (mean=%.2fms, P99=%.2fms)" % (np.mean(c6), np.percentile(c6, 99)), "#f0ad4e", "--"),
            (z7, "ZC 1280x720 (mean=%.2fms, P99=%.2fms)" % (np.mean(z7), np.percentile(z7, 99)), "#2b7bba", "-"),
            (c7, "CPU 1280x720 (mean=%.2fms, P99=%.2fms)" % (np.mean(c7), np.percentile(c7, 99)), "#d9534f", "--"),
        ]
        for arr, name, col, ls in series:
            s = np.sort(arr)
            y = np.arange(1, len(s) + 1) / len(s) * 100.0
            ax1.plot(s, y, linewidth=2.0, color=col, linestyle=ls, label=name)
        ax1.axvline(5.0, color="red", linestyle=":", linewidth=1.6, label="5.0 ms Target")
        ax1.set_xlabel("Capture-to-Detection Processing Latency (ms)")
        ax1.set_ylabel("Cumulative Probability (%)")
        ax1.set_title("End-to-End Latency CDF")
        ax1.legend(loc="lower right", fontsize=8.3)

        bp = ax2.boxplot(
            [z6, c6, z7, c7],
            tick_labels=["ZC\n640x480", "CPU\n640x480", "ZC\n1280x720", "CPU\n1280x720"],
            patch_artist=True,
            showfliers=False,
        )
        for box, col in zip(bp["boxes"], ["#8cd98c", "#f7d199", "#8ec3eb", "#f29d9a"]):
            box.set_facecolor(col)
        ax2.axhline(5.0, color="red", linestyle=":", linewidth=1.6, label="5.0 ms Target")
        ax2.set_ylabel("Processing Latency (ms)")
        ax2.set_title("Latency Distribution & Jitter Comparison")
        ax2.legend(loc="upper left", fontsize=9)

        fig.suptitle("DEMO 4: Capture-to-Detection Latency Distribution & Tail Latency (P95/P99)", fontsize=14, fontweight="bold", y=1.02)
        plt.tight_layout()
        out5 = os.path.join(out_dir, "chart5_latency_distribution.png")
        plt.savefig(out5, bbox_inches="tight")
        plt.close(fig)
        print("[ok]", out5)


def main():
    results_dir = sys.argv[1] if len(sys.argv) > 1 else "results"
    out_dir = sys.argv[2] if len(sys.argv) > 2 else os.path.join(results_dir, "charts")
    os.makedirs(out_dir, exist_ok=True)

    v4l2_rows = load_csv_dicts(os.path.join(results_dir, "v4l2_bench_summary.csv"))
    pipe_rows = load_csv_dicts(os.path.join(results_dir, "pipeline_summary.csv"))

    plot_demo1_bandwidth(v4l2_rows, out_dir)
    plot_demo2_read_vs_dmabuf(v4l2_rows, out_dir)
    plot_demo2_stability(results_dir, out_dir)
    plot_demo4_pipeline_latency(pipe_rows, results_dir, out_dir)


if __name__ == "__main__":
    main()
