#!/usr/bin/env bash
set -e
if lsmod | grep -q "^uvcvideo_zc "; then
    sudo rmmod uvcvideo_zc
fi
sudo modprobe uvcvideo
sleep 1
lsmod | grep uvcvideo
ls -la /dev/video*
