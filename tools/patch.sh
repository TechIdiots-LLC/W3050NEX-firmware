#!/bin/bash
set -e
SRC=/tmp/pio/app/technbwin/plugins/libinitial.so
OUT=/tmp/pio/libinitial.patched.so
NEWMS=${1:-300}             # new caution duration in ms
OFF=$((0x17e3e))           # file offset of MOVW r1,#7000

cp "$SRC" "$OUT"
echo "original @0x17e3e: $(xxd -s $OFF -l 4 -p "$SRC")   (movw r1,#7000)"

# General Thumb-2 MOVW r1,#imm16 encoder
imm=$NEWMS
imm4=$(( (imm>>12)&0xf )); i=$(( (imm>>11)&1 )); imm3=$(( (imm>>8)&7 )); imm8=$(( imm&0xff ))
hw1=$(( 0xF240 | (i<<10) | imm4 ))
hw2=$(( (imm3<<12) | (1<<8) | imm8 ))        # Rd = r1
# file byte order = hw1_lo hw1_hi hw2_lo hw2_hi
b0=$(( hw1&0xff )); b1=$(( (hw1>>8)&0xff )); b2=$(( hw2&0xff )); b3=$(( (hw2>>8)&0xff ))

printf "$(printf '\\x%02x\\x%02x\\x%02x\\x%02x' $b0 $b1 $b2 $b3)" \
  | dd of="$OUT" bs=1 seek=$OFF count=4 conv=notrunc status=none

echo "patched  @0x17e3e: $(xxd -s $OFF -l 4 -p "$OUT")   (target ${NEWMS} ms)"
echo "--- disasm check ---"
objdump -d --start-address=$OFF --stop-address=$((OFF+8)) -M force-thumb "$OUT" 2>/dev/null | sed -n '/>:/,$p'
md5sum "$SRC" "$OUT"
