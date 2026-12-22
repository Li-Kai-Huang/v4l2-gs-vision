#ifndef CUDA_PREPROCESS_H
#define CUDA_PREPROCESS_H

#include <cuda.h>
#include <cuda_runtime.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * In-place GPU contrast/gain normalization directly on the zero-copy
 * EGLImage Y-plane (NV12 luminance plane mapped from NVMM DMA-BUF).
 */
void cuda_enhance_y_plane(uint8_t *y_plane, int width, int height, int pitch,
                          float gain, int offset, cudaStream_t stream);

/**
 * Fused GPU 2x2 box-filter downsampling + contrast enhancement directly from
 * zero-copy EGLImage Y-plane into a compact 8-bit grayscale buffer for
 * ultra-low-latency AprilTag quad detection.
 */
void cuda_downsample2x_y(const uint8_t *src_y, int src_w, int src_h, int src_pitch,
                         uint8_t *dst_y, int dst_pitch,
                         float gain, int offset, cudaStream_t stream);

#ifdef __cplusplus
}
#endif

#endif /* CUDA_PREPROCESS_H */
