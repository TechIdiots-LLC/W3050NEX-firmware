#!/bin/bash
B=/mnt/c/Users/acalcutt/AppData/Local/Temp/claude/b3661ffd6b7b3a3e/d3d26ce2-0cc4-441c-8e4f-5ec1d25acb22/scratchpad/pioneer-fw/update/CUST_PIO.BIN
md5range(){ dd if="$B" bs=1M iflag=skip_bytes,count_bytes skip="$1" count="$2" status=none | md5sum | cut -d' ' -f1; }
test_part(){ # name stored f1 f2
  local n="$1" stored="$2" f1="$3" f2="$4"
  echo "### $n  stored=$stored  f1=$f1 f2=$f2"
  echo "  [f1 , f1+f2)        = $(md5range $f1 $f2)"
  echo "  [f1+1024 , +f2)     = $(md5range $((f1+1024)) $f2)"
  echo "  [f1+1024 , +f2-1024)= $(md5range $((f1+1024)) $((f2-1024)))"
}
test_part uboot2 af570e1d6efba0e8b2d4caabb0a44d74 16384 460800
test_part spapp2 e3a5ca8fc3e8d76233581aeccab6acde 68698112 77557760
