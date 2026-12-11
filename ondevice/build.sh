#!/bin/bash
# Build the on-device armhf tools for the DMH-W3050NEX (Sunplus Gemini SPHE8368).
# Device ABI: armv7-a, VFPv3 hard-float, glibc 2.30 (static here, so glibc ver is moot).
# Prereq (WSL/Ubuntu):  sudo apt install gcc-arm-linux-gnueabihf
set -e
cd "$(dirname "$0")"
CC=arm-linux-gnueabihf-gcc
ARMFLAGS="-O2 -march=armv7-a -mfpu=vfpv3 -mfloat-abi=hard -static"
command -v "$CC" >/dev/null || { echo "install the cross toolchain: sudo apt install gcc-arm-linux-gnueabihf"; exit 1; }

echo "== fbtest (Phase 0 fb/recon probe) =="
"$CC" $ARMFLAGS -o fbtest fbtest.c

echo "== maptest (Phase 1 raster map) -> maptest-kit/maptest =="
"$CC" $ARMFLAGS -o maptest-kit/maptest maptest.c -lm

echo "== inprobe (touchscreen event probe) -> inprobe-kit/inprobe =="
"$CC" $ARMFLAGS -o inprobe-kit/inprobe inprobe.c

for b in fbtest maptest-kit/maptest inprobe-kit/inprobe; do
  printf "%-22s" "$b"; readelf -h "$b" | awk -F: '/Flags/{print$2}'
done
echo "(expect Flags 0x5000400, Version5 EABI, hard-float -- matches the device .so's)"

# Host tools (native x86), to validate the PMTiles reader + render a map frame
# to PNG without the unit:
if command -v gcc >/dev/null; then
  echo "== host tools (pmt_hosttest, maptest_host) =="
  gcc -O2 -o pmt_hosttest pmt_hosttest.c -lm
  gcc -O2 -DMAPTEST_HOST -o maptest_host maptest.c -lm
  echo "built pmt_hosttest + maptest_host (native)"
fi
