#!/bin/bash
# repack.sh — rebuild spapp2 with a patched libinitial.so and fix every integrity
# value the DEVICE checks, producing a candidate flashable update/ folder.
#
#   !!! UNTESTED ON HARDWARE. Can brick the unit. See docs/SAFETY.md. Use a test mule. !!!
#
# Device acceptance is fully mapped: the init uImage sources the main script WITHOUT any
# signature/CRC check, and the main script MD5-checks each partition's file data against
# literals (regenerated here). The device does NOT read CUST_PIO.md5 (PC-side only).
# ONE unknown remains, resolvable only on hardware:
#   - Runtime secure boot: whether U-Boot/BootROM verifies spapp2/kernel/rootfs at BOOT.
#     If it does, this flashes OK but may not boot. Test on a spare unit first.
#
# Usage:  repack.sh <orig_CUST_PIO.BIN> <patched_libinitial.so> <app_tree_dir> <out_dir>
set -euo pipefail

ORIG="$1"; PATCHED_SO="$2"; APPTREE="$3"; OUT="$4"
F1=$((0x4184000))            # spapp2 region start (sub-header)
F2=77557760                  # spapp2 payload size
HDR=1024                     # per-partition sub-header size
TABLE_MD5_OFF=$((0xFA0))     # spapp2 md5 field in GEMINI table
CHUNK=$((0x200000))          # 2 MB write/verify chunk

work=$(mktemp -d)
echo "[*] staging app tree + patched .so"
cp -a "$APPTREE" "$work/app"
cp "$PATCHED_SO" "$work/app/technbwin/plugins/libinitial.so"

echo "[*] mksquashfs (lzo, 32K block)"
mksquashfs "$work/app" "$work/new_spapp.sqfs" \
  -comp lzo -Xcompression-level 9 -b 32768 -noappend -nopad -no-exports -no-progress >/dev/null
nsz=$(stat -c %s "$work/new_spapp.sqfs")
echo "    new squashfs = $nsz bytes (budget $((F2-HDR)))"
[ "$nsz" -le $((F2-HDR)) ] || { echo "!! squashfs too big; aborting"; exit 1; }

echo "[*] building patched CUST_PIO.BIN"
cp "$ORIG" "$OUT/CUST_PIO.BIN"
BIN="$OUT/CUST_PIO.BIN"
# place new squashfs at f1+1024, zero-fill the remainder of the payload region
dd if="$work/new_spapp.sqfs" of="$BIN" bs=1M iflag=skip_bytes,count_bytes \
   oflag=seek_bytes seek=$((F1+HDR)) conv=notrunc status=none
# zero [f1+1024+nsz , f1+f2)
zlen=$(( (F1+F2) - (F1+HDR+nsz) ))
if [ "$zlen" -gt 0 ]; then
  dd if=/dev/zero of="$BIN" bs=1M iflag=count_bytes oflag=seek_bytes \
     seek=$((F1+HDR+nsz)) count=$zlen conv=notrunc status=none
fi

md5range(){ dd if="$BIN" bs=1M iflag=skip_bytes,count_bytes skip="$1" count="$2" status=none | md5sum | cut -d' ' -f1; }
patch_literal(){ # old_hex new_hex : overwrite in place (same 32 bytes)
  local old="$1" new="$2"
  local off
  off=$(LC_ALL=C grep -abo "$old" "$BIN" | head -1 | cut -d: -f1)
  [ -n "$off" ] || { echo "!! literal $old not found"; exit 1; }
  printf '%s' "$new" | dd of="$BIN" bs=1 seek="$off" count=32 conv=notrunc status=none
}

echo "[*] recomputing + replacing 37 spapp2 chunk md5 literals in verify script"
# The device re-hashes the flashed spapp2 in 2 MB chunks starting at f1+HDR
# (the squashfs payload, AFTER the 1024-byte sub-header) -- NOT at f1. Basing
# the chunks at f1 produces 37 wrong literals and the unit aborts at its
# post-flash data-verification step (observed on hardware 2026-12-08). Verified:
# all 37 original literals reproduce exactly as md5(orig, f1+HDR + i*CHUNK).
# original chunk literals, in order (from analysis/verify_model.txt)
OLD=( 685b81eae23f5f6b9f257a12f1f15208 1308f80cad55b9ad8e5883066a67d78a \
7d83cbfb16af221297723dfdc82ab4f7 fbfe575765e4c9be79a0605531028886 ab687f15bf609ee73de0a5aa0920cbb2 \
40d203aaf4360afbe266fcc7a3f7788d 4b40f33e3b101f5a55bacc023f1d1763 ee250ddce30072a5effb78eb6804e351 \
7c5307e0406db0445f5a2882cd7f3810 23da01b49b41d77bafa5092d52510c20 6355e2efb1813716fb755b9c20ac2c53 \
abcb4dfedaced21a9c844b67b6687c9d eb86d3e79585e5ab0a4401508ad33776 8f29439ca04ef966443ceb18fa635c6c \
890deda5826f0d07d5ef918cb67b5ac7 076d4beca60bfeadf415680f3d0ecc7b 51903d587a4c9b672f96496a889eec94 \
3dc624af7e37e8b32124793fc4a352dd fb1ba1d1b642a14a0730ed165aea4ea4 0ed1be7896880f5d72a1117c16612ed7 \
4aede65b9fe32e22588657a1f91135fc d452abb36fdf89fe442fd7103a5549b2 eef96cecb2d32ee9427bcda2433812ea \
1dabc00d1ed83fd5d69c65ca85d982f3 de22728a5eb2d07adf5c11289a1599c2 197ad433cadb8a080d74ec43bbb23239 \
565f87368c96e0d6132a24793f0f8511 906d30ba248d086cc2583fe82ced5f43 7d1e6d96ac52cebf1a5382bc8df05cb1 \
7b7a61d4221967c1284de3bd73f9672a f979d21045d264f3773db060f4ac2129 2ca17c22a23569fff6586c72f3fcd47c \
5a2d5db24220c0b6e2ab24d94e6ec5ef f4bf70e5e990a62af87947a839522209 f8c92673fd85b3754aa4a762cc13ee70 \
9295f8f776f6eeb1fc43fab223d68db7 c2357d51218f22d27571aa7a7bbdf145 )
for i in $(seq 0 36); do
  off=$(( F1 + HDR + i*CHUNK ))
  sz=$CHUNK; [ "$i" -eq 36 ] && sz=$((0x1f7000))
  new=$(md5range "$off" "$sz")
  patch_literal "${OLD[$i]}" "$new"
  printf "    chunk %2d  off=0x%x size=0x%x  %s -> %s\n" "$i" "$off" "$sz" "${OLD[$i]:0:8}" "${new:0:8}"
done

echo "[*] updating GEMINI table md5 for spapp2"
newtab=$(md5range $((F1+HDR)) $F2)
printf '%s' "$newtab" | dd of="$BIN" bs=1 seek=$TABLE_MD5_OFF count=32 conv=notrunc status=none
echo "    table spapp2 md5 -> $newtab"

# The "main update script" is a legacy uImage; the device `source`s it and U-Boot
# verifies its header+data CRC32 first. Editing the chunk-md5 literals above broke
# that data CRC, so `source` rejected the script and nothing flashed (hardware test
# #2, 2026-12-08). Recompute both CRCs so the script is accepted. MUST run AFTER all
# literal edits.
echo "[*] fixing main-update-script uImage CRC (header + data)"
python3 "$(dirname "$0")/fix_script_uimage.py" "$BIN"

# THE top-level gate: uboot0a's GEMINI parser verifies an embedded MD5SUM =
# md5(image[0x400:EOF]) BEFORE running any script. This rejected every build until
# 2026-12-08 ("data error check"). It covers ALL other edits, so it MUST be the LAST
# change to the image body (after the uImage CRC fix above).
echo "[*] updating GEMINI container MD5SUM (top-level gate)"
python3 "$(dirname "$0")/fix_gemini_md5.py" "$BIN"

echo "[*] regenerating PC-side md5 sidecars + update/ folder"
mkdir -p "$OUT/update"
# NOTE: inside the official package the layout is update/CUST_PIO.BIN (+ CUST_PIO.md5)
mv "$BIN" "$OUT/update/CUST_PIO.BIN"
BIN="$OUT/update/CUST_PIO.BIN"
# CUST_PIO.md5 is the APP-SIDE GATE (mcuupdate::checkMd5sum): the head-unit app reads
# this file and compares it to md5("Techwinsz#*0825" + md5(CUST_PIO.BIN)). A wrong value
# => "data check error" during "Reading...", BEFORE flashing (hardware tests #1-4). It must
# be regenerated from the FINAL BIN (after the GEMINI MD5SUM fix above).
python3 "$(dirname "$0")/gen_cust_md5.py" "$OUT/update/CUST_PIO.BIN" "$OUT/update/CUST_PIO.md5"
# Navi.md5 (PC-side CheckMd5.bat): md5 of the two files, exact format incl. CRLF line ends
( cd "$OUT" && printf '\\%s *update\\\\CUST_PIO.BIN\r\n\\%s *update\\\\CUST_PIO.md5\r\n' \
    "$(md5sum update/CUST_PIO.BIN | cut -d' ' -f1)" \
    "$(md5sum update/CUST_PIO.md5 | cut -d' ' -f1)" > Navi.md5 )

echo "[*] DONE -> $OUT/  (UNTESTED; see docs/SAFETY.md). Copy update/ to a FAT32 stick root."
rm -rf "$work"
