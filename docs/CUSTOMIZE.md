# Customizing the startup CAUTION screen

All three edits are to one file, `spapp2:/technbwin/plugins/libinitial.so`, and all are
reversible. After editing the `.so` you must rebuild the image with `tools/repack.sh`, which
regenerates every integrity check (see [FINDINGS.md](FINDINGS.md) / [FLASHING.md](FLASHING.md)).

> **Offsets below are for firmware v1.1.08.** They *will* differ on other versions. Re-derive
> them from your own `libinitial.so` (symbols are present; it is not fully stripped) with
> `objdump -d`. The function names to look for are listed with each edit.

## The two functions involved

- `initial::InitialWidget::showEvent(QShowEvent*)` — arms the one-shot dismiss timer.
- `initial::InitialWidget::retranslateUi()` — the **real** text populater. It switches the
  stacked widget to the caution page, sets the palette/font, then calls the unit's custom
  `Translator::translate(int)` → `QLabel::setText` for the title and the multi-line warning
  body, and `cm::TextButton::setText` for the OK button.

Note: the uic-generated `Ui_c20_004_startup_caution::retranslateUi(QWidget*)` only sets
*designer placeholder* text and is overwritten at runtime by the function above — patching it
does nothing visible. This cost a flash to discover.

## 1. Timer duration (how long the screen shows)

`showEvent` arms a `QTimer` with `MOVW r1,#7000` (7000 ms) just before `QTimer::start(int)`.

| v1.1.08 file offset | stock bytes | meaning |
|---|---|---|
| `0x17e3e` | `41 f6 58 31` | `movw r1, #7000` |

Change the immediate to anything (`0` dismisses on the next event-loop tick — a single-frame
blink; `300` leaves a brief readable glimpse). Use `tools/patch.sh <ms>`, which encodes the
Thumb-2 `MOVW` T3 immediate and writes the four bytes. `7000` appears nowhere else in the
module, so this is the only timer edit.

## 2. Blank the warning text

In `InitialWidget::retranslateUi`, NOP the two `QLabel::setText` calls (title + warning body).
The labels then come up empty on the page's dark `rgb(7,0,0)` background.

| v1.1.08 file offset | stock call | patch |
|---|---|---|
| `0x17442` | `blx QLabel::setText` (title) | `nop.w` = `f3 af 80 00` |
| `0x1752c` | `blx QLabel::setText` (warning body) | `nop.w` = `f3 af 80 00` |

The `Translator::translate` calls and the `QString` create/destroy around them are left in
place (harmless), so there is no leak or crash — the text simply never gets set.

## 3. Hide the OK button (fully black page)

Blanking the button's text (`0x175ac`) leaves its grey outline. To remove it entirely, replace
that `cm::TextButton::setText` call with `QWidget::hide()` — the button pointer is already in
`r0` at that instruction (`mov r0, r5`).

| v1.1.08 file offset | stock call | patch |
|---|---|---|
| `0x175ac` | `blx cm::TextButton::setText` (`0x15050`) | `blx QWidget::hide` (`0x15108`) = `fd f7 ac ed` |

Encoding a `blx` to a different target is address-dependent (Thumb-2 BL/BLX T2). Use
`tools/thumb_blx.py <src_vaddr> <target_vaddr>` to get the four bytes; it self-validates
against two real calls in the binary before printing. Find `QWidget::hide`'s PLT address in
your `.so` with `objdump -d libinitial.so | grep QWidget4hideEv@plt`.

**Trade-off:** hiding the button also removes its tap-to-dismiss (`onCautionOked`), so the
screen then relies solely on the timer. With a 0 ms timer that is moot (it clears instantly),
but do not combine "hide the button" with a disabled/removed timer, or the page can never be
dismissed — and because the USB firmware update is launched from the unit's Settings menu, a
page that never clears can lock you out of the only menu you'd use to re-flash.

## Rebuild

```
# edit a copy of libinitial.so (extracted via tools/extract.sh), then:
tools/repack.sh <stock CUST_PIO.BIN> <edited libinitial.so> <app_tree_dir> dist/build
```

`repack.sh` rebuilds the squashfs (LZO 32K, within the ~288-byte budget), fixes the 37 chunk
hashes, the partition-table MD5, the script-uImage CRCs, the GEMINI `MD5SUM`, and generates
`CUST_PIO.md5`. Validate with the scripts in `tools/`, then copy `dist/build/update/` to a
FAT32 stick root.

## Reverse camera guidelines (optional)

Two one-shot byte edits to `spapp2:/technbwin/plugins/libcamera.so` (delta-0, so file offset
== vaddr on v1.1.08). Both run **only in the reverse camera view**, so they cannot affect boot.
Verified against the stock library by disassembly.

| v1.1.08 file offset | stock bytes | patch | effect |
|---|---|---|---|
| `0x1517e` | `0d d8` (`bhi.n`) | `00 bf` (`nop`) | `CameraIntrWidget::showEvent`: NOP the "US destination" skip-branch so `setParkingAssit(0,true)` runs on every reverse entry → **guidelines default ON** (the on-screen top-left button still turns them off for that session). |
| `0x16244` | `03 21` (`movs r1,#3`) | `05 21` (`movs r1,#5`) | `drawLine::paintEvent`: QPen width 3 → 5 → **thicker guideline lines**. |

Apply these to `libcamera.so` **inside the app tree before `repack.sh`** (repack only overlays
`libinitial.so`, so edit `libcamera.so` in the tree yourself; everything else stays stock). Do
**not** also add the `getRestrictionState→0` edit — that one bootloops (see [RECOVERY.md](RECOVERY.md)).

Built + flashed as the `blank3-cam` build (2026-12-10): caution-blank3 + these two edits, on an
otherwise byte-faithful stock tree. Thicker lines **confirmed** in Picture Adjust; default-on is
reverse-only and pending an in-vehicle reverse check.

### v5 correction (in-car test 2026-12-11) — the two edits above only hit the *settings* path

In-car, the guidelines did **not** default-on in the live reverse view and weren't visibly
thicker. RE showed why: the `showEvent`/`drawLine` edits above affect the **settings** guide-adjust
editor (`RearCameraEdit`) and the Picture-Adjust preview — not the live reverse widget. The live
reverse guidelines are a `drawLine` child of **`camera::CameraIntrWidget`** (created in its ctor),
shown by `CameraIntrWidget::onReverseSignalChanged(bool)` **only if** `getParkingAssit(0)!=0 &&
getCameraInput()==1` — so they never auto-showed. (They *are* `drawLine`, so the thickness edit
does reach them; 3→5 was just too subtle to notice, and they weren't showing anyway.)

**v5 fix** (libcamera.so, reverse-only):

| v1.1.08 offset | stock | patch | effect |
|---|---|---|---|
| `0x1540c` | `c8 b1` (`cbz r0,hide`) | `00 bf` (`nop`) | drop the `getParkingAssit` gate |
| `0x15418` | `13 d1` (`bne hide`)   | `00 bf` (`nop`) | drop the `getCameraInput` gate → lines force-show every reverse |
| `0x16244` | `05 21` (`movs r1,#5`) | `08 21` (`movs r1,#8`) | QPen width 5 → 8 (clearly thicker) |

The top-left on-screen button still toggles the lines off for that reverse session. Built as
`v5-guidelines-live` (= v3 + these three edits; md5 `e147b336…`), 2026-12-11; keep `0x1517e`
(showEvent default-on) and all v3 patches. In-car reverse test pending.

### v7 correction (in-car test 2026-12-12) — v5 STILL didn't show the lines; the real gate is `USED_COMPOSITE_CAMERA`

In-car on v5 the guidelines still did **not** auto-show in the live reverse view. Full disassembly of
`camera::CameraIntrWidget::onReverseSignalChanged(bool)` (libcamera.so `0x152ac`) shows v5's two NOPs
(`0x1540c`/`0x15418`) sit **after** an earlier early-return that is the actual blocker:

```
15376  cmp  r7,#0                 ; r7 = SettingsCache::getValue("USED_COMPOSITE_CAMERA")
15378  bne  1543c                 ; composite != 0  ->  RETURN (never shows the overlay)
1537a  cmp  r8,#0 ; beq 1545a     ; else: reverse-signal off -> hide ; on -> continue
 ...   getParkingAssit gate (0x1540c, v5 NOP) + getCameraInput gate (0x15418, v5 NOP)
1541a  show [this+0x58]           ; <- the drawLine guideline widget (0x58 = new drawLine(this))
```

Member map (from the ctor): `[this+0x54]` = `cm::IconButton` (the on-screen line toggle), **`[this+0x58]` =
`camera::drawLine`** (the guideline overlay), `[this+0x64]` = the "video may appear reversed" `QLabel`.
`drawLine::paintEvent` (`0x16214`) has **no gate** — it draws whenever the widget is shown and painted.

`USED_COMPOSITE_CAMERA` is written by **`libmaestro.so`** (it imports `mem::SettingsUtil::CameraComposite(int)`
and `mem::SettingsCache::setValue`): the iDatalink Maestro reports the camera as *composite* (the camera
supplies its own guideline overlay), so the head unit suppresses its own `drawLine` lines. With an aftermarket
camera whose own overlay is turned off, that leaves no lines at all.

Two fixes:
- **No firmware** — reconfigure the Maestro so it does not report a composite camera (writes
  `USED_COMPOSITE_CAMERA = 0`). Maestro/Weblink-dependent and unverified here.
- **v7 firmware (reverse-only, cannot affect boot):**

| v1.1.08 offset | stock | patch | effect |
|---|---|---|---|
| `0x15378` | `60 d1` (`bne 1543c`) | `00 bf` (`nop`) | drop the `USED_COMPOSITE_CAMERA` suppression → head-unit guidelines draw in the live reverse view |

Built as `v7-guidelines-composite` (= v5 + this one NOP; keeps `0x1517e`/`0x1540c`/`0x15418`/`0x16244`),
CUST_PIO.BIN md5 `c5493b73d34d458db13271fb05534d6b`, 2026-12-12. In-car reverse test pending.
Build: extract the v5 app tree (`unsquashfs -o 68699136`), write `00 bf` at libcamera.so `0x15378`, then
`tools/repack.sh <stock> <v5 libinitial.so> <tree> <out>`.

### v8 correction (in-car test 2026-12-12) — v7 STILL didn't show the lines; the real issue is a missing repaint

In-car, v7 still didn't auto-show the reverse guidelines. The user's observations cracked it: (1) the on-screen
toggle button **does** draw the lines by hand, and (2) on **stock** firmware too, the button had to be pressed
every reverse. So the automatic path never worked in this unit's config, and it isn't the gates — it's a repaint.

Full RE of `camera::CameraIntrWidget` (symbols resolve via the PLT):

- The guideline overlay is **`drawLine` = `[this+0x58]`**, created full-screen (`setGeometry(0,0,800,480)`) with
  real coordinates (ctor reads `cm::ReverserVideoInService::readPos`, else hardcoded defaults, then
  `setLeftPoint`/`setRightPoint`).
- `hideEvent` (`0x13c98`) does **not** hide `drawLine` — only `setScreenDisplay(0)`, stops the timer, and hides the
  `[this+0x64]` "video may appear reversed" label. So `drawLine` stays *visible* across reverse cycles.
- Therefore `onReverseSignalChanged`'s `show([this+0x58])` at `0x1541c` is a **no-op** (already visible), and the
  lines are never repainted over the live composite video.
- The on-screen button (`on_line_btn_clicked`) works **only** because it does `show()` **and `update()`**
  (`QWidget::update` — forces a repaint). `onCheckSignalTimeout` (`0x154d0`) polls up to 4× for the video signal
  and **re-calls `onReverseSignalChanged` once the picture is present** — the right "video is up" moment.

**v8 fix** (libcamera.so, reverse-only): change the no-op `show()` to `update()` so the auto re-call repaints.

| v1.1.08 offset | stock | patch | effect |
|---|---|---|---|
| `0x1541c` | `f9 f7 ea ec` (`blx QWidget::show`) | `f8 f7 58 ee` (`blx QWidget::update`) | force a repaint of the guideline widget on the reverse re-call → lines draw over the live video automatically |

The `blx` retarget was computed with a Thumb BL/BLX encoder (verified: it decodes the stock call to `show@plt`
`0xedf4`, and the update target `0xe0d0` is copied from the button's own working `update()` call). Built as
`v8-guidelines-repaint` (= v7 + this one 4-byte edit; keeps `0x1517e`/`0x15378`/`0x1540c`/`0x15418`/`0x16244`),
CUST_PIO.BIN md5 `448585e53ea74e2693d3d463d4aec7a5`, 2026-12-12. Tradeoff: with `show→update`, pressing the button
*off* (which hides `drawLine`) means `update()` won't re-show it until pressed *on* again; the default/unpressed
state is visible, so it shows. In-car reverse test pending. Build: extract the v7 app tree, write `f8 f7 58 ee` at
libcamera.so `0x1541c`, then `tools/repack.sh <stock> <v7 libinitial.so> <tree> <out>`.

### v9 correction (2026-12-12) — v8 STILL didn't show the lines; the fix is show() AND update()

The unit's own diagnostic (read back off the stick) confirmed v8 was flashed with **every** patch byte in
place, yet the lines still never auto-showed — so v8's premise was wrong. The full disassembly settles it:

- On **reverse exit**, `onReverseSignalChanged(false)` **does** hide `drawLine` (`0x1546a hide [this+0x58]`),
  independent of `hideEvent`. So on the *next* reverse entry the overlay starts **hidden** — the opposite of
  what the v8 note assumed.
- The on-screen button draws the lines with **both** `drawLine.show()` **and** `drawLine.update()`
  (`on_line_btn_clicked` `0x15652`/`0x15658`). Neither alone is enough:
  - **show() only** (stock / v5 / v7): the first call shows the overlay before the picture is up;
    `onCheckSignalTimeout` re-calls the handler once the video is present, but the widget is already visible,
    so the 2nd `show()` is a no-op → never repainted over the live video.
  - **update() only** (v8): the overlay is hidden on exit, so `update()` lands on a hidden widget → nothing.

**v9 fix** (libcamera.so, reverse-only): keep `show()` at `0x1541c` and add `update()` immediately after, so the
auto path does exactly what the button does. There is **no zero code-cave anywhere in `.text`** (0xf2a4–0x18b0c),
so the second call is inlined over the `isUsUcRegion` dispatch at `0x15420`. This is a US unit and the overlay is
drawn *before* that branch, so the lines show regardless of region; the US toggle-button display is preserved:

| v1.1.08 offset | stock | patch | effect |
|---|---|---|---|
| `0x15420` | `20 46` (`mov r0,r4`) | `a0 6d` (`ldr r0,[r4,#0x58]`) | reload the `drawLine` pointer |
| `0x15422` | `f8 f7 58 ef` (`blx isUsUcRegion`) | `f8 f7 56 ee` (`blx QWidget::update`) | **force a repaint of the guideline overlay** (the button's move) |
| `0x15426` | `80 b1` (`cbz r0,0x1544a`) | `00 bf` (`nop`) | fall straight into the US button-show path |

`0x1541c` stays stock `show()`. Net auto path on reverse entry: `drawLine.show(); drawLine.update();` then the
unchanged US toggle-button display. The `blx` target `0xe0d0` is the same `QWidget::update` call the button uses;
the encoding was verified by disassembling the patched binary (`objdump -M force-thumb`). Built as
`v9-guidelines-showupdate` (= v7 + this 3-slot edit; keeps `0x1517e`/`0x15378`/`0x1540c`/`0x15418`/`0x16244`;
`0x1541c` reverted to stock `show`), CUST_PIO.BIN md5 `ac9f33200f962320d91ef34b858f153c`, 2026-12-12. Verified
safe: `MainWidget` (home Camera View) has **no** guideline code, so this never puts lines on the home camera view.
In-car reverse test pending. Build: extract the v7 app tree (`unsquashfs -o 68699136`), apply the three edits
above to libcamera.so, then `tools/repack.sh <stock> <v7 libinitial.so> <tree> <out>`.

### v10 correction (2026-12-12) — v9 STILL didn't show; the handler is being called with reverseOn=0

v9 made the auto draw site do `show()`+`update()` byte-identical to the button and it **still** didn't
auto-show — which pins the cause: the draw site is never *reached*. The one conditional left ahead of it is

```
1537a  cmp  r8,#0            ; r8 = reverseOn (onReverseSignalChanged's argument)
1537e  beq  1545a            ; reverseOn == 0  ->  hide path, never draws
```

Since v9's draw is identical to the button's and the button always works, the handler must be getting
`reverseOn = 0`: on this unit (factory cam → mirror, aftermarket **composite** cam wired into the reverse
input) the head unit's own reverse/video-signal detection reports "no signal", so it takes the hide path.
`on_line_btn_clicked` works only because it bypasses this handler entirely.

`showEvent` starts a `QTimer` whose slot `onCheckSignalTimeout` (`0x154d0`) **re-calls
`onReverseSignalChanged` ~5× over the first seconds of every reverse** (polls the signal; counter at
`[this+0x68]`, reset to 0 at `0x1551e` then timer stopped). So the handler is guaranteed to run several times
per reverse regardless of the flag — it just keeps taking the hide branch.

**v10 fix** (libcamera.so, reverse-only): NOP the `reverseOn` test so every one of those timer re-calls takes
the draw path (v9's `show()`+`update()`), painting the lines over the live video no matter what the signal
detection reports.

| v1.1.08 offset | stock | patch | effect |
|---|---|---|---|
| `0x1537e` | `6c d0` (`beq 0x1545a`) | `00 bf` (`nop`) | drop the `reverseOn==0 → hide` branch; the handler always reaches the draw |

v10 = v9 + this one NOP (keeps every v9 edit). CUST_PIO.BIN md5 `2ff36cc49ddeaf41565e6edfff591e75`,
2026-12-12. Side effect: on reverse *exit* `onReverseSignalChanged(0)` now draws instead of hides, but the page
manager hides the whole `CameraIntrWidget` on exit and `hideEvent` stops the timer, so the overlay goes away
with it. In-car reverse test pending; a `DIAG.txt`-**appending** USB diagnostic on the stick fingerprints the
live bytes (v8/v9/v10 differ at `0x1537e`) and dumps the kernel/video-signal log on each insertion — but note
appman's `qDebug` is unreachable (→ `/dev/console` + `/dev/log_main`, neither a readable file; no
`logcat`/`strace` on the box). Build: extract the v7 tree, apply the v9 edits + `00 bf` at `0x1537e`, then
`tools/repack.sh <stock> <v7 libinitial.so> <tree> <out>`.

### v11 (2026-12-12) — ROOT CAUSE: the ctor hides drawLine when ParkingAssit==0

The DIAG off the stick settled it: v10 was confirmed flashed (`0x1537e=00bf`) yet lines stayed off, and
`/media/flash/nvm/factory/settings.ini` showed **`ParkingAssit=0`**. The decision was never in
`onReverseSignalChanged` — it is in the **`CameraIntrWidget` constructor**, which runs **once** (the widget
is created once in `CameraIntrWindow::onCreate` at `0x10b40` and kept as the window's mainWidget):

```
14dd0  blx getParkingAssit(0)      ; the persistent "Parking Assist Guide" setting
14dde  cbz r0,14e40                ; == 0  ->  hide drawLine([this+0x58]) ; else show()+update()
```

With `ParkingAssit=0` the overlay is hidden at construction and never re-shown (the per-reverse re-show
handler doesn't fire in this composite-camera config), so only the manual button shows it — on every
firmware **and on stock**. `ParkingAssit` is persistent (`SettingsExe` get/set → `settings.ini`) and the
on-screen line button writes it, so it *should* stick — but the old `0x1517e` patch (mislabeled
"default-on") actually made `showEvent` call `setParkingAssit(0)`, **forcing the setting back to 0 on every
reverse**, which kept it stuck off and defeated v3–v10.

**v11** (reverse-camera-only, cannot affect boot):

| v1.1.08 offset | stock | patch | effect |
|---|---|---|---|
| `0x14dde` | `78 b3` (`cbz r0,0x14e40`) | `00 bf` (`nop`) | ctor always takes the SHOW branch → overlay visible from construction, regardless of ParkingAssit |
| `0x1517e` | `00 bf` (v3+ force-off) | `0d d8` (stock `bhi`) | **revert** the backwards patch so `showEvent` stops forcing `ParkingAssit=0` |
| `0x1537e` | `6c d0` (`beq` → hide) | `00 bf` (`nop`) | `onReverseSignalChanged` never takes a hide path if it ever fires |

Keeps v7's `0x15378`/`0x1540c`/`0x15418` NOPs (no hide paths) and `0x16244=08` (thicker). Drops the
v8/v9/v10 `onReverseSignalChanged` draw-site edits — unnecessary once the ctor shows the overlay; `0x1541c`
and the `isUsUcRegion` dispatch are back to stock. Net: `drawLine` is shown from construction and nothing
hides it per reverse (only the button, as an off-switch). 6 libcamera byte-diffs vs stock. CUST_PIO.BIN md5
`7d77f02c113df651a4fdeda449e07a75`, 2026-12-12. Verified safe: `MainWidget` (home Camera View) has no
guideline code. Non-firmware alternative: with the `0x1517e` force-off gone, turning the Parking Assist
Guide on (button) persists, so even stock firmware would auto-show the lines after a reboot. In-car reverse
test pending. Build: v7 tree, restore `0x1517e`, NOP `0x1537e` + `0x14dde`, then `tools/repack.sh`.

### v12–v16 (2026-12-12) — auto-show abandoned; clean v3 baseline is the resolution

v12 tried to capture appman's `qDebug` by redirecting `launcher.sh`'s stdout/stderr — failed, because appman
reopens its own log fds (`/dev/log_main`, `/dev/console`) after launch, and production debug is disabled
(`launcher.sh` kills `logcat`). v13 moved the `show()+update()` into `CameraIntrWidget::paintEvent` (the only
per-reverse hook on the GUI thread) — but that's a *paint* context where the async repaint is dropped, and
`drawLine` is full-screen so `show()` there covered and killed the toggle button. `QWidget::repaint()`/`render()`
aren't in the PLT, and replicating `drawLine::paintEvent` (the whole overlay) doesn't fit paintEvent's space.

v14/v15 hooked the **window-level** handler `CameraIntrWindow::onReverseSignalChanged` (which runs every reverse
and reaches the overlay via `[window+0x40]`→widget→`[widget+0x58]`→drawLine). **Both crashed the unit** (black
screen on reverse→park, restart) — v14 with `show()+update()`, v15 with `update()` only. That handler runs **off
the GUI thread** (MCU/signal), so *any* widget call there corrupts Qt. 

**Conclusion:** reverse-guideline **auto-show is not reachable by static patching** on this unit. The only
working trigger is the on-screen **LINE button** (`on_line_btn_clicked`, a touch event = GUI thread, after the
video is up). The only untried path is capturing `qDebug` over the UART serial console in-car.

**v16 = the clean resolution.** It is v3 (caution-blank + always-parked) with `libcamera.so` reverted to **stock
plus the single pen-width byte** (`0x16244` 3→8). All failed auto-show edits and the backwards `0x1517e`
"default-on" (which actually forced `ParkingAssit=0`) are removed. Verified: `libcommon` byte-identical to v3
(always-parked `@0x5f26a` present), `libinitial` identical to v3, `libcamera` = stock + 1 byte. CUST_PIO.BIN md5
`bd57c31011ff3fded20bdfa55029be50`. Behaves like v3 with thicker lines and no setting corruption — the
recommended daily. The overlay's *look* (thickness, dashes, a yellow warning band) can still be tuned safely in
`drawLine::paintEvent` (GUI thread, renders when the button shows the lines); the graded green/yellow/red style
with menu-adjustable corners is already what `drawLine` draws.

**Final choice = v16 (pure stock libcamera + thicker lines only).** v17 (`0x15188` NOP so the Parking Assist
Guide setting persists) and v18 (v3 + thick, keeping v3's `0x1517e` force-0) were both built and rejected: the
setting value and whether the lines *draw* are decoupled on this unit (the lines only draw via the button,
never automatically, regardless of the setting), so persisting the setting (v17) only makes the button worse
(it toggles from the stored value → two taps once it's left "on"), and keeping the `0x1517e` patch (v18) is an
unnecessary leftover — stock behaves identically on this unit, so keep it stock. **v16** is the clean daily:
v3's tree (caution-blank + always-parked, byte-identical to v3) with `libcamera` = stock + exactly one byte
(`0x16244` pen 3→8). The reverse camera is 100% stock behavior plus thicker lines. CUST_PIO.BIN md5
`bd57c31011ff3fded20bdfa55029be50`. (v17 `1e8cc175…` and v18 `f7bb5620…` remain on disk if ever wanted.)

**v19 (chosen) = v16 + the caution OK button made tappable again, for factory-reset safety.** The
caution-blank (blank3, in v3–v18) hides the caution OK button via `QWidget::hide()` at libinitial `0x175ac`.
Normal boot is fine — a 0 ms timer clears the page in ~1 frame — but a **factory reset** forces first-boot
setup, which shows that disclaimer and **waits for the OK tap (no timer)**; with the button hidden there's
nothing to tap, so setup sticks on a black screen (observed on the retired unit). v19 reverts `0x175ac` to
blank2's `nop.w` (`af f3 00 80`) so the button stays present and tappable (tap the faint outline to proceed);
the only cost is a ~1-frame faint button outline on normal boot. libinitial differs from v3 in only `0x175ac`;
libcamera/libcommon unchanged from v16. CUST_PIO.BIN md5 `646534363fccc74d5540a2051bb55ffc`. Also note: nvm
(`/media/flash/nvm`) is one partition **shared across both A/B firmware sides**, so a reset's "needs setup"
state follows either side — a side-flip can't dodge it; only a side running stock (tappable caution) can
complete setup. Menu updates write only side 2, so side 1 is normally still factory stock. Operational rule
regardless: flash stock **before** any factory reset on a modified unit.

**v20 (refined final) = v16 + the caution OK button invisible *but* tappable.** v19 made the button tappable
but brought back a faint grey outline. v20 keeps it tappable (`0x175ac` nop) and **recolors it black-on-black**
so it blends into the page: the outline came from the button stylesheet `border:1px dotted #888888;…
background-color:#1a1a1a`, and the caution page background is `rgb(7,0,0)` = `#070000`, so v20 edits those two
stylesheet strings in libinitial (file offsets `0x2579e` and `0x25d21`) to recolor border and background to
`#070000` (length-preserving). Result: a normal boot looks fully black like v16, but a factory reset is
recoverable — the OK button is invisible yet live, so tapping the lower-center of the black setup screen
accepts the disclaimer (no UART). always-parked, caution text-blank, and libcamera (stock + `0x16244`=08) are
all intact. CUST_PIO.BIN md5 `875d8e751d1174a2de4dbed64a9a43a3`. (The first v20 build's md5 happened to
contain a NUL byte, which the unit's data-check gate rejects — see `tools/gen_cust_md5.py`; rebuilt until
null-free.) **Superseded by v21:** in-car, v20's recolor had no effect — the caution button's grey is an
**image**, not a stylesheet. The OK button (`cm::TextButton` at `[InitialWidget+0x24]`) gets its background
via `setImageDir` at `0x17568` in `InitialWidget::retranslateUi` (`:/generalicon/popUp/dialogue_btn_n.png`).
**v21** NOPs that `setImageDir` so the button has no image and draws nothing (invisible), while its separate
`setGeometry` keeps it tappable; v20's stylesheet edits are reverted. libinitial = v3 + two NOPs (`0x175ac`
tappable, `0x17568` no-image). CUST_PIO.BIN md5 `65c93b233b93ff3b276b465bc95061c0`. This is the recommended
daily. (If an empty image falls back to a default frame, point the image at a transparent resource instead.)

## Parking-gated settings (Picture Adjust / camera adjust)

Picture Adjust, camera adjust and Parking Assist Guide Adjust are gated on the unit being
**parked**. Two ways in:

- **Just set the parking brake** (recommended, no firmware). The unit honours the physical
  **light-green parking-brake wire** — grounding it (brake "on") unlocks those menus. Confirmed
  on the bench by grounding that wire. (Reverse *view* is a separate signal — the reverse/back-up
  line — not the parking brake.)
- **Firmware "always parked"** (optional, not used here): make the unit always report parked —
  `mcu::McuService::parkingState()` @ `libmcuservice.so` `0x1b00c` → return 2 (clean 4-byte
  `movs r0,#2; bx lr`), and/or `cm::T4TransferStation::onParkingStateChanged` @ `libcommon.so`
  `0x5f26a` → always cache 2 (feeds `getRestrictionState` a "parked" input). **Never** use
  `getRestrictionState→0` — that is the broad override that bricked `combined-v1`.
