#include "seek.h"
#include <KServiceGroup>
#include <KSycoca>
#include <QtConcurrent>

static constexpr int W = 410, Over = 26, H = Over + 478, Rows = 10;
static const QRect White(8, Over + 8, 252, 462);

Start *Start::self() {
    static auto *s = new Start;
    return s;
}

Start::Start() {
    setFixedSize(W, H);
    setMouseTracking(true);
    setWindowTitle(QStringLiteral("Start menu"));
    dock(this, Layer::LayerTop, {Layer::AnchorBottom | Layer::AnchorLeft}, 0, Layer::KeyboardInteractivityExclusive);

    box = new QLineEdit(this);
    box->setPlaceholderText(tr("Search programs and files"));
    box->setGeometry(21, H - 8 - 32, 222, 22);
    auto slant = [this] {
        QFont f = look::font();
        f.setItalic(box->text().isEmpty());
        box->setFont(f);
    };
    slant();
    connect(box, &QLineEdit::textChanged, this, slant);
    box->installEventFilter(this);
    auto *glass = box->addAction(look::icon(QStringLiteral("edit-find")), QLineEdit::TrailingPosition);
    connect(glass, &QAction::triggered, this, [this] { box->clear(); });
    connect(box, &QLineEdit::textChanged, this, &Start::find);

    bar = new QScrollBar(Qt::Vertical, this);
    bar->hide();
    bar->setSingleStep(20);
    connect(bar, &QScrollBar::valueChanged, this, qOverload<>(&QWidget::update));

    const auto home = [](QStandardPaths::StandardLocation l) { return [l] { explore(QUrl::fromLocalFile(QStandardPaths::writableLocation(l))); }; };
    places = {
        {userName(), QStringLiteral("user-home"), home(QStandardPaths::HomeLocation)},
        {tr("Documents"), QStringLiteral("folder-documents"), home(QStandardPaths::DocumentsLocation)},
        {tr("Pictures"), QStringLiteral("folder-pictures"), home(QStandardPaths::PicturesLocation)},
        {tr("Music"), QStringLiteral("folder-music"), home(QStandardPaths::MusicLocation)},
        {tr("Games"), QStringLiteral("applications-games"), [] { explore(QUrl(QStringLiteral("games:/"))); }, true},
        {tr("Computer"), QStringLiteral("computer"), [] { explore(QUrl(QStringLiteral("computer:/"))); }},
        {tr("Control Panel"), QStringLiteral("preferences-system"), [] { control(); }, true},
        {tr("Devices and Printers"), QStringLiteral("printer"), [] { control(QStringLiteral("devices")); }},
        {tr("Default Programs"), QStringLiteral("preferences-desktop-default-applications"), [] { control(QStringLiteral("defaults")); }},
        {tr("Help and Support"), QStringLiteral("help-browser"), [] { open(QUrl(QStringLiteral("https://help.ubuntu.com"))); }},
    };
    connect(KSycoca::self(), &KSycoca::databaseChanged, this, [this] { fill(); });
    fill();
}

void Start::warm() {
    static QElapsedTimer age;
    if (age.isValid() && age.elapsed() < 120000) return;
    age.start();
    static QThreadPool quiet;
    quiet.setMaxThreadCount(1);
    quiet.setThreadPriority(QThread::IdlePriority);
    QtConcurrent::run(&quiet, [] {
        QStringList l;
        for (QDirIterator it(QDir::homePath(), QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories); it.hasNext() && l.size() < 60000;) l << it.next();
        return l;
    }).then(this, [this](QStringList l) { index = std::move(l); });
}

void Start::toggle() {
    if (isVisible() || (closed.isValid() && closed.elapsed() < 180)) return dismiss();
    warm();
    box->clear();
    openFolders.clear();
    setView(Home);
    show();
    glass();
    activateWindow();
    box->setFocus();
    Bar::self()->setStartOpen(true);
}

void Start::glass() {
    QPainterPath shape;
    shape.addRoundedRect(QRectF(0, Over, W, H - Over), 6, 6);
    QRegion r(shape.toFillPolygon().toPolygon());
    if (view != Search && hotPlace < 1) r += QRect(W - 106, 7, 62, 40);
    frost(this, r);
}

void Start::dismiss() {
    hide();
    closed.restart();
    Bar::self()->setStartOpen(false);
}

void Start::setView(View v) {
    view = v;
    hotRow = hotPlace = -1;
    if (isVisible()) glass();
    bar->setValue(0);
    fill();
}

static QStringList favourites() {
    const auto pinned = settings("Start").readEntry("Pinned", QStringList());
    QStringList l = pinned;
    auto used = settings("Used");
    QList<QPair<int, QString>> top;
    if (settings("Start").readEntry("Recent", true)) for (const auto &k : used.keyList()) top << qMakePair(-used.readEntry(k, 0), k);
    std::ranges::sort(top);
    for (const auto &t : std::as_const(top)) if (!l.contains(t.second)) l << t.second;
    for (const auto &d : settings("Start").readEntry("Default", QStringList())) if (!l.contains(d)) l << d;
    return l;
}

void Start::addGroup(const QString &path, int depth) {
    const auto g = KServiceGroup::group(path);
    if (!g || !g->isValid()) return;
    QList<Row> folders;
    for (const auto &e : g->entries(true, true, false, false)) {
        if (e->isType(KST_KService)) {
            KService::Ptr s(static_cast<KService *>(e.data()));
            rows << Row{.text = s->name(), .icon = look::icon(s->icon(), QStringLiteral("application-x-executable")), .app = s, .depth = depth};
        } else if (e->isType(KST_KServiceGroup)) {
            KServiceGroup::Ptr s(static_cast<KServiceGroup *>(e.data()));
            if (s->childCount()) folders << Row{.text = s->caption(), .icon = look::icon(QStringLiteral("folder")), .folder = s->relPath(), .depth = depth, .open = openFolders.contains(s->relPath())};
        }
    }
    for (const auto &f : std::as_const(folders)) {
        rows << f;
        if (f.open) addGroup(f.folder, depth + 1);
    }
}

void Start::fill() {
    if (view == Search) return;
    rows.clear();
    if (view == Home) {
        const int pinned = settings("Start").readEntry("Pinned", QStringList()).size();
        for (const auto &id : favourites()) {
            const auto s = KService::serviceByStorageId(id);
            if (!s || s->noDisplay()) continue;
            rows << Row{.text = s->name(), .icon = look::icon(s->icon(), QStringLiteral("application-x-executable")), .app = s, .open = rows.size() == pinned && pinned > 0};
            if (rows.size() == Rows) break;
        }
    } else addGroup(QStringLiteral("/"), 0);
    const int over = rows.size() * rowHeight() - list().height();
    bar->setVisible(view == All && over > 0);
    bar->setRange(0, std::max(0, over));
    bar->setPageStep(list().height());
    bar->setGeometry(White.right() - 18, list().top(), 17, list().height());
    update();
}

void Start::find(const QString &raw) {
    const QString text = raw.trimmed();
    if (text.isEmpty()) {
        if (view == Search) setView(Home);
        return;
    }
    if (view != Search) view = Search, glass();
    bar->hide();
    rows.clear();
    const int room = list().height() / 22 - 1;
    auto section = [&](const QString &name, QList<Row> found, int most) {
        if (found.isEmpty() || rows.size() + 2 > room) return;
        rows << Row{.text = QStringLiteral("%1 (%2)").arg(name).arg(found.size()), .header = true};
        rows += found.mid(0, std::min<int>(most, room - rows.size()));
    };
    const auto words = text.split(u' ', Qt::SkipEmptyParts);
    auto match = [&](const QString &s) { return std::ranges::all_of(words, [&](const QString &w) { return s.contains(w, Qt::CaseInsensitive); }); };
    auto starts = [&](const QString &s) {
        const auto at = s.indexOf(text, 0, Qt::CaseInsensitive);
        return at == 0 ? 0 : at > 0 && !s[at - 1].isLetterOrNumber() ? 1 : at > 0 ? 2 : 3;
    };

    if (text.contains(u':') || text.contains(u'/') || text.contains(u'\\'))
        if (const QUrl u = files::parse(text); u.isLocalFile() && QFileInfo::exists(u.toLocalFile())) {
            const KFileItem i(u);
            rows << Row{.text = i.isDir() ? tr("File Folder (1)") : tr("Files (1)"), .header = true} << Row{.text = files::label(u), .icon = i.isDir() ? files::iconFor(u) : look::icon(i.iconName(), QStringLiteral("text-x-generic")), .url = u};
        }

    QList<QPair<int, Row>> programs;
    for (const auto &s : KService::allServices()) {
        if (s->noDisplay() || s->exec().isEmpty()) continue;
        const QString all = s->name() + u' ' + s->genericName() + u' ' + s->keywords().join(u' ') + u' ' + s->exec().section(u' ', 0, 0).section(u'/', -1);
        if (match(all)) programs << qMakePair(starts(s->name()) * 100 - std::min(99, settings("Used").readEntry(s->storageId(), 0)), Row{.text = s->name(), .icon = look::icon(s->icon(), QStringLiteral("application-x-executable")), .app = s});
    }
    std::ranges::stable_sort(programs, {}, &QPair<int, Row>::first);
    QList<Row> found;
    for (const auto &x : std::as_const(programs)) found << x.second;
    section(tr("Programs"), found, 6);

    found.clear();
    for (const auto &c : controlPages())
        if (match(tr(c.name) + u' ' + tr(c.words))) found << Row{.text = tr(c.name), .icon = look::icon(QLatin1String(c.icon)), .page = QLatin1String(c.id)};
    section(tr("Control Panel"), found, 5);

    static const QMimeDatabase db;
    QHash<QString, QList<Row>> kinds;
    int hits = 0;
    for (const auto &path : std::as_const(index)) {
        const QString name = path.mid(path.lastIndexOf(u'/') + 1);
        if (!match(name)) continue;
        const QFileInfo info(path);
        if (!info.exists()) continue;
        const auto mime = db.mimeTypeForFile(info, QMimeDatabase::MatchExtension);
        const QString m = mime.name();
        const QString kind = info.isDir() || m == u"application/octet-stream" ? tr("Files") : m.startsWith(u"image/") ? tr("Pictures") : m.startsWith(u"audio/") ? tr("Music") : m.startsWith(u"video/") ? tr("Videos") : tr("Documents");
        kinds[kind] << Row{.text = files::title(KFileItem(QUrl::fromLocalFile(path), KFileItem::SkipMimeTypeFromContent)), .icon = look::icon(info.isDir() ? QStringLiteral("folder") : mime.iconName(), QStringLiteral("text-x-generic")), .url = QUrl::fromLocalFile(path)};
        if (++hits == 60) break;
    }
    for (const auto &k : {tr("Documents"), tr("Pictures"), tr("Music"), tr("Videos"), tr("Files")}) section(k, kinds.value(k), 5);

    if (rows.isEmpty() && (text.contains(u'/') || text.contains(u':') || !QStandardPaths::findExecutable(words.first()).isEmpty()))
        rows << Row{.text = tr("Programs (1)"), .header = true} << Row{.text = text, .icon = look::icon(QStringLiteral("application-x-executable")), .page = QStringLiteral("!")};
    hotRow = rows.isEmpty() ? -1 : 1;
    rows << Row{.text = tr("See more results"), .icon = look::icon(QStringLiteral("edit-find")), .page = QStringLiteral("?")};
    if (hotRow < 0) hotRow = 0;
    update();
}

QRect Start::list() const {
    if (view == Search) return {White.left() + 2, White.top() + 2, W - 20, 414};
    return {White.left() + 2, White.top() + 2, White.width() - 4 - (view == All && bar->isVisible() ? 17 : 0), Rows * 38};
}

QRect Start::rowRect(int i) const {
    const QRect l = list();
    if (view == Search && i == rows.size() - 1) return {l.left(), l.bottom() - 23, l.width(), 22};
    return {l.left(), l.top() + i * rowHeight() - (view == All ? bar->value() : 0), l.width(), rowHeight()};
}

QRect Start::placeRect(int i) const { return {264, Over + 46 + i * 36, 138, 34}; }
QRect Start::allRect() const { return {White.left() + 2, White.top() + Rows * 38 + 8, White.width() - 4, 26}; }
QRect Start::powerRect() const { return {view == Search ? 276 : 268, H - 8 - 32, 71, 22}; }
QRect Start::moreRect() const { return {powerRect().right() + 1, powerRect().top(), 21, 22}; }

void Start::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRect body(0, Over, W, H - Over);
    frame(&p, body);
    const bool glass = look::Glass::load().transparent;
    if (glass) p.fillRect(body.adjusted(2, 2, -2, -2), look::vertical(body, {{0, 0x14081420}, {.3, 0x58081420}, {.8, 0x68081420}, {1, 0x48081420}}));
    else p.fillRect(body.adjusted(2, 2, -2, -2), look::vertical(body, {{0, 0x90304860}, {1, 0xa0182838}}));

    const QRect sheet = view == Search ? QRect(White.left(), White.top(), W - 16, White.height()) : White;
    look::panel(&p, sheet.adjusted(-1, -1, 1, 1), 3, look::tone(0xffffff), 0x90101820);
    p.setRenderHint(QPainter::Antialiasing, false);
    const QRect strip(sheet.left() + 1, sheet.bottom() - 43, sheet.width() - 2, 43);
    p.fillRect(strip, look::tone(0xf3f7fb));
    p.fillRect(strip.left(), strip.top(), strip.width(), 1, look::tone(0xd6e5f5));
    p.setRenderHint(QPainter::Antialiasing);
    p.setFont(look::font());

    p.save();
    p.setClipRect(list());
    for (int i = 0; i < rows.size(); ++i) {
        const QRect r = rowRect(i);
        if (r.bottom() < list().top() || r.top() > list().bottom()) continue;
        const Row &w = rows[i];
        if (w.header) {
            p.setPen(look::tone(0x1e3287));
            p.drawText(r.adjusted(8, 0, -8, 0), Qt::AlignVCenter, w.text);
            const int x = r.left() + 16 + p.fontMetrics().horizontalAdvance(w.text);
            p.fillRect(x, r.center().y() + 1, r.right() - x - 6, 1, look::tone(0xdce9f7));
            continue;
        }
        if (view == Search && i == rows.size() - 1) p.fillRect(r.left() + 8, r.top() - 3, r.width() - 16, 1, look::tone(0xdce9f7));
        if (view == Home && w.open) p.fillRect(r.left() + 10, r.top(), r.width() - 20, 1, look::tone(0xd6e5f5));
        if (i == hotRow) look::item(&p, r, view == Search, true);
        const int s = view == Home ? 32 : 16, x = view == Home ? 14 : view == All ? r.left() + 5 + w.depth * 18 : r.left() + 12;
        p.drawPixmap(x, r.center().y() - s / 2 + 1, look::pixmap(w.icon, s, this));
        p.setPen(look::tone(0));
        const int t = view == Home ? 54 : x + s + 6;
        p.drawText(QRect(t, r.top(), r.right() - t - 4, r.height()), Qt::AlignVCenter, p.fontMetrics().elidedText(w.text, Qt::ElideRight, r.right() - t - 4));
    }
    p.restore();
    if (view == Search && rows.size() < 2) {
        p.setPen(look::tone(0x6d6d6d));
        p.drawText(list().adjusted(8, 6, 0, 0), Qt::AlignTop, tr("No items match your search."));
    }

    if (view != Search) {
        const QRect a = allRect();
        p.fillRect(a.left() + 10, a.top() - 4, a.width() - 20, 1, look::tone(0xd6e5f5));
        if (hotButton == 1) look::item(&p, a, false, true);
        look::arrow(&p, {a.left() + 12.0, a.center().y() + .5}, 8, view == All ? Qt::LeftArrow : Qt::RightArrow, look::tone(0));
        p.setPen(look::tone(0));
        p.drawText(a.adjusted(39, 0, 0, 0), Qt::AlignVCenter, view == All ? tr("Back") : tr("All Programs"));

        const QRect tile(W - 107, 6, 64, 64);
        p.setPen(Qt::NoPen);
        const qreal swap = look::Fade::value(this, 50, hotPlace > 0, this, 160);
        if (swap < 1) {
            p.setOpacity(1 - swap);
            look::panel(&p, tile, 5, look::vertical(tile, {{0, 0xb0ffffff}, {.5, 0x40ffffff}, {.51, 0x28ffffff}, {1, 0x80ffffff}}), 0xb0101820, 0xc0ffffff);
            look::panel(&p, tile.adjusted(7, 7, -7, -7), 1, Qt::white, 0xa0101820);
            p.drawPixmap(tile.left() + 8, tile.top() + 8, userPicture(48, devicePixelRatioF()));
        }
        static int last = 1;
        if (hotPlace > 0) last = hotPlace;
        if (swap > 0) p.setOpacity(swap), p.drawPixmap(tile.topLeft(), look::pixmap(look::icon(places[last].icon), 64, this));
        p.setOpacity(1);

        for (int i = 0; i < places.size(); ++i) {
            const QRect r = placeRect(i);
            if (places[i].rule) {
                p.fillRect(r.left() + 6, r.top() - 1, r.width() - 12, 1, QColor(0, 0, 0, 80));
                p.fillRect(r.left() + 6, r.top(), r.width() - 12, 1, QColor(255, 255, 255, look::dark() ? 28 : 80));
            }
            const qreal f = look::Fade::value(this, 60 + i, i == hotPlace, this, 140);
            if (f > 0) {
                p.setOpacity(f);
                look::panel(&p, r, 3, look::vertical(r, {{0, 0x68ffffff}, {.48, 0x26ffffff}, {.56, 0x12ffffff}, {1, 0x30ffffff}}), 0xa0081018, 0xa0ffffff);
                p.setOpacity(1);
            }
            const QRect t = r.adjusted(9, 0, -4, 0);
            const QString s = p.fontMetrics().elidedText(places[i].text, Qt::ElideRight, t.width());
            p.setPen(Qt::white);
            p.drawText(t, Qt::AlignVCenter, s);
        }
    }

    const QRect b = powerRect(), m = moreRect();
    for (auto [r, id] : {std::pair{b, 2}, {m, 3}}) {
        const bool hot = hotButton == id;
        if (view == Search) look::button(&p, r, hot ? look::Hot : look::Normal);
        else look::glassButton(&p, r, hot ? look::Hot : look::Normal);
    }
    p.setPen(view == Search ? look::tone(0) : QColor(Qt::white));
    p.drawText(b, Qt::AlignCenter, tr("Shut down"));
    look::arrow(&p, QRectF(m).center(), 8, Qt::RightArrow, view == Search ? look::tone(0) : QColor(Qt::white));
}

int Start::under(QPoint q) const {
    if (!list().contains(q)) return -1;
    int i = (q.y() - list().top() + (view == All ? bar->value() : 0)) / rowHeight();
    if (view == Search && i >= rows.size() - 1) i = rowRect(rows.size() - 1).contains(q) ? rows.size() - 1 : -1;
    return i >= 0 && i < rows.size() && !rows[i].header ? i : -1;
}

void Start::mouseMoveEvent(QMouseEvent *e) {
    const QPoint q = e->position().toPoint();
    if (e->buttons() & Qt::LeftButton && hotRow >= 0 && hotRow < rows.size() && rows[hotRow].app && (q - pressAt).manhattanLength() > 12) {
        auto *drag = new QDrag(this);
        auto *data = new QMimeData;
        data->setUrls({QUrl::fromLocalFile(rows[hotRow].app->entryPath())});
        drag->setMimeData(data);
        drag->setPixmap(look::pixmap(rows[hotRow].icon, 32, this));
        drag->exec(Qt::CopyAction | Qt::LinkAction);
        return dismiss();
    }
    const int oldRow = hotRow, oldPlace = hotPlace, oldButton = hotButton;
    hotPlace = -1, hotButton = 0;
    if (const int i = under(q); i >= 0 || view != Search) hotRow = i;
    if (view != Search) {
        for (int i = 0; i < places.size(); ++i) if (placeRect(i).contains(q)) hotPlace = i;
        if (allRect().contains(q)) hotButton = 1;
    }
    if (powerRect().contains(q)) hotButton = 2;
    if (moreRect().contains(q)) hotButton = 3;
    if (hotRow != oldRow || hotPlace != oldPlace || hotButton != oldButton) update();
    if ((hotPlace > 0) != (oldPlace > 0)) glass();
    static QTimer *unfold = [this] {
        auto *t = new QTimer(this);
        t->setSingleShot(true);
        t->setInterval(500);
        connect(t, &QTimer::timeout, this, [this] { if (hotButton == 1 && view == Home) setView(All); });
        return t;
    }();
    if (hotButton == 1 && oldButton != 1 && view == Home) unfold->start();
}

void Start::mousePressEvent(QMouseEvent *e) { pressAt = e->position().toPoint(); }

void Start::mouseReleaseEvent(QMouseEvent *e) {
    const QPoint q = e->position().toPoint();
    if (e->button() == Qt::RightButton) {
        if (const int i = under(q); i >= 0 && rows[i].page != QLatin1String("?")) rowMenu(i, q);
        return;
    }
    if (hotButton == 1) return setView(view == All ? Home : All);
    if (hotButton == 2) return dismiss(), endSession(QStringLiteral("PowerOff"));
    if (hotButton == 3) return powerMenu();
    if (hotPlace >= 0) {
        const auto go = places[hotPlace].go;
        dismiss();
        return go();
    }
    if (list().contains(q)) return run(under(q));
    if (q.y() < Over && !QRect(W - 107, 6, 64, 64).contains(q)) dismiss();
    if (QRect(W - 107, 6, 64, 64).contains(q)) dismiss(), control(QStringLiteral("users"));
}

void Start::run(int i) {
    if (i < 0 || i >= rows.size() || rows[i].header) return;
    const Row r = rows[i];
    if (!r.folder.isEmpty()) {
        if (!openFolders.remove(r.folder)) openFolders.insert(r.folder);
        const int at = bar->value();
        fill();
        bar->setValue(at);
        return;
    }
    const QString typed = box->text().trimmed();
    dismiss();
    if (r.app) return launch(r.app);
    if (r.page == QLatin1String("!")) return void(runLine(typed));
    if (r.page == QLatin1String("?")) return explore(seek::url({}, typed));
    if (!r.page.isEmpty()) return control(r.page);
    open(r.url);
}

void Start::rowMenu(int i, QPoint at) {
    const Row r = rows[i];
    auto *m = new QMenu(this);
    m->setDefaultAction(m->addAction(tr("Open"), this, [this, i] { run(i); }));
    if (r.app) {
        const QString id = r.app->storageId();
        m->addAction(look::icon(QStringLiteral("security-high")), tr("Run as administrator"), this, [this, r] {
            dismiss();
            command(QStringLiteral("pkexec env WAYLAND_DISPLAY=%1 XDG_RUNTIME_DIR=%2 %3").arg(qEnvironmentVariable("WAYLAND_DISPLAY"), qEnvironmentVariable("XDG_RUNTIME_DIR"), r.app->exec().remove(QRegularExpression(QStringLiteral("%[a-zA-Z]")))));
        });
        m->addAction(tr("Open file location"), this, [this, r] { dismiss(); explore(QUrl::fromLocalFile(QFileInfo(r.app->entryPath()).path())); });
        m->addSeparator();
        const bool bar = Bar::self()->isPinned(id);
        m->addAction(bar ? tr("Unpin from Taskbar") : tr("Pin to Taskbar"), this, [=] { Bar::self()->pin(id, !bar); });
        auto g = settings("Start");
        auto pins = g.readEntry("Pinned", QStringList());
        const bool pinned = pins.contains(id);
        m->addAction(pinned ? tr("Unpin from Start Menu") : tr("Pin to Start Menu"), this, [=, this]() mutable {
            if (pinned) pins.removeAll(id);
            else pins << id;
            g.writeEntry("Pinned", pins);
            g.sync();
            fill();
        });
        if (view == Home && !pinned)
            m->addAction(tr("Remove from this list"), this, [=, this] {
                auto used = settings("Used");
                used.deleteEntry(id);
                used.sync();
                auto g = settings("Start");
                auto l = g.readEntry("Default", QStringList());
                l.removeAll(id);
                g.writeEntry("Default", l);
                g.sync();
                fill();
            });
    }
    showMenu(m, this, at);
}

void Start::powerMenu() {
    auto *m = new QMenu(this);
    m->addAction(tr("Log off"), this, [this] { dismiss(); endSession({}); });
    m->addAction(tr("Lock"), this, [this] { dismiss(); Power::lock(); });
    m->addSeparator();
    m->addAction(tr("Restart"), this, [this] { dismiss(); endSession(QStringLiteral("Reboot")); });
    m->addSeparator();
    m->addAction(tr("Sleep"), this, [this] { dismiss(); Power::act(QStringLiteral("Suspend")); });
    if (QFile f(QStringLiteral("/sys/power/state")); f.open(QIODevice::ReadOnly) && f.readAll().contains("disk") && QFile::exists(QStringLiteral("/etc/heptane-hibernate")))
        m->addAction(tr("Hibernate"), this, [this] { dismiss(); Power::act(QStringLiteral("Hibernate")); });
    showMenu(m, this, moreRect().bottomRight() + QPoint(2, 4 - m->sizeHint().height()));
}

void Start::move(int step) {
    if (rows.isEmpty()) return;
    int i = hotRow;
    do i = (i + step + rows.size() + (hotRow < 0 && step < 0 ? 1 : 0)) % rows.size();
    while (rows[i].header && rows.size() > 1);
    hotRow = i;
    if (view == All) {
        const int y = i * 20;
        if (y < bar->value()) bar->setValue(y);
        if (y + 20 > bar->value() + list().height()) bar->setValue(y + 20 - list().height());
    }
    update();
}

bool Start::eventFilter(QObject *, QEvent *e) {
    if (e->type() != QEvent::KeyPress) return false;
    switch (static_cast<QKeyEvent *>(e)->key()) {
    case Qt::Key_Down: move(1); return true;
    case Qt::Key_Up: move(-1); return true;
    case Qt::Key_Return:
    case Qt::Key_Enter: run(hotRow < 0 ? 0 : hotRow); return true;
    case Qt::Key_Escape:
        if (view == Search) box->clear();
        else if (view == All) setView(Home);
        else dismiss();
        return true;
    case Qt::Key_Right:
        if (view == Home && box->text().isEmpty()) return setView(All), true;
        return false;
    case Qt::Key_Left:
        if (view == All && box->text().isEmpty()) return setView(Home), true;
        return false;
    default: return false;
    }
}

void Start::wheelEvent(QWheelEvent *e) {
    if (view == All) bar->setValue(bar->value() - e->angleDelta().y() / 2), mouseMoveEvent(std::make_unique<QMouseEvent>(QEvent::MouseMove, e->position(), e->globalPosition(), Qt::NoButton, Qt::NoButton, Qt::NoModifier).get());
}

void Start::leaveEvent(QEvent *) {
    hotPlace = -1, hotButton = 0;
    if (view != Search) hotRow = -1;
    update();
    glass();
}

bool Start::event(QEvent *e) {
    if (e->type() == QEvent::WindowDeactivate && !QApplication::activePopupWidget() && isVisible()) dismiss();
    return QWidget::event(e);
}
