#include "files.h"
#include <KDesktopFile>
#include "folds.h"
#include <KIO/PreviewJob>
#include <QtConcurrent>

static QList<Desktop *> all;
static const QString Folder = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);

Desktop::Desktop(QScreen *s) : primary(s == QGuiApplication::primaryScreen()) {
    all << this;
    setScreen(s);
    setWindowTitle(QStringLiteral("Desktop"));
    setWindowFlag(Qt::FramelessWindowHint);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
    setAcceptDrops(true);
    setFocusPolicy(Qt::StrongFocus);
    connect(Folds::self(), &Folds::ready, this, [this] { update(); });
    winId();
    windowHandle()->setScreen(s);
    auto *l = Layer::get(windowHandle());
    l->setLayer(Layer::LayerBackground);
    l->setAnchors({Layer::AnchorTop | Layer::AnchorBottom | Layer::AnchorLeft | Layer::AnchorRight});
    l->setExclusiveZone(-1);
    l->setKeyboardInteractivity(Layer::KeyboardInteractivityOnDemand);
    l->setActivateOnShow(false);
    l->setScope(QStringLiteral("desktop"));
    resize(s->size());
    later.setSingleShot(true), later.setInterval(80);
    connect(&later, &QTimer::timeout, this, &Desktop::scan);
    if (primary) {
        QDir().mkpath(Folder);
        watch.addPath(Folder);
        connect(&watch, &QFileSystemWatcher::directoryChanged, &later, qOverload<>(&QTimer::start));
        scan();
    }
    loadWallpaper();
}

void Desktop::reload() { for (auto *d : std::as_const(all)) d->loadWallpaper(), d->scan(); }

void Desktop::loadWallpaper() {
    auto g = settings("Desktop");
    const QString file = g.readEntry("Wallpaper", QStringLiteral("/usr/share/heptane/wallpaper/default.jpg")), how = g.readEntry("Position", "Fill");
    const QColor base = g.readEntry("Color", QColor(0x1d5a8c));
    const QSize size = QWidget::size() * devicePixelRatioF();
    if (size.isEmpty()) return;
    const qreal dpr = devicePixelRatioF();
    QtConcurrent::run([=] {
        QImage out(size, QImage::Format_RGB32);
        out.fill(base);
        QImageReader r(look::night(file));
        r.setAutoTransform(true);
        const QSize real = r.size();
        if (!real.isValid()) return out;
        const bool turned = r.transformation() & QImageIOHandler::TransformationRotate90;
        QSize to = turned ? real.transposed() : real;
        if (how == u"Fill") to.scale(size, Qt::KeepAspectRatioByExpanding);
        else if (how == u"Fit") to.scale(size, Qt::KeepAspectRatio);
        else if (how == u"Stretch") to = size;
        if (to.width() < real.width() / 2) r.setScaledSize(turned ? (to * 2).transposed() : to * 2);
        QImage i = r.read();
        if (i.isNull()) return out;
        QPainter p(&out);
        if (how == u"Tile") p.fillRect(out.rect(), QBrush(i));
        else {
            if (i.size() != to) i = i.scaled(to, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            p.drawImage((size.width() - to.width()) / 2, (size.height() - to.height()) / 2, i);
        }
        return out;
    }).then(this, [this, dpr](QImage i) {
        wall = QPixmap::fromImage(std::move(i));
        wall.setDevicePixelRatio(dpr);
        if (!isVisible()) show();
        update();
    });
}

void Desktop::scan() {
    if (!primary) return;
    auto g = settings("Desktop");
    size = g.readEntry("IconSize", 48);
    QHash<QString, Icon> old;
    for (const auto &i : std::as_const(icons)) old[i.key] = i;
    const QString held = focus >= 0 && focus < icons.size() ? icons[focus].key : QString();
    icons.clear(), focus = hot = -1;
    if (g.readEntry("ShowIcons", true)) {
        const auto wanted = g.readEntry("Icons", QStringList{QStringLiteral("trash")});
        auto fixed = [&](const char *id, const QString &name, const QString &icon, const QUrl &u) {
            if (wanted.contains(QLatin1String(id))) icons << Icon{.name = name, .key = QStringLiteral("::") + QLatin1String(id), .url = u, .icon = look::icon(icon)};
        };
        fixed("home", userName(), QStringLiteral("user-home"), QUrl::fromLocalFile(QDir::homePath()));
        fixed("computer", tr("Computer"), QStringLiteral("computer"), QUrl(QStringLiteral("computer:/")));
        fixed("network", tr("Network"), QStringLiteral("network-workgroup"), QUrl(QStringLiteral("network:/")));
        const bool empty = QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Trash/files").isEmpty(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
        fixed("trash", tr("Recycle Bin"), empty ? QStringLiteral("user-trash") : QStringLiteral("user-trash-full"), QUrl(QStringLiteral("trash:/")));
        fixed("control", tr("Control Panel"), QStringLiteral("preferences-system"), QUrl(QStringLiteral("control:/")));
        static bool watching = false;
        if (const QString t = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Trash/files"; !watching && (QDir().mkpath(t), watch.addPath(t))) watching = true;

        const int system = icons.size();
        for (const auto &i : QDir(Folder).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot)) {
            Icon x{.key = i.fileName(), .url = QUrl::fromLocalFile(i.filePath())};
            const KFileItem item(x.url);
            if (files::guarded(item) && files::option("Protected", true)) continue;
            x.name = files::title(item);
            if (files::shortcut(item)) {
                const KDesktopFile f(i.filePath());
                x.name = f.readName(), x.link = true;
                x.icon = look::icon(f.readIcon(), QStringLiteral("application-x-executable"));
                if (x.name.isEmpty()) x.name = i.completeBaseName();
            } else {
                x.icon = item.isDir() ? files::iconFor(x.url) : look::icon(item.iconName(), QStringLiteral("text-x-generic"));
                x.link = i.isSymLink();
            }
            icons << x;
        }
        const QString sort = g.readEntry("Sort", "Name");
        std::stable_sort(icons.begin() + system, icons.end(), [&](const Icon &a, const Icon &b) {
            const QFileInfo x(a.url.toLocalFile()), y(b.url.toLocalFile());
            if (x.isDir() != y.isDir()) return x.isDir();
            if (sort == u"Size") return x.size() < y.size();
            if (sort == u"Date") return x.lastModified() > y.lastModified();
            if (sort == u"Type") return x.suffix() < y.suffix();
            return a.name.localeAwareCompare(b.name) < 0;
        });
    }
    if (!held.isEmpty()) for (int i = 0; i < icons.size(); ++i) if (icons[i].key == held) focus = i;
    KFileItemList want;
    for (auto &i : icons) {
        const auto o = old.value(i.key);
        i.selected = fresh.isEmpty() ? o.selected : fresh.contains(i.url), i.thumb = o.thumb;
        if (files::option("NoThumbs")) i.thumb = {};
        else if (i.thumb.isNull() && !i.link && i.url.isLocalFile() && !i.key.startsWith(u':')) want << KFileItem(i.url);
    }
    fresh.clear();
    arrange();
    if (want.isEmpty()) return;
    auto *job = new KIO::PreviewJob(want, QSize(size, size));
    job->setDevicePixelRatio(devicePixelRatioF());
    connect(job, &KIO::PreviewJob::gotPreview, this, [this](const KFileItem &f, const QPixmap &p) {
        for (auto &i : icons) if (i.url == f.url()) i.thumb = p, update(iconRect(i));
    });
}

static QSize cellFor(int size) { return size > 64 ? QSize(116, 140) : size > 40 ? QSize(75, 91) : QSize(75, 75); }

void Desktop::arrange() {
    const QSize c = cellFor(size);
    const int rows = std::max(1, (height() - Bar::self()->height() - 4) / c.height()), cols = std::max(1, width() / c.width());
    auto g = settings("Desktop");
    const bool automatic = g.readEntry("AutoArrange", false);
    auto places = KSharedConfig::openConfig(QStringLiteral("heptane-desktop"))->group(QStringLiteral("Places"));
    QSet<QPoint> taken;
    QList<Icon *> homeless;
    for (auto &i : icons) {
        const QPoint p = automatic ? QPoint(-1, -1) : places.readEntry(i.key, QPoint(-1, -1));
        if (p.x() < 0 || p.x() >= cols || p.y() >= rows || taken.contains(p)) homeless << &i;
        else i.cell = p, taken << p;
    }
    int n = 0;
    for (auto *i : homeless) {
        while (taken.contains({n / rows, n % rows})) ++n;
        i->cell = {n / rows, n % rows};
        taken << i->cell;
    }
    update();
}

QRect Desktop::iconRect(const Icon &i) const {
    const QSize c = cellFor(size);
    return {QPoint(i.cell.x() * c.width() + 1, i.cell.y() * c.height() + 2), c - QSize(2, 2)};
}

int Desktop::at(QPoint p) const {
    for (int i = 0; i < icons.size(); ++i) if (iconRect(icons[i]).contains(p)) return i;
    return -1;
}

void Desktop::paintEvent(QPaintEvent *e) {
    QPainter p(this);
    if (wall.isNull()) p.fillRect(e->rect(), QColor(0x1d5a8c));
    else for (const auto &r : e->region()) p.drawPixmap(r, wall, QRectF(QPointF(r.topLeft()) * wall.devicePixelRatio(), QSizeF(r.size()) * wall.devicePixelRatio()).toRect());
    p.setRenderHint(QPainter::Antialiasing);
    const QFont f = look::font();
    for (int n = 0; n < icons.size(); ++n) {
        const Icon &i = icons[n];
        const QRect r = iconRect(i);
        if (!e->region().intersects(r.adjusted(0, 0, 0, 40))) continue;
        const QRect text(r.left() + 1, r.top() + size + 8, r.width() - 2, 200);
        QTextLayout t(i.name, f);
        QTextOption o(Qt::AlignHCenter);
        o.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        t.setTextOption(o);
        const int most = i.selected ? 8 : 2;
        QStringList lines;
        t.beginLayout();
        while (true) {
            auto l = t.createLine();
            if (!l.isValid()) break;
            l.setLineWidth(text.width());
            if (lines.size() == most - 1 && l.textStart() + l.textLength() < i.name.size()) {
                lines << QFontMetrics(f).elidedText(i.name.mid(l.textStart()), Qt::ElideRight, text.width());
                break;
            }
            lines << i.name.mid(l.textStart(), l.textLength()).trimmed();
        }
        t.endLayout();
        const int line = 15;
        if (i.selected || n == hot) {
            const QRect b(r.left(), r.top(), r.width(), std::max(size + 10 + int(lines.size()) * line + 3, i.selected ? 0 : r.height() - 4));
            const bool on = i.selected, over = n == hot;
            look::panel(&p, b, 3, look::vertical(b, {{0, on ? over ? 0x80d4e8fb : 0x68c8e0f8 : 0x40e4f0fc}, {1, on ? over ? 0x90a8d0f8 : 0x7090c0f0 : 0x4cc0dcf8}}), on ? 0xb0a8d4fc : 0x90b8dcfc, 0x60ffffff);
        }
        const QPoint c(r.center().x() - size / 2 + 1, r.top() + 4);
        if (const QPixmap m = i.icon.name() == u"folder" ? Folds::self()->get(KFileItem(i.url), size, this) : QPixmap(); !m.isNull()) p.drawPixmap(c, m);
        else if (!i.thumb.isNull()) {
            const QSizeF s = i.thumb.deviceIndependentSize();
            p.drawPixmap(QPointF(r.center().x() - s.width() / 2 + 1, r.top() + 4 + size - s.height()), i.thumb);
        } else p.drawPixmap(c, look::pixmap(i.icon, size, this));
        if (i.link) p.drawPixmap(c.x(), c.y() + size - 16, look::pixmap(look::icon(QStringLiteral("emblem-symbolic-link")), 16, this));
        for (int k = 0; k < lines.size(); ++k)
            look::halo(&p, QRect(text.left(), text.top() + k * line, text.width(), line), Qt::AlignHCenter | Qt::AlignVCenter, lines[k], f, Qt::white, QColor(0, 0, 0, 170), 3);
    }
    if (band) {
        const QRect b = QRect(origin, current).normalized();
        p.setRenderHint(QPainter::Antialiasing, false);
        p.fillRect(b, QColor(51, 153, 255, 80));
        p.setPen(QColor(51, 153, 255));
        p.drawRect(b.adjusted(0, 0, -1, -1));
    }
}

QList<QUrl> Desktop::selection() const {
    QList<QUrl> l;
    for (const auto &i : icons) if (i.selected && !i.key.startsWith(u':')) l << i.url;
    return l;
}

void Desktop::mousePressEvent(QMouseEvent *e) {
    setFocus();
    const QPoint q = e->position().toPoint();
    const int i = at(q);
    origin = current = q;
    const bool add = e->modifiers() & Qt::ControlModifier;
    if (i < 0) {
        if (!add) for (auto &x : icons) x.selected = false;
        band = e->button() == Qt::LeftButton;
    } else if (add) icons[i].selected = !icons[i].selected;
    else if (!icons[i].selected) for (int k = 0; k < icons.size(); ++k) icons[k].selected = k == i;
    focus = i;
    update();
}

void Desktop::mouseMoveEvent(QMouseEvent *e) {
    const QPoint q = e->position().toPoint();
    if (band) {
        const QRect was = QRect(origin, current).normalized();
        current = q;
        const QRect b = QRect(origin, current).normalized();
        for (auto &i : icons) i.selected = iconRect(i).intersects(b);
        return update(was.united(b).adjusted(-90, -120, 90, 120));
    }
    if (e->buttons() & (Qt::LeftButton | Qt::RightButton) && focus >= 0 && !dragging && (q - origin).manhattanLength() > 8) {
        const bool right = !(e->buttons() & Qt::LeftButton);
        if (right && selection().isEmpty()) return;
        dragging = true;
        auto *data = new QMimeData;
        data->setUrls(selection());
        data->setData(QStringLiteral("application/x-heptane-desktop"), "1");
        const auto &i = icons[focus];
        const QPixmap pic = i.thumb.isNull() ? look::pixmap(i.icon, size, this) : i.thumb;
        if (right) return files::pull(this, data, pic), void(dragging = false);
        auto *drag = new QDrag(this);
        drag->setMimeData(data);
        drag->setPixmap(pic);
        drag->setHotSpot({size / 2, size / 2});
        drag->exec(Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, Qt::MoveAction);
        dragging = false;
        return;
    }
    const int now = at(q);
    setCursor(now >= 0 && files::option("SingleClick") ? Qt::PointingHandCursor : Qt::ArrowCursor);
    if (now != hot) {
        const int was = hot;
        hot = now;
        for (int i : {was, now}) if (i >= 0 && i < icons.size()) update(iconRect(icons[i]).adjusted(0, 0, 0, 40));
    }
}

void Desktop::mouseReleaseEvent(QMouseEvent *e) {
    const QPoint q = e->position().toPoint();
    if (band) band = false, update();
    if (e->button() == Qt::RightButton) return menu(q, at(q));
    if (const int i = at(q); e->button() == Qt::LeftButton && i >= 0 && i == focus && !e->modifiers() && files::option("SingleClick")) launch(icons[i]);
}

void Desktop::mouseDoubleClickEvent(QMouseEvent *e) {
    const int i = at(e->position().toPoint());
    if (i >= 0 && e->button() == Qt::LeftButton && !files::option("SingleClick")) launch(icons[i]);
}

void Desktop::launch(const Icon &i) { open(i.url); }

void Desktop::rename(int n) {
    if (n < 0 || n >= icons.size() || icons[n].key.startsWith(u':')) return;
    const Icon i = icons[n];
    const QRect r = iconRect(i);
    const QString ext = i.link || QFileInfo(i.url.toLocalFile()).isDir() ? QString() : files::suffix(i.url.fileName());
    auto *box = new QLineEdit(i.link ? i.name : i.url.fileName().chopped(ext.size()), this);
    box->setAlignment(Qt::AlignCenter);
    box->setFont(look::font());
    box->setFrame(false);
    box->setStyleSheet(QStringLiteral("QLineEdit{background:white;border:1px solid black;padding:0}"));
    box->setGeometry(r.left(), r.top() + size + 7, r.width(), 19);
    box->show();
    box->setFocus();
    const int dot = box->text().lastIndexOf(u'.');
    box->setSelection(0, dot > 0 && !i.link && ext.isEmpty() ? dot : box->text().size());
    connect(box, &QLineEdit::editingFinished, this, [=, this] {
        if (box->property("done").toBool()) return;
        box->setProperty("done", true);
        const QString name = box->text().trimmed();
        box->deleteLater();
        setFocus();
        if (name.isEmpty() || name == i.name) return;
        if (i.link && i.key.endsWith(QLatin1String(".desktop"))) {
            KDesktopFile f(i.url.toLocalFile());
            f.desktopGroup().writeEntry("Name", name);
            f.sync();
            return scan();
        }
        auto places = KSharedConfig::openConfig(QStringLiteral("heptane-desktop"))->group(QStringLiteral("Places"));
        places.writeEntry(name + ext, i.cell);
        places.sync();
        files::rename(i.url, name + ext, this);
    });
}

void Desktop::keyPressEvent(QKeyEvent *e) {
    const auto urls = selection();
    if (e->matches(QKeySequence::Copy)) return files::clip(urls, false);
    if (e->matches(QKeySequence::Cut)) return files::clip(urls, true);
    if (e->matches(QKeySequence::Paste)) return files::paste(QUrl::fromLocalFile(Folder), this, false, [this](const auto &l) { fresh = l, later.start(); });
    if (e->matches(QKeySequence::Undo)) return files::undo(this);
    if (e->matches(QKeySequence::SelectAll)) {
        for (auto &i : icons) i.selected = true;
        return update();
    }
    switch (e->key()) {
    case Qt::Key_Delete: e->modifiers() & Qt::ShiftModifier ? files::erase(urls, this) : files::trash(urls, this); return;
    case Qt::Key_F2: return rename(focus);
    case Qt::Key_F5: return scan();
    case Qt::Key_F4: if (e->modifiers() & Qt::AltModifier) shutdownDialog(); return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (e->modifiers() & Qt::AltModifier) return files::properties(urls, this);
        for (const auto &i : std::as_const(icons)) if (i.selected) launch(i);
        return;
    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_Left:
    case Qt::Key_Right: {
        if (icons.isEmpty()) return;
        const QPoint from = focus < 0 ? QPoint(0, -1) : icons[focus].cell, step(e->key() == Qt::Key_Right ? 1 : e->key() == Qt::Key_Left ? -1 : 0, e->key() == Qt::Key_Down ? 1 : e->key() == Qt::Key_Up ? -1 : 0);
        int best = -1, cost = INT_MAX;
        for (int i = 0; i < icons.size(); ++i) {
            const QPoint d = icons[i].cell - from;
            const int along = d.x() * step.x() + d.y() * step.y(), off = std::abs(d.x() * step.y()) + std::abs(d.y() * step.x());
            if (along > 0 && along + off * 3 < cost) best = i, cost = along + off * 3;
        }
        if (best < 0) return;
        for (int i = 0; i < icons.size(); ++i) icons[i].selected = i == best;
        focus = best;
        return update();
    }
    default: break;
    }
    const QString t = e->text();
    if (t.isEmpty() || !t[0].isPrint()) return;
    for (int k = 1; k <= icons.size(); ++k) {
        const int i = (focus + k + icons.size()) % icons.size();
        if (!icons[i].name.startsWith(t, Qt::CaseInsensitive)) continue;
        for (int n = 0; n < icons.size(); ++n) icons[n].selected = n == i;
        focus = i;
        return update();
    }
}

void Desktop::menu(QPoint at, int n) {
    auto *m = new QMenu(this);
    auto g = settings("Desktop");
    if (n >= 0) {
        const Icon i = icons[n];
        if (!i.key.startsWith(u':')) {
            KFileItemList l;
            for (const auto &u : selection()) l << KFileItem(u);
            files::itemMenu(m, l, this, [this] { for (const auto &x : std::as_const(icons)) if (x.selected) launch(x); }, [=, this] { for (int k = 0; k < icons.size(); ++k) if (icons[k].key == i.key) return rename(k); });
            return showMenu(m, this, at);
        }
        m->setDefaultAction(m->addAction(tr("Open"), this, [=, this] { launch(i); }));
        if (i.key == u"::trash") m->addAction(tr("Empty Recycle Bin"), this, [this] { files::emptyTrash(this); })->setEnabled(i.icon.name() == u"user-trash-full");
        if (i.key == u"::computer") m->addAction(look::icon(QStringLiteral("security-high")), tr("Manage"), [] { control(QStringLiteral("hardware")); });
        m->addSeparator();
        m->addAction(tr("Create shortcut"), this, [=, this] { files::shortcut({i.url}, QUrl::fromLocalFile(Folder), this); });
        m->addAction(tr("Delete"), this, [=, this] {
            auto g = settings("Desktop");
            auto l = g.readEntry("Icons", QStringList{QStringLiteral("trash")});
            l.removeAll(i.key.mid(2));
            g.writeEntry("Icons", l);
            g.sync();
            scan();
        });
        m->addSeparator();
        m->addAction(tr("Properties"), this, [=, this] { i.key == u"::computer" ? control(QStringLiteral("system")) : i.key == u"::network" ? control(QStringLiteral("network")) : files::properties({i.url}, this); })->setVisible(i.key != u"::control");
        return showMenu(m, this, at);
    }
    auto save = [this](const char *k, const QVariant &v) {
        auto g = settings("Desktop");
        g.writeEntry(k, v);
        g.sync();
        scan();
    };
    auto *view = m->addMenu(tr("View"));
    auto *sizes = new QActionGroup(view);
    for (auto [name, s] : {std::pair{"Large icons", 96}, {"Medium icons", 48}, {"Small icons", 32}}) {
        auto *a = view->addAction(tr(name), this, [=] { save("IconSize", s); });
        a->setCheckable(true), a->setChecked(size == s), sizes->addAction(a);
    }
    view->addSeparator();
    auto toggle = [&](const char *name, const char *k, bool d) {
        auto *a = view->addAction(tr(name));
        a->setCheckable(true), a->setChecked(g.readEntry(k, d));
        connect(a, &QAction::toggled, this, [=](bool on) { save(k, on); });
    };
    toggle("Auto arrange icons", "AutoArrange", false);
    view->addSeparator();
    toggle("Show desktop icons", "ShowIcons", true);
    auto *sort = m->addMenu(tr("Sort by"));
    for (auto [name, k] : {std::pair{"Name", "Name"}, {"Size", "Size"}, {"Item type", "Type"}, {"Date modified", "Date"}})
        sort->addAction(tr(name), this, [=, this] {
            KSharedConfig::openConfig(QStringLiteral("heptane-desktop"))->deleteGroup(QStringLiteral("Places"));
            save("Sort", QString::fromLatin1(k));
        });
    m->addAction(tr("Refresh"), this, &Desktop::scan);
    m->addSeparator();
    m->addAction(tr("Paste"), this, [this] { files::paste(QUrl::fromLocalFile(Folder), this, false, [this](const auto &l) { fresh = l, later.start(); }); })->setEnabled(files::canPaste());
    m->addAction(tr("Paste shortcut"), this, [this] { files::paste(QUrl::fromLocalFile(Folder), this, true); })->setEnabled(files::canPaste());
    m->addSeparator();
    files::newMenu(m->addMenu(tr("New")), QUrl::fromLocalFile(Folder), this, [this](const QUrl &u) {
        scan();
        for (int i = 0; i < icons.size(); ++i) {
            icons[i].selected = icons[i].url == u;
            if (icons[i].selected) focus = i;
        }
        update();
        if (focus >= 0 && icons[focus].url == u) rename(focus);
    });
    m->addSeparator();
    m->addAction(look::icon(QStringLiteral("video-display")), tr("Screen resolution"), [] { control(QStringLiteral("display")); });
    m->addAction(look::icon(QStringLiteral("heptane-gadgets")), tr("Gadgets"), [] { QProcess::startDetached(QStringLiteral("heptane-gadgets"), {QStringLiteral("gallery")}); });
    m->addAction(look::icon(QStringLiteral("preferences-desktop-theme")), tr("Personalize"), [] { control(QStringLiteral("personalize")); });
    showMenu(m, this, at);
}

void Desktop::leaveEvent(QEvent *) { hot = -1, update(); }

void Desktop::resizeEvent(QResizeEvent *) {
    arrange();
    loadWallpaper();
}

void Desktop::dragEnterEvent(QDragEnterEvent *e) { if (e->mimeData()->hasUrls() || e->mimeData()->hasFormat(QStringLiteral("application/x-heptane-desktop"))) e->accept(); }

void Desktop::dragMoveEvent(QDragMoveEvent *e) {
    const int i = at(e->position().toPoint());
    if (i != hot) hot = i, update();
    if (e->mimeData()->hasFormat(QStringLiteral("application/x-heptane-desktop"))) return e->setDropAction(Qt::MoveAction), e->accept();
    e->setDropAction(files::guess(e->mimeData()->urls(), QUrl::fromLocalFile(Folder), e->modifiers()));
    e->accept();
}

void Desktop::dropEvent(QDropEvent *e) {
    const QPoint q = e->position().toPoint();
    const int over = at(q);
    const auto urls = e->mimeData()->urls();
    const bool own = e->mimeData()->hasFormat(QStringLiteral("application/x-heptane-desktop"));
    const bool folder = over >= 0 && !icons[over].selected && (icons[over].key == u"::trash" || QFileInfo(icons[over].url.toLocalFile()).isDir());
    if (e->mimeData()->hasFormat(QLatin1String(files::RightDrag)) && (folder || over < 0 || icons[over].selected || !icons[over].link)) {
        if (folder) return files::dropMenu(urls, icons[over].url, this, q);
        return files::dropMenu(urls, QUrl::fromLocalFile(Folder), this, q, [=, this](const auto &l) { land(l, q); }, own ? std::function<void()>([=, this] { shift(q); }) : nullptr);
    }
    if (over >= 0 && !icons[over].selected && (icons[over].key == u"::trash" || QFileInfo(icons[over].url.toLocalFile()).isDir()))
        return files::transfer(urls, icons[over].url, files::guess(urls, icons[over].url, e->modifiers()), this);
    if (over >= 0 && !icons[over].selected && icons[over].link)
        if (const auto s = KService::serviceByStorageId(icons[over].key)) return ::launch(s, urls);
    if (!own) return files::transfer(urls, QUrl::fromLocalFile(Folder), files::guess(urls, QUrl::fromLocalFile(Folder), e->modifiers()), this, [this](const auto &l) { fresh = l, later.start(); });
    shift(q);
}

void Desktop::land(const QList<QUrl> &l, QPoint q) {
    const QSize c = cellFor(size);
    const QPoint cell(q.x() / c.width(), q.y() / c.height());
    if (!l.isEmpty() && std::ranges::none_of(icons, [&](const Icon &i) { return i.cell == cell && i.url != l.first(); })) {
        auto places = KSharedConfig::openConfig(QStringLiteral("heptane-desktop"))->group(QStringLiteral("Places"));
        places.writeEntry(l.first().fileName(), cell);
        places.sync();
    }
    fresh = l, later.start();
}

void Desktop::shift(QPoint q) {
    if (focus < 0) return;
    const QSize c = cellFor(size);
    const QPoint shift = QPoint(q.x() / c.width(), q.y() / c.height()) - icons[focus].cell;
    auto places = KSharedConfig::openConfig(QStringLiteral("heptane-desktop"))->group(QStringLiteral("Places"));
    QSet<QPoint> taken;
    for (const auto &i : std::as_const(icons)) if (!i.selected) taken << i.cell;
    for (auto &i : icons) {
        if (i.selected)
            if (const QPoint to = i.cell + shift; to.x() >= 0 && to.y() >= 0 && !taken.contains(to)) i.cell = to;
        places.writeEntry(i.key, i.cell);
    }
    places.sync();
    arrange();
}

bool Desktop::event(QEvent *e) {
    if (e->type() == QEvent::ToolTip) {
        const int i = at(static_cast<QHelpEvent *>(e)->pos());
        static const QHash<QString, const char *> fixed{{"::trash", "Contains the files and folders that you have deleted."}, {"::computer", "Displays the disk drives and hardware connected to this computer."}, {"::network", "Provides access to the computers and devices that are on your network."}, {"::control", "Change settings and customize the functionality of your computer."}};
        if (i < 0 || !files::option("Tips", true)) QToolTip::hideText();
        else QToolTip::showText(static_cast<QHelpEvent *>(e)->globalPos(), fixed.contains(icons[i].key) ? tr(fixed[icons[i].key]) : files::tip(KFileItem(icons[i].url)), this);
        return true;
    }
    return QWidget::event(e);
}
