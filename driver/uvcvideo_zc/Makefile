# Out-of-tree Kbuild Makefile for uvcvideo_zc (V4L2 CMA / DMA-BUF Zero-Copy UVC Driver)
KDIR ?= /lib/modules/$(shell uname -r)/build
PWD  := $(shell pwd)

uvcvideo_zc-objs := uvc_driver.o uvc_queue.o uvc_v4l2.o uvc_video.o uvc_ctrl.o \
                    uvc_status.o uvc_isight.o uvc_debugfs.o
ifeq ($(CONFIG_MEDIA_CONTROLLER),y)
uvcvideo_zc-objs += uvc_entity.o
endif

obj-m += uvcvideo_zc.o

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
