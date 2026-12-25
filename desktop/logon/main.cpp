#include "../lib/greetd.h"
#include "../lib/look.h"
#include <LayerShellQt/Window>
#include <QtConcurrent>
#include <QtDBus>
#include <pwd.h>
#include <security/pam_appl.h>
#include <unistd.h>

struct User { QString login, name, hint; QPixmap picture; bool open = false, dark = false; };

static QPixmap face(const QString &login, const QString &home) {
    for (const auto &f : {QStringLiteral("/var/lib/AccountsService/icons/") + login, home + QStringLiteral("/.face"), QStringLiteral("/usr/share/heptane/users/default.png")})
        if (const QImage i(f); !i.isNull()) return QPixmap::fromImage(i.scaled(256, 256, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
    return {};
}

static User describe(const passwd *u) {
    User x{QString::fromLocal8Bit(u->pw_name), QString::fromUtf8(u->pw_gecos).section(u',', 0, 0), {}};
    if (x.name.isEmpty()) x.name = x.login;
    x.picture = face(x.login, QString::fromLocal8Bit(u->pw_dir));
    auto m = QDBusMessage::createMethodCall("org.freedesktop.Accounts", "/org/freedesktop/Accounts/User" + QString::number(u->pw_uid), "org.freedesktop.DBus.Properties", "GetAll");
    const auto all = qdbus_cast<QVariantMap>(QDBusConnection::systemBus().call(m << "org.freedesktop.Accounts.User", QDBus::Block, 1500).arguments().value(0));
    x.open = all["PasswordMode"].toInt() == 2, x.hint = all["PasswordHint"].toString(), x.dark = all["BackgroundFile"].toString().endsWith(u"/logon-night.jpg");
    return x;
}

static int converse(int n, const pam_message **m, pam_response **r, void *data) {
    *r = static_cast<pam_response *>(calloc(n, sizeof(pam_response)));
    for (int i = 0; i < n; ++i)
        if (m[i]->msg_style == PAM_PROMPT_ECHO_OFF || m[i]->msg_style == PAM_PROMPT_ECHO_ON) (*r)[i].resp = strdup(static_cast<const char *>(data));
    return PAM_SUCCESS;
}

static bool verify(const QByteArray &login, const QByteArray &secret) {
    pam_conv c{converse, const_cast<char *>(secret.constData())};
    pam_handle_t *h = nullptr;
    if (pam_start("heptane", login.constData(), &c, &h) != PAM_SUCCESS) return false;
    const int r = pam_authenticate(h, 0);
    if (r == PAM_SUCCESS) pam_setcred(h, PAM_REFRESH_CRED);
    pam_end(h, r);
    return r == PAM_SUCCESS;
}

class Screen : public QWidget {
public:
    Screen(QScreen *on, bool main) : main(main) {
        setAttribute(Qt::WA_NativeWindow);
        setScreen(on), windowHandle()->setScreen(on);
        using L = LayerShellQt::Window;
        auto *l = L::get(windowHandle());
        l->setLayer(L::LayerOverlay), l->setAnchors({L::AnchorTop, L::AnchorBottom, L::AnchorLeft, L::AnchorRight});
        l->setExclusiveZone(-1), l->setKeyboardInteractivity(main ? L::KeyboardInteractivityExclusive : L::KeyboardInteractivityNone);
        resize(on->size());
        setMouseTracking(true);
        if (main) build();
    }

    bool lock = qEnvironmentVariableIsEmpty("GREETD_SOCK");

private:
    enum State { Choose, Enter, Busy, Wrong };

    void build() {
        if (lock) users << describe(getpwuid(getuid()));
        else {
            setpwent();
            while (const auto *u = getpwent()) if (u->pw_uid >= 1000 && u->pw_uid < 60000 && !strstr(u->pw_shell, "nologin")) users << describe(u);
            endpwent();
            bus = new Greetd;
            bus->on = [this](const QJsonObject &o) { reply(o); };
        }
        secret = new QLineEdit(this);
        secret->setEchoMode(QLineEdit::Password);
        secret->setPlaceholderText(tr("Password"));
        secret->setFont(look::font(10));
        secret->setFixedSize(225, 26);
        secret->setContextMenuPolicy(Qt::NoContextMenu);
        secret->installEventFilter(this);
        connect(secret, &QLineEdit::returnPressed, this, [this] { go(); });
        ok = look::glassy(tr("OK"), this), other = look::glassy(tr("Switch User"), this);
        connect(ok, &QPushButton::clicked, this, [this] { set(Enter); });
        connect(other, &QPushButton::clicked, this, [this] { set(Choose); });
        spin.setInterval(40);
        connect(&spin, &QTimer::timeout, this, [this] { ++step, update(QRect(centre() + QPoint(-120, 90), QSize(240, 60))); });
        const QString last = QSettings(QStringLiteral("/var/lib/heptane/logon.conf"), QSettings::IniFormat).value(QStringLiteral("last")).toString();
        for (int i = 0; i < users.size(); ++i) if (users[i].login == last) who = i;
        set(users.size() > 1 && last.isEmpty() ? Choose : Enter);
    }

    QPoint centre() const { return {width() / 2, height() / 2 - 16}; }
    QRect tile(int i) const {
        const int n = users.size(), cols = std::min(n, std::max(1, width() / 190)), rows = (n + cols - 1) / cols;
        return {width() / 2 - cols * 95 + i % cols * 190 + 45, height() / 2 - rows * 85 + i / cols * 170, 100, 100};
    }
    QRect arrow() const { return {secret->geometry().right() + 8, secret->y() - 2, 30, 30}; }
    QRect power() const { return {width() - 86, height() - 62, 38, 28}; }
    QRect more() const { return {width() - 47, height() - 62, 20, 28}; }
    QRect ease() const { return {34, height() - 62, 38, 28}; }

    void set(State s) {
        state = s;
        const auto c = centre();
        secret->move(c.x() - 112, c.y() + 98), ok->move(c.x() - ok->width() / 2, c.y() + 132);
        other->move(c.x() - ok->width() / 2, c.y() + 168);
        const bool open = !users.isEmpty() && users[who].open;
        secret->setVisible(s == Enter && !open), ok->setVisible(s == Wrong), other->setVisible(s == Enter && users.size() > 1);
        if (s == Enter) secret->clear(), secret->setFocus();
        if (s == Wrong) ok->setFocus();
        if (s == Busy) setFocus();
        s == Busy ? spin.start() : spin.stop();
        update();
    }

    void go() {
        if (state != Enter || users.isEmpty()) return;
        const auto pw = secret->text().toUtf8();
        set(Busy);
        word = QString::fromUtf8(pw);
        if (!lock) return bus->send({{"type", "create_session"}, {"username", users[who].login}});
        QtConcurrent::run(verify, users[who].login.toLocal8Bit(), pw).then(this, [this](bool yes) { yes ? QCoreApplication::exit(0) : fail(tr("The user name or password is incorrect.")); });
    }

    void fail(const QString &text) {
        note = text, missed = true;
        if (bus) bus->send({{"type", "cancel_session"}}), quiet = true;
        set(Wrong);
    }

    void reply(const QJsonObject &o) {
        const auto t = o["type"].toString();
        if (std::exchange(quiet, false)) return;
        if (t == u"auth_message") return bus->send(Greetd::answer(o, word));
        if (t == u"error") return fail(o["error_type"] == QLatin1String("auth_error") ? tr("The user name or password is incorrect.") : o["description"].toString());
        if (std::exchange(started, true)) {
            QSettings(QStringLiteral("/var/lib/heptane/logon.conf"), QSettings::IniFormat).setValue(QStringLiteral("last"), users[who].login);
            return QCoreApplication::exit(0);
        }
        bus->send(Greetd::session());
    }

    static void act(const char *method) {
        auto m = QDBusMessage::createMethodCall("org.freedesktop.login1", "/org/freedesktop/login1", "org.freedesktop.login1.Manager", QLatin1String(method));
        m << true;
        QDBusConnection::systemBus().send(m);
    }

    void tileFrame(QPainter &p, const QRect &r, const QPixmap &face, qreal glow) {
        const int pad = r.width() / 9;
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        look::panel(&p, r, 7, look::halves(r, qRgba(255, 255, 255, 120 + 60 * glow), qRgba(255, 255, 255, 60 + 60 * glow), qRgba(255, 255, 255, 24 + 60 * glow), qRgba(255, 255, 255, 70 + 60 * glow)), 0xb0082436, 0xb0ffffff);
        const QRect in = r.adjusted(pad, pad, -pad, -pad);
        p.drawPixmap(in, face);
        p.setPen(QColor(0, 0, 0, 130)), p.drawRect(in.adjusted(0, 0, -1, -1));
        p.restore();
    }

    void text(QPainter &p, const QRect &r, const QString &t, qreal size) {
        p.setFont(look::font(size));
        p.setPen(QColor(0, 0, 0, 120)), p.drawText(r.translated(1, 1), Qt::AlignHCenter | Qt::AlignTop, t);
        p.setPen(Qt::white), p.drawText(r, Qt::AlignHCenter | Qt::AlignTop, t);
    }

    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        const bool now = lock ? look::wantsDark() : !users.isEmpty() && users[who].dark;
        if (back.deviceIndependentSize().toSize() != size() || now != std::exchange(dark, now)) back = look::picture(now ? QStringLiteral("/usr/share/heptane/logon-night.jpg") : QStringLiteral("/usr/share/heptane/logon.jpg"), size(), devicePixelRatio());
        p.drawPixmap(0, 0, back);
        if (!main) return;
        static const QPixmap brand(QStringLiteral("/usr/share/heptane/brand.png"));
        p.drawPixmap((width() - brand.width()) / 2, height() - 86, brand);
        p.setRenderHint(QPainter::Antialiasing);
        const auto c = centre();
        if (state == Choose) {
            for (int i = 0; i < users.size(); ++i) {
                const QRect r = tile(i);
                tileFrame(p, r, users[i].picture, look::Fade::value(this, 10 + i, hot == 10 + i, this));
                text(p, r.adjusted(-45, 108, 45, 40), users[i].name, 11);
            }
        } else if (!users.isEmpty()) {
            const auto &u = users[who];
            tileFrame(p, {c.x() - 73, c.y() - 126, 146, 146}, u.picture, 0);
            text(p, {c.x() - 300, c.y() + 28, 600, 40}, u.name, 18);
            if (state == Enter && lock) text(p, {c.x() - 300, c.y() + 66, 600, 24}, tr("Locked"), 11);
            if (state == Enter && missed && !u.hint.isEmpty()) text(p, {c.x() - 300, c.y() + (caps ? 164 : 134), 600, 24}, tr("Password hint: ") + u.hint, 9);
            if (state == Wrong) text(p, {c.x() - 300, c.y() + 90, 600, 24}, note, 10);
            if (state == Busy) {
                p.setFont(look::font(12));
                const QString t = tr("Welcome");
                const int w = p.fontMetrics().horizontalAdvance(t) + 32;
                look::ring(&p, QRectF(c.x() - w / 2, c.y() + 100, 22, 22), step);
                text(p, {c.x() - w / 2 + 30, c.y() + 100, w - 28, 30}, t, 12);
            }
            if (state == Enter) {
                const QRect a = users[who].open ? QRect(c.x() - 15, c.y() + 96, 30, 30) : arrow();
                go_ = a;
                const qreal f = look::Fade::value(this, 1, hot == 1, this);
                QRadialGradient g(a.center() + QPointF(0, a.height() * .4), a.height() * .8);
                g.setColorAt(0, QColor(120 + 60 * f, 220, 255)), g.setColorAt(1, QColor(20 + 30 * f, 90 + 50 * f, 160 + 40 * f));
                p.setPen(QPen(QColor(255, 255, 255, 220), 1.6)), p.setBrush(g);
                p.drawEllipse(QRectF(a).adjusted(1.5, 1.5, -1.5, -1.5));
                p.setPen(QPen(Qt::white, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                const QPointF m = QRectF(a).center();
                p.drawLine(m - QPointF(6, 0), m + QPointF(6, 0));
                p.drawPolyline(QPolygonF{m + QPointF(1.5, -5), m + QPointF(6.5, 0), m + QPointF(1.5, 5)});
                if (caps) {
                    const QRect b(c.x() - 90, c.y() + 132, 180, 24);
                    look::panel(&p, b, 3, look::vertical(b, {{0, 0xffffffff}, {1, 0xffe4e5f0}}), 0xff636363);
                    p.setPen(Qt::black), p.setFont(look::font()), p.drawText(b, Qt::AlignCenter, tr("Caps Lock is on"));
                }
            }
        }
        auto glyph = [&](const QRect &r, int id, QRgb a, QRgb b) {
            const qreal f = look::Fade::value(this, id, hot == id, this);
            look::panel(&p, r, 4, look::halves(r, qRgba(255, 255, 255, 110 + 50 * f), qRgba(255, 255, 255, 50 + 40 * f), a, b), 0xc0082838, 0x80ffffff);
            return r.center() + QPointF(.5, .5);
        };
        p.setPen(Qt::NoPen);
        auto m = glyph(ease(), 2, 0x30205080, 0x60408ac0);
        p.setPen(QPen(Qt::white, 1.8)), p.setBrush(Qt::NoBrush), p.drawEllipse(m, 8, 8);
        p.drawLine(m + QPointF(-4.5, -1.5), m + QPointF(4.5, -1.5)), p.drawLine(m + QPointF(0, -1.5), m + QPointF(0, 1.5)), p.drawLine(m + QPointF(0, 1.5), m + QPointF(-3, 5.5)), p.drawLine(m + QPointF(0, 1.5), m + QPointF(3, 5.5));
        p.setPen(Qt::NoPen), p.setBrush(Qt::white), p.drawEllipse(m + QPointF(0, -4.5), 1.4, 1.4);
        m = glyph(power(), 3, 0xc0a01808, 0xe0e05030);
        p.setPen(QPen(Qt::white, 2, Qt::SolidLine, Qt::RoundCap)), p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(m.x() - 6, m.y() - 5, 12, 12), 120 * 16, 300 * 16), p.drawLine(m + QPointF(0, -7), m);
        m = glyph(more(), 4, 0xc0a01808, 0xe0e05030);
        look::arrow(&p, m, 7, Qt::RightArrow, Qt::white);
    }

    int at(QPoint q) const {
        if (state == Choose) for (int i = 0; i < users.size(); ++i) if (tile(i).adjusted(-20, 0, 20, 40).contains(q)) return 10 + i;
        return state == Enter && go_.contains(q) ? 1 : ease().contains(q) ? 2 : power().contains(q) ? 3 : more().contains(q) ? 4 : 0;
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (!main) return;
        if (const int h = at(e->position().toPoint()); h != hot) hot = h, update();
        setCursor(hot ? Qt::PointingHandCursor : Qt::ArrowCursor);
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (!main) return;
        const int h = at(e->position().toPoint());
        if (h >= 10) return who = h - 10, missed = false, set(Enter);
        if (h == 1) return go();
        if (h == 3) return act("PowerOff");
        QMenu m(this);
        if (h == 2) {
            auto *a = m.addAction(tr("Magnifier"));
            connect(a, &QAction::triggered, this, [] {
                auto c = QDBusMessage::createMethodCall("org.kde.kglobalaccel", "/component/kwin", "org.kde.kglobalaccel.Component", "invokeShortcut");
                QDBusConnection::sessionBus().send(c << "view_zoom_in");
            });
        } else if (h == 4) {
            m.addAction(tr("Restart"), [] { act("Reboot"); });
            m.addAction(tr("Sleep"), [] { act("Suspend"); });
            m.addAction(tr("Shut down"), [] { act("PowerOff"); });
        } else return;
        m.exec(mapToGlobal((h == 2 ? ease() : power()).topLeft()) - QPoint(0, m.sizeHint().height()));
    }
    void keyPressEvent(QKeyEvent *e) override {
        if (users.isEmpty()) return;
        const bool yes = e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter;
        if (state == Wrong && (yes || e->key() == Qt::Key_Escape)) return set(Enter);
        if (e->key() == Qt::Key_Escape && users.size() > 1) return set(Choose);
        if (state == Choose) {
            if (e->key() == Qt::Key_Left || e->key() == Qt::Key_Right) who = (who + (e->key() == Qt::Key_Left ? users.size() - 1 : 1)) % users.size(), hot = 10 + who, update();
            if (yes) missed = false, set(Enter);
        } else if (state == Enter && users[who].open && (yes || e->key() == Qt::Key_Space)) go();
    }
    bool eventFilter(QObject *o, QEvent *e) override {
        if (e->type() == QEvent::KeyPress || e->type() == QEvent::KeyRelease) {
            auto *k = static_cast<QKeyEvent *>(e);
            const bool on = k->text().size() == 1 && k->text()[0].isLetter() ? k->text()[0].isUpper() != bool(k->modifiers() & Qt::ShiftModifier) : caps != (k->key() == Qt::Key_CapsLock && e->type() == QEvent::KeyPress);
            if (on != caps) caps = on, update();
            if (e->type() == QEvent::KeyPress && k->key() == Qt::Key_Escape && users.size() > 1) return set(Choose), true;
        }
        return QWidget::eventFilter(o, e);
    }
    void resizeEvent(QResizeEvent *) override { if (main && secret) set(state); }

    bool main, quiet = false, started = false, caps = false, missed = false;
    State state = Enter;
    QList<User> users;
    int who = 0, hot = 0, step = 0;
    QPixmap back;
    bool dark = false;
    QLineEdit *secret = nullptr;
    QPushButton *ok = nullptr, *other = nullptr;
    QRect go_;
    QString note, word;
    QTimer spin;
    Greetd *bus = nullptr;
};

int main(int argc, char **argv) {
    qputenv("QT_WAYLAND_DISABLE_WINDOWDECORATION", "1");
    qputenv("QT_QPA_PLATFORMTHEME", "heptane");
    qputenv("QT_QPA_PLATFORM", "wayland");
    QApplication app(argc, argv);
    app.setFont(look::font());
    app.setQuitOnLastWindowClosed(false);
    QHash<QScreen *, Screen *> all;
    auto rebuild = [&] {
        qDeleteAll(all), all.clear();
        for (auto *s : app.screens()) (all[s] = new Screen(s, s == app.primaryScreen()))->show();
    };
    rebuild();
    for (auto sig : {&QGuiApplication::screenAdded, &QGuiApplication::screenRemoved}) QObject::connect(&app, sig, &app, [&] { QTimer::singleShot(0, &app, rebuild); });
    return app.exec();
}
