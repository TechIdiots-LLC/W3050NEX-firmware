/* tw_interfaces.h -- reconstructed techwin/TenUI plugin interfaces for the
 * DMH-W3050NEX, derived from the shipped plugins' vtables (see
 * docs/phase2-plugin-abi.md). Signatures are chosen to reproduce the exact
 * mangled names + vtable slot order of the device libraries so our plugin links
 * against the device libcommon.so and appman calls the right slots.
 *
 * NO moc: our classes add no signals/slots; QObject hooks are hand-written.
 */
#ifndef TW_INTERFACES_H
#define TW_INTERFACES_H

#include <QObject>
#include <QWidget>
#include <QString>
#include <QByteArray>
#include <QList>
#include <QVariant>

/* opaque -- we only ever pass these as pointers, never dereference them */
class StatusBarInterface;
class PopupInterface;
class KeyEvent;

/* ---- SourceInterface  (IID com.technbwin.Plugin.SourceInterface/1.0) --------
 * secondary-vtable order: name, start, stop, pause, play, keyEvent, attribute */
class SourceInterface {
public:
    virtual ~SourceInterface() {}
    virtual QString name() const = 0;
    virtual void start(const QByteArray &) = 0;
    virtual void stop(const QByteArray &) = 0;
    virtual void pause() {}
    virtual void play() {}
    virtual void keyEvent(KeyEvent *) = 0;
    virtual int attribute() = 0;
};
Q_DECLARE_INTERFACE(SourceInterface, "com.technbwin.Plugin.SourceInterface/1.0")

/* ---- WindowInterface : the +8 base of cm::BaseWindow ------------------------
 * SECONDARY-vtable order (what appman calls on the window) */
class WindowInterface {
public:
    virtual ~WindowInterface() {}
    virtual QString name() const = 0;
    virtual void onCreate() = 0;
    virtual void onDestroy() = 0;
    virtual void onShow(const QByteArray &) = 0;
    virtual void onHide(const QByteArray &) = 0;
    virtual void onEnter() = 0;
    virtual void onExit() = 0;
    virtual void onReleased() = 0;
    virtual QWidget *mainWidget() = 0;
    virtual int attribute() = 0;
    virtual void setStatusBar(StatusBarInterface *) = 0;
    virtual void setStatusBarAutoHide(bool) = 0;
    virtual void setStatusBarVisible(bool) = 0;
    virtual void setBackgroundVisible(int, bool) = 0;
    virtual void setPopup(PopupInterface *) = 0;
    virtual void popupBtnClicked(int, int) = 0;
    virtual void popupClicked(int) = 0;
    virtual void popupOutsideClicked(int) = 0;
    virtual void popupTimeout(int) = 0;
    virtual void popupResume(int) = 0;
    virtual int backEvent() = 0;
    virtual void setTranslation(const QString &) = 0;
    virtual void dispatchEvent(QEvent *) = 0;
    virtual void keyEvent(KeyEvent *) = 0;
};

/* ---- AppPlugin  (IID com.technbwin.Plugin.AppPlugin/1.0) --------------------
 * secondary-vtable order: create, windowInterfaceID, sourceInterfaceID,
 * requestWindowInterface, requestSourceInterface */
class AppPlugin {
public:
    virtual ~AppPlugin() {}
    virtual void create() = 0;
    virtual QList<int> windowInterfaceID() = 0;
    virtual QList<int> sourceInterfaceID() = 0;
    virtual WindowInterface *requestWindowInterface(int) = 0;
    virtual SourceInterface *requestSourceInterface(int) = 0;
};
Q_DECLARE_INTERFACE(AppPlugin, "com.technbwin.Plugin.AppPlugin/1.0")

/* ---- cm::BaseWindow : public QObject, public WindowInterface ----------------
 * Implemented in the device libcommon.so. We declare it so we can subclass it;
 * virtuals are listed in the PRIMARY-vtable order; signatures match the device
 * mangled names so the un-overridden slots link against libcommon. The two
 * non-virtual helpers (setMainWidget/deleteDelay) are also in libcommon. */
namespace cm {
class BaseWindow : public QObject, public WindowInterface {
public:
    BaseWindow(QObject *parent = 0);   /* device ctor: _ZN2cm10BaseWindowC1EP7QObject */
    virtual ~BaseWindow() {}           /* device dtor is inline (not exported) -> inline here too */
    /* QObject slot cm::BaseWindow overrides */
    bool eventFilter(QObject *, QEvent *);
    /* cm::BaseWindow / WindowInterface virtuals, primary order */
    virtual void onCreate();
    virtual void onDestroy();
    virtual void onShow();
    virtual void onShow(const QByteArray &);
    virtual void onHide();
    virtual void onHide(const QByteArray &);
    virtual void onEnter();
    virtual void onExit();
    virtual void onReleased();
    virtual int attribute();
    virtual QWidget *mainWidget();
    virtual void setStatusBar(StatusBarInterface *);
    virtual void setStatusBarAutoHide(bool);
    virtual void setStatusBarVisible(bool);
    virtual void setWindowAttribute(int, QVariant, bool);
    virtual void setPopup(PopupInterface *);
    virtual void popupBtnClicked(int, int);
    virtual void popupClicked(int);
    virtual void popupOutsideClicked(int);
    virtual void popupTimeout(int);
    virtual void popupResume(int);
    virtual void setBackgroundVisible(int, bool);
    virtual int backEvent();
    virtual void setTranslation(const QString &);
    virtual void dispatchEvent(QEvent *);
    virtual void keyEvent(KeyEvent *);
    virtual void reTranslateUI();
    virtual QString name() const;
    /* non-virtual helpers (libcommon) */
    void setMainWidget(QWidget *, int);
    void deleteDelay();
};
} // namespace cm

#endif
