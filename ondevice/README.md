# On-device tooling (Map Mode — Phase 0)

Tools that run **on** the DMH-W3050NEX, using the device's built-in Sunplus USB auto-run hook.
No firmware modification, fully reversible (pull the stick).

## How code runs on the device (the Phase 0a enabler)
`/etc/usb_action_8368-U` (active in `/etc/mdev.conf`) executes a file named **exactly
`gemn_auto.sh`** from the root of an inserted USB, **as root**, once it's mounted (Sunplus's
"gemini auto" hook). So any script/binary on a USB runs — zero reflash. The persistent, writable
`/media/flash/nvm` is first in `LD_LIBRARY_PATH`/`PATH`, which is where the map engine will later
be installed.

## Files
- **`gemn_auto.sh`** — the auto-run entry point. Writes `GEMN_RECON.txt` back to the USB with
  live-system recon (kernel, mounts, `/dev` nodes, framebuffer, input devices, GPS nodes, the
  Launcher's env, SDK binaries, memory), then runs `fbtest`. Only writes that one log to the USB;
  changes nothing on the unit.
- **`fbtest.c` / `fbtest`** — opens `/dev/fb0`, prints its geometry + pixel format (the screen
  resolution/format we need for the map), and draws colour bars for ~8 s (best-effort — the app's
  DirectFB compositor may overwrite them). Built **static armhf** so it runs regardless of the
  device's glibc 2.30.

## Build
```
./build.sh          # needs: sudo apt install gcc-arm-linux-gnueabihf
# = arm-linux-gnueabihf-gcc -O2 -march=armv7-a -mfpu=vfpv3 -mfloat-abi=hard -static -o fbtest fbtest.c
```
Output must be `Flags: 0x5000400, Version5 EABI, hard-float ABI` (matches the device).

## Test procedure (Phase 0a + 0c)
1. Copy `gemn_auto.sh` (**LF line endings**) and `fbtest` to the **root** of a FAT32 USB.
2. Insert into the unit (powered). Wait ~20 s.
3. Pull the stick; open **`GEMN_RECON.txt`**.
   - File exists → **code execution confirmed** (Phase 0a) + the recon we need.
   - Colour bars flashed on screen → framebuffer draw works (Phase 0c bonus).
   - The `fbtest` section reports the real screen res/pixel format for Phase 1.

> Safe by design: read-only to the unit (only writes the USB log). UART + A/B recovery remain the
> safety net.
