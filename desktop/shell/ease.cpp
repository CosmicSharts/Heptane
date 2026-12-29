#include "explorer.h"
#include "control.h"

static QString tr(const char *s) { return Control::tr(s); }

static void kwin(const char *shortcut) {
    auto m = QDBusMessage::createMethodCall("org.kde.kglobalaccel", "/component/kwin", "org.kde.kglobalaccel.Component", "invokeShortcut");
    QDBusConnection::sessionBus().send(m << QString::fromLatin1(shortcut));
}
static void changed(int what) { QDBusConnection::sessionBus().send(QDBusMessage::createSignal("/KGlobalSettings", "org.kde.KGlobalSettings", "notifyChange") << what << 0); }
static void reload() { QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall("org.kde.KWin", "/KWin", "org.kde.KWin", "reconfigure")); }
static KConfigGroup group(const char *file, const char *name) { return KSharedConfig::openConfig(QString::fromLatin1(file))->group(QString::fromLatin1(name)); }

struct Page : Sheet {
    QList<std::function<void()>> all;
    Page(Explorer *w, const QString &head, const QString &intro) : Sheet(w, head, intro, {}) {
        button(tr("OK"), [=, this] { apply(), w->go(QUrl(QStringLiteral("control:/ease"))); })->setDefault(true);
        button(tr("Cancel"), [=] { w->go(QUrl(QStringLiteral("control:/ease"))); }), button(tr("Apply"), [this] { apply(); });
    }
    void apply() { for (const auto &f : all) f(); }
    void part(const QString &t) { body->addSpacing(6), body->addWidget(section(t)); }
    void note(const QString &t) { auto *l = new QLabel(t); l->setWordWrap(true), l->setIndent(20), look::css(l, QStringLiteral("color:#444")), body->addWidget(l); }
    QCheckBox *check(const QString &t, bool on, std::function<void(bool)> set) {
        auto *c = new QCheckBox(t);
        c->setChecked(on), body->addWidget(c);
        auto was = std::make_shared<bool>(on);
        all << [=] { if (c->isChecked() != *was) set(*was = c->isChecked()); };
        return c;
    }
    void key(const QString &t, const char *grp, const char *k, const QString &n = {}) {
        auto g = group("kaccessrc", grp);
        check(t, g.readEntry(k, false), [g, k](bool on) mutable { g.writeEntry(k, on, KConfig::Notify), g.sync(); });
        if (!n.isEmpty()) note(n);
    }
    void startup(const QString &t, const QString &id, const QString &n = {}) {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/autostart/"), to = dir + id + QStringLiteral(".desktop");
        check(t, QFileInfo::exists(to), [=](bool on) {
            if (!on) { QFile::remove(to); return; }
            QDir().mkpath(dir);
            QFile::copy(QStandardPaths::locate(QStandardPaths::ApplicationsLocation, id + QStringLiteral(".desktop")), to);
            command(id);
        });
        if (!n.isEmpty()) note(n);
    }
    void go(const QString &t, std::function<void()> f) { body->addWidget(link(t, f)); }
};

const QList<QPair<const char *, int>> &pointerSizes() {
    static const QList<QPair<const char *, int>> l{{QT_TRANSLATE_NOOP("Control", "Regular"), 32}, {QT_TRANSLATE_NOOP("Control", "Large"), 48}, {QT_TRANSLATE_NOOP("Control", "Extra Large"), 64}};
    return l;
}
int pointerSize() { return group("kcminputrc", "Mouse").readEntry("cursorSize", 32); }
void setPointerSize(int n) {
    if (n <= 0 || n == pointerSize()) return;
    auto g = group("kcminputrc", "Mouse");
    g.writeEntry("cursorSize", n, KConfig::Notify), g.sync(), changed(5);
}

static void pointer(Page *s) {
    s->part(tr("Mouse pointers"));
    s->body->addWidget(new QLabel(tr("Change the size of mouse pointers:")));
    auto *h = new QHBoxLayout;
    const int now = pointerSize();
    auto *set = new QButtonGroup(s);
    for (const auto &[name, size] : pointerSizes()) {
        auto *b = new QRadioButton(tr(name));
        b->setIconSize({size, size}), b->setIcon(QIcon(look::pixmap(QIcon(QStringLiteral("/usr/share/heptane/arrow.png")), size, s))), b->setChecked(now == size), set->addButton(b, size), h->addWidget(b), h->addSpacing(18);
    }
    h->addStretch(), s->body->addLayout(h);
    s->all << [=] { setPointerSize(set->checkedId()); };
}

static QWidget *center(Explorer *w) {
    auto *s = new Sheet(w, tr("Make your computer easier to use"), {}, {});
    class Box : public QWidget {
    protected:
        void paintEvent(QPaintEvent *) override {
            QPainter p(this);
            const QRectF b = QRectF(rect()).adjusted(.5, .5, -.5, -.5);
            look::panel(&p, b, 2, look::vertical(b, {{0, 0xfff7fbff}, {1, 0xffe6f0fb}}), 0xffb6cbe4);
        }
    };
    auto *b = new Box;
    auto *g = new QGridLayout(b);
    g->setContentsMargins(16, 12, 16, 14), g->setHorizontalSpacing(30), g->setVerticalSpacing(6);
    auto *t = new QLabel(tr("Quick access to common tools"));
    t->setFont(look::font(10)), look::css(t, QStringLiteral("color:#003399")), g->addWidget(t, 0, 0, 1, 2);
    const std::tuple<const char *, const char *, std::function<void()>> tools[]{
        {"Start Magnifier", "zoom-in", [] { kwin("view_zoom_in"); }}, {"Start Narrator", "heptane-narrator", [] { command(QStringLiteral("heptane-narrator")); }},
        {"Start On-Screen Keyboard", "heptane-osk", [] { command(QStringLiteral("heptane-osk")); }}, {"Stop Magnifier", "zoom-out", [] { kwin("view_actual_size"); }}};
    int n = 0;
    for (const auto &[name, icon, go] : tools) {
        auto *l = new look::Link(tr(name), {}, look::icon(QLatin1String(icon)));
        QObject::connect(l, &QPushButton::clicked, s, go), g->addWidget(l, 1 + n / 2, n % 2), ++n;
    }
    s->body->addWidget(b), s->body->addSpacing(10), s->body->addWidget(section(tr("Explore all settings")));
    const std::tuple<const char *, const char *, const char *, const char *> all[]{
        {"Use the computer without a display", "Optimize for blindness", "heptane-narrator", "ease-nosee"}, {"Make the computer easier to see", "Optimize visual display", "video-display", "ease-see"},
        {"Use the computer without a mouse or keyboard", "Set up alternative input devices", "heptane-osk", "ease-noinput"}, {"Make the mouse easier to use", "Adjust settings for the mouse or other pointing devices", "input-mouse", "ease-mouse"},
        {"Make the keyboard easier to use", "Adjust settings for the keyboard", "input-keyboard", "ease-keyboard"}, {"Make it easier to focus on tasks", "Adjust settings for reading and typing", "text-x-generic", "ease-focus"}};
    for (const auto &[name, note, icon, id] : all) {
        auto *l = new look::Link(tr(name), tr(note), look::icon(QLatin1String(icon)));
        QObject::connect(l, &QPushButton::clicked, w, [=, to = QString::fromLatin1(id)] { w->go(QUrl(QStringLiteral("control:/") + to)); }), s->body->addWidget(l);
    }
    s->body->addStretch();
    return s;
}

static void animations(Page *s) {
    auto g = group("kdeglobals", "KDE");
    s->check(tr("Turn off all unnecessary animations (when possible)"), g.readEntry("AnimationDurationFactor", .5) == 0, [g](bool on) mutable { on ? g.writeEntry("AnimationDurationFactor", 0, KConfig::Notify) : g.revertToDefault("AnimationDurationFactor", KConfig::Notify), g.sync(), changed(3), reload(); });
}
static void hover(Page *s) {
    auto g = group("kwinrc", "Windows");
    s->part(tr("Make it easier to manage windows"));
    s->check(tr("Activate a window by hovering over it with the mouse"), g.readEntry("FocusPolicy", QString()) == u"FocusFollowsMouse", [g](bool on) mutable { on ? g.writeEntry("FocusPolicy", "FocusFollowsMouse") : g.deleteEntry("FocusPolicy"), g.sync(), reload(); });
}
static void keysPart(Page *s) {
    s->part(tr("Control the mouse with the keyboard"));
    s->key(tr("Turn on Mouse Keys"), "Mouse", "MouseKeys", tr("Use the numeric keypad to move the mouse around the screen."));
    s->part(tr("Make it easier to type"));
    s->key(tr("Turn on Sticky Keys"), "Keyboard", "StickyKeys", tr("Press keyboard shortcuts (such as CTRL+ALT+DEL) one key at a time."));
    s->key(tr("Turn on Toggle Keys"), "Keyboard", "ToggleKeysBeep", tr("Hear a tone when you press CAPS LOCK, NUM LOCK, or SCROLL LOCK."));
    s->key(tr("Turn on Filter Keys"), "Keyboard", "SlowKeys", tr("Ignore or slow down brief or repeated keystrokes and adjust keyboard repeat rates."));
    s->key(tr("Ignore repeated keystrokes"), "Keyboard", "BounceKeys");
}

QWidget *easePage(const QString &id, Explorer *w) {
    const QString always = tr("When you select these settings, they will automatically start each time you log on.");
    const QString osk = tr("Type using the mouse or another pointing device by selecting keys from a picture of a keyboard."), narrator = tr("Narrator reads aloud any text on the screen. You will need speakers.");
    if (id == u"ease") return center(w);
    if (id == u"ease-nosee") {
        auto *s = new Page(w, tr("Use the computer without a display"), always);
        s->part(tr("Hear text read aloud")), s->startup(tr("Turn on Narrator"), QStringLiteral("heptane-narrator"), narrator);
        s->part(tr("Adjust time limits and flashing visuals")), animations(s), s->body->addStretch();
        return s;
    }
    if (id == u"ease-see") {
        auto *s = new Page(w, tr("Make the computer easier to see"), always);
        s->part(tr("Hear text and descriptions read aloud")), s->startup(tr("Turn on Narrator"), QStringLiteral("heptane-narrator"), narrator);
        s->part(tr("Make things on the screen larger")), s->go(tr("Change the size of text and icons"), [w] { w->go(QUrl(QStringLiteral("control:/display"))); }), s->go(tr("Turn on Magnifier"), [] { kwin("view_zoom_in"); });
        pointer(s), s->part(tr("Make things on the screen easier to see")), animations(s);
        s->go(tr("Fine tune window color and transparency"), [w] { w->go(QUrl(QStringLiteral("control:/color"))); }), s->body->addStretch();
        return s;
    }
    if (id == u"ease-noinput") {
        auto *s = new Page(w, tr("Use the computer without a mouse or keyboard"), always);
        s->part(tr("Type using a pointing device")), s->startup(tr("Use On-Screen Keyboard"), QStringLiteral("heptane-osk"), osk), s->body->addStretch();
        return s;
    }
    if (id == u"ease-mouse") {
        auto *s = new Page(w, tr("Make the mouse easier to use"), always);
        pointer(s), s->part(tr("Control the mouse with the keyboard"));
        s->key(tr("Turn on Mouse Keys"), "Mouse", "MouseKeys", tr("Use the numeric keypad to move the mouse around the screen."));
        hover(s), s->part(tr("See also")), s->go(tr("Mouse settings"), [] { control(QStringLiteral("mouse")); }), s->body->addStretch();
        return s;
    }
    if (id == u"ease-keyboard") {
        auto *s = new Page(w, tr("Make the keyboard easier to use"), always);
        keysPart(s), s->part(tr("See also")), s->go(tr("Keyboard settings"), [] { control(QStringLiteral("keyboard")); }), s->body->addStretch();
        return s;
    }
    auto *s = new Page(w, tr("Make it easier to focus on tasks"), always);
    s->part(tr("Reading")), s->startup(tr("Turn on Narrator"), QStringLiteral("heptane-narrator"), narrator);
    keysPart(s), s->part(tr("Adjust time limits and flashing visuals")), animations(s), s->body->addStretch();
    return s;
}

class Welcome : public QWidget {
public:
    struct Task { const char *name, *text, *press, *icon; std::function<void()> go; };
    explicit Welcome(Explorer *w) : w(w) {
        auto page = [w](const char *p) { return [w, u = QUrl(QStringLiteral("control:/") + QLatin1String(p))] { w->go(u); }; };
        all = {{"Personalize Heptane", "Choose how your computer looks and sounds. Change the theme, the desktop background, the window color, and the screen saver.", "Personalize Heptane", "preferences-desktop-theme", page("personalize")},
               {"Connect to the Internet", "See which networks are in range, and connect to one.", "Connect to the Internet", "network-workgroup", page("network")},
               {"Transfer files from another computer", "Plug in a drive that holds your documents, pictures, and music, and copy them to your libraries.", "Open Computer", "computer", [w] { w->go(QUrl(QStringLiteral("computer:/"))); }},
               {"Add new users to your computer", "Give everyone who uses this computer their own account, with their own files and settings.", "Add new users", "system-users", page("users")},
               {"Change the size of the text on your screen", "Make text and other items larger so they are easier to see.", "Change the size of the text", "video-display", page("display")},
               {"Choose your default programs", "Decide which program opens your webpages, e-mail, music, and pictures.", "Choose default programs", "preferences-desktop-default-applications", page("defaults")},
               {"Get the latest updates", "Keep Heptane and your programs secure and up to date.", "Check for updates", "system-software-update", page("update")},
               {"Add gadgets to your desktop", "Keep the time, the weather, and your pictures in view.", "Add gadgets", "heptane-gadgets", [] { command(QStringLiteral("heptane-gadgets")); }},
               {"Make your computer easier to use", "Turn on Magnifier, Narrator, or the On-Screen Keyboard.", "Open Ease of Access Center", "preferences-desktop-accessibility", page("ease")}};
        setMouseTracking(true), setAutoFillBackground(true), setBackgroundRole(QPalette::Base), setFocusPolicy(Qt::StrongFocus);
        go = new QPushButton(this);
        connect(go, &QPushButton::clicked, this, [this] { all[now].go(); });
        pick(0);
    }

protected:
    static constexpr int Top = 168;
    int cols() const { return width() > 620 ? 3 : 2; }
    QRect cell(int i) const { const int c = cols(), n = (width() - 40) / c; return {20 + i % c * n, Top + 46 + i / c * 62, n - 8, 58}; }
    int at(QPointF q) const { for (int i = 0; i < all.size(); ++i) if (cell(i).contains(q.toPoint())) return i; return -1; }
    void pick(int i) { now = i, go->setText(tr(all[i].press) + QStringLiteral("  \u2192")), go->adjustSize(), resizeEvent(nullptr), update(); }
    void resizeEvent(QResizeEvent *) override { go->setGeometry(28, Top - 46, go->sizeHint().width() + 16, 26); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        const QRect h(0, 0, width(), Top);
        QLinearGradient g(0, 0, width(), Top);
        g.setColorAt(0, look::tone(0xf4fafe)), g.setColorAt(.5, look::tone(0xcfe6f7)), g.setColorAt(1, look::tone(0x6fb2e2)), p.fillRect(h, g);
        QRadialGradient sun(width() - 130, 70, 210);
        sun.setColorAt(0, QColor(255, 255, 255, 235)), sun.setColorAt(.5, QColor(255, 255, 255, 70)), sun.setColorAt(1, Qt::transparent), p.fillRect(h, sun);
        p.setClipRect(h);
        for (int k = 0; k < 14; ++k) {
            QPainterPath a(QPointF(0, 150 + k * 2.4));
            a.cubicTo(width() * .3, 60 + k * 7, width() * .55, 210 - k * 5, width(), 40 + k * 8);
            p.setPen(QPen(QColor(255, 255, 255, 34 + k * 5), 1.1)), p.drawPath(a);
        }
        p.setClipping(false), p.fillRect(0, Top, width(), 1, look::tone(0xa9c9e2));
        const auto &t = all[now];
        const QPixmap m = look::pixmap(look::icon(QLatin1String(t.icon)), 128, this);
        p.drawPixmap(width() - 176, 20, m);
        p.setPen(look::tone(0x003399)), p.setFont(look::font(15)), p.drawText(QRect(28, 20, width() - 220, 32), Qt::AlignVCenter, tr(t.name));
        p.setPen(look::tone(0x202428)), p.setFont(look::font(9)), p.drawText(QRect(28, 58, std::min(470, width() - 230), 60), Qt::TextWordWrap, tr(t.text));
        p.setPen(look::tone(0x003399)), p.setFont(look::font(10)), p.drawText(QRect(24, Top + 12, 400, 24), Qt::AlignVCenter, tr("Get started with Heptane"));
        p.setFont(look::font());
        for (int i = 0; i < all.size(); ++i) {
            const QRect r = cell(i);
            look::item(&p, r, i == now, i == hot, hasFocus() || go->hasFocus());
            p.drawPixmap(r.left() + 8, r.top() + 13, look::pixmap(look::icon(QLatin1String(all[i].icon)), 32, this));
            p.setPen(look::tone(0)), p.drawText(r.adjusted(50, 2, -6, -2), Qt::AlignVCenter | Qt::TextWordWrap, tr(all[i].name));
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override { if (const int i = at(e->position()); i != hot) hot = i, update(); }
    void leaveEvent(QEvent *) override { hot = -1, update(); }
    void mousePressEvent(QMouseEvent *e) override { if (const int i = at(e->position()); i >= 0) pick(i); }
    void mouseDoubleClickEvent(QMouseEvent *e) override { if (const int i = at(e->position()); i >= 0) all[i].go(); }
    void keyPressEvent(QKeyEvent *e) override {
        const int c = cols(), k = e->key(), to = k == Qt::Key_Left ? now - 1 : k == Qt::Key_Right ? now + 1 : k == Qt::Key_Up ? now - c : k == Qt::Key_Down ? now + c : -1;
        if (k == Qt::Key_Return || k == Qt::Key_Enter) return all[now].go();
        if (to >= 0 && to < all.size()) return pick(to);
        QWidget::keyPressEvent(e);
    }

private:
    Explorer *w;
    QList<Task> all;
    QPushButton *go;
    int now = 0, hot = -1;
};

QWidget *welcomePage(Explorer *w) { return new Welcome(w); }
