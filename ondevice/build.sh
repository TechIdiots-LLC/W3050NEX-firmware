#!/bin/bash
# Build the on-device armhf tools for the DMH-W3050NEX (Sunplus Gemini SPHE8368).
# Device ABI: armv7-a, VFPv3 hard-float, glibc 2.30 (static here so glibc ver is moot).
# Prereq (WSL/Ubuntu):  sudo apt install gcc-arm-linux-gnueabihf
set -e
cd "$(dirname "$0")"
CC=arm-linux-gnueabihf-gcc
command -v "$CC" >/dev/null || { echo "install the cross toolchain: sudo apt install gcc-arm-linux-gnueabihf"; exit 1; }
"$CC" -O2 -march=armv7-a -mfpu=vfpv3 -mfloat-abi=hard -static -o fbtest fbtest.c
echo "built fbtest:"
readelf -h fbtest | grep -iE 'Machine|Flags'
echo "(expect: Machine ARM, Flags 0x5000400 Version5 EABI hard-float)"
