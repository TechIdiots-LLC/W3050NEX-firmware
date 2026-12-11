# Phase 2 — plugin ABI reconstruction (DMH-W3050NEX "Map" source)

Goal: a `libmap.so` Qt plugin that replaces the inert `libdab.so`, so selecting the
DAB source opens our offline raster map inside `appman` (no framebuffer fighting;
Qt paints the widget and routes touch to it). No techwin SDK headers survived, so
the plugin / window / source interfaces are reconstructed from the shipped plugins
(local symbols are stripped, but dynamic symbols + relocations are enough).

## Architecture (confirmed)
- `appman` (`appmain::TaskMan::loadPlugins()`) loads each source as a **Qt plugin**
  (`QPluginLoader`) from `/application/technbwin/plugins/lib*.so`.
- Each plugin has metadata IID `com.technbwin.Qt.<Name>Plugin` (className `Plugin1`,
  Qt5 qbjs in `.qtmetadata`; built with techwin's "TenUI" framework) and a
  `Plugin : QObject, AppPlugin` implementing interface IID
  **`com.technbwin.Plugin.AppPlugin/1.0`**.
- `appman` qobject_casts the instance to `AppPlugin`, calls `windowInterfaceID()`
  then `requestWindowInterface(id)` → a `WindowInterface*`, displayed via
  `Screen::setCurrentWindow(WindowInterface*)` (+ `cm::StatusBarControl`).

## Plugin mechanism (from demo::Plugin disassembly)
`Plugin` object layout: `[0]` QObject (+primary vtable), `[8]` AppPlugin vtable,
`[12]` window ptr (lazy), `[16]` source ptr (lazy).
- `requestWindowInterface(id)`: if `id == windowInterfaceID()`, lazily
  `new MainWindow(this)` (demo window = 0x58 bytes), store at +12, and return
  `(WindowInterface*)((char*)window + 8)` — the WindowInterface base subobject.
- `requestSourceInterface(id)`: same pattern at +16 for the source object.
- `windowInterfaceID()` / `sourceInterfaceID()` return per-plugin constants
  (demo: window 30, source 46). Use DAB's ids (read from libdab next).
- `MainWindow : cm::BaseWindow`, and `cm::BaseWindow : public QWidget, public WindowInterface`.

## AppPlugin interface vtable — RECONSTRUCTED (exact order)
From `vtable for demo::Plugin` relocations. Secondary (AppPlugin, obj+8) sub-vtable:
```
  ~AppPlugin()                      (virtual dtor: D1 then D0 slot)
  create()                          -> plugin singleton factory
  windowInterfaceID()               -> int
  sourceInterfaceID()               -> int
  requestWindowInterface(int)       -> WindowInterface*
  requestSourceInterface(int)       -> SourceInterface*
```
Primary vtable (obj+0) = the 12 QObject slots
`[metaObject, qt_metacast, qt_metacall, ~D1, ~D0, event, eventFilter, timerEvent,
childEvent, customEvent, connectNotify, disconnectNotify]` then the same 5 AppPlugin
methods (`create, windowInterfaceID, sourceInterfaceID, requestWindowInterface,
requestSourceInterface`). Typeinfo is `__vmi_class_type_info` (QObject + AppPlugin).

## Still to reconstruct (next session)
- **WindowInterface** vtable — what `appman` calls on the returned window
  (show/hide/getWidget/enter/leave…): read `demo::MainWindow` / `cm::BaseWindow`'s
  WindowInterface sub-vtable + `appman::Screen::setCurrentWindow`.
- **SourceInterface** vtable order (`play`, `pause`, `attribute`, …; `SourceInterface`
  is a top-level class, IID `com.technbwin.Plugin.SourceInterface/1.0`).
- **cm::BaseWindow** declaration (to subclass); link against the device `libcommon.so`
  for its implementation rather than reimplementing it.
- DAB's `windowInterfaceID`/`sourceInterfaceID` constants + how the DAB slot is gated
  (so we can un-gate it) — from `libdab.so` + `cm::LauncherManager::initList()`.

## Build plan
1. Finish the interface reconstruction above (headers with exact vtable order).
2. Qt **5.3.2** cross-build: Qt 5.3.2 headers + a matching `moc`; link against the
   device `libQt5Core/Gui/Widgets` + `libcommon.so` (sysroot = extracted rootfs/app).
3. Build **`libmap.so`**: metadata IID `com.technbwin.Qt.DabPlugin`, an AppPlugin
   `Plugin`, and a `cm::BaseWindow` map widget — `paintEvent` → raster map via
   `QPainter` + `ondevice/pmtiles_reader.h`; `mousePress/Move/Release` → pan/zoom.
4. **De-risk first:** a minimal plugin whose window just paints a solid colour +
   label, to prove the reconstructed ABI loads and displays in the DAB slot without
   crashing `appman`. Then drop in the map renderer.
5. Install: replace `plugins/libdab.so` (reflash the app squashfs) or load from the
   writable `/media/flash/nvm`; un-gate the DAB slot. Recovery: keep stock
   `libdab.so`; A/B side-flip + UART remain the safety net.
```
