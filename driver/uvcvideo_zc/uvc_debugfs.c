/*
 *      uvc_debugfs.c --  USB Video Class driver - Debugging support
 *
 *      Copyright (C) 2011
 *          Laurent Pinchart (laurent.pinchart@ideasonboard.com)
 *
 *      This program is free software; you can redistribute it and/or modify
 *      it under the terms of the GNU General Public License as published by
 *      the Free Software Foundation; either version 2 of the License, or
 *      (at your option) any later version.
 *
 */

#include <linux/module.h>
#include <linux/debugfs.h>
#include <linux/slab.h>
#include <linux/usb.h>

#include "uvcvideo.h"

/* -----------------------------------------------------------------------------
 * Statistics
 */

#define UVC_DEBUGFS_BUF_SIZE	1024

struct uvc_debugfs_buffer {
	size_t count;
	char data[UVC_DEBUGFS_BUF_SIZE];
};

static int uvc_debugfs_stats_open(struct inode *inode, struct file *file)
{
	struct uvc_streaming *stream = inode->i_private;
	struct uvc_debugfs_buffer *buf;

	buf = kmalloc(sizeof(*buf), GFP_KERNEL);
	if (buf == NULL)
		return -ENOMEM;

	buf->count = uvc_video_stats_dump(stream, buf->data, sizeof(buf->data));

	file->private_data = buf;
	return 0;
}

static ssize_t uvc_debugfs_stats_read(struct file *file, char __user *user_buf,
				      size_t nbytes, loff_t *ppos)
{
	struct uvc_debugfs_buffer *buf = file->private_data;

	return simple_read_from_buffer(user_buf, nbytes, ppos, buf->data,
				       buf->count);
}

static int uvc_debugfs_stats_release(struct inode *inode, struct file *file)
{
	kfree(file->private_data);
	file->private_data = NULL;

	return 0;
}

static const struct file_operations uvc_debugfs_stats_fops = {
	.owner = THIS_MODULE,
	.open = uvc_debugfs_stats_open,
	.llseek = no_llseek,
	.read = uvc_debugfs_stats_read,
	.release = uvc_debugfs_stats_release,
};

static int uvc_debugfs_zc_open(struct inode *inode, struct file *file)
{
	struct uvc_streaming *stream = inode->i_private;
	struct uvc_zc_stats *s = &stream->queue.zc_stats;
	struct uvc_debugfs_buffer *buf;
	u64 avg_us = 0, last_us = 0;

	buf = kmalloc(sizeof(*buf), GFP_KERNEL);
	if (buf == NULL)
		return -ENOMEM;

	if (s->interval_samples > 0)
		avg_us = div64_u64(s->total_interval_ns, s->interval_samples * 1000ULL);
	last_us = div64_u64(s->last_interval_ns, 1000ULL);

	buf->count = scnprintf(buf->data, sizeof(buf->data),
		"driver: uvcvideo_zc (%s)\n"
		"mem_ops: vb2_dma_contig (CMA)\n"
		"dma_dev: %s\n"
		"alloc_buffers: %u x %u bytes\n"
		"last_cma_dma_addr: %pad\n"
		"dmabuf_exports: %lld\n"
		"read_calls: %lld\n"
		"read_bytes: %lld\n"
		"frames_done: %lld\n"
		"frames_dropped: %lld\n"
		"last_frame_bytes: %llu\n"
		"last_interval_us: %llu\n"
		"avg_interval_us: %llu\n",
		DRIVER_VERSION,
		stream->queue.queue.dev ? dev_name(stream->queue.queue.dev) : "null",
		s->alloc_buf_count, s->alloc_buf_size,
		&s->last_dma_addr,
		(long long)atomic64_read(&s->dmabuf_exports),
		(long long)atomic64_read(&s->read_calls),
		(long long)atomic64_read(&s->read_bytes),
		(long long)atomic64_read(&s->frames_done),
		(long long)atomic64_read(&s->frames_dropped),
		(unsigned long long)s->last_frame_bytes,
		(unsigned long long)last_us,
		(unsigned long long)avg_us);

	file->private_data = buf;
	return 0;
}

static const struct file_operations uvc_debugfs_zc_fops = {
	.owner = THIS_MODULE,
	.open = uvc_debugfs_zc_open,
	.llseek = no_llseek,
	.read = uvc_debugfs_stats_read,
	.release = uvc_debugfs_stats_release,
};

/* -----------------------------------------------------------------------------
 * Global and stream initialization/cleanup
 */

static struct dentry *uvc_debugfs_root_dir;

int uvc_debugfs_init_stream(struct uvc_streaming *stream)
{
	struct usb_device *udev = stream->dev->udev;
	struct dentry *dent;
	char dir_name[32];

	if (uvc_debugfs_root_dir == NULL)
		return -ENODEV;

	sprintf(dir_name, "%u-%u", udev->bus->busnum, udev->devnum);

	dent = debugfs_create_dir(dir_name, uvc_debugfs_root_dir);
	if (IS_ERR_OR_NULL(dent)) {
		uvc_printk(KERN_INFO, "Unable to create debugfs %s "
			   "directory.\n", dir_name);
		return -ENODEV;
	}

	stream->debugfs_dir = dent;

	debugfs_create_file("zc_stats", 0444, stream->debugfs_dir,
			    stream, &uvc_debugfs_zc_fops);

	dent = debugfs_create_file("stats", 0444, stream->debugfs_dir,
				   stream, &uvc_debugfs_stats_fops);
	if (IS_ERR_OR_NULL(dent)) {
		uvc_printk(KERN_INFO, "Unable to create debugfs stats file.\n");
		uvc_debugfs_cleanup_stream(stream);
		return -ENODEV;
	}

	return 0;
}

void uvc_debugfs_cleanup_stream(struct uvc_streaming *stream)
{
	if (stream->debugfs_dir == NULL)
		return;

	debugfs_remove_recursive(stream->debugfs_dir);
	stream->debugfs_dir = NULL;
}

int uvc_debugfs_init(void)
{
	struct dentry *dir;

	dir = debugfs_create_dir("uvcvideo_zc", usb_debug_root);
	if (IS_ERR_OR_NULL(dir)) {
		uvc_printk(KERN_INFO, "Unable to create debugfs directory\n");
		return -ENODATA;
	}

	uvc_debugfs_root_dir = dir;
	return 0;
}

void uvc_debugfs_cleanup(void)
{
	if (uvc_debugfs_root_dir != NULL)
		debugfs_remove_recursive(uvc_debugfs_root_dir);
}
