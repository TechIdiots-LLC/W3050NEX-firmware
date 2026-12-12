#!/bin/bash
# Build libmap.so -- the "Map" source plugin that replaces the inert libdab.so on
# the DMH-W3050NEX, so selecting DAB opens our map. See docs/phase2-plugin-abi.md.
#
# No moc (hand-written QObject hooks + libdab's .qtmetadata bytes reused). Compiled
# against Qt 5.3.2 headers, linked against the DEVICE's Qt + libcommon, with the C++
# runtime static and a compat shim so nothing newer than glibc 2.30 is imported.
#
# Prereqs (defaults assume the WSL layout used during development):
#   QTINC   Qt 5.3.2 include dir (qtbase configure generates include/ + qconfig.h/qfeatures.h)
#   QTLIBS  dir with the device libQt5Core/Gui/Widgets.so.5 (extracted rootfs/qt/lib)
#   CMNLIB  the device libcommon.so.1 (extracted app/technbwin/lib)
#   DABMETA libdab.so's .qtmetadata bytes: objcopy -O binary --only-section=.qtmetadata libdab.so DABMETA
#   cross toolchain: g++-arm-linux-gnueabihf
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
QTINC="${QTINC:-/tmp/qt532/qtbase-opensource-src-5.3.2/include}"
QTLIBS="${QTLIBS:-/tmp/pio/rootfs/qt/lib}"
CMNLIB="${CMNLIB:-$(ls /tmp/pio/app/technbwin/lib/libcommon.so.1* 2>/dev/null | head -1)}"
DABMETA="${DABMETA:-/tmp/qt532/dab_qtmeta.bin}"
OUT="${OUT:-$HERE/libmap.so}"
CXX=arm-linux-gnueabihf-g++
CC=arm-linux-gnueabihf-gcc
ARM="-march=armv7-a -mfpu=vfpv3 -mfloat-abi=hard"

QC=$(ls "$QTLIBS"/libQt5Core.so.5* | head -1)
QG=$(ls "$QTLIBS"/libQt5Gui.so.5* | head -1)
QW=$(ls "$QTLIBS"/libQt5Widgets.so.5* | head -1)

echo "[*] embed libdab metadata -> qtmeta_gen.h"
xxd -i -n qt_pluginMetaData "$DABMETA" > "$HERE/qtmeta_gen.h"
sed -i 's/^unsigned char qt_pluginMetaData\[\] = {/__attribute__((section(".qtmetadata"),used)) const unsigned char qt_pluginMetaData[] = {/' "$HERE/qtmeta_gen.h"

echo "[*] compat shim (old-glibc symbols)"
"$CC" -c -fPIC -O2 $ARM "$HERE/compat.c" -o "$HERE/compat.o"

echo "[*] libmap.so"
"$CXX" -fPIC -shared -O2 $ARM \
  -I"$QTINC" -I"$QTINC/QtCore" -I"$QTINC/QtGui" -I"$QTINC/QtWidgets" -DQT_NO_DEBUG \
  -static-libstdc++ -static-libgcc \
  -o "$OUT" "$HERE/libmap.cpp" "$HERE/compat.o" \
  "$QC" "$QG" "$QW" "$CMNLIB" -Wl,--no-undefined

echo "[*] built $OUT"; readelf -h "$OUT" | grep -iE 'Machine|Flags'
echo "[*] imported glibc versions (must be <= device 2.30):"
readelf --dyn-syms -W "$OUT" | grep -oE '(GLIBC|GLIBCXX|CXXABI)_[0-9.]+' | sort -uV
