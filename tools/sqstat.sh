#!/bin/bash
B=/mnt/c/Users/acalcutt/AppData/Local/Temp/claude/b3661ffd6b7b3a3e/d3d26ce2-0cc4-441c-8e4f-5ec1d25acb22/scratchpad/pioneer-fw/update/CUST_PIO.BIN
for off in 8868864 12760064 68699136; do
  echo "================ offset $off (0x$(printf %x $off)) ================"
  unsquashfs -o "$off" -s "$B" 2>&1 | head -20 || echo "  (not a valid squashfs at this offset)"
  echo
done
