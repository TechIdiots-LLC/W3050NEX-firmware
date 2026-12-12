# Map source plugin (`libmap.so`)

A techwin/TenUI source plugin for the DMH-W3050NEX. It replaces the inert
`plugins/libdab.so` so that selecting the **DAB** source opens our map instead.
Full reverse-engineering notes and the reconstructed ABI are in
[`../../docs/phase2-plugin-abi.md`](../../docs/phase2-plugin-abi.md).

This is the **minimal** version: the window paints a solid colour + "MAP" to
prove the plugin ABI loads and displays without crashing `appman`. The real
raster map (QPainter + `../pmtiles_reader.h`) replaces `Widget::paintEvent()`
once the plugin is confirmed on-device.

## Files

| File | Tracked | What |
|---|---|---|
| `tw_interfaces.h` | yes | Reconstructed interfaces: `SourceInterface`, `WindowInterface`, `AppPlugin`, and `cm::BaseWindow` (implemented in the device `libcommon.so`). Signatures reproduce the device mangled names + vtable slot order. |
| `libmap.cpp` | yes | The plugin: `map::Widget` (QWidget), `map::Window` (`cm::BaseWindow`), `map::Source`, `map::Plugin` (AppPlugin). Hand-written QObject hooks — **no moc**. |
| `compat.c` | yes | Glibc shim so a gcc-13 build imports nothing newer than the device's glibc 2.30 (`__libc_single_threaded`, `__isoc23_strtoul`). |
| `build.sh` | yes | Reproducible cross-compile + link. |
| `qtmeta_gen.h` | generated | `libdab.so`'s exact `.qtmetadata` bytes, embedded (so appman reads the same plugin IID/metadata). Produced by `build.sh`. |
| `libmap.so`, `*.o` | generated | Build outputs. |

## Why no moc

The device Qt is 5.3.2 (metaobject revision 7). A modern system `moc` (5.15)
emits revision 8, which `appman` rejects; the native 5.3.2 `moc` won't build on
gcc 13. So our classes add no signals/slots and the QObject hooks
(`metaObject`/`qt_metacall`/`qt_metacast`) are hand-written, and the plugin
metadata is reused verbatim from `libdab.so`.

## Build

Cross-compiles against Qt 5.3.2 **headers**, links against the **device's** Qt
libraries + `libcommon.so`, with the C++ runtime static. Done under WSL during
development. Override the paths via env vars (see the header of `build.sh`):

```sh
# one-time: get libdab's metadata bytes from the extracted stock app tree
objcopy -O binary --only-section=.qtmetadata /path/to/plugins/libdab.so dab_qtmeta.bin

QTINC=/tmp/qt532/qtbase-opensource-src-5.3.2/include \
QTLIBS=/tmp/pio/rootfs/qt/lib \
CMNLIB=/tmp/pio/app/technbwin/lib/libcommon.so.1 \
DABMETA=/tmp/qt532/dab_qtmeta.bin \
./build.sh
```

A good build reports `Machine: ARM`, exports `qt_plugin_instance` +
`qt_plugin_query_metadata`, carries a `.qtmetadata` section, and imports only
`GLIBC_2.4`/`GLIBC_2.17` symbol versions (both <= the device's 2.30).

## Install (into a firmware repack)

Rename the built `libmap.so` to `libdab.so` and drop it into the app tree's
`plugins/`, replacing the stock one, so only a single plugin claims the DAB IID.
`tools/repack.sh` then regenerates the integrity gates. See
`../../docs/phase2-plugin-abi.md` for the full repack recipe.

> **Flashing the plugin firmware is the riskiest on-device test so far.** The
> plugin is loaded by `appman` at boot; the window (and the reconstructed
> `cm::BaseWindow` ABI) is exercised when DAB is selected. Keep a known-good
> firmware (v3/v5) and recovery ready.
