# Flashing the patched firmware

**Read [`SAFETY.md`](SAFETY.md) first.** This modifies a head unit. The firmware here has
been flashed successfully on a real DMH-W3050NEX (so runtime secure boot is ruled out for
`spapp2`), but a bad *rebuild* can still produce an image the unit rejects or won't boot.
Keep the untouched stock 1.1.08 package on a second stick, and ideally prove a new build on
a spare unit first.

## What this build is

- Base: official **v.2_1.1.08** package.
- Change: the startup CAUTION screen is reduced to a **single black frame** — the auto-dismiss
  timer is set to **0 ms** (was 7000 ms), the warning text is blanked, and the OK button is
  hidden. All three are edits to `spapp2:/technbwin/plugins/libinitial.so`
  (see [`CUSTOMIZE.md`](CUSTOMIZE.md)); everything else is byte-unchanged.
- Everything the device checks was regenerated: the app-side salted **`CUST_PIO.md5`**, the
  GEMINI image **MD5SUM**, both script-uImage **CRC32s**, the 37 `spapp2` chunk MD5 literals,
  and the GEMINI partition-table MD5. All validated before flashing.

Built package: `dist/build/` (the "fully black" build, `libinitial.patched-0ms-blank3.so`):
- `update/CUST_PIO.BIN`  (md5 `1678ab5432bcb9c94f619ffb2c76ce65`)
- `update/CUST_PIO.md5`  (`a97ca1aa24564eb4a5bb4ba20c456014`)

Other variants in `patches/`: `-0ms` (timer only, warning still blinks), `-300ms` (brief
visible warning), `-0ms-blank2` (text blanked, empty button outline remains).

## Pre-flight

1. On the radio, note current firmware (Settings → System → Firmware Information) and
   back up your settings (EQ, camera, steering-wheel mapping) — update may reset them.
2. Keep the **unmodified** official 1.1.08 package on a second USB stick as a recovery
   baseline (re-flash to undo this if it boots).
3. (Optional) On a PC, from `dist/build/` run `md5sum.exe --check Navi.md5` → expect two
   `OK` lines.

## Flash

1. Format a USB stick (≥2 GB) as **FAT32**.
2. Copy the **`update` folder** (the whole folder, from `dist/build/`) to the **root**
   of the stick. Do not copy the ZIP or loose files — just `update/`.
3. In the car: engine running or on a stable charger, parking brake on, not in a closed
   garage.
4. Insert the stick → radio firmware-update menu → start → **do not touch anything** until
   it reboots and reports the new version.

## If it fails

- **"data check error" during "Reading…" (≈1 s, nothing flashes):** an integrity value is
  wrong — almost always `CUST_PIO.md5`. The unit is untouched; regenerate and retry. This is
  harmless.
- **Flashes but won't boot:** not observed (the known-good build above boots fine), but if a
  *new* build does this, re-flash the **unmodified** 1.1.08 baseline the same way. There's no
  anti-rollback.
- **Won't take any USB update:** likely needs service-menu/JTAG recovery — the brick risk
  `SAFETY.md` warns about. Keep the stock stick, and test new builds on a spare unit.

## Rebuild / re-customize

See [`CUSTOMIZE.md`](CUSTOMIZE.md) for the three caution-screen edits (timer / blank text /
hide button) and their offsets. To rebuild from an edited `libinitial.so`:

```
# from repo root, under WSL; app_tree = unsquashfs'd spapp2 root (tools/extract.sh)
tools/repack.sh <stock CUST_PIO.BIN> <edited libinitial.so> <app_tree> dist/build
```

`repack.sh` regenerates all five integrity checks and writes `CUST_PIO.md5`. For just the
timer: `tools/patch.sh <ms>` makes `patches/libinitial.patched-<ms>ms.so` to feed in.
