#include "control.h"
#include "seek.h"
#include <KGlobalAccel>
#include <KIdleTime>
#include <KWindowSystem>
#include <Solid/DeviceNotifier>

void startPortal();
void installPackage(const QString &path);

static KConfigGroup memory() { return KSharedConfig::openConfig(QStringLiteral("heptane-places"), KConfig::SimpleConfig)->group(QStringLiteral("Windows")); }

class Shell : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.heptane.Shell")
public Q_SLOTS:
    void Start() { ::Start::self()->toggle(); }
    void Run() { runDialog(); }
    void Explore(const QString &url) { explore(url.isEmpty() ? QUrl() : files::parse(url)); }
    void Control(const QString &page) { control(page); }
    void Open(const QString &url) { open(files::parse(url)); }
    void ShowDesktop() { Windows::self()->toggleDesktop(); }
    void Lock() { Power::lock(); }
    void Security() { securityScreen(); }
    void End(const QString &method) { endSession(method); }
    void About() { aboutDialog(); }
    void Shutdown() { shutdownDialog(); }
    void Install(const QString &path) { installPackage(path); }
    void Wallpaper(const QString &path) { setWallpaper(path); }
    void Backdrop(const QString &path, const QString &how) {
        settings("Desktop").writeEntry("Position", how);
        setWallpaper(path);
    }
    QString Places() {
        QJsonObject o;
        const auto g = memory();
        for (const auto &k : g.keyList()) o[k] = QJsonArray::fromVariantList(QVariantList{g.readEntry(k, QList<int>{0, 0})[0], g.readEntry(k, QList<int>{0, 0}).value(1)});
        return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
    }
    QString Drives() {
        QStringList l;
        for (const auto &d : files::drives()) if (d.mounted && d.letter != u'C') l << d.letter + d.path;
        return l.join(u'|');
    }
    void Placed(const QString &app, const QString &at) { memory().writeEntry(app, at); }
    void Idle() { idleRules(); }
    void Snip() { snippingTool(); }
    void Sound(const QString &event) { sound(event); }
    void Frame(const QString &id, int x, int y, bool caption) { for (auto *w : std::as_const(Windows::self()->all)) if (w->uuid() == id.toUtf8()) return frameMenu(w, {x, y}, caption); }
    void Note() { stickyNotes(true); }
    QStringList Tasks() {
        QStringList l;
        for (auto *w : std::as_const(Windows::self()->all)) {
            if (w->skipTaskbar()) continue;
            const auto a = Windows::self()->app(w);
            l << QString::fromUtf8(w->uuid()) << Windows::title(w) << (a ? a->icon() : QString()) << QString::number(w->pid());
        }
        return l;
    }
    void EndTask(const QString &id) { for (auto *w : std::as_const(Windows::self()->all)) if (w->uuid() == id.toUtf8()) return w->requestClose(); }
    void SwitchTo(const QString &id) { for (auto *w : std::as_const(Windows::self()->all)) if (w->uuid() == id.toUtf8()) return w->requestActivate(); }
};

static void devices() {
    static QElapsedTimer last;
    const auto heard = [](const QString &id, const char *event) {
        if (!id.contains(u"/usb") && !id.startsWith(u"/org/freedesktop/UDisks2/block_devices/sd") && !id.startsWith(u"/org/freedesktop/UDisks2/block_devices/mmc")) return;
        if (!last.isValid() || last.elapsed() > 2000) sound(QLatin1String(event));
        last.start();
    };
    auto *n = Solid::DeviceNotifier::instance();
    QObject::connect(n, &Solid::DeviceNotifier::deviceAdded, n, [heard](const QString &id) { heard(id, "device-added"); });
    QObject::connect(n, &Solid::DeviceNotifier::deviceRemoved, n, [heard](const QString &id) { heard(id, "device-removed"); });
}

static void icons() {
    static QFileSystemWatcher w({QStringLiteral("/usr/share/icons/hicolor"), QStringLiteral("/usr/share/applications")});
    static QTimer t;
    t.setSingleShot(true), t.setInterval(1500);
    QObject::connect(&w, &QFileSystemWatcher::directoryChanged, &t, qOverload<>(&QTimer::start));
    QObject::connect(&t, &QTimer::timeout, qApp, [] {
        QIcon::setThemeSearchPaths(QIcon::themeSearchPaths());
        ::Start::self()->fresh();
        Desktop::reload();
        for (auto *x : QApplication::topLevelWidgets()) if (x->isVisible()) x->update();
    });
}

void idleRules() {
    auto *k = KIdleTime::instance();
    static bool wired = false, dark = false;
    static QHash<int, QString> rules;
    k->removeAllIdleTimeouts();
    rules.clear();
    auto c = KSharedConfig::openConfig(QStringLiteral("heptanerc"));
    c->reparseConfiguration();
    const auto g = settings("Power"), v = settings("Saver");
    if (g.readEntry("Presenting", false)) return;
    if (const int m = g.readEntry("DisplayOff", 10)) rules[k->addIdleTimeout(m * 60000)] = QStringLiteral("off");
    if (const int m = g.readEntry("Sleep", 30)) rules[k->addIdleTimeout(m * 60000)] = QStringLiteral("sleep");
    if (!v.readEntry("Name", QString()).isEmpty()) rules[k->addIdleTimeout(v.readEntry("Wait", 10) * 60000)] = QStringLiteral("saver");
    if (wired) return;
    wired = true;
    static QProcess show;
    QObject::connect(k, &KIdleTime::timeoutReached, k, [k](int id) {
        const QString rule = rules.value(id);
        const bool secure = settings("Saver").readEntry("Secure", false) && !settings("Saver").readEntry("Name", QString()).isEmpty();
        if (rule == u"sleep") {
            if (settings("Power").readEntry("Lock", true)) Power::lock();
            return Power::act(QStringLiteral("Suspend"));
        }
        if (rule == u"saver") return dark ? void() : show.start(QStringLiteral("heptane-saver"), secure ? QStringList{QStringLiteral("run"), settings("Saver").readEntry("Name", QString()), QStringLiteral("--lock")} : QStringList{QStringLiteral("run")});
        dark = true;
        if (show.state() != QProcess::NotRunning) {
            if (secure) Power::lock();
            show.terminate();
        }
        QProcess::startDetached(QStringLiteral("kscreen-doctor"), {QStringLiteral("--dpms"), QStringLiteral("off")});
        k->catchNextResumeEvent();
    });
    QObject::connect(k, &KIdleTime::resumingFromIdle, k, [] {
        if (dark) QProcess::startDetached(QStringLiteral("kscreen-doctor"), {QStringLiteral("--dpms"), QStringLiteral("on")});
        dark = false;
    });
}

static void media(const QString &method) {
    auto bus = QDBusConnection::sessionBus();
    for (const auto &n : bus.interface()->registeredServiceNames().value())
        if (n.startsWith(QLatin1String("org.mpris.MediaPlayer2."))) return void(bus.send(QDBusMessage::createMethodCall(n, "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.Player", method)));
}

static void shortcuts() {
    auto bind = [](const char *id, const QString &name, const QList<QKeySequence> &keys, auto go) {
        auto *a = new QAction(name, qApp);
        a->setObjectName(QLatin1String(id));
        QObject::connect(a, &QAction::triggered, qApp, go);
        KGlobalAccel::self()->setGlobalShortcut(a, keys);
    };
    const auto win = [](Qt::Key k, Qt::KeyboardModifiers m = {}) { return QKeySequence(QKeyCombination(Qt::MetaModifier | m, k)); };
    bind("start", QStringLiteral("Start"), {QKeySequence(Qt::Key_Meta), QKeySequence(Qt::CTRL | Qt::Key_Escape)}, [] { Start::self()->toggle(); });
    bind("explorer", QStringLiteral("Explorer"), {win(Qt::Key_E)}, [] { explore(QUrl(QStringLiteral("computer:/"))); });
    bind("run", QStringLiteral("Run"), {win(Qt::Key_R)}, [] { runDialog(); });
    bind("desktop", QStringLiteral("Show desktop"), {win(Qt::Key_D)}, [] { Windows::self()->toggleDesktop(); });
    bind("bar", QStringLiteral("Taskbar"), {win(Qt::Key_T)}, [] { Bar::self()->focusTasks(); });
    bind("tray", QStringLiteral("Notification area"), {win(Qt::Key_B)}, [] { Bar::self()->focusTray(); });
    bind("peek", QStringLiteral("Peek at desktop"), {win(Qt::Key_Space)}, [] {});
    QObject::connect(KGlobalAccel::self(), &KGlobalAccel::globalShortcutActiveChanged, qApp, [](QAction *a, bool on) {
        if (a->objectName() == u"peek") Windows::self()->peek(on ? QStringList{QStringLiteral("{00000000-0000-0000-0000-000000000000}")} : QStringList());
    });
    bind("window", QStringLiteral("Window menu"), {QKeySequence(Qt::ALT | Qt::Key_Space)}, [] { if (auto *w = Windows::self()->active()) frameMenu(w, {}, false, true); });
    bind("gadgets", QStringLiteral("Gadgets"), {win(Qt::Key_G)}, [] { QProcess::startDetached(QStringLiteral("heptane-gadgets"), {}); });
    bind("lock", QStringLiteral("Lock"), {win(Qt::Key_L)}, [] { Power::lock(); });
    bind("find", QStringLiteral("Search"), {win(Qt::Key_F)}, [] { explore(seek::url({}, {})); });
    bind("system", QStringLiteral("System"), {win(Qt::Key_Pause)}, [] { control(QStringLiteral("system")); });
    bind("ease", QStringLiteral("Ease of Access"), {win(Qt::Key_U)}, [] { control(QStringLiteral("ease")); });
    bind("project", QStringLiteral("Project"), {win(Qt::Key_P)}, [] { projector(); });
    bind("mobility", QStringLiteral("Mobility Center"), {win(Qt::Key_X)}, [] { control(QStringLiteral("mobility")); });
    bind("tasks", QStringLiteral("Task Manager"), {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Escape)}, [] { launch(QStringLiteral("heptane-taskmgr.desktop")); });
    bind("security", QStringLiteral("Security"), {QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Delete)}, [] { securityScreen(); });
    bind("snip", QStringLiteral("Snipping Tool"), {QKeySequence(Qt::META | Qt::SHIFT | Qt::Key_S)}, [] { snippingTool(); });
    bind("print", QStringLiteral("Copy screen"), {QKeySequence(Qt::Key_Print)}, [] { Windows::self()->captureScreen(QGuiApplication::primaryScreen()->name(), qApp, copy); });
    bind("printwindow", QStringLiteral("Copy window"), {QKeySequence(Qt::ALT | Qt::Key_Print)}, [] { if (auto *w = Windows::self()->active()) Windows::self()->capture(w, qApp, copy, true); });
    bind("minimize", QStringLiteral("Minimize all"), {win(Qt::Key_M)}, [] { for (auto *w : Windows::self()->all) if (!w->skipTaskbar() && !w->isMinimized()) w->requestToggleMinimized(); });
    bind("restore", QStringLiteral("Restore all"), {win(Qt::Key_M, Qt::ShiftModifier)}, [] { for (auto *w : Windows::self()->all) if (!w->skipTaskbar() && w->isMinimized()) w->requestToggleMinimized(); });
    for (int i = 0; i < 9; ++i) bind(qPrintable(QStringLiteral("task%1").arg(i + 1)), QStringLiteral("Taskbar %1").arg(i + 1), {win(Qt::Key(Qt::Key_1 + i))}, [i] { Bar::self()->activateTask(i); });
    auto *a = Audio::self();
    bind("up", QStringLiteral("Volume up"), {QKeySequence(Qt::Key_VolumeUp)}, [a] { a->set(a->volume + 2); });
    bind("down", QStringLiteral("Volume down"), {QKeySequence(Qt::Key_VolumeDown)}, [a] { a->set(a->volume - 2); });
    bind("mute", QStringLiteral("Mute"), {QKeySequence(Qt::Key_VolumeMute)}, [a] { a->mute(!a->muted); });
    bind("play", QStringLiteral("Play/Pause"), {QKeySequence(Qt::Key_MediaPlay), QKeySequence(Qt::Key_MediaTogglePlayPause)}, [] { media(QStringLiteral("PlayPause")); });
    bind("next", QStringLiteral("Next"), {QKeySequence(Qt::Key_MediaNext)}, [] { media(QStringLiteral("Next")); });
    bind("previous", QStringLiteral("Previous"), {QKeySequence(Qt::Key_MediaPrevious)}, [] { media(QStringLiteral("Previous")); });
    auto light = [](int step) { QProcess::startDetached(QStringLiteral("brightnessctl"), {QStringLiteral("set"), step > 0 ? QStringLiteral("5%+") : QStringLiteral("5%-")}); };
    bind("brighter", QStringLiteral("Brightness up"), {QKeySequence(Qt::Key_MonBrightnessUp)}, [light] { light(1); });
    bind("dimmer", QStringLiteral("Brightness down"), {QKeySequence(Qt::Key_MonBrightnessDown)}, [light] { light(-1); });
}

struct Local : QObject {
    using QObject::QObject;
    bool eventFilter(QObject *o, QEvent *e) override {
        if (auto *d = e->type() == QEvent::Show ? qobject_cast<QDialog *>(o) : nullptr; d && d->windowModality() == Qt::ApplicationModal) d->setAttribute(Qt::WA_ShowModal, false), d->setWindowModality(Qt::WindowModal);
        return false;
    }
};

int main(int argc, char **argv) {
    qputenv("QT_WAYLAND_DISABLE_WINDOWDECORATION", "1");
    QCoreApplication::setAttribute(Qt::AA_DontCreateNativeWidgetSiblings);
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("heptane-shell"));
    app.setDesktopFileName(QStringLiteral("heptane-shell"));
    app.setQuitOnLastWindowClosed(false);
    app.setWindowIcon(look::icon(QStringLiteral("heptane-explorer")));
    app.setFont(look::font());
    app.installEventFilter(new Local(&app));

    Shell shell;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerService(QStringLiteral("org.heptane.Shell"))) return 0;
    bus.registerObject(QStringLiteral("/Shell"), &shell, QDBusConnection::ExportAllSlots);
    files::setup();

    QHash<QScreen *, Desktop *> desks;
    auto add = [&](QScreen *s) { desks[s] = new Desktop(s); };
    Bar::self()->show();
    for (auto *s : app.screens()) add(s);
    QObject::connect(&app, &QGuiApplication::screenAdded, &app, add);
    QObject::connect(&app, &QGuiApplication::screenRemoved, &app, [&](QScreen *s) { delete desks.take(s); });
    QObject::connect(&app, &QGuiApplication::primaryScreenChanged, &app, [&] {
        qDeleteAll(desks);
        desks.clear();
        for (auto *s : app.screens()) add(s);
    });

    QTimer::singleShot(0, &app, [] {
        shortcuts();
        Notes::self();
        startPortal();
        startConsent();
        stickyNotes();
        idleRules();
        if (!KSharedConfig::openConfig(QStringLiteral("heptane-gadgets"))->group(QStringLiteral("Gadgets")).readEntry("List", QStringList()).isEmpty()) QProcess::startDetached(QStringLiteral("heptane-gadgets"), {});
        QProcess::startDetached(QStringLiteral("systemctl"), {QStringLiteral("--user"), QStringLiteral("start"), QStringLiteral("heptane-session.target")});
        if (settings("Sounds").readEntry("Startup", true) && !qEnvironmentVariableIsSet("HEPTANE_RESTARTED")) sound(QStringLiteral("desktop-login"));
        devices();
        icons();
    });
    QTimer::singleShot(1200, &app, [] { Start::self(); });
    if (auto g = settings("Explorer"); g.hasKey("Open")) {
        if (g.readEntry("Restore", false)) QTimer::singleShot(400, &app, [l = g.readEntry("Open", QStringList())] { for (const auto &u : l) explore(QUrl(u)); });
        g.deleteEntry("Open"), g.sync();
    }
    QTimer::singleShot(15000, &app, [] { Start::self()->warm(); });
    return app.exec();
}

#include "main.moc"
