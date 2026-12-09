#!/bin/bash
SO=/tmp/pio/app/technbwin/plugins/libinitial.so
D=/tmp/pio/libinitial.full.asm
if [ ! -s "$D" ]; then
  objdump -d -M force-thumb "$SO" 2>/dev/null > "$D"
fi
echo "full disasm lines: $(wc -l < "$D")"
echo
echo "############ call sites: QTimer::start(int)  (plt 0x14ac4) ############"
grep -nE 'blx\s+14ac4' "$D" | while IFS=: read ln rest; do
  echo "----- start(int) call at line $ln -----"
  sed -n "$((ln-7)),${ln}p" "$D"
  echo
done
echo "############ call sites: QTimer::setInterval(int)  (plt 0x13abc) ############"
grep -nE 'blx\s+13abc' "$D" | while IFS=: read ln rest; do
  echo "----- setInterval call at line $ln -----"
  sed -n "$((ln-7)),${ln}p" "$D"
  echo
done
echo "############ call sites: startCPtimer (0x151a4) ############"
grep -nE 'blx\s+151a4' "$D" | while IFS=: read ln rest; do
  echo "----- startCPtimer call at line $ln -----"
  sed -n "$((ln-6)),${ln}p" "$D"; echo
done
