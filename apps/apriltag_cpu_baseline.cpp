/*
 * apriltag_cpu_baseline.cpp - Traditional CPU Vision Pipeline Baseline
 *
 * Baseline path for direct comparison against Zero-Copy HW pipeline:
 *   V4L2 read() (copy_to_user) -> OpenCV CPU imdecode -> CPU resize/enhance -> AprilTag 36h11
 *
 * Built as a standalone executable (without -lnvjpeg) to avoid libjpeg ABI clashes
 * with OpenCV's libopencv_imgcodecs on Jetson L4T.
 */

#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <linux/videodev2.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <vector>

#include <opencv2/core.hpp>
#include <opencv2/highgui.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

extern "C" {
#include "apriltag.h"
#include "tag36h11.h"
}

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

static void set_ctrl(int fd, uint32_t id, int32_t val) {
    struct v4l2_control c;
    memset(&c, 0, sizeof(c));
    c.id = id;
    c.value = val;
    xioctl(fd, VIDIOC_S_CTRL, &c);
}

static double percentile(std::vector<double> v, double p) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    return v[(size_t)(p * (v.size() - 1))];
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

int main(int argc, char **argv) {
    signal(SIGINT, sig_handler);
    signal(SIGTERM, sig_handler);
    setvbuf(stdout, NULL, _IONBF, 0);

    const char *dev = "/dev/video0";
    const char *csv_path = nullptr;
    const char *summary_csv = nullptr;
    const char *save_img = nullptr;
    int width = 1280, height = 720, fps = 60;
    int exposure = 10, gain = 1;
    int target_frames = 150;
    int display = 0;
    float contrast_gain = 1.25f;
    float tag_decimate = 2.0f;
    int tag_threads = 4;

    static struct option opts[] = {
        {"dev", required_argument, 0, 'd'},
        {"width", required_argument, 0, 'W'},
        {"height", required_argument, 0, 'H'},
        {"fps", required_argument, 0, 'r'},
        {"exposure", required_argument, 0, 'e'},
        {"gain", required_argument, 0, 'g'},
        {"frames", required_argument, 0, 'n'},
        {"display", no_argument, 0, 'D'},
        {"contrast", required_argument, 0, 'C'},
        {"tag-decimate", required_argument, 0, 'q'},
        {"threads", required_argument, 0, 't'},
        {"csv", required_argument, 0, 'c'},
        {"summary", required_argument, 0, 's'},
        {"save-img", required_argument, 0, 'o'},
        {0, 0, 0, 0}
    };

    int opt;
    while ((opt = getopt_long(argc, argv, "d:W:H:r:e:g:n:DC:q:t:c:s:o:", opts, NULL)) != -1) {
        switch (opt) {
            case 'd': dev = optarg; break;
            case 'W': width = atoi(optarg); break;
            case 'H': height = atoi(optarg); break;
            case 'r': fps = atoi(optarg); break;
            case 'e': exposure = atoi(optarg); break;
            case 'g': gain = atoi(optarg); break;
            case 'n': target_frames = atoi(optarg); break;
            case 'D': display = 1; break;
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
    if (fd < 0) { perror("open"); return 1; }

    struct v4l2_format fmt;
    memset(&fmt, 0, sizeof(fmt));
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    fmt.fmt.pix.width = width;
    fmt.fmt.pix.height = height;
    fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_MJPEG;
    fmt.fmt.pix.field = V4L2_FIELD_NONE;
    if (xioctl(fd, VIDIOC_S_FMT, &fmt) < 0) { perror("S_FMT"); return 1; }
    uint32_t sizeimage = fmt.fmt.pix.sizeimage;

    struct v4l2_streamparm parm;
    memset(&parm, 0, sizeof(parm));
    parm.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    parm.parm.capture.timeperframe.numerator = 1;
    parm.parm.capture.timeperframe.denominator = fps;
    xioctl(fd, VIDIOC_S_PARM, &parm);

    if (exposure > 0) {
        set_ctrl(fd, V4L2_CID_EXPOSURE_AUTO, V4L2_EXPOSURE_MANUAL);
        set_ctrl(fd, V4L2_CID_EXPOSURE_ABSOLUTE, exposure);
    }
    if (gain >= 0) set_ctrl(fd, V4L2_CID_GAIN, gain);

    apriltag_family_t *tf = tag36h11_create();
    apriltag_detector_t *td = apriltag_detector_create();
    apriltag_detector_add_family(td, tf);
    td->nthreads = tag_threads;
    td->quad_decimate = tag_decimate;
    td->quad_sigma = 0.0f;
    td->refine_edges = 0;
    td->decode_sharpening = 0.25;

    FILE *csv = nullptr;
    if (csv_path) {
        csv = fopen(csv_path, "w");
        if (csv) fprintf(csv, "frame,interval_ms,decode_ms,preproc_ms,detect_ms,total_proc_ms,tags,jpeg_bytes\n");
    }

    std::vector<uint8_t> rbuf(sizeimage);
    std::vector<FrameMetrics> metrics;
    metrics.reserve(target_frames);

    struct rusage ru_start, ru_end;
    double wall_start = 0.0, wall_end = 0.0, prev_t = 0.0;
    bool saved = false;
    int f = 0;

    printf("[cpu] baseline %dx%d MJPG: read() + OpenCV CPU imdecode + CPU 2x resize/enhance + AprilTag\n",
           width, height);

    while (!g_stop && (target_frames <= 0 || f < WARMUP_FRAMES + target_frames)) {
        ssize_t n = read(fd, rbuf.data(), rbuf.size());
        if (n <= 0) break;
        double t0 = now_ms();

        if (n < 128 || rbuf[0] != 0xFF || rbuf[1] != 0xD8) continue;

        // Stage A: CPU Software MJPEG decode
        cv::Mat raw(1, (int)n, CV_8UC1, rbuf.data());
        cv::Mat gray = cv::imdecode(raw, cv::IMREAD_GRAYSCALE);
        if (gray.empty()) continue;
        double t1 = now_ms();

        // Stage B: CPU 2x downsample + contrast enhance (equivalent to CUDA kernel)
        cv::Mat proc;
        cv::resize(gray, proc, cv::Size(gray.cols / 2, gray.rows / 2), 0, 0, cv::INTER_AREA);
        proc.convertTo(proc, CV_8UC1, contrast_gain, 0);
        double t2 = now_ms();

        // Stage C: AprilTag detection
        image_u8_t im = { proc.cols, proc.rows, (int)proc.step, proc.data };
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

        if (save_img && !saved && f >= WARMUP_FRAMES + 10) {
            cv::imwrite(save_img, gray);
            saved = true;
        }
        if (display) {
            cv::imshow("CPU Baseline AprilTag", gray);
            if ((cv::waitKey(1) & 0xFF) == 'q') g_stop = 1;
        }

        apriltag_detections_destroy(dets);
        f++;
    }

    wall_end = now_ms();
    getrusage(RUSAGE_SELF, &ru_end);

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
        double cnt = (double)metrics.size();
        printf("\n=== PIPELINE RESULT [cpu | %dx%d | exp=%d] ===\n", width, height, exposure);
        printf("Frames            : %zu (wall=%.3fs)\n", metrics.size(), wall_s);
        printf("End-to-End FPS    : %.2f fps\n", avg_fps);
        printf("Decode latency    : mean=%.3f ms (p95=%.3f ms)\n", s_dec / cnt, percentile(v_dec, 0.95));
        printf("CPU Pre latency   : mean=%.3f ms (p95=%.3f ms)\n", s_pre / cnt, percentile(v_pre, 0.95));
        printf("AprilTag latency  : mean=%.3f ms (p95=%.3f ms)\n", s_det / cnt, percentile(v_det, 0.95));
        printf("TOTAL Proc lat    : mean=%.3f ms (p95=%.3f ms, p99=%.3f ms)\n",
               s_tot / cnt, percentile(v_tot, 0.95), percentile(v_tot, 0.99));
        printf("Process CPU       : total=%.2f%% (user=%.2f%%, sys=%.2f%%)\n", cpu_tot, cpu_user, cpu_sys);

        if (summary_csv) {
            bool write_hdr = (access(summary_csv, F_OK) != 0);
            FILE *sf = fopen(summary_csv, "a");
            if (sf) {
                if (write_hdr) {
                    fprintf(sf, "mode,width,height,exposure,frames,fps,decode_ms,preproc_ms,detect_ms,total_proc_ms,p95_total_ms,p99_total_ms,cpu_total_pct,cpu_user_pct,cpu_sys_pct,total_tags\n");
                }
                fprintf(sf, "cpu,%d,%d,%d,%zu,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.2f,%.2f,%.2f,%d\n",
                        width, height, exposure, metrics.size(), avg_fps,
                        s_dec / cnt, s_pre / cnt, s_det / cnt, s_tot / cnt,
                        percentile(v_tot, 0.95), percentile(v_tot, 0.99),
                        cpu_tot, cpu_user, cpu_sys, total_tags);
                fclose(sf);
            }
        }
    }
    return 0;
}
