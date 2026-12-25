#pragma once
#include "../lib/look.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <KService>
#include <KWayland/Client/plasmawindowmanagement.h>
#include <LayerShellQt/Window>
#include <QtDBus>

using Window = KWayland::Client::PlasmaWindow;
using Layer = LayerShellQt::Window;

constexpr int BarHeight = 40;

Layer *dock(QWidget *w, Layer::Layer layer, Layer::Anchors anchors, int zone = 0, Layer::KeyboardInteractivity keys = Layer::KeyboardInteractivityNone);
void frost(QWidget *w, const QRegion &region);
void frame(QPainter *p, const QRect &r, qreal radius = 6);
KConfigGroup settings(const char *group);
void launch(const KService::Ptr &app, const QList<QUrl> &urls = {}, const QString &action = {});
void launch(const QString &desktopId);
void command(const QString &line, const QString &folder = {});
void open(const QUrl &url);
void explore(const QUrl &url = {}, const QList<QUrl> &pick = {});
void control(const QString &page = {});
void present(QWidget *w, const char *id);
void copy(const QImage &image);
void showMenu(QMenu *menu, QWidget *owner, QPoint local);
QMenu *windowMenu(Window *w, bool caption, QWidget *owner);
void frameMenu(Window *w, QPoint at, bool caption, bool keys = false);
QPixmap userPicture(int size, qreal dpr);
QString userName();
QString brief(QDate d);
QString brief(QTime t);
QString brief(const QDateTime &t);

struct ControlPage { const char *id, *name, *icon, *group, *words; };
const QList<ControlPage> &controlPages();
QString controlTitle(const QString &id);
QString controlParent(const QString &id);

inline void hovered(QWidget *w, QEnterEvent *e) {
    QMouseEvent m(QEvent::MouseMove, e->position(), e->globalPosition(), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(w, &m);
}

class Windows : public QObject {
    Q_OBJECT
public:
    static Windows *self();
    QList<Window *> all;
    Window *active() const;
    void toggleDesktop();
    void peek(const QStringList &uuids);
    void capture(Window *w, QObject *context, std::function<void(QImage)> done, bool full = false);
    void captureScreen(const QString &name, QObject *context, std::function<void(QImage)> done);
    KService::Ptr app(Window *w) const;
    static QString title(Window *w);
Q_SIGNALS:
    void changed();
    void activeChanged();

private:
    Windows();
    KWayland::Client::PlasmaWindowManagement *manager = nullptr;
    QList<QPointer<Window>> away;
};

class Flyout : public QWidget {
public:
    Flyout(QSize content, const QString &link = {}, std::function<void()> go = {});
    void toggle();
    virtual void refresh() {}

protected:
    static constexpr int Edge = 8, Foot = 41;
    QRect body() const { return rect().adjusted(Edge, Edge, -Edge, -Edge); }
    QRect foot() const { return link.isEmpty() ? QRect() : QRect(Edge, height() - Edge - Foot, width() - 2 * Edge, Foot); }
    void paintEvent(QPaintEvent *) override;
    bool event(QEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    virtual void draw(QPainter *) {}
    QString link;
    QElapsedTimer closed;
};

struct TrayItem {
    QString service, path, id, tip, menu, category;
    QIcon icon;
    bool attention = false, passive = false;
};

class Tray : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierWatcher")
    Q_PROPERTY(QStringList RegisteredStatusNotifierItems READ registered)
    Q_PROPERTY(bool IsStatusNotifierHostRegistered READ yes)
    Q_PROPERTY(int ProtocolVersion READ zero)
public:
    static Tray *self();
    QList<TrayItem> items;
    void activate(int i, QPoint at);
    void context(int i, QWidget *owner, QPoint local);
    void scroll(int i, int delta);
    QStringList registered() const;
    bool yes() const { return true; }
    int zero() const { return 0; }
public Q_SLOTS:
    void RegisterStatusNotifierItem(const QString &service);
    void RegisterStatusNotifierHost(const QString &) {}
Q_SIGNALS:
    void changed();
    void StatusNotifierItemRegistered(const QString &);
    void StatusNotifierItemUnregistered(const QString &);
    void StatusNotifierHostRegistered();

private:
    Tray();
    void load(const QString &service, const QString &path);
    void drop(const QString &service);
private Q_SLOTS:
    void refresh(const QDBusMessage &m);
};

QMenu *remoteMenu(const QString &service, const QString &path, QWidget *parent);

class Audio : public QObject {
    Q_OBJECT
public:
    struct Stream { uint32_t index; QString name; QIcon icon; int volume; bool muted; };
    static Audio *self();
    int volume = 0;
    bool muted = false, ready = false;
    QString device;
    QList<Stream> streams;
    void set(int percent);
    void mute(bool on);
    void setStream(uint32_t index, int percent);
    void muteStream(uint32_t index, bool on);
    void ring(const QString &file);
    struct Impl;
Q_SIGNALS:
    void changed();

private:
    Audio();
    Impl *d;
};

struct Sound { const char *group, *id, *name, *file; };
extern const QList<Sound> sounds;
QString soundPath(const QString &name);
QString soundFor(const QString &event);
bool sound(const QString &event);

class Network : public QObject {
    Q_OBJECT
public:
    struct Spot { QString ssid, path, device, type; int strength; bool secure, active, known; };
    static Network *self();
    enum Kind { Offline, Wired, Wireless, Limited } kind = Offline;
    int strength = 0;
    QString name;
    QList<Spot> spots;
    void join(const Spot &s, const QString &password = {});
    void leave();
    void scan();
Q_SIGNALS:
    void changed();
    void failed(const QString &ssid, bool key);

private:
    Network();
    QString wanted, made;
    void update();
};

class Power : public QObject {
    Q_OBJECT
public:
    static Power *self();
    bool present = false, charging = false, full = false;
    int percent = 100, seconds = 0;
    QString profile() const;
    void setProfile(const QString &p);
    QString text() const;
    static void act(const QString &method);
    static void lock();
Q_SIGNALS:
    void changed();

private:
    Power();
private Q_SLOTS:
    void update();
};

inline QColor veil(bool lit) { return look::dark() ? QColor(12, 13, 16, lit ? 255 : 208) : QColor(255, 255, 255, lit ? 255 : 208); }
void applyDark(bool on);

namespace glyph {
void speaker(QPainter *p, const QRect &r, int volume, bool muted, QColor ink = Qt::white);
void network(QPainter *p, const QRect &r, Network::Kind kind, int strength);
void bars(QPainter *p, const QRect &r, int strength, QColor on, QColor off);
void battery(QPainter *p, const QRect &r, int percent, bool charging);
void flag(QPainter *p, const QRect &r, bool alert);
}

struct Note { uint id; QString app, title, body, icon; QImage image; QStringList actions; QDateTime when; bool urgent; };

class Notes : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")
public:
    static Notes *self();
    QList<Note> log;
    void act(uint id, const QString &key);
    void close(uint id, uint reason);
public Q_SLOTS:
    uint Notify(const QString &app, uint replaces, const QString &icon, const QString &title, const QString &body, const QStringList &actions, const QVariantMap &hints, int timeout);
    void CloseNotification(uint id) { close(id, 3); }
    QStringList GetCapabilities() { return {"body", "actions", "icon-static", "persistence"}; }
    QString GetServerInformation(QString &vendor, QString &version, QString &spec);
Q_SIGNALS:
    void NotificationClosed(uint id, uint reason);
    void ActionInvoked(uint id, const QString &key);
    void changed();

private:
    Notes();
    uint last = 0;
};

class Bar : public QWidget {
    Q_OBJECT
public:
    static Bar *self();
    struct Task {
        QString id;
        KService::Ptr app;
        QList<Window *> windows;
        bool pinned = false;
        QIcon icon;
        QColor hue;
        qreal progress = -1;
        int badge = 0;
    };
    QList<Task> tasks;
    void activateTask(int i, bool fresh = false);
    void pin(const QString &id, bool on);
    bool isPinned(const QString &id) const;
    int anchorX(QWidget *flyout) const;
    void setStartOpen(bool on) { startOpen = on; update(); }
    void restyle();
    void progress(const QString &id, qreal value);
    void focusTasks() { focus(Button); }
    void focusTray() { focus(Chevron); }

protected:
    void paintEvent(QPaintEvent *) override;
    void enterEvent(QEnterEvent *e) override { hovered(this, e); }
    void mouseMoveEvent(QMouseEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void leaveEvent(QEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    bool event(QEvent *) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dragMoveEvent(QDragMoveEvent *) override;
    void dropEvent(QDropEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void focusOutEvent(QFocusEvent *) override;

private:
    enum Part { Nothing, Orb, Button, Chevron, Item, Action, Battery, Net, Sound, Clock, Edge };
    void focus(Part part);
    void unfocus();
    void step(int by);
    void showHot();
    struct Hit {
        Part part = Nothing;
        int index = 0;
        bool operator==(const Hit &) const = default;
    };
    Bar();
    void rebuild();
    void arrange();
    Hit at(QPoint p) const;
    QRect rectOf(Hit h) const;
    void paintTask(QPainter *p, int i);
    void press(Hit h);
    void context(Hit h, QPoint at);
    void taskMenu(int i);
    void barMenu(QPoint at);
    QList<int> shownTray() const;

    QList<QPair<Hit, QRect>> zones;
    Hit hot, down;
    QPoint mouse, grab;
    bool dragging = false, startOpen = false, compact = false, keys = false;
    QTimer hover, peekTimer, dwell;
    friend class HiddenIcons;
private Q_SLOTS:
    void launcherEntry(const QString &uri, const QVariantMap &props);
};

class Preview : public QWidget {
    Q_OBJECT
public:
    static Preview *self();
    void show(int task, int centre);
    void hideSoon();
    void hideNow();
    void keep() { leave.stop(); }
    int task = -1;

protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;

private:
    Preview();
    QRect tile(int i) const;
    QRect cross(int i) const;
    void grab();
    QList<QPointer<Window>> windows;
    QHash<QString, QImage> shots;
    int hot = -1;
    bool overCross = false;
    QTimer leave, live, peek;
};

class Start : public QWidget {
    Q_OBJECT
public:
    static Start *self();
    void toggle();
    void warm();
    void fresh() { fill(); }

protected:
    void paintEvent(QPaintEvent *) override;
    void enterEvent(QEnterEvent *e) override { hovered(this, e); }
    void mouseMoveEvent(QMouseEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void leaveEvent(QEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    bool event(QEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;

private:
    enum View { Home, All, Search };
    struct Row {
        QString text;
        QIcon icon;
        KService::Ptr app;
        QString folder;
        QUrl url;
        QString page;
        int depth = 0;
        bool header = false, open = false, fresh = false;
    };
    struct Place {
        QString text, icon;
        std::function<void()> go;
        bool rule = false;
    };
    Start();
    void setView(View v);
    void fill();
    void find(const QString &text);
    void run(int i);
    void addGroup(const QString &path, int depth);
    int rowHeight() const { return view == Home ? 38 : view == All ? 20 : 22; }
    QRect list() const;
    QRect rowRect(int i) const;
    int under(QPoint q) const;
    QRect placeRect(int i) const;
    QRect allRect() const;
    QRect powerRect() const;
    QRect moreRect() const;
    void rowMenu(int i, QPoint at);
    void powerMenu();
    void move(int step);
    void dismiss();
    void glass();

    View view = Home;
    QList<Row> rows;
    QList<Place> places;
    QSet<QString> openFolders;
    QStringList index;
    QLineEdit *box;
    QScrollBar *bar;
    int hotRow = -1, hotPlace = -1, hotButton = 0;
    QElapsedTimer closed;
    QPoint pressAt;
};

class Desktop : public QWidget {
    Q_OBJECT
public:
    explicit Desktop(QScreen *screen);
    static void reload();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void leaveEvent(QEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dragMoveEvent(QDragMoveEvent *) override;
    void dropEvent(QDropEvent *) override;
    bool event(QEvent *) override;

private:
    struct Icon {
        QString name, key;
        QUrl url;
        QIcon icon;
        QPixmap thumb;
        bool link = false, selected = false;
        QPoint cell;
    };
    void scan();
    void arrange();
    void loadWallpaper();
    QRect iconRect(const Icon &i) const;
    int at(QPoint p) const;
    void launch(const Icon &i);
    void menu(QPoint at, int index);
    QList<QUrl> selection() const;
    void rename(int i);
    void shift(QPoint q);
    void land(const QList<QUrl> &l, QPoint q);

    bool primary;
    int size = 48;
    QList<Icon> icons;
    QList<QUrl> fresh;
    QPixmap wall;
    QFileSystemWatcher watch;
    QTimer later;
    int hot = -1, focus = -1;
    QPoint origin, current;
    bool band = false, dragging = false;
};

void runDialog();
bool runLine(const QString &line);
void aboutDialog();
void shutdownDialog();
void endSession(const QString &then);
void volumeMixer();
void securityScreen();
void startConsent();
void snippingTool();
void projector();
int brightness(int set = -1);
void stickyNotes(bool add = false);

