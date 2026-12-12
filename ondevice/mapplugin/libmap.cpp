/* libmap.cpp -- "Map" source plugin for the DMH-W3050NEX (Phase 2, MINIMAL test).
 * Replaces the inert libdab.so; selecting DAB opens this. This first version just
 * paints a solid colour + "MAP" to prove the reconstructed plugin ABI loads and
 * displays without crashing appman. The real raster map (QPainter + pmtiles_reader)
 * replaces paintEvent() once this is confirmed on-device.
 *
 * No moc (classes add no signals/slots): the QObject hooks are hand-written and
 * the plugin metadata is libdab's exact .qtmetadata bytes (qtmeta_gen.h). See
 * docs/phase2-plugin-abi.md.
 */
#include "tw_interfaces.h"
#include <QPainter>
#include <QPaintEvent>
#include <QFont>
#include <QColor>
#include <string.h>

namespace map {

/* the on-screen widget appman shows (via the window's mainWidget) */
class Widget : public QWidget {
public:
    Widget(QWidget *parent = 0) : QWidget(parent) {}
protected:
    void paintEvent(QPaintEvent *) {
        QPainter p(this);
        p.fillRect(rect(), QColor(18, 110, 200));          /* solid blue = "it works" */
        p.setPen(QColor(255, 255, 255));
        QFont f = p.font(); f.setPixelSize(56); p.setFont(f);
        p.drawText(rect(), Qt::AlignCenter, QString("MAP"));
    }
};

/* the window controller appman drives (cm::BaseWindow = QObject + WindowInterface) */
class Window : public cm::BaseWindow {
public:
    Window(QObject *parent = 0) : cm::BaseWindow(parent), m_w(0) {}
    void onCreate() {
        if (!m_w) { m_w = new Widget(); setMainWidget(m_w, 48); }
    }
    QString name() const { return QString("map"); }
    void keyEvent(KeyEvent *) {}
    int backEvent() { return 0; }
private:
    Widget *m_w;
};

/* minimal audio/control source (map has no audio) */
class Source : public QObject, public SourceInterface {
public:
    Source(QObject *parent = 0) : QObject(parent) {}
    const QMetaObject *metaObject() const { return &QObject::staticMetaObject; }
    void *qt_metacast(const char *s) {
        if (s && !strcmp(s, "com.technbwin.Plugin.SourceInterface/1.0"))
            return static_cast<SourceInterface *>(this);
        return QObject::qt_metacast(s);
    }
    int qt_metacall(QMetaObject::Call c, int id, void **a) { return QObject::qt_metacall(c, id, a); }
    QString name() const { return QString("map"); }
    void start(const QByteArray &) {}
    void stop(const QByteArray &) {}
    void keyEvent(KeyEvent *) {}
    int attribute() { return 0; }
};

/* the plugin object appman loads (QObject + AppPlugin) */
class Plugin : public QObject, public AppPlugin {
public:
    Plugin() : m_win(0), m_src(0) {}
    const QMetaObject *metaObject() const { return &QObject::staticMetaObject; }
    void *qt_metacast(const char *s) {
        if (s && !strcmp(s, "com.technbwin.Plugin.AppPlugin/1.0"))
            return static_cast<AppPlugin *>(this);
        return QObject::qt_metacast(s);
    }
    int qt_metacall(QMetaObject::Call c, int id, void **a) { return QObject::qt_metacall(c, id, a); }
    void create() {}
    QList<int> windowInterfaceID() { QList<int> l; l << 48 << 49 << 50; return l; }
    QList<int> sourceInterfaceID() { QList<int> l; l << 42 << 43 << 44; return l; }
    WindowInterface *requestWindowInterface(int id) {
        if (id == 48 || id == 49 || id == 50) {
            if (!m_win) m_win = new Window();
            return static_cast<WindowInterface *>(m_win);
        }
        return 0;
    }
    SourceInterface *requestSourceInterface(int id) {
        if (id == 42 || id == 43 || id == 44) {
            if (!m_src) m_src = new Source();
            return static_cast<SourceInterface *>(m_src);
        }
        return 0;
    }
private:
    Window *m_win;
    Source *m_src;
};

} // namespace map

/* ---- plugin entry points + metadata (no moc) ---- */
#include "qtmeta_gen.h"   /* .qtmetadata section = libdab's exact bytes */

extern "C" Q_DECL_EXPORT const char *qt_plugin_query_metadata() {
    return (const char *)qt_pluginMetaData;
}
extern "C" Q_DECL_EXPORT QObject *qt_plugin_instance() {
    static map::Plugin inst;
    return &inst;
}
