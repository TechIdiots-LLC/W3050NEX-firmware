#!/bin/bash
# Parse the GEMINI/PIO_ISP partition table and verify how each MD5 is computed.
B=/mnt/c/Users/acalcutt/AppData/Local/Temp/claude/b3661ffd6b7b3a3e/d3d26ce2-0cc4-441c-8e4f-5ec1d25acb22/scratchpad/pioneer-fw/update/CUST_PIO.BIN

u32() { # file offset -> little-endian uint32
  od -An -tu4 -j "$1" -N4 "$B" | tr -d ' '
}
rdstr() { dd if="$B" bs=1 skip="$1" count="$2" status=none | tr -d '\000'; }

echo "==== OUTER GEMINI header ===="
echo "magic      : $(rdstr 0 6)"
echo "total size : $(u32 6)  (0x$(printf %x $(u32 6)))   file=$(stat -c %s "$B")"
echo
printf '%-10s %-34s %12s %12s %12s %12s\n' 'NAME' 'MD5_stored' 'f1_off' 'f2_size' 'f4_part' 'magic'
echo "--------------------------------------------------------------------------------------------"
off=0xc80
for i in $(seq 0 15); do
  base=$(( off + i*0x80 ))
  name=$(rdstr $base 32)
  [ -z "$name" ] && continue
  md5s=$(rdstr $((base+0x20)) 32)
  f1=$(u32 $((base+0x44))); f2=$(u32 $((base+0x48))); f4=$(u32 $((base+0x50)))
  # look for a filesystem magic at f1 and f1+0x400
  magic=""
  for d in 0 1024; do
    m=$(dd if="$B" bs=1 skip=$((f1+d)) count=4 status=none | xxd -p)
    case "$m" in
      68737173*) magic="hsqs@+$d";; 27051956*) magic="uImage@+$d";; 1f8b08*) magic="gzip@+$d";;
    esac
    [ -n "$magic" ] && break
  done
  printf "%-10s %-34s %12s %12s %12s %12s\n" "$name" "$md5s" "$f1" "$f2" "$f4" "$magic"
done
