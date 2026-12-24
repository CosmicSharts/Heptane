#include "cards.h"
#include "scores.h"
#include <QtDBus>
#include <ranges>

class Table : public QWidget {
    Q_OBJECT
public:
    explicit Table(Rules *r) : r(r), conf(QStringLiteral("heptane"), r->id) {
        r->setParent(this);
        setMouseTracking(true), setAttribute(Qt::WA_OpaquePaintEvent), setFocusPolicy(Qt::StrongFocus);
        deck = conf.value("deck", 0).toInt(), ground = conf.value("ground", 0).toInt();
        clock.start();
        settle.setSingleShot(true), settle.setInterval(120);
        connect(&settle, &QTimer::timeout, this, [this] { bake(), snap(), update(); });
        connect(&beat, &QTimer::timeout, this, &Table::step);
        beat.setTimerType(Qt::PreciseTimer), beat.setInterval(15);
        connect(&second, &QTimer::timeout, this, [this] { if (live && window()->isActiveWindow() && isEnabled()) ++time, update(bar()); });
        second.start(1000);
    }

    Rules *const r;
    QSettings conf;
    int time = 0;
    bool live = false;

    void start(quint32 number = 0) {
        r->number = number, r->deal(), begin();
        const QPointF from = r->s.piles[0].kind == Stock ? place(0, 0) : QPointF((width() - card.width()) / 2., height() + 20);
        fly.assign(r->s.cards.size(), {});
        const qint64 now = clock.elapsed();
        int n = 0;
        size_t deep = 0;
        for (const auto &p : r->s.piles) deep = std::max(deep, size_t(p.kind == Tab ? p.cards.size() : 0));
        for (int p = 0; p < r->s.piles.size(); ++p) if (r->s.piles[p].kind != Tab) for (int i = 0; i < r->s.piles[p].cards.size(); ++i) fly[r->s.piles[p].cards[i]].at = place(p, i);
        for (size_t k = 0; k < deep; ++k) for (int p = 0; p < r->s.piles.size(); ++p) {
            const auto &q = r->s.piles[p];
            if (q.kind != Tab || k >= size_t(q.cards.size())) continue;
            auto &f = fly[q.cards[k]];
            f.at = f.from = from, f.to = place(p, int(k)), f.t0 = now + (moving() ? n * 24 : 0), f.ms = moving() ? 230 : 0, f.z = n++, f.on = true, f.up = false;
            if (r->card(q.cards[k]).up) f.flip = f.t0 + f.ms - 40;
        }
        kick(), update();
    }

    void begin() { past.clear(), time = 0, live = false, over = false, told = false, trail = {}, hints.clear(), lit = {}, emit changed(); }

    void undo() {
        if (past.isEmpty() || over || !held.isEmpty()) return;
        r->s = past.takeLast(), lit = {}, hints.clear();
        glide(190), emit changed();
    }
    bool canUndo() const { return !past.isEmpty() && !over; }

    void hint() {
        if (over || !held.isEmpty()) return;
        if (hints.isEmpty()) hints = r->moves(), next = 0;
        if (hints.isEmpty()) return sad();
        lit = hints[next++ % hints.size()], phase = 0, update();
        QTimer::singleShot(650, this, [this] { phase = 1, update(); });
        QTimer::singleShot(1500, this, [this] { lit = {}, phase = 0, update(); });
    }

    void dress(int d, int g) { deck = d, ground = g, conf.setValue("deck", d), conf.setValue("ground", g), bake(), update(); }
    int deck, ground;

    bool sweep() {
        for (int p = 0; p < r->s.piles.size(); ++p) if (const int h = r->home(p); h >= 0) return play({p, 1, h}, true), true;
        return false;
    }

    QJsonObject save() const {
        QJsonArray piles, cards;
        for (const auto &p : r->s.piles) { QJsonArray a; for (int c : p.cards) a << c; piles << a; }
        for (const auto &c : r->s.cards) cards << c.suit * 100 + c.rank * 2 + c.up;
        return {{"piles", piles}, {"cards", cards}, {"score", r->s.score}, {"moves", r->s.moves}, {"passes", r->s.passes}, {"time", time}, {"level", r->level}, {"number", qint64(r->number)}};
    }
    bool load(const QJsonObject &o) {
        r->level = o["level"].toInt(), r->number = quint32(o["number"].toInteger(1)), r->deal();
        const auto piles = o["piles"].toArray(), cards = o["cards"].toArray();
        if (piles.size() != r->s.piles.size() || cards.size() != r->s.cards.size()) return false;
        for (int i = 0; i < cards.size(); ++i) { const int v = cards[i].toInt(); r->s.cards[i] = {v / 100, v % 100 / 2, bool(v & 1)}; }
        for (int i = 0; i < piles.size(); ++i) { r->s.piles[i].cards.clear(); for (const auto &c : piles[i].toArray()) r->s.piles[i].cards << std::clamp(c.toInt(), 0, int(cards.size()) - 1); }
        r->s.score = o["score"].toInt(), r->s.moves = o["moves"].toInt(), r->s.passes = o["passes"].toInt();
        begin(), time = o["time"].toInt(), live = true;
        fly.assign(r->s.cards.size(), {}), snap(), update();
        return true;
    }

signals:
    void changed();
    void solved();
    void won();
    void stuck();

protected:
    void resizeEvent(QResizeEvent *) override {
        measure();
        if (faces.isEmpty()) bake();
        else settle.start();
        snap();
    }

    void paintEvent(QPaintEvent *e) override {
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        if (!trail.isNull()) return p.drawPixmap(0, 0, trail), foot(&p);
        p.drawPixmap(0, 0, cloth);
        p.setRenderHint(QPainter::Antialiasing);
        for (int i = 0; i < r->s.piles.size(); ++i) {
            const auto &q = r->s.piles[i];
            if ((q.kind == Waste) || (q.y < 0) || !e->region().intersects(QRectF(place(i, 0), card).toAlignedRect())) continue;
            const QRectF b(place(i, 0), card);
            p.setPen(QPen(QColor(255, 255, 255, 52), 1.2)), p.setBrush(QColor(0, 0, 0, 34)), p.drawRoundedRect(b.adjusted(.5, .5, -.5, -.5), card.width() * .055, card.width() * .055);
            if (q.kind == Goal) p.save(), p.translate(b.center()), p.scale(card.width() * .36, card.width() * .36), p.setPen(Qt::NoPen), p.setBrush(QColor(255, 255, 255, 34)), p.drawPath(ace()), p.restore();
            if (q.kind == Stock) p.setPen(QPen(QColor(255, 255, 255, 60), card.width() * .05)), p.setBrush(Qt::NoBrush), p.drawEllipse(b.center(), card.width() * .24, card.width() * .24);
        }
        p.setRenderHint(QPainter::Antialiasing, false);
        QList<int> up;
        for (const auto &q : std::as_const(r->s.piles)) {
            const int skip = q.kind == Goal ? int(q.cards.size()) - 3 : 0;
            for (int k = 0; k < q.cards.size(); ++k) {
                const int c = q.cards[k];
                if (held.contains(c)) continue;
                if (fly[c].on) { up << c; continue; }
                if (k < skip || (q.kind == Stock && k % 3 && k + 1 < q.cards.size())) continue;
                const QRectF b(fly[c].at, card);
                if (e->region().intersects(b.adjusted(-8, -8, 8, 10).toAlignedRect())) one(&p, c, b.topLeft(), r->card(c).up, 1, false, q.kind != Stock || !k);
            }
        }
        glow(&p);
        std::ranges::sort(up, {}, [this](int c) { return fly[c].z; });
        for (int c : std::as_const(up)) one(&p, c, fly[c].at, fly[c].up, fly[c].thin, fly[c].t0 <= clock.elapsed());
        for (int c : std::as_const(held)) one(&p, c, fly[c].at, true, 1, true);
        foot(&p);
    }

    void mousePressEvent(QMouseEvent *e) override {
        if (!trail.isNull()) return finish();
        if (over || !held.isEmpty()) return;
        lit = {}, hints.clear();
        if (e->button() == Qt::RightButton) { while (sweep()); return; }
        if (e->button() != Qt::LeftButton) return;
        const auto [p, k] = hit(e->position());
        if (p < 0) return;
        if (r->s.piles[p].kind == Stock) return turn();
        if (k < 0 || !r->lift(p, k)) return;
        source = p, first = k, grab = e->position(), moved = false;
        held = r->s.piles[p].cards.mid(k);
        for (int c : std::as_const(held)) fly[c].on = false;
        grip.clear();
        for (int c : std::as_const(held)) grip << fly[c].at;
        update();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (held.isEmpty()) {
            const auto [p, k] = hit(e->position());
            setCursor(p >= 0 && !over && (r->s.piles[p].kind == Stock || (k >= 0 && r->lift(p, k))) ? Qt::PointingHandCursor : Qt::ArrowCursor);
            return;
        }
        const QPointF d = e->position() - grab;
        if (d.manhattanLength() > 5) moved = true;
        const QRect was = heldRect();
        for (int i = 0; i < held.size(); ++i) fly[held[i]].at = grip[i] + d;
        update(was | heldRect());
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (held.isEmpty() || e->button() != Qt::LeftButton) return;
        const auto l = std::exchange(held, {});
        for (int i = 0; i < l.size(); ++i) fly[l[i]].z = 1000 + i;
        int best = -1;
        qreal most = 0;
        const QRectF b(fly[l[0]].at, card);
        if (moved) for (int i = 0; i < r->s.piles.size(); ++i) {
            const auto &q = r->s.piles[i];
            if (i == source || !r->drop(source, first, i)) continue;
            QRectF t(place(i, std::max(0, int(q.cards.size()) - 1)), card);
            if (q.kind == Tab) t.setTop(place(i, 0).y());
            const QRectF x = t & b;
            if (const qreal a = x.width() * x.height(); a > most) most = a, best = i;
        }
        if (best >= 0) play({source, int(l.size()), best});
        else glide(moved ? 170 : 0);
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override {
        if (e->button() != Qt::LeftButton || over) return;
        const auto [p, k] = hit(e->position());
        if (p < 0) return;
        if (r->s.piles[p].kind == Stock) return turn();
        if (k != r->s.piles[p].cards.size() - 1) return;
        if (const int h = r->home(p); h >= 0) return play({p, 1, h});
        if (r->s.piles[p].kind == Tab) for (int i = 0; i < r->s.piles.size(); ++i) if (r->s.piles[i].kind == Cell && r->drop(p, k, i)) return play({p, 1, i});
    }

private:
    struct Fly { QPointF at, from, to; qint64 t0 = 0, flip = 0; int ms = 0, z = 0; bool on = false, up = true; qreal thin = 1; };

    static const QPainterPath &ace() {
        static const QPainterPath a = [] { QPainterPath t; QFont f(QStringLiteral("Liberation Serif")); f.setPixelSize(100), f.setBold(true), t.addText(0, 0, f, QStringLiteral("A")); const QRectF r = t.boundingRect(); return QTransform().scale(1 / r.height(), 1 / r.height()).translate(-r.center().x(), -r.center().y()).map(t); }();
        return a;
    }
    bool moving() const { return conf.value("animate", true).toBool(); }
    QRect bar() const { return {0, height() - 26, width(), 26}; }

    void measure() {
        const qreal w = std::min((width() - 36) / (r->wide + (r->wide - 1) * .16), (height() - 26 - 28) / (r->high * 1.43));
        card = {std::max(30, int(w)), std::max(43, int(w * 1.43))};
        gap = std::min(card.width() * .42, (width() - 36 - r->wide * card.width()) / std::max(1., r->wide - 1));
        left = (width() - r->wide * card.width() - (r->wide - 1) * gap) / 2;
    }
    void bake() {
        measure();
        const qreal dpr = devicePixelRatioF();
        faces.clear();
        for (int s = 0; s < 4; ++s) for (int k = 1; k < 14; ++k) faces << art::face(s, k, card, dpr);
        rear = art::back(deck, card, dpr), low = art::shadow(card, 2.2, .42, dpr), high = art::shadow(card, 8, .40, dpr);
        cloth = art::table(ground, size(), dpr);
    }

    QPointF place(int p, int k) const {
        const auto &q = r->s.piles[p];
        const qreal x = left + q.x * (card.width() + gap), y = q.y < 0 ? height() - 26 - 14 - card.height() : 16 + q.y * card.height();
        if (q.kind == Stock) return QPointF(x, y) + QPointF(.35, .35) * std::min(k / 3, 8);
        if (q.kind == Waste) return {x + (r->level ? std::max(0, k - std::max(0, int(q.cards.size()) - 3)) * card.width() * .24 : 0), y};
        if (q.kind != Tab) return {x, y};
        qreal all = 0, at = 0;
        for (int i = 0; i + 1 < q.cards.size(); ++i) { const qreal d = (r->card(q.cards[i]).up ? r->open : r->down) * card.height(); all += d; if (i < k) at += d; }
        const qreal room = height() - 26 - 10 - card.height() - y;
        return {x, y + (all > room ? at * room / all : at)};
    }

    void one(QPainter *p, int c, QPointF at, bool up, qreal thin = 1, bool lift = false, bool shade = true) {
        const auto &k = r->card(c);
        const QPixmap &m = up ? faces[k.suit * 13 + k.rank - 1] : rear;
        const QPixmap &s = lift ? high : low;
        const QSizeF z = s.deviceIndependentSize();
        const QPointF off = QPointF((card.width() - z.width()) / 2, (card.height() - z.height()) / 2) + (lift ? QPointF(4, 7) : QPointF(.6, 1.2));
        if (thin < .999) {
            const qreal w = card.width() * std::max(.02, thin), x = at.x() + (card.width() - w) / 2;
            p->drawPixmap(QRectF(x + off.x() * thin, at.y() + off.y(), z.width() * thin, z.height()), s, QRectF(s.rect()));
            return p->drawPixmap(QRectF(x, at.y(), w, card.height()), m, QRectF(m.rect()));
        }
        if (shade) p->drawPixmap(at + off, s);
        m.deviceIndependentSize().toSize() == card ? p->drawPixmap(at, m) : p->drawPixmap(QRectF(at, card), m, QRectF(m.rect()));
    }

    void glow(QPainter *p) {
        if (lit.from < 0) return;
        QRectF b;
        if (!phase || lit.stock) { const int n = int(r->s.piles[lit.from].cards.size()); b = QRectF(place(lit.from, std::max(0, n - std::max(1, lit.count))), card), b.setBottom(place(lit.from, std::max(0, n - 1)).y() + card.height()); }
        else b = QRectF(place(lit.to, std::max(0, int(r->s.piles[lit.to].cards.size()) - 1)), card);
        p->setRenderHint(QPainter::Antialiasing), p->setBrush(Qt::NoBrush);
        const qreal k = card.width() * .055;
        for (int i = 6; i; --i) p->setPen(QPen(QColor(120, 215, 255, 34), i * 2.4)), p->drawRoundedRect(b, k, k);
        p->setPen(QPen(QColor(0xc9f1ff), 2)), p->drawRoundedRect(b, k, k), p->setBrush(QColor(90, 190, 255, 50)), p->setPen(Qt::NoPen), p->drawRoundedRect(b, k, k);
        p->setRenderHint(QPainter::Antialiasing, false);
    }

    void foot(QPainter *p) {
        const QRect b = bar();
        p->fillRect(b, look::vertical(b, {{0, 0x70000000}, {.5, 0x90000000}, {1, 0xa0000000}})), p->fillRect(b.left(), b.top(), b.width(), 1, QColor(255, 255, 255, 40));
        p->setFont(look::font(9)), p->setPen(QColor(0, 0, 0, 160));
        const QString t = r->status(time);
        p->drawText(b.translated(1, 1), Qt::AlignCenter, t), p->setPen(QColor(0xf4f8f2)), p->drawText(b, Qt::AlignCenter, t);
    }

    std::pair<int, int> hit(QPointF at) const {
        for (int i = int(r->s.piles.size()) - 1; i >= 0; --i) {
            const auto &q = r->s.piles[i];
            for (int k = int(q.cards.size()) - 1; k >= 0; --k) if (QRectF(place(i, k), card).contains(at)) return {i, q.kind == Stock || q.kind == Goal || q.kind == Waste ? int(q.cards.size()) - 1 : k};
            if (q.kind == Stock && q.y >= 0 && QRectF(place(i, 0), card).contains(at)) return {i, -1};
        }
        return {-1, -1};
    }
    QRect heldRect() const { QRectF b; for (int c : held) b |= QRectF(fly[c].at, card); return b.adjusted(-22, -18, 26, 32).toAlignedRect(); }

    void snap() {
        if (r->s.cards.isEmpty()) return;
        beat.stop();
        for (int p = 0; p < r->s.piles.size(); ++p) for (int k = 0; k < r->s.piles[p].cards.size(); ++k) { const int c = r->s.piles[p].cards[k]; fly[c] = {}, fly[c].at = place(p, k), fly[c].up = r->card(c).up; }
    }

    void glide(int ms, int lag = 0) {
        if (!moving()) ms = 0, lag = 0;
        const qint64 now = clock.elapsed();
        int n = 0, z = 0;
        for (const auto &f : fly) if (f.on) z = std::max(z, f.z);
        for (int p = 0; p < r->s.piles.size(); ++p) for (int k = 0; k < r->s.piles[p].cards.size(); ++k) {
            const int c = r->s.piles[p].cards[k];
            auto &f = fly[c];
            const QPointF to = place(p, k);
            const bool up = r->card(c).up, busy = f.on;
            if (busy && f.to == to && (f.flip || f.up == up)) continue;
            if (!busy && f.at == to && f.up == up) continue;
            const bool far = QLineF(f.at, to).length() > 1;
            f.from = f.at, f.to = to, f.t0 = now + (far && lag ? lag * n++ : 0), f.ms = far ? ms : 0, f.on = true, f.z = std::max(f.z, z + 1 + k);
            f.flip = f.up == up ? 0 : ms ? (far ? f.t0 : f.t0 + 60) : 1;
        }
        kick(), update();
    }
    void kick() { if (!beat.isActive()) beat.start(), step(); }

    void step() {
        const qint64 now = clock.elapsed();
        bool any = false;
        QRegion dirty;
        for (int c = 0; c < int(fly.size()); ++c) {
            auto &f = fly[c];
            if (!f.on) continue;
            dirty += QRectF(f.at, card).adjusted(-20, -16, 24, 30).toAlignedRect();
            const qreal t = f.ms ? std::clamp((now - f.t0) / qreal(f.ms), 0., 1.) : 1, e = 1 - std::pow(1 - t, 3);
            f.at = f.from + (f.to - f.from) * e;
            bool flipped = true;
            if (f.flip) {
                constexpr qreal Turn = 200;
                const qreal u = f.flip == 1 ? 1 : std::clamp((now - f.flip) / Turn, 0., 1.);
                f.thin = std::abs(std::cos(u * M_PI)), flipped = u >= 1;
                if (u >= .5) f.up = r->card(c).up;
            }
            if (t >= 1 && flipped) f.on = false, f.at = f.to, f.up = r->card(c).up, f.thin = 1, f.flip = 0;
            else any = true;
            dirty += QRectF(f.at, card).adjusted(-20, -16, 24, 30).toAlignedRect();
        }
        update(dirty);
        if (any) return;
        beat.stop();
        if (over) return;
        if (r->won()) return over = true, live = false, emit changed(), emit solved(), fall();
        if (conf.value("auto", true).toBool() && r->id == u"freecell" && !past.isEmpty())
            for (int p = 0; p < r->s.piles.size(); ++p) if (const int h = r->home(p); h >= 0 && safe(p)) return play({p, 1, h}, true);
        if (!told && !past.isEmpty() && r->moves().isEmpty()) sad();
    }
    bool safe(int p) const {
        const Card c = r->top(p);
        int low[4]{};
        for (const auto &q : r->s.piles) if (q.kind == Goal && !q.cards.isEmpty()) low[r->card(q.cards.last()).suit] = r->card(q.cards.last()).rank;
        const int o = art::red(c.suit) ? 0 : 1;
        return c.rank <= 2 || c.rank <= std::min(low[o], low[o + 2]) + 1;
    }
    void sad() { told = true, QTimer::singleShot(0, this, &Table::stuck); }

    void play(const Move &m, bool chain = false) {
        past << r->s;
        if (past.size() > 2000) past.removeFirst();
        r->move(m), r->after(m), ++r->s.moves, live = true, hints.clear();
        int z = 2000;
        for (int c : r->s.piles[m.to].cards.mid(std::max(0, int(r->s.piles[m.to].cards.size()) - m.count))) fly[c].z = z++;
        glide(chain ? 210 : 160), emit changed();
    }
    void turn() {
        if (const QString t = r->refuse(); !t.isEmpty()) return void(QMessageBox::information(this, r->title, t));
        const State was = r->s;
        if (!r->stock()) return;
        past << was, ++r->s.moves, live = true;
        const bool back = r->id == u"solitaire" && r->s.piles[1].cards.isEmpty();
        for (const auto &p : std::as_const(r->s.piles)) for (int k = 0; k < p.cards.size(); ++k) fly[p.cards[k]].z = k;
        glide(back ? 220 : 180, back ? 0 : r->id == u"spider" ? 45 : 60), emit changed();
    }

    void fall() {
        if (!moving()) return emit won();
        const qreal dpr = devicePixelRatioF();
        trail = QPixmap(size() * dpr), trail.setDevicePixelRatio(dpr);
        QPainter(&trail).drawPixmap(0, 0, cloth);
        order.clear();
        QList<QList<int>> l;
        QPainter p(&trail);
        for (int i = 0; i < r->s.piles.size(); ++i) if (r->s.piles[i].kind == Goal) {
            l << r->s.piles[i].cards;
            for (int c : l.last()) if (l.last().size() > 12) one(&p, c, place(i, 0), true);
        }
        p.end();
        for (int k = 0; k < 13; ++k) for (auto &q : l) if (!q.isEmpty()) order << q.takeLast();
        body = {}, throwNext();
        auto *t = new QTimer(this);
        t->setTimerType(Qt::PreciseTimer), t->start(15);
        connect(t, &QTimer::timeout, this, [this, t] {
            if (trail.isNull()) return t->deleteLater();
            QPainter p(&trail);
            QRegion d;
            for (int k = 0; k < 2; ++k) {
                body.v.ry() += .42, body.at += body.v;
                const qreal floor = height() - 26 - card.height();
                if (body.at.y() > floor) body.at.setY(floor), body.v.setY(-body.v.y() * .82);
                p.drawPixmap(body.at, faces[r->card(body.c).suit * 13 + r->card(body.c).rank - 1]), d += QRectF(body.at, card).toAlignedRect();
                if (body.at.x() < -card.width() || body.at.x() > width()) { if (order.isEmpty()) return p.end(), t->deleteLater(), finish(); throwNext(); }
            }
            update(d);
        });
        update();
    }
    void throwNext() {
        body.c = order.takeFirst(), body.at = fly[body.c].at;
        auto *g = QRandomGenerator::global();
        body.v = {(g->bounded(5.) + 2) * (g->bounded(3) ? -1 : 1), -g->bounded(6.)};
    }
    void finish() { if (trail.isNull()) return; trail = {}, update(), QTimer::singleShot(0, this, [this] { if (over) emit won(); }); }

    QSize card{100, 143};
    qreal gap = 16, left = 0;
    QList<QPixmap> faces;
    QPixmap rear, low, high, cloth, trail;
    std::vector<Fly> fly;
    QList<int> held, order;
    QList<QPointF> grip;
    QList<State> past;
    QList<Move> hints;
    Move lit;
    QPointF grab;
    int source = -1, first = 0, next = 0, phase = 0;
    bool moved = false, over = false, told = false;
    struct { int c = 0; QPointF at, v; } body;
    QElapsedTimer clock;
    QTimer beat, settle, second;
};

class Game : public QMainWindow {
    Q_OBJECT
public:
    explicit Game(Rules *r) : r(r), t(new Table(r)) {
        setAttribute(Qt::WA_DeleteOnClose), setWindowTitle(r->title), setCentralWidget(t), setMinimumSize(r->id == u"spider" ? 560 : 440, 380);
        look::remember(this, r->id, r->id == u"spider" ? QSize(900, 660) : QSize(760, 620));
        auto *g = menuBar()->addMenu(tr("&Game"));
        g->addAction(tr("&New Game"), Qt::Key_F2, this, [this] { if (leave()) t->start(); });
        if (r->id == u"freecell") g->addAction(tr("&Select Game..."), Qt::Key_F3, this, [this] { choose(); }), g->addAction(tr("&Restart Game"), this, [this] { if (leave()) t->start(this->r->number); });
        g->addSeparator();
        auto *undo = g->addAction(tr("&Undo"), QKeySequence::Undo, t, &Table::undo);
        g->addAction(tr("&Hint"), Qt::Key_H, t, &Table::hint);
        g->addSeparator();
        g->addAction(tr("S&tatistics"), Qt::Key_F4, this, [this] { scores::show(this, this->r->id, this->r->title, this->r->levels(), this->r->level); });
        g->addAction(tr("&Options"), Qt::Key_F5, this, [this] { options(); });
        g->addAction(tr("Change &Appearance"), Qt::Key_F7, this, [this] { appearance(); });
        g->addSeparator();
        g->addAction(tr("E&xit"), this, &QWidget::close);
        auto *h = menuBar()->addMenu(tr("&Help"));
        h->addAction(tr("&View Help"), Qt::Key_F1, this, [this] { help(); });
        h->addSeparator();
        h->addAction(tr("&About %1").arg(r->title), this, [] { QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall("org.heptane.Shell", "/Shell", "org.heptane.Shell", "About")); });
        undo->setEnabled(false);
        connect(t, &Table::changed, this, [this, undo] { undo->setEnabled(t->canUndo()); });
        connect(t, &Table::solved, this, [this] { scores::add(this->r->key(), true, this->r->final(t->time), t->time); });
        connect(t, &Table::won, this, &Game::won);
        connect(t, &Table::stuck, this, &Game::stuck);
        QTimer::singleShot(0, this, [this] {
            QFile f(file());
            if (f.open(QIODevice::ReadOnly)) {
                const auto o = QJsonDocument::fromJson(f.readAll()).object();
                f.close();
                const bool go = t->conf.value("resume", false).toBool() || look::ask(this, tr("Saved Game Found"), tr("Do you want to continue your saved game?"), {{tr("&Continue"), QMessageBox::Yes}, {tr("Start a &new game"), QMessageBox::No}}) == QMessageBox::Yes;
                QFile::remove(file());
                if (go && t->load(o)) return;
                if (!go) scores::add(this->r->key(), false);
            }
            t->start();
        });
    }

protected:
    void closeEvent(QCloseEvent *e) override {
        if (!t->live) return e->accept();
        const auto a = t->conf.value("keep", false).toBool() ? QMessageBox::Yes : look::ask(this, tr("Exit Game"), tr("What do you want to do with the game in progress?"), {{tr("&Save"), QMessageBox::Yes}, {tr("Do&n't Save"), QMessageBox::No}, {tr("Cancel"), QMessageBox::Cancel}});
        if (a == QMessageBox::Cancel) return e->ignore();
        if (a == QMessageBox::Yes) {
            QDir().mkpath(QFileInfo(file()).path());
            QSaveFile f(file());
            if (f.open(QIODevice::WriteOnly)) f.write(QJsonDocument(t->save()).toJson(QJsonDocument::Compact)), f.commit();
        } else scores::add(r->key(), false);
        e->accept();
    }

private:
    QString file() const { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/heptane-games/") + r->id + QStringLiteral(".json"); }

    bool leave() {
        if (!t->live) return true;
        if (look::ask(this, tr("New Game"), tr("What do you want to do with the game in progress?"), {{tr("&Quit and start a new game"), QMessageBox::Yes}, {tr("&Keep playing"), QMessageBox::No}}, tr("This counts as a loss in your statistics.")) != QMessageBox::Yes) return false;
        return scores::add(r->key(), false), true;
    }
    void won() {
        const int score = r->final(t->time);
        if (scores::won(this, r->key(), r->title, score, t->time)) t->start();
        else close();
    }
    void stuck() {
        const auto a = look::ask(this, tr("No More Moves"), tr("There are no more moves. What do you want to do?"), {{tr("&Undo last move"), QMessageBox::Yes}, {tr("&New game"), QMessageBox::No}, {tr("Cancel"), QMessageBox::Cancel}});
        if (a == QMessageBox::Yes) t->undo();
        if (a == QMessageBox::No) scores::add(r->key(), false), t->start();
    }
    void choose() {
        look::Dialog d(tr("Game Number"), 260, this);
        d.say(tr("Select a game number from 1 to 1000000"));
        auto *n = new QSpinBox;
        n->setRange(1, 1000000), n->setValue(int(r->number)), n->selectAll(), d.body->addWidget(n);
        d.foot->addStretch(1);
        d.button(tr("OK"), [&d] { d.accept(); })->setDefault(true), d.button(tr("Cancel"), [&d] { d.reject(); });
        if (d.exec() == QDialog::Accepted && leave()) t->start(quint32(n->value()));
    }

    void options() {
        look::Dialog d(tr("Options"), 320, this);
        QList<QRadioButton *> draw, how;
        auto &c = t->conf;
        auto set = [&](const QString &title, const QStringList &l, int now, QList<QRadioButton *> *out) {
            auto *b = new QGroupBox(title);
            auto *v = new QVBoxLayout(b);
            for (int i = 0; i < l.size(); ++i) { auto *x = new QRadioButton(l[i]); x->setChecked(i == now), v->addWidget(x), *out << x; }
            d.body->addWidget(b);
        };
        if (const auto l = r->levels(); !l.isEmpty()) set(r->id == u"spider" ? tr("Difficulty") : tr("Draw"), l, r->level, &draw);
        if (r->id == u"solitaire") set(tr("Scoring"), {tr("Standard"), tr("Vegas"), tr("None")}, c.value("scoring", 0).toInt(), &how);
        QList<std::pair<QCheckBox *, QString>> checks;
        auto check = [&](const QString &t, const QString &key, bool on) { auto *b = new QCheckBox(t); b->setChecked(c.value(key, on).toBool()), d.body->addWidget(b), checks << std::pair{b, key}; };
        if (r->id == u"solitaire") check(tr("&Timed game"), "timed", true);
        if (r->id == u"freecell") check(tr("Move cards to the home cells a&utomatically"), "auto", true);
        check(tr("Display &animations"), "animate", true), check(tr("Always &continue saved game"), "resume", false), check(tr("Always save game on &exit"), "keep", false);
        d.foot->addStretch(1);
        d.button(tr("OK"), [&d] { d.accept(); })->setDefault(true), d.button(tr("Cancel"), [&d] { d.reject(); });
        if (d.exec() != QDialog::Accepted) return;
        for (auto [b, k] : checks) c.setValue(k, b->isChecked());
        auto which = [](const QList<QRadioButton *> &l) { for (int i = 0; i < l.size(); ++i) if (l[i]->isChecked()) return i; return 0; };
        const int lv = which(draw), sc = which(how);
        if ((draw.isEmpty() || lv == r->level) && (how.isEmpty() || sc == c.value("scoring", 0).toInt())) return t->update();
        if (!leave()) return;
        c.setValue("draw", lv), c.setValue("scoring", sc), r->level = lv, t->start();
    }

    void appearance() {
        look::Dialog d(tr("Change Appearance"), 470, this);
        int deck = t->deck, ground = t->ground;
        const int d0 = deck, g0 = ground;
        auto pick = [&](const QString &title, const char *const *names, int now, std::function<QPixmap(int)> art, std::function<void(int)> f) {
            d.say(title);
            auto *l = new QListWidget;
            l->setViewMode(QListView::IconMode), l->setIconSize({84, 100}), l->setGridSize({102, 128}), l->setFixedSize(428, 136), l->setMovement(QListView::Static), l->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff), l->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff), l->setWrapping(false);
            for (int i = 0; i < 4; ++i) new QListWidgetItem(QIcon(art(i)), tr(names[i]), l);
            l->setCurrentRow(now), d.body->addWidget(l);
            connect(l, &QListWidget::currentRowChanged, &d, f);
        };
        pick(tr("Select a card deck"), art::decks, deck, [this](int i) { return art::back(i, {70, 100}, devicePixelRatioF()); }, [&](int i) { t->dress(deck = i, ground); });
        pick(tr("Select a background"), art::grounds, ground, [this](int i) { return art::table(i, {84, 96}, devicePixelRatioF()); }, [&](int i) { t->dress(deck, ground = i); });
        d.foot->addStretch(1);
        d.button(tr("OK"), [&d] { d.accept(); })->setDefault(true), d.button(tr("Cancel"), [&d] { d.reject(); });
        if (d.exec() != QDialog::Accepted) t->dress(d0, g0);
    }

    void help() {
        look::Dialog d(tr("%1 Help").arg(r->title), 430, this);
        d.head(tr("Rules and basics"));
        const QString text = r->id == u"solitaire" ? tr("Build four stacks of cards, one for each suit, from ace to king.\n\nIn the seven columns, place cards in descending order, alternating red and black. Only a king can fill an empty column. Click the deck to turn over more cards.")
            : r->id == u"freecell" ? tr("Move all the cards to the four home cells, one stack for each suit, from ace to king.\n\nIn the columns, place cards in descending order, alternating red and black. Each of the four free cells can hold one card.")
            : tr("Remove all the cards from the table by lining up runs of one suit, from king down to ace.\n\nYou can place any card on the next higher card, but only a run of one suit moves together. Click the deck to deal a new row.");
        auto *l = d.say(text + tr("\n\nDouble-click a card to send it home. Right-click to send every card that fits. Press H for a hint."));
        l->setWordWrap(true), l->setFixedWidth(388);
        d.foot->addStretch(1), d.button(tr("Close"), [&d] { d.accept(); })->setDefault(true), d.exec();
    }

    Rules *r;
    Table *t;
};

QWidget *cards(Rules *r) { return new Game(r); }

#include "cards.moc"
