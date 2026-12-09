#!/bin/bash
SO=/tmp/pio/app/technbwin/plugins/libinitial.so
dis() { # name start_odd size
  local name="$1" s=$(( $2 & ~1 )) sz="$3"
  local e=$(( s + sz ))
  echo "######################## $name  (0x$(printf %x $s) .. 0x$(printf %x $e)) ########################"
  objdump -d --start-address=$s --stop-address=$e -M force-thumb "$SO" 2>/dev/null | sed -n '/>:/,$p'
  echo
}
echo "===== PLT map (addr -> symbol) ====="
objdump -d -j .plt "$SO" 2>/dev/null | grep -A2 '>:' | grep -iE 'QTimer|start|setInterval'
echo
dis "MainWidget::onShowInitCaution" 0x21a0d 420
dis "InitialWidget ctor"           0x17645 464
dis "MainWidget::startCPtimer"     0x229c5 296
