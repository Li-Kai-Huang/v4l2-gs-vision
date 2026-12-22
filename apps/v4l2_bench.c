/*
 * v4l2_bench.c - V4L2 Zero-Copy (VIDIOC_EXPBUF DMA-BUF) vs Traditional read() Benchmark
 *
 * Designed for uvcvideo_zc.ko (videobuf2-dma-contig / CMA) on NVIDIA Jetson Nano
 * with ThriftyCam Global Shutter UVC Camera.
 *
 * Usage:
 *   ./v4l2_bench --dev /dev/video0 --mode dmabuf --width 1280 --height 720 \
 *                --fps 60 --exposure 10 --gain 1 --frames 300 --csv out.csv
 *   ./v4l2_bench --dev /dev/video0 --mode read   --width 1280 --height 720 \
 *                --fps 60 --exposure 10 --gain 1 --frames 300 --csv out.csv
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <linux/dma-buf.h>
#include <linux/videodev2.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/select.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define NUM_BUFFERS 4
#define WARMUP_FRAMES 15

struct cpu_stat {
    unsigned long long user, nice, sys, idle, iowait, irq, softirq, steal;
};

static int read_cpu_stat(struct cpu_stat *st) {
    FILE *f = fopen("/proc/stat", "r");
    if (!f) return -1;
    int n = fscanf(f, "cpu %llu %llu %llu %llu %llu %llu %llu %llu",
                   &st->user, &st->nice, &st->sys, &st->idle,
                   &st->iowait, &st->irq, &st->softirq, &st->steal);
    fclose(f);
    return (n >= 4) ? 0 : -1;
}

static double calc_sys_cpu_pct(const struct cpu_stat *a, const struct cpu_stat *b) {
    unsigned long long idle_a = a->idle + a->iowait;
    unsigned long long idle_b = b->idle + b->iowait;
    unsigned long long non_a = a->user + a->nice + a->sys + a->irq + a->softirq + a->steal;
    unsigned long long non_b = b->user + b->nice + b->sys + b->irq + b->softirq + b->steal;
    unsigned long long tot_d = (idle_b + non_b) - (idle_a + non_a);
    unsigned long long non_d = non_b - non_a;
    if (tot_d == 0) return 0.0;
    return 100.0 * (double)non_d / (double)tot_d;
}

static double now_ms(void) {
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

static int set_ctrl(int fd, uint32_t id, int32_t val, const char *name) {
    struct v4l2_control c;
    memset(&c, 0, sizeof(c));
    c.id = id;
    c.value = val;
    if (xioctl(fd, VIDIOC_S_CTRL, &c) < 0) {
        fprintf(stderr, "[warn] VIDIOC_S_CTRL(%s=0x%x, %d) failed: %s\n",
                name, id, val, strerror(errno));
        return -1;
    }
    return 0;
}

static int configure_camera(int fd, int width, int height, int fps,
                            uint32_t pixfmt, int exposure, int gain,
                            uint32_t *out_sizeimage) {
    struct v4l2_capability cap;
    if (xioctl(fd, VIDIOC_QUERYCAP, &cap) < 0) {
        perror("VIDIOC_QUERYCAP");
        return -1;
    }
    printf("[info] driver=%s card=%s bus=%s caps=0x%08x\n",
           cap.driver, cap.card, cap.bus_info, cap.device_caps);

    struct v4l2_format fmt;
    memset(&fmt, 0, sizeof(fmt));
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    fmt.fmt.pix.width = width;
    fmt.fmt.pix.height = height;
    fmt.fmt.pix.pixelformat = pixfmt;
    fmt.fmt.pix.field = V4L2_FIELD_NONE;
    if (xioctl(fd, VIDIOC_S_FMT, &fmt) < 0) {
        perror("VIDIOC_S_FMT");
        return -1;
    }
    *out_sizeimage = fmt.fmt.pix.sizeimage;
    char fcc[5] = {0};
    memcpy(fcc, &fmt.fmt.pix.pixelformat, 4);
    printf("[info] format=%dx%d %s sizeimage=%u bytes\n",
           fmt.fmt.pix.width, fmt.fmt.pix.height, fcc, *out_sizeimage);

    struct v4l2_streamparm parm;
    memset(&parm, 0, sizeof(parm));
    parm.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    parm.parm.capture.timeperframe.numerator = 1;
    parm.parm.capture.timeperframe.denominator = fps;
    if (xioctl(fd, VIDIOC_S_PARM, &parm) == 0) {
        printf("[info] fps=%u/%u\n",
               parm.parm.capture.timeperframe.denominator,
               parm.parm.capture.timeperframe.numerator);
    }

    if (exposure > 0) {
        set_ctrl(fd, V4L2_CID_EXPOSURE_AUTO, V4L2_EXPOSURE_MANUAL, "EXPOSURE_AUTO");
        set_ctrl(fd, V4L2_CID_EXPOSURE_ABSOLUTE, exposure, "EXPOSURE_ABSOLUTE");
    }
    if (gain >= 0) {
        set_ctrl(fd, V4L2_CID_GAIN, gain, "GAIN");
    }
    return 0;
}

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da > db) - (da < db);
}

/* Lightweight consumer work simulating downstream JPEG header + EOF scan (or memory touch) */
static uint32_t inspect_frame(const uint8_t *buf, size_t len, int touch_all) {
    if (len < 4) return 0;
    uint32_t acc = ((uint32_t)buf[0] << 8) | buf[1];
    if (touch_all) {
        /* Stride 64-byte cacheline scan (represents parser touching payload) */
        for (size_t i = 0; i < len; i += 64) {
            acc ^= buf[i];
        }
    }
    return acc;
}

int main(int argc, char **argv) {
    const char *dev = "/dev/video0";
    const char *mode = "dmabuf";
    const char *fmt_str = "MJPG";
    const char *csv_path = NULL;
    const char *summary_csv = NULL;
    int width = 1280, height = 720, fps = 60;
    int exposure = 10, gain = 1;
    int target_frames = 300;
    int touch_all = 0;

    static struct option long_opts[] = {
        {"dev", required_argument, 0, 'd'},
        {"mode", required_argument, 0, 'm'},
        {"format", required_argument, 0, 'F'},
        {"width", required_argument, 0, 'W'},
        {"height", required_argument, 0, 'H'},
        {"fps", required_argument, 0, 'r'},
        {"exposure", required_argument, 0, 'e'},
        {"gain", required_argument, 0, 'g'},
        {"frames", required_argument, 0, 'n'},
        {"csv", required_argument, 0, 'c'},
        {"summary", required_argument, 0, 's'},
        {"touch", no_argument, 0, 't'},
        {0, 0, 0, 0}
    };

    int opt;
    while ((opt = getopt_long(argc, argv, "d:m:F:W:H:r:e:g:n:c:s:t", long_opts, NULL)) != -1) {
        switch (opt) {
            case 'd': dev = optarg; break;
            case 'm': mode = optarg; break;
            case 'F': fmt_str = optarg; break;
            case 'W': width = atoi(optarg); break;
            case 'H': height = atoi(optarg); break;
            case 'r': fps = atoi(optarg); break;
            case 'e': exposure = atoi(optarg); break;
            case 'g': gain = atoi(optarg); break;
            case 'n': target_frames = atoi(optarg); break;
            case 'c': csv_path = optarg; break;
            case 's': summary_csv = optarg; break;
            case 't': touch_all = 1; break;
            default: return 1;
        }
    }

    uint32_t pixfmt = (strcmp(fmt_str, "YUYV") == 0) ? V4L2_PIX_FMT_YUYV : V4L2_PIX_FMT_MJPEG;

    int fd = open(dev, O_RDWR);
    if (fd < 0) {
        perror("open video device");
        return 1;
    }

    uint32_t sizeimage = 0;
    if (configure_camera(fd, width, height, fps, pixfmt, exposure, gain, &sizeimage) < 0) {
        close(fd);
        return 1;
    }

    double *intervals = calloc(target_frames, sizeof(double));
    double *k2u_lat = calloc(target_frames, sizeof(double));
    size_t *frame_sizes = calloc(target_frames, sizeof(size_t));
    if (!intervals || !k2u_lat || !frame_sizes) {
        fprintf(stderr, "OOM\n");
        return 1;
    }

    FILE *csv = NULL;
    if (csv_path) {
        csv = fopen(csv_path, "w");
        if (csv) fprintf(csv, "frame,interval_ms,bytes,k2u_latency_ms\n");
    }

    struct cpu_stat cs_start, cs_end;
    struct rusage ru_start, ru_end;
    double wall_start = 0.0, wall_end = 0.0;
    double prev_t = 0.0;
    uint64_t total_bytes = 0;
    volatile uint32_t sink = 0;
    int valid_frames = 0;

    if (strcmp(mode, "dmabuf") == 0) {
        struct v4l2_requestbuffers req;
        memset(&req, 0, sizeof(req));
        req.count = NUM_BUFFERS;
        req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        req.memory = V4L2_MEMORY_MMAP;
        if (xioctl(fd, VIDIOC_REQBUFS, &req) < 0) {
            perror("VIDIOC_REQBUFS");
            return 1;
        }

        int dmabuf_fds[NUM_BUFFERS];
        void *ptrs[NUM_BUFFERS];
        size_t lens[NUM_BUFFERS];

        for (unsigned int i = 0; i < req.count; i++) {
            struct v4l2_buffer buf;
            memset(&buf, 0, sizeof(buf));
            buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            buf.memory = V4L2_MEMORY_MMAP;
            buf.index = i;
            if (xioctl(fd, VIDIOC_QUERYBUF, &buf) < 0) {
                perror("VIDIOC_QUERYBUF");
                return 1;
            }
            lens[i] = buf.length;

            struct v4l2_exportbuffer exp;
            memset(&exp, 0, sizeof(exp));
            exp.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            exp.index = i;
            exp.plane = 0;
            exp.flags = O_RDWR | O_CLOEXEC;
            if (xioctl(fd, VIDIOC_EXPBUF, &exp) < 0) {
                perror("VIDIOC_EXPBUF");
                return 1;
            }
            dmabuf_fds[i] = exp.fd;
            ptrs[i] = mmap(NULL, lens[i], PROT_READ, MAP_SHARED, dmabuf_fds[i], 0);
            if (ptrs[i] == MAP_FAILED) {
                perror("mmap dmabuf");
                return 1;
            }
            if (xioctl(fd, VIDIOC_QBUF, &buf) < 0) {
                perror("VIDIOC_QBUF");
                return 1;
            }
        }
        printf("[dmabuf] exported %u CMA DMA-BUF FDs: [%d, %d, %d, %d]\n",
               req.count, dmabuf_fds[0], dmabuf_fds[1], dmabuf_fds[2], dmabuf_fds[3]);

        enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (xioctl(fd, VIDIOC_STREAMON, &type) < 0) {
            perror("VIDIOC_STREAMON");
            return 1;
        }

        for (int f = 0; f < WARMUP_FRAMES + target_frames; f++) {
            struct v4l2_buffer buf;
            memset(&buf, 0, sizeof(buf));
            buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            buf.memory = V4L2_MEMORY_MMAP;
            if (xioctl(fd, VIDIOC_DQBUF, &buf) < 0) {
                perror("VIDIOC_DQBUF");
                break;
            }
            double t = now_ms();

            struct dma_buf_sync sync = {0};
            sync.flags = DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ;
            ioctl(dmabuf_fds[buf.index], DMA_BUF_IOCTL_SYNC, &sync);

            sink ^= inspect_frame((const uint8_t *)ptrs[buf.index], buf.bytesused, touch_all);

            sync.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ;
            ioctl(dmabuf_fds[buf.index], DMA_BUF_IOCTL_SYNC, &sync);

            if (f == WARMUP_FRAMES) {
                wall_start = t;
                prev_t = t;
                read_cpu_stat(&cs_start);
                getrusage(RUSAGE_SELF, &ru_start);
            } else if (f > WARMUP_FRAMES) {
                int idx = f - WARMUP_FRAMES - 1;
                double dt = t - prev_t;
                double buf_ts_ms = (double)buf.timestamp.tv_sec * 1000.0 +
                                   (double)buf.timestamp.tv_usec / 1000.0;
                double lat = t - buf_ts_ms;
                intervals[idx] = dt;
                k2u_lat[idx] = lat;
                frame_sizes[idx] = buf.bytesused;
                total_bytes += buf.bytesused;
                valid_frames++;
                if (csv) fprintf(csv, "%d,%.4f,%u,%.4f\n", idx, dt, buf.bytesused, lat);
                prev_t = t;
            }

            if (xioctl(fd, VIDIOC_QBUF, &buf) < 0) {
                perror("VIDIOC_QBUF");
                break;
            }
        }

        wall_end = now_ms();
        read_cpu_stat(&cs_end);
        getrusage(RUSAGE_SELF, &ru_end);

        xioctl(fd, VIDIOC_STREAMOFF, &type);
        for (unsigned int i = 0; i < req.count; i++) {
            munmap(ptrs[i], lens[i]);
            close(dmabuf_fds[i]);
        }
    } else if (strcmp(mode, "read") == 0) {
        uint8_t *user_buf = malloc(sizeimage);
        if (!user_buf) {
            fprintf(stderr, "malloc failed\n");
            return 1;
        }
        printf("[read] using traditional read() syscall (copy_to_user memcpy, buf=%u bytes)\n", sizeimage);

        for (int f = 0; f < WARMUP_FRAMES + target_frames; f++) {
            ssize_t n = read(fd, user_buf, sizeimage);
            if (n < 0) {
                perror("read()");
                break;
            }
            double t = now_ms();
            sink ^= inspect_frame(user_buf, (size_t)n, touch_all);

            if (f == WARMUP_FRAMES) {
                wall_start = t;
                prev_t = t;
                read_cpu_stat(&cs_start);
                getrusage(RUSAGE_SELF, &ru_start);
            } else if (f > WARMUP_FRAMES) {
                int idx = f - WARMUP_FRAMES - 1;
                double dt = t - prev_t;
                intervals[idx] = dt;
                k2u_lat[idx] = 0.0;
                frame_sizes[idx] = (size_t)n;
                total_bytes += (size_t)n;
                valid_frames++;
                if (csv) fprintf(csv, "%d,%.4f,%zd,0.0\n", idx, dt, n);
                prev_t = t;
            }
        }

        wall_end = now_ms();
        read_cpu_stat(&cs_end);
        getrusage(RUSAGE_SELF, &ru_end);
        free(user_buf);
    } else {
        fprintf(stderr, "Unknown mode: %s (use dmabuf or read)\n", mode);
        return 1;
    }

    if (csv) fclose(csv);
    close(fd);

    double wall_s = (wall_end - wall_start) / 1000.0;
    double measured_fps = (wall_s > 0.0) ? ((double)valid_frames / wall_s) : 0.0;
    double bw_mbs = (wall_s > 0.0) ? ((double)total_bytes / (1024.0 * 1024.0) / wall_s) : 0.0;
    double avg_kb = (valid_frames > 0) ? ((double)total_bytes / valid_frames / 1024.0) : 0.0;

    double u_start = ru_start.ru_utime.tv_sec + ru_start.ru_utime.tv_usec / 1e6;
    double u_end = ru_end.ru_utime.tv_sec + ru_end.ru_utime.tv_usec / 1e6;
    double s_start = ru_start.ru_stime.tv_sec + ru_start.ru_stime.tv_usec / 1e6;
    double s_end = ru_end.ru_stime.tv_sec + ru_end.ru_stime.tv_usec / 1e6;

    double proc_user_pct = 100.0 * (u_end - u_start) / wall_s;
    double proc_sys_pct = 100.0 * (s_end - s_start) / wall_s;
    double proc_tot_pct = proc_user_pct + proc_sys_pct;
    double sys_cpu_pct = calc_sys_cpu_pct(&cs_start, &cs_end);

    double sum_i = 0.0, sum_lat = 0.0;
    for (int i = 0; i < valid_frames; i++) {
        sum_i += intervals[i];
        sum_lat += k2u_lat[i];
    }
    double mean_i = valid_frames ? sum_i / valid_frames : 0.0;
    double mean_lat = valid_frames ? sum_lat / valid_frames : 0.0;
    double var_i = 0.0;
    for (int i = 0; i < valid_frames; i++) {
        double d = intervals[i] - mean_i;
        var_i += d * d;
    }
    double std_i = valid_frames ? sqrt(var_i / valid_frames) : 0.0;

    qsort(intervals, valid_frames, sizeof(double), cmp_double);
    double p95_i = valid_frames ? intervals[(int)(valid_frames * 0.95)] : 0.0;
    double p99_i = valid_frames ? intervals[(int)(valid_frames * 0.99)] : 0.0;

    printf("\n=== BENCHMARK RESULT [%s | %dx%d %s | exp=%d] ===\n",
           mode, width, height, fmt_str, exposure);
    printf("Frames measured   : %d (wall=%.3fs)\n", valid_frames, wall_s);
    printf("Measured FPS      : %.2f fps\n", measured_fps);
    printf("Frame interval    : mean=%.3f ms, std=%.3f ms, p95=%.3f ms, p99=%.3f ms\n",
           mean_i, std_i, p95_i, p99_i);
    printf("Avg frame size    : %.1f KB (Bandwidth: %.2f MB/s)\n", avg_kb, bw_mbs);
    printf("Process CPU       : total=%.2f%% (user=%.2f%%, sys=%.2f%%)\n",
           proc_tot_pct, proc_user_pct, proc_sys_pct);
    printf("System CPU (all)  : %.2f%%\n", sys_cpu_pct);
    if (strcmp(mode, "dmabuf") == 0) {
        printf("SOE-to-DQBUF lat  : %.3f ms\n", mean_lat);
    }
    (void)sink;

    if (summary_csv) {
        int write_hdr = (access(summary_csv, F_OK) != 0);
        FILE *sf = fopen(summary_csv, "a");
        if (sf) {
            if (write_hdr) {
                fprintf(sf, "mode,format,width,height,exposure,frames,fps,mean_interval_ms,std_interval_ms,p95_interval_ms,p99_interval_ms,avg_kb,bw_mbs,proc_cpu_pct,proc_user_pct,proc_sys_pct,sys_cpu_pct,k2u_lat_ms\n");
            }
            fprintf(sf, "%s,%s,%d,%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n",
                    mode, fmt_str, width, height, exposure, valid_frames, measured_fps,
                    mean_i, std_i, p95_i, p99_i, avg_kb, bw_mbs,
                    proc_tot_pct, proc_user_pct, proc_sys_pct, sys_cpu_pct, mean_lat);
            fclose(sf);
        }
    }

    free(intervals);
    free(k2u_lat);
    free(frame_sizes);
    return 0;
}
