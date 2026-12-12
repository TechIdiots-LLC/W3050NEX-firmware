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

## Toolchain status (2026-12-11)
- **Qt 5.3.2 source** downloaded + extracted at WSL `/tmp/qt532/qtbase-opensource-src-5.3.2`.
- **Headers**: generated — `include/QtCore`, `include/QtGui`, `include/QtWidgets` (syncqt ran during configure).
- **qmake**: built OK on gcc 13 (`bin/qmake`, "QMake 3.0, Qt 5.3.2").
- **moc**: NOT built — Qt 5.3.2 `configure` aborts on gcc 13 before writing `qconfig.h`/`qmodule.pri`, so the
  native moc won't build without more config patching. The system moc is **5.15 → metaobject revision 8**, which
  is **incompatible** with the device's 5.3.2 runtime (rev 7). (Metaobject OutputRevision bumped 7→8 before 5.15,
  not a Qt6 thing as first assumed.)
- **Decision: build the plugin with NO moc.** Our classes add no new signals/slots, so:
  - `map::Plugin : QObject, AppPlugin` — hand-write `metaObject()` (return `&QObject::staticMetaObject` from the
    device lib, rev 7), `qt_metacall()` (delegate to QObject), and `qt_metacast()` to answer the interface IID:
    `if (!strcmp(s,"com.technbwin.Plugin.AppPlugin/1.0")) return static_cast<AppPlugin*>(this);` else delegate.
    (`qobject_cast<AppPlugin*>` passes that IID to `qt_metacast`, which is revision-independent.)
  - `map::Source : QObject, SourceInterface` — same, answering `com.technbwin.Plugin.SourceInterface/1.0`.
  - `map::Window : cm::BaseWindow` and `map::Widget : QWidget` — **no Q_OBJECT**; just override virtuals (they
    inherit the base metaobjects from the device `libcommon`/Qt, rev 7).
  - `qt_plugin_instance()` → the Plugin singleton; `qt_plugin_query_metadata()` → **libdab.so's exact
    `.qtmetadata` bytes** (objcopy them out; IID `com.technbwin.Qt.DabPlugin`, QBJS — guaranteed 5.3.2-readable).
- **Build:** `arm-linux-gnueabihf-g++ -fPIC -shared` with `-I` the 5.3.2 headers, **link against the device's**
  `libQt5Core/Gui/Widgets.so.5.3.2` + `libcommon.so.1.0.0` (from the extracted rootfs/app as sysroot). No static
  Qt, no moc.
- **Next:** reconstruct the interface headers (vtable orders above), extract libdab's metadata, write a MINIMAL
  plugin (`mainWidget()` = solid-colour QWidget), compile/link, drop into the v5 tree replacing `libdab.so`,
  repack → v6, flash, confirm the DAB slot opens it without crashing appman. Then the map widget.

## Complete build spec (all RE facts, 2026-12-11) — ready to write the plugin
Reconstruction is 100% done; this is the authority for writing `libmap.so`. (Wrong vtable slot = runtime crash,
NOT a compile error — transcribe orders exactly.)

### Interface IDs (reuse DAB's so the inert DAB slot maps to the map)
- `windowInterfaceID()` returns **`QList<int>`** = `{48,49,50}` (DAB's); `sourceInterfaceID()` returns `{42,43,44}`.
- `requestWindowInterface(int id)`: if `id∈{48,49,50}` → lazily `new map::Window`, return `(WindowInterface*)((char*)win+8)`; else `0`.
  (DAB does `subs r1,#48; cmp #2; bls`.) `requestSourceInterface(int)`: same for `{42,43,44}` → `map::Source`.
- `create()` = no-op (`bx lr`); treat as `void create()`.

### AppPlugin (secondary vtable order): `~` · `create()` · `windowInterfaceID()->QList<int>` · `sourceInterfaceID()->QList<int>` · `requestWindowInterface(int)->WindowInterface*` · `requestSourceInterface(int)->SourceInterface*`

### cm::BaseWindow : public QObject, public WindowInterface  (demo::MainWindow also : IAudioFocusChangeListener @+64)
Non-virtual helpers (link from libcommon, don't redeclare virtual): `setMainWidget(QWidget*, int)` [stores widget
@this+24, int@+12, sets geom 800x480], `deleteDelay()`. **Call `setMainWidget(myWidget, id)` in `onCreate()`** →
inherited `mainWidget()` (returns `*(QWidget**)(this+24)`) shows it. `attribute()` returns 7 (inherit).
Primary vtable virtuals IN ORDER (after the 12 QObject slots `[metaObject,qt_metacast,qt_metacall,~,~,event,
eventFilter,timerEvent,childEvent,customEvent,connectNotify,disconnectNotify]`):
```
onCreate() · onDestroy() · onShow() · onShow(QByteArray) · onHide() · onHide(QByteArray) · onEnter() · onExit()
onReleased() · attribute()->int · mainWidget()->QWidget* · setStatusBar(StatusBarInterface*)
setStatusBarAutoHide(bool) · setStatusBarVisible(bool) · setWindowAttribute(int,QVariant,bool)
setPopup(PopupInterface*) · popupBtnClicked(int,int) · popupClicked(int) · popupOutsideClicked(int)
popupTimeout(int) · popupResume(int) · setBackgroundVisible(int,bool) · backEvent()->int · setTranslation(QString)
dispatchEvent(QEvent*) · keyEvent(KeyEvent*) · reTranslateUI() · name() const ->QString
```
IAudioFocusChangeListener (2nd base @+64): `onAudioFocusChange(int)`, `clientId() const`. Include it in map::Window
to match DAB (clientId can return a default). **Overrides needed in map::Window:** `onCreate()` (build widget +
setMainWidget), `name()` (return a QString id), `backEvent()` (return 0/1), `keyEvent()` (optional). Inherit the rest.

### map::Widget : public QWidget — `paintEvent` fills a solid colour (test); later = the raster map + mouse pan/zoom.

### Qt-object hooks WITHOUT moc (classes have no new signals/slots)
`map::Plugin`/`map::Source` hand-write: `const QMetaObject* metaObject() const { return &QObject::staticMetaObject; }`,
`int qt_metacall(...) { return QObject::qt_metacall(...); }`, and `void* qt_metacast(const char* s)` answering the
interface IID (`"com.technbwin.Plugin.AppPlugin/1.0"` / `".../SourceInterface/1.0"`) then delegating to QObject.
`map::Window`/`map::Widget` need no Q_OBJECT (inherit base metaobjects).

### Plugin entry points + metadata
`extern "C" QObject* qt_plugin_instance()` → the singleton `map::Plugin`.
`.qtmetadata` section: embed libdab's exact 176 bytes (extracted to `/tmp/qt532/dab_qtmeta.bin`; "QTMETADATA  qbjs…"
IID `com.technbwin.Qt.DabPlugin`) via `__attribute__((section(".qtmetadata"), used))`.

### Build
`arm-linux-gnueabihf-g++ -fPIC -shared -O2 -march=armv7-a -mfpu=vfpv3 -mfloat-abi=hard -I<qt5.3.2 include> -o libmap.so <srcs>`
linking against the device `libQt5Core.so.5.3.2`, `libQt5Gui`, `libQt5Widgets`, `libcommon.so.1.0.0` (from the
extracted rootfs/app as the sysroot). No static Qt, no moc. Then: v5 app tree, replace `libdab.so` with `libmap.so`,
`tools/repack.sh` → v6; flash; select DAB → expect a solid-colour screen (not a crash).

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
