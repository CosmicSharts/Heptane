#include "../lib/look.h"
#include <KModifierKeyInfo>
#include <KWayland/Client/connection_thread.h>
#include <KWayland/Client/fakeinput.h>
#include <KWayland/Client/registry.h>
#include <QtDBus>
#include <linux/input-event-codes.h>
#include <xkbcommon/xkbcommon.h>

using namespace KWayland::Client;
static QString tr(const char *t) { return QCoreApplication::translate("Keyboard", t); }

class Keyboard : public QWidget {
    Q_OBJECT
public:
    Keyboard() : conf(QStringLiteral("heptane"), QStringLiteral("osk")) {
        setWindowTitle(tr("On-Screen Keyboard")), setWindowFlag(Qt::WindowDoesNotAcceptFocus), setAttribute(Qt::WA_ShowWithoutActivating), setAttribute(Qt::WA_OpaquePaintEvent);
        setMouseTracking(true), setMinimumSize(420, 130);
        auto *c = ConnectionThread::fromApplication(qApp);
        auto *r = new Registry(this);
        connect(r, &Registry::fakeInputAnnounced, this, [this, r](quint32 n, quint32 v) { in = r->createFakeInput(n, v, this), in->authenticate(QStringLiteral("heptane-osk"), windowTitle()); });
        r->create(c), r->setup(), c->roundtrip();
        connect(&hold, &QTimer::timeout, this, [this] { hold.setInterval(45); if (down >= 0) tap(keys[down]); });
        connect(&mods, &KModifierKeyInfo::keyLocked, this, [this] { update(); });
        load();
        const auto bus = QDBusConnection::sessionBus();
        auto(bus).connect(QStringLiteral("org.kde.keyboard"), QStringLiteral("/Layouts"), QStringLiteral("org.kde.KeyboardLayouts"), QStringLiteral("layoutChanged"), this, SLOT(load()));
        auto(bus).connect(QStringLiteral("org.kde.keyboard"), QStringLiteral("/Layouts"), QStringLiteral("org.kde.KeyboardLayouts"), QStringLiteral("layoutListChanged"), this, SLOT(load()));
        build(), look::remember(this, QStringLiteral("osk"), {832, 252});
    }
    ~Keyboard() override { drop(true), xkb_keymap_unref(map); }

public slots:
    void load() {
        QSettings k(QStandardPaths::locate(QStandardPaths::ConfigLocation, QStringLiteral("kxkbrc")), QSettings::IniFormat);
        const auto layouts = k.value("Layout/LayoutList", "us").toStringList(), kinds = k.value("Layout/VariantList").toStringList();
        auto m = QDBusMessage::createMethodCall("org.kde.keyboard", "/Layouts", "org.kde.KeyboardLayouts", "getLayout");
        const QDBusReply<uint> now = QDBusConnection::sessionBus().call(m, QDBus::Block, 300);
        const int i = now.isValid() ? int(now.value()) : 0;
        const QByteArray layout = layouts.value(i, QStringLiteral("us")).toUtf8(), kind = kinds.value(i).toUtf8();
        auto *c = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
        const xkb_rule_names n{nullptr, "pc105", layout.constData(), kind.constData(), nullptr};
        xkb_keymap_unref(map), map = xkb_keymap_new_from_names(c, &n, XKB_KEYMAP_COMPILE_NO_FLAGS);
        xkb_context_unref(c), update();
    }

protected:
    struct Key { int code; QString text; qreal x, w; int row; QRectF at; };

    void resizeEvent(QResizeEvent *) override {
        const qreal u = (width() - 10) / units, h = (height() - 10) / 5.;
        for (auto &k : keys) k.at = QRectF(5 + k.x * u, 5 + k.row * h, k.w * u, h).adjusted(1.5, 1.5, -1.5, -1.5);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), look::vertical(rect(), {{0, 0xff56606c}, {.08, 0xff343c47}, {1, 0xff171b21}}));
        const bool shift = held.contains(KEY_LEFTSHIFT) || held.contains(KEY_RIGHTSHIFT), caps = mods.isKeyLocked(Qt::Key_CapsLock);
        for (int i = 0; i < keys.size(); ++i) {
            const auto &k = keys[i];
            const bool on = i == down || held.contains(k.code) || (k.code == KEY_FN && fn) || (k.code == KEY_CAPSLOCK && caps) || (k.code == KEY_SCROLLLOCK && mods.isKeyLocked(Qt::Key_ScrollLock));
            const bool wide = sticky(k.code) || k.text.size();
            const qreal r = std::min(5., k.at.height() * .14);
            const QLinearGradient g = on ? look::halves(k.at, 0xffffffff, 0xffe3ecf5, 0xffc9d8e8, 0xffeaf3fb) : i == hot ? look::halves(k.at, 0xff8292a5, 0xff5c6c80, 0xff43536a, 0xff66809d) : wide ? look::halves(k.at, 0xff59626e, 0xff3a424d, 0xff272d36, 0xff343c47) : look::halves(k.at, 0xff6d7784, 0xff49525e, 0xff323a45, 0xff434d5a);
            look::panel(&p, k.at, r, g, on ? 0xff9fc4e6 : 0xff0a0c10, on ? 0xffffffff : 0x4cffffff);
            p.setPen(on ? QColor(0x101418) : Qt::white);
            draw(&p, k, shift, caps);
        }
    }
    void draw(QPainter *p, const Key &k, bool shift, bool caps) {
        const QRectF b = k.at.adjusted(k.at.height() * .16, k.at.height() * .08, -k.at.height() * .1, -k.at.height() * .08);
        QFont f = look::font();
        if (k.code == KEY_LEFTMETA) {
            const qreal s = b.height() * .17;
            const QPointF c = k.at.center();
            static const QRgb four[]{0xfff0562f, 0xff86c62d, 0xfff7bd1c, 0xff33a1f0};
            for (int i = 0; i < 4; ++i) p->save(), p->translate(c), p->rotate(i * 90), p->translate(0, -s * 1.32), p->rotate(45), p->setPen(Qt::NoPen), p->setBrush(QColor(four[i])), p->drawRoundedRect(QRectF(-s * .78, -s * .78, s * 1.56, s * 1.56), s * .3, s * .3), p->restore();
            return;
        }
        if (k.code == KEY_UP || k.code == KEY_DOWN || k.code == KEY_LEFT || k.code == KEY_RIGHT) return look::arrow(p, k.at.center(), k.at.height() * .3, k.code == KEY_UP ? Qt::UpArrow : k.code == KEY_DOWN ? Qt::DownArrow : k.code == KEY_LEFT ? Qt::LeftArrow : Qt::RightArrow, p->pen().color());
        if (k.code == KEY_COMPOSE) {
            const QRectF m(k.at.center() - QPointF(6, 7), QSizeF(12, 14));
            p->setBrush(Qt::NoBrush), p->drawRect(m);
            for (int y = 0; y < 3; ++y) p->drawLine(QPointF(m.left() + 2.5, m.top() + 4 + y * 3), QPointF(m.right() - 2.5, m.top() + 4 + y * 3));
            return;
        }
        QString t = k.text;
        if (fn && k.row == 0) for (int i = 0; i < 12; ++i) if (k.code == KEY_1 + i) t = QStringLiteral("F%1").arg(i + 1);
        if (!t.isEmpty()) {
            f.setPixelSize(std::clamp(int(b.height() * .36), 8, 15));
            const int w = QFontMetrics(f).horizontalAdvance(t);
            if (w > b.width()) f.setPixelSize(std::max(7, int(f.pixelSize() * b.width() / w)));
            return p->setFont(f), p->drawText(b, Qt::AlignLeft | Qt::AlignTop, t);
        }
        const QString a = sign(k.code, 0), c = sign(k.code, 1);
        f.setPixelSize(std::clamp(int(b.height() * .52), 9, 26)), p->setFont(f);
        if (!a.isEmpty() && a.at(0).isLetter()) return p->drawText(b, Qt::AlignLeft | Qt::AlignTop, shift != caps ? c : a);
        p->drawText(b, Qt::AlignLeft | Qt::AlignBottom, shift ? c : a);
        f.setPixelSize(std::max(7, int(f.pixelSize() * .72))), p->setFont(f);
        QColor dim = p->pen().color();
        dim.setAlpha(170), p->setPen(dim), p->drawText(b, Qt::AlignRight | Qt::AlignTop, shift ? a : c);
    }

    int at(QPointF q) const { for (int i = 0; i < keys.size(); ++i) if (keys[i].at.contains(q)) return i; return -1; }
    void mouseMoveEvent(QMouseEvent *e) override { if (const int i = at(e->position()); i != hot) hot = i, update(); }
    void leaveEvent(QEvent *) override { hot = -1, update(); }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() != Qt::LeftButton || (down = at(e->position())) < 0) return;
        if (conf.value("click", true).toBool()) look::sound("button-pressed");
        const auto k = keys[down];
        update();
        if (k.code < 0) return;
        if (k.code == KEY_FN) return void(fn = !fn);
        if (sticky(k.code)) {
            if (held.removeOne(k.code)) return send(k.code, false);
            held << k.code;
            return send(k.code, true);
        }
        tap(k);
        if (k.code != KEY_CAPSLOCK && k.code != KEY_SCROLLLOCK) hold.start(420);
    }
    void mouseReleaseEvent(QMouseEvent *) override {
        hold.stop();
        const int was = std::exchange(down, -1);
        if (was >= 0 && keys[was].code == -1) return options();
        if (was >= 0 && !sticky(keys[was].code) && keys[was].code > 0 && keys[was].code != KEY_FN) drop(false);
        update();
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override { mousePressEvent(e); }

private:
    static bool sticky(int c) { return c == KEY_LEFTSHIFT || c == KEY_RIGHTSHIFT || c == KEY_LEFTCTRL || c == KEY_RIGHTCTRL || c == KEY_LEFTALT || c == KEY_RIGHTALT || c == KEY_LEFTMETA; }
    void send(int code, bool on) { if (in) on ? in->requestKeyboardKeyPress(code) : in->requestKeyboardKeyRelease(code), ConnectionThread::fromApplication(qApp)->flush(); }
    void tap(const Key &k) {
        int c = k.code;
        if (fn && k.row == 0) for (int i = 0; i < 12; ++i) if (c == KEY_1 + i) { c = i < 10 ? KEY_F1 + i : KEY_F11 + i - 10; break; }
        send(c, true), send(c, false);
    }
    void drop(bool all) { for (int c : std::exchange(held, {})) send(c, false); if (!all) fn = false; }

    QString sign(int code, int level) const {
        const xkb_keysym_t *s = nullptr;
        if (!map || xkb_keymap_key_get_syms_by_level(map, code + 8, 0, level, &s) < 1) return {};
        char32_t u = xkb_keysym_to_utf32(s[0]);
        if (!u) {
            static const QHash<quint32, char32_t> dead{{XKB_KEY_dead_grave, U'`'}, {XKB_KEY_dead_acute, U'´'}, {XKB_KEY_dead_circumflex, U'^'}, {XKB_KEY_dead_tilde, U'~'}, {XKB_KEY_dead_diaeresis, U'¨'}, {XKB_KEY_dead_abovering, U'°'}, {XKB_KEY_dead_cedilla, U'¸'}, {XKB_KEY_dead_caron, U'ˇ'}};
            u = dead.value(s[0]);
        }
        return u ? QString::fromUcs4(&u, 1) : QString();
    }

    void build() {
        qreal x = 0;
        int row = 0;
        auto add = [&](int code, qreal w = 1, const QString &t = {}) { keys << Key{code, t, x, w, row, {}}, x += w; };
        auto run = [&](int from, int n) { for (int i = 0; i < n; ++i) add(from + i); };
        auto side = [&](int a, const char *s, int b, const char *t) { x = 15.2, add(a, 1.3, tr(s)), add(b, 1.3, tr(t)); };
        add(KEY_ESC, 1, tr("Esc")), add(KEY_GRAVE), run(KEY_1, 12), add(KEY_BACKSPACE, 15 - x, tr("Bksp")), side(KEY_HOME, "Home", KEY_PAGEUP, "PgUp");
        x = 0, ++row, add(KEY_TAB, 1.1, tr("Tab")), run(KEY_Q, 12), add(KEY_BACKSLASH), add(KEY_DELETE, 15 - x, tr("Del")), side(KEY_END, "End", KEY_PAGEDOWN, "PgDn");
        x = 0, ++row, add(KEY_CAPSLOCK, 1.8, tr("Caps")), run(KEY_A, 11), add(KEY_ENTER, 15 - x, tr("Enter")), side(KEY_INSERT, "Insert", KEY_PAUSE, "Pause");
        x = 0, ++row, add(KEY_LEFTSHIFT, 2.3, tr("Shift")), run(KEY_Z, 10), add(KEY_UP), add(KEY_RIGHTSHIFT, 15 - x, tr("Shift")), side(KEY_SYSRQ, "PrtScn", KEY_SCROLLLOCK, "ScrLk");
        x = 0, ++row, add(KEY_FN, 1, tr("Fn")), add(KEY_LEFTCTRL, 1.3, tr("Ctrl")), add(KEY_LEFTMETA), add(KEY_LEFTALT, 1, tr("Alt")), add(KEY_SPACE, 5, QStringLiteral(" ")), add(KEY_RIGHTALT, 1, tr("Alt")), add(KEY_RIGHTCTRL, 1, tr("Ctrl")), add(KEY_LEFT), add(KEY_DOWN), add(KEY_RIGHT), add(KEY_COMPOSE, 15 - x), x = 15.2, add(-1, 2.6, tr("Options"));
        units = 17.8;
    }
    void options() {
        look::Dialog d(tr("Options"), 330, this);
        auto *a = new QCheckBox(tr("Use click sound"));
        a->setChecked(conf.value("click", true).toBool()), d.body->addWidget(a), d.foot->addStretch(1);
        d.button(tr("OK"), [&d] { d.accept(); })->setDefault(true), d.button(tr("Cancel"), [&d] { d.reject(); });
        if (d.exec() == QDialog::Accepted) conf.setValue("click", a->isChecked());
    }

    QSettings conf;
    QList<Key> keys;
    QList<int> held;
    FakeInput *in = nullptr;
    KModifierKeyInfo mods;
    QTimer hold;
    xkb_keymap *map = nullptr;
    qreal units = 1;
    int hot = -1, down = -1;
    bool fn = false;
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    const QString id = QStringLiteral("heptane-osk");
    app.setApplicationName(id), app.setDesktopFileName(id), app.setWindowIcon(look::icon(id));
    if (!QDBusConnection::sessionBus().registerService(QStringLiteral("org.heptane.Keyboard"))) return 0;
    Keyboard k;
    k.show();
    return app.exec();
}

#include "osk.moc"
