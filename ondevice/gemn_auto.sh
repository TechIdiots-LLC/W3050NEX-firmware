#!/bin/sh
# gemn_auto.sh -- Sunplus "gemini auto" USB auto-run hook (recon kit, v2 hardened).
#
# /etc/usb_action_8368-U (active in /etc/mdev.conf) runs a file named exactly
# "gemn_auto.sh" from the USB root AS ROOT -- but only AFTER an upper-layer
# program (the app) mounts the stick, and it may mount it READ-ONLY. v1 left no
# trace, so v2:
#   - remounts the USB read-write (we run as root),
#   - writes a proof-of-life line and sync()s IMMEDIATELY (a 1 s insert leaves it),
#   - captures /proc/mounts so we can see if the stick was mounted ro,
#   - sync()s BEFORE the slow framebuffer draw so nothing is lost on removal,
#   - runs fbtest from tmpfs in case the vfat mount is noexec,
#   - also drops a copy on /tmp and the persistent /media/flash/nvm.
# Read-only to NAND; only writes the USB + tmpfs + nvm. Safe / reversible.

SELF="$0"
D=$(dirname "$SELF")
case "$D" in /*) : ;; *) D=$(pwd) ;; esac
LOG="$D/GEMN_RECON.txt"

# The app may have mounted the USB read-only -> make it writable (root).
DEV=$(df "$D" 2>/dev/null | awk 'NR==2{print $1}')
mount -o remount,rw "$D" 2>/dev/null
[ -n "$DEV" ] && mount -o remount,rw "$DEV" 2>/dev/null

# Proof-of-life FIRST + sync, so even a quick pull leaves evidence it ran.
{
  echo "######## gemn_auto v2 START @ $(date 2>/dev/null) ########"
  echo "self=$SELF  dir=$D  dev=$DEV"
  echo "id=$(id 2>/dev/null)"
  echo "our-mount: $(cat /proc/mounts 2>/dev/null | grep -F "$D")"
} > "$LOG" 2>&1
sync

dump() { echo "== $1 =="; shift; "$@" 2>&1; echo; }

{
  dump "uname"             uname -a
  dump "version"           cat /proc/version
  dump "cmdline"           cat /proc/cmdline
  dump "hotplug-helper"    cat /proc/sys/kernel/hotplug
  dump "all mounts (ro/rw)" cat /proc/mounts
  dump "df"                df
  dump "dev fb/input/tty/gps/disp" sh -c 'ls -l /dev 2>/dev/null | grep -iE "fb|input|tty|gps|disp|vtt"'
  dump "proc-fb"           cat /proc/fb
  dump "fbset"             fbset
  dump "input-devices"     cat /proc/bus/input/devices
  dump "kernel modules/drivers" sh -c 'ls /lib/modules 2>/dev/null; echo "--drivers--"; ls /usr/local/drivers /application/drivers 2>/dev/null'
  dump "nvm (persistent writable)" sh -c 'ls -la /media/flash/nvm 2>/dev/null; ls -la /media/flash/nvm/lib /media/flash/nvm/bin 2>/dev/null'
  dump "processes"         ps
  dump "sdk /usr/local/bin" ls /usr/local/bin
  dump "qt platform plugins" ls -la /usr/local/qt/plugins/platforms
  dump "Launcher env"      sh -c 'p=$(pidof Launcher 2>/dev/null); [ -z "$p" ] && p=$(ps 2>/dev/null | grep -w Launcher | grep -v grep | awk "{print \$1}" | head -1); echo "pid=$p"; [ -n "$p" ] && tr "\0" "\n" < /proc/$p/environ 2>/dev/null | grep -E "LD_LIBRARY|^PATH=|QT_QPA|QT_|DFB|DIRECTFB"'
  dump "gps nodes"         sh -c 'ls -l /dev/ttyGPS* /dev/gps* /dev/ttyUSB* /dev/ttyS* 2>/dev/null; echo "--- dmesg gps ---"; dmesg 2>/dev/null | grep -i gps | tail'
  dump "mem/load"          sh -c 'cat /proc/loadavg 2>/dev/null; free 2>/dev/null; head -3 /proc/meminfo 2>/dev/null'
  dump "libc/ld"           sh -c 'ls -l /lib/libc.so* /lib/ld-* 2>/dev/null; /lib/ld-linux-armhf.so.3 --version 2>/dev/null | head -1'
} >> "$LOG" 2>&1
sync

# backup copies (survive a lost USB write; nvm persists across reboot)
cp "$LOG" /tmp/GEMN_RECON.txt 2>/dev/null
cp "$LOG" /media/flash/nvm/GEMN_RECON.txt 2>/dev/null

# visible proof: run fbtest from tmpfs (vfat may be noexec). draws colour bars.
if [ -f "$D/fbtest" ]; then
  cp "$D/fbtest" /tmp/fbtest 2>/dev/null
  chmod +x /tmp/fbtest 2>/dev/null
  { echo "######## fbtest ########"; /tmp/fbtest /dev/fb0 6; } >> "$LOG" 2>&1
fi
sync

echo "######## gemn_auto v2 DONE @ $(date 2>/dev/null) ########" >> "$LOG" 2>&1
cp "$LOG" /media/flash/nvm/GEMN_RECON.txt 2>/dev/null
sync
