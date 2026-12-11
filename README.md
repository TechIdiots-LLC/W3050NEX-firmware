# Pioneer DMH-W3050NEX firmware project

Reverse-engineering and modification work for the Pioneer **DMH-W3050NEX** head unit
(shared platform with **DMH-W3000NEX** and **DMH-2000NEX**).

Primary goal: shorten/remove the **startup "CAUTION" screen**, which has no menu
setting. Along the way this repo documents the firmware package format, the update
mechanism, and how the device verifies an update — none of which Pioneer publishes.

> ⚠️ **Flashing modified firmware can permanently brick the unit.** Read
> [`docs/SAFETY.md`](docs/SAFETY.md) before doing anything with a real radio. The build
> described here has been flashed successfully on a DMH-W3050NEX, but a bad *rebuild* can
> still produce an image the unit rejects or won't boot — keep the untouched stock package
> on a separate stick, and prove new builds on a spare unit where you can.
>
> **Use at your own risk.** Everything here is provided as-is, with no warranty (see
> [`LICENSE`](LICENSE)). You are solely responsible for what you flash to your own hardware;
> the authors are not liable for any damage, including a bricked device.

## Target / known-good facts

| Item | Value |
|------|-------|
| Models | DMH-W3050NEX, DMH-W3000NEX, DMH-2000NEX |
| Latest firmware | **v.2_1.1.08** (SOC `PIO_WS02_1.1.08`), binary dated 2026-07-21 |
| Package | `CUST_PIO.BIN` (157,204,480 bytes) inside the official ZIP |
| SoC/userland | ARM 32-bit (armhf, Thumb-2), Linux + eCos dual-core; Qt UI |
| Update path | USB stick (FAT32), `update/` folder at root, radio firmware-update menu |
| Signed? | **No public-key signature.** Mostly MD5/CRC32 integrity — but `CUST_PIO.md5` is a **salted (keyed) MD5**, a weak MAC. Its salt is hardcoded in the app, so it's recoverable, not real signing (see findings) |

## What's established (see [`docs/FINDINGS.md`](docs/FINDINGS.md))

- The caution screen is a Qt widget `c20_004_startup_caution` in
  `spapp2:/app/technbwin/plugins/libinitial.so`.
- Its duration is a single **7000 ms** one-shot `QTimer`, armed in
  `InitialWidget::showEvent` (file offset `0x17e3e` in that `.so`). The value `7000`
  is used **nowhere else**; the timer fires `onTimeout` → `caution_out` (auto-dismiss).
- A one-instruction patch changes the delay. A verified **300 ms** build is in
  [`patches/`](patches/).
- The update is **MD5-integrity only**. The device flashes each partition, reads it
  back from NAND in 2 MB chunks, and compares each chunk's MD5 to a **literal in a
  plain-text update script that is sourced without any signature/CRC check**. That
  means a repacker that fixes those MD5 literals will be accepted by the updater.
- **Unresolved:** whether the SoC/u-boot enforces secure boot at *runtime* (so a
  modified `spapp2` would flash but refuse to boot). Not yet determined; this is the
  main open risk.

## Layout

```
tools/      analysis + build scripts (bash; run under WSL Ubuntu)
analysis/   extracted data: partition table, update scripts, disassembly, verify model
patches/    original + patched libinitial.so
docs/       FINDINGS.md (full RE write-up), CUSTOMIZE.md, FLASHING.md,
            SAFETY.md (brick risk), RECOVERY.md (brick post-mortem + UART console)
dist/       built/flashable artifacts (git-ignored; not produced yet)
```

Large vendor blobs (the official ZIP, `CUST_PIO.BIN`, extracted squashfs) are
**git-ignored** — see `.gitignore`. Keep the official package elsewhere; `docs/FINDINGS.md`
records its exact version and checksums.

## Toolchain

Analysis runs in WSL (Ubuntu 24.04): `unsquashfs` (squashfs-tools), `binutils-multiarch`
(ARM `objdump`), `xxd`, `dd`, `md5sum`. From Windows, invoke with
`MSYS_NO_PATHCONV=1 wsl -u root -- bash <script>` and pass `/mnt/c/...` paths.

## Status

**Working and flashed on hardware (Dec 2026).** The startup CAUTION screen has been fully
customized on a real DMH-W3050NEX running v1.1.08: the warning now shows as a **completely
black screen for a single frame** instead of ~7 seconds — the auto-dismiss timer is set to
0 ms, the warning text is blanked, and the OK button is hidden. The update flashed normally
(progress bar → reboot → working UI), which also proves there is **no runtime secure boot**
on the `spapp2` application partition.

### A later multi-patch build bricked a unit — recovered over UART

A separate `combined-v1` build — which stacked driving-restriction and camera patches on top of
the caution customization — flashed cleanly but **bootloops**. Static RE pinned the cause on the
`getRestrictionState()→return 0` patch (forcing all driving restrictions off globally, a state
the app's init path can't tolerate). It **does not self-heal** (there is no boot-retry counter),
but it was **recovered over the on-board UART console with no reflash**: interrupt U-Boot, flip the
A/B boot selector (`ota_uboot12`) to the side that still held good firmware, `saveenv`,
power-cycle. See [`docs/RECOVERY.md`](docs/RECOVERY.md) for the confirmed procedure, the UART
console pinout, the recovery decision tree, and bench-power notes. **Lesson: one patch per flash,
proven on a mule** — never batch behavioural patches onto a daily driver. The caution-only builds
(`-0ms-blank2/3`) are unaffected and boot fine.

### The hard part: five integrity checks

The package is not cryptographically signed, but the unit verifies it in five places and
**every one must be regenerated** or the update is rejected before it flashes. In the order
the device applies them (app first, then bootloader):

1. **`CUST_PIO.md5`** — app-side gate (`mcuupdate::checkMd5sum`). A *salted* hash:
   `md5("Techwinsz#*0825" + QString(md5(CUST_PIO.BIN)))`. The `QString()` step is Qt5
   `fromUtf8`, which is **not** the same as Python's `decode('utf-8','replace')` on some
   bytes — `tools/gen_cust_md5.py` reproduces Qt exactly. A wrong value gives "data check
   error" during "Reading…". (`checkSignature` is just a `PIO_ISP_image`/`PIO_WS02`
   version-string check and passes unchanged.)
2. **GEMINI `MD5SUM`** = `md5(image[0x400:EOF])` at header offset `0xEA` — `fix_gemini_md5.py`.
3. **"main update script" uImage CRC32** (header + data) — `fix_script_uimage.py`.
4. **37 `spapp2` chunk MD5 literals**, measured from `f1+1024` (not `f1`) — in `repack.sh`.
5. **GEMINI partition-table MD5** for `spapp2` at `0xFA0` — in `repack.sh`.

`tools/repack.sh` runs all of these in the correct order.

### Caution-screen customization

Three independent edits to `spapp2:/technbwin/plugins/libinitial.so`, documented with exact
offsets in [`docs/CUSTOMIZE.md`](docs/CUSTOMIZE.md):

- **Timer** — `MOVW r1,#7000` → any value (`0` = instant). `tools/patch.sh`.
- **Blank the warning text** — NOP the two `InitialWidget::retranslateUi` `setText` calls.
- **Hide the OK button** — replace its `setText` with `QWidget::hide()`.

Built variants live in `patches/` (`libinitial.patched-0ms`, `-300ms`, `-0ms-blank2`,
`-0ms-blank3`). The flashed "fully black" build uses `-0ms-blank3`.

The full teardown and the four failed attempts that uncovered each gate are in
[`docs/FINDINGS.md`](docs/FINDINGS.md). Before flashing anything, read
[`docs/FLASHING.md`](docs/FLASHING.md) and [`docs/SAFETY.md`](docs/SAFETY.md), and keep the
untouched stock 1.1.08 package as a re-flash baseline.

## License

The original work in this repository — the scripts in `tools/` and the documentation in
`docs/` — is released under the [MIT License](LICENSE).

This project is **not affiliated with or endorsed by Pioneer.** It documents
reverse-engineering of firmware the device owner already possesses, for interoperability and
personal customization. No Pioneer firmware, or code derived from it, is included or
distributed here: the tools operate on a `CUST_PIO.BIN` that you supply yourself.
