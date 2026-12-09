# SAFETY — read before flashing anything

Modifying and flashing head-unit firmware can **permanently brick** the device with
**no supported recovery**. Everything below is at your own risk.

## The real risks

1. **Runtime secure boot (unresolved).** The USB updater only checks MD5, so a modified
   package will *flash*. But the SoC/U-Boot may verify `kernel`/`rootfs`/`spapp` when it
   boots. If it does, a patched `spapp2` flashes successfully and then **won't boot** —
   and recovery may be impossible without JTAG/NAND tooling. This has **not** been
   determined yet.
2. **Checksum mistakes.** The device verifies each NAND chunk against a hardcoded MD5.
   The repacker must recompute **all 37 `spapp2` chunk literals** exactly (same regions
   the write phase loads). A single wrong literal aborts the update mid-flash — which can
   leave the app partition half-written.
3. **Interrupted flash.** Power loss / USB removal during `nand write` bricks it. Keep
   the engine running or a stable charger connected; never flash in a closed garage.
4. **Single unit.** This is a daily-driver radio. If it bricks, the car has no head unit
   until replaced.

## Strong recommendation: use a test mule

Buy a **second DMH-W3050NEX** (they turn up cheap/used) and prove the entire
flash→boot→works chain on it **before** touching the in-car unit. This is the only way
to resolve the secure-boot question without risking your radio.

## Before any flash

- Keep the **unmodified official 1.1.08 package** on hand (re-flashable baseline).
- Record current settings (EQ, camera, steering-wheel mapping) — an update can reset them.
- Verify the rebuilt package with `tools/` checks (MD5s consistent) **and** re-run
  Pioneer's own `CheckMd5.bat` against the regenerated `Navi.md5`.

## Official flash procedure (unmodified or modified package)

1. Format a USB stick (≥2 GB) **FAT32**.
2. Copy the **`update/` folder** (whole folder) to the **root** of the stick.
3. Engine running / stable power, parking brake on.
4. Radio → firmware-update menu → follow prompts; **do not** touch the unit until it
   reboots and reports the new version.

## Legal / scope

For personal use on hardware you own. Pioneer does not sanction modified firmware; doing
this voids warranty and leaves the official update channel.
