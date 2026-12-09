#!/bin/bash
SO=/tmp/pio/app/technbwin/plugins/libinitial.so
dis() { local name="$1" s=$(( $2 & ~1 )) e=$(( ($2 & ~1) + $3 ))
  echo "######## $name (0x$(printf %x $s)..0x$(printf %x $e)) ########"
  objdump -d --start-address=$s --stop-address=$e -M force-thumb "$SO" 2>/dev/null | sed -n '/>:/,$p'; echo; }
dis "InitialWidget ctor" 0x17645 464
dis "InitialWidget::onTimeout" 0x17add 636
dis "InitialWidget::caution_out" 0x233bd 32
