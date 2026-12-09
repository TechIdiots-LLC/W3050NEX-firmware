# SAFETY — read before flashing anything

Modifying and flashing head-unit firmware can **permanently brick** the device. There is no
vendor-supported recovery for modified firmware, and the lower-level recovery paths this
platform appears to have are undocumented and unverified (see **Recovery** below). Everything
here is **at your own risk** — you are solely responsible for your own hardware, and the
authors are not liable for any damage, including a bricked unit.

## What has and hasn't been proven

- The caution-screen build in this repo **has been flashed and boots** on a real
  DMH-W3050NEX (v1.1.08). So there is **no runtime secure boot** blocking a modified
  `spapp2` — the modified application partition runs normally. (This was the main open
  question earlier; flashing settled it.)
- Only `spapp2` (the application filesystem) is modified; the bootloader, kernel, and
  `rootfs` are left byte-for-byte stock and were **not** tested as modification targets —
  do not assume they'd behave the same.
- A **bad rebuild** can still produce an image the unit rejects (harmless — it refuses
  before flashing) or, in principle, one that won't boot. Validate every build.

## The real risks

1. **Checksum / rebuild mistakes.** The device verifies the package in five places (app-side
   salted `CUST_PIO.md5`, GEMINI `MD5SUM`, the script-uImage CRC32s, the 37 `spapp2` chunk
   MD5s, and the partition-table MD5). A wrong *app-side* hash is caught before flashing
   (safe — "data check error", nothing written). A wrong *bootloader* hash aborts mid-flash,
   which can leave the app partition half-written. Always run the `tools/` validation first.
2. **Interrupted flash.** Power loss or USB removal during `nand write` can brick it. Keep the
   engine running or a stable charger connected; never flash in a closed garage.
3. **Single unit.** A daily-driver radio with no spare means any brick leaves the car without
   a head unit until it's replaced.

## Recovery

The USB update is run by U-Boot, which this process never modifies, so **re-flashing the stock
1.1.08 package is the undo** for any modified build that still reaches the update menu — there
is no anti-rollback. If a build flashes but won't boot, or the app won't even reach the menu,
recovery is *probably* still possible at a lower level: `uboot0a` (the primary bootloader) and
the entire "1" side are never touched by the update, and the Sunplus platform has a boot-retry
fallback plus a bootloader USB-recovery path (it looks for `ISPBOOOT.BIN`, and the SoC has a
USB-slave ISP mode). **These paths are undocumented and unverified on this model, and you may
not have the recovery image**, so treat them as a maybe, not a guarantee. See
[`FINDINGS.md`](FINDINGS.md) "Recovery architecture".

## Recommendation: use a test mule for new builds

A second DMH-W3050NEX (they turn up cheap/used) lets you prove any new flash→boot→works chain
before touching the in-car unit. Secure boot is already ruled out for `spapp2`, but a mule
still de-risks every new build.

## Before any flash

- Keep the **unmodified official 1.1.08 package** on a separate stick (re-flashable baseline).
- Record current settings (EQ, camera, steering-wheel mapping) — an update can reset them.
- Validate the rebuilt package with `tools/` — all five integrity checks consistent, and the
  salted `CUST_PIO.md5` regenerated (see [`FLASHING.md`](FLASHING.md)) — before copying it to
  the stick.

## Official flash procedure (unmodified or modified package)

1. Format a USB stick (≥2 GB) **FAT32**.
2. Copy the **`update/` folder** (whole folder) to the **root** of the stick.
3. Engine running / stable power, parking brake on, not in a closed garage.
4. Radio → firmware-update menu → follow prompts; **do not** touch the unit until it
   reboots and reports the new version.

## Legal / scope

For personal use on hardware you own. Pioneer does not sanction modified firmware; doing this
voids warranty and leaves the official update channel.
