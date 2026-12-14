# SAFETY — read before flashing anything

Modifying and flashing head-unit firmware can **permanently brick the device**. There is no
vendor-supported recovery for modified firmware. Everything here is **at your own risk** — you are
solely responsible for your own hardware, and the authors are not liable for any damage, including
a bricked unit.

One unit in this project **was bricked** and recovered only by opening it up and talking to its
on-board serial console. Another was **locked out of its own setup flow** by a cosmetic patch. Both are documented
below, because both were avoidable.

## What has and hasn't been proven

- The caution-screen builds **have been flashed and boot** on a real DMH-W3050NEX (v1.1.08). There
  is **no runtime secure boot** blocking a modified `spapp2` — the modified application partition
  runs normally.
- Only `spapp2` (the application filesystem) is modified. The bootloader, kernel and `rootfs` are
  left byte-for-byte stock and were **never** tested as modification targets — do not assume they
  behave the same.
- A **bad rebuild** can still produce an image the unit rejects (harmless — it refuses before
  writing anything) or one that won't boot. Validate every build (see
  [`DERIVING.md`](DERIVING.md) §0 and §10).

## The real risks, worst first

### 1. Behavioural patches that bootloop the unit

A build that stacked driving-restriction and camera patches on top of the caution customization
**flashed cleanly and then bootlooped**. The cause was patching `getRestrictionState()` to return
0 — forcing "nothing is restricted" globally, a state the app's init path cannot tolerate. The
unit **does not self-heal** (there is no boot-retry counter), and recovery required the UART
console.

**Never** use `getRestrictionState→0`. The narrow "always parked" cache patch
([`CUSTOMIZE.md`](CUSTOMIZE.md) §5) is the safe way to the same menus.

> **One patch per flash, proven on a mule.** The brick happened because four behavioural patches
> went onto a daily driver at once, with no spare unit. Each patch alone was byte-verified and
> looked fine; the interaction was the problem.

### 2. The factory-reset lockout (a *cosmetic* patch with teeth)

Hiding the caution screen's OK button (`blx QWidget::hide` at `0x175ac`) is harmless on a normal
boot — the 0 ms timer clears the page in about a frame. But a **factory reset** forces the
first-boot setup flow, which shows that same disclaimer and **waits for the OK tap with no
timer**. With the button hidden there is nothing to tap, and setup sticks on a black screen.

Because the USB firmware update is launched from the unit's **own Settings menu**, and Settings
is unreachable until setup completes, this also removes the normal way to re-flash stock. A unit
in this project ended up in exactly that state.

Mitigations, in order of preference:

1. Use the **`nop.w`** variant instead of `hide` — the button stays tappable
   ([`CUSTOMIZE.md`](CUSTOMIZE.md) §3). This costs one faint frame at boot and removes the hazard.
2. If you do flash `hide`: **flash stock before any deliberate factory reset.**
3. Keep a known path back — see *Recovery* below.

Note that `/media/flash/nvm`, which holds settings and the "setup completed" flag, is a **single
partition shared by both firmware sides**. A reset's "needs setup" state therefore follows either
side; you cannot dodge it by switching sides. Only a side running firmware with a **tappable**
caution screen can complete setup.

### 3. Checksum / rebuild mistakes

The device verifies the package in five places. A wrong **app-side** hash (`CUST_PIO.md5`) is
caught before flashing — safe, "data check error", nothing written. A wrong **bootloader** hash
aborts mid-flash, which can leave the app partition half-written. Validate every gate against the
stock file first ([`DERIVING.md`](DERIVING.md) §0).

### 4. Interrupted flash

Power loss or USB removal during `nand write` can brick it. Keep the engine running or a stable
charger connected, and never flash in a closed garage.

### 5. Single unit

A daily-driver radio with no spare means any brick leaves the car without a head unit until it is
replaced. Used units of this model turn up cheaply; a mule is the single best risk reduction
available.

## Recovery

**Re-flashing the stock package is the undo** for any modified build that still reaches the
update menu — the USB update is driven by U-Boot, which this process never modifies, and there is
no anti-rollback.

If the app won't reach the menu, the unit has a full **A/B partition scheme** selected by the
U-Boot environment variable `ota_uboot12`, and flipping it over the on-board **UART console** is a
**confirmed, verified recovery** on this model — it is how the bricked unit in this project was
rescued, with no reflash. [`RECOVERY.md`](RECOVERY.md) has the verified pinout, baud rate, the
exact commands, and the watchdog workaround.

Understand what the other side actually holds, because this is easy to get wrong:

- **Do not assume the spare side is factory stock.** Flashing was observed to alternate, so it
  holds whatever you flashed **before** the current image, and your next flash overwrites it. The
  mechanism is unconfirmed (see [`FINDINGS.md`](FINDINGS.md)), but the conservative reading is the
  one to act on.
- To deliberately park stock on the spare side, flash **stock first, then your build** (two
  flashes). That is the only way to guarantee a stock side exists.
- `uboot0a`, the primary bootloader, is never touched by any update.
- There is **no boot-retry counter**, so a bad side loops forever rather than falling back. You
  recover it by hand.

Lower-level paths exist but are **unverified on this model**: a bootloader USB-recovery image
(`ISPBOOOT.BIN` — no DMH-W3050NEX copy appears to exist publicly) and the Sunplus USB-slave ISP
mode. Treat them as a maybe, not a guarantee.

## Recommendation: use a test mule for new builds

A second DMH-W3050NEX lets you prove any new flash → boot → works chain before touching the in-car
unit. Secure boot is already ruled out for `spapp2`, but a mule still de-risks every new build —
and it is the one thing that would have prevented both incidents above.

## Before any flash

- [ ] You have the **unmodified official package** (it is a re-download, not a one-off — the
      value is in having it, not in which stick it is on).
- [ ] You have decided whether to flash **stock first, then your build**, so the spare A/B side
      holds known-good stock. This, not a spare stick, is what makes a UART rescue predictable.
- [ ] Record current settings (EQ, camera, steering-wheel mapping) — an update can reset them.
- [ ] Every offset re-derived from your own files ([`DERIVING.md`](DERIVING.md) §10).
- [ ] All five integrity gates validated, and `md5(CUST_PIO.BIN)` free of `0x00` bytes.
- [ ] You have decided the `0x175ac` question deliberately, not by default.

## Official flash procedure (unmodified or modified package)

1. Format a USB stick (≥2 GB) **FAT32**.
2. Copy the **`update/` folder** (whole folder) to the **root** of the stick.
3. Engine running / stable power, parking brake on, not in a closed garage.
4. Radio → firmware-update menu → follow prompts; **do not** touch the unit until it reboots and
   reports the new version.

## Legal / scope

For personal use on hardware you own. Pioneer does not sanction modified firmware; doing this
voids your warranty and leaves the official update channel.

This project distributes **no Pioneer firmware and nothing derived from it** — only documentation
and scripts that operate on a `CUST_PIO.BIN` you supply yourself. Please keep it that way: do not
redistribute built images. See [`../README.md`](../README.md) for the reasoning.
