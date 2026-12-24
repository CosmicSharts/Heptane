#include "gadget.h"
#include <LayerShellQt/Window>
#include <QtNetwork>
#include <random>

using Layer = LayerShellQt::Window;

const QList<Kind> &Gadget::kinds() {
    static const QList<Kind> l{
        {"calendar", "Calendar", "Browse the days of the calendar.", {138, 138}, {138, 286}, false},
        {"clock", "Clock", "Watch the clock in your own time zone or any city in the world.", {138, 138}, {}, true},
        {"cpu", "CPU Meter", "See the current computer CPU and system memory (RAM).", {166, 138}, {222, 184}, false},
        {"puzzle", "Picture Puzzle", "Move the pieces of the puzzle and try to put them in order.", {150, 174}, {}, true},
        {"slides", "Slide Show", "Show a continuous slide show of your pictures.", {154, 118}, {336, 254}, true},
        {"weather", "Weather", "See what the weather looks like around the world.", {146, 84}, {276, 206}, true},
    };
    return l;
}

static QRectF square(QPointF c, qreal r) { return {c.x() - r, c.y() - r, 2 * r, 2 * r}; }

static void shade(QPainter *p, QPointF c, qreal r, qreal strength = .5) {
    QRadialGradient g(c + QPointF(0, r * .06), r * 1.1);
    g.setColorAt(.82, QColor(0, 0, 0, int(255 * strength))), g.setColorAt(.9, QColor(0, 0, 0, int(110 * strength))), g.setColorAt(1, Qt::transparent);
    p->setPen(Qt::NoPen), p->setBrush(g);
    p->drawEllipse(c + QPointF(0, r * .06), r * 1.1, r * 1.1);
}

static void rim(QPainter *p, QPointF c, qreal r, qreal inner, bool dark = false) {
    QConicalGradient m(c, 118);
    const QList<QRgb> tone = dark ? QList<QRgb>{0xff9aa3ad, 0xff30363d, 0xff5b646e, 0xff14171b, 0xff6c7680, 0xff23282e, 0xff9aa3ad} : QList<QRgb>{0xffffffff, 0xff8f98a2, 0xffe8edf2, 0xff6d7680, 0xffdfe5eb, 0xff98a1ab, 0xffffffff};
    for (int i = 0; i < tone.size(); ++i) m.setColorAt(i / qreal(tone.size() - 1), QColor::fromRgba(tone[i]));
    p->setPen(QPen(QColor(20, 24, 30, 170), .8)), p->setBrush(m);
    p->drawEllipse(c, r, r);
    QLinearGradient b(c - QPointF(0, inner), c + QPointF(0, inner));
    b.setColorAt(0, dark ? QColor(0x0b0d10) : QColor(0x59626c)), b.setColorAt(1, dark ? QColor(0x6a747f) : QColor(0xffffff));
    p->setPen(Qt::NoPen), p->setBrush(b);
    p->drawEllipse(c, inner + r * .022, inner + r * .022);
}

static void shine(QPainter *p, QPointF c, qreal r, qreal strength) {
    p->save();
    QPainterPath disc, cut;
    disc.addEllipse(c, r, r), cut.addEllipse(c + QPointF(0, r * .98), r * 1.5, r * 1.12);
    QLinearGradient g(c - QPointF(0, r), c + QPointF(0, r * .15));
    g.setColorAt(0, QColor(255, 255, 255, int(235 * strength))), g.setColorAt(1, QColor(255, 255, 255, int(40 * strength)));
    p->setPen(Qt::NoPen);
    p->fillPath(disc.subtracted(cut), g);
    QRadialGradient low(c + QPointF(0, r * .95), r * .9);
    low.setColorAt(0, QColor(255, 255, 255, int(80 * strength))), low.setColorAt(1, Qt::transparent);
    p->fillPath(disc, low);
    p->restore();
}

static void sheet(QPainter *p, const QRectF &r, qreal radius, qreal strength = .55) {
    static QHash<QString, QImage> kept;
    const qreal d = p->device()->devicePixelRatioF();
    const QString key = QStringLiteral("%1 %2 %3 %4").arg(r.width()).arg(r.height()).arg(strength).arg(d);
    auto &s = kept[key];
    if (s.isNull()) {
        QImage i(((r.size() + QSizeF(20, 20)) * d).toSize(), QImage::Format_ARGB32_Premultiplied);
        i.fill(0);
        QPainter q(&i);
        q.setRenderHint(QPainter::Antialiasing), q.scale(d, d);
        q.setPen(Qt::NoPen), q.setBrush(QColor(0, 0, 0, int(255 * strength)));
        q.drawRoundedRect(QRectF(QPointF(10, 10), r.size()), radius, radius);
        q.end();
        s = look::blurred(i, int(4 * d));
        s.setDevicePixelRatio(d);
    }
    p->drawImage(r.topLeft() - QPointF(10, 8), s);
}

class ClockGadget : public Gadget {
public:
    using Gadget::Gadget;
    struct Face { const char *name; QRgb a, b, ink, sub, hand; bool dark; int marks; };
    static inline const Face faces[] = {
        {"Silver", 0xffffffff, 0xffdfe5ea, 0xff23282e, 0xff7b848d, 0xff1c2024, false, 0}, {"Midnight", 0xff3b424b, 0xff0a0c0f, 0xfff2f6fa, 0xff8f99a4, 0xfff6f8fa, true, 1},
        {"Aero", 0xff8fd0f6, 0xff0d4f93, 0xffffffff, 0xffb5dcf5, 0xffffffff, false, 1}, {"Library", 0xfffffaea, 0xffeedfb9, 0xff3d2a17, 0xff9b8463, 0xff2e1d0e, false, 2}};

    static void face(QPainter *p, const QRectF &box, int which, QTime t, const QString &label, bool second) {
        const Face &f = faces[which];
        p->setRenderHint(QPainter::Antialiasing);
        const QPointF c = box.center() - QPointF(0, 1);
        const qreal R = std::min(box.width(), box.height()) / 2 - 6, in = R * .905;
        shade(p, c, R);
        rim(p, c, R, in, f.dark);
        QRadialGradient g(c - QPointF(0, in * .3), in * 1.4);
        g.setColorAt(0, QColor::fromRgba(f.a)), g.setColorAt(1, QColor::fromRgba(f.b));
        p->setPen(Qt::NoPen), p->setBrush(g);
        p->drawEllipse(c, in, in);
        QRadialGradient well(c + QPointF(0, in * .05), in * 1.04);
        well.setColorAt(.86, Qt::transparent), well.setColorAt(1, QColor(0, 0, 0, 70));
        p->setBrush(well);
        p->drawEllipse(c, in, in);

        for (int i = 0; i < 60; ++i) {
            const bool hour = i % 5 == 0;
            if (hour && f.marks != 1 && i % 15 == 0) continue;
            const qreal a = qDegreesToRadians(i * 6.0), l = hour ? .115 : .045;
            const QPointF d(std::sin(a), -std::cos(a));
            p->setPen(QPen(QColor::fromRgba(hour ? f.ink : f.sub), R * (hour ? .034 : .013), Qt::SolidLine, Qt::FlatCap));
            p->drawLine(c + d * in * (.94 - l), c + d * in * .94);
        }
        static const char *roman[] = {"XII", "III", "VI", "IX"};
        if (f.marks != 1)
            for (int i = 0; i < 4; ++i) {
                const qreal a = i * M_PI / 2;
                QFont n = f.marks == 2 ? QFont(QStringLiteral("Liberation Serif")) : look::font(9, QFont::DemiBold);
                n.setPixelSize(int(R * .235));
                p->setFont(n), p->setPen(QColor::fromRgba(f.ink));
                p->drawText(square(c + QPointF(std::sin(a), -std::cos(a)) * in * .765, R * .3), Qt::AlignCenter, f.marks == 2 ? QString::fromLatin1(roman[i]) : QString::number(i ? i * 3 : 12));
            }
        if (!label.isEmpty()) {
            QFont n = look::font(9);
            n.setPixelSize(std::max(8, int(R * .15)));
            p->setFont(n), p->setPen(QColor::fromRgba(f.sub).lighter(f.dark ? 120 : 80));
            p->drawText(QRectF(c.x() - R * .55, c.y() + R * .27, R * 1.1, R * .22), Qt::AlignCenter, p->fontMetrics().elidedText(label, Qt::ElideRight, int(R * 1.1)));
        }

        const qreal m = t.minute() + (second ? t.second() / 60.0 : 0), h = t.hour() % 12 + m / 60;
        auto hand = [&](qreal turn, qreal len, qreal tail, qreal wide, QColor ink) {
            QPainterPath s;
            s.moveTo(-wide * .5, -tail * -1), s.lineTo(-wide, 0), s.lineTo(-wide * .38, -len), s.quadTo(0, -len - wide * .7, wide * .38, -len), s.lineTo(wide, 0), s.lineTo(wide * .5, tail), s.closeSubpath();
            p->save();
            p->translate(c + QPointF(R * .018, R * .032)), p->rotate(turn);
            p->fillPath(s, QColor(0, 0, 0, 56));
            p->restore(), p->save();
            p->translate(c), p->rotate(turn);
            QLinearGradient k(-wide, 0, wide, 0);
            k.setColorAt(0, ink.lighter(f.dark || f.marks == 1 ? 100 : 230)), k.setColorAt(.5, ink), k.setColorAt(.5001, ink.darker(f.dark || f.marks == 1 ? 128 : 100)), k.setColorAt(1, ink.darker(110));
            p->fillPath(s, k);
            p->restore();
        };
        hand(h * 30, in * .52, in * .10, R * .040, QColor::fromRgba(f.hand));
        hand(m * 6, in * .79, in * .12, R * .030, QColor::fromRgba(f.hand));
        if (second) {
            p->save();
            p->translate(c), p->rotate(t.second() * 6);
            p->setPen(QPen(QColor(0xd4241c), R * .018, Qt::SolidLine, Qt::RoundCap));
            p->drawLine(QPointF(0, in * .2), QPointF(0, -in * .84));
            p->restore();
        }
        QRadialGradient cap(c - QPointF(R * .02, R * .03), R * .08);
        cap.setColorAt(0, second ? QColor(0xff8a80) : QColor(0xd9dfe5)), cap.setColorAt(1, second ? QColor(0xa3130d) : QColor(0x4d565f));
        p->setPen(QPen(QColor(0, 0, 0, 90), .5)), p->setBrush(cap);
        p->drawEllipse(c, R * .06, R * .06);
        shine(p, c, in, f.dark ? .34 : f.marks == 1 ? .5 : .62);
    }

    void draw(QPainter *p, const QRectF &r) override {
        const auto o = conf();
        const auto zone = o.readEntry("Zone", QString());
        const auto now = zone.isEmpty() ? QDateTime::currentDateTime() : QDateTime::currentDateTimeUtc().toTimeZone(QTimeZone(zone.toUtf8()));
        face(p, r, std::clamp(o.readEntry("Face", 0), 0, 3), id.isEmpty() ? QTime(10, 9) : now.time(), o.readEntry("Label", QString()), o.readEntry("Second", false));
    }
    void showEvent(QShowEvent *) override { tick(); }
    void timerEvent(QTimerEvent *) override { tick(), update(); }
    int beat = 0;
    void tick() {
        const auto t = QTime::currentTime();
        if (beat) killTimer(beat);
        beat = startTimer(conf().readEntry("Second", false) ? 1000 - t.msec() : 60000 - t.second() * 1000 - t.msec() + 20, Qt::PreciseTimer);
    }

    void options(QWidget *on) override {
        auto *l = new QVBoxLayout(on);
        struct View : QWidget {
            int n;
            explicit View(int n) : n(n) { setFixedSize(150, 150); }
            void paintEvent(QPaintEvent *) override { QPainter p(this); ClockGadget::face(&p, rect(), n, QTime(10, 9), {}, false); }
        };
        auto *v = new View(conf().readEntry("Face", 0));
        auto *count = new QLabel;
        auto *row = new QHBoxLayout;
        auto turn = [=](int by) { v->n = (v->n + by + 4) % 4, v->update(), count->setText(QStringLiteral("%1 of 4").arg(v->n + 1)); };
        auto *back = new QToolButton, *on1 = new QToolButton;
        back->setArrowType(Qt::LeftArrow), on1->setArrowType(Qt::RightArrow);
        connect(back, &QToolButton::clicked, on, [=] { turn(-1); });
        connect(on1, &QToolButton::clicked, on, [=] { turn(1); });
        turn(0);
        row->addStretch(), row->addWidget(back), row->addWidget(count), row->addWidget(on1), row->addStretch();
        auto *name = new QLineEdit(conf().readEntry("Label", QString()));
        name->setMaxLength(24);
        auto *zone = new QComboBox;
        zone->addItem(QStringLiteral("Current computer time"), QString());
        for (const auto &z : QTimeZone::availableTimeZoneIds())
            if (z.contains('/') && !z.startsWith("Etc") && !z.startsWith("System")) zone->addItem(QString::fromUtf8(z).replace(u'_', u' '), QString::fromUtf8(z));
        zone->setCurrentIndex(std::max(0, zone->findData(conf().readEntry("Zone", QString()))));
        auto *second = new QCheckBox(QStringLiteral("Show the second hand"));
        second->setChecked(conf().readEntry("Second", false));
        l->addWidget(v, 0, Qt::AlignHCenter), l->addLayout(row);
        l->addWidget(new QLabel(QStringLiteral("Clock name:"))), l->addWidget(name), l->addWidget(new QLabel(QStringLiteral("Time zone:"))), l->addWidget(zone), l->addWidget(second);
        connect(on, &QObject::destroyed, this, [this] { update(); });
        connect(static_cast<QDialog *>(on->window()), &QDialog::accepted, this, [=, this] {
            auto c = conf();
            c.writeEntry("Face", v->n), c.writeEntry("Label", name->text()), c.writeEntry("Zone", zone->currentData().toString()), c.writeEntry("Second", second->isChecked());
            c.sync();
            tick();
        });
    }
};

class CalendarGadget : public Gadget {
public:
    using Gadget::Gadget;
    QDate shown = QDate::currentDate();
    bool month = false;

    static void tile(QPainter *p, const QRectF &r) {
        sheet(p, r.adjusted(1, 1, -1, -1), 7);
        for (int i = 3; i >= 0; --i) {
            const QRectF q = r.adjusted(i * .8, 0, -i * .8, -3 + i);
            p->setPen(QPen(QColor(0xa84300), .7)), p->setBrush(QColor(i % 2 ? 0xe9e4da : 0xffffff));
            p->drawRoundedRect(q, 6, 6);
        }
        const QRectF q = r.adjusted(0, 0, 0, -3);
        QLinearGradient g(q.topLeft(), q.bottomLeft());
        g.setColorAt(0, QColor(0xffb14a)), g.setColorAt(.48, QColor(0xf88a1a)), g.setColorAt(.5, QColor(0xf27a07)), g.setColorAt(1, QColor(0xe65f00));
        p->setPen(QPen(QColor(0xb24a00), .8)), p->setBrush(g);
        p->drawRoundedRect(q, 6, 6);
        p->setPen(QPen(QColor(255, 235, 200, 170), 1)), p->setBrush(Qt::NoBrush);
        p->drawRoundedRect(q.adjusted(1, 1, -1, -1), 5, 5);
        QRadialGradient s(q.center() - QPointF(0, q.height() * .55), q.width() * .8);
        s.setColorAt(0, QColor(255, 255, 255, 120)), s.setColorAt(1, Qt::transparent);
        p->setPen(Qt::NoPen), p->setBrush(s);
        p->drawRoundedRect(q, 6, 6);
    }
    static void words(QPainter *p, const QRectF &r, const QString &t, QFont f, int px) {
        f.setPixelSize(px);
        p->setFont(f);
        p->setPen(QColor(120, 40, 0, 120)), p->drawText(r.translated(0, 1.4), Qt::AlignCenter, t);
        p->setPen(Qt::white), p->drawText(r, Qt::AlignCenter, t);
    }
    void day(QPainter *p, const QRectF &r) {
        tile(p, r);
        const QLocale l;
        const QDate d = QDate::currentDate();
        words(p, QRectF(r.left(), r.top() + 7, r.width(), 20), l.dayName(d.dayOfWeek()), look::font(9, QFont::DemiBold), 14);
        words(p, QRectF(r.left(), r.top() + 22, r.width(), r.height() - 52), QString::number(d.day()), look::font(9, QFont::Light), 68);
        words(p, QRectF(r.left(), r.bottom() - 29, r.width(), 20), l.toString(d, QStringLiteral("MMMM yyyy")), look::font(9), 13);
    }
    QRectF cell(const QRectF &page, int col, int row) const { return {page.left() + 4 + col * (page.width() - 8) / 7, page.top() + 17 + row * (page.height() - 20) / 6, (page.width() - 8) / 7, (page.height() - 20) / 6}; }
    static QRectF paper(const QRectF &r) { return r.adjusted(6, 25, -6, -9); }
    void grid(QPainter *p, const QRectF &r) {
        tile(p, r);
        const QLocale l;
        words(p, QRectF(r.left(), r.top() + 4, r.width(), 19), l.toString(shown, QStringLiteral("MMM yyyy")), look::font(9, QFont::DemiBold), 13);
        for (int s : {-1, 1}) look::arrow(p, {s < 0 ? r.left() + 14 : r.right() - 14, r.top() + 13.5}, 6, s < 0 ? Qt::LeftArrow : Qt::RightArrow, Qt::white);
        const QRectF page = paper(r);
        p->setPen(QPen(QColor(0xb24a00), .6)), p->setBrush(look::vertical(page, {{0, 0xffffffff}, {1, 0xfff3efe8}}));
        p->drawRoundedRect(page, 3, 3);
        QFont f = look::font(9);
        f.setPixelSize(10), p->setFont(f);
        const int first = l.firstDayOfWeek();
        p->setPen(QColor(0xb55a12));
        for (int c = 0; c < 7; ++c) p->drawText(cell(page, c, 0).translated(0, -15), Qt::AlignCenter, l.dayName((first - 1 + c) % 7 + 1, QLocale::NarrowFormat));
        QDate d(shown.year(), shown.month(), 1);
        d = d.addDays(-((d.dayOfWeek() - first + 7) % 7));
        for (int i = 0; i < 42; ++i, d = d.addDays(1)) {
            const QRectF c = cell(page, i % 7, i / 7);
            const bool today = d == QDate::currentDate();
            if (today) p->setPen(QPen(QColor(0xc95500), .8)), p->setBrush(QColor(0xf88a1a)), p->drawRoundedRect(c.adjusted(.5, .5, -.5, -.5), 2, 2);
            p->setPen(today ? QColor(Qt::white) : d.month() == shown.month() ? QColor(0x333333) : QColor(0xb9b3a8));
            p->drawText(c, Qt::AlignCenter, QString::number(d.day()));
        }
    }
    QRectF gridBox(const QRectF &r) const { return large ? QRectF(r.left(), r.top(), r.width(), 146) : r; }
    void draw(QPainter *p, const QRectF &b) override {
        p->setRenderHint(QPainter::Antialiasing);
        const QRectF r = b.adjusted(6, 5, -6, -7);
        if (large) grid(p, gridBox(r)), day(p, QRectF(r.left(), r.top() + 152, r.width(), r.height() - 152));
        else month ? grid(p, r) : day(p, r);
    }
    void click(QPoint q) override {
        const QRectF r = gridBox(QRectF(QPointF(), QSizeF(body())).adjusted(6, 5, -6, -7));
        if ((large || month) && q.y() < r.top() + 25 && std::abs(q.x() - r.center().x()) > r.width() * .28) shown = shown.addMonths(q.x() < r.center().x() ? -1 : 1);
        else if (!large) month = !month, shown = QDate::currentDate();
        update();
    }
    void showEvent(QShowEvent *) override { startTimer(30000); }
    void timerEvent(QTimerEvent *) override { if (seen != QDate::currentDate()) seen = shown = QDate::currentDate(), update(); }
    QDate seen = QDate::currentDate();
};

class MeterGadget : public Gadget {
public:
    using Gadget::Gadget;
    qreal cpu = 0, ram = 0, showCpu = .07, showRam = .31;
    quint64 busy = 0, total = 0;

    static void dial(QPainter *p, QPointF c, qreal R, qreal value, bool chip) {
        const qreal in = R * .9;
        shade(p, c, R, .6);
        rim(p, c, R, in);
        QRadialGradient g(c + QPointF(0, in * .5), in * 1.5);
        g.setColorAt(0, QColor(0x3f4a56)), g.setColorAt(.55, QColor(0x171b20)), g.setColorAt(1, QColor(0x050607));
        p->setPen(Qt::NoPen), p->setBrush(g);
        p->drawEllipse(c, in, in);
        const QRectF band = square(c, in * .80);
        auto arc = [&](qreal a, qreal b, QColor k) { p->setPen(QPen(k, in * .12, Qt::SolidLine, Qt::FlatCap)), p->drawArc(band, int((225 - 270 * a) * 16), int(-270 * (b - a) * 16)); };
        arc(0, .6, QColor(0x3f8fd2)), arc(.6, .8, QColor(0xf0b41e)), arc(.8, 1, QColor(0xdf2b1f));
        for (int i = 0; i <= 20; ++i) {
            const qreal a = qDegreesToRadians(225 - 270 * i / 20.0);
            const QPointF d(std::cos(a), -std::sin(a));
            p->setPen(QPen(QColor(i % 2 ? 0x9aa7b4 : 0xffffff), R * (i % 2 ? .012 : .026)));
            p->drawLine(c + d * in * (i % 2 ? .66 : .60), c + d * in * .71);
        }
        const qreal u = in * .15;
        const QPointF m = c - QPointF(0, in * .34);
        p->setPen(QPen(QColor(0xb9c6d3), std::max(.7, u * .16))), p->setBrush(QColor(255, 255, 255, 40));
        if (chip) {
            p->drawRoundedRect(square(m, u * .8), u * .15, u * .15);
            for (int i = -1; i <= 1; ++i) for (int s : {-1, 1}) p->drawLine(m + QPointF(i * u * .5, s * u * .8), m + QPointF(i * u * .5, s * u * 1.15)), p->drawLine(m + QPointF(s * u * .8, i * u * .5), m + QPointF(s * u * 1.15, i * u * .5));
        } else {
            p->drawRect(QRectF(m.x() - u * 1.4, m.y() - u * .6, u * 2.8, u * 1.05));
            for (int i = 0; i < 4; ++i) p->fillRect(QRectF(m.x() - u * 1.15 + i * u * .62, m.y() - u * .35, u * .42, u * .5), QColor(0xb9c6d3));
        }
        const QRectF lcd(c.x() - in * .30, c.y() + in * .42, in * .60, in * .27);
        p->setPen(QPen(QColor(0, 0, 0, 180), .7)), p->setBrush(look::vertical(lcd, {{0, 0xff0a0d10}, {1, 0xff27303a}}));
        p->drawRoundedRect(lcd, in * .05, in * .05);
        QFont f = look::font(9, QFont::DemiBold);
        f.setPixelSize(std::max(7, int(in * .21)));
        p->setFont(f), p->setPen(QColor(0xdff1ff));
        p->drawText(lcd, Qt::AlignCenter, QStringLiteral("%1%").arg(int(value * 100 + .5), 2, 10, QLatin1Char('0')));

        p->save();
        p->translate(c), p->rotate(-135 + 270 * std::clamp(value, 0.0, 1.0));
        QPainterPath n;
        n.moveTo(-in * .045, in * .16), n.lineTo(-in * .012, -in * .74), n.lineTo(in * .012, -in * .74), n.lineTo(in * .045, in * .16), n.closeSubpath();
        p->fillPath(n.translated(in * .02, in * .03), QColor(0, 0, 0, 120));
        QLinearGradient k(-in * .045, 0, in * .045, 0);
        k.setColorAt(0, QColor(0xffc37a)), k.setColorAt(.5, QColor(0xff7a1a)), k.setColorAt(1, QColor(0xc43c00));
        p->fillPath(n, k);
        p->restore();
        QRadialGradient cap(c - QPointF(in * .04, in * .05), in * .16);
        cap.setColorAt(0, QColor(0xe9eef3)), cap.setColorAt(1, QColor(0x353c44));
        p->setPen(QPen(QColor(0, 0, 0, 160), .6)), p->setBrush(cap);
        p->drawEllipse(c, in * .11, in * .11);
        shine(p, c, in, .36);
    }
    void draw(QPainter *p, const QRectF &r) override {
        p->setRenderHint(QPainter::Antialiasing);
        const qreal k = r.width() / 166;
        dial(p, r.topLeft() + QPointF(122, 42) * k, 35 * k, showRam, false);
        dial(p, r.topLeft() + QPointF(60, 76) * k, 53 * k, showCpu, true);
    }
    void read() {
        QFile s(QStringLiteral("/proc/stat")), m(QStringLiteral("/proc/meminfo"));
        if (s.open(QIODevice::ReadOnly)) {
            const auto l = s.readLine().simplified().split(' ');
            quint64 t = 0;
            for (int i = 1; i < std::min<int>(l.size(), 9); ++i) t += l[i].toULongLong();
            const quint64 b = t - l.value(4).toULongLong() - l.value(5).toULongLong();
            if (total && t > total) cpu = qreal(b - busy) / qreal(t - total);
            busy = b, total = t;
        }
        if (m.open(QIODevice::ReadOnly)) {
            qreal all = 1, free = 0;
            for (const auto &l : m.readAll().split('\n')) {
                const auto v = l.simplified().split(' ');
                if (v[0] == "MemTotal:") all = v[1].toDouble();
                if (v[0] == "MemAvailable:") free = v[1].toDouble();
            }
            ram = 1 - free / all;
        }
    }
    void showEvent(QShowEvent *) override {
        read();
        sample.start(1000, this);
    }
    void timerEvent(QTimerEvent *e) override {
        if (e->timerId() == sample.timerId()) read(), glide.start(33, this);
        else {
            showCpu += (cpu - showCpu) * .18, showRam += (ram - showRam) * .18;
            if (std::abs(cpu - showCpu) + std::abs(ram - showRam) < .004) glide.stop();
            update();
        }
    }
    QBasicTimer sample, glide;
};

static QStringList photos(const QString &folder) {
    QStringList l;
    QDirIterator it(folder.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) : folder, {"*.jpg", "*.jpeg", "*.png", "*.webp", "*.bmp"}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext() && l.size() < 2000) l << it.next();
    if (l.isEmpty()) for (const auto &f : QDir(QStringLiteral("/usr/share/heptane/wallpaper")).entryInfoList({"*.jpg"})) l << f.filePath();
    l.sort();
    return l;
}

static QImage fitted(const QString &file, QSize s) {
    QImageReader r(file);
    r.setAutoTransform(true);
    const QSize z = r.size().scaled(s, Qt::KeepAspectRatioByExpanding);
    if (z.isValid()) r.setScaledSize(z);
    const QImage i = r.read();
    return i.copy(QRect(QPoint((i.width() - s.width()) / 2, (i.height() - s.height()) / 2), s));
}

class SlideGadget : public Gadget {
public:
    using Gadget::Gadget;
    QStringList files;
    QPixmap now, last;
    qreal fade = 1;
    int i = 0;
    bool paused = false;
    QBasicTimer turn, step;

    QRectF view(const QRectF &r) const { return r.adjusted(12, 10, -12, -14); }
    void load() {
        if (files.isEmpty()) files = photos(conf().readEntry("Folder", QString()));
        if (files.isEmpty()) return;
        const qreal d = devicePixelRatioF();
        QImage m = fitted(files[(i % files.size() + files.size()) % files.size()], (view(QRectF(QPointF(), QSizeF(body()))).size() * d).toSize());
        m.setDevicePixelRatio(d);
        last = now, now = QPixmap::fromImage(m), fade = 0;
        step.start(33, this);
    }
    void showEvent(QShowEvent *) override { load(), turn.start(conf().readEntry("Seconds", 15) * 1000, this); }
    void resized() override { now = {}, load(); }
    void timerEvent(QTimerEvent *e) override {
        if (e->timerId() == turn.timerId()) return paused ? void() : (++i, load());
        fade = std::min(1.0, fade + .07);
        if (fade == 1) step.stop(), last = {};
        update();
    }
    QRectF bar(const QRectF &v) const { return {v.center().x() - 46, v.bottom() - 25, 92, 20}; }
    void draw(QPainter *p, const QRectF &r) override {
        p->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        const QRectF v = view(r), f = v.adjusted(-6, -6, 6, 6);
        if (now.isNull()) load(), fade = 1;
        sheet(p, f, 3, .7);
        p->setPen(QPen(QColor(0, 0, 0, 200), 1)), p->setBrush(look::vertical(f, {{0, 0xff5c646c}, {.5, 0xff2a2f34}, {.51, 0xff17191c}, {1, 0xff383e44}}));
        p->drawRoundedRect(f, 3, 3);
        p->setPen(QPen(QColor(255, 255, 255, 90), 1)), p->setBrush(Qt::NoBrush);
        p->drawRoundedRect(f.adjusted(1, 1, -1, -1), 2, 2);
        p->fillRect(v, Qt::black);
        if (!last.isNull()) p->drawPixmap(v.toRect(), last);
        p->setOpacity(fade), p->drawPixmap(v.toRect(), now), p->setOpacity(1);
        QPainterPath g(v.topLeft());
        g.lineTo(v.topRight()), g.lineTo(v.right(), v.top() + v.height() * .30), g.quadTo(v.center().x(), v.top() + v.height() * .52, v.left(), v.top() + v.height() * .56), g.closeSubpath();
        p->fillPath(g, look::vertical(v, {{0, 0x50ffffff}, {.5, 0x10ffffff}}));
        if (!inside) return;
        const QRectF b = bar(v);
        p->setPen(QPen(QColor(255, 255, 255, 80), 1)), p->setBrush(QColor(0, 0, 0, 165));
        p->drawRoundedRect(b, 4, 4);
        for (int n = 0; n < 4; ++n) {
            const QPointF c(b.left() + 12 + n * 22.7, b.center().y());
            p->setPen(Qt::NoPen), p->setBrush(square(c, 11).contains(pointer) ? QColor(0x8fd6ff) : QColor(0xe8eef4));
            if (n == 0 || n == 2) {
                const int s = n ? 1 : -1;
                p->drawPolygon(QPolygonF{c + QPointF(-3 * s, -4.5), c + QPointF(3.5 * s, 0), c + QPointF(-3 * s, 4.5)}), p->drawRect(QRectF(c.x() + (s > 0 ? 3.5 : -5), c.y() - 4.5, 1.5, 9));
            } else if (n == 1) {
                if (paused) p->drawPolygon(QPolygonF{c + QPointF(-3, -5), c + QPointF(5, 0), c + QPointF(-3, 5)});
                else p->drawRect(QRectF(c.x() - 4, c.y() - 4.5, 3, 9)), p->drawRect(QRectF(c.x() + 1, c.y() - 4.5, 3, 9));
            } else {
                p->setPen(QPen(p->brush(), 1.4)), p->setBrush(Qt::NoBrush);
                p->drawEllipse(c + QPointF(-1, -1), 3.4, 3.4), p->drawLine(c + QPointF(1.8, 1.8), c + QPointF(4.6, 4.6));
            }
        }
    }
    void click(QPoint q) override {
        const QRectF b = bar(view(QRectF(QPointF(), QSizeF(body()))));
        if (!b.contains(q)) return;
        const int n = int((q.x() - b.left()) / 23);
        if (n == 0) --i, load();
        else if (n == 1) paused = !paused, update();
        else if (n == 2) ++i, load();
        else if (!files.isEmpty()) QProcess::startDetached(QStringLiteral("heptane-photos"), {files[(i % files.size() + files.size()) % files.size()]});
        turn.start(conf().readEntry("Seconds", 15) * 1000, this);
    }
    void options(QWidget *on) override {
        auto *l = new QGridLayout(on);
        auto *where = new QLineEdit(conf().readEntry("Folder", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)));
        auto *browse = new QPushButton(QStringLiteral("..."));
        browse->setFixedWidth(28);
        auto *time = new QComboBox;
        for (auto [s, t] : {std::pair{5, "5 seconds"}, {10, "10 seconds"}, {15, "15 seconds"}, {30, "30 seconds"}, {60, "1 minute"}, {300, "5 minutes"}}) time->addItem(QLatin1String(t), s);
        time->setCurrentIndex(std::max(0, time->findData(conf().readEntry("Seconds", 15))));
        l->addWidget(new QLabel(QStringLiteral("Folder:")), 0, 0), l->addWidget(where, 1, 0), l->addWidget(browse, 1, 1), l->addWidget(new QLabel(QStringLiteral("Show each picture:")), 2, 0), l->addWidget(time, 3, 0);
        connect(browse, &QPushButton::clicked, on, [=] {
            const QString f = QFileDialog::getExistingDirectory(on, QStringLiteral("Browse For Folder"), where->text());
            if (!f.isEmpty()) where->setText(f);
        });
        connect(static_cast<QDialog *>(on->window()), &QDialog::accepted, this, [=, this] {
            auto c = conf();
            c.writeEntry("Folder", where->text()), c.writeEntry("Seconds", time->currentData().toInt()), c.sync();
            files.clear(), i = 0, load(), turn.start(time->currentData().toInt() * 1000, this);
        });
    }
};

class PuzzleGadget : public Gadget {
public:
    PuzzleGadget(const QString &k, const QString &i) : Gadget(k, i) { for (int n = 0; n < 16; ++n) order[n] = n; if (!i.isEmpty()) mix(); }
    int order[16];
    QPixmap art;
    bool hint = false, done = false;
    QElapsedTimer since;
    qint64 took = 0;

    QRectF board(const QRectF &r) const { return {r.left() + 13, r.top() + 34, r.width() - 26, r.width() - 26}; }
    void mix() {
        std::mt19937 dice{std::random_device{}()};
        int hole = int(std::find(order, order + 16, 15) - order), from = -1;
        for (int n = 0; n < 220; ++n) {
            QList<int> can;
            for (auto [x, y] : {std::pair{-1, 0}, {1, 0}, {0, -1}, {0, 1}}) {
                const int c = hole % 4 + x, l = hole / 4 + y;
                if (c >= 0 && c < 4 && l >= 0 && l < 4 && l * 4 + c != from) can << l * 4 + c;
            }
            const int to = can[int(dice() % can.size())];
            std::swap(order[hole], order[to]), from = hole, hole = to;
        }
        done = false, since.start();
    }
    void draw(QPainter *p, const QRectF &r) override {
        p->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        const QRectF f = r.adjusted(7, 5, -7, -9), b = board(r);
        sheet(p, f, 6, .7);
        p->setPen(QPen(QColor(0x1b2027), 1)), p->setBrush(look::vertical(f, {{0, 0xff66707b}, {.16, 0xff3a424b}, {.17, 0xff242a31}, {1, 0xff3d4650}}));
        p->drawRoundedRect(f, 6, 6);
        p->setPen(QPen(QColor(255, 255, 255, 80), 1)), p->setBrush(Qt::NoBrush), p->drawRoundedRect(f.adjusted(1, 1, -1, -1), 5, 5);
        const qreal d = p->device()->devicePixelRatioF(), t = b.width() / 4;
        if (art.isNull()) {
            const auto l = QDir(QStringLiteral("/usr/share/heptane/wallpaper")).entryInfoList({"*.jpg"});
            const QString own = conf().readEntry("Picture", QString());
            QImage m = fitted(QFile::exists(own) ? own : l.isEmpty() ? QString() : l[std::max(0, conf().readEntry("Number", 0)) % l.size()].filePath(), (b.size() * d).toSize());
            art = QPixmap::fromImage(m);
        }
        QFont n = look::font(9, QFont::DemiBold);
        n.setPixelSize(12), p->setFont(n), p->setPen(QColor(0xe6f2ff));
        const int s = int((done ? took : since.isValid() ? since.elapsed() : 0) / 1000);
        p->drawText(QRectF(b.left() + 2, f.top() + 5, 60, 20), Qt::AlignVCenter, QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0')));
        for (int k = 0; k < 2; ++k) {
            const QRectF q(b.right() - 22 - k * 25, f.top() + 6, 22, 18);
            p->setPen(QPen(QColor(0, 0, 0, 120), 1)), p->setBrush(look::vertical(q, q.contains(pointer) ? look::Stops{{0, 0xffbfe6fb}, {1, 0xff5fb2e2}} : look::Stops{{0, 0xff8e99a5}, {1, 0xff525c67}}));
            p->drawRoundedRect(q, 3, 3);
            p->setPen(Qt::white), p->drawText(q, Qt::AlignCenter, k ? QStringLiteral("?") : QStringLiteral("\u21bb"));
        }
        p->fillRect(b.adjusted(-1, -1, 1, 1), QColor(0x0b0d10));
        if (hint || done || id.isEmpty()) {
            p->drawPixmap(b, art, art.rect());
            if (!id.isEmpty()) return;
        }
        for (int i = 0; i < 16; ++i) {
            const int v = order[i];
            if (v == 15) { if (id.isEmpty()) p->fillRect(QRectF(b.left() + 3 * t, b.top() + 3 * t, t, t), QColor(0x0b0d10)); continue; }
            const QRectF q(b.left() + i % 4 * t, b.top() + i / 4 * t, t, t);
            const qreal w = art.width() / 4.0;
            p->drawPixmap(q, art, QRectF(v % 4 * w, v / 4 * w, w, w));
            p->setPen(QPen(QColor(255, 255, 255, 110), 1)), p->drawLine(q.topLeft() + QPointF(.5, .5), q.topRight() + QPointF(-.5, .5)), p->drawLine(q.topLeft() + QPointF(.5, .5), q.bottomLeft() + QPointF(.5, -.5));
            p->setPen(QPen(QColor(0, 0, 0, 130), 1)), p->drawLine(q.bottomLeft() + QPointF(.5, -.5), q.bottomRight() + QPointF(-.5, -.5)), p->drawLine(q.topRight() + QPointF(-.5, .5), q.bottomRight() + QPointF(-.5, -.5));
        }
    }
    void click(QPoint q) override {
        const QRectF r{QPointF(), QSizeF(body())}, b = board(r);
        if (q.y() < b.top()) {
            if (q.x() > b.right() - 23) mix(), hint = false;
            else if (q.x() > b.right() - 48) hint = !hint;
            return update();
        }
        if (!b.contains(q) || hint || done) return hint = false, update();
        const int c = int((q.x() - b.left()) / (b.width() / 4)), l = int((q.y() - b.top()) / (b.width() / 4)), hole = int(std::find(order, order + 16, 15) - order);
        const int x = hole % 4, y = hole / 4;
        if (c != x && l != y) return;
        for (int at = hole; at != l * 4 + c;) {
            const int next = at + (l == y ? (c > x ? 1 : -1) : (l > y ? 4 : -4));
            std::swap(order[at], order[next]), at = next;
        }
        done = std::ranges::is_sorted(order);
        if (done) took = since.elapsed();
        update();
    }
    void showEvent(QShowEvent *) override { startTimer(1000); }
    void timerEvent(QTimerEvent *) override { if (!done) update(0, 0, width(), 32); }
    void options(QWidget *on) override {
        auto *l = new QVBoxLayout(on);
        auto *list = new QListWidget;
        list->setViewMode(QListView::IconMode), list->setIconSize({72, 72}), list->setMovement(QListView::Static), list->setSpacing(4), list->setFixedSize(280, 190);
        for (const auto &f : QDir(QStringLiteral("/usr/share/heptane/wallpaper")).entryInfoList({"*.jpg"})) (new QListWidgetItem(QPixmap::fromImage(fitted(f.filePath(), {72, 72})), {}, list))->setData(Qt::UserRole, f.filePath());
        auto *browse = new QPushButton(QStringLiteral("Browse..."));
        connect(browse, &QPushButton::clicked, on, [=] {
            const QString f = QFileDialog::getOpenFileName(on, QStringLiteral("Open"), QStandardPaths::writableLocation(QStandardPaths::PicturesLocation), QStringLiteral("Pictures (*.jpg *.jpeg *.png *.webp *.bmp)"));
            if (f.isEmpty()) return;
            auto *i = new QListWidgetItem(QPixmap::fromImage(fitted(f, {72, 72})), {}, list);
            i->setData(Qt::UserRole, f), list->setCurrentItem(i);
        });
        l->addWidget(new QLabel(QStringLiteral("Picture:"))), l->addWidget(list), l->addWidget(browse, 0, Qt::AlignRight);
        connect(static_cast<QDialog *>(on->window()), &QDialog::accepted, this, [=, this] {
            if (!list->currentItem()) return;
            conf().writeEntry("Picture", list->currentItem()->data(Qt::UserRole).toString()), conf().sync();
            art = {}, mix(), update();
        });
    }
};

class WeatherGadget : public Gadget {
public:
    using Gadget::Gadget;
    struct Day { QString name; int code; double high, low; };
    double now = 72;
    int code = 1;
    bool light = true, ready = false, failed = false;
    QList<Day> days;
    QHash<QString, QPixmap> art;
    QNetworkAccessManager net;

    static QString scene(int code, bool light) {
        const QString s = code >= 95 ? "storm" : (code >= 71 && code <= 77) || code == 85 || code == 86 ? "snow" : code >= 51 ? "rain" : code >= 45 ? "fog" : code == 3 ? "cloudy" : code == 2 ? "partly" : "clear";
        return s + (light ? "" : "-night");
    }
    static QString words(int c) {
        if (c == 0) return QStringLiteral("Clear");
        if (c == 1) return QStringLiteral("Mostly clear");
        if (c == 2) return QStringLiteral("Partly cloudy");
        if (c == 3) return QStringLiteral("Cloudy");
        if (c <= 48) return QStringLiteral("Fog");
        if (c <= 57) return QStringLiteral("Drizzle");
        if (c <= 67 || (c >= 80 && c <= 82)) return QStringLiteral("Rain");
        if (c <= 77 || c == 85 || c == 86) return QStringLiteral("Snow");
        return QStringLiteral("Thunderstorms");
    }
    QPixmap view(const QString &name, QSizeF s) {
        auto &m = art[QStringLiteral("%1 %2").arg(name).arg(s.width())];
        if (m.isNull()) m = look::picture(QStringLiteral("/usr/share/heptane/weather/%1.jpg").arg(name), s.toSize(), devicePixelRatioF());
        return m;
    }
    void showEvent(QShowEvent *) override { fetch(), startTimer(1800000); }
    void timerEvent(QTimerEvent *) override { fetch(); }
    void fetch() {
        const auto c = conf();
        if (c.readEntry("City", QString()).isEmpty()) return;
        QUrlQuery q;
        for (auto [k, v] : {std::pair{"latitude", c.readEntry("Lat", QString())}, {"longitude", c.readEntry("Lon", QString())}, {"current", QStringLiteral("temperature_2m,weather_code,is_day")}, {"daily", QStringLiteral("weather_code,temperature_2m_max,temperature_2m_min")},
                            {"timezone", QStringLiteral("auto")}, {"forecast_days", QStringLiteral("4")}, {"temperature_unit", c.readEntry("Fahrenheit", QLocale().measurementSystem() == QLocale::ImperialUSSystem) ? QStringLiteral("fahrenheit") : QStringLiteral("celsius")}})
            q.addQueryItem(QLatin1String(k), v);
        QUrl u(QStringLiteral("https://api.open-meteo.com/v1/forecast"));
        u.setQuery(q);
        auto *r = net.get(QNetworkRequest(u));
        connect(r, &QNetworkReply::finished, this, [this, r] {
            r->deleteLater();
            const auto o = QJsonDocument::fromJson(r->readAll()).object();
            const auto n = o["current"].toObject(), d = o["daily"].toObject();
            failed = n.isEmpty();
            if (failed) return QTimer::singleShot(60000, this, [this] { fetch(); }), update();
            now = n["temperature_2m"].toDouble(), code = n["weather_code"].toInt(), light = n["is_day"].toInt();
            days.clear();
            for (int i = 0; i < d["time"].toArray().size(); ++i)
                days << Day{i ? QLocale().dayName(QDate::fromString(d["time"][i].toString(), Qt::ISODate).dayOfWeek()) : QStringLiteral("Today"), d["weather_code"][i].toInt(), d["temperature_2m_max"][i].toDouble(), d["temperature_2m_min"][i].toDouble()};
            ready = true;
            update();
        });
    }
    static void put(QPainter *p, const QRectF &r, int flags, const QString &t, int px, QFont::Weight w = QFont::Normal) {
        QFont f = look::font(9, w);
        f.setPixelSize(px), p->setFont(f);
        p->setPen(QColor(0, 0, 0, 150)), p->drawText(r.translated(.6, 1.2), flags, t);
        p->setPen(Qt::white), p->drawText(r, flags, t);
    }
    void draw(QPainter *p, const QRectF &b) override {
        p->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        const QRectF r = b.adjusted(8, 6, -8, -10);
        sheet(p, r, 7, .65);
        QPainterPath clip;
        clip.addRoundedRect(r, 7, 7);
        p->save(), p->setClipPath(clip);
        p->drawPixmap(r.toRect(), view(id.isEmpty() ? QStringLiteral("partly") : scene(code, light), r.size()));
        const QString city = conf().readEntry("City", QString());
        const bool show = ready || id.isEmpty();
        const auto deg = [](double v) { return QStringLiteral("%1\u00b0").arg(qRound(v)); };
        if (!show) put(p, r.adjusted(8, 0, -8, 0), Qt::AlignCenter | Qt::TextWordWrap, city.isEmpty() ? QStringLiteral("Select location") : failed ? QStringLiteral("Cannot connect to service") : QStringLiteral("Getting data..."), 13);
        else if (!large) {
            put(p, r.adjusted(8, 4, -9, 0), Qt::AlignRight | Qt::AlignTop, deg(now), 32, QFont::Light);
            put(p, r.adjusted(9, 0, -9, -5), Qt::AlignRight | Qt::AlignBottom, p->fontMetrics().elidedText(id.isEmpty() ? QStringLiteral("London") : city, Qt::ElideRight, int(r.width()) - 18), 12);
        } else {
            put(p, r.adjusted(12, 6, -12, 0), Qt::AlignRight | Qt::AlignTop, deg(now), 50, QFont::Light);
            put(p, r.adjusted(12, 64, -12, 0), Qt::AlignRight | Qt::AlignTop, words(code), 13);
            put(p, r.adjusted(12, 81, -12, 0), Qt::AlignRight | Qt::AlignTop, city, 13, QFont::DemiBold);
            if (!days.isEmpty()) put(p, r.adjusted(12, 98, -12, 0), Qt::AlignRight | Qt::AlignTop, QStringLiteral("%1 - %2").arg(deg(days[0].high), deg(days[0].low)), 13);
            const QRectF low(r.left(), r.bottom() - 70, r.width(), 70);
            p->fillRect(low, QColor(0, 0, 0, 92)), p->fillRect(QRectF(low.left(), low.top(), low.width(), 1), QColor(255, 255, 255, 60));
            for (int i = 1; i < std::min<int>(4, days.size()); ++i) {
                const QRectF c(low.left() + (i - 1) * low.width() / 3, low.top(), low.width() / 3, low.height()), t(c.left() + 9, c.top() + 24, 34, 38);
                put(p, c.adjusted(9, 4, 0, 0), Qt::AlignLeft | Qt::AlignTop, days[i].name, 12);
                QPainterPath e;
                e.addRoundedRect(t, 3, 3);
                p->save(), p->setClipPath(e, Qt::IntersectClip), p->drawPixmap(t.toRect(), view(scene(days[i].code, true), t.size())), p->restore();
                p->setPen(QPen(QColor(255, 255, 255, 110), 1)), p->setBrush(Qt::NoBrush), p->drawPath(e);
                put(p, c.adjusted(50, 24, 0, 0), Qt::AlignLeft | Qt::AlignTop, deg(days[i].high), 14, QFont::DemiBold);
                put(p, c.adjusted(50, 43, 0, 0), Qt::AlignLeft | Qt::AlignTop, deg(days[i].low), 13);
            }
        }
        QPainterPath g(r.topLeft());
        g.lineTo(r.topRight()), g.lineTo(r.right(), r.top() + 14), g.quadTo(r.center().x(), r.top() + 26, r.left(), r.top() + 24), g.closeSubpath();
        p->fillPath(g, QColor(255, 255, 255, 38));
        p->restore();
        p->setPen(QPen(QColor(0, 0, 0, 150), 1)), p->setBrush(Qt::NoBrush), p->drawPath(clip);
        p->setPen(QPen(QColor(255, 255, 255, 100), 1)), p->drawRoundedRect(r.adjusted(1, 1, -1, -1), 6, 6);
    }
    void click(QPoint) override { if (conf().readEntry("City", QString()).isEmpty()) openOptions(); }
    void options(QWidget *on) override {
        auto *l = new QVBoxLayout(on);
        auto *box = new QLineEdit;
        box->setPlaceholderText(QStringLiteral("Search for a city")), box->setClearButtonEnabled(true);
        auto *list = new QListWidget;
        list->setFixedSize(270, 120);
        const auto c = conf();
        if (const QString city = c.readEntry("City", QString()); !city.isEmpty()) {
            auto *i = new QListWidgetItem(city, list);
            i->setData(Qt::UserRole, QStringList{city, c.readEntry("Lat", QString()), c.readEntry("Lon", QString())}), list->setCurrentItem(i);
        }
        auto *f = new QRadioButton(QStringLiteral("Fahrenheit")), *k = new QRadioButton(QStringLiteral("Celsius"));
        (c.readEntry("Fahrenheit", QLocale().measurementSystem() == QLocale::ImperialUSSystem) ? f : k)->setChecked(true);
        l->addWidget(new QLabel(QStringLiteral("Select current location:"))), l->addWidget(box), l->addWidget(list), l->addWidget(new QLabel(QStringLiteral("Show temperature in:"))), l->addWidget(f), l->addWidget(k);
        auto *wait = new QTimer(on);
        wait->setSingleShot(true), wait->setInterval(350);
        connect(box, &QLineEdit::textEdited, wait, qOverload<>(&QTimer::start));
        connect(wait, &QTimer::timeout, on, [=, this] {
            if (box->text().trimmed().size() < 2) return;
            QUrl u(QStringLiteral("https://geocoding-api.open-meteo.com/v1/search"));
            QUrlQuery q;
            q.addQueryItem(QStringLiteral("name"), QString::fromUtf8(QUrl::toPercentEncoding(box->text().trimmed()))), q.addQueryItem(QStringLiteral("count"), QStringLiteral("8"));
            u.setQuery(q);
            auto *r = net.get(QNetworkRequest(u));
            connect(r, &QNetworkReply::finished, on, [=] {
                r->deleteLater();
                list->clear();
                for (const auto &e : QJsonDocument::fromJson(r->readAll())["results"].toArray()) {
                    const auto v = e.toObject();
                    QStringList where{v["name"].toString(), v["admin1"].toString(), v["country"].toString()};
                    where.removeAll(QString()), where.removeDuplicates();
                    (new QListWidgetItem(where.join(QStringLiteral(", ")), list))->setData(Qt::UserRole, QStringList{v["name"].toString(), QString::number(v["latitude"].toDouble()), QString::number(v["longitude"].toDouble())});
                }
                list->setCurrentRow(0);
            });
        });
        connect(static_cast<QDialog *>(on->window()), &QDialog::accepted, this, [=, this] {
            auto c = conf();
            if (auto *i = list->currentItem()) {
                const auto v = i->data(Qt::UserRole).toStringList();
                c.writeEntry("City", v[0]), c.writeEntry("Lat", v[1]), c.writeEntry("Lon", v[2]);
            }
            c.writeEntry("Fahrenheit", f->isChecked()), c.sync();
            ready = failed = false, fetch(), update();
        });
    }
};

Gadget *Gadget::make(const QString &kind, const QString &id) {
    if (kind == u"clock") return new ClockGadget(kind, id);
    if (kind == u"calendar") return new CalendarGadget(kind, id);
    if (kind == u"cpu") return new MeterGadget(kind, id);
    if (kind == u"slides") return new SlideGadget(kind, id);
    if (kind == u"puzzle") return new PuzzleGadget(kind, id);
    if (kind == u"weather") return new WeatherGadget(kind, id);
    return nullptr;
}

QPixmap Gadget::portrait(const QString &kind, int size, qreal dpr) {
    const std::unique_ptr<Gadget> g(make(kind, {}));
    const qreal k = size / qreal(std::max(g->body().width(), g->body().height()));
    QPixmap m(QSize(size, size) * dpr);
    m.setDevicePixelRatio(dpr), m.fill(Qt::transparent);
    QPainter p(&m);
    p.translate((size - g->body().width() * k) / 2, (size - g->body().height() * k) / 2), p.scale(k, k);
    g->draw(&p, QRectF(QPointF(), QSizeF(g->body())));
    return m;
}

Gadget::Gadget(const QString &kind, const QString &id) : kind(kind), id(id) {
    for (const auto &k : kinds()) if (kind == QLatin1String(k.id)) spec = &k;
    if (id.isEmpty()) return;
    large = conf().readEntry("Large", false) && spec->large.isValid();
    at = conf().readEntry("At", QPoint(40, 40)), top = conf().readEntry("Top", false);
    setAttribute(Qt::WA_TranslucentBackground), setMouseTracking(true);
    setWindowFlag(Qt::FramelessWindowHint);
    setWindowTitle(QLatin1String(spec->name));
    setFixedSize(body() + QSize(Strip, 0));
    winId();
    windowHandle()->setMask(QRect(QPoint(), body()));
    auto *l = Layer::get(windowHandle());
    l->setAnchors({Layer::AnchorTop, Layer::AnchorLeft}), l->setExclusiveZone(-1), l->setScope(QStringLiteral("gadget"));
    l->setKeyboardInteractivity(Layer::KeyboardInteractivityNone), l->setActivateOnShow(false);
    front(false), place();
}

QSize Gadget::body() const { return large ? spec->large : spec->small; }

void Gadget::place() {
    const QSize s = screen()->size();
    at = {std::clamp(at.x(), 0, std::max(0, s.width() - width())), std::clamp(at.y(), 0, std::max(0, s.height() - height()))};
    Layer::get(windowHandle())->setMargins({at.x(), at.y(), 0, 0});
}

void Gadget::front(bool on) { Layer::get(windowHandle())->setLayer(top ? Layer::LayerTop : on ? Layer::LayerTop : Layer::LayerBottom), update(); }

class Carry : public QWidget {
public:
    QPixmap pic;
    QPoint at;
    Carry(const QPixmap &pic, QPoint at, QScreen *on) : pic(pic), at(at) {
        setAttribute(Qt::WA_TranslucentBackground);
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowTransparentForInput);
        setScreen(on), winId();
        auto *l = Layer::get(windowHandle());
        l->setLayer(Layer::LayerTop), l->setAnchors({Layer::AnchorTop, Layer::AnchorBottom, Layer::AnchorLeft, Layer::AnchorRight}), l->setExclusiveZone(-1);
        l->setKeyboardInteractivity(Layer::KeyboardInteractivityNone), l->setActivateOnShow(false);
        show();
    }
    void to(QPoint p) {
        const QRect r = area();
        at = p, update(r | area());
    }

private:
    QRect area() const { return {at, pic.deviceIndependentSize().toSize()}; }
    void paintEvent(QPaintEvent *) override { QPainter(this).drawPixmap(at, pic); }
};

static QPointer<Carry> carry;

static QList<int> tools(const Kind *k) {
    QList<int> l{1};
    if (k->large.isValid()) l << 2;
    if (k->options) l << 3;
    return l << 4;
}

int Gadget::part(QPoint p) const {
    if (p.x() < body().width()) return 0;
    const int i = (p.y() - 7) / 19;
    return p.y() < 7 ? 0 : tools(spec).value(i);
}

void Gadget::paintEvent(QPaintEvent *) {
    if (moving && carry && carry->isVisible()) return;
    QPainter p(this);
    const int o = conf().readEntry("Opacity", 100);
    if (o < 100 && !inside) {
        QPixmap m(body() * devicePixelRatioF());
        m.setDevicePixelRatio(devicePixelRatioF()), m.fill(Qt::transparent);
        QPainter q(&m);
        draw(&q, QRectF(QPointF(), QSizeF(body())));
        q.end();
        p.setOpacity(o / 100.0), p.drawPixmap(0, 0, m);
        return;
    }
    p.save(), draw(&p, QRectF(QPointF(), QSizeF(body()))), p.restore();
    if (!inside) return;
    const auto l = tools(spec);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF s(body().width() + 1.5, 5.5, 21, l.size() * 19 + 6);
    p.setPen(QPen(QColor(40, 50, 60, 150), 1)), p.setBrush(QColor(236, 242, 248, 205)), p.drawRoundedRect(s, 3, 3);
    p.setPen(QPen(QColor(255, 255, 255, 180), 1)), p.setBrush(Qt::NoBrush), p.drawRoundedRect(s.adjusted(1, 1, -1, -1), 2, 2);
    for (int i = 0; i < l.size(); ++i) {
        const QRectF b(s.left() + 2.5, 8 + i * 19, 16, 17);
        const QPointF c = b.center();
        if (hot == l[i] && l[i] != 4) p.setPen(QPen(l[i] == 1 ? QColor(0x7d1a10) : QColor(0x3c7fb1), 1)), p.setBrush(look::vertical(b, l[i] == 1 ? look::Stops{{0, 0xfff0a595}, {.5, 0xffd9573f}, {1, 0xffc53b20}} : look::Stops{{0, 0xffeaf6fd}, {.5, 0xffbee6fd}, {1, 0xffa7d9f5}})), p.drawRoundedRect(b, 2, 2);
        const QColor ink = hot == l[i] && l[i] == 1 ? QColor(Qt::white) : QColor(0x3f4a55);
        p.setPen(QPen(ink, 1.8, Qt::SolidLine, Qt::RoundCap)), p.setBrush(Qt::NoBrush);
        if (l[i] == 1) p.drawLine(c + QPointF(-3, -3), c + QPointF(3, 3)), p.drawLine(c + QPointF(3, -3), c + QPointF(-3, 3));
        if (l[i] == 2) p.setPen(QPen(ink, 1.3)), p.drawRect(square(c, 4.5)), p.drawLine(c + QPointF(-2, 2), c + QPointF(2, -2)), p.drawPolyline(large ? QPolygonF{c + QPointF(-2, -.4), c + QPointF(-2, 2), c + QPointF(.4, 2)} : QPolygonF{c + QPointF(-.4, -2), c + QPointF(2, -2), c + QPointF(2, .4)});
        if (l[i] == 3) p.setPen(QPen(ink, 2.4, Qt::SolidLine, Qt::RoundCap)), p.drawLine(c + QPointF(-3.6, 3.8), c + QPointF(1, -.8)), p.setPen(QPen(ink, 1.9, Qt::SolidLine, Qt::FlatCap)), p.drawArc(square(c + QPointF(2.6, -2.4), 2.6), 90 * 16, 270 * 16);
        if (l[i] == 4) for (int y = 0; y < 4; ++y) for (int x = 0; x < 3; ++x) p.fillRect(QRectF(c.x() - 4 + x * 3.4, c.y() - 5.4 + y * 3.4, 1.6, 1.6), ink);
    }
}

void Gadget::enterEvent(QEnterEvent *) { inside = true, windowHandle()->setMask(rect()), update(); }

void Gadget::leaveEvent(QEvent *) {
    if (QApplication::activePopupWidget() || moving) return;
    inside = false, hot = 0, pointer = {-1, -1};
    windowHandle()->setMask(QRect(QPoint(), body())), update();
}

void Gadget::mousePressEvent(QMouseEvent *e) { if (e->button() == Qt::LeftButton) grab = e->pos(); }

void Gadget::mouseMoveEvent(QMouseEvent *e) {
    pointer = e->pos();
    if (e->buttons() & Qt::LeftButton && grab.x() >= 0 && part(grab) % 4 == 0) {
        if (!moving && (e->pos() - grab).manhattanLength() > 5) {
            carry = new Carry(QWidget::grab(QRect(QPoint(), body())), at, screen());
            moving = true;
            QTimer::singleShot(30, this, qOverload<>(&QWidget::update));
        }
        if (moving && carry) carry->to(at + e->pos() - grab);
        return;
    }
    const int h = part(e->pos());
    if (h != hot) hot = h;
    update();
}

void Gadget::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton) return;
    if (std::exchange(moving, false)) {
        if (carry) at = carry->at, QTimer::singleShot(90, carry, &QObject::deleteLater);
        place(), conf().writeEntry("At", at), conf().sync();
        grab = {-1, -1};
        return update();
    }
    const int h = part(e->pos());
    if (h == part(grab)) {
        if (h == 1) return shut();
        if (h == 2) toggleSize();
        if (h == 3) openOptions();
        if (h == 0) click(e->pos());
    }
    grab = {-1, -1};
}

void Gadget::toggleSize() {
    large = !large;
    conf().writeEntry("Large", large), conf().sync();
    setFixedSize(body() + QSize(Strip, 0)), windowHandle()->setMask(rect());
    place(), resized(), update();
}

void Gadget::shut() { hide(), Q_EMIT closed(this); }

void Gadget::openOptions() {
    if (!spec->options) return;
    auto *d = new QDialog;
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setWindowTitle(QLatin1String(spec->name));
    auto *v = new QVBoxLayout(d);
    auto *page = new QWidget;
    v->addWidget(page);
    auto *b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    v->addWidget(b);
    connect(b, &QDialogButtonBox::accepted, d, &QDialog::accept), connect(b, &QDialogButtonBox::rejected, d, &QDialog::reject);
    connect(d, &QDialog::accepted, this, qOverload<>(&QWidget::update));
    options(page);
    v->setSizeConstraint(QLayout::SetFixedSize);
    d->show();
}

void Gadget::contextMenuEvent(QContextMenuEvent *e) {
    auto *m = new QMenu(this);
    m->addAction(QStringLiteral("Add gadgets..."), this, &Gadget::gallery);
    m->addSeparator();
    if (spec->large.isValid()) {
        auto *s = m->addMenu(QStringLiteral("Size"));
        for (bool b : {true, false}) {
            auto *a = s->addAction(b ? QStringLiteral("Large") : QStringLiteral("Small"), this, [=, this] { if (large != b) toggleSize(); });
            a->setCheckable(true), a->setChecked(large == b);
        }
    }
    auto *t = m->addAction(QStringLiteral("Always on top"), this, [this] { top = !top, conf().writeEntry("Top", top), conf().sync(), front(false); });
    t->setCheckable(true), t->setChecked(top);
    auto *o = m->addMenu(QStringLiteral("Opacity"));
    for (int v : {20, 40, 60, 80, 100}) {
        auto *a = o->addAction(QStringLiteral("%1%").arg(v), this, [=, this] { conf().writeEntry("Opacity", v), conf().sync(), update(); });
        a->setCheckable(true), a->setChecked(conf().readEntry("Opacity", 100) == v);
    }
    m->addSeparator();
    if (spec->options) m->addAction(QStringLiteral("Options"), this, &Gadget::openOptions), m->addSeparator();
    m->addAction(QStringLiteral("Close gadget"), this, &Gadget::shut);
    m->setAttribute(Qt::WA_DeleteOnClose);
    m->winId(), m->windowHandle()->setTransientParent(windowHandle());
    connect(m, &QMenu::aboutToHide, this, [this] { QTimer::singleShot(0, this, [this] { if (!underMouse()) leaveEvent(nullptr); }); });
    m->popup(mapToGlobal(e->pos()));
}
