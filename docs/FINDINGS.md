# DMH-W3050NEX firmware — reverse-engineering findings

All offsets are into `CUST_PIO.BIN` (v.2_1.1.08, 157,204,480 bytes) unless noted.

## 1. Package / container format

`CUST_PIO.BIN` is a custom container with magic **`GEMINI`** at offset 0.

- `+0x06`: total size = `0x095EC000` (= file size).
- Two outer directory entries:
  - `@0xC0` **`ISP_UPDT.BIN`** — a 1 KB trailer at EOF (`off 0x095EBC00`, size 0x400).
    Stored MD5 tag `MD5SUM*ba263b0aae2b160aa63ad61c709b0363`.
  - `@0x400` **`PIO_ISP_image`** — a legacy **uImage** (`0x27051956` @ `0x420`,
    data size 799, CRC-protected) containing the U-Boot **init** script
    ("Init update script"). It sets up the USB/mmc source and then **`source`s** a
    larger update script loaded from the file.

### Inner partition table

128-byte entries starting at `0xC80`, stride `0x80`:

```
+0x00  name (32B, nul-padded; squashfs parts have a trailing '.')
+0x20  md5 hex string (32B)  = md5 of [f1+1024 , f1+1024+f2)
+0x44  f1  (u32)  file offset of the partition region (payload at f1+1024)
+0x48  f2  (u32)  payload size
+0x50  f4  (u32)  NAND partition slot size
```

Each partition region = **1024-byte sub-header** + payload. The stored MD5 covers the
payload only: `md5( file[f1+1024 : f1+1024+f2] )` — confirmed on `uboot2` and `spapp2`.

Partitions (slot "2"): `uboot2, ecos2, kernel2, rootfs2., opt2.(empty), spsdk2.,
spapp2., pq2, iop_car2, iop_sby2, tcon2, vi2, runtime_cfg2, isp_logo2, pat_logo2,
ver_info2, anm_logo2`. Full table: [`../analysis/partition_table.txt`](../analysis/partition_table.txt).

Payload formats: `uboot/ecos/kernel` = uImage (gzip; legacy, **CRC32 only, not signed**);
`rootfs./opt./spsdk./spapp.` = **SquashFS 4.0, LZO (lzo1x_999), 32 KB block**.

- `rootfs2.` = Linux userland (~53 MB) at `f1=0x00C2B000`.
- `spapp2.`  = the Qt application + plugins (~74 MB) at `f1=0x04184000`. **The caution
  screen lives here.**

## 2. The update / verify mechanism (the important part)

Beyond the small CRC-protected init uImage, the real work is done by **plain-text
U-Boot scripts stored in the trailer region (~`0x095CE000`+) and `source`d with no
signature or CRC check**. Two phases:

1. **Write phase** — for each partition: `nand erase.part`, then `fatload` the region
   from the USB file in **2 MB (`0x200000`) chunks** and `nand write`.
2. **Verify phase** — read each partition back from NAND in 2 MB chunks and compare
   each chunk's MD5 to a **hardcoded literal** (`if test "$md5sum_value" = <hex> ;`).

Chunk-MD5 counts per partition (see [`../analysis/verify_model.txt`](../analysis/verify_model.txt)):
`uboot2`=1, `ecos2`=2, `kernel2`=3, `rootfs2.`=2, `spsdk2.`=27, **`spapp2.`=37**,
small parts=1 each.

Each chunk literal = `md5( file[f1 + i*0x200000 : f1 + (i+1)*0x200000] )`, i.e. over the
**region including the 1024-byte sub-header in chunk 0**, read exactly as the write
phase `fatload`s it.

### Consequence for modification

- There is **no cryptographic signature** anywhere in the update path. ZDI's advisory
  on the sibling **DMH-WT7600NEX** ("update signing — insufficient verification of data
  authenticity") matches what we see here.
- The verify script is text and is **not** itself integrity-checked, so its MD5 literals
  can be rewritten in place (same length) and the updater will still accept the package.
- Therefore a modified `spapp2` is accepted by the updater **iff** we recompute: (a) the
  37 `spapp2` chunk literals in the verify script, and, for safety, (b) the `spapp2`
  entry MD5 in the GEMINI table (`@0xFA0`), plus (c) regenerate the PC-side
  `Navi.md5` / `CUST_PIO.md5`.

> CORRECTION (see *Hardware test #3/#4*): this early list is incomplete. There are more checks
> than the verify-script literals — a GEMINI image `MD5SUM` and the script-uImage CRC32s — and
> `CUST_PIO.md5` is **not** PC-side: the app checks it as a **salted MD5**
> (`md5("Techwinsz#*0825" + md5(image))`), a weak keyed check (a forgeable MAC, since the salt
> is hardcoded in the app). So "no cryptographic signature" holds in the strict public-key
> sense, but the image is authenticated by more than plain integrity.

### Open risk: runtime secure boot

The updater being MD5-only does **not** guarantee the SoC will *boot* a modified image.
U-Boot/BootROM may verify `kernel`/`rootfs`/`spapp` at runtime. No `dm-verity` was found
in the extracted rootfs and the kernel cmdline template shows no verity, which is
suggestive but **not conclusive**. This must be proven on hardware — ideally a test mule.

## 3. The caution screen

- Qt **Widgets** screen class `Ui_c20_004_startup_caution`, built in
  `spapp2:/app/technbwin/plugins/libinitial.so` (ARM Thumb-2, stripped, dynsym intact).
- Flow: `MainWidget::onShowInitCaution` → `new InitialWidget` → `show()`. Its
  `showEvent` arms a one-shot `QTimer`; `onTimeout` → stop → `caution_out` (dismiss).
  A tap path (`onCautionOked`) dismisses independently.
- **Duration = 7000 ms**, set by a single `MOVW r1, #7000` at **file offset `0x17e3e`**
  immediately before the only `QTimer::start(int)` call in the module.
- `7000` / `0x1b58` appears **exactly once** in the whole `.so`; it is the only
  `start(int)` site. Other timers (30000/5000/3000/8000 ms) are separate objects in
  `MainWindow`/`MainWidget` (Bluetooth, CarPlay/AndroidAuto checks, demo) and are
  unaffected.

### Patch

`MOVW r1,#imm` (Thumb-2 T3) at `0x17e3e`. Encoder + verification in
[`../tools/patch.sh`](../tools/patch.sh). Example built: **300 ms** →
`patches/libinitial.patched-300ms.so` (disassembles to `movw r1,#300`). A value of 0 is
possible but may flash for one frame; ~250–500 ms is a safe "instant".

## 4. Reproduce

```
# extract squashfs images from CUST_PIO.BIN
tools/extract.sh
# map the partition table
tools/parse.sh
# find the caution timer / confirm uniqueness
tools/findtimer.sh ; tools/uniq.sh
# build the patched .so
tools/patch.sh 300
# per-partition verify model
tools/verify2.sh
```

All run under WSL; see README for the invocation wrapper.

## Hardware test #1 — 2026-12-08 (rejected; cause found and fixed)

First real flash of the 0 ms build (old md5 `638dd29a…`) was **rejected by the
unit's post-flash data verification**. The stock image was unaffected (safe reject,
not a brick).

Root cause: the on-device verify re-hashes the flashed `spapp2` in 2 MB chunks
**starting at `f1+1024`** (the squashfs payload, after the 1024-byte sub-header),
but `tools/repack.sh` computed the 37 chunk literals starting at `f1`. So every
spapp2 chunk literal written into the update script was over the wrong bytes, and
the device's recomputed hashes disagreed → abort.

Proof of the correct scope: all 37 **original** 1.1.08 literals reproduce exactly
as `md5(orig, f1+1024 + i*0x200000)` (last chunk `0x1f7000`); none reproduce from
base `f1`. The GEMINI table md5 scope was already correct (`md5(f1+1024, f2)`).

Fix: `repack.sh` chunk base changed to `f1+HDR+i*CHUNK`. Rebuilt md5 =
`d202e52ba1e4d2790cc32045553b2d85` (all 37 literals re-verified against the patched
bytes, table md5 consistent).

> CORRECTION (see test #2): the claim here that the script "executed fully" was wrong.
> It never ran — it failed the uImage CRC at `source`, before any flashing. So the two
> partition/secure-boot questions were never actually reached on hardware.

## Hardware test #2 — 2026-12-08 (same error; REAL root cause found)

The chunk-base-corrected build (`d202e52b`) was flashed and hit the **identical** "data
error check". That ruled out the literals (the two builds differ in them, yet fail the
same), so a full byte-diff vs stock was done: the build differs from stock ONLY in the
spapp2 payload (~5 KB), the GEMINI table md5 field, and 3 chunk literals — no stray
corruption.

**Real cause: the "main update script" is a legacy uImage** (magic `0x27051956` @ file
offset `157092864`, type 6 = script, name "main update script"). The header's bootstrap
(a second small uImage @ `0x420`) does `source` on it, and U-Boot verifies the uImage
**header CRC32 (@0x04) and data CRC32 (@0x18)** before executing. Editing the chunk-md5
literals changed the script payload, so the stored data CRC (`0x63293b00`) no longer
matched → `source` rejected the script with a data error → **nothing was ever flashed**
(both prior attempts). The stock CRCs validate with the standard uImage scheme (header
CRC over the 64-byte header with the hcrc field zeroed; data CRC over `ih_size` payload
bytes), confirming the method.

Fix: after editing literals, recompute data CRC then header CRC (`tools/fix_script_uimage.py`,
now called by `repack.sh`). The GEMINI table md5 field (@0xFA0) is raw container metadata,
outside any uImage, so editing it broke no CRC. Rebuilt + fully re-validated build md5 =
`65ed63321e2af41e94cca760e135597d` (both uImages CRC-OK, all 37 spapp2 literals correct,
table md5 correct, diff vs stock = only the intended regions). Not re-flashed at this stage —
the next test found a further gate; the eventual working build is under *Hardware test #5*.

Note: because `source` rejected the script up front, the on-device partition md5 verify and
runtime secure-boot questions have NOT actually been exercised on hardware yet — this build
is the first that should get past `source`.

## Recovery architecture (2026-12-08, from stock U-Boot strings)

SoC is **Sunplus** ("sunplus usb slave isp ok flag"). `uboot0a` (the primary bootloader)
is never touched by an update, so there is always an untouched first-stage loader.
**Updates ping-pong between the two A/B sides**, so the spare side holds the image you
flashed *before* the current one — it is not a permanent factory-stock fallback, and the
next flash overwrites it. (An earlier revision of this document claimed the update "writes
ONLY the 2 side" and that side 1 is never touched; that was inferred from the update
script's `*2` partition names and is **wrong** — see "Which side does an update write?"
below.) Stock U-Boot (in uboot2, same codebase as uboot0a) contains, in order of how
app-independent they are:

1. **Bootloader USB recovery**: `fatload $isp_if $isp_dev 0x%x /ISPBOOOT.BIN 0x%x 0x%x`
   — U-Boot itself loads `/ISPBOOOT.BIN` from a USB/SD root. Runs from uboot0a, so it
   works even if `spapp2`/the app never boots. We do NOT currently have an ISPBOOOT.BIN
   for the W3050NEX (the normal package is CUST_PIO.BIN only; ISPBOOOT.BIN is a service
   recovery image). `bootdelaykey`/`bootdelaykey2` suggest a key-combo entry too.
2. **Boot-attempt fallback**: `isp_retry_cnt` persisted to NAND (`write isp_retry_cnt =
   %u to NAND`) + `kernel1`/`kernel2` selection — failed boots increment a counter and
   fall back to the other side. (Matches the AVH-4400NEX report of lockout only after
   *repeated* failed resume attempts — finite retry budget, so recover deliberately, do
   not blindly power-cycle.)
3. **A/B other side**: holds the *previously flashed* firmware - **updates ping-pong between
   the two sides** (hardware-observed over UART; see `RECOVERY.md`). `uboot0a` is never touched.
   *(Corrected 2026-12-13. This item previously claimed "side-1 untouched by the update",
   inferred from the package script's `*2` partition names - that inference was WRONG.)*
4. **USB-slave ISP** (Sunplus bootROM): PC-driven hardware reflash; last resort, may need
   a reset/pin trigger + tooling, but does not depend on NAND contents.

There is an `aes dec`+md5 path for the update script in the loader, but the plaintext
script executed on hardware test #1 (reached the per-partition verify), so that path did
not gate this firmware version.

### Which side does an update write? (verified 2026-12-13)

**Answer: it ping-pongs — but that rests on hardware observation, not on package code.**
Static analysis of the package *cannot* confirm it, and naively reading the update script
gives the **wrong** answer. What the code actually shows:

| Component | Evidence |
|---|---|
| `main_update_script` | Writes **only** `*2`-named partitions (`erase.part uboot2/kernel2/rootfs2./spapp2.`). Zero writes to any `*1` partition, zero writes to `nvm`, and **never sets `ota_uboot12`** (no `setenv`/`saveenv` for it anywhere in the BIN). |
| `uboot2` | Contains the string `ota_uboot12` with **16 literal-pool references — all reads**, every one loading it into `r0` and calling `getenv_ulong(name, default)` @`0xf19308` (which calls `getenv` @`0xf19290`, falling back to the default). Boot-side selection uses **static name pairs** (`kernel1`/`kernel2`, `runtime_cfg1`/`runtime_cfg2`, `ver_info1`/`ver_info2`, …), not `%d`-built names. **No write path.** |
| `rootfs2` | Ships `/sbin/fw_setenv`, `/sbin/fw_printenv`, `/etc/fw_env.config` (env at `/dev/mtd4`, `0x10000` bytes) — so Linux *can* write the selector — but contains **no `ota_uboot12` string** and no script that references it. |
| `spapp2` (app) | **No `ota_uboot12`, no `fw_setenv`.** |
| `ecos2`, `kernel2` | Compressed; no raw hits (not conclusive). |

So the component that *writes* `ota_uboot12` is **not in the CUST_PIO package**. The prime
suspect is **`uboot0a`** — the first-stage/ISP loader that actually executes a USB update. It
lives only on the device's NAND and is never shipped or overwritten by an update, which is
exactly why no packaged binary contains the write.

**The ping-pong itself is established by UART observation, and that evidence is solid:** the
brick recovery captured `printenv` showing `ota_uboot12=1` while the *freshly flashed* bad build
(`combined-v1`) was looping, and setting it to `2` booted the *previously* flashed good firmware
(`[do_bootsp] ota_uboot12 = 2`, `runtime_cfg2`). Subsequent bench flashes with UART attached were
likewise observed landing on alternating sides.

> **Practical consequence:** the "other side" is **not** a permanent factory-stock fallback — it
> holds whatever you flashed *before* the current image, and **the next flash overwrites it**. To
> deliberately park stock on the spare side, flash **stock first, then your build** (two flashes).

#### `nvm` is never reformatted on this unit

`nvm` is a single 48 MB yaffs2 partition **shared by both A/B sides**, and no update touches it.
On the NAND path `/etc/profile` mounts it with no fallback:

```sh
mount -t yaffs2 /dev/mtdblock$nvm_mtdid /media/flash/nvm     # NAND (this unit) - no fallback
```

The `mkfs` fallback that exists (`mount ext4 … || mkfs.ext2`) is on the **eMMC** branch only, which
this unit does not take. So there is **no code path that silently factory-resets the unit** — a
power loss cannot erase flash, and a failed mount does not reformat it.


Risk read: a modified `spapp2` passing the updater's MD5 verify but then refusing to BOOT
is unlikely — the package carries no runtime signatures (MD5s are used only by the
updater), `spapp2` is the application squashfs mounted by an already-booted Linux, and our
change is one 4-byte timer literal in an otherwise bit-reproduced image. If it did fail,
layers 2-4 above (all in untouched code) make no-disassembly recovery likely, though not
guaranteed.

## Hardware test #3 — 2026-12-08 (SAME error; the ACTUAL top-level gate found)

The uImage-CRC-fixed build (`65ed6332`) ALSO failed with the identical "data error
check". Three identical failures regardless of internal fixes pointed to one top-level
check we never updated. Dumping the GEMINI header revealed it:

**The GEMINI header carries an embedded `MD5SUM` field** (tag "MD5SUM" at file offset
0xE0; 32 ASCII hex chars at 0xEA). Stock = `ba263b0aae2b160aa63ad61c709b0363`. Its scope
is **`md5(CUST_PIO.BIN[0x400:EOF])`** — the entire image after the 1 KB GEMINI header
(verified: stock value reproduces exactly; the field itself is in [0,0x400) so it is not
self-referential). `uboot0a`'s GEMINI parser checks this **before running any update
script**, so it gated every build:

  - test #1 (638dd29a), test #2 (d202e52b), test #3 (65ed6332): all had a stale MD5SUM for
    a changed body → rejected up front. The chunk-base bug (#1) and script-uImage CRC bug
    (#2) were real but **downstream** of this gate and never actually reached on hardware.

Fix: recompute this md5 LAST, after every other edit (`tools/fix_gemini_md5.py`, now the
final step in `repack.sh`). There are only two `MD5SUM` tags in the image: this one, and a
second at ~48243062 that is **internal to the unmodified `spsdk2` partition** (a nested
GEMINI/PACK_BIN structure) — intact because `spsdk2` is byte-identical to stock. The other
8 "GEMINI" strings are data inside partitions, not integrity containers.

Full verification chain (order the device applies, all now satisfied):
  1. GEMINI `MD5SUM` = md5(image[0x400:EOF])           <- was THE blocker
  2. init bootstrap uImage CRC (header+data)
  3. "main update script" uImage CRC (header+data)
  4. per-partition read-back md5 vs inline script literals (spapp2: 37 chunks @ f1+1024)
  (GEMINI table md5 @0xFA0 is container metadata; spsdk2-internal MD5SUM unchanged)

Rebuilt + fully re-validated build md5 = `6c75f16b33735fe8f053f24c8bd8fdaf` (ALL GATES
PASS; diff vs stock = only the intended fields). This was the first build to pass `uboot0a`'s
GEMINI check — flashing it next (test #4) got past the bootloader stage and exposed one more,
app-side gate; with that fixed it is the build that finally succeeds under *Hardware test #5*.

## Hardware test #4 — 2026-12-08 (SAME error; the REAL gate was app-side all along)

The GEMINI-MD5SUM-fixed build (`6c75f16b`) ALSO failed "data check error" in ~1 second
during "Reading...", never showing a version or progress. That timing is far too fast to
hash/flash — so the failing check is in the APP, before it ever reboots to the bootloader.
All my earlier fixes (chunk base, uImage CRC, GEMINI MD5SUM) are bootloader/flash-stage,
i.e. DOWNSTREAM; they were never reached. The app rejected every build up front.

Found by extracting spapp2 and disassembling `technbwin/plugins/libmcuupdate.so`. The USB
firmware update is handled by `mcuupdate::MainWidget`. `onReading()` runs, in order:

  1. isVersionDown()      - same-version 1.1.08 is NOT a downgrade -> passes
  2. checkSignature()     - NOT crypto: verifies the file id == "PIO_ISP_image" and the
                            version starts with "PIO_WS02" (vs known PIO_WS02_1.1.00/04...).
                            We never change those strings -> passes.
  3. **checkMd5sum()**    - THE gate we kept failing. Shows "md5sum error" (surfaced as
                            "data check error").
  4. checkVersion()       - reached only after md5 passes; same-version expected to pass.

**checkMd5sum() algorithm** (verified against the stock 1.1.08 value, exact match):

    expected = md5( "Techwinsz#*0825" + QString(md5(CUST_PIO.BIN)) ).toHex()

i.e. it hashes the WHOLE CUST_PIO.BIN (4 KB chunks), prepends the salt string
`Techwinsz#*0825` to the 16 raw md5 bytes (as a Qt QString; Python
`bytes.decode('utf-8','replace')` reproduces Qt fromUtf8 for this input), md5s that, and
compares the hex to the contents of **CUST_PIO.md5** on the stick. Stock pair:
md5(stock BIN)=`50045f9b...` -> CUST_PIO.md5=`5d7eef0f...` (reproduced exactly).

So `CUST_PIO.md5` is NOT a plain file hash (why no range ever matched) and NOT PC-side only
-- it is the device's primary update gate. All 4 builds shipped the stock `5d7eef0f` while
the BIN changed, so every one failed `checkMd5sum`.

Fix: `tools/gen_cust_md5.py` regenerates it from the final BIN; `repack.sh` now calls it
(replacing the stale copy-forward). For the current build (BIN md5 `6c75f16b...`):
**CUST_PIO.md5 = `a45ca414e1d68da7e78b58dd5e18384d`**. Stick updated.

Corrected app-side + bootloader verification chain (all now satisfied):
  APP:  checkSignature (id/version strings) -> checkMd5sum (salted md5 vs CUST_PIO.md5)
        -> checkVersion
  BOOT: GEMINI MD5SUM[0x400:EOF] -> init+main script uImage CRCs -> per-partition md5 literals

This is the first build expected to pass the APP gate and actually begin flashing. Still
untested past this point (checkVersion, then the bootloader stage, then runtime boot).

## Hardware test #5 — 2026-12-08 (SUCCESS)

Build with the corrected `CUST_PIO.md5` (`a45ca414...`, salted scheme) flashed on the first
try: update reached the progress bar, completed, prompted to remove the stick, the unit
rebooted normally, and the startup CAUTION screen now blinks for ~one frame instead of ~7 s.

This clears the whole chain end-to-end and answers the last open question: **there is NO
runtime secure boot** on `spapp2` — the modified application partition boots fine. Confirmed
the flashed build carries the 0 ms timer (`libinitial.so` md5 `0d8bc59b` =
`patches/libinitial.patched-0ms.so`; `movw r1,#0` at 0x17e3e).

Working recipe (all four gate-fixes required, in repack.sh): spapp2 chunk literals @ f1+1024
→ GEMINI table md5 → script-uImage CRC → GEMINI MD5SUM → CUST_PIO.md5 (salted). Final:
BIN `6c75f16b...`, CUST_PIO.md5 `a45ca414...`.

Note on "briefly shows then clears": 0 ms still paints one frame before the QTimer fires.
To suppress the frame entirely would require dismissing in showEvent (skip the timer) — more
invasive; not done. A 300 ms build also exists (`patches/libinitial.patched-300ms.so`).

## Hardware tests #6/#7 — 2026-12-09 (caution-screen customization)

With a flashable image proven, the caution screen was customized further. Two findings.

**The warning text comes from the custom Translator, not uic.** The caution page
`c20_004_startup_caution` has a solid dark background (`Bkg_0106_background`, stylesheet
`background-color: rgb(7,0,0)`, not an image), warning `QLabel`s, and an OK `cm::TextButton`.
The uic-generated `Ui_c20_004_startup_caution::retranslateUi(QWidget*)` only sets *designer
placeholder* text — NOPing it changes nothing visible (test #6 still showed the warning).
The real text is set at runtime by **`initial::InitialWidget::retranslateUi()`** (@0x1735c),
which does `setCurrentWidget(caution page)`, palette/font, then `Translator::translate(int)`
(custom translator, integer IDs 722, 35, …) → `QLabel::setText` ×2 (title + multi-line body)
and `cm::TextButton::setText` (OK button).

- Blank the text: NOP the two `QLabel::setText` calls (@0x17442, @0x1752c → `f3af8000`).
- Hide the button (remove its grey outline): replace `cm::TextButton::setText` (@0x175ac) with
  `QWidget::hide()` (`blx 0x15108`, bytes `fdf7aced`; `r0`=button already set). This also drops
  the button's tap-to-dismiss, so the page is timer-only — fine at 0 ms. Full details and the
  version caveat are in [CUSTOMIZE.md](CUSTOMIZE.md).

**CUST_PIO.md5 gotcha: Qt5 `fromUtf8` ≠ Python `decode('utf-8','replace')`.** The salted hash
turns the raw 16 md5 bytes into a `QString` (`fromUtf8`) before the second md5. On an invalid
multibyte sequence (a lead byte + a valid continuation + a non-continuation, e.g. `e8 90 6a`),
Qt5 emits `U+FFFD`, consumes only the **lead** byte, and reprocesses the continuation it peeked
(→ two `U+FFFD`); Python's maximal-subpart rule emits one. Three builds in a row had no such
pattern (Python matched Qt by luck, flashed OK); the fourth (`50b804e8`) hit `e8 90 6a` and was
rejected ("data check error"). `tools/gen_cust_md5.py` now uses a faithful Qt5 decoder that
reproduces all known-good pairs. (`tools/thumb_blx.py` encodes the `hide()` call; it
self-validates against real calls in the binary.)

**Result:** the "fully black" build (`libinitial.patched-0ms-blank3.so`: 0 ms + text blanked +
button hidden) flashed and the startup caution is a single black frame — no text, no button.
BIN md5 `1678ab5432bcb9c94f619ffb2c76ce65`, `CUST_PIO.md5` `a97ca1aa24564eb4a5bb4ba20c456014`.
