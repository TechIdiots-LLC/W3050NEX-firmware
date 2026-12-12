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

## Full ABI — RECONSTRUCTED (2026-12-11, from libdemo .data.rel.ro relocations)
All vtables read from `libdemo.so` (`scratchpad/reloc_all.py`; local syms stripped but the
vtable slot relocations name every method). Complete contract for `libmap.so`.

### Window = `demo::MainWindow : cm::BaseWindow, IAudioFocusChangeListener`
`requestWindowInterface` returns `(WindowInterface*)(window + 8)`. **`cm::BaseWindow` is a
QObject-based controller, NOT a QWidget** = `cm::BaseWindow : public QObject, public
WindowInterface` (the +8 secondary base is the pure `WindowInterface` appman uses — its
sub-vtable is the `_ZThn8_` thunk list). Primary (`cm::BaseWindow`) vtable, after the QObject
slots, in order:
```
onCreate() · onDestroy() · onShow()/onShow(QByteArray) · onHide()/onHide(QByteArray)
onEnter() · onExit() · onReleased() · attribute() · mainWidget()  <-- returns the QWidget to show
setStatusBar(StatusBarInterface*) · setStatusBarAutoHide(bool) · setStatusBarVisible(bool)
setWindowAttribute(int,QVariant,bool) · setPopup(PopupInterface*)
popupBtnClicked(int,int) · popupClicked(int) · popupOutsideClicked(int) · popupTimeout(int) · popupResume(int)
setBackgroundVisible(int,bool) · backEvent() · setTranslation(QString) · dispatchEvent(QEvent*)
keyEvent(KeyEvent*) · reTranslateUI() · name() const
```
2nd base `IAudioFocusChangeListener` (@+64): `onAudioFocusChange(int)`, `clientId() const`.
**`mainWidget()` is the hook** — appman shows whatever QWidget it returns.

### Widget = a plain `QWidget` (e.g. `demo::MainWidget : public QWidget`)
Standard QWidget vtable with normal overrides — `paintEvent`, `mousePressEvent`,
`showEvent`/`hideEvent`. **The map renderer lives here** (paintEvent = QPainter blit of the
PMTiles tile grid; mouse = pan/zoom). The window's `onCreate`/`onShow` builds it; `mainWidget()`
returns it.

### `SourceInterface` (top-level class; `demo::Source : QObject, SourceInterface`)
After QObject: `name() const · start(QByteArray) · stop(QByteArray) · keyEvent(KeyEvent*) ·
attribute()`; plus `play()`/`pause()` (weak defaults, inherit). Map has no audio → a stub is enough.

### `libmap.so` design
- `map::Plugin : QObject, AppPlugin` — create / windowInterfaceID / sourceInterfaceID /
  requestWindowInterface (lazily `new map::Window`, return `(WindowInterface*)(win+8)`) / requestSourceInterface.
- `map::Window : cm::BaseWindow, IAudioFocusChangeListener` — override onCreate/onShow (build widget),
  `mainWidget()` (return it), name, attribute, keyEvent, backEvent, onAudioFocusChange, clientId.
- `map::Widget : QWidget` — paintEvent → raster map (QPainter + `ondevice/pmtiles_reader.h`); mouse → pan/zoom.
- `map::Source : QObject, SourceInterface` — stub.
- Metadata IID `com.technbwin.Qt.DabPlugin`, className `Plugin1` → the DAB slot opens us.

## Still to do
- Write minimal **headers** with these exact vtable orders (QObject/QWidget from Qt; reconstruct
  `AppPlugin`, `cm::BaseWindow`/`WindowInterface`, `SourceInterface`, `IAudioFocusChangeListener`,
  `StatusBarInterface`, `PopupInterface`, `KeyEvent`).
- DAB's `windowInterfaceID`/`sourceInterfaceID` constants + how the DAB slot is gated (to un-gate),
  from `libdab.so` + `cm::LauncherManager::initList()`.
- Base the final firmware on **v5**: drop `libmap.so` into the v5 app tree (replace `libdab.so`), repack → v6.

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
