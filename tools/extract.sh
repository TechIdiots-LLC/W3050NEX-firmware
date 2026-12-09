#!/bin/bash
set -e
B=/mnt/c/Users/acalcutt/AppData/Local/Temp/claude/b3661ffd6b7b3a3e/d3d26ce2-0cc4-441c-8e4f-5ec1d25acb22/scratchpad/pioneer-fw/update/CUST_PIO.BIN
OUT=/tmp/pio
rm -rf "$OUT"; mkdir -p "$OUT"
declare -A M=( [small]=8868864 [rootfs]=12760064 [app]=68699136 )
for name in small rootfs app; do
  off=${M[$name]}
  echo "=== extracting $name @ $off ==="
  unsquashfs -o "$off" -d "$OUT/$name" -f "$B" >/dev/null 2>"$OUT/$name.err" \
    && echo "  OK: $(find "$OUT/$name" -type f | wc -l) files" \
    || { echo "  FAILED"; tail -3 "$OUT/$name.err"; }
done
echo
echo "########## SEARCH: caution / disclaimer / warning ##########"
grep -rilE 'caution|disclaimer|legal disclaimer|safe driving rules' "$OUT" 2>/dev/null | head -40
