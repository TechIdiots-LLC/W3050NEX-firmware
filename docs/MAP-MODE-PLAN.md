# Map Mode — design & roadmap

**Goal:** add an offline **raster map view** to the DMH-W3050NEX as a selectable source —
reading map tiles from USB and showing the vehicle's GPS position — by **hijacking an inert
source slot** (SiriusXM or DAB, both dead on this unit) rather than registering a brand-new source.

> Multi-week embedded project. Builds on [RECOVERY.md](RECOVERY.md), [CUSTOMIZE.md](CUSTOMIZE.md),
> [FINDINGS.md](FINDINGS.md). Safety net: UART + A/B recovery are proven; v2/v3/v4 are known-good
> fallbacks, so on-device experiments are recoverable.

## Why raster, not MapLibre
The SoC (Sunplus Gemini SPHE8368) has **no 3D GPU / no OpenGL ES** — confirmed: the graphics
stack is **Qt 5.3 + DirectFB 1.6** (2D GAL blitter), no `libEGL`/`libGLESv2`, QPA = `directfb`/
`linuxfb`. MapLibre GL can't run. The achievable form is a **raster slippy map** (pre-rendered
PNG/JPEG tiles, 2D-blitted) — Leaflet's *approach*, implemented natively.

## Established foundation
- ARM Cortex-A7, Linux (cpu0) + eCos (cpu1), 256 MiB RAM, Qt 5.3, DirectFB 1.6.
- No GLES/GPU; DirectFB GAL 2D blitter; PNG/JPEG decoders present (`idirectfbimageprovider_*`).
- **GPS position** available: `libgpsservice` (position + speed; no maps).
- **Source system:**
  - Source-select list — `cm::LauncherManager::initList()` @libcommon: 9 `SourceItem`
    {icon-path, srcID, srcID2, flag}; tap → `onSourceItemSelected` → `SrcDsplCtrl` switches source.
  - Home editor / all-source grid — libhome, `QList<H::HomeBtnId>` (21 sources incl. `sxm`, `dab`,
    `testmode`, `weblink`); availability gated per source (`isSxmConnected`, …).
  - **Inert slots** on this unit: **SXM** (no tuner), **DAB** (no US hardware) → hijack candidates.
- `spapp2` squashfs is ~full (~280 B free) → heavy map code lives on **USB** and is `dlopen`'d.
- **Data:** raster tiles as **PMTiles/MBTiles on USB** (our pmtiles/planetgen/rio-rgbify tooling).

## Architecture — slot hijack
Repoint an inert source (SXM or DAB) to the map:
- Reuse its source ID + `SrcDsplCtrl` routing → tap-to-open comes for free.
- Swap its icon + label → "Map" (in both lists: libcommon launcher + libhome grid).
- Intercept its activation to show our **map widget** instead of the stock (SXM/DAB) screen.
- Map widget: raster tile grid + touch pan/zoom + GPS "you are here" + follow/north.
- Engine + heavy code `dlopen`'d from USB; tiles from USB.

**Decision:** prefer **repoint** over v4's "remove SXM" — the slot is the map's *mount point*, so
keep & modify it (v4 proved the list mechanics). SXM vs DAB chosen in Phase 2 (DAB = simpler stack;
SXM = better-mapped).

## Phases
### Phase 0 — enablers (no map yet)
- **0a Code execution** — a way to run a custom binary on the device's Linux. Options: add a Linux
  serial console + shell via U-Boot `bootargs` (`console=ttyS…`) + an init/app-startup hook, or hook
  the app init to launch our binary. (Today `bootargs=console=tty0` = framebuffer → no serial shell.)
  The foundational enabler; biggest unknown. *(needs UART + an app-partition tweak)*
- **0b Toolchain** — match the device ABI (readelf: arch, EABI/float, interpreter, libc) and set up a
  matching cross-compiler in WSL. **Sysroot = the device's extracted rootfs + spsdk2** (Qt 5.3,
  DirectFB, libc). *(static — can start now)*
- **0c Graphics proof** — cross-compile a trivial DirectFB (or Qt) program that blits one PNG
  full-screen; run it on the unit (via 0a). If it displays → platform + toolchain proven.

### Phase 1 — standalone raster map widget
- Tile source: PNG/JPEG tiles from a raster PMTiles/MBTiles on USB.
- Render: compute visible z/x/y, blit the tile grid (DirectFB/Qt raster).
- Input: touch pan + zoom. GPS: marker + follow + rotate-to-north (`libgpsservice`).
- Runs standalone (launched via 0a), tiles from USB.

### Phase 2 — slot hijack / integration
- Repoint the SXM (or DAB) `SourceItem` → "Map" in both source lists.
- Intercept that source's activation (`SrcDsplCtrl`/`onSourceItemSelected`) → show the map widget.
- `dlopen` the engine from USB (keep `spapp2` within budget).
- Reliability: lifecycle (show/hide/back), input focus, don't block the rest of the app.

## Open questions / risks
- **0a** is the biggest unknown (run custom code cleanly without breaking boot — A/B+UART covers mistakes).
- Cross-compile ABI must match exactly (libc flavour, Qt 5.3 build options) or binaries won't load.
- DirectFB surface/overlay interaction with the running techwin app (compositing, input focus).
- Performance of tile blit on Cortex-A7 (should be fine for raster — verify).
- `dlopen`-from-USB reliability (USB must be present; degrade gracefully when absent).

## Status
- [ ] 0a — code execution on device
- [ ] 0b — cross-toolchain + sysroot
- [ ] 0c — graphics proof (blit a PNG on-device)
- [ ] 1  — standalone raster map widget
- [ ] 2  — slot hijack + integration
