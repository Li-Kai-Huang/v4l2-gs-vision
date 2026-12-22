MMAPI_DIR  := /usr/src/jetson_multimedia_api
CLASS_DIR  := $(MMAPI_DIR)/samples/common/classes
CUDA_PATH  := /usr/local/cuda
APRILTAG   := $(HOME)/v4l2-gs-vision/third_party/apriltag

CC   := gcc
CXX  := g++
NVCC := $(CUDA_PATH)/bin/nvcc

CXXFLAGS := -O3 -std=c++11 -Wall -Wno-unused-parameter \
            -I$(MMAPI_DIR)/include \
            -I$(MMAPI_DIR)/include/libjpeg-8b \
            -I$(CUDA_PATH)/include \
            -I/usr/include/aarch64-linux-gnu \
            -I/usr/include/opencv4 \
            -I$(APRILTAG)

NVCCFLAGS := -O3 -arch=sm_53 -Xcompiler -fPIC

LDFLAGS := -L$(CUDA_PATH)/lib64 \
           -L/usr/lib/aarch64-linux-gnu \
           -L/usr/lib/aarch64-linux-gnu/tegra \
           -Wl,-rpath,/usr/lib/aarch64-linux-gnu/tegra \
           $(APRILTAG)/libapriltag.a \
           -lnvbuf_utils -lnvjpeg -lEGL -lGLESv2 -lX11 -lv4l2 \
           -lcuda -lcudart -lpthread -lm \
           -lopencv_core -lopencv_imgproc -lopencv_imgcodecs -lopencv_highgui

NV_OBJS := NvJpegDecoder.o NvBuffer.o NvElement.o NvElementProfiler.o NvLogging.o NvUtils.o

all: v4l2_bench apriltag_pipeline apriltag_cpu_baseline

v4l2_bench: v4l2_bench.c
	$(CC) -O3 -Wall -Wextra $< -o $@ -lm

cuda_preprocess.o: cuda_preprocess.cu cuda_preprocess.h
	$(NVCC) $(NVCCFLAGS) -c $< -o $@

NvJpegDecoder.o: $(CLASS_DIR)/NvJpegDecoder.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

NvBuffer.o: $(CLASS_DIR)/NvBuffer.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

NvElement.o: $(CLASS_DIR)/NvElement.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

NvElementProfiler.o: $(CLASS_DIR)/NvElementProfiler.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

NvLogging.o: $(CLASS_DIR)/NvLogging.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

NvUtils.o: $(CLASS_DIR)/NvUtils.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

apriltag_pipeline.o: apriltag_pipeline.cpp cuda_preprocess.h
	$(CXX) $(CXXFLAGS) -c $< -o $@

apriltag_pipeline: apriltag_pipeline.o cuda_preprocess.o $(NV_OBJS)
	$(CXX) $^ -o $@ $(LDFLAGS)

apriltag_cpu_baseline: apriltag_cpu_baseline.cpp
	$(CXX) -O3 -std=c++11 -Wall -I/usr/include/opencv4 -I$(APRILTAG) $< -o $@ \
	    $(APRILTAG)/libapriltag.a -lopencv_core -lopencv_imgproc -lopencv_imgcodecs -lopencv_highgui -lpthread -lm

clean:
	rm -f v4l2_bench apriltag_pipeline apriltag_cpu_baseline *.o
