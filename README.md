# Pioneer DMH-W3050NEX firmware project

Reverse-engineering and modification notes for the Pioneer **DMH-W3050NEX** head unit (shared
platform with **DMH-W3000NEX** and **DMH-2000NEX**).

The original goal was to shorten or remove the **startup "CAUTION" screen**, which has no menu
setting. Along the way this repo documents the firmware package format, the update mechanism, and
how the device verifies an update — none of which Pioneer publishes.

> ⚠️ **Flashing modified firmware can permanently brick the unit.** Read
> [`docs/SAFETY.md`](docs/SAFETY.md) before doing anything with a real radio. One unit in this
> project was bricked and recovered only over its on-board serial console; another was locked out of
> its own setup flow by a one-byte cosmetic patch. Both incidents are documented.
>
> **Use at your own risk.** Everything here is provided as-is with no warranty (see
> [`LICENSE`](LICENSE)). You are solely responsible for what you flash to your own hardware.

## There are no downloads here, on purpose

This repository contains **documentation and scripts only**. No Pioneer firmware, and nothing
derived from it — no built `CUST_PIO.BIN`, no patched `.so` files — is published here or in
releases. The tools operate on a package **you** download from Pioneer yourself.

That is a deliberate choice, not an oversight:

- **Copyright.** A modified `CUST_PIO.BIN` is ~157 MB of Pioneer's firmware with a few of our
  bytes in it — a derivative work of a file obtained under their licence terms. Publishing it
  would be straightforward unlicensed redistribution.
- **Safety.** Some patches documented here defeat a parking-brake interlock. Explaining how to do
  that to someone working on their own vehicle is a very different act from handing out a
  ready-to-flash image that does it.
- **Correctness.** Every offset changes between firmware versions and models. A prebuilt binary
  invites blind flashing onto a base version it was never built for. Forcing you to derive the
  values from your own file is a genuine safety check, not a formality.

The useful part is reproducible anyway: **a complete build is about 20 changed bytes.**
[`docs/DERIVING.md`](docs/DERIVING.md) shows how to find every one of them — including how to
recover the `CUST_PIO.md5` salt from the app yourself — so you never have to trust a number in
this repo.

## Start here

| If you want to… | Read |
|---|---|
| Understand the risks first (**do this**) | [`docs/SAFETY.md`](docs/SAFETY.md) |
| Find every offset on **your** firmware | [`docs/DERIVING.md`](docs/DERIVING.md) |
| Know what to change, and the one dangerous choice | [`docs/CUSTOMIZE.md`](docs/CUSTOMIZE.md) |
| Build and flash it | [`docs/FLASHING.md`](docs/FLASHING.md) |
| Get out of trouble | [`docs/RECOVERY.md`](docs/RECOVERY.md) |
| Read the full teardown | [`docs/FINDINGS.md`](docs/FINDINGS.md) |

## Target / known-good facts

| Item | Value |
|------|-------|
| Models | DMH-W3050NEX, DMH-W3000NEX, DMH-2000NEX |
| Firmware analysed | **v.2_1.1.08** (SOC `PIO_WS02_1.1.08`), binary dated 2026-07-21 |
| Package | `CUST_PIO.BIN` (157,204,480 bytes) inside the official ZIP |
| SoC/userland | Sunplus Gemini SPHE8368; ARM 32-bit (armhf, Thumb-2), Linux 4.9 + eCos; Qt 5.3 UI |
| Update path | USB stick (FAT32), `update/` folder at root, radio firmware-update menu |
| Signed? | **No public-key signature.** MD5/CRC32 integrity, plus one *salted* MD5 (`CUST_PIO.md5`) — a weak MAC whose salt is hardcoded in the app, so it is recoverable |

## What's established

- The caution screen is a Qt widget `c20_004_startup_caution` in
  `spapp2:/technbwin/plugins/libinitial.so`, and its duration is a single **7000 ms** one-shot
  `QTimer` armed in `InitialWidget::showEvent`. A one-instruction patch changes it.
- The text you see is **not** set by the uic-generated `retranslateUi` — that one only holds
  designer placeholders. The runtime setter is `initial::InitialWidget::retranslateUi()`.
- There is **no runtime secure boot** on the `spapp2` application partition: a modified
  application flashes and boots normally. (This was the main open risk; flashing settled it.)
- The unit verifies an update in **five** places, and all five must be regenerated. In the order
  the device applies them:
  1. **`CUST_PIO.md5`** — app-side gate, a salted hash
     `md5(salt + QString(md5(CUST_PIO.BIN)))`. The `QString` step is Qt5 `fromUtf8`, which is
     **not** Python's `decode('utf-8','replace')` on some byte sequences, and a `0x00` in the
     digest truncates it outright. `tools/gen_cust_md5.py` handles both.
  2. **GEMINI `MD5SUM`** = `md5(image[0x400:EOF])` at `0xEA` — `fix_gemini_md5.py`.
  3. **Update-script uImage CRC32s** (header + data) — `fix_script_uimage.py`.
  4. **37 `spapp2` chunk MD5 literals**, measured from `f1+1024` (not `f1`) — in `repack.sh`.
  5. **GEMINI partition-table MD5** for `spapp2` — in `repack.sh`.

  `tools/repack.sh` runs all of these in the correct order.
- **Flashing was observed to alternate between the two A/B sides**, so the spare side holds
  whatever you flashed *before* the current image and the next flash overwrites it — it is **not**
  a permanent stock fallback. The *mechanism* is unconfirmed: the package never sets the selector
  and `uboot2` only reads it, so this rests on hardware observation rather than on code we could
  read. See [`docs/FINDINGS.md`](docs/FINDINGS.md) "Which side does an update write?" for what was
  and wasn't verified, including why the update script's `*2` partition names are misleading.
- `/media/flash/nvm` (settings, and the "setup completed" flag) is **one partition shared by both
  sides**, is never touched by an update, and is **never auto-reformatted** on this unit. No power
  loss or failed mount can silently factory-reset it.

## Status

**Working and in daily use (Dec 2026).** The startup CAUTION screen shows as a single black frame
instead of ~7 seconds; the reverse guide lines are thicker; the parking-gated menus are reachable.
The whole build is **20 changed bytes** across three libraries — see
[`docs/CUSTOMIZE.md`](docs/CUSTOMIZE.md) for the table.

Two incidents shaped the current guidance, and both are written up rather than quietly fixed:

- **A multi-patch build bricked a unit.** `combined-v1` stacked driving-restriction and camera
  patches on the caution mod; it flashed cleanly and then bootlooped. Cause: patching
  `getRestrictionState()` to return 0. It does not self-heal — there is no boot-retry counter —
  but it was **recovered over the on-board UART with no reflash** by flipping the A/B selector
  `ota_uboot12`. [`docs/RECOVERY.md`](docs/RECOVERY.md) has the verified pinout and commands.
  *Lesson: one patch per flash, proven on a mule.*
- **A cosmetic patch caused a setup lockout.** Hiding the caution OK button is harmless on a normal
  boot, but a **factory reset** shows the same disclaimer with **no timer** and waits for a tap
  that can never happen — and since the firmware update is launched from Settings, that also
  removes the normal way back. Use the `nop.w` variant instead
  ([`docs/CUSTOMIZE.md`](docs/CUSTOMIZE.md) §3).

Reverse-guideline **auto-show was attempted and abandoned**: it is not reachable by static patching
on this unit, and two attempts crashed it. The investigation is preserved as an appendix in
`CUSTOMIZE.md` so nobody repeats it.

## Layout

```
docs/       SAFETY, DERIVING (how to find your own offsets), CUSTOMIZE (what to change),
            FLASHING, RECOVERY (brick post-mortem + verified UART console), FINDINGS (teardown)
tools/      analysis + build scripts (bash/python; run under WSL Ubuntu)
ondevice/   small programs run on the unit itself for probing
dist/       your build output (git-ignored)
```

Vendor blobs (the official ZIP, `CUST_PIO.BIN`, extracted filesystems, disassembly) are
**git-ignored** by design — see [`.gitignore`](.gitignore), which explains what is excluded and why.

## Toolchain

Analysis runs in WSL (Ubuntu 24.04): `squashfs-tools`, `binutils-multiarch` (ARM `objdump`),
`xxd`, `dd`, `md5sum`, `python3`. From Windows, invoke with
`MSYS_NO_PATHCONV=1 wsl -u root -- bash <script>` and pass `/mnt/c/...` paths.

## License

The original work in this repository — the scripts in `tools/` and the documentation in `docs/` —
is released under the [MIT License](LICENSE).

This project is **not affiliated with or endorsed by Pioneer.** It documents reverse-engineering of
firmware the device owner already possesses, for interoperability and personal customization.
