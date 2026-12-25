#include "control.h"
#include <KScreen/Config>
#include <KScreen/GetConfigOperation>
#include <KScreen/Mode>
#include <KScreen/Output>
#include <KScreen/SetConfigOperation>

static QString tr(const char *s) { return QCoreApplication::translate("Mobile", s); }

static void arrangeScreens(int mode) {
    auto *op = new KScreen::GetConfigOperation;
    QObject::connect(op, &KScreen::ConfigOperation::finished, qApp, [op, mode] {
        if (op->hasError()) return;
        const auto conf = op->config();
        QList<KScreen::OutputPtr> l;
        for (const auto &o : conf->outputs()) if (o->isConnected()) l << o;
        if (l.size() < 2) return;
        std::ranges::stable_sort(l, [](const auto &a, const auto &b) { return a->type() == KScreen::Output::Panel && b->type() != KScreen::Output::Panel; });
        int x = 0;
        for (int i = 0; i < l.size(); ++i) {
            const auto &o = l[i];
            o->setEnabled(mode == 1 || mode == 2 || (mode == 0) == (i == 0));
            if (!o->isEnabled()) continue;
            if (!o->currentMode()) o->setCurrentModeId(o->preferredModeId());
            o->setReplicationSource(mode == 1 && i ? l[0]->id() : 0);
            o->setPos({mode == 1 ? 0 : x, 0});
            if (o->currentMode()) x += qRound(o->currentMode()->size().width() / o->scale());
        }
        for (int i = 0, n = 2; i < l.size(); ++i) l[i]->setPriority(i == (mode == 3 ? 1 : 0) ? 1 : n++);
        new KScreen::SetConfigOperation(conf);
    });
}

class Projector : public QWidget {
public:
    Projector() {
        setFixedSize(4 * Cell + 2 * Pad, 156);
        setWindowTitle(QStringLiteral("Projector"));
        setMouseTracking(true);
        dock(this, Layer::LayerOverlay, {}, 0, Layer::KeyboardInteractivityExclusive);
    }
    void next() {
        if (!isVisible()) {
            now = QGuiApplication::screens().size() > 1 ? 2 : 0, moved = false;
            show(), frost(this, rect());
        } else now = (now + 1) % 4, moved = true;
        update();
    }

private:
    static constexpr int Cell = 148, Pad = 16;
    int now = 0;
    bool moved = false;

    QRect cell(int i) const { return {Pad + i * Cell, Pad, Cell, height() - 2 * Pad}; }
    static void monitor(QPainter *p, QPointF at, qreal w, bool lit, QRectF part) {
        const QRectF r(at, QSizeF(w, w * .64)), in = r.adjusted(3, 3, -3, -3);
        p->setPen(QPen(QColor(8, 10, 12), 1)), p->setBrush(look::vertical(r, {{0, 0xff767e87}, {.5, 0xff2b3036}, {1, 0xff15181b}}));
        p->drawRoundedRect(r, 3, 3);
        const QPointF c(r.center().x(), r.bottom());
        QPainterPath s;
        s.moveTo(c + QPointF(-5, 0)), s.lineTo(c + QPointF(5, 0)), s.lineTo(c + QPointF(7, 7)), s.lineTo(c + QPointF(14, 9.5)), s.lineTo(c + QPointF(-14, 9.5)), s.lineTo(c + QPointF(-7, 7)), s.closeSubpath();
        p->fillPath(s, look::vertical(s.boundingRect(), {{0, 0xff565e67}, {1, 0xffb4bcc4}}));
        if (!lit) p->fillRect(in, look::vertical(in, {{0, 0xff20252a}, {1, 0xff0b0d0f}}));
        else {
            const QPixmap wall(QPixmap::fromImage(QImage(look::night(QStringLiteral("/usr/share/heptane/wallpaper/default.jpg"))).scaled(480, 300, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)));
            p->drawPixmap(in, wall, QRectF(part.x() * wall.width(), part.y() * wall.height(), part.width() * wall.width(), part.height() * wall.height()));
        }
        QPainterPath g(in.topLeft());
        g.lineTo(in.topRight()), g.lineTo(in.left() + in.width() * .35, in.bottom()), g.lineTo(in.bottomLeft()), g.closeSubpath();
        p->fillPath(g, QColor(255, 255, 255, lit ? 34 : 22));
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        frame(&p, rect());
        const QRect b = rect().adjusted(8, 8, -8, -8);
        look::panel(&p, b, 3, look::vertical(b, {{0, 0xe0303a44}, {.5, 0xe0161b20}, {.51, 0xe00c0f12}, {1, 0xe0222a32}}), 0xa0000000, 0x40ffffff);
        const char *names[] = {"Computer only", "Duplicate", "Extend", "Projector only"};
        for (int i = 0; i < 4; ++i) {
            const QRect c = cell(i).adjusted(3, 0, -3, 0);
            if (i == now) look::panel(&p, c, 4, look::vertical(c, {{0, 0x90a9dcff}, {.5, 0x504f9fdc}, {.51, 0x40307fc0}, {1, 0x9080d0ff}}), 0xc0b8e6ff, 0x60ffffff);
            const QPointF at(c.center().x() - 57.5, c.top() + 22);
            const QRectF whole(0, 0, 1, 1);
            monitor(&p, at, 56, i != 3, i == 2 ? QRectF(0, .1, .5, .8) : whole);
            monitor(&p, at + QPointF(60, 0), 56, i != 0, i == 2 ? QRectF(.5, .1, .5, .8) : whole);
            p.setFont(look::font()), p.setPen(Qt::white);
            p.drawText(QRect(c.left(), c.bottom() - 34, c.width(), 24), Qt::AlignCenter, tr(names[i]));
        }
    }
    int at(QPoint q) const {
        for (int i = 0; i < 4; ++i) if (cell(i).contains(q)) return i;
        return -1;
    }
    void pick() { hide(), arrangeScreens(now); }
    void mouseMoveEvent(QMouseEvent *e) override { if (const int i = at(e->pos()); i >= 0 && i != now) now = i, update(); }
    void mouseReleaseEvent(QMouseEvent *e) override { at(e->pos()) >= 0 ? pick() : hide(); }
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key() == Qt::Key_Escape) hide();
        else if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) pick();
        else if (e->key() == Qt::Key_Left || e->key() == Qt::Key_Right) now = (now + (e->key() == Qt::Key_Right ? 1 : 3)) % 4, moved = false, update();
    }
    void keyReleaseEvent(QKeyEvent *e) override { if (moved && (e->key() == Qt::Key_Meta || e->key() == Qt::Key_Super_L || e->key() == Qt::Key_Super_R)) pick(); }
};

void projector() {
    static auto *p = new Projector;
    p->next();
}

int brightness(int set) {
    if (set >= 0) return QProcess::startDetached(QStringLiteral("brightnessctl"), {QStringLiteral("set"), QStringLiteral("%1%").arg(std::max(1, set))}), set;
    for (const auto &d : QDir(QStringLiteral("/sys/class/backlight")).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        auto read = [&](const char *n) {
            QFile f(QStringLiteral("/sys/class/backlight/%1/%2").arg(d, QLatin1String(n)));
            return f.open(QIODevice::ReadOnly) ? f.readAll().trimmed().toDouble() : 0;
        };
        if (const double top = read("max_brightness")) return qRound(read("brightness") * 100 / top);
    }
    return -1;
}

class Tile : public QWidget {
public:
    QVBoxLayout *l;
    Tile(const QString &name, const QString &icon) : l(new QVBoxLayout(this)), name(name), picture(icon) {
        setFixedSize(152, 148);
        l->setContentsMargins(10, 60, 10, 32), l->setSpacing(4);
    }

private:
    QString name, picture;
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        look::panel(&p, rect(), 3, look::vertical(rect(), {{0, 0xffffffff}, {.6, 0xfff4f8fc}, {1, 0xffe3ecf5}}), 0xffb4c6d8, 0xffffffff);
        const QRect i(12, 12, 40, 40);
        p.drawPixmap(i, look::pixmap(look::icon(picture), 40, this));
        p.fillRect(1, height() - 26, width() - 2, 1, look::tone(0xd2dfec));
        p.setFont(look::font()), p.setPen(look::tone(0x003399));
        p.drawText(QRect(0, height() - 25, width(), 24), Qt::AlignCenter, name);
    }
};

QDialog *mobility() {
    auto *d = new QDialog;
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setWindowTitle(tr("Mobility Center"));
    d->setAutoFillBackground(true);
    auto *g = new QGridLayout(d);
    g->setContentsMargins(12, 12, 12, 12), g->setSpacing(8);
    int n = 0;
    auto add = [&](Tile *t) { g->addWidget(t, n / 4, n % 4), ++n; };
    if (const int now = brightness(-1); now >= 0) {
        auto *t = new Tile(tr("Brightness"), QStringLiteral("video-display"));
        auto *s = new QSlider(Qt::Horizontal);
        s->setRange(5, 100), s->setValue(now);
        QObject::connect(s, &QSlider::valueChanged, d, [](int v) { brightness(v); });
        t->l->addWidget(new QLabel(tr("Display brightness"))), t->l->addWidget(s), add(t);
    }
    auto *v = new Tile(tr("Volume"), QStringLiteral("audio-volume-high"));
    auto *level = new QSlider(Qt::Horizontal);
    auto *mute = new QCheckBox(tr("Mute"));
    level->setRange(0, 100);
    auto *a = Audio::self();
    auto sync = [=] { const QSignalBlocker b(level), c(mute); level->setValue(a->volume), mute->setChecked(a->muted); };
    sync();
    QObject::connect(a, &Audio::changed, d, sync);
    QObject::connect(level, &QSlider::valueChanged, d, [=](int x) { a->set(x); });
    QObject::connect(mute, &QCheckBox::toggled, d, [=](bool on) { a->mute(on); });
    v->l->addWidget(level), v->l->addWidget(mute), add(v);
    auto *power = Power::self();
    if (power->present) {
        auto *t = new Tile(tr("Battery Status"), QStringLiteral("preferences-system-power-management"));
        auto *text = new QLabel;
        auto *plan = new QComboBox;
        for (auto [id, name] : {std::pair{"balanced", "Balanced"}, {"power-saver", "Power saver"}, {"performance", "High performance"}}) plan->addItem(tr(name), QLatin1String(id));
        plan->setCurrentIndex(std::max(0, plan->findData(power->profile())));
        auto show = [=] { text->setText(power->charging || power->full ? tr("%1% (plugged in)").arg(power->percent) : tr("%1% remaining").arg(power->percent)); };
        show();
        QObject::connect(power, &Power::changed, d, show);
        QObject::connect(plan, &QComboBox::activated, d, [=] { power->setProfile(plan->currentData().toString()); });
        t->l->addWidget(text), t->l->addWidget(plan), add(t);
    }
    auto *net = Network::self();
    auto *w = new Tile(tr("Wireless Network"), QStringLiteral("network-wireless"));
    auto *state = new QLabel;
    auto *flip = new QPushButton;
    auto radio = [=] {
        QDBusInterface nm(QStringLiteral("org.freedesktop.NetworkManager"), QStringLiteral("/org/freedesktop/NetworkManager"), QStringLiteral("org.freedesktop.NetworkManager"), QDBusConnection::systemBus());
        const bool has = nm.property("WirelessHardwareEnabled").toBool(), on = nm.property("WirelessEnabled").toBool();
        state->setText(net->kind == Network::Wireless ? tr("Connected") : on ? tr("Not connected") : tr("Off"));
        flip->setText(on ? tr("Turn wireless off") : tr("Turn wireless on")), flip->setEnabled(has);
    };
    radio();
    QObject::connect(net, &Network::changed, d, radio);
    QObject::connect(flip, &QPushButton::clicked, d, [=] {
        QDBusInterface nm(QStringLiteral("org.freedesktop.NetworkManager"), QStringLiteral("/org/freedesktop/NetworkManager"), QStringLiteral("org.freedesktop.NetworkManager"), QDBusConnection::systemBus());
        nm.setProperty("WirelessEnabled", !nm.property("WirelessEnabled").toBool());
        QTimer::singleShot(400, d, radio);
    });
    w->l->addWidget(state), w->l->addWidget(flip), add(w);
    auto *x = new Tile(tr("External Display"), QStringLiteral("video-display"));
    const int extra = int(QGuiApplication::screens().size()) - 1;
    auto *join = new QPushButton(tr("Connect display"));
    QObject::connect(join, &QPushButton::clicked, d, [] { projector(); });
    x->l->addWidget(new QLabel(extra > 0 ? tr("%n display(s) connected").replace(QLatin1String("%n"), QString::number(extra)) : tr("No display connected"))), x->l->addWidget(join), add(x);
    auto *s = new Tile(tr("Presentation Settings"), QStringLiteral("x-office-presentation"));
    auto *talk = new QLabel;
    auto *turn = new QPushButton;
    auto speak = [=] {
        const bool on = settings("Power").readEntry("Presenting", false);
        talk->setText(on ? tr("Presenting") : tr("Not presenting")), turn->setText(on ? tr("Turn off") : tr("Turn on"));
    };
    speak();
    QObject::connect(turn, &QPushButton::clicked, d, [=] {
        auto c = settings("Power");
        c.writeEntry("Presenting", !c.readEntry("Presenting", false)), c.sync();
        speak(), idleRules();
    });
    s->l->addWidget(talk), s->l->addWidget(turn), add(s);
    g->setSizeConstraint(QLayout::SetFixedSize);
    return d;
}
