# Recovery — the `combined-v1` brick and what we learned

This is the hands-on companion to the "Recovery architecture" section of
[`FINDINGS.md`](FINDINGS.md) (which derives the boot/recovery chain from the stock U-Boot
strings) and to [`SAFETY.md`](SAFETY.md). It records a **real brick** of a DMH-W3050NEX, every
recovery path we evaluated, and the on-board **UART serial-console location** found from board
photos — the one deterministic, model-correct recovery path for this unit.

> Status: **RECOVERED (2026-12-10) — in software, via UART, with no reflash.** The brick was fixed
> by flipping the A/B boot side at the U-Boot console (the bad build was on one side; the other
> still held good firmware). The UART pinout below is **verified by a real connection** (console at
> 921600 8N1; full boot log captured; commands issued). See **"Confirmed recovery"** below.
> Everything is at your own risk (see `SAFETY.md`).

---

## TL;DR

- **What bricked it:** `combined-v1` (BIN md5 `b94c9b4b8059ad5917243e8b564a73b5`). It flashed
  cleanly but **bootloops**. Root cause (static RE): the `getRestrictionState()→return 0` patch
  in `libcommon.so`. **Never flash `combined-v1`.**
- **The caution-screen-only builds are fine.** `blank2` (`50b804e8`) was flashed and booted;
  `caution-blank3-current` (`1678ab54`) is its refined sibling and contains **none** of the
  restriction/parking patches that caused the brick.
- **No automatic recovery on this unit.** There is **no boot-retry counter** in the environment,
  so it just boots whatever the A/B selector says — forever. It never self-heals; you recover it
  **by hand**.
- **✅ What worked here (no reflash):** UART into U-Boot → flip the A/B selector env var
  `ota_uboot12` to the good side → `saveenv` → power-cycle. See **"Confirmed recovery"** below.
- **Recovery options, best to worst:** (0) **UART A/B side-flip** — what worked, if the other side
  still holds good firmware; (1) menu re-flash *if* the app still reaches Settings; (2) **UART**
  reflash of the app partition from USB; (3) a genuine `PIO_WS02` `ISPBOOOT.BIN` forced-update
  (does not appear to exist publicly); (4) SPI-NAND programmer; (5) replace the unit.

---

## What bricked it (post-mortem)

`combined-v1` stacked four behavioural patches on top of the safe `caution-blank3` build:

| Patch | Where | Verdict |
|---|---|---|
| `getRestrictionState()` → `movs r0,#0; bx lr` (return 0 = nothing restricted) | `libcommon.so.1.0.0` @0x5f020 | **Lead crash suspect** |
| `parkingState()` → `movs r0,#2` (always "parked") | `libmcuservice.so.1.0.0` @0x1b00c | Largely inert (bypassed by the live `parkingChanged` signal) |
| Reverse guideline default-on (NOP a `bhi`) | `libcamera.so` showEvent @0x1517e | Reverse-only, safe |
| Thicken guideline pen width 3→5 | `libcamera.so` drawLine @0x16244 | Reverse-only, safe |

All four were verified **byte-exact and execution-safe** (clean 2-instruction stubs, delta-0
offsets). The bootloop is therefore a **semantic** effect, not a bad byte. The two camera
patches don't run at boot, so the culprit is one of the init-time patches. The T4 constructor
only *caches* both values, so it doesn't fault in the constructor — the crash is downstream of
forcing "all driving restrictions off globally," a state the factory state-machine never
produces and which is read by every AA/CarPlay/WebLink/USB-video subsystem during init
(including the boot-time `weblink::MainWidget`).

**Lesson:** this was four patches flashed at once onto a daily driver with no spare. Add **one
patch per flash** and prove each on a **test mule** first (`SAFETY.md`).

---

## Symptoms of this specific brick

1. Pioneer splash → brief blank caution page → reboot.
2. Repeats ~3 times, then **hangs on the Pioneer splash** (a hang, not a USB-recovery wait).
3. The **RESET** pinhole (top-left of the front bezel, above the power button; manual p.9) just
   restarts the loop.
4. A stock `update/CUST_PIO.BIN` stick inserted during the hang does **nothing** — the
   bootloader does not auto-scan/process a recovery file.

## Why the automatic fallbacks don't save you

The platform has a full **A/B partition scheme** (a complete side 1 and side 2), selected by the
U-Boot env variable **`ota_uboot12`** (value `1` or `2`), read by `do_bootsp` at boot. But:

- **There is no boot-retry counter.** `printenv` shows no `isp_retry_cnt` (or equivalent) — the
  loader simply boots whatever `ota_uboot12` points at, every power-up, with no fall-back to the
  other side. So when the selected side is bad, it loops forever.
- There is **no** blind "insert USB and wait" consumer recovery — the bootloader does not scan
  for `ISPBOOOT.BIN` unless explicitly told to (menu, key-combo, or console).

So "power-cycle and hope" is not a recovery. The fix is to **flip `ota_uboot12` yourself** at the
console (below) — the manual version of the A/B fallback the loader never does on its own.

---

## UART serial console — the deterministic recovery path

This unit exposes a **labeled debug header** on the mainboard (board marking `TM022F2312N3`;
SoC = Sunplus **Gemini** SPHE8368; companion MCU = ST). The bootloop itself is good news for
UART: the boot ROM → xBoot → U-Boot chain is clearly alive (it reaches the app and the app
crashes), so a serial console can interrupt U-Boot and either **flip the A/B boot side** (what
fixed this unit) or reflash the app partition — model-correct, no gamble.

### The header

Take the top cover off and the whole mainboard is exposed — no shielding to remove, no need to
unplug the display. The board marking is `TM022F2312N3` (visible at the left of the overview
below), and the debug pads are the small two-column cluster just right of the display-flex
connector, roughly in the middle of the board:

![DMH-W3050NEX mainboard, top cover removed — the UART debug pads are the two-column cluster just right of the display FFC connector](images/board-overview.jpg)

A cluster of silkscreen-labeled pads next to the display-flex (FFC) connector, right-of-centre
on the board. Two UARTs are broken out. The photo below is from the actual unit (rotated so the
silkscreen reads upright):

![DMH-W3050NEX UART debug header — use S_TX / S_RX / GND for the SoC console](images/uart-header.jpg)

Layout (two columns of pads):

```
 GND  o   o  3V3
M_DAT o   o
M_CLK o   o
 M_TX o   o  S_TX
 M_RX o   o  S_RX
```

- **`S_*` = the System SoC** (Sunplus Gemini) — runs U-Boot + the OS + the app. **This is the
  console we want: `S_TX`, `S_RX`, and a `GND`.**
- **`M_*` = the MCU** (ST companion: power sequencing, keys). Not the main console.
- **`3V3`** = 3.3 V rail — **do not connect anything here.**
- On this board `GND` is the **top-left** pad; `S_TX` / `S_RX` are the **lower two on the
  right**. Always go by the silkscreen next to each pad, not by position.

> **Verified:** a 3.3 V adapter on `S_TX`/`S_RX`/`GND` at **921600 8N1** gave a clean boot log and
> a working console. If you get no output, swap `S_TX`/`S_RX` (harmless). Confirm with a meter:
> `GND`=0 V, `3V3`=3.3 V, `S_TX` idles ~3.3 V and **flickers at power-on** (that's the boot log).

### Adapter and wiring

- **3.3 V USB-to-TTL adapter** (CP2102, CP2102N, or FT232RL with its jumper set to **3.3 V**).
  Never 5 V — it can damage the SoC RX pin. `3V3` on the header confirms 3.3 V logic.
  **A "3.3 V" power pin does not guarantee 3.3 V *logic*** (some FT232 clones only switch the
  power pin): before connecting, power the adapter from USB alone and measure its **`TXD`→`GND`
  at idle = ~3.3 V, not ~5 V**. A plain CP2102 board is 3.3 V logic by design; a selectable-level
  adapter (e.g. DSD TECH SH-U07A) must have its jumper on **3.3 V**.

  ![The adapter's voltage selector with the jumper seated on 3V3 — the position it must be in before the adapter goes near the board](images/uart-adapter-3v3.jpg)

  On the adapter used here the jumper block selects between `1V8`, `2V5`, `3V3` and `5V0`; above
  it is shown on **`3V3`**, which is where it has to be. The silkscreen also names the pins
  (`GND`, `TXD`, `RXD`, `VCC`). Check with a meter anyway — measure the adapter's own `TXD`→`GND`
  at idle before connecting, and expect ~3.3 V.
- Phase 1 (capture the log — receive only, safest, two wires):
  - `S_TX` → adapter **RX**
  - `GND` → adapter **GND** (shared ground is mandatory: the unit is powered by the harness,
    the adapter by USB)
  - Leave adapter **TX and VCC disconnected.**
- Phase 2 (type commands): also wire adapter **TX** → `S_RX`.
- **No soldering is needed.** The pads are plated through-holes, so a clipped component lead — a
  resistor leg is ideal — pushed into a jumper's Dupont socket and bent into the hole makes a
  perfectly good contact by friction alone. It is quicker than soldering, it cannot lift a pad,
  and it leaves no trace on the board afterwards. Hand-held probes are the thing to avoid: those
  drop out at exactly the wrong moment, whereas a seated lead stays put.
- Once the leads are in, **don't move the board.** It is a friction fit, not a joint.

Three wires is all it takes. These two shots are the same link from both ends, so each colour can
be followed straight through — the adapter's case silkscreen names its pins, and only three of its
four conductors go anywhere near the head unit:

![Adapter end — the silkscreen names each pin, showing which coloured conductor sits on VCC, TXD, RXD and GND](images/uart-adapter-wiring.jpg)

![Board end — the same three colours landed on the S_TX, S_RX and GND pads](images/uart-wired.jpg)

**`VCC` is not used.** The unit is powered from its own harness; the only connection the two sides
must share is ground, and feeding power in from the adapter is a good way to damage something.
`TX`/`RX` cross over as usual: adapter `TXD` → board `S_RX`, adapter `RXD` → board `S_TX`. If you
get no output, swap those two — harmless, and the usual fix.

And it really is this crude — no soldering, just clipped leads sitting in the holes:

![Close-up of the debug pads: three clipped component leads pushed into Dupont sockets and bent into the plated through-holes — green on GND, blue on S_TX, black on S_RX](images/uart-leads.jpg)

### Terminal

- **921600 baud, 8-N-1, no flow control.** If the log is garbage at 921600, try **115200**.
- PuTTY or Tera Term on Windows; enable session logging to a file to capture the whole boot.

### At the U-Boot prompt

- Prompt is `=>` (U-Boot 2014.04, Sunplus command set **v1.1.13**). **The boot command is
  `bootsp`** — there is **no `boot`** command (`bootcmd=bootsp`).
- **`bootdelay=0`** — no pause, so **hold/spam `Esc` at power-on** to catch the prompt.
- **Watchdog:** the car MCU hard-resets the SoC ~15–20 s after the prompt (the app never checks
  in). Disable it first with **`wdt stop`** so you can work.
- First char of each typed line often gets dropped on a flaky tap (`Unknown command 'elp'`) — tap
  Enter for a fresh `=>`, or start a paste with a blank line.
- Commands available: `fatload`/`fatls`/`usb` (USB), `nand`/`read`/`nand_offread`,
  `ispsp` (Sunplus ISP), `snand_ghost` (dump the whole NAND to USB — make a backup before writing),
  `setenv`/`saveenv`/`printenv`, `chpart`, `md5sum`, `reset`.
- **Capture the boot log first** (read-only) — it shows the version, env, and command set (`help`).

### ✅ Confirmed recovery (2026-12-10): flip the A/B side, no reflash

This brick was fixed **without flashing anything** — the bad build was on one side and the other
side still held good firmware, so we just switched the boot side. At the `=>` prompt:

```
wdt stop                 # kill the ~15-20s watchdog so the prompt stays up
setenv ota_uboot12 2     # flip the A/B selector (was 1 = the bad side)
printenv ota_uboot12     # confirm it reads  ota_uboot12=2
saveenv                  # PERSIST to NAND -- do_bootsp reads the SAVED env, not RAM
```

Then **power-cycle**. On the next boot `do_bootsp` prints `ota_uboot12 = 2`, loads the side-2
partitions (`runtime_cfg2`, …) and boots straight through to the OS.

Key points:
- The selector is the env var **`ota_uboot12`** (`1`/`2`). `do_bootsp` reads the **saved** copy,
  so a RAM-only `setenv` is ignored — **`saveenv` is required**, and it survives the power-cycle.
- `saveenv` writes the small `env` + `env_redund` partitions (fast, redundant, low-risk).
- If the *other* side is also bad, this won't help — then reflash the app partition from USB
  (`usb start` → `fatload` the known-good image → `nand erase.part`/`nand write` the `spappN`
  partition), or do a normal menu update once any good side boots.
- The dormant bad side is harmless; a later normal USB menu update overwrites it and restores a
  clean A/B. (Flashing was *observed* to alternate between the sides — the mechanism is
  unconfirmed; see [`FINDINGS.md`](FINDINGS.md) "Which side does an update write?". Verify with
  `printenv ota_uboot12` rather than assuming.)

---

## The GEMINI `ISPBOOOT.BIN` forced-update path (for reference)

A bootable full-chip recovery image, read by the bootloader from the FAT USB root as
`/ISPBOOOT.BIN`. Format (RE'd from real images):

- `xboot0`@0 (magic `XBUT`), `uboot0`@0x30000, file header @0x100000 with a signature string —
  **`PIO_ISP_image`** on authentic Pioneer packages, **`Gemini_ISP_image`** on ATOTO/IDCORE
  clones — then a **plaintext** init script (no AES) and a 128-byte-per-entry partition table.
- The recovery script does `nand erase.chip` + a **full** rebuild of every partition. That is
  why a wrong-model `ISPBOOOT.BIN` is dangerous: it erases the whole chip (including the intact
  bootloader) and writes another model's firmware.

Why we could not use it here:

- **No `PIO_WS02` / DMH-W3050NEX `ISPBOOOT.BIN` appears to exist publicly.** Every GEMINI image
  examined was a different model/platform (ATOTO `F7-SOC2W`/DMH-1700NEX base, IDCORE, Jensen
  `CAR689`, SPH-DA160DAB `PIO_SC01`). Same SoC family, wrong product.
- **You cannot home-build a reliable one** from the consumer package: the full image needs
  `xboot` + side-1, which are **not** in `CUST_PIO.BIN` (it carries side-2 only).

### Forced / "degraded" update (bulletin 1918) — tried, did not fire

Pioneer EU service bulletin 1918 (SPH-DA160DAB stuck-logo remedy) documents a forced update:
file set `ISPBOOOT.BIN` + `ISPBOOOT.md5` + `turndegradedmode` + `update/CUST_PIO.BIN` + `.md5`
+ `update/st25mcu.bin`, triggered by: unit OFF → insert USB → ACC on → press RESET → **toggle
the illumination wire (orange/white) on-off 5–6×**. `turndegradedmode` is a real distributed
48-hex token (we have the SC01 one). We tried a **safe subset** (token + our own stock
`CUST_PIO.BIN`, **no** `ISPBOOOT.BIN`, so no full-chip erase could run) with the illumination
toggle — **nothing fired**. That procedure is documented for a **different model** and does not
appear to apply to the WS02 bootloader.

---

## SPI-NAND programmer (hardware, last resort before replacement)

Dump the flash chip (this unit: Winbond **`W25N04KVxxIR`**, 512 MiB, ECC 24; a forum unit had a
`W25N02KVZEIR`) with an external programmer to capture `xboot` + side-1 + the exact layout/ECC,
then write a known-good `spapp` back. More invasive than UART and requires matching the SoC's
ECC/bad-block scheme — only worth it if UART is somehow unavailable.

---

## Bench-power notes (learned the hard way)

To power the unit outside the car you need **all three** power leads, not just red:

- **Yellow = constant +12 V (main power)**, **Red = ACC +12 V (turn-on)**, **Black = ground.**
  Jumper yellow+red to +12 V, black to ground. Red alone leaves the unit dead.
- **Reverse polarity blows the fuse instantly** — and that is the protection working. On this
  unit a reversed hookup popped the chassis fuse; after swapping polarity and replacing the fuse
  with the **same rating**, it powered up normally (no permanent damage). Always confirm which
  battery post is + before connecting, and re-test through an inline fuse holder.

---

## This unit's outcome

**Recovered via the UART A/B side-flip above** — booting again on its good side, no reflash, no
parts. (A replacement had already been sourced, so this unit becomes a spare / test mule.)

The caution-screen customization was also staged on a FAT32 stick to (re-)apply via the normal
menu now that it's reachable:

- `update/CUST_PIO.BIN` = **`caution-blank3-current`** (`1678ab54`) + its matching salted
  `CUST_PIO.md5` (`a97ca1aa…`). This is the safe caution-blank build — **not** `combined-v1`.
- `splash.bmp` (800×480 24-bit) in the stick root for the **native** splash import
  (Settings → Display Settings → Splash screen → Import; no flash involved).

**Before flashing the custom build (on this recovered unit or a replacement):**

1. Confirm the replacement **boots and works on its own stock firmware** first.
2. Check its firmware version. These patches target **v1.1.08**; a different version has
   different offsets and the build must be re-derived (or the unit updated/rolled to 1.1.08)
   first.
3. Only then apply via the normal firmware-update menu. Keep a **stock 1.1.08 stick** on hand as
   the re-flashable baseline (`stock-1.1.08/` in the firmware archive).
4. **Never** flash `combined-v1` (`b94c9b4b`).
