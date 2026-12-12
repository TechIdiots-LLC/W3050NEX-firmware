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
- **GPS position** — the unit **has GPS**; the **antenna was detached** during recon (no fix/NMEA, hence nothing
  showed; only `ttyS0..S4`). Source = **NMEA on `/dev/ttyS3`**: `libgpsservice.so` (Qt `libqserialport`) opens
  ttyS3, `libnmea.so` parses `GPGGA/GPRMC/GPGSA/GPGSV`, emitting Qt signals (`gpsLatitudeInfo`,
  `gpsSpeedChanged`, …); `appman` shows it under *Settings → System Information*. ttyS3 is held by appman → the
  map should **reuse `libgpsservice`** (Phase 2, same process) rather than open ttyS3 directly. Phase 1 pannable.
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
- [x] 0a — code execution: **CONFIRMED on-device, as root, no reflash** (2026-12-11). `gemn_auto.sh` ran via
  the `mdev → /etc/usb_action_8368-U` hook. Caveat: the hook doesn't mount the stick — it waits for the *app*
  to mount it, so the stick must actually be mounted (open the USB source / let its contents pop up) to fire.
- [x] 0b — cross-toolchain: armv7-a VFPv3 hardfloat, glibc 2.30 (kernel 4.9.217, gcc 9.2); `gcc-arm-linux-gnueabihf`
  **static** builds a matching-ABI binary. *Qt/DirectFB dev HEADERS still needed for a dynamic Phase-1 build.*
- [x] 0c — graphics proof: **CONFIRMED** — `fbtest` drew to `/dev/fb0` and was **visible on screen**. Screen =
  **800×480, 32bpp BGRA/ARGB32, double-buffered** (yoffset page-flip); 2D via **Vivante galcore**; touch =
  **`/dev/input/event3`** (goodix-ts). Full recon: [recon-2026-12-11.txt](recon-2026-12-11.txt).
- [x] 1  — standalone raster map widget: renderer + PMTiles reader **built & host-validated**, ran on-device
  (framebuffer contention with `appman` noted). Superseded as the *delivery* path by Phase 2 (the plugin
  composites through `appman` — no fb fight); the render core (projection + tile blit + PMTiles reader) carries over.
- [~] 2  — slot hijack: **`libmap.so` built + link-verified** (ARM, imports only GLIBC_2.4/2.17 ≤ device 2.30) and
  **packed into firmware v6** (replaces the inert `libdab.so`; v5 guidelines + caution-blank preserved).
  ← **built, pending device flash** (the riskiest flash so far — plugin loaded at boot)

## Progress log

### 2026-12-11 — Phase 0 groundwork (host-side; no device access this session)
- **Toolchain nailed.** Device = armv7-a, **VFPv3 hard-float**, **glibc 2.30**, built with ARM GCC
  9.2 (2019.12). Userland **Qt 5.3.2 + DirectFB 1.6.3**, QPA = `directfb`. Host = Ubuntu 24.04 +
  `gcc-arm-linux-gnueabihf` 13.3; **static** builds sidestep the glibc-version gap. Verified a static
  armhf binary comes out `Flags 0x5000400` — exact match to the device `.so`'s.
- **Phase 0a solved (mechanism).** `/etc/usb_action_8368-U` (active in `mdev.conf`) auto-runs
  **`gemn_auto.sh`** from a USB root, **as root**, on insert → arbitrary code execution, no reflash.
  Also present: an `inittab` respawn `/bin/sh` on `ttyS0`, and a `console` shell service.
- **Persistent install path.** `/media/flash/nvm` (writable yaffs2) is **first** in the app's
  `LD_LIBRARY_PATH` and `PATH` → the home for the map engine/libs later.
- **App layout.** `/application/bin/Launcher` (techwin Qt/DirectFB app). GPS services
  (`gps_server`/`gps_main`/`location_server`) exist in the SDK; many ATOTO-style services
  (disc/iosmirror/airplay/carlife) are present-but-`disabled` in `init.rc`.
- **Built the Phase 0 test kit** (`ondevice/` + staged ready-to-copy in `Documents/.../ondevice-test/`):
  `gemn_auto.sh` (live recon → `GEMN_RECON.txt`) + `fbtest` (fb geometry probe + colour bars).
- **Next (needs device):** run the kit → `GEMN_RECON.txt` gives the real screen res/pixel-format +
  GPS nodes, unblocking Phase 1 (raster map widget) and the Qt/DirectFB header sourcing for a proper
  graphics build.

### 2026-12-11 (later) — Phase 0 CONFIRMED ON-DEVICE ✅
First on-device run. v1 produced no file (the hook polls `df` for the *app* to mount the stick, and the app
hadn't mounted it); hardened to **v2** (remount the USB rw, write proof-of-life + `sync` early, run `fbtest`
from tmpfs) and changed the procedure to **open the USB source** so the app mounts the stick. Second run:
**colour bars appeared on screen** and `GEMN_RECON.txt` landed. Confirmed:
- **Code exec as root, no reflash** — process tree shows `mdev → usb_action_8368-U → gemn_auto.sh`.
- **Framebuffer** `/dev/fb0` "FB-O2-800x480": **800×480, 32bpp, virtual 800×960 (double-buffered,
  page-flip via yoffset), BGRA/ARGB32 LE** (R@16 G@8 B@0 A@24), line_length=3200. Raw draw **visible**.
- **2D** = Vivante **galcore** (DirectFB GAL blitter); no EGL/GLES userland → raster confirmed.
- **Touch** = `/dev/input/event3` "goodix-ts" (I2C, ABS); tslib tools on device.
- **App** = `/application/technbwin/bin/appman --dfb:no-layers-clear` (techwin; *not* "Launcher").
- **Writable install**: `/media/flash/nvm` (48M) + `/media/flash/userdata` (134M, ~135 free); rootfs/spsdk/spapp
  are squashfs RO; ~119 MB RAM free. DirectFB dev tooling (`directfb-config`, `dfbinfo`, …) + freetype/png/jpeg
  present on device.
- **GPS**: unit *has* GPS but the antenna was off during recon (user) → no fix/NMEA shown. Source = **NMEA on
  `/dev/ttyS3`** via `libgpsservice.so` → `libnmea.so` (emits Qt signals; shown in *System Information*). ttyS3 is
  held by appman → reuse `libgpsservice` in Phase 2 rather than opening the port directly.

**Phase 1 start (revised — raw framebuffer, no DirectFB headers):** the proven `fbtest` path means we can skip
DirectFB/Qt for the standalone prototype. Build `maptest` (static armhf): decode raster tiles with a vendored
single-header decoder (`stb_image`), blit the 800×480 BGRA tile grid to `/dev/fb0` (draw the visible page via
`yoffset`), read touch from `/dev/input/event3` for drag-pan + on-screen zoom zones; launch via the gemn_auto
hook; tiles from USB. Device also has `libpng16`/`libjpeg.so.62`/`libz` if we prefer dynamic decode later. Live
GPS (`libgpsservice`) and DirectFB compositing are **Phase 2** (DirectFB **1.6.3** confirmed; `.pc` +
`directfb-config` on device, headers not; `cust/include` holds only Sunplus audio headers).
**Open decision:** the test map area + on-USB tile layout (e.g. `tiles/{z}/{x}/{y}.png`).

### 2026-12-11 (later still) — Phase 1 host pipeline done (New England → PMTiles)
- Tile source: user's `tiles.wifidb.net`, style **WDB_OSM** (OSM + GEBCO/AW3D30 terrain shading), **256px**
  (right for the low-DPI 800×480 screen — 1:1 pixels, ~4× lighter decode than 512px). TileJSON
  `/styles/256/WDB_OSM.json`: world bounds, z0–20, PNG, ~145 KB/tile (rendered on the fly ~0.76 s each).
- Built **`tools/build-pmtiles.py`** — generic (tilejson/template + bbox + zoom range → PMTiles v3; disk-cached,
  parallel, dedups identical tiles). Needs the `pmtiles` pip pkg (WSL venv `/root/pmenv`).
- Test dataset generated & verified: **New England z5–9, 221 tiles, 23.5 MB** →
  `Documents/Pioneer-W3050NEX-firmware/map-data/newengland-z5-9.pmtiles` (bbox `-73.8,40.9,-66.8,47.5`). Tiles
  round-trip and are byte-identical to the server.
- **PMTiles layout the C reader must handle** (from this file): `tile_type=PNG`, `tile_compression=NONE` (tiles
  are raw PNG — just decode), `internal_compression=GZIP` (reader must gunzip the directory), root dir @127
  len 725, **`leaf_directory_length=0`** (all entries fit the root dir → no leaf traversal for this dataset),
  clustered, `tile_data_offset=1143`.
- **Next = Phase 1 device reader** (`maptest.c`): minimal PMTiles v3 reader (header + gunzip root dir + Hilbert
  tile-id lookup + byte-range tile read) + `stb_image` PNG decode + fb0 800×480 BGRA blit + `event3` touch
  pan/zoom. Validate the reader on the host (x86) against `newengland-z5-9.pmtiles` first, then cross-compile
  static armhf and run via the gemn_auto hook. Deeper zooms (z10–15) regen later with the same tool.

### 2026-12-11 — Phase 1 PMTiles reader built + validated on host ✅
- Vendored **`ondevice/third_party/stb_image.h`** — PNG decode (`stbi_load_from_memory`) *and* raw-DEFLATE
  inflate (`stbi_zlib_decode_noheader_buffer`) for the gzip'd directory. One dep, fully static.
- **`ondevice/pmtiles_reader.h`** — byte-range PMTiles v3 reader: header parse, gunzip the directory, Hilbert
  `zxy_to_tileid`, `find_tile` binary search, leaf-dir descent. Keeps the archive on disk (`FILE*` + `fseeko`),
  so RAM cost is ~just the directory + one tile.
- **`ondevice/pmt_hosttest.c`** — host harness (native x86). Extended `tools/build-pmtiles.py` with multi-region
  (`--region W,S,E,N:zmin:zmax`, repeatable) and built the merged test archive **New England z5–9 + Worcester/
  Rutland z10–14 = 540 tiles, 53.5 MB** → `map-data/newengland-worcester.pmtiles`.
- **Validated:** the C reader extracts tiles across z5–z14 **byte-identical to the Python `pmtiles` reader**
  (all md5s match), out-of-area tiles correctly report missing, header fields all parse correctly (540 root
  entries, no leaves). The Hilbert id + inflate + varint decode are therefore proven correct.
- **Next:** `maptest.c` — the on-device renderer: web-mercator map model (center lat/lon + zoom), blit the
  visible 256px tile grid to fb0 (800×480 BGRA, draw the visible page via `yoffset`), `event3` touch drag-pan +
  on-screen zoom buttons; cross-compile static armhf; launch via the gemn_auto hook.

### 2026-12-11 — Phase 1 RENDERER built + validated on host, staged for device ✅
- **`ondevice/maptest.c`** — web-mercator raster renderer. The compose core blits the visible 256px tile grid
  (for a center lat/lon + integer zoom) into an 800×480 RGBA buffer, with background fill for absent tiles, a
  centre marker, and the +/− zoom + quit UI. **Device** build drives `/dev/fb0` (RGBA→BGRA per `vinfo` offsets,
  draws both pages) and reads `/dev/input/event3` (abs-range-scaled) for drag-pan + button taps; **host** build
  (`-DMAPTEST_HOST`) renders one frame to PNG via vendored `stb_image_write.h`.
- Default centre **Worcester, MA @ z12** (a GPS fix overrides it in Phase 2). Zoom clamped to the archive range.
- **Validated on host** against `newengland-worcester.pmtiles`: z6 NE overview, z12 Worcester, z14 streets all
  compose correctly (`map-data/preview/*.png`). Cross-compiles **static armhf, Flags 0x5000400** (device match).
- **Kit staged** (`ondevice/maptest-kit/` + the physical stick): `gemn_auto.sh` launcher (copies `maptest` to
  tmpfs, backgrounds it, points it at the on-USB pmtiles), the `maptest` binary, and the pmtiles. `build.sh`
  builds everything; built binaries are gitignored.
- **Next (on device):** insert the stick → open the USB source → the map draws, centred on Worcester;
  drag to pan, +/− zoom, red X quits. Then **Phase 2**: slot hijack + live GPS via `libgpsservice`.

### 2026-12-11 — first on-device map run: it works, plus a framebuffer-contention fix
- **The map rendered on the unit.** Problem: `appman` (the stereo UI) and `maptest` both draw to the single
  `/dev/fb0`, so they "fight" — the screen flashes between the map and the USB browser / home screen. And our
  touch drags were *also* reaching `appman`, making *it* navigate (half of the flashing).
- **Fix (low-risk, default):** `maptest` now **`EVIOCGRAB`s** the touchscreen, so `appman` stops receiving our
  input (and, if it only repaints on input, goes idle), and it re-asserts the frame faster (~120 ms poll).
- **Opt-in `--pause-app` (off by default):** `SIGSTOP`s `appman` for a fully clean view. Riskier — `appman` pets
  the MCU (`libmcu.so` `glink_handle_mcu_renew` on a glink timer thread), so a long pause may make the MCU reset
  the unit; `maptest` + the launcher `SIGCONT` it on every exit path. The *kernel* watchdog is a separate
  `sp_wd_usr` daemon (PID 1001), so it's unaffected either way.
- **The real clean fix stays Phase 2:** slot hijack or a DirectFB overlay layer, so the map *composites* above
  `appman`'s layer instead of racing it on the same fb.

### 2026-12-11 — Phase 2 architecture mapped: it's a Qt plugin system ✅ (great news)
The stereo UI is modular. `appman` (`appmain::TaskMan::loadPlugins()`) loads each source as a **Qt plugin**
(`QPluginLoader`) from `/application/technbwin/plugins/lib*.so`. Every source plugin:
- exports `qt_plugin_instance` + `qt_plugin_query_metadata`, metadata IID **`com.technbwin.Qt.<Name>Plugin`**,
  className `Plugin1` (Qt5 qbjs in the `.qtmetadata` section; built with techwin's **"TenUI"** framework);
- implements a `Plugin` class: `sourceInterfaceID()`, `windowInterfaceID()`, `requestSourceInterface(int)`,
  **`requestWindowInterface(int)`** (returns the on-screen widget), over `SourceInterface` (play/pause/attribute)
  + `WindowInterface` + `cm::BaseWindow` (a QWidget base — `setStatusBar`, `setPopup`, `reTranslateUI`);
- its window is a real **QWidget** (e.g. `avin::MainWidget` / `AvIn_main_widget`) with `paintEvent`,
  `mousePressEvent`/`mouseReleaseEvent`, `showEvent`/`hideEvent` — **Qt paints it and delivers touch to it.**

Source list: `cm::LauncherManager::initList()` builds `QList<cm::SourceItem>`; `onSourceItemSelected(QModelIndex)`
opens the selected source's window. Inert slots **DAB(42,44)** and **SXM(32,32)** are the hijack targets.

**Integration approach (no fb fighting; touch handled by Qt):** build a **"Map" source plugin** (`libmap.so`) —
a `cm::BaseWindow`/QWidget that paints the raster map via `QPainter` + the existing PMTiles reader, with mouse
pan/zoom — and either **replace the inert `libdab.so`** (reuse IID `com.technbwin.Qt.DabPlugin`, so the existing
DAB slot opens our map) or register a new source. `appman` then hands our widget the screen + input through its
own DirectFB compositor. `maptest`'s render core (projection + tile blit + PMTiles reader) carries over directly.

**Models:** `libauxin.so` (avin, 72 KB — a real source+widget), `libdemo.so`/`libsourceoff.so` (minimal).
**Work needed:** (1) reconstruct the plugin/window/source interface ABI (vtable order + member layout) from a
simple plugin + libcommon; (2) set up a Qt **5.3.2** cross-build (headers + moc; link against the device's Qt
libs as sysroot); (3) build `libmap.so` with matching metadata + the map widget; (4) install to the plugins dir
(or `/media/flash/nvm`) and un-gate the slot. Open choice: **replace DAB vs SXM** (DAB = simpler stack).

### 2026-12-12 — Phase 2 `libmap.so` built + packed into firmware v6 ✅ (unflashed)
The minimal **Map source plugin** is built, link-verified, and repacked into a flashable image.

**Plugin (`ondevice/mapplugin/`, committed).** A no-moc Qt 5.3.2 plugin that replaces the inert `libdab.so`:
`map::Plugin`(AppPlugin) → `map::Window`(`cm::BaseWindow`) → `map::Widget`(QWidget, paints solid blue + "MAP")
+ `map::Source`. ABI reconstructed from the shipped plugins' vtables (`tw_interfaces.h`; see
[phase2-plugin-abi.md](phase2-plugin-abi.md)). QObject hooks hand-written; `.qtmetadata` reused verbatim from
`libdab.so`; C++ runtime static + a `compat.c` shim so the gcc-13 build imports **only GLIBC_2.4/2.17** (≤ the
device's 2.30). `readelf`: Machine ARM, exports `qt_plugin_instance`+`qt_plugin_query_metadata`, `.qtmetadata`
present. This first cut just proves the ABI loads + displays; the real `QPainter`+`pmtiles_reader` map replaces
`paintEvent()` once confirmed on-device.

**Firmware v6 (`tools/build-map-firmware.sh`).** Extract the **v5** app tree (all v3 + guideline + caution-blank
patches baked in), swap `plugins/libdab.so` ← our `libmap.so` (126 652 B, *smaller* than stock libdab 155 484 B —
no squashfs-budget risk), repack against the **stock** base with `tools/repack.sh` (regenerates all five device
gates). Pipeline proven **content-faithful**: re-running the pack on the un-swapped v5 tree reproduces v5's file
tree byte-for-byte (333-entry manifest identical); the only non-reproducible bytes are the squashfs `mkfs_time`
superblock stamp + a few packing bytes, which the device never checks. Post-build re-extraction confirms
`plugins/libdab.so` == `libmap.so` md5 and `libcamera.so`/`libinitial.so` unchanged from v5.

- v6: `Documents/Pioneer-W3050NEX-firmware/v6-map-plugin/update/CUST_PIO.BIN`  md5 `ae81cdec8e34365afeba0016a217fa5e` (per-build — the squashfs `mkfs_time` stamp changes each pack; the stable identity is `libmap.so` md5 `3223cef3…`)
- v5 (still on the test stick): md5 `e147b336500656f91b459664fae35b75`

**Flash order (recommended):** flash **v5** first (reverse-guidelines; low-risk, already staged) and confirm the
unit boots + the guidelines behave in-car. Only then flash **v6** — the riskiest test yet: `appman` `dlopen`s the
plugin **at boot**, and the reconstructed `cm::BaseWindow` ABI is first exercised when **DAB** is selected. Keep a
known-good image (v3/v5) + recovery ready ([RECOVERY.md](RECOVERY.md), [SAFETY.md](SAFETY.md)). Not yet flashed.
