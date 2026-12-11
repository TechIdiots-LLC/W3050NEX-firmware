#!/bin/sh
# gemn_auto.sh -- launch the offline raster map (maptest) from this USB.
#
# The Sunplus gemini-auto hook (/etc/usb_action_8368-U) runs this as root once
# the app mounts the stick. maptest reads newengland-worcester.pmtiles from THIS
# USB by byte range and draws to /dev/fb0; touch pans, the +/- buttons
# (bottom-right) zoom, the red X (top-left) quits. It auto-exits after 15 min.
# Keep the stick inserted while using the map (tiles are read on demand).
# Read-only to the unit's flash; UART + A/B recovery remain the safety net.

D=$(dirname "$0"); case "$D" in /*) : ;; *) D=$(pwd) ;; esac
mount -o remount,rw "$D" 2>/dev/null          # so we can write the log back

# run from tmpfs (the vfat mount may be noexec); background so the mdev hook
# returns promptly instead of blocking on our render loop.
cp "$D/maptest" /tmp/maptest 2>/dev/null
chmod +x /tmp/maptest 2>/dev/null
# maptest grabs the touchscreen so our pans don't also drive the stereo UI. If the
# screen still "fights" (appman repainting under the map), add --pause-app to the
# line below to SIGSTOP appman while the map runs -- cleaner, but it may reboot the
# unit via the MCU if paused too long (maptest + this script SIGCONT it on exit).
( /tmp/maptest "$D/newengland-worcester.pmtiles" /dev/fb0 /dev/input/event3 > "$D/maptest.log" 2>&1
  kill -CONT "$(pidof appman)" 2>/dev/null ) &
