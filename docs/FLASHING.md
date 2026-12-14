# Flashing your build

**Read [`SAFETY.md`](SAFETY.md) first.** This modifies a head unit.

This repository ships **no firmware**. The steps below flash a package *you* built from your own
copy of Pioneer's, following [`DERIVING.md`](DERIVING.md) and [`CUSTOMIZE.md`](CUSTOMIZE.md). If
you are looking for a download, there isn't one, and [`../README.md`](../README.md) explains why.

Caution-screen builds made this way have been flashed successfully on a real DMH-W3050NEX, so
runtime secure boot is ruled out for `spapp2`. A bad *rebuild* can still produce an image the unit
rejects or won't boot. Your real safety net is **which image sits on the spare A/B side** (see
"Which side did it write?" below), not a spare USB stick — a stick only helps while the unit still
reaches Settings, and if it does, you can re-flash stock from any stick. Prove new builds on a
spare unit where you can.

## Pre-flight

1. On the radio, note the current firmware (Settings → System → Firmware Information) and back up
   your settings (EQ, camera, steering-wheel mapping) — an update may reset them.
2. Have the **unmodified** official package to hand (re-download it from Pioneer if need be). If
   you want it as a fallback the unit can actually boot into, flash **stock first, then your
   build** — see "Which side did it write?" below.
3. Confirm your build is sane:

```sh
# all five gates regenerated, and the digest must contain no 00 byte
md5sum dist/build/update/CUST_PIO.BIN
cat    dist/build/update/CUST_PIO.md5
```

If `tools/gen_cust_md5.py` warned about a **NUL byte** in the digest, stop and rebuild — the unit
will reject the package with "data check error" no matter how correct everything else is. See
[`DERIVING.md`](DERIVING.md) §9d.

4. Decide the `0x175ac` question deliberately ([`CUSTOMIZE.md`](CUSTOMIZE.md) §3). If you are
   flashing the `hide` variant, know that a future factory reset will lock you out of setup, and
   that the rule from then on is *flash stock before any reset*.

## Flash

1. Format a USB stick (≥2 GB) as **FAT32**.
2. Copy the **`update` folder** (the whole folder, from `dist/build/`) to the **root** of the
   stick. Nothing else — just `update/`:

```
your-stick/
└── update/
    ├── CUST_PIO.BIN
    └── CUST_PIO.md5
```

3. In the car: engine running or on a stable charger, parking brake on, not in a closed garage.
4. Insert the stick → **Settings → System → Firmware Update → Update** → **do not touch anything**
   until it reboots and reports the new version.

If it reaches the progress bar, it has passed every integrity check. If it then reboots into a
working UI, your modified application booted.

## If it fails

- **"Data check error" during "Reading…" (≈1 s, nothing flashes).** An integrity value is wrong —
  almost always `CUST_PIO.md5`, and most often a NUL byte in the digest. The unit is **untouched**;
  regenerate and retry. This failure is harmless.
- **It still boots and reaches Settings.** You are fine — re-flash the **unmodified** package the
  same way. There is no anti-rollback, so a correct stock re-flash undoes any build.
- **Flashed, and now it won't boot — or boots but never reaches Settings.** You **cannot re-flash
  your way out of this**: the update is launched from a menu you can no longer get to, and a stock
  stick left in during a bootloop does nothing, because the bootloader does not scan USB for a
  recovery image. There is no boot-retry fallback either — it loops rather than failing over. Go
  to [`RECOVERY.md`](RECOVERY.md): the UART A/B side-flip is a verified recovery on this model, and
  what it lands on is whatever is on the spare side (see "Which side did it write?" below).
- **Stuck on a black screen after a factory reset.** This is the OK-button lockout, not a brick.
  See [`SAFETY.md`](SAFETY.md) risk 2 and [`RECOVERY.md`](RECOVERY.md).

## Which side did it write?

Flashing was **observed to alternate between the two A/B sides**, so after a flash the *other*
side holds whatever you flashed before it. The mechanism is unconfirmed — see
[`FINDINGS.md`](FINDINGS.md) — but plan around the observation, because the alternative assumption
is the one that loses you a fallback. Two consequences:

- Your spare side is **not** a permanent factory-stock fallback, and the next flash overwrites it.
- To park stock on the spare side on purpose, flash **stock first, then your build**. That is the
  cheapest insurance against the lockout above, and it costs one extra flash.

Switching sides requires the UART console ([`RECOVERY.md`](RECOVERY.md)); there is no menu or
button shortcut.

## Rebuild / re-customize

```sh
# from repo root, under WSL; app_tree = unsquashfs'd spapp2 root
tools/repack.sh <stock CUST_PIO.BIN> <edited libinitial.so> <app_tree> dist/build
```

`repack.sh` regenerates all five integrity checks and writes `CUST_PIO.md5`. For just the timer,
`tools/patch.sh <ms>` produces a patched `libinitial.so` to feed in. Patches to `libcamera.so` or
`libcommon.so.1.0.0` must be made **in the app tree** before repacking, since `repack.sh` only
overlays `libinitial.so`.
