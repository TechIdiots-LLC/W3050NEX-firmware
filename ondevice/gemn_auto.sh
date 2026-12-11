#!/bin/sh
# gemn_auto.sh -- Sunplus "gemini auto" USB auto-run hook.
#
# /etc/usb_action_8368-U (active in /etc/mdev.conf) runs a file named exactly
# "gemn_auto.sh" from the USB root, AS ROOT, on insertion. This script proves we
# have code execution with ZERO firmware modification, and dumps live-system
# recon (things we can't get from static analysis) to GEMN_RECON.txt on the USB,
# then runs the framebuffer probe.
#
# Usage: put this file (named gemn_auto.sh) + the "fbtest" binary at the root of
# a FAT32 USB stick, insert into the unit, wait ~20 s, pull it, read GEMN_RECON.txt.
# 100% read-only to the device (only writes a log file back to the USB). Safe.

D=$(dirname "$0")
[ -d "$D" ] || D=$(pwd)
LOG="$D/GEMN_RECON.txt"

dump() { echo "== $1 =="; shift; "$@" 2>&1; echo; }

{
  echo "######## gemn_auto ran @ $(date 2>/dev/null) ########"
  echo "script=$0   dir=$D"
  echo "id=$(id 2>/dev/null)"
  echo
  dump "uname"            uname -a
  dump "cmdline"          cat /proc/cmdline
  dump "version"          cat /proc/version
  dump "mounts"           mount
  dump "df"               df
  dump "dev (fb/input/tty/gps/disp)" sh -c 'ls -l /dev 2>/dev/null | grep -iE "fb|input|tty|gps|disp|vtt"'
  dump "proc-fb"          cat /proc/fb
  dump "fbset"            fbset
  dump "input-devices"    cat /proc/bus/input/devices
  dump "nvm (persistent writable)" sh -c 'ls -la /media/flash/nvm 2>/dev/null; echo "--- nvm/lib ---"; ls -la /media/flash/nvm/lib 2>/dev/null; echo "--- nvm/bin ---"; ls -la /media/flash/nvm/bin 2>/dev/null'
  dump "processes"        ps
  dump "sdk /usr/local/bin" ls /usr/local/bin
  dump "qt platform plugins" ls -la /usr/local/qt/plugins/platforms
  dump "Launcher env"     sh -c 'p=$(pidof Launcher 2>/dev/null); [ -z "$p" ] && p=$(ps 2>/dev/null | grep -w Launcher | grep -v grep | awk "{print \$1}" | head -1); echo "pid=$p"; [ -n "$p" ] && tr "\0" "\n" < /proc/$p/environ 2>/dev/null | grep -E "LD_LIBRARY|^PATH=|QT_QPA|QT_"'
  dump "gps nodes"        sh -c 'ls -l /dev/ttyGPS* /dev/gps* /dev/ttyUSB* 2>/dev/null; echo "--- dmesg gps ---"; dmesg 2>/dev/null | grep -i gps | tail'
  dump "mem/load"         sh -c 'cat /proc/loadavg 2>/dev/null; free 2>/dev/null; head -3 /proc/meminfo 2>/dev/null'
  dump "libc/ld"          sh -c 'ls -l /lib/libc.so* /lib/ld-* 2>/dev/null; /lib/ld-linux-armhf.so.3 --version 2>/dev/null | head -1'
} > "$LOG" 2>&1

# best-effort framebuffer param dump + colour-bar draw (appends to the log)
if [ -f "$D/fbtest" ]; then
  chmod +x "$D/fbtest" 2>/dev/null
  { echo "######## fbtest ########"; "$D/fbtest" /dev/fb0 8; } >> "$LOG" 2>&1
fi

sync
