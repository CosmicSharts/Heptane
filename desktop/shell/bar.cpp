#include "shell.h"
#include <KWayland/Client/surface.h>
#include <KWindowEffects>

class HiddenIcons : public Flyout {
public:
    HiddenIcons() : Flyout({118, 60}, Bar::tr("Customize..."), [] { control(QStringLiteral("notifications")); }) { setMouseTracking(true); }
    void refresh() override {
        const int n = std::max(1, int(Tray::self()->items.size()));
        setFixedSize(2 * Edge + 118, 2 * Edge + Foot + 14 + (n + 2) / 3 * 32);
    }

protected:
    QRect cell(int i) const { return {body().left() + 11 + i % 3 * 32, body().top() + 7 + i / 3 * 32, 32, 32}; }
    int at(QPoint p) const {
        for (int i = 0; i < Tray::self()->items.size(); ++i) if (cell(i).contains(p)) return i;
        return -1;
    }
    void draw(QPainter *p) override {
        const auto &items = Tray::self()->items;
        for (int i = 0; i < items.size(); ++i) {
            if (i == hot) look::item(p, cell(i).adjusted(2, 2, -2, -2), false, true);
            p->drawPixmap(cell(i).center() - QPoint(7, 7), look::pixmap(items[i].icon, 16, this));
        }
        if (items.isEmpty()) {
            p->setPen(look::tone(0x6d6d6d));
            p->drawText(QRect(body().left(), body().top(), body().width(), body().height() - Foot), Qt::AlignCenter, Bar::tr("No icons"));
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        hot = at(e->position().toPoint());
        setToolTip(hot < 0 ? QString() : Tray::self()->items[hot].tip);
        update();
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        const int i = at(e->position().toPoint());
        if (i < 0) return Flyout::mouseReleaseEvent(e);
        if (e->button() == Qt::RightButton) Tray::self()->context(i, this, e->position().toPoint());
        else Tray::self()->activate(i, e->globalPosition().toPoint()), hide();
    }
    int hot = -1;
};

Flyout *volumeFlyout();
Flyout *networkFlyout();
Flyout *batteryFlyout();
Flyout *clockFlyout();
Flyout *actionFlyout();
static Flyout *hiddenIcons() {
    static auto *h = new HiddenIcons;
    return h;
}

Bar *Bar::self() {
    static auto *b = new Bar;
    return b;
}

Bar::Bar() {
    compact = settings("Taskbar").readEntry("Small", false);
    setFixedHeight(compact ? 30 : BarHeight);
    setMouseTracking(true);
    setAcceptDrops(true);
    setWindowTitle(QStringLiteral("Taskbar"));
    dock(this, Layer::LayerTop, {Layer::AnchorBottom | Layer::AnchorLeft | Layer::AnchorRight}, height());
    connect(Windows::self(), &Windows::changed, this, &Bar::rebuild);
    connect(Windows::self(), &Windows::activeChanged, this, qOverload<>(&QWidget::update));
    connect(Tray::self(), &Tray::changed, this, &Bar::arrange);
    connect(Audio::self(), &Audio::changed, this, qOverload<>(&QWidget::update));
    connect(Network::self(), &Network::changed, this, qOverload<>(&QWidget::update));
    connect(Power::self(), &Power::changed, this, &Bar::arrange);
    connect(Notes::self(), &Notes::changed, this, qOverload<>(&QWidget::update));

    auto *tick = new QTimer(this);
    connect(tick, &QTimer::timeout, this, [this, tick] {
        tick->start(60000 - QTime::currentTime().msecsSinceStartOfDay() % 60000 + 20);
        update(rectOf({Clock}));
    });
    tick->start(1);

    hover.setSingleShot(true);
    connect(&hover, &QTimer::timeout, this, [this] {
        if (hot.part == Button && down.part == Nothing) Preview::self()->show(hot.index, rectOf(hot).center().x());
    });
    peekTimer.setSingleShot(true);
    connect(&peekTimer, &QTimer::timeout, this, [this] {
        if (hot.part == Edge && settings("Taskbar").readEntry("Peek", true)) Windows::self()->peek({QStringLiteral("{00000000-0000-0000-0000-000000000000}")});
    });
    dwell.setSingleShot(true);
    connect(&dwell, &QTimer::timeout, this, [this] {
        if (hot.part == Button && !tasks[hot.index].windows.isEmpty()) tasks[hot.index].windows.last()->requestActivate();
        if (hot.part == Edge) Windows::self()->toggleDesktop();
    });
    QDBusConnection::sessionBus().connect({}, {}, "com.canonical.Unity.LauncherEntry", "Update", this, SLOT(launcherEntry(QString, QVariantMap)));
    rebuild();
}

void Bar::restyle() {
    compact = settings("Taskbar").readEntry("Small", false);
    setFixedHeight(compact ? 30 : BarHeight);
    Layer::get(windowHandle())->setExclusiveZone(height());
    arrange();
    frost(this, rect());
}

bool Bar::isPinned(const QString &id) const {
    return settings("Taskbar").readEntry("Pinned", QStringList()).contains(id);
}

void Bar::pin(const QString &id, bool on) {
    auto g = settings("Taskbar");
    auto l = g.readEntry("Pinned", QStringList());
    l.removeAll(id);
    if (on) l << id;
    g.writeEntry("Pinned", l);
    g.sync();
    rebuild();
}

void Bar::rebuild() {
    QList<Task> next;
    auto style = [](Task &t) {
        t.hue = look::dominant(t.icon.pixmap(32, 32));
    };
    static QHash<QString, QPair<QIcon, QColor>> icons;
    auto dress = [&](Task &t, const QIcon &spare) {
        auto it = icons.find(t.id);
        if (it == icons.end() || it->first.isNull()) {
            t.icon = t.app ? look::icon(t.app->icon()) : QIcon();
            if (t.icon.isNull()) t.icon = spare;
            if (t.icon.isNull()) t.icon = look::icon(QStringLiteral("application-x-executable"));
            style(t);
            it = icons.insert(t.id, {t.icon, t.hue});
        }
        t.icon = it->first, t.hue = it->second;
    };
    for (const QString &id : settings("Taskbar").readEntry("Pinned", QStringList())) {
        Task t{.id = id, .app = KService::serviceByStorageId(id), .pinned = true};
        if (!t.app) continue;
        dress(t, {});
        next << t;
    }
    for (const auto &old : std::as_const(tasks))
        if (!old.pinned && !std::ranges::any_of(next, [&](const Task &t) { return t.id == old.id; })) next << Task{.id = old.id, .app = old.app};
    for (auto *w : std::as_const(Windows::self()->all)) {
        if (w->skipTaskbar() || w->parentWindow() || (w->appId().isEmpty() && w->title().isEmpty())) continue;
        const auto app = Windows::self()->app(w);
        const QString id = app ? app->storageId() : w->appId();
        auto it = std::ranges::find_if(next, [&](const Task &t) { return t.id == id; });
        if (it == next.end()) next << Task{.id = id, .app = app}, it = next.end() - 1;
        it->windows << w;
        if (it->icon.isNull()) dress(*it, w->icon());
    }
    next.removeIf([](const Task &t) { return !t.pinned && t.windows.isEmpty(); });
    for (auto &t : next)
        for (const auto &old : std::as_const(tasks)) if (old.id == t.id) t.progress = old.progress, t.badge = old.badge;
    tasks = next;
    if (hot.part == Button && hot.index >= tasks.size()) hot = {};
    if (down.part == Button && down.index >= tasks.size()) down = {}, dragging = false;
    arrange();
}

QList<int> Bar::shownTray() const {
    const auto show = settings("Taskbar").readEntry("ShowIcons", QStringList());
    QList<int> r;
    const auto &items = Tray::self()->items;
    for (int i = 0; i < items.size(); ++i) if (items[i].attention || show.contains(items[i].id)) r << i;
    return r;
}

void Bar::arrange() {
    zones.clear();
    const int h = height();
    int right = width();
    auto put = [&](Hit hit, int w) { right -= w; zones << qMakePair(hit, QRect(right, 0, w, h)); };
    put({Edge}, 15);
    const QFontMetrics fm(look::font());
    const QString date = brief(QDate::currentDate());
    put({Clock}, std::max(fm.horizontalAdvance(date), fm.horizontalAdvance(QStringLiteral("00:00 AM"))) + 14);
    put({Sound}, 24);
    put({Net}, 24);
    if (Power::self()->present) put({Battery}, 24);
    put({Action}, 24);
    const auto tray = shownTray();
    for (int i = tray.size() - 1; i >= 0; --i) put({Item, tray[i]}, 24);
    put({Chevron}, 22);
    right -= 6;
    zones << qMakePair(Hit{Orb}, QRect(0, 0, 54, h));
    const int left = 58, full = compact ? 46 : 62;
    const int step = tasks.isEmpty() ? full : std::min<int>(full, (right - left) / tasks.size());
    for (int i = 0; i < tasks.size(); ++i) zones << qMakePair(Hit{Button, i}, QRect(left + i * step, 0, step, h));

    if (auto *s = KWayland::Client::Surface::fromWindow(windowHandle()))
        for (int i = 0; i < tasks.size(); ++i)
            for (auto *w : tasks[i].windows) w->setMinimizedGeometry(s, rectOf({Button, i}));
    update();
}

Bar::Hit Bar::at(QPoint p) const {
    for (const auto &z : zones) if (z.second.contains(p)) return z.first;
    return {};
}

QRect Bar::rectOf(Hit h) const {
    for (const auto &z : zones) if (z.first == h) return z.second;
    return {};
}

int Bar::anchorX(QWidget *f) const {
    const Part part = f == volumeFlyout() ? Sound : f == networkFlyout() ? Net : f == batteryFlyout() ? Battery : f == actionFlyout() ? Action : f == hiddenIcons() ? Chevron : Clock;
    const int x = rectOf({part}).center().x() - f->width() / 2;
    return std::clamp(x, 8, std::max(8, width() - f->width() - 8));
}

void Bar::paintTask(QPainter *p, int i) {
    const auto &t = tasks[i];
    const Hit h{Button, i};
    const QRect cell = rectOf(h);
    QRect r = cell.adjusted(1, 1, -1, -1);
    const bool running = !t.windows.isEmpty(), over = hot == h, press = down == h && over;
    const bool active = std::ranges::any_of(t.windows, [](Window *w) { return w->isActive(); });
    const bool alert = std::ranges::any_of(t.windows, [](Window *w) { return w->isDemandingAttention(); });
    const qreal f = look::Fade::value(this, 100 + i, over, this, 220);

    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    if (running || f > 0) {
        const int extra = std::min<int>(2, t.windows.size() - 1);
        for (int k = extra; k > 0; --k) {
            p->save();
            p->setClipRect(QRect(r.right() - k * 3, r.top(), 4, r.height()));
            look::plate(p, r.adjusted(0, k, -(extra - k) * 3, -k), active ? .3 : .06, .2, active ? .75 : .42);
            p->restore();
        }
        r.adjust(0, 0, -extra * 3, 0);
        const QRectF in = QRectF(r).adjusted(1, 1, -1, -1);
        p->setPen(Qt::NoPen);
        if (alert) {
            p->setBrush(look::vertical(r, {{0, 0xe0f8d870}, {.45, 0xe0f2a53c}, {1, 0xf0e06a1c}}));
            p->drawRoundedRect(in, 2, 2);
        }
        if (running) look::plate(p, r, press ? 0 : active ? .34 : .05, press ? .12 : active ? .72 : .36, alert || active ? .85 : .46);
        if (f > 0) {
            p->setOpacity(f);
            if (!running) look::plate(p, r, press ? 0 : .08, .42, .5);
            else {
                const QPointF c(over ? std::clamp(mouse.x(), r.left(), r.right()) : r.center().x(), r.bottom() + 3);
                QRadialGradient g(c, r.width() * 1.05);
                QColor near = t.hue, far = t.hue;
                near.setAlpha(225), far.setAlpha(72);
                g.setColorAt(0, QColor(255, 255, 255, look::dark() ? 170 : 245)), g.setColorAt(.2, near), g.setColorAt(.68, far), g.setColorAt(1, far);
                p->setPen(Qt::NoPen);
                p->setBrush(g);
                p->drawRoundedRect(in, 2, 2);
                look::plate(p, r, 0, active ? .5 : .4, .7);
            }
            p->setOpacity(1);
        }
    }
    if (t.progress >= 0) {
        QRect g = r.adjusted(1, 1, -1, -1);
        g.setWidth(int(g.width() * std::clamp(t.progress, 0.0, 1.0)));
        p->fillRect(g, look::vertical(g, {{0, 0xb090f098}, {.5, 0xa03cd048}, {1, 0xc030e050}}));
    }
    const int s = compact ? 16 : 32;
    p->drawPixmap(r.center().x() - s / 2 + 1 + press, r.center().y() - s / 2 + 1 + press, look::pixmap(t.icon, s, this));
    if (t.badge > 0) {
        const QRect b(r.right() - 18, r.bottom() - 17, 16, 15);
        look::panel(p, b, 7, look::vertical(b, {{0, 0xffe8604c}, {1, 0xffb81e10}}), 0xffffffff);
        p->setFont(look::font(7, QFont::Bold));
        p->setPen(Qt::white);
        p->drawText(b, Qt::AlignCenter, t.badge > 99 ? QStringLiteral("99") : QString::number(t.badge));
    }
    p->restore();
}

void Bar::paintEvent(QPaintEvent *e) {
    static const QPixmap orbs[3] = {QPixmap(QStringLiteral("/usr/share/heptane/orb-normal.png")), QPixmap(QStringLiteral("/usr/share/heptane/orb-hot.png")),
                                    QPixmap(QStringLiteral("/usr/share/heptane/orb-down.png"))};
    QPainter p(this);
    p.setClipRegion(e->region());
    const QRect r = rect();
    const auto g = look::Glass::load();
    if (g.transparent) p.fillRect(r, look::vertical(r, {{0, 0x28ffffff}, {1, 0x06ffffff}}));
    else p.fillRect(r, look::vertical(r, {{0, g.flat(g.dark ? 0 : -.2).rgba()}, {1, g.flat(g.dark ? -.05 : -.3).rgba()}}));
    p.fillRect(0, 0, r.width(), 1, QColor(10, 14, 22, 150));
    p.fillRect(0, 1, r.width(), 1, QColor(255, 255, 255, g.dark ? 34 : 105));

    for (const auto &[h, z] : std::as_const(zones)) {
        if (!e->region().intersects(z)) continue;
        const bool over = hot == h, press = over && down == h;
        const QRect icon(z.center().x() - 7, z.center().y() - 7, 16, 16);
        auto plate = [&] { if (over) look::glassButton(&p, z.adjusted(1, (r.height() - 26) / 2, -1, -(r.height() - 26) / 2), press ? look::Pressed : look::Hot); };
        switch (h.part) {
        case Orb: {
            const int s = compact ? 40 : 54;
            const QRect at(z.left() + (54 - s) / 2, z.center().y() - s / 2 + 1, s, s);
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            const bool open = startOpen || press;
            const qreal f = look::Fade::value(this, 1, over || open, this, 260);
            p.drawPixmap(at, orbs[0]);
            if (f > 0) p.setOpacity(f), p.drawPixmap(at, orbs[open ? 2 : 1]), p.setOpacity(1);
            break;
        }
        case Button: paintTask(&p, h.index); break;
        case Chevron:
            plate();
            look::arrow(&p, QRectF(z).center(), 8, Qt::UpArrow, Qt::white);
            break;
        case Item: plate(); p.drawPixmap(icon, look::pixmap(Tray::self()->items[h.index].icon, 16, this)); break;
        case Action: plate(); glyph::flag(&p, icon, std::ranges::any_of(Notes::self()->log, &Note::urgent)); break;
        case Battery: plate(); glyph::battery(&p, icon, Power::self()->percent, Power::self()->charging || Power::self()->full); break;
        case Net: plate(); glyph::network(&p, icon, Network::self()->kind, Network::self()->strength); break;
        case Sound: plate(); glyph::speaker(&p, icon, Audio::self()->volume, Audio::self()->muted || !Audio::self()->ready); break;
        case Clock: {
            if (over) look::glassButton(&p, z.adjusted(1, 1, -1, -1), press ? look::Pressed : look::Hot);
            p.setFont(look::font());
            const auto now = QDateTime::currentDateTime();
            const QString time = brief(now.time()), date = brief(now.date());
            auto put = [&](const QRect &b, const QString &s) {
                p.setPen(QColor(0, 0, 0, 100)), p.drawText(b.translated(0, 1), Qt::AlignCenter, s);
                p.setPen(Qt::white), p.drawText(b, Qt::AlignCenter, s);
            };
            if (compact) put(z, time);
            else put({z.left(), 4, z.width(), 17}, time), put({z.left(), 20, z.width(), 17}, date);
            break;
        }
        case Edge:
            p.fillRect(z.left(), 1, 1, r.height(), QColor(0, 0, 0, 125));
            p.fillRect(z.adjusted(1, 1, 0, 0), look::vertical(z, {{0, over ? 0x90ffffff : 0x50ffffff}, {.45, over ? 0x40ffffff : 0x14ffffff}, {1, over ? 0x60ffffff : 0x08ffffff}}));
            if (press) p.fillRect(z.adjusted(1, 1, 0, 0), QColor(0, 0, 0, 70));
            p.setPen(QColor(255, 255, 255, (over ? 170 : 90) / (g.dark ? 3 : 1)));
            p.drawRect(z.adjusted(1, 1, -1, -1));
            break;
        default: break;
        }
    }
}

void Bar::mouseMoveEvent(QMouseEvent *e) {
    mouse = e->position().toPoint();
    if (down.part == Button && e->buttons() & Qt::LeftButton && (dragging || (mouse - grab).manhattanLength() > 12)) {
        dragging = true;
        const Hit over = at(mouse);
        if (over.part == Button && over.index != down.index) {
            tasks.move(down.index, over.index);
            down.index = over.index;
            QStringList order;
            for (const auto &t : std::as_const(tasks)) if (t.pinned) order << t.id;
            auto g = settings("Taskbar");
            g.writeEntry("Pinned", order);
            g.sync();
            arrange();
        }
        hot = down;
        return;
    }
    const Hit now = at(mouse);
    if (now != hot) {
        if (hot.part == Edge) peekTimer.stop(), Windows::self()->peek({});
        hot = now;
        update();
        hover.stop();
        if (now.part == Button) {
            if (Preview::self()->isVisible()) Preview::self()->show(now.index, rectOf(now).center().x());
            else hover.start(380);
        } else Preview::self()->hideSoon();
        if (now.part == Edge) peekTimer.start(450);
        const auto &items = Tray::self()->items;
        QString tip;
        switch (now.part) {
        case Orb: tip = tr("Start"); break;
        case Chevron: tip = tr("Show hidden icons"); break;
        case Item: tip = items[now.index].tip; break;
        case Action: tip = Notes::self()->log.isEmpty() ? tr("No new messages") : tr("%n new message(s)", nullptr, Notes::self()->log.size()); break;
        case Battery: tip = Power::self()->text(); break;
        case Net: tip = Network::self()->kind == Network::Offline ? (Network::self()->spots.isEmpty() ? tr("Not connected - No connections are available") : tr("Not connected - Connections are available")) : Network::self()->name + QLatin1Char('\n') + (Network::self()->kind == Network::Limited ? tr("No Internet access") : tr("Internet access")); break;
        case Sound: tip = tr("%1: %2").arg(Audio::self()->device.isEmpty() ? tr("Speakers") : Audio::self()->device, Audio::self()->muted ? tr("Muted") : QStringLiteral("%1%").arg(Audio::self()->volume)); break;
        case Clock: tip = QLocale().toString(QDate::currentDate(), QLocale::LongFormat); break;
        case Edge: tip = tr("Show desktop"); break;
        default: break;
        }
        setToolTip(tip);
    } else if (now.part == Button) update(rectOf(now));
}

void Bar::mousePressEvent(QMouseEvent *e) {
    unfocus();
    down = at(e->position().toPoint());
    grab = e->position().toPoint();
    if (e->button() == Qt::LeftButton && down.part == Orb) Start::self()->toggle();
    hover.stop();
    update();
}

void Bar::mouseReleaseEvent(QMouseEvent *e) {
    const Hit h = at(e->position().toPoint());
    const bool same = h == down && !dragging;
    down = {};
    dragging = false;
    update();
    if (!same) return;
    if (e->button() == Qt::RightButton) {
        if (h.part == Button && e->modifiers() & Qt::ShiftModifier && tasks[h.index].windows.size() == 1) return Preview::self()->hideNow(), showMenu(windowMenu(tasks[h.index].windows.first(), false, this), this, e->position().toPoint());
        return context(h, e->position().toPoint());
    }
    if (e->button() == Qt::MiddleButton) {
        if (h.part == Button) activateTask(h.index, true);
        return;
    }
    if (h.part == Button && e->modifiers() & Qt::ShiftModifier) return activateTask(h.index, true);
    press(h);
}

void Bar::press(Hit h) {
    switch (h.part) {
    case Button: activateTask(h.index); break;
    case Chevron: hiddenIcons()->toggle(); break;
    case Item: Tray::self()->activate(h.index, mapToGlobal(rectOf(h).topLeft())); break;
    case Action: actionFlyout()->toggle(); break;
    case Battery: batteryFlyout()->toggle(); break;
    case Net: networkFlyout()->toggle(); break;
    case Sound: volumeFlyout()->toggle(); break;
    case Clock: clockFlyout()->toggle(); break;
    case Edge: Windows::self()->peek({}); Windows::self()->toggleDesktop(); break;
    default: break;
    }
}

void Bar::activateTask(int i, bool fresh) {
    if (i < 0 || i >= tasks.size()) return;
    const auto &t = tasks[i];
    if (t.windows.isEmpty() || fresh) {
        Preview::self()->hideNow();
        launch(t.app);
        return;
    }
    if (t.windows.size() == 1) {
        auto *w = t.windows.first();
        Preview::self()->hideNow();
        if (w->isActive()) w->requestToggleMinimized();
        else w->requestActivate();
        return;
    }
    Preview::self()->show(i, rectOf({Button, i}).center().x());
}

void Bar::context(Hit h, QPoint at) {
    Preview::self()->hideNow();
    switch (h.part) {
    case Button: taskMenu(h.index); break;
    case Item: Tray::self()->context(h.index, this, at); break;
    case Orb: {
        auto *m = new QMenu(this);
        m->addAction(tr("Properties"), [] { control(QStringLiteral("taskbar")); });
        m->addAction(tr("Open Explorer"), [] { explore(); });
        showMenu(m, this, at);
        break;
    }
    case Sound: {
        auto *m = new QMenu(this);
        m->addAction(tr("Open Volume Mixer"), [] { volumeMixer(); });
        m->addSeparator();
        for (int i = 0; const char *t : {"Playback devices", "Recording devices", "Sounds"}) m->addAction(tr(t), [n = i++] { control(QStringLiteral("sound:%1").arg(n)); });
        showMenu(m, this, at);
        break;
    }
    case Net: {
        auto *m = new QMenu(this);
        m->addAction(tr("Troubleshoot problems"), [] { control(QStringLiteral("troubleshoot")); });
        m->addAction(tr("Open Network and Sharing Center"), [] { control(QStringLiteral("network")); });
        showMenu(m, this, at);
        break;
    }
    case Clock: {
        auto *m = new QMenu(this);
        m->addAction(tr("Adjust date/time"), [] { control(QStringLiteral("date")); });
        m->addAction(tr("Customize notification icons"), [] { control(QStringLiteral("notifications")); });
        m->addSeparator();
        m->addAction(tr("Start Task Manager"), [] { launch(QStringLiteral("heptane-taskmgr.desktop")); });
        showMenu(m, this, at);
        break;
    }
    case Edge: {
        auto *m = new QMenu(this);
        m->addAction(tr("Show desktop"), [] { Windows::self()->toggleDesktop(); });
        auto *a = m->addAction(tr("Peek at desktop"));
        a->setCheckable(true);
        a->setChecked(settings("Taskbar").readEntry("Peek", true));
        connect(a, &QAction::toggled, [](bool on) { auto g = settings("Taskbar"); g.writeEntry("Peek", on); g.sync(); });
        showMenu(m, this, at);
        break;
    }
    default: barMenu(at);
    }
}

static void windows(const char *action) {
    auto m = QDBusMessage::createMethodCall("org.kde.kglobalaccel", "/component/kwin", "org.kde.kglobalaccel.Component", "invokeShortcut");
    m << QString::fromLatin1(action);
    QDBusConnection::sessionBus().send(m);
}

void Bar::barMenu(QPoint at) {
    auto *m = new QMenu(this);
    static QString undo;
    const bool any = std::ranges::any_of(Windows::self()->all, [](Window *w) { return !w->skipTaskbar() && !w->isMinimized(); });
    for (const auto &[text, back, id] : {std::tuple{tr("Cascade windows"), tr("Undo Cascade"), "heptane cascade"}, {tr("Show windows stacked"), tr("Undo Show stacked"), "heptane stacked"}, {tr("Show windows side by side"), tr("Undo Show side by side"), "heptane beside"}})
        m->addAction(text, [back, id] { windows(id), undo = back; })->setEnabled(any);
    m->addAction(tr("Show the desktop"), [] { Windows::self()->toggleDesktop(); });
    if (!undo.isEmpty()) m->addAction(undo, [] { windows("heptane undo"), undo.clear(); });
    m->addSeparator();
    m->addAction(tr("Start Task Manager"), [] { launch(QStringLiteral("heptane-taskmgr.desktop")); });
    m->addSeparator();
    auto *lock = m->addAction(tr("Lock the taskbar"));
    lock->setCheckable(true);
    lock->setChecked(settings("Taskbar").readEntry("Locked", true));
    connect(lock, &QAction::toggled, [](bool on) { auto g = settings("Taskbar"); g.writeEntry("Locked", on); g.sync(); });
    m->addAction(tr("Properties"), [] { control(QStringLiteral("taskbar")); });
    showMenu(m, this, at);
}

static QList<QUrl> recent(const QString &id) {
    QFile f(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/recently-used.xbel");
    QList<QUrl> r;
    if (!f.open(QIODevice::ReadOnly)) return r;
    const QString want = QString(id).remove(QStringLiteral(".desktop"));
    QXmlStreamReader x(&f);
    QUrl url;
    while (!x.atEnd()) {
        if (!x.readNextStartElement() && x.tokenType() != QXmlStreamReader::EndElement) continue;
        if (!x.isStartElement()) continue;
        if (x.name() == u"bookmark") url = QUrl(x.attributes().value("href").toString());
        else if (x.name() == u"application" && x.attributes().value("name").compare(want, Qt::CaseInsensitive) == 0 && url.isLocalFile() && QFile::exists(url.toLocalFile())) r.prepend(url);
    }
    return r.mid(0, 10);
}

class JumpList : public QMenu {
public:
    using QMenu::QMenu;
    void title(const QString &t) {
        auto *a = new QWidgetAction(this);
        auto *l = new QLabel(t);
        l->setFont(look::font(9));
        look::css(l, QStringLiteral("color:#1e3287;padding:5px 10px 3px 8px;background:transparent"));
        l->setMinimumWidth(240);
        a->setDefaultWidget(l);
        addAction(a);
    }
};

void Bar::taskMenu(int i) {
    const Task t = tasks[i];
    auto *m = new JumpList(this);
    const auto files = recent(t.id);
    if (!files.isEmpty()) {
        m->title(tr("Recent"));
        for (const auto &u : files)
            m->addAction(look::icon(QMimeDatabase().mimeTypeForUrl(u).iconName(), QStringLiteral("text-x-generic")), u.fileName(), [=] { launch(t.app, {u}); });
    }
    if (t.app && !t.app->actions().isEmpty()) {
        m->title(tr("Tasks"));
        for (const auto &a : t.app->actions()) if (!a.noDisplay()) m->addAction(look::icon(a.icon()), a.text(), [=] { launch(t.app, {}, a.name()); });
    }
    if (!m->isEmpty()) m->addSeparator();
    if (t.app) {
        m->addAction(t.icon, t.app->name(), [=] { launch(t.app); });
        m->addAction(look::icon(t.pinned ? "window-unpin" : "window-pin"), t.pinned ? tr("Unpin this program from taskbar") : tr("Pin this program to taskbar"), this, [=, this] { pin(t.id, !t.pinned); });
    }
    if (!t.windows.isEmpty())
        m->addAction(look::icon(QStringLiteral("window-close")), t.windows.size() > 1 ? tr("Close all windows") : tr("Close window"), this, [=] {
            for (auto *w : t.windows) if (Windows::self()->all.contains(w)) w->requestClose();
        });
    const QRect r = rectOf({Button, i});
    showMenu(m, this, {r.center().x() - m->sizeHint().width() / 2, -m->sizeHint().height() - 6});
}

void Bar::wheelEvent(QWheelEvent *e) {
    const Hit h = at(e->position().toPoint());
    if (h.part == Sound) Audio::self()->set(Audio::self()->volume + (e->angleDelta().y() > 0 ? 2 : -2));
    if (h.part == Item) Tray::self()->scroll(h.index, e->angleDelta().y());
}

void Bar::focus(Part part) {
    auto *l = Layer::get(windowHandle());
    if (keys && part == Button) return step(1);
    keys = true;
    l->setKeyboardInteractivity(Layer::KeyboardInteractivityExclusive);
    windowHandle()->requestUpdate();
    setFocusPolicy(Qt::StrongFocus);
    setFocus();
    hot = part == Button && tasks.isEmpty() ? Hit{Orb} : Hit{part};
    showHot();
}

void Bar::unfocus() {
    if (!keys) return;
    keys = false;
    Layer::get(windowHandle())->setKeyboardInteractivity(Layer::KeyboardInteractivityNone);
    hot = {};
    Preview::self()->hideSoon();
    update();
}

void Bar::showHot() {
    if (hot.part == Button && !tasks[hot.index].windows.isEmpty()) Preview::self()->show(hot.index, rectOf(hot).center().x());
    else Preview::self()->hideNow();
    update();
}

void Bar::step(int by) {
    QList<Hit> order{{Orb}};
    for (int i = 0; i < tasks.size(); ++i) order << Hit{Button, i};
    QList<QPair<int, Hit>> tray;
    for (const auto &[h, r] : std::as_const(zones)) if (h.part != Orb && h.part != Button) tray << qMakePair(r.x(), h);
    std::ranges::sort(tray, {}, &QPair<int, Hit>::first);
    for (const auto &t : std::as_const(tray)) order << t.second;
    const int n = order.size();
    hot = order[(std::max<int>(order.indexOf(hot), 0) + by + n) % n];
    showHot();
}

void Bar::keyPressEvent(QKeyEvent *e) {
    switch (e->key()) {
    case Qt::Key_Left: case Qt::Key_Up: case Qt::Key_Backtab: return step(-1);
    case Qt::Key_Right: case Qt::Key_Down: case Qt::Key_Tab: return step(1);
    case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Space: {
        const Hit h = hot;
        unfocus();
        return h.part == Orb ? Start::self()->toggle() : press(h);
    }
    case Qt::Key_Menu: { const Hit h = hot; unfocus(); return context(h, rectOf(h).center()); }
    case Qt::Key_Escape: return unfocus();
    default: QWidget::keyPressEvent(e);
    }
}

void Bar::focusOutEvent(QFocusEvent *) { unfocus(); }

void Bar::leaveEvent(QEvent *) {
    if (keys) return;
    if (hot.part == Edge) Windows::self()->peek({});
    hot = {};
    hover.stop();
    peekTimer.stop();
    Preview::self()->hideSoon();
    update();
}

void Bar::resizeEvent(QResizeEvent *) {
    arrange();
    frost(this, rect());
}

bool Bar::event(QEvent *e) {
    if (e->type() == QEvent::Show) QTimer::singleShot(0, this, [this] { arrange(); frost(this, rect()); });
    return QWidget::event(e);
}

void Bar::dragEnterEvent(QDragEnterEvent *e) { e->accept(); }

void Bar::dragMoveEvent(QDragMoveEvent *e) {
    const Hit h = at(e->position().toPoint());
    if (h != hot) hot = h, update(), dwell.start(600);
    e->setAccepted(h.part == Button || std::ranges::any_of(e->mimeData()->urls(), [](const QUrl &u) { return u.path().endsWith(QLatin1String(".desktop")); }));
}

void Bar::dropEvent(QDropEvent *e) {
    dwell.stop();
    const Hit h = at(e->position().toPoint());
    const auto urls = e->mimeData()->urls();
    for (const auto &u : urls)
        if (u.path().endsWith(QLatin1String(".desktop")))
            if (auto s = KService::serviceByStorageId(u.fileName())) return pin(s->storageId(), true);
    if (h.part == Button) launch(tasks[h.index].app, urls);
}

void Bar::progress(const QString &id, qreal value) {
    for (int i = 0; i < tasks.size(); ++i)
        if (tasks[i].id == id && tasks[i].progress != value) tasks[i].progress = value, update(rectOf({Button, i}));
}

void Bar::launcherEntry(const QString &uri, const QVariantMap &v) {
    const QString id = uri.section(u'/', -1);
    for (int i = 0; i < tasks.size(); ++i) {
        if (tasks[i].id != id) continue;
        if (v.contains("progress")) tasks[i].progress = v["progress"].toDouble();
        if (v.contains("progress-visible") && !v["progress-visible"].toBool()) tasks[i].progress = -1;
        if (v.contains("count")) tasks[i].badge = v["count"].toInt();
        if (v.contains("count-visible") && !v["count-visible"].toBool()) tasks[i].badge = 0;
        update(rectOf({Button, i}));
    }
}
