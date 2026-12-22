#!/usr/bin/env python3
"""
v4l2_info_ctl.py - Lightweight V4L2 device capability/format/control inspector & setter
Works with zero external dependencies (uses Linux V4L2 ioctls directly).
"""
import argparse
import fcntl
import os
import struct

VIDIOC_QUERYCAP = 0x80685600
VIDIOC_ENUM_FMT = 0xC0405602
VIDIOC_S_FMT = 0xC0D05605
VIDIOC_S_PARM = 0xC0CC5616
VIDIOC_G_CTRL = 0xC008561B
VIDIOC_S_CTRL = 0xC008561C
VIDIOC_QUERYCTRL = 0xC0445624
VIDIOC_ENUM_FRAMESIZES = 0xC02C564A
VIDIOC_ENUM_FRAMEINTERVALS = 0xC034564B

V4L2_BUF_TYPE_VIDEO_CAPTURE = 1
V4L2_CTRL_FLAG_NEXT_CTRL = 0x80000000
V4L2_CID_GAIN = 0x00980913
V4L2_CID_EXPOSURE_AUTO = 0x009A0901
V4L2_CID_EXPOSURE_ABSOLUTE = 0x009A0902


def show_info(fd):
    nul = b"\x00"
    cap = bytearray(104)
    fcntl.ioctl(fd, VIDIOC_QUERYCAP, cap)
    drv, card, bus, ver, caps, dcaps = struct.unpack("16s32s32sIII", cap[:92])
    print("Driver       :", drv.rstrip(nul).decode())
    print("Card         :", card.rstrip(nul).decode())
    print("Bus info     :", bus.rstrip(nul).decode())
    print("Capabilities : 0x%08x (Device: 0x%08x)" % (caps, dcaps))
    flags = []
    if dcaps & 0x00000001: flags.append("VIDEO_CAPTURE")
    if dcaps & 0x01000000: flags.append("READWRITE")
    if dcaps & 0x04000000: flags.append("STREAMING")
    print("Cap flags    :", ", ".join(flags))

    print("\nSupported Formats:")
    idx = 0
    while True:
        b = bytearray(64)
        struct.pack_into("II", b, 0, idx, V4L2_BUF_TYPE_VIDEO_CAPTURE)
        try:
            fcntl.ioctl(fd, VIDIOC_ENUM_FMT, b)
        except OSError:
            break
        _, desc, pixfmt = struct.unpack_from("I32sI", b, 8)
        fcc = struct.pack("<I", pixfmt).decode("ascii", errors="replace")
        print("  [%d] %s - %s" % (idx, fcc, desc.rstrip(nul).decode()))
        sidx = 0
        while True:
            sb = bytearray(44)
            struct.pack_into("II", sb, 0, sidx, pixfmt)
            try:
                fcntl.ioctl(fd, VIDIOC_ENUM_FRAMESIZES, sb)
            except OSError:
                break
            stype, w, h = struct.unpack_from("III", sb, 8)
            if stype == 1:
                fps_s = []
                fidx = 0
                while True:
                    fb = bytearray(52)
                    struct.pack_into("IIII", fb, 0, fidx, pixfmt, w, h)
                    try:
                        fcntl.ioctl(fd, VIDIOC_ENUM_FRAMEINTERVALS, fb)
                    except OSError:
                        break
                    itype, num, den = struct.unpack_from("III", fb, 16)
                    if itype == 1 and num:
                        fps_s.append("%.1f fps" % (den / num))
                    fidx += 1
                print("      %dx%d: %s" % (w, h, ", ".join(fps_s)))
            sidx += 1
        idx += 1

    print("\nCamera Hardware Controls:")
    cid = V4L2_CTRL_FLAG_NEXT_CTRL
    while True:
        cb = bytearray(68)
        struct.pack_into("I", cb, 0, cid)
        try:
            fcntl.ioctl(fd, VIDIOC_QUERYCTRL, cb)
        except OSError:
            break
        rcid, ctype, name, mn, mx, step, df, fl = struct.unpack_from("II32siiiiI", cb, 0)
        cur = bytearray(8)
        struct.pack_into("Ii", cur, 0, rcid, 0)
        try:
            fcntl.ioctl(fd, VIDIOC_G_CTRL, cur)
            val = struct.unpack_from("Ii", cur, 0)[1]
        except OSError:
            val = -1
        print("  0x%08x %-30s cur=%-6d (min=%d max=%d def=%d)" % (
            rcid, name.rstrip(nul).decode(), val, mn, mx, df))
        cid = rcid | V4L2_CTRL_FLAG_NEXT_CTRL


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-d", "--dev", default="/dev/video0")
    ap.add_argument("--set-mjpg", action="store_true", help="Configure MJPG + short manual exposure")
    ap.add_argument("--width", type=int, default=1280)
    ap.add_argument("--height", type=int, default=720)
    ap.add_argument("--fps", type=int, default=60)
    ap.add_argument("--exposure", type=int, default=10, help="Exposure in 100us units (10 = 1.0ms)")
    ap.add_argument("--gain", type=int, default=1)
    args = ap.parse_args()

    fd = os.open(args.dev, os.O_RDWR)
    if args.set_mjpg:
        pix = struct.unpack("<I", b"MJPG")[0]
        fmt = bytearray(208)
        struct.pack_into("I", fmt, 0, V4L2_BUF_TYPE_VIDEO_CAPTURE)
        struct.pack_into("IIII", fmt, 8, args.width, args.height, pix, 1)
        fcntl.ioctl(fd, VIDIOC_S_FMT, fmt)
        parm = bytearray(204)
        struct.pack_into("I", parm, 0, V4L2_BUF_TYPE_VIDEO_CAPTURE)
        struct.pack_into("II", parm, 12, 1, args.fps)
        fcntl.ioctl(fd, VIDIOC_S_PARM, parm)
        for cid, val in [(V4L2_CID_EXPOSURE_AUTO, 1),
                         (V4L2_CID_EXPOSURE_ABSOLUTE, args.exposure),
                         (V4L2_CID_GAIN, args.gain)]:
            cb = bytearray(8)
            struct.pack_into("Ii", cb, 0, cid, val)
            fcntl.ioctl(fd, VIDIOC_S_CTRL, cb)
        print("[OK] Set %dx%d MJPG @ %dfps, manual exposure=%d (%.1f ms), gain=%d\n" % (
            args.width, args.height, args.fps, args.exposure, args.exposure * 0.1, args.gain))

    show_info(fd)
    os.close(fd)


if __name__ == "__main__":
    main()
