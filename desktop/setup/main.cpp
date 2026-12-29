#include "../lib/features.h"
#include "../lib/greetd.h"
#include "../lib/look.h"
#include "../lib/world.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <LayerShellQt/Window>
#include <QtDBus>

static constexpr int High = 447, Foot = 41;
static bool first = false;
static struct { QString format, keyboard, target; } plan{QStringLiteral("en_US.UTF-8"), QStringLiteral("us"), {}};

static QString tr(const char *s) { return QCoreApplication::translate("Setup", s); }

static void run(QObject *on, const QStringList &args, std::function<void(const QString &)> line, std::function<void(int)> end = {}, const QByteArray &in = {}) {
    auto *p = new QProcess(on);
    QObject::connect(p, &QProcess::readyReadStandardOutput, on, [=] { while (p->canReadLine()) line(QString::fromUtf8(p->readLine()).chopped(1)); });
    QObject::connect(p, &QProcess::finished, on, [=](int code) { p->deleteLater(); if (end) end(code); });
    p->start(QStringLiteral("sudo"), QStringList{QStringLiteral("-n")} + args);
    p->write(in), p->closeWriteChannel();
}

static void reboot() { QProcess::startDetached(QStringLiteral("systemctl"), {QStringLiteral("reboot")}); }

static QComboBox *combo(const world::List &all, const QString &now) {
    auto *c = new QComboBox;
    c->setMaxVisibleItems(16);
    for (const auto &[name, id] : all) c->addItem(name, id);
    c->setCurrentIndex(std::max(0, c->findData(now)));
    return c;
}

class Backdrop : public QWidget {
public:
    static inline QList<Backdrop *> all;
    static inline int phase = 0;
    static inline qreal done[2]{};
    static inline QString note;

    explicit Backdrop(QScreen *s) {
        setAttribute(Qt::WA_NativeWindow);
        setScreen(s), windowHandle()->setScreen(s);
        using L = LayerShellQt::Window;
        auto *l = L::get(windowHandle());
        l->setLayer(L::LayerBackground), l->setAnchors({L::AnchorTop, L::AnchorBottom, L::AnchorLeft, L::AnchorRight});
        l->setExclusiveZone(-1), l->setKeyboardInteractivity(L::KeyboardInteractivityNone);
        resize(s->size());
        all << this;
        spin.setInterval(40);
        connect(&spin, &QTimer::timeout, this, [this] { ++step, update(QRect(0, height() / 2 - 40, width(), 80)); });
        show();
    }
    ~Backdrop() override { all.removeOne(this); }
    static void say(const QString &text) {
        note = text;
        for (auto *b : std::as_const(all)) text.isEmpty() ? b->spin.stop() : b->spin.start(), b->update();
    }
    static void at(int which, qreal much) {
        phase = which + 1, done[which] = much;
        if (which) done[0] = 1;
        for (auto *b : std::as_const(all)) b->update(0, b->height() - 60, b->width(), 60);
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        if (back.deviceIndependentSize().toSize() != size()) back = look::picture(QStringLiteral("/usr/share/heptane/logon.jpg"), size(), devicePixelRatio());
        p.drawPixmap(0, 0, back);
        p.setRenderHint(QPainter::Antialiasing);
        if (!note.isEmpty()) {
            p.setFont(look::font(12));
            const int w = p.fontMetrics().horizontalAdvance(note) + 32, x = (width() - w) / 2, y = height() / 2 - 11;
            look::ring(&p, QRectF(x, y, 22, 22), step);
            p.setPen(QColor(0, 0, 0, 120)), p.drawText(QRect(x + 33, y + 1, w, 22), Qt::AlignVCenter, note);
            p.setPen(Qt::white), p.drawText(QRect(x + 32, y, w, 22), Qt::AlignVCenter, note);
        }
        if (!phase) return;
        const QRect band(0, height() - 52, width(), 52);
        p.fillRect(band, look::vertical(band, {{0, 0x90001428}, {1, 0xc0000a18}}));
        p.fillRect(0, band.top(), width(), 1, QColor(255, 255, 255, 50));
        const QString names[2]{tr("Collecting information"), tr("Installing Heptane")};
        const int gap = 24, first = width() / 4, rest = width() - first - gap * 3;
        for (int i = 0; i < 2; ++i) {
            const QRect r(i ? first + gap * 2 : gap, band.top(), i ? rest : first, 52);
            p.setPen(QColor(255, 255, 255, phase > i ? 255 : 130));
            p.setFont(look::font(12)), p.drawText(r.adjusted(0, 6, 0, -18), Qt::AlignVCenter, QString::number(i + 1));
            p.setFont(look::font()), p.drawText(r.adjusted(18, 6, 0, -18), Qt::AlignVCenter, names[i]);
            QRectF bar(r.left(), band.bottom() - 14, r.width(), 5);
            look::panel(&p, bar, 1.5, QColor(255, 255, 255, 40), 0x60000000);
            bar.setWidth(bar.width() * done[i]);
            if (done[i] > 0) look::panel(&p, bar, 1.5, look::vertical(bar, {{0, 0xffb8f4a8}, {.5, 0xff4ec83c}, {1, 0xff2c9c20}}), 0x80104008);
        }
    }

private:
    QPixmap back;
    QTimer spin;
    int step = 0;
};

struct Page : QWidget {
    QString head, forward = tr("Next"), other;
    bool cover = false, back = true, ready = true;
    std::function<void()> changed, done;
    virtual void enter() {}
    virtual void go() { done(); }
    virtual void pass() { done(); }
    void allow(bool on) { ready = on; if (changed) changed(); }
};

static void brand(QPainter &p, int y, QColor ink, const QString &name, const QString &rest = {}) {
    static const QPixmap mark(QStringLiteral("/usr/share/heptane/logo-256.png"));
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const QFont big = look::font(32, QFont::Light), small = look::font(20, QFont::Light);
    const int a = QFontMetrics(big).horizontalAdvance(name), b = rest.isEmpty() ? 0 : QFontMetrics(small).horizontalAdvance(rest), x = (p.device()->width() - a - b - 92) / 2;
    p.drawPixmap(QRect(x, y, 80, 80), mark);
    for (int i = ink == QColor(Qt::white) ? 1 : 0; i >= 0; --i) {
        p.setPen(i ? QColor(0, 30, 60, 120) : ink);
        const int base = y + i + 38 + QFontMetrics(big).ascent() / 2 - 5;
        p.setFont(big), p.drawText(x + 92 + i, base, name), p.setFont(small), p.drawText(x + 92 + a + i, base, rest);
    }
}

struct Cover : Page {
    Cover() { cover = true; }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        const qreal d = devicePixelRatio();
        if (picture.size() != size() * d) picture = look::picture(QStringLiteral("/usr/share/heptane/logon.jpg"), size(), d);
        p.drawPixmap(0, 0, picture);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        QRadialGradient glow(QPointF(width() / 2.0, 96), 260);
        glow.setColorAt(0, QColor(150, 220, 255, 110)), glow.setColorAt(1, QColor(150, 220, 255, 0));
        p.fillRect(rect(), glow);
        brand(p, 56, Qt::white, tr("Heptane"));
    }
    QPixmap picture;
};

struct Language : Cover {
    Language() {
        back = false;
        auto *l = new QGridLayout(this);
        l->setContentsMargins(60, 178, 100, 100), l->setHorizontalSpacing(10), l->setVerticalSpacing(12);
        format = combo(world::formats(), plan.format), keys = combo(world::keyboards(), plan.keyboard);
        auto *language = combo({{tr("English"), {}}}, {});
        int row = 0;
        for (auto [t, w] : {std::pair{tr("Language to install:"), language}, {tr("Time and currency format:"), format}, {tr("Keyboard or input method:"), keys}}) {
            auto *k = new QLabel(t);
            k->setStyleSheet(QStringLiteral("color:white"));
            l->addWidget(k, row, 0, Qt::AlignRight | Qt::AlignVCenter), l->addWidget(w, row++, 1);
        }
        l->setColumnStretch(1, 1), l->setRowStretch(row, 1);
        connect(format, &QComboBox::currentIndexChanged, this, [this] {
            const QString id = format->currentData().toString(), land = id.section(u'.', 0, 0).section(u'_', 1).toLower();
            const bool english = id.startsWith(u"en_");
            const int i = keys->findData(!english || land == u"gb" || land == u"ie" ? land : QStringLiteral("us"));
            keys->setCurrentIndex(i < 0 ? keys->findData(QStringLiteral("us")) : i);
        });
        connect(keys, &QComboBox::currentIndexChanged, this, [this] {
            const QString id = keys->currentData().toString();
            auto g = KSharedConfig::openConfig(QStringLiteral("kxkbrc"))->group(QStringLiteral("Layout"));
            g.writeEntry("Use", true), g.writeEntry("LayoutList", id.section(u':', 0, 0)), g.writeEntry("VariantList", id.section(u':', 1)), g.sync();
            QDBusConnection::sessionBus().send(QDBusMessage::createSignal("/Layouts", "org.kde.keyboard", "reloadConfig"));
        });
    }
    void go() override {
        plan.format = format->currentData().toString(), plan.keyboard = keys->currentData().toString();
        done();
    }
    QComboBox *format, *keys;
};

struct BigButton : QAbstractButton {
    explicit BigButton(const QString &t, QWidget *on) : QAbstractButton(on) { setText(t), setFixedSize(238, 50), setFocusPolicy(Qt::StrongFocus); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
        const qreal f = look::Fade::value(this, 0, underMouse(), this);
        look::panel(&p, r, 5, look::vertical(r, {{0, 0xfff4fafe}, {.48, 0xffd3e8f7}, {.5, 0xffb0d3ec}, {1, 0xffd9f0fb}}), 0xff1c4f7c, 0xe0ffffff);
        if (f > 0) p.setOpacity(f), look::panel(&p, r, 5, look::vertical(r, {{0, 0xffffffff}, {.48, 0xffe4f5fe}, {.5, 0xffb8e6fd}, {1, 0xffe8fbff}}), 0xff1c6ea8, 0xffffffff), p.setOpacity(1);
        if (isDown()) p.fillRect(r.adjusted(2, 2, -2, -2), QColor(0, 60, 110, 40));
        p.setFont(look::font(12)), p.setPen(QColor(0x0b3a63));
        const int w = p.fontMetrics().horizontalAdvance(text()), x = (width() - w - 34) / 2;
        p.drawText(QRect(x, 0, w + 4, height() - 1), Qt::AlignVCenter, text());
        const QRectF o(x + w + 12, height() / 2.0 - 11, 22, 22);
        p.setPen(QPen(QColor(0x0b5a2a), 1)), p.setBrush(look::vertical(o, {{0, 0xffa8e08c}, {.5, 0xff4cae3c}, {1, 0xff2c8a24}})), p.drawEllipse(o);
        p.setPen(QPen(Qt::white, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QPointF m = o.center();
        p.drawLine(m - QPointF(5, 0), m + QPointF(5, 0)), p.drawPolyline(QPolygonF{m + QPointF(1, -4), m + QPointF(5, 0), m + QPointF(1, 4)});
    }
    void enterEvent(QEnterEvent *) override { update(); }
};

struct Start : Cover {
    Start() {
        forward.clear();
        auto *b = new BigButton(tr("Install now"), this);
        connect(b, &QAbstractButton::clicked, this, [this] { done(); });
        auto *l = new QVBoxLayout(this);
        l->setContentsMargins(18, 150, 18, 18);
        l->addStretch(3), l->addWidget(b, 0, Qt::AlignHCenter), l->addStretch(4);
        auto *t = new QLabel(QStringLiteral("<a style='color:white;text-decoration:none' href='x'>%1</a>").arg(tr("Try Heptane without installing")));
        connect(t, &QLabel::linkActivated, this, [] {
            QFile(QStringLiteral("/run/heptane/try")).open(QIODevice::WriteOnly);
            QCoreApplication::exit();
        });
        connect(t, &QLabel::linkHovered, this, [t](const QString &on) { QFont f = t->font(); f.setUnderline(!on.isEmpty()), t->setFont(f); });
        l->addWidget(t);
        b->setFocus();
    }
};

struct Disks : Page {
    Disks() {
        head = tr("Where do you want to install Heptane?");
        list = new QTreeWidget;
        list->setHeaderLabels({tr("Name"), tr("Total Size"), tr("Free Space"), tr("Type")});
        list->setRootIsDecorated(false), list->setIconSize({24, 24}), list->setFixedHeight(176);
        list->header()->setSectionResizeMode(0, QHeaderView::Stretch), list->header()->setStretchLastSection(false);
        for (int i : {1, 2}) list->header()->resizeSection(i, 86);
        list->header()->resizeSection(3, 84);
        auto *l = new QVBoxLayout(this);
        l->setContentsMargins(0, 0, 0, 0);
        l->addWidget(list);
        auto *row = new QHBoxLayout;
        row->setSpacing(18);
        auto link = [&](const char *icon, const QString &t, auto go) {
            auto *b = new QToolButton;
            b->setIcon(look::icon(QLatin1String(icon))), b->setText(t), b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon), b->setAutoRaise(true), b->setCursor(Qt::PointingHandCursor);
            b->setStyleSheet(QStringLiteral("QToolButton{border:0;background:transparent;color:#0066cc} QToolButton:hover{color:#3399ff;text-decoration:underline} QToolButton:disabled{color:#a0a0a0}"));
            connect(b, &QToolButton::clicked, this, go), row->addWidget(b);
            return b;
        };
        link("view-refresh", tr("Refresh"), [this] { refresh(); });
        row->addStretch();
        wipe = link("edit-delete", tr("Delete"), [this] { change(tr("Delete"), tr("If you delete this partition, any data stored on it will be lost."), QStringLiteral("delete")); });
        format = link("drive-harddisk", tr("Format"), [this] { change(tr("Format"), tr("If you format this partition, any data stored on it will be lost."), QStringLiteral("format")); });
        fresh = link("list-add", tr("New"), [this] { size->setMaximum(int(total() >> 20)), size->setValue(size->maximum()), sizing->show(), size->setFocus(), size->selectAll(); });
        l->addLayout(row);
        sizing = new QWidget;
        auto *s = new QHBoxLayout(sizing);
        s->setContentsMargins(0, 0, 0, 0);
        size = new QSpinBox, size->setMinimum(100), size->setButtonSymbols(QAbstractSpinBox::UpDownArrows), size->setFixedWidth(90);
        auto *ok = new QPushButton(tr("Apply")), *no = new QPushButton(tr("Cancel"));
        s->addStretch(), s->addWidget(new QLabel(tr("Size:"))), s->addWidget(size), s->addWidget(new QLabel(tr("MB"))), s->addSpacing(8), s->addWidget(ok), s->addWidget(no);
        connect(ok, &QPushButton::clicked, this, [this] { act({QStringLiteral("create"), target(), QString::number(size->value())}); });
        connect(no, &QPushButton::clicked, sizing, &QWidget::hide);
        sizing->hide(), l->addWidget(sizing);
        l->addStretch();
        auto *warn = new QHBoxLayout;
        sign = new QLabel, sign->setPixmap(look::pixmap(look::icon(QStringLiteral("dialog-warning")), 16, this));
        why = new QLabel, why->setWordWrap(true);
        warn->addWidget(sign, 0, Qt::AlignTop), warn->addWidget(why, 1), l->addLayout(warn);
        connect(list, &QTreeWidget::currentItemChanged, this, [this] { pick(); });
        connect(list, &QTreeWidget::itemActivated, this, [this] { if (ready) go(); });
    }
    void enter() override { Backdrop::at(0, .5), refresh(); }
    void refresh() {
        act({QStringLiteral("list")});
    }
    void act(const QStringList &args) {
        const QString old = target();
        list->setEnabled(false), sizing->hide(), allow(false);
        auto *found = new QList<QStringList>;
        run(this, QStringList{QStringLiteral("/usr/lib/heptane/setup")} + args, [found](const QString &l) { *found << l.split(u'\t'); }, [=, this](int code) {
            list->clear(), list->setEnabled(true);
            const QLocale loc;
            QTreeWidgetItem *best = nullptr;
            for (const auto &r : std::as_const(*found)) {
                if (r.size() < 6) continue;
                auto *i = new QTreeWidgetItem(list, {r[1], loc.formattedDataSize(r[2].toLongLong(), 1, QLocale::DataSizeTraditionalFormat), r[3].isEmpty() ? QString() : loc.formattedDataSize(r[3].toLongLong(), 1, QLocale::DataSizeTraditionalFormat), r[4]});
                i->setIcon(0, look::icon(QStringLiteral("drive-harddisk")));
                i->setData(0, Qt::UserRole, r[0]), i->setData(0, Qt::UserRole + 1, r[5]), i->setData(0, Qt::UserRole + 2, r[2]);
                for (int c : {1, 2}) i->setTextAlignment(c, Qt::AlignRight | Qt::AlignVCenter);
                if (r[0] == old || (!best && r[0].startsWith(u"free:") && r[5].isEmpty())) best = i;
            }
            delete found;
            list->setCurrentItem(best ? best : list->topLevelItem(0));
            pick();
            if (code) QMessageBox::critical(window(), tr("Install Heptane"), tr("The disk could not be changed."));
        });
    }
    void change(const QString &title, const QString &text, const QString &verb) {
        if (QMessageBox::warning(window(), title, text, QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Ok) act({verb, target()});
    }
    QString target() const { return list->currentItem() ? list->currentItem()->data(0, Qt::UserRole).toString() : QString(); }
    qint64 total() const { return list->currentItem() ? list->currentItem()->data(0, Qt::UserRole + 2).toLongLong() : 0; }
    void pick() {
        const QString t = target(), no = list->currentItem() ? list->currentItem()->data(0, Qt::UserRole + 1).toString() : tr("No drives were found.");
        const bool free = t.startsWith(u"free:"), part = t.startsWith(u"part:");
        wipe->setEnabled(part), format->setEnabled(part), fresh->setEnabled(free), sizing->hide();
        why->setText(no), sign->setVisible(!no.isEmpty());
        allow(!t.isEmpty() && no.isEmpty());
    }
    void go() override {
        plan.target = target();
        if (plan.target.startsWith(u"part:") && QMessageBox::warning(window(), tr("Install Heptane"), tr("Everything on %1 will be deleted.").arg(list->currentItem()->text(0)), QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Ok) return;
        done();
    }
    QTreeWidget *list;
    QToolButton *wipe, *format, *fresh;
    QWidget *sizing;
    QSpinBox *size;
    QLabel *sign, *why;
};

struct Work : Page {
    Work() {
        head = tr("Installing Heptane..."), forward.clear(), back = false;
        beat.setInterval(450);
        connect(&beat, &QTimer::timeout, this, [this] { dots = (dots + 1) % 4, update(); });
    }
    void enter() override {
        Backdrop::at(1, 0), beat.start();
        run(this, {QStringLiteral("/usr/lib/heptane/setup"), QStringLiteral("install"), plan.target, plan.format, plan.keyboard}, [this](const QString &l) {
            const auto r = l.split(u'\t');
            if (r[0] == u"error") return void(error = r.value(1));
            step = r[0].toInt(), percent = r.value(1).toInt();
            static constexpr qreal from[6]{0, .04, .72, .88, .95, 1};
            const int s = std::clamp(step, 0, 4);
            Backdrop::at(1, from[s] + (from[s + 1] - from[s]) * percent / 100), update();
        }, [this](int code) {
            beat.stop();
            if (!code) return done();
            QMessageBox::critical(window(), tr("Install Heptane"), tr("Heptane could not be installed.") + u"\n\n" + error);
            reboot();
        });
    }
    void go() override {}   // Enter must not leave this page while files are being copied
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::black);
        p.drawText(QRect(0, 0, width(), 40), Qt::TextWordWrap, tr("Your computer will restart when this is finished."));
        const QString names[5]{tr("Copying Heptane files"), tr("Expanding Heptane files"), tr("Installing features"), tr("Installing updates"), tr("Completing installation")};
        for (int i = 0, y = 52; i < 5; ++i, y += 22) {
            p.setFont(look::font(9, i == step ? QFont::Bold : QFont::Normal));
            QString t = names[i];
            if (i == step) t += (i == 1 ? QStringLiteral(" (%1%)").arg(percent) : QString()) + QString(dots, u'.');
            p.setPen(i > step ? QColor(0x6d6d6d) : QColor(Qt::black));
            p.drawText(QRect(40, y, width(), 20), Qt::AlignVCenter, t);
            if (i >= step) continue;
            p.setPen(QPen(QColor(0x2fa02a), 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(QPolygonF{{18.0, y + 10.5}, {22.0, y + 14.5}, {30.0, y + 5.0}});
        }
    }
    QTimer beat;
    QString error;
    int step = 0, percent = 0, dots = 0;
};

struct Restart : Page {
    Restart() {
        head = tr("Heptane needs to restart to continue"), forward = tr("Restart now"), back = false;
        auto *l = new QVBoxLayout(this);
        l->setContentsMargins(0, 0, 0, 0);
        text = new QLabel, bar = new QProgressBar;
        bar->setRange(0, 100), bar->setTextVisible(false);
        l->addWidget(text), l->addSpacing(12), l->addWidget(bar), l->addStretch();
        tick.setInterval(100);
        connect(&tick, &QTimer::timeout, this, [this] { show(++at); });
    }
    void show(int n) {
        bar->setValue(n), text->setText(tr("Restarting in %n seconds", nullptr, (109 - n) / 10));
        if (n >= 100) go();
    }
    static QString tr(const char *s, const char * = nullptr, int n = -1) {
        QString t = ::tr(s);
        if (n == 1) t.replace(QStringLiteral("seconds"), QStringLiteral("second"));
        return n < 0 ? t : t.replace(QStringLiteral("%n"), QString::number(n));
    }
    void enter() override { Backdrop::at(1, 1), show(0), tick.start(); }
    void go() override { tick.stop(), reboot(); }
    QTimer tick;
    QLabel *text;
    QProgressBar *bar;
    int at = 0;
};

static struct { QString name, host, zone, secret, hint, extras; } person;

static struct { bool here = false; QList<QStringList> spots; } air;

static void scan(QObject *on, const QString &how, std::function<void()> then) {
    auto *found = new QList<QStringList>;
    auto *here = new bool(false);
    run(on, {QStringLiteral("/usr/lib/heptane/first-run"), QStringLiteral("air"), how}, [=](const QString &l) {
        if (l == u"air") return void(*here = true);
        const QStringList r{l.section(u'\t', 0, 0), l.section(u'\t', 1, 1), l.section(u'\t', 2)};
        if (!r[2].isEmpty() && std::ranges::none_of(*found, [&](const auto &x) { return x[2] == r[2]; })) *found << r;
    }, [=](int) {
        air.here = *here, air.spots = *found;
        delete found, delete here;
        then();
    });
}

static void finish(QWidget *on) {
    on->window()->hide(), Backdrop::say(tr("Preparing your desktop..."));
    auto *login = new QString;
    const QByteArray in = (QStringList{person.name, person.host, person.zone, person.secret, person.hint, person.extras}.join(u'\n') + u'\n').toUtf8();
    run(on, {QStringLiteral("/usr/lib/heptane/first-run")}, [login](const QString &l) { *login = l; }, [login](int) {
        if (login->isEmpty()) return QCoreApplication::exit(1);
        QSettings(QStringLiteral("/var/lib/heptane/logon.conf"), QSettings::IniFormat).setValue(QStringLiteral("last"), *login);
        auto *g = new Greetd;
        g->on = [g, started = false](const QJsonObject &o) mutable {
            const auto t = o["type"].toString();
            if (t == u"auth_message") return g->send(Greetd::answer(o, person.secret));
            if (t != u"success" || std::exchange(started, true)) return QCoreApplication::exit(t != u"success");
            g->send(Greetd::session());
        };
        g->send({{"type", "create_session"}, {"username", *login}});
    }, in);
}

struct Form : Page {
    Form() { l = new QVBoxLayout(this), l->setContentsMargins(0, 0, 0, 0), l->setSpacing(5); }
    QLineEdit *field(const QString &t, bool secret = false) {
        auto *e = new QLineEdit;
        e->setFixedWidth(300);
        if (secret) e->setEchoMode(QLineEdit::Password);
        l->addWidget(new QLabel(t)), l->addWidget(e), l->addSpacing(12);
        connect(e, &QLineEdit::textChanged, this, [this] { check(); });
        return e;
    }
    virtual void check() {}
    QVBoxLayout *l;
};

struct Name : Form {
    Name() {
        head = tr("Choose a user name for your account and name your computer"), back = false;
        l->setContentsMargins(0, 118, 0, 0);
        name = field(tr("Type a user name (for example, John):")), host = field(tr("Type a computer name:"));
        host->setText(QStringLiteral("PC")), host->setMaxLength(15), name->setMaxLength(40);
        host->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[A-Za-z0-9][A-Za-z0-9-]*")), host));
        name->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[^:,=\"\\\\/]*")), name));
        connect(name, &QLineEdit::textEdited, this, [this](const QString &t) {
            if (touched) return;
            QString s;
            for (QChar c : t.normalized(QString::NormalizationForm_KD)) if (c.unicode() < 128 && c.isLetterOrNumber()) s += c;
            host->setText(s.isEmpty() ? QStringLiteral("PC") : s.left(12) + QStringLiteral("-PC"));
        });
        connect(host, &QLineEdit::textEdited, this, [this] { touched = true; });
        l->addStretch(), ready = false;
    }
    void enter() override { name->setFocus(); }
    void paintEvent(QPaintEvent *) override { QPainter p(this); brand(p, 0, QColor(0x3c3c3c), tr("Heptane"), tr(" Professional")); }
    void check() override { allow(!name->text().trimmed().isEmpty() && host->hasAcceptableInput()); }
    void go() override { person.name = name->text().trimmed(), person.host = host->text(), done(); }
    QLineEdit *name, *host;
    bool touched = false;
};

struct Secret : Form {
    Secret() {
        head = tr("Set a password for your account");
        one = field(tr("Type a password (recommended):"), true), two = field(tr("Retype your password:"), true);
        hint = field(tr("Type a password hint:")), hint->setMaxLength(100), hint->setEnabled(false);
        note = new QLabel, l->addWidget(note), l->addStretch();
    }
    void enter() override { one->setFocus(); }
    void check() override {
        const bool same = one->text() == two->text();
        note->setText(same || two->text().isEmpty() ? QString() : tr("The passwords do not match."));
        hint->setEnabled(!one->text().isEmpty()), allow(same);
    }
    void go() override { person.secret = one->text(), person.hint = hint->isEnabled() ? hint->text().trimmed() : QString(), done(); }
    QLineEdit *one, *two, *hint;
    QLabel *note;
};

struct Time : Form {
    Time() {
        head = tr("Review your time and date settings");
        const QString here = QLocale::system().name().section(u'_', 1);
        zone = combo(world::zones(), world::zoneOf(here));
        l->addWidget(new QLabel(tr("Time zone:"))), l->addWidget(zone);
        l->addStretch();
        beat.setInterval(1000);
        connect(&beat, &QTimer::timeout, this, qOverload<>(&QWidget::update)), connect(zone, &QComboBox::currentIndexChanged, this, qOverload<>(&QWidget::update));
    }
    void enter() override { beat.start(), zone->setFocus(); }
    void go() override {
        person.zone = zone->currentData().toString();
        beat.stop();
        done();
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        const auto now = QDateTime::currentDateTimeUtc().toTimeZone(QTimeZone(zone->currentData().toString().toLatin1()));
        p.setPen(Qt::black), p.drawText(QRect(0, 64, 200, 20), Qt::AlignVCenter, tr("Date:")), p.drawText(QRect(270, 64, 200, 20), Qt::AlignVCenter, tr("Time:"));
        look::month(&p, {8, 96}, now.date(), now.date());
        look::clock(&p, {348, 168}, 66, now.time());
        const QLocale loc;
        p.setPen(Qt::black), p.drawText(QRect(268, 242, 160, 20), Qt::AlignCenter, now.time().toString(loc.timeFormat(QLocale::LongFormat).remove(u't').trimmed()));
    }
    QTimer beat;
    QComboBox *zone;
};

struct Extras : Form {
    Extras() {
        head = tr("Choose optional features");
        auto *text = new QLabel;
        list = features::tree({}, text), list->setFixedHeight(214), text->setFixedHeight(34);
        l->addWidget(new QLabel(tr("To add a feature, select its check box. You can change this later in Control Panel."))), l->addSpacing(4);
        l->addWidget(list), l->addSpacing(4), l->addWidget(text), l->addStretch();
        l->addWidget(new QLabel(tr("Features are downloaded when the computer is online.")));
    }
    void enter() override { list->setFocus(); }
    void go() override { person.extras = QStringList(features::ticked(list).values()).join(u' '), air.here ? done() : finish(this); }
    QTreeWidget *list;
};

struct Signal : QStyledItemDelegate {
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return {0, 40}; }
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &x) const override {
        look::item(p, o.rect.adjusted(1, 1, -1, 0), o.state & QStyle::State_Selected, o.state & QStyle::State_MouseOver);
        const QRect r = o.rect.adjusted(12, 4, -12, -4);
        for (int i = 0; i < 5; ++i) p->fillRect(QRect(r.left() + i * 5, r.bottom() - 6 - i * 4, 4, 5 + i * 4), QColor(x.data(Qt::UserRole).toInt() > i * 20 ? 0x3f9a28 : 0xc9d2c5));
        p->setFont(look::font()), p->setPen(Qt::black);
        p->drawText(r.adjusted(40, 0, 0, -16), Qt::AlignVCenter, p->fontMetrics().elidedText(x.data().toString(), Qt::ElideRight, r.width() - 40));
        p->setPen(QColor(0x6d6d6d));
        p->drawText(r.adjusted(40, 16, 0, 0), Qt::AlignVCenter, x.data(Qt::UserRole + 1).toBool() ? tr("Security-enabled network") : tr("Unsecured network"));
    }
    static QString tr(const char *s) { return ::tr(s); }
};

struct Air : Form {
    Air() {
        head = tr("Join a wireless network"), other = tr("Skip");
        list = new QListWidget, list->setItemDelegate(new Signal(list)), list->setFixedHeight(164), list->setMouseTracking(true);
        l->addWidget(list);
        auto *again = new QLabel(QStringLiteral("<a style='color:#0066cc;text-decoration:none' href='x'>%1</a>").arg(tr("Refresh")));
        connect(again, &QLabel::linkActivated, this, [this] { look(QStringLiteral("yes")); });
        l->addWidget(again, 0, Qt::AlignRight);
        auto *row = new QHBoxLayout;
        name = new QLabel(tr("Security key:")), key = new QLineEdit, conceal = new QCheckBox(tr("Hide characters"));
        key->setFixedWidth(260), key->setMaxLength(64), key->setEchoMode(QLineEdit::Password), conceal->setChecked(true);
        row->addWidget(name), row->addSpacing(8), row->addWidget(key), row->addSpacing(8), row->addWidget(conceal), row->addStretch();
        l->addLayout(row);
        note = new QLabel, l->addWidget(note), l->addStretch();
        connect(conceal, &QCheckBox::toggled, this, [this](bool on) { key->setEchoMode(on ? QLineEdit::Password : QLineEdit::Normal); });
        connect(key, &QLineEdit::textChanged, this, [this] { note->clear(), check(); });
        connect(list, &QListWidget::currentItemChanged, this, [this] { key->clear(), note->clear(), check(); });
        connect(list, &QListWidget::itemClicked, this, [this] { if (key->isEnabled()) key->setFocus(); });
        check();
    }
    void enter() override { fill(), look(QStringLiteral("auto")); }
    void look(const QString &how) { if (!busy) scan(this, how, [this] { if (!busy) fill(); }); }
    void fill() {
        const QString old = ssid(), typed = key->text();
        const QSignalBlocker quiet(list);
        list->clear();
        for (const auto &s : std::as_const(air.spots)) {
            auto *i = new QListWidgetItem(s[2], list);
            i->setData(Qt::UserRole, s[0].toInt()), i->setData(Qt::UserRole + 1, !s[1].isEmpty() && s[1] != u"--");
            if (s[2] == old) list->setCurrentItem(i);
        }
        if (ssid() != old) key->clear();
        else key->setText(typed);
        check();
    }
    QString ssid() const { return list->currentItem() ? list->currentItem()->text() : QString(); }
    void check() override {
        const bool lock = list->currentItem() && list->currentItem()->data(Qt::UserRole + 1).toBool();
        for (QWidget *w : std::initializer_list<QWidget *>{name, key, conceal}) w->setEnabled(lock && !busy);
        list->setEnabled(!busy), allow(!busy && list->currentItem() && (!lock || key->text().size() >= 8));
    }
    void go() override {
        const QByteArray in = (ssid() + u'\n' + (key->isEnabled() ? key->text() : QString()) + u'\n').toUtf8();
        busy = true, check(), note->setStyleSheet({}), note->setText(tr("Connecting to %1...").arg(ssid()));
        run(this, {QStringLiteral("/usr/lib/heptane/first-run"), QStringLiteral("join")}, [](const QString &) {}, [this](int code) {
            busy = false;
            if (!code) return finish(this);
            check(), note->setStyleSheet(QStringLiteral("color:#c00000")), note->setText(tr("Heptane was unable to connect to %1.").arg(ssid()));
            if (key->isEnabled()) key->setFocus(), key->selectAll();
        }, in);
    }
    void pass() override { if (!busy) finish(this); }
    QListWidget *list;
    QLabel *name, *note;
    QLineEdit *key;
    QCheckBox *conceal;
    bool busy = false;
};

class Wizard : public QWidget {
    Q_OBJECT
public:
    Wizard(const QString &title, const QList<Page *> &all) : title(title), pages(all) {
        setWindowIcon(look::icon(QStringLiteral("heptane")));
        setFixedSize(640, High);
        QDBusConnection::sessionBus().connect({}, "/Frame", "org.heptane.Frame", "Back", this, SLOT(back()));
        next = new QPushButton(this);
        next->setDefault(true), next->setMinimumWidth(80);
        connect(next, &QPushButton::clicked, this, [this] { pages[now]->go(); });
        other = new QPushButton(this), other->setMinimumWidth(80);
        connect(other, &QPushButton::clicked, this, [this] { pages[now]->pass(); });
        for (int i = 0; i < pages.size(); ++i) {
            auto *p = pages[i];
            p->setParent(this), p->hide();
            p->setGeometry(p->cover ? QRect(0, 0, 640, High) : QRect(38, 54, 640 - 76, High - 54 - Foot - 12));
            p->changed = [this] { fit(); };
            p->done = [this, i] { if (i + 1 < pages.size()) show(i + 1); };
        }
        for (auto k : {Qt::Key_Return, Qt::Key_Enter}) {
            auto *key = new QShortcut(k, this);
            key->setAutoRepeat(false), connect(key, &QShortcut::activated, next, &QPushButton::click);
        }
        connect(new QShortcut(Qt::SHIFT | Qt::Key_F10, this), &QShortcut::activated, this, [] { QProcess::startDetached(QStringLiteral("heptane-cmd")); });
        show(0);
    }
public Q_SLOTS:
    void back() { if (canBack()) Backdrop::phase = 0, Backdrop::say({}), show(now - 1); }

public:
    using QWidget::show;
    void show(int i) {
        if (now >= 0) pages[now]->hide();
        now = i;
        setWindowTitle(title + (canBack() ? QChar(0x2062) : QChar(0x2064)));
        fit();
        pages[now]->show(), next->raise(), pages[now]->enter(), update();
    }

private:
    bool canBack() const { return now > 0 && pages[now]->back; }
    void fit() {
        auto *p = pages[now];
        next->setText(p->forward), next->setVisible(!p->forward.isEmpty()), next->setEnabled(p->ready);
        next->adjustSize(), next->resize(std::max(80, next->width() + 8), 23);
        next->move(width() - 11 - next->width() - (p->cover ? 7 : 0), height() - 32 - (p->cover ? 6 : 0));
        other->setText(p->other), other->setVisible(!p->other.isEmpty()), other->resize(next->size());
        other->move(next->x() - 8 - other->width(), next->y());
        if (p->ready && isActiveWindow() && !qobject_cast<QLineEdit *>(focusWidget())) next->setFocus();
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        if (pages[now]->cover) return;
        p.fillRect(QRect(0, 0, width(), height() - Foot), Qt::white);
        p.fillRect(QRect(0, height() - Foot, width(), Foot), QColor(0xf0f0f0)), p.fillRect(QRect(0, height() - Foot, width(), 1), QColor(0xdfdfdf));
        p.setFont(look::font(12)), p.setPen(QColor(0x003399));
        p.drawText(QRect(38, 14, width() - 76, 30), Qt::AlignVCenter, pages[now]->head);
    }
    void closeEvent(QCloseEvent *e) override {
        e->ignore();
        if (first || pages[now]->forward.isEmpty() && now > 1) return;
        if (Backdrop::all.isEmpty()) return e->accept();
        if (QMessageBox::question(this, title, tr("Are you sure you want to cancel the installation?"), QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) reboot();
    }

    QString title;
    QList<Page *> pages;
    QPushButton *next, *other;
    int now = -1;
};

int main(int argc, char **argv) {
    qputenv("QT_QPA_PLATFORMTHEME", "heptane");
    qputenv("QT_QPA_PLATFORM", "wayland");
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("heptane-setup")), app.setDesktopFileName(QStringLiteral("heptane-setup"));
    app.setFont(look::font());
    first = app.arguments().contains(QStringLiteral("--first-run"));
    auto cover = [&] {
        qDeleteAll(QList<Backdrop *>(Backdrop::all));
        for (auto *s : app.screens()) new Backdrop(s);
    };
    if (!QDBusConnection::sessionBus().interface()->isServiceRegistered(QStringLiteral("org.heptane.Shell"))) {
        cover();
        for (auto sig : {&QGuiApplication::screenAdded, &QGuiApplication::screenRemoved}) QObject::connect(&app, sig, &app, [&] { QTimer::singleShot(0, &app, cover); });
    }
    Wizard w(first ? tr("Set Up Heptane") : tr("Install Heptane"), first ? QList<Page *>{new Name, new Secret, new Time, new Extras, new Air} : QList<Page *>{new Language, new Start, new Disks, new Work, new Restart});
    app.setQuitOnLastWindowClosed(Backdrop::all.isEmpty());
    if (first) scan(&app, QStringLiteral("auto"), [] {});
    w.show();
    return app.exec();
}

#include "main.moc"
