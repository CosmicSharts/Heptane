#include <KShell>
#include "shell.h"
#include "files.h"
#include <KIO/FileCopyJob>
#include <KIO/StatJob>
#include <QTemporaryDir>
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
    l->setScope(zone > 0 ? QStringLiteral("dock") : QStringLiteral("heptane"));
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
    static const auto own = QStringLiteral("computer control games libraries network search trash").split(u' ');
    if (own.contains(url.scheme()) || (url.isLocalFile() && (QFileInfo(url.toLocalFile()).isDir() || url.path().endsWith(QLatin1String(".search-ms"))))) return explore(url);
    if (files::zip(KFileItem(url))) return explore(files::zipped(url.toLocalFile()));
    if (files::zipped(url)) {
        auto *look = KIO::stat(url, KIO::HideProgressInfo);
        QObject::connect(look, &KJob::result, [look, url, w = QPointer(QApplication::activeWindow())] {
            if (look->error()) return void(QMessageBox::critical(w, files::shown(url), QCoreApplication::translate("dialogs", "Heptane cannot find '%1'. Make sure you typed the name correctly, and then try again.").arg(files::shown(url))));
            if (look->statResult().isDir()) return explore(url);
            QTemporaryDir dir(QDir::tempPath() + QStringLiteral("/Temp_XXXXXX"));
            if (!dir.isValid()) return;
            dir.setAutoRemove(false);
            const QUrl to = QUrl::fromLocalFile(dir.filePath(url.fileName()));
            if (files::unlock({url}, dir.path(), w, [to] { QFile::setPermissions(to.toLocalFile(), QFile::ReadOwner), open(to); })) return;
            QObject::connect(KIO::file_copy(url, to, 0400), &KJob::result, [to](KJob *j) { if (!j->error()) open(to); });
        });
        return;
    }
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

static QIcon sign(int kind) {
    QIcon icon;
    for (const auto mode : {QIcon::Normal, QIcon::Disabled})
        for (const int k : {1, 2}) {
            QPixmap m(QSize(16, 16) * k);
            m.fill(Qt::transparent), m.setDevicePixelRatio(k);
            QPainter p(&m);
            const QColor c = look::tone(mode == QIcon::Normal ? 0x000000 : 0x9a9a9a);
            auto box = [&](int x, int y, int w, int h) { p.fillRect(x, y, w, 2, c), p.fillRect(x, y, 1, h, c), p.fillRect(x + w - 1, y, 1, h, c), p.fillRect(x, y + h - 1, w, 1, c); };
            if (kind == 1) p.fillRect(4, 10, 7, 2, c);
            else if (kind == 2) box(3, 3, 10, 9);
            else if (kind == 3) p.setRenderHint(QPainter::Antialiasing), p.setPen(QPen(c, 1.9)), p.drawLine(QPointF(4.5, 4), QPointF(11.5, 11)), p.drawLine(QPointF(11.5, 4), QPointF(4.5, 11));
            else {
                box(5, 2, 8, 7), p.setCompositionMode(QPainter::CompositionMode_Clear), p.fillRect(2, 5, 9, 8, c), p.setCompositionMode(QPainter::CompositionMode_SourceOver);
                box(3, 6, 8, 7);
            }
            p.end();
            icon.addPixmap(m, mode);
        }
    return icon;
}

QMenu *windowMenu(Window *w, bool caption, QWidget *owner) {
    const QIcon pics[]{sign(0), sign(1), sign(2), sign(3)};
    const auto tr = [](const char *s) { return QCoreApplication::translate("Windows", s); };
    auto *m = new QMenu(owner);
    const bool min = w->isMinimized(), max = w->isMaximized(), full = w->isMaximizeable() || w->title().contains(QChar(0x2060));
    auto add = [&](QMenu *to, const QString &t, int pic, bool on, auto fn) { auto *a = to->addAction(pic < 0 ? QIcon() : pics[pic], t, w, fn); a->setEnabled(on); return a; };
    QAction *restore = nullptr, *grow = nullptr;
    if (full) restore = add(m, tr("&Restore"), 0, min || max, [w] { w->isMinimized() ? w->requestToggleMinimized() : w->requestToggleMaximized(); });
    add(m, tr("&Move"), -1, !min && !max && w->isMovable(), [w] { w->requestMove(); });
    if (full) {
        add(m, tr("&Size"), -1, !min && !max && w->isResizable(), [w] { w->requestResize(); });
        add(m, tr("Mi&nimize"), 1, !min && w->isMinimizeable(), [w] { w->requestToggleMinimized(); });
        grow = add(m, tr("Ma&ximize"), 2, !max && w->isMaximizeable(), [w] { w->requestToggleMaximized(); });
        m->addSeparator();
    }
    auto *close = add(m, tr("&Close"), 3, w->isCloseable(), [w] { w->requestClose(); });
    close->setShortcut(QKeySequence(Qt::ALT | Qt::Key_F4)), close->setShortcutContext(Qt::WidgetShortcut);
    m->setDefaultAction(min || (caption && max) ? restore : caption && grow && grow->isEnabled() ? grow : close);
    if (w->appId() == u"heptane-cmd" || w->appId() == u"heptane-terminal") {
        m->addSeparator();
        auto say = [w](const char *verb) { return [w, verb] { QDBusConnection::sessionBus().send(QDBusMessage::createSignal(QStringLiteral("/Frame"), QStringLiteral("org.heptane.Frame"), QStringLiteral("Console")) << qlonglong(w->pid()) << QString::fromLatin1(verb)); }; };
        auto *e = m->addMenu(tr("&Edit"));
        add(e, tr("Mar&k"), -1, true, say("mark"));
        add(e, tr("Cop&y") + QStringLiteral("\tEnter"), -1, true, say("copy"));
        add(e, tr("&Paste"), -1, true, say("paste"));
        add(e, tr("&Select All"), -1, true, say("all"));
        add(e, tr("Scro&ll"), -1, true, say("scroll"));
        add(e, tr("&Find..."), -1, true, say("find"));
        add(m, tr("&Defaults"), -1, true, say("defaults"));
        add(m, tr("&Properties"), -1, true, say("properties"));
    }
    return m;
}

void frameMenu(Window *w, QPoint at, bool caption, bool keys) {
    Desktop *on = nullptr;
    if (!caption) at = w->geometry().topLeft() + (w->isMaximized() ? QPoint(0, 22) : QPoint(8, 30));
    for (auto *t : QApplication::topLevelWidgets())
        if (auto *d = qobject_cast<Desktop *>(t); d && (!on || d->screen()->geometry().contains(at))) on = d;
    if (!on) return;
    const QRect s = on->screen()->geometry();
    auto *m = windowMenu(w, caption, on);
    if (QKeyEvent alt(QEvent::KeyPress, Qt::Key_Alt, Qt::NoModifier); keys) QCoreApplication::sendEvent(on->windowHandle(), &alt);
    showMenu(m, on, QPoint(std::clamp(at.x(), s.left(), s.right()), std::clamp(at.y(), s.top(), s.bottom())) - s.topLeft());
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
            auto noise = [w](const char *event) { if (!w->skipTaskbar()) sound(QLatin1String(event)); };
            QTimer::singleShot(0, w, [noise] { noise("window-new"); });
            connect(w, &Window::unmapped, this, [noise] { noise("window-close"); });
            connect(w, &Window::minimizedChanged, this, [w, noise] { noise(w->isMinimized() ? "window-minimized" : "window-unminimized"); });
            connect(w, &Window::maximizedChanged, this, [w, noise] { noise(w->isMaximized() ? "window-maximized" : "window-unmaximized"); });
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
    if (!s && !id.isEmpty())
        for (const auto &c : KService::allServices())
            if (c->isApplication() && !c->noDisplay() && QFileInfo(KShell::splitArgs(c->exec()).value(0)).fileName() == id) {
                s = c;
                break;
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
