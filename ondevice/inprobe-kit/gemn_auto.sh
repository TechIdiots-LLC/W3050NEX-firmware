#!/bin/sh
# gemn_auto.sh -- run the touchscreen input probe (inprobe) from this USB.
# Logs ~30 s of raw input events to INPROBE.txt on the stick so we can see
# exactly what the goodix touchscreen sends and fix maptest's decoding.
D=$(dirname "$0"); case "$D" in /*) : ;; *) D=$(pwd) ;; esac
mount -o remount,rw "$D" 2>/dev/null
cp "$D/inprobe" /tmp/inprobe 2>/dev/null
chmod +x /tmp/inprobe 2>/dev/null
/tmp/inprobe > "$D/INPROBE.txt" 2>&1 &
