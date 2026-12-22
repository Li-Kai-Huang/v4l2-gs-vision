/*
 * apriltag_pipeline.cpp - High-FPS, Low-Latency Zero-Copy Vision Pipeline
 *
 * Zero-Copy Hardware Path (--mode zc):
 *   ThriftyCam (Global Shutter, MJPG, 1ms manual exposure)
 *     -> uvcvideo_zc.ko (videobuf2-dma-contig / CMA)
 *     -> VIDIOC_EXPBUF (CMA DMA-BUF FD, zero copy_to_user)
 *     -> NVIDIA NVJPG Hardware Decode (NvJPEGDecoder::decodeToFd -> NVMM DMA-BUF)
 *     -> NVIDIA VIC Hardware Transform (NvBufferTransform -> PitchLinear NV12 DMA-BUF)
 *     -> Zero-Copy GPU/CUDA Mapping (NvEGLImageFromFd -> cuGraphicsEGLRegisterImage)
 *     -> CUDA Preprocess / Downsample Kernel (zero-copy Tegra unified memory)
 *     -> AprilTag 36h11 Real-Time Detection (libapriltag, 4 threads)
 *
 * Baseline CPU Path (--mode cpu):
 *   read() syscall (copy_to_user) -> OpenCV CPU imdecode -> CPU enhance -> AprilTag
 */

#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <linux/dma-buf.h>
#include <linux/videodev2.h>
#include <math.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <cuda.h>
#include <cuda_runtime.h>
#include <cudaEGL.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>

#include "NvJpegDecoder.h"
#include "nvbuf_utils.h"

#include <opencv2/core.hpp>
#include <opencv2/highgui.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

extern "C" {
#include "apriltag.h"
#include "tag36h11.h"
}

#include "cuda_preprocess.h"

#define NUM_V4L2_BUFS 4
#define WARMUP_FRAMES 15

static volatile sig_atomic_t g_stop = 0;
static void sig_handler(int) { g_stop = 1; }

static double now_ms() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static int xioctl(int fd, unsigned long req, void *arg) {
    int r;
    do {
        r = ioctl(fd, req, arg);
    } while (r == -1 && errno == EINTR);
    return r;
}

static void set_ctrl(int fd, uint32_t id, int32_t val, const char *name) {
    struct v4l2_control c;
    memset(&c, 0, sizeof(c));
    c.id = id;
    c.value = val;
    if (xioctl(fd, VIDIOC_S_CTRL, &c) < 0) {
        fprintf(stderr, "[warn] set_ctrl(%s=%d) failed: %s\n", name, val, strerror(errno));
    }
}

static int setup_camera(int fd, int w, int h, int fps, int exposure, int gain, uint32_t *sizeimage) {
    struct v4l2_capability cap;
    if (xioctl(fd, VIDIOC_QUERYCAP, &cap) < 0) {
        perror("VIDIOC_QUERYCAP");
        return -1;
    }
    printf("[cam] driver=%s card=%s bus=%s\n", cap.driver, cap.card, cap.bus_info);

    struct v4l2_format fmt;
    memset(&fmt, 0, sizeof(fmt));
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    fmt.fmt.pix.width = w;
    fmt.fmt.pix.height = h;
    fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_MJPEG;
    fmt.fmt.pix.field = V4L2_FIELD_NONE;
    if (xioctl(fd, VIDIOC_S_FMT, &fmt) < 0) {
        perror("VIDIOC_S_FMT");
        return -1;
    }
    *sizeimage = fmt.fmt.pix.sizeimage;
    printf("[cam] format=%ux%u MJPG sizeimage=%u\n",
           fmt.fmt.pix.width, fmt.fmt.pix.height, *sizeimage);

    struct v4l2_streamparm parm;
    memset(&parm, 0, sizeof(parm));
    parm.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    parm.parm.capture.timeperframe.numerator = 1;
    parm.parm.capture.timeperframe.denominator = fps;
    xioctl(fd, VIDIOC_S_PARM, &parm);

    if (exposure > 0) {
        set_ctrl(fd, V4L2_CID_EXPOSURE_AUTO, V4L2_EXPOSURE_MANUAL, "EXPOSURE_AUTO");
        set_ctrl(fd, V4L2_CID_EXPOSURE_ABSOLUTE, exposure, "EXPOSURE_ABSOLUTE");
    }
    if (gain >= 0) {
        set_ctrl(fd, V4L2_CID_GAIN, gain, "GAIN");
    }
    return 0;
}

struct FrameMetrics {
    double interval_ms;
    double decode_ms;
    double preproc_ms;
    double detect_ms;
    double total_proc_ms;
    int tags;
    size_t jpeg_bytes;
};

struct SysStats {
    double cpu_pct = 0.0;
    double gpu_pct = 0.0;
    double cpu_temp = 0.0;
    double gpu_temp = 0.0;
    int ram_used_mb = 0;
    int ram_total_mb = 0;
    unsigned long long prev_idle = 0;
    unsigned long long prev_total = 0;
    double last_poll_ms = 0.0;
};

static double read_sysfs_double(const char *path, double scale) {
    FILE *f = fopen(path, "r");
    if (!f) return 0.0;
    long v = 0;
    int ok = fscanf(f, "%ld", &v);
    fclose(f);
    return (ok == 1) ? ((double)v * scale) : 0.0;
}

static void update_sys_stats(SysStats &st) {
    double t = now_ms();
    if (st.last_poll_ms > 0.0 && (t - st.last_poll_ms) < 250.0) return;
    st.last_poll_ms = t;

    // 1. CPU utilization from /proc/stat
    FILE *f = fopen("/proc/stat", "r");
    if (f) {
        unsigned long long u=0, ni=0, sy=0, id=0, io=0, irq=0, sirq=0, steal=0;
        if (fscanf(f, "cpu %llu %llu %llu %llu %llu %llu %llu %llu",
                   &u, &ni, &sy, &id, &io, &irq, &sirq, &steal) >= 4) {
            unsigned long long idle = id + io;
            unsigned long long total = u + ni + sy + idle + irq + sirq + steal;
            if (st.prev_total > 0 && total > st.prev_total) {
                unsigned long long dt = total - st.prev_total;
                unsigned long long di = idle - st.prev_idle;
                st.cpu_pct = 100.0 * (double)(dt - di) / (double)dt;
            }
            st.prev_idle = idle;
            st.prev_total = total;
        }
        fclose(f);
    }

    // 2. GPU load (0..1000 -> 0..100%) and temperatures
    st.gpu_pct = read_sysfs_double("/sys/devices/gpu.0/load", 0.1);
    st.cpu_temp = read_sysfs_double("/sys/devices/virtual/thermal/thermal_zone1/temp", 0.001);
    st.gpu_temp = read_sysfs_double("/sys/devices/virtual/thermal/thermal_zone2/temp", 0.001);

    // 3. RAM used / total from /proc/meminfo
    FILE *mf = fopen("/proc/meminfo", "r");
    if (mf) {
        char key[64];
        unsigned long val = 0;
        unsigned long mem_tot = 0, mem_avail = 0;
        while (fscanf(mf, "%63s %lu kB\n", key, &val) == 2) {
            if (strcmp(key, "MemTotal:") == 0) mem_tot = val;
            else if (strcmp(key, "MemAvailable:") == 0) mem_avail = val;
            if (mem_tot && mem_avail) break;
        }
        fclose(mf);
        if (mem_tot > 0) {
            st.ram_total_mb = (int)(mem_tot / 1024);
            st.ram_used_mb = (int)((mem_tot - mem_avail) / 1024);
        }
    }
}

static SysStats g_sys_stats;

static double percentile(std::vector<double> v, double p) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    size_t idx = (size_t)(p * (v.size() - 1));
    return v[idx];
}

struct DetBox {
    int id;
    float margin;
    float p[4][2];
    float c[2];
};

struct DisplayShared {
    std::mutex mtx;
    std::condition_variable cv;
    cv::Mat gray_frame;
    std::vector<DetBox> boxes;
    FrameMetrics metrics{};
    double fps = 0.0;
    float scale = 1.0f;
    std::string mode_label;
    bool has_frame = false;
    bool quit = false;
};

static void draw_overlay_boxes(cv::Mat &bgr, const std::vector<DetBox> &boxes, float scale,
                               const char *mode, double fps, const FrameMetrics &m) {
    for (const auto &det : boxes) {
        cv::Point p0((int)(det.p[0][0] * scale), (int)(det.p[0][1] * scale));
        cv::Point p1((int)(det.p[1][0] * scale), (int)(det.p[1][1] * scale));
        cv::Point p2((int)(det.p[2][0] * scale), (int)(det.p[2][1] * scale));
        cv::Point p3((int)(det.p[3][0] * scale), (int)(det.p[3][1] * scale));
        cv::line(bgr, p0, p1, cv::Scalar(0, 255, 0), 3);
        cv::line(bgr, p1, p2, cv::Scalar(0, 255, 0), 3);
        cv::line(bgr, p2, p3, cv::Scalar(0, 255, 0), 3);
        cv::line(bgr, p3, p0, cv::Scalar(0, 255, 0), 3);

        cv::Point c((int)(det.c[0] * scale), (int)(det.c[1] * scale));
        cv::circle(bgr, c, 5, cv::Scalar(0, 0, 255), -1);
        char label[64];
        snprintf(label, sizeof(label), "ID:%d (%.0f)", det.id, det.margin);
        cv::Point lpt(c.x - 52, c.y - 12);
        cv::putText(bgr, label, lpt, cv::FONT_HERSHEY_SIMPLEX, 0.72, cv::Scalar(0, 0, 0), 5);
        cv::putText(bgr, label, lpt, cv::FONT_HERSHEY_SIMPLEX, 0.72, cv::Scalar(0, 255, 255), 2);
    }

    update_sys_stats(g_sys_stats);
    char hud1[160], hud2[160], hud3[160];
    snprintf(hud1, sizeof(hud1), "Mode:%s | FPS:%.1f | Tags:%d | Total:%.2fms",
             mode, fps, m.tags, m.total_proc_ms);
    snprintf(hud2, sizeof(hud2), "Decode:%.2fms | CUDA/Pre:%.2fms | AprilTag:%.2fms",
             m.decode_ms, m.preproc_ms, m.detect_ms);
    snprintf(hud3, sizeof(hud3), "CPU:%.0f%% (%.1fC) | GPU:%.0f%% (%.1fC) | RAM:%d/%dMB",
             g_sys_stats.cpu_pct, g_sys_stats.cpu_temp,
             g_sys_stats.gpu_pct, g_sys_stats.gpu_temp,
             g_sys_stats.ram_used_mb, g_sys_stats.ram_total_mb);
    int box_w = std::min(bgr.cols - 12, 775);
    double fscale = (bgr.cols < 800) ? 0.48 : 0.65;
    double fscale2 = (bgr.cols < 800) ? 0.44 : 0.58;
    int box_h = (bgr.cols < 800) ? 82 : 104;
    cv::rectangle(bgr, cv::Point(6, 6), cv::Point(6 + box_w, 6 + box_h), cv::Scalar(0, 0, 0), -1);
    cv::putText(bgr, hud1, cv::Point(14, (bgr.cols < 800) ? 26 : 34), cv::FONT_HERSHEY_SIMPLEX, fscale, cv::Scalar(0, 255, 0), 2);
    cv::putText(bgr, hud2, cv::Point(14, (bgr.cols < 800) ? 50 : 63), cv::FONT_HERSHEY_SIMPLEX, fscale2, cv::Scalar(255, 220, 0), 1);
    cv::putText(bgr, hud3, cv::Point(14, (bgr.cols < 800) ? 74 : 92), cv::FONT_HERSHEY_SIMPLEX, fscale2, cv::Scalar(120, 230, 255), 1);
}

static std::vector<DetBox> extract_boxes(zarray_t *detections) {
    std::vector<DetBox> out;
    int n = zarray_size(detections);
    out.reserve(n);
    for (int i = 0; i < n; i++) {
        apriltag_detection_t *det = nullptr;
        zarray_get(detections, i, &det);
        DetBox b;
        b.id = det->id;
        b.margin = det->decision_margin;
        for (int k = 0; k < 4; k++) { b.p[k][0] = (float)det->p[k][0]; b.p[k][1] = (float)det->p[k][1]; }
        b.c[0] = (float)det->c[0]; b.c[1] = (float)det->c[1];
        out.push_back(b);
    }
    return out;
}

static void draw_overlay(cv::Mat &bgr, zarray_t *detections, float scale,
                         const char *mode, double fps, const FrameMetrics &m) {
    draw_overlay_boxes(bgr, extract_boxes(detections), scale, mode, fps, m);
}

int main(int argc, char **argv) {
    signal(SIGINT, sig_handler);
    signal(SIGTERM, sig_handler);
    setvbuf(stdout, NULL, _IONBF, 0);
    if (!getenv("DISPLAY")) {
        setenv("DISPLAY", ":0", 0);
    }

    const char *dev = "/dev/video0";
    const char *mode = "zc";
    const char *csv_path = nullptr;
    const char *summary_csv = nullptr;
    const char *save_img = nullptr;
    int width = 1280, height = 720, fps = 60;
    int exposure = 10, gain = 1;
    int target_frames = 300;
    int display = 0;
    int gpu_decimate = 1;
    float contrast_gain = 1.25f;
    float tag_decimate = 1.0f;
    int tag_threads = 4;

    static struct option opts[] = {
        {"dev", required_argument, 0, 'd'},
        {"mode", required_argument, 0, 'm'},
        {"width", required_argument, 0, 'W'},
        {"height", required_argument, 0, 'H'},
        {"fps", required_argument, 0, 'r'},
        {"exposure", required_argument, 0, 'e'},
        {"gain", required_argument, 0, 'g'},
        {"frames", required_argument, 0, 'n'},
        {"display", no_argument, 0, 'D'},
        {"no-gpu-decimate", no_argument, 0, 'N'},
        {"contrast", required_argument, 0, 'C'},
        {"tag-decimate", required_argument, 0, 'q'},
        {"threads", required_argument, 0, 't'},
        {"csv", required_argument, 0, 'c'},
        {"summary", required_argument, 0, 's'},
        {"save-img", required_argument, 0, 'o'},
        {0, 0, 0, 0}
    };

    int opt;
    while ((opt = getopt_long(argc, argv, "d:m:W:H:r:e:g:n:DNC:q:t:c:s:o:", opts, NULL)) != -1) {
        switch (opt) {
            case 'd': dev = optarg; break;
            case 'm': mode = optarg; break;
            case 'W': width = atoi(optarg); break;
            case 'H': height = atoi(optarg); break;
            case 'r': fps = atoi(optarg); break;
            case 'e': exposure = atoi(optarg); break;
            case 'g': gain = atoi(optarg); break;
            case 'n': target_frames = atoi(optarg); break;
            case 'D': display = 1; break;
            case 'N': gpu_decimate = 0; break;
            case 'C': contrast_gain = (float)atof(optarg); break;
            case 'q': tag_decimate = (float)atof(optarg); break;
            case 't': tag_threads = atoi(optarg); break;
            case 'c': csv_path = optarg; break;
            case 's': summary_csv = optarg; break;
            case 'o': save_img = optarg; break;
            default: return 1;
        }
    }

    int fd = open(dev, O_RDWR);
    if (fd < 0) {
        perror("open");
        return 1;
    }

    uint32_t sizeimage = 0;
    if (setup_camera(fd, width, height, fps, exposure, gain, &sizeimage) < 0) {
        close(fd);
        return 1;
    }

    // Initialize AprilTag detector (tag36h11)
    apriltag_family_t *tf = tag36h11_create();
    apriltag_detector_t *td = apriltag_detector_create();
    apriltag_detector_add_family(td, tf);
    td->nthreads = tag_threads;
    td->quad_decimate = (strcmp(mode, "zc") == 0 && gpu_decimate) ? tag_decimate : 2.0f;
    td->quad_sigma = 0.0f;
    td->refine_edges = 0;
    td->decode_sharpening = 0.25;

    FILE *csv = nullptr;
    if (csv_path) {
        csv = fopen(csv_path, "w");
        if (csv) fprintf(csv, "frame,interval_ms,decode_ms,preproc_ms,detect_ms,total_proc_ms,tags,jpeg_bytes\n");
    }

    std::vector<FrameMetrics> metrics;
    if (target_frames > 0) metrics.reserve(target_frames);

    struct rusage ru_start, ru_end;
    double wall_start = 0.0, wall_end = 0.0, prev_t = 0.0;
    bool saved_snapshot = false;

    if (strcmp(mode, "zc") == 0) {
        // 1. V4L2 CMA DMA-BUF setup (VIDIOC_EXPBUF)
        struct v4l2_requestbuffers req;
        memset(&req, 0, sizeof(req));
        req.count = NUM_V4L2_BUFS;
        req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        req.memory = V4L2_MEMORY_MMAP;
        if (xioctl(fd, VIDIOC_REQBUFS, &req) < 0) {
            perror("VIDIOC_REQBUFS");
            return 1;
        }

        int dmabuf_fds[NUM_V4L2_BUFS];
        void *cma_ptrs[NUM_V4L2_BUFS];
        size_t cma_lens[NUM_V4L2_BUFS];
        for (unsigned int i = 0; i < req.count; i++) {
            struct v4l2_buffer b;
            memset(&b, 0, sizeof(b));
            b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            b.memory = V4L2_MEMORY_MMAP;
            b.index = i;
            if (xioctl(fd, VIDIOC_QUERYBUF, &b) < 0) { perror("QUERYBUF"); return 1; }
            cma_lens[i] = b.length;

            struct v4l2_exportbuffer exp;
            memset(&exp, 0, sizeof(exp));
            exp.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            exp.index = i;
            exp.plane = 0;
            exp.flags = O_RDWR | O_CLOEXEC;
            if (xioctl(fd, VIDIOC_EXPBUF, &exp) < 0) { perror("EXPBUF"); return 1; }
            dmabuf_fds[i] = exp.fd;
            cma_ptrs[i] = mmap(NULL, cma_lens[i], PROT_READ, MAP_SHARED, dmabuf_fds[i], 0);
            if (cma_ptrs[i] == MAP_FAILED) { perror("mmap dmabuf"); return 1; }
            if (xioctl(fd, VIDIOC_QBUF, &b) < 0) { perror("QBUF"); return 1; }
        }
        printf("[zc] V4L2 CMA DMA-BUF FDs exported: [%d, %d, %d, %d]\n",
               dmabuf_fds[0], dmabuf_fds[1], dmabuf_fds[2], dmabuf_fds[3]);

        // 2. NVIDIA NVJPG Hardware Decoder + PitchLinear NV12 NVMM DMA-BUF
        NvJPEGDecoder *jpegdec = NvJPEGDecoder::createJPEGDecoder("jpegdec");
        if (!jpegdec) {
            fprintf(stderr, "Failed to create NvJPEGDecoder\n");
            return 1;
        }

        NvBufferCreateParams cparams;
        memset(&cparams, 0, sizeof(cparams));
        cparams.width = width;
        cparams.height = height;
        cparams.layout = NvBufferLayout_Pitch;
        cparams.payloadType = NvBufferPayload_SurfArray;
        cparams.colorFormat = NvBufferColorFormat_NV12;
        cparams.nvbuf_tag = NvBufferTag_CAMERA;

        int nv12_fd = -1;
        if (NvBufferCreateEx(&nv12_fd, &cparams) < 0) {
            fprintf(stderr, "NvBufferCreateEx failed\n");
            return 1;
        }
        NvBufferParams nv12_params;
        NvBufferGetParams(nv12_fd, &nv12_params);
        void *y_cpu_ptr = nullptr;
        if (NvBufferMemMap(nv12_fd, 0, NvBufferMem_Read_Write, &y_cpu_ptr) < 0) {
            fprintf(stderr, "NvBufferMemMap failed\n");
            return 1;
        }

        // 3. Zero-Copy EGLImage -> CUDA Registration (done once!)
        cudaFree(0);
        cudaStream_t cu_stream;
        cudaStreamCreate(&cu_stream);

        EGLImageKHR egl_img = NvEGLImageFromFd(NULL, nv12_fd);
        if (!egl_img) {
            fprintf(stderr, "NvEGLImageFromFd failed\n");
            return 1;
        }
        CUgraphicsResource cu_res = nullptr;
        CUeglFrame egl_frame;
        if (cuGraphicsEGLRegisterImage(&cu_res, egl_img, CU_GRAPHICS_MAP_RESOURCE_FLAGS_NONE) != CUDA_SUCCESS) {
            fprintf(stderr, "cuGraphicsEGLRegisterImage failed\n");
            return 1;
        }
        if (cuGraphicsResourceGetMappedEglFrame(&egl_frame, cu_res, 0, 0) != CUDA_SUCCESS) {
            fprintf(stderr, "cuGraphicsResourceGetMappedEglFrame failed\n");
            return 1;
        }
        printf("[zc] NVMM NV12 DMA-BUF fd=%d mapped zero-copy to CUDA pitch=%u (frameType=%d)\n",
               nv12_fd, egl_frame.pitch, (int)egl_frame.frameType);

        // Zero-copy Tegra Unified Memory (CPU-cached + GPU-accessible) downsampled buffer
        int ds_w = width / 2, ds_h = height / 2;
        uint8_t *ds_host = nullptr;
        uint8_t *ds_dev = nullptr;
        if (gpu_decimate) {
            cudaMallocManaged((void **)&ds_host, ds_w * ds_h, cudaMemAttachGlobal);
            ds_dev = ds_host;
            printf("[zc] GPU fused 2x downsample+enhance active (%dx%d -> %dx%d, cached unified mem)\n",
                   width, height, ds_w, ds_h);
        }

        NvBufferTransformParams tparams;
        memset(&tparams, 0, sizeof(tparams));
        tparams.transform_flag = NVBUFFER_TRANSFORM_FILTER;
        tparams.transform_flip = NvBufferTransform_None;
        tparams.transform_filter = NvBufferTransform_Filter_Nearest;

        enum v4l2_buf_type btype = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (xioctl(fd, VIDIOC_STREAMON, &btype) < 0) { perror("STREAMON"); return 1; }

        // Start dedicated async display thread so X11/GTK imshow NEVER blocks 60 FPS capture!
        DisplayShared disp;
        std::thread disp_thread;
        if (display) {
            disp_thread = std::thread([&disp]() {
                const char *win = "V4L2 Zero-Copy Global Shutter AprilTag";
                cv::namedWindow(win, cv::WINDOW_NORMAL);
                cv::resizeWindow(win, 960, 540);
                while (true) {
                    cv::Mat local_gray;
                    std::vector<DetBox> local_boxes;
                    FrameMetrics local_m;
                    double local_fps = 0.0;
                    float local_scale = 1.0f;
                    std::string local_mode;
                    {
                        std::unique_lock<std::mutex> lk(disp.mtx);
                        disp.cv.wait_for(lk, std::chrono::milliseconds(30), [&]() {
                            return disp.has_frame || disp.quit;
                        });
                        if (disp.quit) break;
                        if (!disp.has_frame) continue;
                        disp.gray_frame.copyTo(local_gray);
                        local_boxes = disp.boxes;
                        local_m = disp.metrics;
                        local_fps = disp.fps;
                        local_scale = disp.scale;
                        local_mode = disp.mode_label;
                        disp.has_frame = false;
                    }
                    cv::Mat bgr;
                    cv::cvtColor(local_gray, bgr, cv::COLOR_GRAY2BGR);
                    draw_overlay_boxes(bgr, local_boxes, local_scale, local_mode.c_str(), local_fps, local_m);
                    cv::imshow(win, bgr);
                    if ((cv::waitKey(1) & 0xFF) == 'q') {
                        g_stop = 1;
                        break;
                    }
                }
                cv::destroyWindow(win);
            });
        }

        double smooth_interval_ms = 16.67;
        int f = 0;
        while (!g_stop && (target_frames <= 0 || f < WARMUP_FRAMES + target_frames)) {
            struct v4l2_buffer buf;
            memset(&buf, 0, sizeof(buf));
            buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            buf.memory = V4L2_MEMORY_MMAP;
            if (xioctl(fd, VIDIOC_DQBUF, &buf) < 0) {
                perror("DQBUF");
                break;
            }
            double t0 = now_ms();

            struct dma_buf_sync sync = {0};
            sync.flags = DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ;
            ioctl(dmabuf_fds[buf.index], DMA_BUF_IOCTL_SYNC, &sync);

            // Guard against truncated/mid-stream startup frames (avoid libnvjpeg exit)
            const uint8_t *jptr = (const uint8_t *)cma_ptrs[buf.index];
            bool valid_jpeg = (buf.bytesused > 128 && jptr[0] == 0xFF && jptr[1] == 0xD8);

            // Stage A: Hardware NVJPG decode -> NVMM DMA-BUF + VIC PitchLinear transform
            int nvjpg_fd = -1;
            uint32_t dec_pixfmt = 0, dec_w = 0, dec_h = 0;
            int dec_ok = -1;
            if (valid_jpeg) {
                dec_ok = jpegdec->decodeToFd(nvjpg_fd,
                                             (unsigned char *)cma_ptrs[buf.index],
                                             buf.bytesused,
                                             dec_pixfmt, dec_w, dec_h);
            }

            sync.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ;
            ioctl(dmabuf_fds[buf.index], DMA_BUF_IOCTL_SYNC, &sync);

            // Requeue CMA buffer immediately so next USB frame overlaps!
            size_t jpeg_bytes = buf.bytesused;
            if (xioctl(fd, VIDIOC_QBUF, &buf) < 0) { perror("QBUF"); break; }

            if (dec_ok < 0 || nvjpg_fd < 0) {
                continue;
            }
            NvBufferTransform(nvjpg_fd, nv12_fd, &tparams);
            double t1 = now_ms();

            // Stage B: Zero-Copy CUDA kernel directly on NV12 EGLImage Y-plane
            uint8_t *y_gpu = (uint8_t *)egl_frame.frame.pPitch[0];
            if (gpu_decimate) {
                cuda_downsample2x_y(y_gpu, width, height, (int)egl_frame.pitch,
                                    ds_dev, ds_w, contrast_gain, 0, cu_stream);
            } else {
                cuda_enhance_y_plane(y_gpu, width, height, (int)egl_frame.pitch,
                                     contrast_gain, 0, cu_stream);
            }
            cudaStreamSynchronize(cu_stream);
            if (!gpu_decimate) {
                NvBufferMemSyncForCpu(nv12_fd, 0, &y_cpu_ptr);
            }
            double t2 = now_ms();

            // Stage C: AprilTag Detection (zero-copy pointer)
            image_u8_t im = {
                gpu_decimate ? ds_w : width,
                gpu_decimate ? ds_h : height,
                gpu_decimate ? ds_w : (int)nv12_params.pitch[0],
                gpu_decimate ? ds_host : (uint8_t *)y_cpu_ptr
            };

            zarray_t *dets = apriltag_detector_detect(td, &im);
            double t3 = now_ms();

            int ntags = zarray_size(dets);
            FrameMetrics fm;
            fm.decode_ms = t1 - t0;
            fm.preproc_ms = t2 - t1;
            fm.detect_ms = t3 - t2;
            fm.total_proc_ms = t3 - t0;
            fm.tags = ntags;
            fm.jpeg_bytes = jpeg_bytes;
            fm.interval_ms = (prev_t > 0.0) ? (t0 - prev_t) : 0.0;

            if (f == WARMUP_FRAMES) {
                wall_start = t0;
                getrusage(RUSAGE_SELF, &ru_start);
            } else if (f > WARMUP_FRAMES) {
                metrics.push_back(fm);
                if (csv) {
                    fprintf(csv, "%zu,%.4f,%.4f,%.4f,%.4f,%.4f,%d,%zu\n",
                            metrics.size() - 1, fm.interval_ms, fm.decode_ms,
                            fm.preproc_ms, fm.detect_ms, fm.total_proc_ms,
                            fm.tags, fm.jpeg_bytes);
                }
            }
            prev_t = t0;

            if (fm.interval_ms > 1.0 && fm.interval_ms < 200.0) {
                smooth_interval_ms = 0.90 * smooth_interval_ms + 0.10 * fm.interval_ms;
            }
            double smooth_fps = (smooth_interval_ms > 0.1) ? (1000.0 / smooth_interval_ms) : 0.0;

            if (save_img && !saved_snapshot && f >= WARMUP_FRAMES + 10) {
                NvBufferMemSyncForCpu(nv12_fd, 0, &y_cpu_ptr);
                cv::Mat gray(height, width, CV_8UC1, y_cpu_ptr, nv12_params.pitch[0]);
                cv::Mat bgr;
                cv::cvtColor(gray, bgr, cv::COLOR_GRAY2BGR);
                draw_overlay(bgr, dets, gpu_decimate ? 2.0f : 1.0f, "ZERO-COPY (NVJPG+CUDA)", smooth_fps, fm);
                cv::imwrite(save_img, bgr);
                printf("[zc] saved annotated snapshot to %s (tags=%d)\n", save_img, ntags);
                saved_snapshot = true;
            }

            if (display) {
                // Non-blocking handoff to async display thread using GPU-enhanced compact buffer
                if (disp.mtx.try_lock()) {
                    if (!disp.has_frame) {
                        if (gpu_decimate) {
                            cv::Mat ds_mat(ds_h, ds_w, CV_8UC1, ds_host);
                            ds_mat.copyTo(disp.gray_frame);
                            disp.scale = 1.0f;
                        } else {
                            NvBufferMemSyncForCpu(nv12_fd, 0, &y_cpu_ptr);
                            cv::Mat gray(height, width, CV_8UC1, y_cpu_ptr, nv12_params.pitch[0]);
                            gray.copyTo(disp.gray_frame);
                            disp.scale = 1.0f;
                        }
                        disp.boxes = extract_boxes(dets);
                        disp.metrics = fm;
                        disp.fps = smooth_fps;
                        disp.mode_label = "ZERO-COPY (NVJPG+CUDA)";
                        disp.has_frame = true;
                        disp.cv.notify_one();
                    }
                    disp.mtx.unlock();
                }
            }

            apriltag_detections_destroy(dets);
            f++;
        }

        wall_end = now_ms();
        getrusage(RUSAGE_SELF, &ru_end);

        if (display && disp_thread.joinable()) {
            {
                std::lock_guard<std::mutex> lk(disp.mtx);
                disp.quit = true;
            }
            disp.cv.notify_one();
            disp_thread.join();
        }

        xioctl(fd, VIDIOC_STREAMOFF, &btype);
        if (ds_host) cudaFree(ds_host);
        cuGraphicsUnregisterResource(cu_res);
        NvDestroyEGLImage(NULL, egl_img);
        NvBufferMemUnMap(nv12_fd, 0, &y_cpu_ptr);
        NvBufferDestroy(nv12_fd);
        cudaStreamDestroy(cu_stream);
        delete jpegdec;
        for (unsigned int i = 0; i < req.count; i++) {
            munmap(cma_ptrs[i], cma_lens[i]);
            close(dmabuf_fds[i]);
        }
    } else if (strcmp(mode, "cpu") == 0) {
        std::vector<uint8_t> rbuf(sizeimage);
        printf("[cpu] baseline: read() + OpenCV CPU imdecode + CPU contrast + AprilTag\n");

        int f = 0;
        while (!g_stop && (target_frames <= 0 || f < WARMUP_FRAMES + target_frames)) {
            ssize_t n = read(fd, rbuf.data(), rbuf.size());
            if (n <= 0) break;
            double t0 = now_ms();

            // Stage A: Software CPU MJPEG decode (skip malformed startup frames)
            if (n < 128 || rbuf[0] != 0xFF || rbuf[1] != 0xD8) continue;
            cv::Mat raw(1, (int)n, CV_8UC1, rbuf.data());
            cv::Mat gray = cv::imdecode(raw, cv::IMREAD_GRAYSCALE);
            if (gray.empty()) continue;
            double t1 = now_ms();

            // Stage B: CPU contrast enhance + 2x downsample
            cv::Mat proc;
            if (gpu_decimate) {
                cv::resize(gray, proc, cv::Size(gray.cols / 2, gray.rows / 2), 0, 0, cv::INTER_AREA);
                proc.convertTo(proc, CV_8UC1, contrast_gain, 0);
            } else {
                gray.convertTo(proc, CV_8UC1, contrast_gain, 0);
            }
            double t2 = now_ms();

            // Stage C: AprilTag detect
            image_u8_t im = {
                .width = proc.cols,
                .height = proc.rows,
                .stride = (int)proc.step,
                .buf = proc.data
            };
            zarray_t *dets = apriltag_detector_detect(td, &im);
            double t3 = now_ms();

            FrameMetrics fm;
            fm.decode_ms = t1 - t0;
            fm.preproc_ms = t2 - t1;
            fm.detect_ms = t3 - t2;
            fm.total_proc_ms = t3 - t0;
            fm.tags = zarray_size(dets);
            fm.jpeg_bytes = (size_t)n;
            fm.interval_ms = (prev_t > 0.0) ? (t0 - prev_t) : 0.0;

            if (f == WARMUP_FRAMES) {
                wall_start = t0;
                getrusage(RUSAGE_SELF, &ru_start);
            } else if (f > WARMUP_FRAMES) {
                metrics.push_back(fm);
                if (csv) {
                    fprintf(csv, "%zu,%.4f,%.4f,%.4f,%.4f,%.4f,%d,%zu\n",
                            metrics.size() - 1, fm.interval_ms, fm.decode_ms,
                            fm.preproc_ms, fm.detect_ms, fm.total_proc_ms,
                            fm.tags, fm.jpeg_bytes);
                }
            }
            prev_t = t0;

            if (display || (save_img && !saved_snapshot && f >= WARMUP_FRAMES + 10)) {
                cv::Mat bgr;
                cv::cvtColor(gray, bgr, cv::COLOR_GRAY2BGR);
                double inst_fps = fm.interval_ms > 0.1 ? (1000.0 / fm.interval_ms) : 0.0;
                draw_overlay(bgr, dets, gpu_decimate ? 2.0f : 1.0f, "CPU BASELINE (read+imdecode)", inst_fps, fm);
                if (save_img && !saved_snapshot && f >= WARMUP_FRAMES + 10) {
                    cv::imwrite(save_img, bgr);
                    saved_snapshot = true;
                }
                if (display) {
                    cv::imshow("CPU Baseline AprilTag", bgr);
                    if ((cv::waitKey(1) & 0xFF) == 'q') g_stop = 1;
                }
            }

            apriltag_detections_destroy(dets);
            f++;
        }

        wall_end = now_ms();
        getrusage(RUSAGE_SELF, &ru_end);
    }

    if (csv) fclose(csv);
    apriltag_detector_destroy(td);
    tag36h11_destroy(tf);
    close(fd);

    if (!metrics.empty()) {
        double wall_s = (wall_end - wall_start) / 1000.0;
        double avg_fps = metrics.size() / wall_s;
        double u0 = ru_start.ru_utime.tv_sec + ru_start.ru_utime.tv_usec / 1e6;
        double u1 = ru_end.ru_utime.tv_sec + ru_end.ru_utime.tv_usec / 1e6;
        double s0 = ru_start.ru_stime.tv_sec + ru_start.ru_stime.tv_usec / 1e6;
        double s1 = ru_end.ru_stime.tv_sec + ru_end.ru_stime.tv_usec / 1e6;
        double cpu_user = 100.0 * (u1 - u0) / wall_s;
        double cpu_sys = 100.0 * (s1 - s0) / wall_s;
        double cpu_tot = cpu_user + cpu_sys;

        std::vector<double> v_dec, v_pre, v_det, v_tot;
        double s_dec = 0, s_pre = 0, s_det = 0, s_tot = 0;
        int total_tags = 0;
        for (const auto &m : metrics) {
            v_dec.push_back(m.decode_ms); s_dec += m.decode_ms;
            v_pre.push_back(m.preproc_ms); s_pre += m.preproc_ms;
            v_det.push_back(m.detect_ms); s_det += m.detect_ms;
            v_tot.push_back(m.total_proc_ms); s_tot += m.total_proc_ms;
            total_tags += m.tags;
        }
        double n = (double)metrics.size();
        printf("\n=== PIPELINE RESULT [%s | %dx%d | exp=%d] ===\n", mode, width, height, exposure);
        printf("Frames            : %zu (wall=%.3fs)\n", metrics.size(), wall_s);
        printf("End-to-End FPS    : %.2f fps\n", avg_fps);
        printf("Decode latency    : mean=%.3f ms (p95=%.3f ms)\n", s_dec / n, percentile(v_dec, 0.95));
        printf("CUDA/Pre latency  : mean=%.3f ms (p95=%.3f ms)\n", s_pre / n, percentile(v_pre, 0.95));
        printf("AprilTag latency  : mean=%.3f ms (p95=%.3f ms)\n", s_det / n, percentile(v_det, 0.95));
        printf("TOTAL Proc lat    : mean=%.3f ms (p95=%.3f ms, p99=%.3f ms)\n",
               s_tot / n, percentile(v_tot, 0.95), percentile(v_tot, 0.99));
        printf("Process CPU       : total=%.2f%% (user=%.2f%%, sys=%.2f%%)\n", cpu_tot, cpu_user, cpu_sys);
        printf("Tags detected     : %d total\n", total_tags);

        if (summary_csv) {
            bool write_hdr = (access(summary_csv, F_OK) != 0);
            FILE *sf = fopen(summary_csv, "a");
            if (sf) {
                if (write_hdr) {
                    fprintf(sf, "mode,width,height,exposure,frames,fps,decode_ms,preproc_ms,detect_ms,total_proc_ms,p95_total_ms,p99_total_ms,cpu_total_pct,cpu_user_pct,cpu_sys_pct,total_tags\n");
                }
                fprintf(sf, "%s,%d,%d,%d,%zu,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.2f,%.2f,%.2f,%d\n",
                        mode, width, height, exposure, metrics.size(), avg_fps,
                        s_dec / n, s_pre / n, s_det / n, s_tot / n,
                        percentile(v_tot, 0.95), percentile(v_tot, 0.99),
                        cpu_tot, cpu_user, cpu_sys, total_tags);
                fclose(sf);
            }
        }
    }
    return 0;
}
