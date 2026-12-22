#include "cuda_preprocess.h"

__global__ void enhance_y_kernel(uint8_t *__restrict__ y_plane,
                                 int width, int height, int pitch,
                                 float gain, int offset) {
    int x = blockIdx.x * blockDim.x + threadIdx.x;
    int y = blockIdx.y * blockDim.y + threadIdx.y;
    if (x >= width || y >= height) return;

    int idx = y * pitch + x;
    float v = (float)y_plane[idx] * gain + (float)offset;
    v = fminf(fmaxf(v, 0.0f), 255.0f);
    y_plane[idx] = (uint8_t)v;
}

__global__ void downsample2x_y_kernel(const uint8_t *__restrict__ src_y,
                                      int src_w, int src_h, int src_pitch,
                                      uint8_t *__restrict__ dst_y, int dst_pitch,
                                      float gain, int offset) {
    int dx = blockIdx.x * blockDim.x + threadIdx.x;
    int dy = blockIdx.y * blockDim.y + threadIdx.y;
    int dst_w = src_w >> 1;
    int dst_h = src_h >> 1;
    if (dx >= dst_w || dy >= dst_h) return;

    int sx = dx << 1;
    int sy = dy << 1;
    const uint8_t *row0 = src_y + sy * src_pitch + sx;
    const uint8_t *row1 = src_y + (sy + 1) * src_pitch + sx;

    int sum = (int)row0[0] + (int)row0[1] + (int)row1[0] + (int)row1[1];
    float v = ((float)sum * 0.25f) * gain + (float)offset;
    v = fminf(fmaxf(v, 0.0f), 255.0f);
    dst_y[dy * dst_pitch + dx] = (uint8_t)v;
}

extern "C" void cuda_enhance_y_plane(uint8_t *y_plane, int width, int height, int pitch,
                                     float gain, int offset, cudaStream_t stream) {
    dim3 block(16, 16);
    dim3 grid((width + block.x - 1) / block.x,
              (height + block.y - 1) / block.y);
    enhance_y_kernel<<<grid, block, 0, stream>>>(y_plane, width, height, pitch, gain, offset);
}

extern "C" void cuda_downsample2x_y(const uint8_t *src_y, int src_w, int src_h, int src_pitch,
                                    uint8_t *dst_y, int dst_pitch,
                                    float gain, int offset, cudaStream_t stream) {
    int dst_w = src_w >> 1;
    int dst_h = src_h >> 1;
    dim3 block(16, 16);
    dim3 grid((dst_w + block.x - 1) / block.x,
              (dst_h + block.y - 1) / block.y);
    downsample2x_y_kernel<<<grid, block, 0, stream>>>(
        src_y, src_w, src_h, src_pitch, dst_y, dst_pitch, gain, offset);
}
