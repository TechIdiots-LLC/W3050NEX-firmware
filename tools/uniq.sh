#!/bin/bash
D=/tmp/pio/libinitial.full.asm
echo "=== literal 7000 anywhere in this .so ==="
grep -nE '#7000|0x1b58' "$D" || echo "  none"
echo
echo "=== every QTimer::start(int) site -> which function + ms ==="
grep -nE 'blx[[:space:]]+14ac4 ' "$D" | cut -d: -f1 | while read ln; do
  fn=$(sed -n "1,${ln}p" "$D" | grep -E '^[0-9a-f]+ <' | tail -1 | sed 's/.*<//; s/@@Base>.*//')
  ms=$(sed -n "$((ln-5)),$((ln-1))p" "$D" | grep -oE 'movw[[:space:]]+r1, #[0-9]+|mov\.w[[:space:]]+r1, #[0-9]+|movs[[:space:]]+r1, #[0-9]+' | tail -1)
  echo "  ms=[${ms:-?}]  in  $fn"
done
echo
echo "=== functions that reference the InitialWidget timer member (start/stop/setInterval in 0x176xx-0x180xx) ==="
grep -nE 'blx[[:space:]]+(14ac4|13abc|14894|13a9c) ' "$D" | awk -F: '{print $1}' | while read ln; do
  addr=$(sed -n "${ln}p" "$D" | awk '{print $1}')
  echo "  call at $addr"
done
