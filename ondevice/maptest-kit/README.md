# Offline map test kit (Phase 1)

Three files go on the **root of a FAT32 USB stick**:

| file | what |
|------|------|
| `gemn_auto.sh` | launcher (LF line endings) — the unit auto-runs it on insert |
| `maptest` | the map program (static ARM, built from `../maptest.c`) |
| `newengland-worcester.pmtiles` | the map data (~53 MB; built by `tools/build-pmtiles.py`) |

## Run it
1. Copy the three files to the USB root.
2. Insert the stick; **open the USB source** so the unit mounts it (same as the Phase 0 test).
3. The map draws on screen, centered on **Worcester, MA**.
   - **drag** to pan · **+ / −** (bottom-right) to zoom (z5–14) · **red X** (top-left) to quit.
   - Low zoom = New England overview; **z12–14 = Worcester/Rutland streets**.
   - Auto-exits after 15 min. If nothing draws, read `maptest.log` on the stick.

GPS "you are here" (the centre marker) is wired up in Phase 2 (NMEA on `/dev/ttyS3`
via `libgpsservice`). Read-only to the unit's flash.

## Build
```
# device binary (static armhf):
arm-linux-gnueabihf-gcc -O2 -march=armv7-a -mfpu=vfpv3 -mfloat-abi=hard -static \
    -o maptest ../maptest.c -lm
# host PNG preview (to eyeball a frame without the unit):
gcc -O2 -DMAPTEST_HOST -o maptest_host ../maptest.c -lm
./maptest_host newengland-worcester.pmtiles out.png [lon lat zoom]
```
