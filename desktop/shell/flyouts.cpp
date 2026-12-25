#include "shell.h"

#define Link look::tone(0x0066cc)
#define Faint look::tone(0x6d6d6d)
#define Heading look::tone(0x003399)

Flyout::Flyout(QSize content, const QString &l, std::function<void()> go) : link(l) {
    setFixedSize(content.width() + 2 * Edge, content.height() + 2 * Edge + (l.isEmpty() ? 0 : Foot));
    setWindowTitle(QStringLiteral("Flyout"));
    dock(this, Layer::LayerTop, {Layer::AnchorBottom | Layer::AnchorLeft}, 0, Layer::KeyboardInteractivityOnDemand);
    if (!l.isEmpty()) {
        auto *b = new QLabel(this);
        look::rich(b, QStringLiteral("<a href='#' style='color:#0066cc;text-decoration:none'>%1</a>").arg(l));
        b->setAlignment(Qt::AlignCenter);
        b->setFont(look::font());
        b->setGeometry(foot());
        b->setObjectName(QStringLiteral("link"));
        connect(b, &QLabel::linkActivated, this, [this, go] { hide(); if (go) go(); });
    }
}

void Flyout::toggle() {
    if (isVisible() || (closed.isValid() && closed.elapsed() < 180)) return hide();
    refresh();
    if (auto *l = findChild<QLabel *>(QStringLiteral("link"))) l->setGeometry(foot());
    Layer::get(windowHandle())->setMargins({Bar::self()->anchorX(this), 0, 0, 8});
    show();
    frost(this, QRegion(rect()));
    activateWindow();
}

bool Flyout::event(QEvent *e) {
    if (e->type() == QEvent::WindowDeactivate && !QApplication::activePopupWidget()) hide(), closed.restart();
    return QWidget::event(e);
}

void Flyout::keyPressEvent(QKeyEvent *e) {
    if (e->key() == Qt::Key_Escape) hide();
}

void Flyout::paintEvent(QPaintEvent *) {
    QPainter p(this);
    frame(&p, rect());
    const QRect b = body();
    p.fillRect(b.adjusted(-1, -1, 1, 1), QColor(30, 36, 46, 130));
    p.fillRect(b, look::tone(0xffffff));
    if (!link.isEmpty()) {
        p.fillRect(foot(), look::tone(0xf1f5fb));
        p.fillRect(foot().left(), foot().top(), foot().width(), 1, look::tone(0xccd9ea));
        p.fillRect(foot().left(), foot().top() + 1, foot().width(), 1, look::tone(0xd9e3f1));
    }
    p.setFont(look::font());
    draw(&p);
}

class ClockFlyout : public Flyout {
public:
    ClockFlyout() : Flyout({334, 206}, tr("Change date and time settings..."), [] { control(QStringLiteral("date")); }) {
        setMouseTracking(true);
        beat.setInterval(1000);
        connect(&beat, &QTimer::timeout, this, qOverload<>(&QWidget::update));
    }
    void refresh() override { month = QDate::currentDate(); }

protected:
    static QString tr(const char *s) { return Bar::tr(s); }
    void showEvent(QShowEvent *) override { beat.start(); }
    void hideEvent(QHideEvent *) override { beat.stop(); }

    void draw(QPainter *p) override {
        const auto now = QDateTime::currentDateTime();
        const QLocale loc;
        const QRect b = body();
        p->setPen(Link);
        p->drawText(QRect(b.left(), b.top() + 12, b.width(), 20), Qt::AlignCenter, loc.toString(now.date(), QLocale::LongFormat));
        look::month(p, b.topLeft() + QPoint(20, 46), month, now.date(), mapFromGlobal(QCursor::pos()));
        look::clock(p, {b.left() + 262.0, b.top() + 104.0}, 60, now.time());
        p->setPen(look::tone(0));
        p->drawText(QRect(b.left() + 190, b.top() + 176, 144, 18), Qt::AlignCenter, loc.toString(now.time(), loc.timeFormat(QLocale::LongFormat).remove(u't').trimmed()));
    }

    void mouseMoveEvent(QMouseEvent *) override { update(); }
    void mousePressEvent(QMouseEvent *e) override {
        const QPoint q = e->position().toPoint() - body().topLeft();
        if (q.y() > 44 && q.y() < 68 && q.x() < 184) {
            if (q.x() < 44) month = month.addMonths(-1);
            else if (q.x() > 158) month = month.addMonths(1);
            update();
        }
    }
    void wheelEvent(QWheelEvent *e) override {
        month = month.addMonths(e->angleDelta().y() > 0 ? -1 : 1);
        update();
    }

private:
    QDate month;
    QTimer beat;
};

class LevelSlider : public QSlider {
public:
    explicit LevelSlider(QWidget *parent) : QSlider(Qt::Vertical, parent) {
        setRange(0, 100);
        setPageStep(5);
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal cx = width() / 2.0, top = 6, h = height() - 12, y = top + h * (100 - value()) / 100;
        auto wedge = [&](qreal from) {
            auto half = [&](qreal at) { return 8 - 5 * (at - top) / h; };
            return QPolygonF{{cx - half(from), from}, {cx + half(from), from}, {cx + 3, top + h}, {cx - 3, top + h}};
        };
        p.setPen(look::tone(0xc4c9ce));
        p.setBrush(look::tone(0xf1f3f5));
        p.drawPolygon(wedge(top));
        QLinearGradient g(cx - 8, 0, cx + 8, 0);
        const bool on = isEnabled();
        g.setColorAt(0, look::tone(on ? 0x8fd24a : 0xd5d5d5)), g.setColorAt(1, look::tone(on ? 0x4f9e1c : 0xbcbcbc));
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawPolygon(wedge(y));
        const QRectF t(cx - 10.5, y - 5.5, 21, 11);
        const bool hot = underMouse();
        p.setPen(look::tone(!on ? 0xffadb2b5 : hot ? 0xff3c7fb1 : 0xff707070));
        p.setBrush(hot ? look::halves(t, 0xffeaf6fd, 0xffd9f0fc, 0xffbee6fd, 0xffa7d9f5) : look::halves(t, 0xfff2f2f2, 0xffebebeb, 0xffdddddd, 0xffcfcfcf));
        p.drawRoundedRect(t, 2, 2);
    }
    void mousePressEvent(QMouseEvent *e) override { setSliderDown(true), jump(e); }
    void mouseReleaseEvent(QMouseEvent *) override { setSliderDown(false); }
    void mouseMoveEvent(QMouseEvent *e) override { if (e->buttons()) jump(e); }
    void enterEvent(QEnterEvent *) override { update(); }
    void leaveEvent(QEvent *) override { update(); }

private:
    void jump(QMouseEvent *e) { setValue(std::clamp(100 - int((e->position().y() - 6) * 100 / (height() - 12)), 0, 100)); }
};

class MuteButton : public QToolButton {
public:
    explicit MuteButton(QWidget *parent) : QToolButton(parent) { setAutoRaise(true), setFixedSize(26, 24); }
    int volume = 0;
    bool muted = false;

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        if (underMouse()) look::item(&p, rect(), false, true);
        glyph::speaker(&p, QRect((width() - 16) / 2, (height() - 16) / 2, 16, 16), volume, muted, look::tone(0x2f6fb3));
    }
};

class VolumeFlyout : public Flyout {
public:
    VolumeFlyout() : Flyout({62, 212}, Bar::tr("Mixer"), [] { volumeMixer(); }) {
        slider = new LevelSlider(this);
        slider->setGeometry(body().left() + 15, body().top() + 56, 32, 118);
        mute = new MuteButton(this);
        mute->move(body().left() + 18, body().top() + 180);
        connect(slider, &QSlider::valueChanged, this, [this](int v) { if (!loading) Audio::self()->set(v); });
        connect(slider, &QSlider::sliderReleased, this, [] { sound(QStringLiteral("bell")); });
        connect(mute, &QToolButton::clicked, this, [] { Audio::self()->mute(!Audio::self()->muted); });
        connect(Audio::self(), &Audio::changed, this, &VolumeFlyout::refresh);
        refresh();
    }
    void refresh() override {
        auto *a = Audio::self();
        loading = true;
        if (!slider->isSliderDown()) slider->setValue(a->volume);
        slider->setEnabled(a->ready);
        loading = false;
        mute->volume = a->volume, mute->muted = a->muted;
        mute->update();
    }

protected:
    void draw(QPainter *p) override { p->drawPixmap(body().left() + 15, body().top() + 14, look::pixmap(look::icon(QStringLiteral("audio-volume-high")), 32, this)); }
    void wheelEvent(QWheelEvent *e) override { Audio::self()->set(Audio::self()->volume + (e->angleDelta().y() > 0 ? 2 : -2)); }

private:
    LevelSlider *slider;
    MuteButton *mute;
    bool loading = false;
};

void volumeMixer() {
    static QPointer<QWidget> open;
    if (open) return open->activateWindow();
    auto *w = new QWidget;
    open = w;
    w->setAttribute(Qt::WA_DeleteOnClose);
    w->setWindowTitle(Bar::tr("Volume Mixer - %1").arg(Audio::self()->device.isEmpty() ? Bar::tr("Speakers") : Audio::self()->device));
    w->setWindowIcon(look::icon(QStringLiteral("audio-volume-high")));
    auto *row = new QHBoxLayout(w);
    auto fill = [w, row] {
        while (auto *i = row->takeAt(0)) {
            if (i->widget()) i->widget()->deleteLater();
            delete i;
        }
        auto column = [&](const QIcon &icon, const QString &name, int v, bool m, auto set, auto mute) {
            auto *c = new QWidget;
            c->setFixedWidth(96);
            auto *l = new QVBoxLayout(c);
            auto *pic = new QLabel, *text = new QLabel(QFontMetrics(look::font()).elidedText(name, Qt::ElideRight, 88));
            pic->setPixmap(look::pixmap(icon, 32, w));
            pic->setAlignment(Qt::AlignCenter);
            text->setAlignment(Qt::AlignCenter);
            text->setToolTip(name);
            auto *s = new LevelSlider(c);
            s->setFixedSize(40, 130);
            s->setValue(v);
            auto *b = new MuteButton(c);
            b->volume = v, b->muted = m;
            QObject::connect(s, &QSlider::valueChanged, c, set);
            QObject::connect(b, &QToolButton::clicked, c, [mute, m] { mute(!m); });
            for (QWidget *x : std::initializer_list<QWidget *>{pic, text, s, b}) l->addWidget(x, 0, Qt::AlignHCenter);
            row->addWidget(c);
        };
        auto *a = Audio::self();
        column(look::icon(QStringLiteral("audio-card")), a->device.isEmpty() ? Bar::tr("Speakers") : a->device, a->volume, a->muted, [](int v) { Audio::self()->set(v); }, [](bool on) { Audio::self()->mute(on); });
        for (const auto &s : a->streams)
            column(s.icon, s.name, s.volume, s.muted, [i = s.index](int v) { Audio::self()->setStream(i, v); }, [i = s.index](bool on) { Audio::self()->muteStream(i, on); });
        row->addStretch();
        w->setMinimumWidth(220);
    };
    QObject::connect(Audio::self(), &Audio::changed, w, [=] { if (!QApplication::mouseButtons()) fill(); });
    fill();
    w->show();
}

class NetworkFlyout : public Flyout {
public:
    NetworkFlyout() : Flyout({276, 300}, Bar::tr("Open Network and Sharing Center"), [] { control(QStringLiteral("network")); }) {
        setMouseTracking(true);
        connect(Network::self(), &Network::changed, this, [this] { if (isVisible()) refresh(); });
        connect(Network::self(), &Network::failed, this, [](const QString &s, bool key) {
            if (key) return ask(s, true);
            auto *b = new QMessageBox(QMessageBox::Critical, Bar::tr("Connect to a Network"), Bar::tr("Heptane was unable to connect to %1.").arg(s), QMessageBox::Close);
            b->setAttribute(Qt::WA_DeleteOnClose);
            b->show();
        });
    }
    void refresh() override {
        const int rows = std::min<int>(9, Network::self()->spots.size());
        setFixedSize(276 + 2 * Edge, 2 * Edge + Foot + 78 + (rows ? 26 + rows * 28 : 10));
        if (auto *l = findChild<QLabel *>(QStringLiteral("link"))) l->setGeometry(foot());
        Network::self()->scan();
        update();
    }

protected:
    QRect row(int i) const { return {body().left() + 4, body().top() + 100 + i * 28, body().width() - 8, 27}; }
    int at(QPoint p) const {
        for (int i = 0; i < std::min<int>(9, Network::self()->spots.size()); ++i) if (row(i).contains(p)) return i;
        return -1;
    }
    void draw(QPainter *p) override {
        const auto *n = Network::self();
        const QRect b = body();
        p->setPen(look::tone(0));
        const bool on = n->kind != Network::Offline;
        p->drawText(b.left() + 12, b.top() + 22, on ? Bar::tr("Currently connected to:") : Bar::tr("Not connected"));
        p->drawPixmap(b.left() + 14, b.top() + 32, look::pixmap(look::icon(on ? QStringLiteral("network-wired") : QStringLiteral("network-disconnect")), 32, this));
        if (on) {
            p->setFont(look::font(9, QFont::Bold));
            p->drawText(b.left() + 56, b.top() + 45, p->fontMetrics().elidedText(n->name, Qt::ElideRight, b.width() - 70));
            p->setFont(look::font());
            p->drawText(b.left() + 56, b.top() + 61, n->kind == Network::Limited ? Bar::tr("No Internet access") : Bar::tr("Internet access"));
        } else p->drawText(b.left() + 56, b.top() + 53, n->spots.isEmpty() ? Bar::tr("No connections are available") : Bar::tr("Connections are available"));
        if (n->spots.isEmpty()) return;
        p->fillRect(b.left(), b.top() + 76, b.width(), 1, look::tone(0xd6e5f5));
        p->setPen(Heading);
        p->drawText(b.left() + 12, b.top() + 94, Bar::tr("Wireless Network Connection"));
        for (int i = 0; i < std::min<int>(9, n->spots.size()); ++i) {
            const auto &s = n->spots[i];
            const QRect r = row(i);
            look::item(p, r, false, i == hot);
            p->setPen(look::tone(0));
            if (s.active) p->setFont(look::font(9, QFont::Bold));
            p->drawText(r.adjusted(8, 0, -110, 0), Qt::AlignVCenter, p->fontMetrics().elidedText(s.ssid, Qt::ElideRight, r.width() - 118));
            p->setFont(look::font());
            if (s.active) p->drawText(r.adjusted(0, 0, -32, 0), Qt::AlignVCenter | Qt::AlignRight, Bar::tr("Connected"));
            glyph::bars(p, {r.right() - 24, r.center().y() - 7, 16, 16}, s.strength, look::tone(0x3f9a28), look::tone(0xc9d2c5));
            if (!s.secure) p->drawPixmap(r.right() - 16, r.center().y() - 2, look::pixmap(look::icon(QStringLiteral("dialog-warning")), 10, this));
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        hot = at(e->position().toPoint());
        if (hot >= 0) {
            const auto &s = Network::self()->spots[hot];
            setToolTip(Bar::tr("Name: %1\nSignal Strength: %2\nSecurity Type: %3").arg(s.ssid, s.strength > 80 ? Bar::tr("Excellent") : s.strength > 55 ? Bar::tr("Good") : s.strength > 30 ? Bar::tr("Fair") : Bar::tr("Poor"), s.type));
        }
        update();
    }
    void leaveEvent(QEvent *) override { hot = -1, update(); }
    void mouseReleaseEvent(QMouseEvent *e) override {
        const int i = at(e->position().toPoint());
        if (i < 0) return;
        const auto s = Network::self()->spots[i];
        hide();
        if (s.active) return Network::self()->leave();
        if (s.secure && !s.known) return ask(s.ssid, false);
        Network::self()->join(s);
    }

    static void ask(const QString &ssid, bool wrong) {
        const auto &all = Network::self()->spots;
        const auto it = std::ranges::find_if(all, [&](const auto &s) { return s.ssid == ssid; });
        if (it == all.end()) return;
        auto *d = new QDialog;
        d->setAttribute(Qt::WA_DeleteOnClose);
        d->setWindowTitle(Bar::tr("Connect to a Network"));
        d->setWindowIcon(look::icon(QStringLiteral("network-wireless")));
        d->setFixedSize(440, 220);
        auto *l = new QGridLayout(d);
        auto *head = new QLabel(Bar::tr("Type the network security key"));
        head->setFont(look::font(12));
        look::css(head, QStringLiteral("color:#003399"));
        auto *key = new QLineEdit;
        key->setEchoMode(QLineEdit::Password);
        auto *conceal = new QCheckBox(Bar::tr("Hide characters"));
        conceal->setChecked(true);
        QObject::connect(conceal, &QCheckBox::toggled, key, [key](bool on) { key->setEchoMode(on ? QLineEdit::Password : QLineEdit::Normal); });
        auto *b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        b->button(QDialogButtonBox::Ok)->setEnabled(false);
        QObject::connect(key, &QLineEdit::textChanged, b, [b](const QString &t) { b->button(QDialogButtonBox::Ok)->setEnabled(t.size() >= 8); });
        QObject::connect(b, &QDialogButtonBox::accepted, d, [=, s = *it] { Network::self()->join(s, key->text()); d->accept(); });
        QObject::connect(b, &QDialogButtonBox::rejected, d, &QDialog::reject);
        l->addWidget(head, 0, 0, 1, 2);
        l->addWidget(new QLabel(Bar::tr("Security key:")), 1, 0);
        l->addWidget(key, 1, 1);
        l->addWidget(conceal, 2, 1);
        if (wrong) {
            auto *bad = new QLabel(Bar::tr("The network security key isn't correct."));
            look::css(bad, QStringLiteral("color:#c00000"));
            l->addWidget(bad, 3, 1);
        }
        l->setRowStretch(4, 1);
        l->addWidget(b, 5, 0, 1, 2);
        d->show();
    }

private:
    int hot = -1;
};

class BatteryFlyout : public Flyout {
public:
    BatteryFlyout() : Flyout({242, 176}, Bar::tr("More power options"), [] { control(QStringLiteral("power")); }) {
        int y = body().top() + 92;
        for (auto [id, name] : {std::pair{"balanced", "Balanced"}, {"power-saver", "Power saver"}, {"performance", "High performance"}}) {
            auto *b = new QRadioButton(Bar::tr(name), this);
            b->setFont(look::font());
            b->setGeometry(body().left() + 20, y, 200, 22);
            b->setProperty("id", QString::fromLatin1(id));
            connect(b, &QRadioButton::clicked, this, [id] { Power::self()->setProfile(QString::fromLatin1(id)); });
            plans << b;
            y += 25;
        }
    }
    void refresh() override {
        const QString now = Power::self()->profile();
        for (auto *b : std::as_const(plans)) b->setChecked(b->property("id").toString() == now);
    }

protected:
    void draw(QPainter *p) override {
        const QRect b = body();
        p->drawPixmap(b.left() + 16, b.top() + 14, look::pixmap(look::icon(QStringLiteral("battery")), 32, this));
        p->setPen(look::tone(0));
        p->drawText(QRect(b.left() + 56, b.top() + 12, b.width() - 66, 38), Qt::AlignVCenter | Qt::TextWordWrap, Power::self()->text());
        p->fillRect(b.left() + 14, b.top() + 60, b.width() - 28, 1, look::tone(0xd6e5f5));
        p->setPen(Faint);
        p->drawText(b.left() + 20, b.top() + 82, Bar::tr("Select a power plan:"));
    }
    QList<QRadioButton *> plans;
};

class ActionFlyout : public Flyout {
public:
    ActionFlyout() : Flyout({300, 100}, Bar::tr("Open Action Center"), [] { control(QStringLiteral("action")); }) { setMouseTracking(true); }
    void refresh() override {
        const int n = std::min<int>(5, Notes::self()->log.size());
        setFixedSize(300 + 2 * Edge, 2 * Edge + Foot + 52 + std::max(1, n) * 38);
    }

protected:
    QRect row(int i) const { return {body().left() + 4, body().top() + 48 + i * 38, body().width() - 8, 36}; }
    void draw(QPainter *p) override {
        const auto &log = Notes::self()->log;
        const QRect b = body();
        const int urgent = int(std::ranges::count_if(log, &Note::urgent));
        p->setFont(look::font(9, QFont::Bold));
        p->setPen(look::tone(0));
        p->drawText(b.left() + 14, b.top() + 22, log.isEmpty() ? Bar::tr("No current issues detected") : urgent ? Bar::tr("%1 important messages").arg(urgent) : Bar::tr("No important messages"));
        p->setFont(look::font());
        p->setPen(Faint);
        p->drawText(b.left() + 14, b.top() + 39, Bar::tr("%1 total messages").arg(log.size()));
        for (int i = 0; i < std::min<int>(5, log.size()); ++i) {
            const auto &n = log[log.size() - 1 - i];
            const QRect r = row(i);
            look::item(p, r, false, r.contains(mapFromGlobal(QCursor::pos())));
            p->drawPixmap(r.left() + 8, r.top() + 10, look::pixmap(look::icon(n.icon, QStringLiteral("dialog-information")), 16, this));
            p->setPen(Link);
            p->drawText(r.adjusted(32, 3, -8, -18), Qt::AlignVCenter, p->fontMetrics().elidedText(n.title, Qt::ElideRight, r.width() - 40));
            p->setPen(Faint);
            p->drawText(r.adjusted(32, 18, -8, -3), Qt::AlignVCenter, p->fontMetrics().elidedText(n.body.simplified(), Qt::ElideRight, r.width() - 40));
        }
    }
    void mouseMoveEvent(QMouseEvent *) override { update(); }
    void mouseReleaseEvent(QMouseEvent *e) override {
        for (int i = 0; i < std::min<int>(5, Notes::self()->log.size()); ++i)
            if (row(i).contains(e->position().toPoint())) {
                const auto n = Notes::self()->log[Notes::self()->log.size() - 1 - i];
                if (n.actions.contains(QStringLiteral("default"))) Notes::self()->act(n.id, QStringLiteral("default"));
                else Notes::self()->close(n.id, 2);
                hide();
                return;
            }
    }
};

#define FLYOUT(fn, Type) \
    Flyout *fn() { \
        static auto *f = new Type; \
        return f; \
    }
FLYOUT(volumeFlyout, VolumeFlyout)
FLYOUT(networkFlyout, NetworkFlyout)
FLYOUT(batteryFlyout, BatteryFlyout)
FLYOUT(clockFlyout, ClockFlyout)
FLYOUT(actionFlyout, ActionFlyout)
