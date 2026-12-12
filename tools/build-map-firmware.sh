#!/bin/bash
# build-map-firmware.sh — pack the Map plugin into a flashable image.
#
# Takes a BASE firmware (whose app tree already has the patches you want — e.g.
# v5-guidelines-live) and replaces its inert plugins/libdab.so with our libmap.so,
# then repacks against the STOCK base (repack.sh regenerates every device gate).
#
#   !!! The result is UNTESTED firmware and loads a plugin at boot. See docs/SAFETY.md
#       and docs/phase2-plugin-abi.md. Flash only with recovery ready. !!!
#
# Usage:  build-map-firmware.sh <stock_CUST_PIO.BIN> <base_CUST_PIO.BIN> <libmap.so> <out_dir>
#   stock = pristine 1.1.08 image (repack's literal/gate baseline — MUST be stock)
#   base  = image to take the app tree from (its libdab.so is the one replaced)
set -euo pipefail
STOCK="$1"; BASE="$2"; LIBMAP="$3"; OUT="$4"
HERE="$(cd "$(dirname "$0")" && pwd)"
SQOFF=68699136   # spapp2 squashfs payload start = 0x4184000 + 1024 (see repack.sh F1+HDR)

for f in "$STOCK" "$BASE" "$LIBMAP" "$HERE/repack.sh"; do [ -f "$f" ] || { echo "!! missing: $f"; exit 1; }; done

W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
echo "[*] extracting base app tree ($BASE)"
unsquashfs -d "$W/tree" -o "$SQOFF" "$BASE" >/dev/null
[ -f "$W/tree/technbwin/plugins/libdab.so" ] || { echo "!! no plugins/libdab.so in base tree"; exit 1; }

echo "[*] swapping plugins/libdab.so  $(stat -c %s "$W/tree/technbwin/plugins/libdab.so")B -> $(stat -c %s "$LIBMAP")B (libmap)"
BUDGET=$((77557760-1024))
[ "$(stat -c %s "$LIBMAP")" -le "$BUDGET" ] || echo "   (note: check final squashfs vs budget $BUDGET)"
cp "$W/tree/technbwin/plugins/libdab.so" "$W/libinitial.base.so.bak" 2>/dev/null || true
# repack always overwrites plugins/libinitial.so from arg2 -> feed it the tree's own (no-op)
cp "$W/tree/technbwin/plugins/libinitial.so" "$W/libinitial.base.so"
cp "$LIBMAP" "$W/tree/technbwin/plugins/libdab.so"

echo "[*] repacking against stock base"
rm -rf "$OUT"; mkdir -p "$OUT"
bash "$HERE/repack.sh" "$STOCK" "$W/libinitial.base.so" "$W/tree" "$OUT"

BIN="$OUT/update/CUST_PIO.BIN"
echo "[*] validating: re-extract + compare plugin md5s"
rm -rf "$W/chk"; unsquashfs -d "$W/chk" -o "$SQOFF" "$BIN" >/dev/null
want=$(md5sum "$LIBMAP" | cut -d' ' -f1)
got=$(md5sum "$W/chk/technbwin/plugins/libdab.so" | cut -d' ' -f1)
[ "$got" = "$want" ] && echo "    libdab.so == libmap.so ($want) OK" || { echo "!! libdab mismatch: $got != $want"; exit 2; }
for f in libcamera.so libinitial.so; do
  a=$(md5sum "$W/tree/technbwin/plugins/$f" 2>/dev/null | cut -d' ' -f1)
  b=$(md5sum "$W/chk/technbwin/plugins/$f" 2>/dev/null | cut -d' ' -f1)
  [ "$a" = "$b" ] && echo "    $f unchanged from base ($a) OK" || echo "    !! $f changed ($a -> $b)"
done
echo "[*] DONE -> $OUT/   md5(CUST_PIO.BIN)=$(md5sum "$BIN" | cut -d' ' -f1)"
echo "    Copy $OUT/update/ to a FAT32 stick root. UNTESTED — see docs/SAFETY.md."
