#include "cards.h"
#include "scores.h"
#include <QtDBus>

#define gt(t) QCoreApplication::translate("Games", t)

struct Size { int wide, high, mines; };
static const Size sizes[]{{9, 9, 10}, {16, 16, 40}, {30, 16, 99}};

class Field : public QWidget {
    Q_OBJECT
public:
    Field() : conf(QStringLiteral("heptane"), QStringLiteral("minesweeper")) {
        setMouseTracking(true), setAttribute(Qt::WA_OpaquePaintEvent), setFocusPolicy(Qt::StrongFocus);
        clock.start();
        beat.setTimerType(Qt::PreciseTimer), beat.setInterval(16);
        connect(&beat, &QTimer::timeout, this, &Field::step);
        connect(&second, &QTimer::timeout, this, [this] { if (state == Live && window()->isActiveWindow() && isEnabled()) ++time, update(foot()); });
        second.start(1000);
    }

    enum State { Fresh, Live, Won, Lost } state = Fresh;
    QSettings conf;
    int time = 0, level = 0;
    Size s = sizes[0];

    QSize ideal() const { const int c = s.wide > 20 ? 30 : s.wide > 10 ? 32 : 42; return {s.wide * c + 64, s.high * c + 48 + 58}; }

    void start(bool same = false) {
        level = conf.value("level", 0).toInt();
        s = level < 3 ? sizes[std::max(0, level)] : Size{std::clamp(conf.value("wide", 9).toInt(), 9, 30), std::clamp(conf.value("high", 9).toInt(), 9, 24), 0};
        if (level > 2) s.mines = std::clamp(conf.value("mines", 10).toInt(), 10, (s.wide - 1) * (s.high - 1));
        const auto was = std::move(cells);
        cells.assign(s.wide * s.high, {});
        if (same && was.size() == cells.size()) { for (size_t i = 0; i < cells.size(); ++i) cells[i].mine = was[i].mine; count(); }
        ++game, laid = same, state = Fresh, time = 0, at = -1, pressed.clear(), boom.clear(), measure(), bake();
        born = clock.elapsed(), beat.start(), update();
    }

    QJsonObject save() const {
        QString m;
        for (const auto &c : cells) m += QChar(u'A' + c.mine + 2 * c.open + 4 * c.mark);
        return {{"level", level}, {"wide", s.wide}, {"high", s.high}, {"mines", s.mines}, {"time", time}, {"cells", m}};
    }
    bool load(const QJsonObject &o) {
        const Size z{o["wide"].toInt(), o["high"].toInt(), o["mines"].toInt()};
        const QString m = o["cells"].toString();
        if (z.wide < 9 || z.high < 9 || z.wide > 30 || z.high > 24 || m.size() != z.wide * z.high) return false;
        s = z, level = o["level"].toInt(), time = o["time"].toInt(), cells.assign(m.size(), {});
        for (int i = 0; i < m.size(); ++i) { const int v = m[i].unicode() - u'A'; cells[i].mine = v & 1, cells[i].open = v & 2, cells[i].mark = v >> 2 & 3; }
        laid = true, state = Live, count(), measure(), bake(), update();
        return true;
    }

    void hint() {
        if (state == Won || state == Lost) return;
        if (state == Fresh) return open(s.high / 2 * s.wide + s.wide / 2);
        QList<int> l;
        for (int i = 0; i < int(cells.size()); ++i) if (!cells[i].mine && !cells[i].open && std::ranges::any_of(around(i), [this](int k) { return cells[k].open; })) l << i;
        if (!l.isEmpty()) tip = l[QRandomGenerator::global()->bounded(l.size())], tipped = clock.elapsed(), beat.start();
    }

signals:
    void scored(bool won);
    void ended(bool won);

protected:
    void resizeEvent(QResizeEvent *) override { measure(), bake(); }

    void paintEvent(QPaintEvent *e) override {
        QPainter p(this);
        p.drawPixmap(0, 0, cloth);
        p.setRenderHint(QPainter::Antialiasing);
        const qint64 now = clock.elapsed();
        for (int i = 0; i < int(cells.size()); ++i) {
            const QRect b = rect(i);
            if (!e->region().intersects(b)) continue;
            const Cell &c = cells[i];
            const qreal fade = c.t0 ? std::clamp((now - c.t0) / 170., 0., 1.) : 1;
            const bool down = pressed.contains(i) && !c.open && !c.mark;
            if (c.open || down || fade < 1) floor(&p, b, i);
            if (c.open && c.near) number(&p, b, c.near);
            if (!c.open || fade < 1) {
                const qreal in = born ? std::clamp((now - born - (i % s.wide + i / s.wide) * 9) / 190., 0., 1.) : 1;
                p.save();
                p.setOpacity(c.open ? 1 - fade : down ? .25 : in);
                if (c.open || in < 1) { const qreal k = c.open ? 1 - .25 * fade : .7 + .3 * in; p.translate(b.center()), p.scale(k, k), p.translate(-b.center()); }
                tile(&p, b, i);
                p.restore();
                if (c.mark == 1) flag(&p, b);
                if (c.mark == 2) question(&p, b);
            }
            if (state == Lost && c.shown) {
                if (c.mine) floor(&p, b, i, c.hit), mine(&p, b);
                else if (c.mark == 1) p.setPen(QPen(QColor(0xd61a1a), std::max(2., b.width() * .09), Qt::SolidLine, Qt::RoundCap)), p.drawLine(QLineF(b.left() + b.width() * .2, b.top() + b.height() * .2, b.right() - b.width() * .2, b.bottom() - b.height() * .2)), p.drawLine(QLineF(b.right() - b.width() * .2, b.top() + b.height() * .2, b.left() + b.width() * .2, b.bottom() - b.height() * .2));
            }
            if (tip == i) { const qreal k = .5 + .5 * std::sin((now - tipped) / 110.); p.setPen(QPen(QColor(255, 240, 120, int(255 * k)), 3)), p.setBrush(QColor(255, 240, 120, int(90 * k))), p.drawRoundedRect(QRectF(b).adjusted(2, 2, -2, -2), 3, 3); }
        }
        for (const auto &f : boom) {
            const qreal t = (now - f.t0) / 520.;
            if (t < 0 || t > 1) continue;
            const qreal r = cell * (.4 + 1.7 * std::sqrt(t));
            const QPointF c = QRectF(rect(f.i)).center();
            QRadialGradient g(c, r);
            g.setColorAt(0, QColor(255, 255, 225, int(250 * (1 - t)))), g.setColorAt(.35, QColor(255, 196, 60, int(230 * (1 - t)))), g.setColorAt(.7, QColor(230, 80, 20, int(150 * (1 - t)))), g.setColorAt(1, Qt::transparent);
            p.setPen(Qt::NoPen), p.setBrush(g), p.drawEllipse(c, r, r);
            p.setBrush(QColor(60, 40, 34, int(230 * (1 - t))));
            for (int k = 0; k < 9; ++k) { const qreal a = k * 2.4 + f.i, d = r * (.55 + .06 * (k * 7 % 9)); p.drawEllipse(c + QPointF(std::cos(a) * d, std::sin(a) * d + t * t * cell * .7), cell * .05, cell * .05); }
        }
        status(&p);
    }

    void mousePressEvent(QMouseEvent *e) override {
        const int i = hit(e->position());
        if (state == Won || state == Lost || i < 0) return;
        tip = -1;
        chord = (e->buttons() & Qt::LeftButton && e->buttons() & Qt::RightButton) || e->button() == Qt::MiddleButton;
        if (chord) return press(i);
        if (e->button() == Qt::RightButton && !cells[i].open) {
            auto &m = cells[i].mark;
            m = (m + 1) % (conf.value("question", true).toBool() ? 3 : 2);
            update(rect(i)), update(foot());
        }
        if (e->button() == Qt::LeftButton) press(i);
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        const int i = hit(e->position());
        if (std::exchange(at, i) != i) update(board);
        if (!pressed.isEmpty() || chord) press(i);
    }
    void leaveEvent(QEvent *) override { at = -1, update(board); }
    void mouseReleaseEvent(QMouseEvent *e) override {
        const int i = hit(e->position());
        const bool had = !pressed.isEmpty();
        pressed.clear(), update(board);
        if (state == Won || state == Lost || i < 0) return void(chord = false);
        if (chord) { if (!e->buttons()) chord = false; return spread(i); }
        if (e->button() == Qt::LeftButton && had && !cells[i].open && cells[i].mark != 1) open(i);
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override {
        const int i = hit(e->position());
        if (e->button() == Qt::LeftButton && i >= 0 && cells[i].open && state == Live) return spread(i);
        mousePressEvent(e);
    }
    void keyPressEvent(QKeyEvent *e) override {
        const int k = e->key();
        if (k == Qt::Key_Left || k == Qt::Key_Right || k == Qt::Key_Up || k == Qt::Key_Down) {
            int x = at < 0 ? s.wide / 2 : at % s.wide, y = at < 0 ? s.high / 2 : at / s.wide;
            x = std::clamp(x + (k == Qt::Key_Right) - (k == Qt::Key_Left), 0, s.wide - 1), y = std::clamp(y + (k == Qt::Key_Down) - (k == Qt::Key_Up), 0, s.high - 1);
            at = y * s.wide + x, update(board);
        } else if (at >= 0 && (state == Fresh || state == Live) && (k == Qt::Key_Space || k == Qt::Key_Return)) {
            if (e->modifiers() & Qt::ShiftModifier) { if (!cells[at].open) cells[at].mark = (cells[at].mark + 1) % (conf.value("question", true).toBool() ? 3 : 2); update(); }
            else if (cells[at].open) spread(at);
            else if (cells[at].mark != 1) open(at);
        } else QWidget::keyPressEvent(e);
    }

private:
    struct Cell { bool mine = false, open = false, shown = false, hit = false; int mark = 0, near = 0; qint64 t0 = 0; };
    struct Blast { int i; qint64 t0; bool rang = false; };

    QRect foot() const { return {0, height() - 48, width(), 48}; }
    QRect rect(int i) const { return {board.x() + i % s.wide * cell, board.y() + i / s.wide * cell, cell, cell}; }
    int hit(QPointF p) const { const QPoint q = p.toPoint() - board.topLeft(); return QRect(0, 0, board.width(), board.height()).contains(q) ? q.y() / cell * s.wide + q.x() / cell : -1; }
    QList<int> around(int i) const {
        QList<int> l;
        const int x = i % s.wide, y = i / s.wide;
        for (int b = std::max(0, y - 1); b <= std::min(s.high - 1, y + 1); ++b) for (int a = std::max(0, x - 1); a <= std::min(s.wide - 1, x + 1); ++a) if (a != x || b != y) l << b * s.wide + a;
        return l;
    }
    void count() { for (int i = 0; i < int(cells.size()); ++i) { cells[i].near = 0; if (!cells[i].mine) for (int k : around(i)) cells[i].near += cells[k].mine; } }
    void press(int i) {
        QList<int> l;
        if (i >= 0) { l << i; if (chord) l += around(i); }
        if (l != pressed) pressed = l, update(board);
    }

    void lay(int first) {
        QList<int> l, near = around(first);
        for (int i = 0; i < int(cells.size()); ++i) if (i != first && !near.contains(i)) l << i;
        std::ranges::shuffle(l, *QRandomGenerator::global()), std::ranges::shuffle(near, *QRandomGenerator::global());
        l += near;
        for (int i = 0; i < s.mines; ++i) cells[l[i]].mine = true;
        laid = true, count();
    }
    void open(int i) {
        if (!laid) lay(i);
        state = Live, born = 0;
        if (cells[i].mine) return lose(i);
        const qint64 now = clock.elapsed();
        QList<std::pair<int, int>> todo{{i, 0}};
        cells[i].open = true, cells[i].t0 = now;
        for (int k = 0; k < todo.size(); ++k) {
            const auto [c, d] = todo[k];
            cells[c].mark = 0;
            if (!cells[c].near) for (int n : around(c)) if (!cells[n].open && cells[n].mark != 1) cells[n].open = true, cells[n].t0 = now + (d + 1) * 16, todo << std::pair{n, d + 1};
        }
        beat.start(), update();
        if (std::ranges::all_of(cells, [](const Cell &c) { return c.open || c.mine; })) {
            for (auto &c : cells) if (c.mine) c.mark = 1;
            state = Won, finish(true, 900);
        }
    }
    void spread(int i) {
        if (!cells[i].open) return;
        const auto l = around(i);
        if (std::ranges::count_if(l, [this](int k) { return cells[k].mark == 1; }) != cells[i].near) return;
        for (int k : l) if (!cells[k].open && cells[k].mark != 1) { open(k); if (state != Live) return; }
    }
    void lose(int i) {
        state = Lost, cells[i].hit = true;
        QList<int> l;
        for (int k = 0; k < int(cells.size()); ++k) if (cells[k].mine && k != i && cells[k].mark != 1) l << k;
        auto far = [&](int k) { return std::hypot(k % s.wide - i % s.wide, k / s.wide - i / s.wide); };
        std::ranges::sort(l, {}, far), l.prepend(i);
        const qint64 now = clock.elapsed();
        const int gap = std::min(90, 1700 / int(l.size()));
        for (int k = 0; k < l.size(); ++k) boom << Blast{l[k], now + k * gap};
        for (auto &c : cells) if (c.mark == 1 && !c.mine) c.shown = true;
        beat.start(), update();
        finish(false, int(l.size()) * gap + 700);
    }
    void finish(bool won, int wait) {
        emit scored(won);
        QTimer::singleShot(wait, this, [this, won, g = game] { if (g == game) emit ended(won); });
    }

    void step() {
        const qint64 now = clock.elapsed();
        bool any = born && now - born < 200 + (s.wide + s.high) * 9 + 60;
        if (!any) born = 0;
        for (auto &c : cells) if (c.t0) { if (now - c.t0 > 190) c.t0 = 0; else any = true; }
        for (auto &f : boom) { if (now >= f.t0 && !f.rang) f.rang = true, cells[f.i].shown = true; any |= now - f.t0 < 540; }
        if (tip >= 0) { if (now - tipped > 1600) tip = -1; any = true; }
        update();
        if (!any) beat.stop();
    }

    void measure() {
        cell = std::max(12, std::min((width() - 48) / s.wide, (height() - 48 - 40) / s.high));
        board = QRect((width() - cell * s.wide) / 2, std::max(8, (height() - 48 - cell * s.high) / 2 + 2), cell * s.wide, cell * s.high);
    }
    void bake() {
        if (size().isEmpty()) return;
        const qreal dpr = devicePixelRatioF();
        cloth = QPixmap(size() * dpr), cloth.setDevicePixelRatio(dpr);
        QPainter p(&cloth);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), look::vertical(rect(), {{0, 0xffb9d8ee}, {.45, 0xff6fa3cf}, {1, 0xff24507f}}));
        QRadialGradient g(width() * .22, 0, std::hypot(width(), height()) * .8);
        g.setColorAt(0, QColor(255, 255, 255, 170)), g.setColorAt(.5, QColor(255, 255, 255, 30)), g.setColorAt(1, Qt::transparent), p.fillRect(rect(), g);
        QPainterPath wave;
        wave.moveTo(0, height() * .62), wave.cubicTo(width() * .3, height() * .42, width() * .6, height() * .86, width(), height() * .5), wave.lineTo(width(), height()), wave.lineTo(0, height()), wave.closeSubpath();
        p.fillPath(wave, look::vertical(rect(), {{0, 0x30ffffff}, {.6, 0x22ffffff}, {1, 0x00ffffff}}));
        const QPixmap sh = art::shadow(board.size() + QSize(8, 8), 9, .55, dpr);
        const QSizeF z = sh.deviceIndependentSize();
        p.drawPixmap(QRectF(board).center() - QPointF(z.width(), z.height()) / 2 + QPointF(1, 5), sh);
        const QRectF b = QRectF(board).adjusted(-5, -5, 5, 5);
        p.setPen(QPen(QColor(0x1b3f6b), 1)), p.setBrush(look::vertical(b, {{0, 0xffe9f4fb}, {.5, 0xff9fc0dc}, {1, 0xff567ea8}})), p.drawRoundedRect(b.adjusted(.5, .5, -.5, -.5), 4, 4);
        p.fillRect(board, QColor(0x3c5f8a));
    }
    using QWidget::rect;

    QColor light(int i) const {
        const qreal t = std::clamp((qreal(i % s.wide) / s.wide * .75 + qreal(i / s.wide) / s.high * 1.1) / 1.85, 0., 1.);
        auto mix = [](QColor a, QColor b, qreal k) { return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * k, a.greenF() + (b.greenF() - a.greenF()) * k, a.blueF() + (b.blueF() - a.blueF()) * k); };
        return t < .45 ? mix(0x9fd4f7, 0x3f8de0, t / .45) : mix(0x3f8de0, 0x1b3f9e, (t - .45) / .55);
    }
    void tile(QPainter *p, const QRect &r, int i) {
        const QColor c = i == at && (state == Fresh || state == Live) ? light(i).lighter(124) : light(i);
        const QRectF b = QRectF(r).adjusted(.5, .5, -.5, -.5);
        const qreal k = std::max(1.5, cell * .08);
        QLinearGradient g(b.topLeft(), b.bottomRight());
        g.setColorAt(0, c.lighter(128)), g.setColorAt(.48, c), g.setColorAt(1, c.darker(128));
        p->setPen(QPen(QColor(12, 30, 66, 210), 1)), p->setBrush(g), p->drawRoundedRect(b, k, k);
        QLinearGradient e(b.topLeft(), b.bottomRight());
        e.setColorAt(0, QColor(255, 255, 255, 225)), e.setColorAt(.4, QColor(255, 255, 255, 80)), e.setColorAt(.6, QColor(255, 255, 255, 20)), e.setColorAt(1, QColor(255, 255, 255, 60));
        p->setPen(QPen(e, std::max(1., cell / 28.))), p->setBrush(Qt::NoBrush), p->drawRoundedRect(b.adjusted(1.2, 1.2, -1.2, -1.2), k * .8, k * .8);
        QPainterPath gl;
        gl.moveTo(b.left() + 2, b.bottom() - b.height() * .32), gl.quadTo(b.center().x(), b.center().y() - b.height() * .02, b.right() - 2, b.top() + b.height() * .22), gl.lineTo(b.right() - 2, b.top() + 2), gl.lineTo(b.left() + 2, b.top() + 2), gl.closeSubpath();
        QLinearGradient w(b.topLeft(), b.center());
        w.setColorAt(0, QColor(255, 255, 255, 105)), w.setColorAt(1, QColor(255, 255, 255, 22)), p->fillPath(gl, w);
    }
    void floor(QPainter *p, const QRect &b, int i, bool red = false) {
        const QColor c = light(i);
        QLinearGradient g(b.topLeft(), b.bottomRight());
        const QColor a = red ? QColor(0xf49a86) : QColor::fromRgbF(.80 + c.redF() * .18, .84 + c.greenF() * .15, .90 + c.blueF() * .09);
        g.setColorAt(0, a.darker(107)), g.setColorAt(.35, a), g.setColorAt(1, a.lighter(103));
        p->fillRect(b, g);
        p->fillRect(b.left(), b.top(), b.width(), 1, QColor(40, 66, 110, 95)), p->fillRect(b.left(), b.top(), 1, b.height(), QColor(40, 66, 110, 95)), p->fillRect(b.left() + 1, b.top() + 1, b.width() - 1, 1, QColor(40, 66, 110, 30)), p->fillRect(b.left() + 1, b.top() + 1, 1, b.height() - 1, QColor(40, 66, 110, 30));
        if (i == at && cells[i].open && state == Live) p->fillRect(b.adjusted(1, 1, 0, 0), QColor(255, 255, 255, 110));
    }
    void number(QPainter *p, const QRect &b, int n) {
        static const QRgb ink[]{0, 0xff3a50b8, 0xff1d6b12, 0xffa80d12, 0xff0b0c80, 0xff7a0a06, 0xff0c7a80, 0xff9c0a1c, 0xff7c0a14};
        QFont f = look::font(9);
        f.setPixelSize(std::max(9, int(cell * .66))), f.setWeight(QFont::DemiBold), p->setFont(f);
        p->setPen(QColor(255, 255, 255, 170)), p->drawText(b.translated(1, 1), Qt::AlignCenter, QString::number(n)), p->setPen(QColor(ink[n])), p->drawText(b, Qt::AlignCenter, QString::number(n));
    }
    static void flag(QPainter *p, const QRect &b) {
        p->save(), p->translate(b.topLeft()), p->scale(b.width() / 32., b.height() / 32.);
        p->setPen(Qt::NoPen), p->setBrush(QColor(0, 0, 0, 70)), p->drawEllipse(QPointF(17, 26.4), 8, 2.1);
        p->setBrush(look::vertical(QRectF(9, 23, 14, 4), {{0, 0xfff3f6f9}, {1, 0xff77828f}})), p->drawRoundedRect(QRectF(9.5, 23.4, 13, 3), 1.3, 1.3);
        QLinearGradient m(14.4, 0, 16.6, 0);
        m.setColorAt(0, QColor(0xffffff)), m.setColorAt(1, QColor(0x8792a0)), p->setBrush(m), p->drawRoundedRect(QRectF(14.4, 5, 2.2, 19.4), 1, 1);
        QPainterPath f;
        f.moveTo(15, 5.6), f.cubicTo(11, 3.8, 9, 7.6, 4.4, 6.4), f.lineTo(4.4, 14.4), f.cubicTo(9, 15.8, 11, 12, 15, 14), f.closeSubpath();
        QLinearGradient g(4, 5, 14, 15);
        g.setColorAt(0, QColor(0xff6a55)), g.setColorAt(.5, QColor(0xe0201a)), g.setColorAt(1, QColor(0x9a0b0b));
        p->setBrush(g), p->setPen(QPen(QColor(90, 0, 0, 170), .7)), p->drawPath(f), p->restore();
    }
    static void question(QPainter *p, const QRect &b) {
        QFont f = look::font(9);
        f.setPixelSize(std::max(9, int(b.width() * .62))), f.setBold(true), p->setFont(f);
        p->setPen(QColor(0, 0, 0, 130)), p->drawText(b.translated(1, 1), Qt::AlignCenter, QStringLiteral("?")), p->setPen(Qt::white), p->drawText(b, Qt::AlignCenter, QStringLiteral("?"));
    }
    static void mine(QPainter *p, const QRectF &b) {
        p->save(), p->translate(b.center()), p->scale(b.width() / 32., b.width() / 32.);
        p->setPen(Qt::NoPen), p->setBrush(QColor(0, 0, 0, 60)), p->drawEllipse(QPointF(.8, 10.4), 8.6, 2.4);
        for (int k = 0; k < 8; ++k) {
            p->save(), p->rotate(k * 45);
            p->setBrush(QColor(0x23262d)), p->drawRoundedRect(QRectF(-1.5, -12.4, 3, 7), 1.2, 1.2), p->setBrush(QColor(0x8f98a6)), p->drawEllipse(QPointF(0, -11.7), 1.25, 1.1), p->restore();
        }
        QRadialGradient g(QPointF(-3, -3.6), 13);
        g.setColorAt(0, QColor(0xa9b2c0)), g.setColorAt(.22, QColor(0x5a616e)), g.setColorAt(.6, QColor(0x23262d)), g.setColorAt(1, QColor(0x08090b));
        p->setBrush(g), p->drawEllipse(QPointF(), 8.6, 8.6);
        QRadialGradient h(QPointF(-3, -4), 3.4);
        h.setColorAt(0, QColor(255, 255, 255, 240)), h.setColorAt(1, Qt::transparent), p->setBrush(h), p->drawEllipse(QPointF(-3, -4), 3.4, 2.6), p->restore();
    }
    static void watch(QPainter *p, QPointF c) {
        p->setPen(QPen(QColor(0x3d4654), 1)), p->setBrush(look::vertical(QRectF(c - QPointF(12, 12), QSizeF(24, 24)), {{0, 0xfff7f9fb}, {1, 0xff7e8b9b}})), p->drawEllipse(c, 12, 12);
        QRadialGradient g(c - QPointF(2, 3), 12);
        g.setColorAt(0, Qt::white), g.setColorAt(1, QColor(0xcfdeec)), p->setPen(QPen(QColor(60, 80, 110, 120), 1)), p->setBrush(g), p->drawEllipse(c, 9, 9);
        p->setPen(QPen(QColor(0x2a3442), 1.6, Qt::SolidLine, Qt::RoundCap)), p->drawLine(c, c + QPointF(0, -6)), p->drawLine(c, c + QPointF(4, 2));
    }
    void status(QPainter *p) {
        int left = s.mines;
        for (const auto &c : cells) left -= c.mark == 1;
        QFont f = look::font(12);
        const int y = height() - 26, mid = width() / 2, off = std::min(width() / 4, 150);
        for (int k : {0, 1}) {
            const QRectF b(k ? mid + off - 74 : mid - off - 16, y - 13, 90, 26);
            p->setPen(QPen(QColor(8, 28, 58, 210), 1)), p->setBrush(look::vertical(b, {{0, 0xff143560}, {.5, 0xff1c4a80}, {1, 0xff2a639f}})), p->drawRoundedRect(b.adjusted(.5, .5, -.5, -.5), 4, 4);
            p->setPen(QPen(QColor(255, 255, 255, 60), 1)), p->setBrush(Qt::NoBrush), p->drawRoundedRect(b.adjusted(1.5, 1.5, -1.5, -1.5), 3, 3);
            p->setFont(f), p->setPen(Qt::white), p->drawText(k ? b.adjusted(4, 0, -28, 0) : b.adjusted(28, 0, -4, 0), Qt::AlignCenter, QString::number(k ? left : time));
        }
        watch(p, QPointF(mid - off - 14, y)), mine(p, QRectF(mid + off, y - 17, 34, 34));
    }

    std::vector<Cell> cells;
    QList<int> pressed;
    QList<Blast> boom;
    QRect board;
    QPixmap cloth;
    QElapsedTimer clock;
    QTimer beat, second;
    qint64 born = 0, tipped = 0;
    int cell = 30, at = -1, tip = -1, game = 0;
    bool laid = false, chord = false;
};

class Mines : public QMainWindow {
    Q_OBJECT
public:
    Mines() : t(new Field) {
        setAttribute(Qt::WA_DeleteOnClose), setWindowTitle(gt("Minesweeper")), setCentralWidget(t), setMinimumSize(300, 330);
        auto *g = menuBar()->addMenu(gt("&Game"));
        g->addAction(gt("&New Game"), Qt::Key_F2, this, [this] { if (leave()) t->start(); });
        g->addSeparator();
        g->addAction(gt("&Hint"), Qt::Key_H, t, &Field::hint);
        g->addSeparator();
        g->addAction(gt("&Statistics"), Qt::Key_F4, this, [this] { scores::show(this, QStringLiteral("mines"), gt("Minesweeper"), {gt("Beginner"), gt("Intermediate"), gt("Advanced")}, std::min(t->level, 2), true); });
        g->addAction(gt("&Options"), Qt::Key_F5, this, &Mines::options);
        g->addSeparator();
        g->addAction(gt("E&xit"), this, &QWidget::close);
        auto *h = menuBar()->addMenu(gt("&Help"));
        h->addAction(gt("&View Help"), Qt::Key_F1, this, [this] {
            look::Dialog d(gt("Minesweeper Help"), 430, this);
            d.head(gt("Rules and basics"));
            auto *l = d.say(gt("Uncover every empty square and avoid the mines. A number tells you how many mines are in the eight squares around it.\n\nRight-click a square to mark it with a flag. Double-click a number to uncover the squares around it once its mines are marked. Press H for a hint."));
            l->setWordWrap(true), l->setFixedWidth(388), d.foot->addStretch(1), d.button(gt("Close"), [&d] { d.accept(); })->setDefault(true), d.exec();
        });
        h->addSeparator();
        h->addAction(gt("&About Minesweeper"), this, [] { QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall("org.heptane.Shell", "/Shell", "org.heptane.Shell", "About")); });
        connect(t, &Field::scored, this, [this](bool won) { scores::add(key(), won, 0, t->time); });
        connect(t, &Field::ended, this, &Mines::ended);
        t->start(), resize(t->ideal() + QSize(0, 22));
        QTimer::singleShot(0, this, [this] {
            QFile f(file());
            if (!f.open(QIODevice::ReadOnly)) return;
            const auto o = QJsonDocument::fromJson(f.readAll()).object();
            f.close(), QFile::remove(file());
            if (t->conf.value("resume", false).toBool() || look::ask(this, gt("Saved Game Found"), gt("Do you want to continue your saved game?"), {{gt("&Continue"), QMessageBox::Yes}, {gt("Start a &new game"), QMessageBox::No}}) == QMessageBox::Yes) { if (t->load(o)) fit(); }
            else scores::add(key(), false);
        });
    }

protected:
    void closeEvent(QCloseEvent *e) override {
        if (t->state != Field::Live) return e->accept();
        const auto a = t->conf.value("keep", false).toBool() ? QMessageBox::Yes : look::ask(this, gt("Exit Game"), gt("What do you want to do with the game in progress?"), {{gt("&Save"), QMessageBox::Yes}, {gt("Do&n't Save"), QMessageBox::No}, {gt("Cancel"), QMessageBox::Cancel}});
        if (a == QMessageBox::Cancel) return e->ignore();
        if (a == QMessageBox::Yes) {
            QDir().mkpath(QFileInfo(file()).path());
            QSaveFile f(file());
            if (f.open(QIODevice::WriteOnly)) f.write(QJsonDocument(t->save()).toJson(QJsonDocument::Compact)), f.commit();
        } else scores::add(key(), false);
        e->accept();
    }

private:
    QString file() const { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/heptane-games/minesweeper.json"); }
    QString key() const { return QStringLiteral("mines") + QString::number(t->level); }
    void fit() { if (!isMaximized()) QTimer::singleShot(50, this, [this] { resize(t->ideal() + QSize(0, menuBar()->height())); }); }
    bool leave() {
        if (t->state != Field::Live) return true;
        if (look::ask(this, gt("New Game"), gt("What do you want to do with the game in progress?"), {{gt("&Quit and start a new game"), QMessageBox::Yes}, {gt("&Keep playing"), QMessageBox::No}}, gt("This counts as a loss in your statistics.")) != QMessageBox::Yes) return false;
        return scores::add(key(), false), true;
    }
    void ended(bool won) {
        if (won) return scores::won(this, key(), gt("Minesweeper"), 0, t->time, true) ? t->start() : void(close());
        look::Dialog d(gt("Game Lost"), 400, this);
        d.head(gt("Sorry, you lost this game. Better luck next time!")), d.say(gt("Time: %1 seconds").arg(t->time));
        int what = 0;
        d.foot->addStretch(1);
        d.button(gt("E&xit"), [&] { what = 2, d.accept(); }), d.button(gt("&Restart this game"), [&] { what = 1, d.accept(); }), d.button(gt("&Play again"), [&] { d.accept(); })->setDefault(true);
        d.exec();
        what == 2 ? void(close()) : t->start(what);
    }
    void options() {
        look::Dialog d(gt("Options"), 340, this);
        auto &c = t->conf;
        auto *b = new QGroupBox(gt("Difficulty"));
        auto *v = new QGridLayout(b);
        QList<QRadioButton *> l;
        const QStringList names{gt("&Beginner\n10 mines\n9 x 9 tile grid"), gt("&Intermediate\n40 mines\n16 x 16 tile grid"), gt("Ad&vanced\n99 mines\n16 x 30 tile grid"), gt("C&ustom")};
        for (int i = 0; i < 4; ++i) l << new QRadioButton(names[i]), l[i]->setChecked(i == t->level), v->addWidget(l[i], i < 3 ? i : 0, i / 3, 1, i < 3 ? 1 : 2);
        QList<QSpinBox *> n;
        auto *w = new QGridLayout;
        const std::tuple<QString, const char *, int, int, int> all[]{{gt("Height (9-24):"), "high", 9, 24, 9}, {gt("Width (9-30):"), "wide", 9, 30, 9}, {gt("Mines (10-668):"), "mines", 10, 668, 10}};
        for (const auto &[text, k, lo, hi, def] : all) { auto *s = new QSpinBox; s->setRange(lo, hi), s->setValue(c.value(k, def).toInt()), s->setEnabled(t->level == 3), connect(l[3], &QRadioButton::toggled, s, &QWidget::setEnabled), w->addWidget(new QLabel(text), int(n.size()), 0), w->addWidget(s, int(n.size()), 1), n << s; }
        v->addLayout(w, 1, 1, 2, 1), d.body->addWidget(b);
        QList<std::pair<QCheckBox *, QString>> checks;
        auto check = [&](const QString &t, const QString &k, bool on) { auto *x = new QCheckBox(t); x->setChecked(c.value(k, on).toBool()), d.body->addWidget(x), checks << std::pair{x, k}; };
        check(gt("Always &continue saved game"), "resume", false), check(gt("Always save game on &exit"), "keep", false), check(gt("Allow &question marks (on double right-click)"), "question", true);
        d.foot->addStretch(1);
        d.button(gt("OK"), [&d] { d.accept(); })->setDefault(true), d.button(gt("Cancel"), [&d] { d.reject(); });
        if (d.exec() != QDialog::Accepted) return;
        for (auto [x, k] : checks) c.setValue(k, x->isChecked());
        int level = 0;
        for (int i = 0; i < 4; ++i) if (l[i]->isChecked()) level = i;
        const bool same = level == t->level && (level < 3 || (n[0]->value() == t->s.high && n[1]->value() == t->s.wide && n[2]->value() == t->s.mines));
        if (same || !leave()) return;
        c.setValue("level", level), c.setValue("high", n[0]->value()), c.setValue("wide", n[1]->value()), c.setValue("mines", n[2]->value());
        t->start();
        fit();
    }

    Field *t;
};

QWidget *mines() { return new Mines; }

#include "mines.moc"
