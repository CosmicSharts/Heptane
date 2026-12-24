#include "shell.h"
#include <KSystemClipboard>
#include <KIO/ApplicationLauncherJob>
#include <KIO/CommandLauncherJob>
#include <KIO/OpenUrlJob>
#include <KSharedConfig>
#include <KWayland/Client/connection_thread.h>
#include <KWayland/Client/registry.h>
#include <KWindowEffects>
#include <QtConcurrent>
#include <fcntl.h>
#include <pwd.h>
#include <unistd.h>

using namespace KWayland::Client;

Layer *dock(QWidget *w, Layer::Layer layer, Layer::Anchors anchors, int zone, Layer::KeyboardInteractivity keys) {
    w->setAttribute(Qt::WA_TranslucentBackground);
    w->setWindowFlag(Qt::FramelessWindowHint);
    w->winId();
    auto *l = Layer::get(w->windowHandle());
    l->setLayer(layer);
    l->setAnchors(anchors);
    l->setExclusiveZone(zone);
    l->setKeyboardInteractivity(keys);
    l->setActivateOnShow(keys != Layer::KeyboardInteractivityNone);
    l->setScope(QStringLiteral("heptane"));
    return l;
}

void copy(const QImage &image) {
    if (image.isNull()) return;
    auto *m = new QMimeData;
    m->setImageData(image);
    KSystemClipboard::instance()->setMimeData(m, QClipboard::Clipboard);
}

void present(QWidget *w, const char *id) {
    const QString own = QGuiApplication::desktopFileName();
    QGuiApplication::setDesktopFileName(QLatin1String(id));
    w->show();
    QGuiApplication::setDesktopFileName(own);
    w->activateWindow();
}

void frost(QWidget *w, const QRegion &region) {
    if (look::Glass::load().transparent) KWindowEffects::enableBlurBehind(w->windowHandle(), true, region);
    else KWindowEffects::enableBlurBehind(w->windowHandle(), false);
}

void frame(QPainter *p, const QRect &r, qreal radius) {
    const auto g = look::Glass::load();
    if (!g.transparent) look::panel(p, r, radius, look::vertical(r, {{0, g.flat(.04).rgba()}, {1, g.flat(-.04).rgba()}}), 0xc0101418, 0xb0ffffff);
    else look::panel(p, r, radius, look::vertical(r, {{0, 0x48ffffff}, {.3, 0x18ffffff}, {1, 0x10ffffff}}), 0xc8101418, 0xa8ffffff);
}

KConfigGroup settings(const char *group) {
    return KSharedConfig::openConfig(QStringLiteral("heptanerc"))->group(QLatin1String(group));
}

void launch(const KService::Ptr &app, const QList<QUrl> &urls, const QString &action) {
    if (!app) return;
    KIO::ApplicationLauncherJob *job = nullptr;
    if (!action.isEmpty())
        for (const auto &a : app->actions())
            if (a.name() == action) job = new KIO::ApplicationLauncherJob(a);
    if (!job) job = new KIO::ApplicationLauncherJob(app);
    job->setUrls(urls);
    job->start();
    if (app->noDisplay()) return;
    auto g = settings("Used");
    g.writeEntry(app->storageId(), g.readEntry(app->storageId(), 0) + 1);
    g.sync();
}

void launch(const QString &id) { launch(KService::serviceByStorageId(id)); }

void command(const QString &line, const QString &folder) {
    auto *job = new KIO::CommandLauncherJob(line);
    job->setWorkingDirectory(folder.isEmpty() ? QDir::homePath() : folder);
    job->start();
}

void open(const QUrl &url) {
    static const auto own = QStringLiteral("computer control games libraries network trash").split(u' ');
    if (own.contains(url.scheme()) || (url.isLocalFile() && QFileInfo(url.toLocalFile()).isDir())) return explore(url);
    auto *job = new KIO::OpenUrlJob(url);
    job->setRunExecutables(true);
    job->start();
}

void showMenu(QMenu *menu, QWidget *owner, QPoint local) {
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->winId();
    menu->windowHandle()->setTransientParent(owner->window()->windowHandle());
    menu->popup(owner->mapToGlobal(local));
}

QString userName() {
    const auto *u = getpwuid(getuid());
    const QString full = u ? QString::fromUtf8(u->pw_gecos).section(u',', 0, 0) : QString();
    return full.isEmpty() ? QString::fromLocal8Bit(u ? u->pw_name : "User") : full;
}

QPixmap userPicture(int size, qreal dpr) {
    const auto *u = getpwuid(getuid());
    for (const QString &f : {QDir::homePath() + "/.face", QStringLiteral("/var/lib/AccountsService/icons/%1").arg(u ? u->pw_name : ""),
                             QStringLiteral("/usr/share/heptane/users/default.png")}) {
        QImage i(f);
        if (i.isNull()) continue;
        QPixmap p = QPixmap::fromImage(i.scaled(QSize(size, size) * dpr, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
        p.setDevicePixelRatio(dpr);
        return p;
    }
    return look::icon(QStringLiteral("user-identity")).pixmap(QSize(size, size), dpr);
}

Windows *Windows::self() {
    static auto *w = new Windows;
    return w;
}

Windows::Windows() {
    auto *registry = new Registry(this);
    registry->create(ConnectionThread::fromApplication(this));
    connect(registry, &Registry::plasmaWindowManagementAnnounced, this, [=, this](quint32 name, quint32 version) {
        manager = registry->createPlasmaWindowManagement(name, version, this);
        connect(manager, &PlasmaWindowManagement::activeWindowChanged, this, &Windows::activeChanged);
        connect(manager, &PlasmaWindowManagement::windowCreated, this, [this](Window *w) {
            all << w;
            connect(w, &Window::unmapped, this, [this, w] { all.removeOne(w); Q_EMIT changed(); });
            connect(w, &QObject::destroyed, this, [this, w] { if (all.removeOne(w)) Q_EMIT changed(); });
            for (auto s : {&Window::titleChanged, &Window::appIdChanged, &Window::iconChanged, &Window::skipTaskbarChanged, &Window::minimizedChanged,
                           &Window::demandsAttentionChanged, &Window::parentWindowChanged})
                connect(w, s, this, &Windows::changed);
            Q_EMIT changed();
        });
    });
    registry->setup();
}

Window *Windows::active() const { return manager ? manager->activeWindow() : nullptr; }

void Windows::toggleDesktop() {
    if (!manager || manager->isShowingDesktop()) return;
    QList<QPointer<Window>> open;
    for (auto *w : std::as_const(all)) if (!w->isMinimized() && !w->skipSwitcher()) open << w;
    manager->setShowingDesktop(true);
    auto flip = [this](const QList<QPointer<Window>> &l, bool down) {
        for (const auto &w : l) if (w && w->isMinimized() != down) w->requestToggleMinimized();
        manager->setShowingDesktop(false);
    };
    if (open.isEmpty()) return flip(std::exchange(away, {}), false);
    away << open;
    QTimer::singleShot(210, this, [=] { flip(open, true); });
}

void Windows::peek(const QStringList &uuids) {
    auto m = QDBusMessage::createMethodCall("org.kde.KWin", "/org/kde/KWin/HighlightWindow", "org.kde.KWin.HighlightWindow", "highlightWindows");
    m << uuids;
    QDBusConnection::sessionBus().send(m);
}

QString Windows::title(Window *w) { return w->title().isEmpty() ? w->appId() : w->title(); }

QString brief(QDate d) {
    static const QString f = [] {
        QString s = QLocale().dateFormat(QLocale::ShortFormat);
        return s.contains(u"yyyy") ? s : s.replace(QStringLiteral("yy"), QStringLiteral("yyyy"));
    }();
    return QLocale().toString(d, f);
}
QString brief(QTime t) { return QLocale().toString(t, QLocale::ShortFormat); }
QString brief(const QDateTime &t) { return brief(t.date()) + u' ' + brief(t.time()); }

KService::Ptr Windows::app(Window *w) const {
    static QHash<QString, KService::Ptr> cache;
    QString id = w->appId();
    if (id.contains(u'/')) id = QFileInfo(id).completeBaseName();
    if (id.isEmpty()) id = w->resourceName();
    auto it = cache.constFind(id);
    if (it != cache.cend()) return *it;
    KService::Ptr s = KService::serviceByDesktopName(id);
    if (!s) s = KService::serviceByDesktopName(id.toLower());
    if (!s) s = KService::serviceByStorageId(id + ".desktop");
    if (!s)
        for (const auto &c : KService::allServices()) {
            const QString cls = c->property<QString>(QStringLiteral("StartupWMClass"));
            if (cls.compare(id, Qt::CaseInsensitive) == 0 || c->desktopEntryName().section(u'.', -1).compare(id, Qt::CaseInsensitive) == 0) {
                s = c;
                break;
            }
        }
    return cache[id] = s;
}

static void grab(const QString &method, const QVariantList &args, const QVariantMap &options, QObject *context, std::function<void(QImage)> done, QSize fit = {}) {
    int fd[2];
    if (pipe2(fd, O_CLOEXEC) < 0) return;
    auto m = QDBusMessage::createMethodCall("org.kde.KWin", "/org/kde/KWin/ScreenShot2", "org.kde.KWin.ScreenShot2", method);
    m.setArguments(args + QVariantList{options, QVariant::fromValue(QDBusUnixFileDescriptor(fd[1]))});
    ::close(fd[1]);
    auto *watch = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m), context);
    QObject::connect(watch, &QDBusPendingCallWatcher::finished, context, [watch, context, done, fit, in = fd[0]] {
        watch->deleteLater();
        const QDBusPendingReply<QVariantMap> r = *watch;
        if (r.isError()) return ::close(in), done({});
        const auto v = r.value();
        const QSize size(v["width"].toInt(), v["height"].toInt());
        const int stride = v["stride"].toInt(), format = v["format"].toInt();
        const qreal scale = v.value("scale", 1).toReal();
        QtConcurrent::run([=] {
            QImage img(size, QImage::Format(format));
            QByteArray line(stride, Qt::Uninitialized);
            for (int y = 0; y < size.height(); ++y) {
                for (int got = 0; got < stride;) {
                    const auto n = ::read(in, line.data() + got, stride - got);
                    if (n <= 0) return ::close(in), QImage();
                    got += int(n);
                }
                memcpy(img.scanLine(y), line.constData(), std::min<size_t>(stride, img.bytesPerLine()));
            }
            ::close(in);
            img.setDevicePixelRatio(scale);
            return fit.isEmpty() ? img : img.scaled(fit, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }).then(context, done);
    });
}

void Windows::capture(Window *w, QObject *context, std::function<void(QImage)> done, bool full) {
    grab(QStringLiteral("CaptureWindow"), {QString::fromUtf8(w->uuid())}, {{"include-decoration", full}, {"include-shadow", false}, {"native-resolution", full}, {"hide-caller-windows", false}}, context, [done](QImage i) { if (!i.isNull()) done(i); }, full ? QSize() : QSize(400, 300));
}

void Windows::captureScreen(const QString &name, QObject *context, std::function<void(QImage)> done) {
    grab(QStringLiteral("CaptureScreen"), {name}, {{"include-cursor", false}, {"native-resolution", true}, {"hide-caller-windows", false}}, context, done);
}
