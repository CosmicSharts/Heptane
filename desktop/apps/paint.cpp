#include "../lib/ribbon.h"
#include "../lib/print.h"
#include <QtDBus>

namespace {

enum Tool { Pencil, Fill, Words, Eraser, Picker, Magnifier, Brush, Form, Select, Lasso };
enum Ink { None, Solid, Crayon, Marker, Oil, Natural, Water };
enum { Line, Curve, Oval, Box, Rounded, Polygon, Callout = 18 };

constexpr QRgb swatches[20] = {0xff000000, 0xff7f7f7f, 0xff880015, 0xffed1c24, 0xffff7f27, 0xfffff200, 0xff22b14c, 0xff00a2e8, 0xff3f48cc, 0xffa349a4,
                               0xffffffff, 0xffc3c3c3, 0xffb97a57, 0xffffaec9, 0xffffc90e, 0xffefe4b0, 0xffb5e61d, 0xff99d9ea, 0xff7092be, 0xffc8bfe7};

QString bytes(qint64 n) { return n < 1024 ? QObject::tr("%1 bytes").arg(n) : n < 1 << 20 ? QObject::tr("%1KB").arg(QLocale().toString(n / 1024.0, 'f', 1)) : QObject::tr("%1MB").arg(QLocale().toString(n / 1048576.0, 'f', 1)); }

QPainterPath poly(const QRectF &r, std::initializer_list<QPointF> pts) {
    QPolygonF p;
    for (const auto &q : pts) p << QPointF(r.x() + q.x() * r.width(), r.y() + q.y() * r.height());
    QPainterPath s;
    s.addPolygon(p);
    s.closeSubpath();
    return s;
}

QPainterPath star(const QRectF &r, int n, qreal inner) {
    QPolygonF p;
    for (int i = 0; i < 2 * n; ++i) {
        const qreal a = i * M_PI / n - M_PI / 2, k = i % 2 ? inner : 1;
        p << QPointF(std::cos(a) * k, std::sin(a) * k);
    }
    const QRectF b = p.boundingRect();
    QPainterPath s;
    s.addPolygon((QTransform::fromTranslate(-b.x(), -b.y()) * QTransform::fromScale(r.width() / b.width(), r.height() / b.height()) * QTransform::fromTranslate(r.x(), r.y())).map(p));
    s.closeSubpath();
    return s;
}

QPainterPath figure(int kind, const QRectF &r) {
    QPainterPath s;
    const qreal w = r.width(), h = r.height();
    const QRectF talk(r.x(), r.y(), w, h * .78);
    auto tail = [&](QPainterPath body) { return body.united(poly(r, {{.22, .66}, {.46, .70}, {.30, 1}})); };
    switch (kind) {
    case Oval: s.addEllipse(r); break;
    case Box: s.addRect(r); break;
    case Rounded: { const qreal k = std::min({w, h, 60.0}) * .22; s.addRoundedRect(r, k, k); break; }
    case 6: return poly(r, {{.5, 0}, {1, 1}, {0, 1}});
    case 7: return poly(r, {{0, 0}, {1, 1}, {0, 1}});
    case 8: return poly(r, {{.5, 0}, {1, .5}, {.5, 1}, {0, .5}});
    case 9: return poly(r, {{.5, 0}, {1, .38}, {.81, 1}, {.19, 1}, {0, .38}});
    case 10: return poly(r, {{.5, 0}, {1, .25}, {1, .75}, {.5, 1}, {0, .75}, {0, .25}});
    case 11: return poly(r, {{0, .25}, {.5, .25}, {.5, 0}, {1, .5}, {.5, 1}, {.5, .75}, {0, .75}});
    case 12: return poly(r, {{1, .25}, {.5, .25}, {.5, 0}, {0, .5}, {.5, 1}, {.5, .75}, {1, .75}});
    case 13: return poly(r, {{.25, 1}, {.25, .5}, {0, .5}, {.5, 0}, {1, .5}, {.75, .5}, {.75, 1}});
    case 14: return poly(r, {{.25, 0}, {.25, .5}, {0, .5}, {.5, 1}, {1, .5}, {.75, .5}, {.75, 0}});
    case 15: return star(r, 4, .36);
    case 16: return star(r, 5, .382);
    case 17: return star(r, 6, .577);
    case Callout: { const qreal k = std::min(w, h) * .16; s.addRoundedRect(talk, k, k); return tail(s); }
    case 19: s.addEllipse(talk); return tail(s);
    case 20: {
        s.setFillRule(Qt::WindingFill);
        constexpr qreal c[9][3] = {{.22, .34, .20}, {.42, .22, .20}, {.63, .22, .19}, {.80, .36, .18}, {.78, .56, .18}, {.58, .62, .19}, {.36, .62, .19}, {.18, .54, .16}, {.5, .42, .28}};
        for (const auto &q : c) { QPainterPath e; e.addEllipse(QPointF(r.x() + q[0] * w, r.y() + q[1] * h), q[2] * w, q[2] * h); s = s.united(e); }
        s.addEllipse(QPointF(r.x() + .26 * w, r.y() + .86 * h), .055 * w, .055 * h), s.addEllipse(QPointF(r.x() + .18 * w, r.y() + .96 * h), .035 * w, .035 * h);
        return s;
    }
    case 21:
        s.moveTo(r.x() + .5 * w, r.y() + .24 * h);
        s.cubicTo(r.x() + .62 * w, r.y() - .10 * h, r.x() + 1.08 * w, r.y() + .02 * h, r.x() + .98 * w, r.y() + .38 * h);
        s.cubicTo(r.x() + .92 * w, r.y() + .62 * h, r.x() + .64 * w, r.y() + .78 * h, r.x() + .5 * w, r.y() + h);
        s.cubicTo(r.x() + .36 * w, r.y() + .78 * h, r.x() + .08 * w, r.y() + .62 * h, r.x() + .02 * w, r.y() + .38 * h);
        s.cubicTo(r.x() - .08 * w, r.y() + .02 * h, r.x() + .38 * w, r.y() - .10 * h, r.x() + .5 * w, r.y() + .24 * h);
        s.closeSubpath();
        break;
    case 22: return poly(r, {{.38, 0}, {.60, .28}, {.53, .32}, {.77, .55}, {.69, .60}, {1, 1}, {.46, .68}, {.56, .62}, {.23, .44}, {.35, .37}, {0, .18}});
    default:;
    }
    return s;
}

QImage grain(QColor c, Ink kind) {
    constexpr int n = 160;
    static QHash<int, QImage> made;
    QImage &a = made[kind];
    if (a.isNull()) {
        QRandomGenerator rnd(quint32(kind) * 71 + 5);
        QImage m(n, n, QImage::Format_ARGB32_Premultiplied);
        for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) { const int v = int(rnd.bounded(256)); m.setPixel(x, y, qRgba(v, v, v, 255)); }
        QImage t(3 * n, 3 * n, m.format());
        QPainter p(&t);
        p.drawTiledPixmap(t.rect(), QPixmap::fromImage(m));
        p.end();
        t = look::blurred(t, kind == Water ? 9 : 1).copy(n, n, n, n);
        int lo = 255, hi = 0;
        for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) lo = std::min(lo, qRed(t.pixel(x, y))), hi = std::max(hi, qRed(t.pixel(x, y)));
        a = QImage(n, n, QImage::Format_ARGB32_Premultiplied);
        for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
            const qreal v = qreal(qRed(t.pixel(x, y)) - lo) / std::max(1, hi - lo);
            const qreal k = kind == Crayon ? std::clamp((v - .30) * 4.2, 0.0, 1.0) : kind == Natural ? std::clamp((v - .36) * 2.6, 0.0, .82) : .55 + .45 * v;
            const int q = int(k * 255);
            a.setPixel(x, y, qRgba(q, q, q, q));
        }
    }
    QImage out = a.copy();
    QPainter p(&out);
    p.setCompositionMode(QPainter::CompositionMode_SourceIn);
    p.fillRect(out.rect(), c);
    return out;
}

QBrush inked(QColor c, Ink kind) {
    if (kind == Solid || kind == Oil) return c;
    if (kind == Marker) return QColor(c.red(), c.green(), c.blue(), 140);
    if (kind == Water) c.setAlpha(150);
    return QBrush(grain(c, kind));
}

struct Object {
    enum Kind { Nothing, Picture, Figure, Text } kind = Nothing;
    QRectF box;
    QImage picture;
    QPainterPath hole;
    bool lifted = false;
    int shape = 0;
    QPolygonF points;
};

struct Step { QImage before, after; QPoint at; };

class Sheet : public QAbstractScrollArea {
    Q_OBJECT
public:
    QImage img{819, 460, QImage::Format_RGB32};
    Tool tool = Brush;
    int brush = 0, shape = Box;
    Ink line = Solid, fill = None;
    QColor c1 = Qt::black, c2 = Qt::white;
    QHash<int, int> sizes;
    bool see = false, grid = false, rulers = false;
    qreal zoom = 1;
    QFont font{QStringLiteral("Calibri"), 11};
    bool solid = false;

    Sheet() {
        img.fill(Qt::white);
        setFrameShape(NoFrame);
        viewport()->setMouseTracking(true);
        viewport()->setAttribute(Qt::WA_OpaquePaintEvent);
        setFocusPolicy(Qt::StrongFocus);
        spray.setInterval(16);
        connect(&spray, &QTimer::timeout, this, [this] { stroke(last, last); });
        fit();
    }

    static QList<int> widths(int t) {
        switch (t) {
        case Pencil: return {1, 2, 3, 4};
        case Eraser: return {4, 6, 8, 10};
        case Form: return {1, 3, 5, 8};
        case Brush + 100 + 3: return {4, 8, 16, 24};
        case Brush + 100: case Brush + 101: case Brush + 102: return {3, 5, 8, 10};
        default: return t >= 100 ? QList<int>{8, 16, 30, 40} : QList<int>{};
        }
    }
    int key() const { return tool == Brush ? 100 + Brush + brush : tool; }
    int width() const { return sizes.value(key(), widths(key()).value(1, 1)); }
    bool holds() const { return ob.kind != Object::Nothing; }
    bool picked() const { return ob.kind == Object::Picture; }
    QSize sizeOfPick() const { return holds() ? ob.box.normalized().toAlignedRect().size() : QSize(); }
    bool canUndo() const { return at > 0 || holds(); }
    bool canRedo() const { return at < steps.size(); }

    void use(Tool t) {
        settle();
        if (t != tool && (t == Picker || t == Magnifier)) { if (tool != Picker && tool != Magnifier) back = tool; }
        tool = t;
        aim();
        emit changed();
    }

    void load(const QImage &i) {
        drop();
        img = QImage(i.size(), QImage::Format_RGB32);
        img.fill(Qt::white);
        QPainter(&img).drawImage(0, 0, i);
        steps.clear(), at = clean = 0;
        fit(), emit changed();
    }

    bool dirty() const { return at != clean || holds(); }
    void saved() { clean = at; }

    void setZoom(qreal z, QPointF about = {-1, -1}) {
        z = std::clamp(z, .125, 8.0);
        if (qFuzzyCompare(z, zoom)) return;
        if (about.x() < 0) about = viewport()->rect().center();
        const QPointF was = toImage(about);
        zoom = z;
        fit();
        const QPointF now = fromImage(was);
        horizontalScrollBar()->setValue(int(horizontalScrollBar()->value() + now.x() - about.x()));
        verticalScrollBar()->setValue(int(verticalScrollBar()->value() + now.y() - about.y()));
        place(), aim(), viewport()->update();
        emit zoomed(zoom);
    }

    void undo() {
        if (holds()) return cancel();
        if (at > 0) apply(steps[--at], false);
    }
    void redo() { settle(); if (at < steps.size()) apply(steps[at++], true); }

    void settle() {
        if (!holds()) return;
        const QImage was = ob.lifted || ob.kind != Object::Picture ? base : QImage();
        if (ob.kind == Object::Text) {
            if (words->toPlainText().isEmpty()) return cancel();
            QPainter p(&img);
            print(&p);
        } else if (!was.isNull()) {
            QPainter p(&img);
            draw(&p);
        }
        drop();
        if (!was.isNull()) commit(was);
        viewport()->update();
        emit changed();
    }

    void cancel() {
        if (!holds()) return;
        if (!base.isNull()) img = base;
        drop();
        fit(), viewport()->update();
        emit changed();
    }

    void paste(const QImage &i) {
        if (i.isNull()) return;
        settle();
        use(Select);
        base = img.copy();
        if (i.width() > img.width() || i.height() > img.height()) grow(img.size().expandedTo(i.size()));
        const QPointF o = toImage({pad(), pad()});
        ob = {Object::Picture, QRectF(QPointF(std::clamp(int(o.x()), 0, img.width() - i.width()), std::clamp(int(o.y()), 0, img.height() - i.height())), i.size()), i.convertToFormat(QImage::Format_ARGB32_Premultiplied), {}, true, 0, {}};
        viewport()->update(), emit changed();
    }

    QImage copy() const { return ob.picture; }

    void remove() {
        if (!picked()) return;
        lift();
        const QImage was = base;
        drop(), commit(was);
        viewport()->update(), emit changed();
    }

    void all() {
        settle();
        tool = Select, aim();
        pick(QRectF(img.rect()), {});
    }

    void invert() {
        if (!picked() || ob.lifted) return;
        QPainterPath whole, part = ob.hole;
        whole.addRect(img.rect());
        if (part.isEmpty()) part.addRect(ob.box);
        drop();
        pick(QRectF(img.rect()), whole.subtracted(part));
    }

    void crop() {
        if (!picked()) return;
        const QImage was = ob.lifted ? base : img.copy(), cut = ob.picture;
        drop();
        img = QImage(cut.size(), QImage::Format_RGB32);
        img.fill(c2);
        QPainter(&img).drawImage(0, 0, cut);
        fit(), commit(was), emit changed();
    }

    void turn(const QTransform &t) {
        if (picked()) {
            lift();
            const QPointF c = ob.box.center();
            ob.picture = ob.picture.scaled(ob.box.size().toSize()).transformed(t);
            ob.box = QRectF(QPointF(std::round(c.x() - ob.picture.width() / 2.0), std::round(c.y() - ob.picture.height() / 2.0)), ob.picture.size());
        } else {
            settle();
            const QImage was = img.copy();
            img = img.transformed(t).convertToFormat(QImage::Format_RGB32);
            fit(), commit(was);
        }
        viewport()->update(), emit changed();
    }

    void reshape(QSize to, qreal h, qreal v) {
        auto work = [&](const QImage &i) {
            QImage o = i.scaled(to, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            if (qFuzzyIsNull(h) && qFuzzyIsNull(v)) return o;
            QTransform t;
            t.shear(std::tan(h * M_PI / 180), std::tan(v * M_PI / 180));
            const QRectF b = t.mapRect(QRectF(o.rect()));
            QImage n(b.size().toSize(), QImage::Format_ARGB32_Premultiplied);
            n.fill(c2);
            QPainter p(&n);
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.setTransform(t * QTransform::fromTranslate(-b.x(), -b.y()));
            p.drawImage(0, 0, o);
            return n;
        };
        if (picked()) lift(), ob.picture = work(ob.picture), ob.box.setSize(ob.picture.size());
        else {
            settle();
            const QImage was = img.copy();
            img = work(img).convertToFormat(QImage::Format_RGB32);
            fit(), commit(was);
        }
        viewport()->update(), emit changed();
    }

    void canvas(QSize to) {
        settle();
        const QImage was = img.copy();
        grow(to), commit(was), emit changed();
    }

    void change(std::function<void(QImage &)> f) {
        settle();
        const QImage was = img.copy();
        f(img), commit(was);
        viewport()->update(), emit changed();
    }

    void restyle() {
        if (ob.kind == Object::Text) dress();
        viewport()->update();
        aim();
    }

    QTextEdit *editor() const { return words; }

signals:
    void changed();
    void moved(QPoint p);
    void measured(QSize s);
    void zoomed(qreal z);
    void colored(bool second, QColor c);
    void done(int tool);

protected:
    bool viewportEvent(QEvent *e) override {
        if (e->type() == QEvent::Leave) emit moved({-1, -1});
        return QAbstractScrollArea::viewportEvent(e);
    }
    void resizeEvent(QResizeEvent *) override { fit(); }
    void scrollContentsBy(int, int) override { place(), viewport()->update(); }

    void paintEvent(QPaintEvent *e) override {
        QPainter p(viewport());
        const QRect view = viewport()->rect();
        p.fillRect(e->rect(), look::tone(0xc9d3e2));
        const QPointF o = fromImage({0, 0});
        const QSizeF s = QSizeF(img.size()) * zoom;
        const QRectF paper(o, s);
        for (int i = 0; i < 6; ++i) {
            const QColor c(40, 55, 80, 62 - i * 11);
            p.fillRect(QRectF(paper.right() + i, paper.top() + 5, 1, paper.height() - 5 + i), c);
            p.fillRect(QRectF(paper.left() + 5, paper.bottom() + i, paper.width() - 5 + i, 1), c);
        }
        const QRectF seen = paper.intersected(QRectF(e->rect()));
        if (!seen.isEmpty()) {
            const QRect from = QRectF(toImage(seen.topLeft()), toImage(seen.bottomRight())).toAlignedRect().adjusted(-1, -1, 1, 1) & img.rect();
            p.setRenderHint(QPainter::SmoothPixmapTransform, zoom < 1);
            p.drawImage(QRectF(fromImage(from.topLeft()), QSizeF(from.size()) * zoom), img, from);
        }
        p.save();
        p.setClipRect(paper);
        if (holds() && ob.kind != Object::Text) {
            const QRect b = (reach() & img.rect());
            if (!b.isEmpty() && (ob.lifted || ob.kind == Object::Figure)) {
                QImage i(b.size(), QImage::Format_ARGB32_Premultiplied);
                i.fill(Qt::transparent);
                QPainter q(&i);
                q.translate(-b.topLeft());
                draw(&q);
                q.end();
                p.drawImage(QRectF(fromImage(b.topLeft()), QSizeF(b.size()) * zoom), i);
            }
        }
        if (grid) {
            const qreal gap = zoom >= 4 ? zoom : zoom * 10;
            p.setPen(QColor(0, 0, 0, zoom >= 4 ? 70 : 45));
            for (qreal x = o.x() + gap * std::ceil((e->rect().left() - o.x()) / gap); x < std::min<qreal>(e->rect().right() + 1, paper.right()); x += gap) p.drawLine(QPointF(x, paper.top()), QPointF(x, paper.bottom()));
            for (qreal y = o.y() + gap * std::ceil((e->rect().top() - o.y()) / gap); y < std::min<qreal>(e->rect().bottom() + 1, paper.bottom()); y += gap) p.drawLine(QPointF(paper.left(), y), QPointF(paper.right(), y));
        }
        p.restore();
        const QPen dash1(Qt::white), dash2 = [] { QPen q(QColor(0x1d60b0)); q.setDashPattern({4, 4}); return q; }();
        auto dashed = [&](auto f) { p.setBrush(Qt::NoBrush), p.setPen(dash1), f(), p.setPen(dash2), f(); };
        auto knob = [&](QPointF c) { const QRectF k(std::round(c.x()) - 3, std::round(c.y()) - 3, 6, 6); p.setPen(QColor(0x5d7492)), p.setBrush(Qt::white), p.drawRect(k); };
        if (mode == Banding) {
            if (tool == Lasso) dashed([&] { p.drawPolyline(QPolygonF([&] { QPolygonF q; for (const auto &i : std::as_const(trail)) q << fromImage(i); return q; }())); });
            else dashed([&] { p.drawRect(toView(band)); });
        }
        if (holds()) {
            const bool two = ob.kind == Object::Figure && ob.shape == Line;
            if (mode != Making && !two) dashed([&] { p.drawRect(toView(ob.box.normalized())); });
            if (mode != Making && mode != Dragging) for (int i = 0; i < 8; ++i) if (!two || i == 0 || i == 4) knob(grip(i));
        } else if (mode == Resizing) dashed([&] { p.drawRect(toView(QRectF(QPointF(0, 0), QSizeF(next)))); });
        if (!holds() && mode != Resizing) for (int i : {3, 4, 5}) knob(edge(i));
        if (rulers) measure(&p, view);
    }

    void wheelEvent(QWheelEvent *e) override {
        if (!(e->modifiers() & Qt::ControlModifier)) return QAbstractScrollArea::wheelEvent(e);
        step(e->angleDelta().y() > 0 ? 1 : -1, e->position());
    }

public:
    void step(int by, QPointF about = {-1, -1}) {
        static const QList<qreal> all{.125, .25, .5, 1, 2, 3, 4, 5, 6, 7, 8};
        int i = 0;
        while (i + 1 < all.size() && all[i + 1] <= zoom + .001) ++i;
        setZoom(all[std::clamp(i + by, 0, int(all.size()) - 1)], about);
    }

protected:
    void mousePressEvent(QMouseEvent *e) override {
        const QPointF v = e->position(), p = toImage(v);
        if (mode == Drawing || mode == Banding || mode == Making) return abandon();
        if (e->button() != Qt::LeftButton && e->button() != Qt::RightButton) return;
        second = e->button() == Qt::RightButton;
        start = last = p;
        if (mode == Bending) { return; }
        if (holds()) {
            if (ob.kind == Object::Figure && ob.shape == Polygon && mode == Joining) return;
            for (int i = 0; i < 8; ++i) if (QRectF(grip(i) - QPointF(5, 5), QSizeF(10, 10)).contains(v)) { held = i, mode = Scaling, from = ob.box; return; }
            if (toView(ob.box.normalized()).adjusted(-3, -3, 3, 3).contains(v)) {
                if (second && picked()) return emit customContextMenuRequested(v.toPoint());
                if (e->modifiers() & Qt::ControlModifier && picked()) stamp();
                mode = Dragging, from = ob.box;
                return;
            }
            settle();
            if (tool == Words || tool == Form) return;
        } else for (int i : {3, 4, 5}) if (QRectF(edge(i) - QPointF(6, 6), QSizeF(12, 12)).contains(v)) { held = i, mode = Resizing, next = img.size(); return; }
        const QPoint px(int(std::floor(p.x())), int(std::floor(p.y())));
        switch (tool) {
        case Picker:
            if (img.rect().contains(px)) emit colored(second, img.pixelColor(px));
            tool = back, aim(), emit done(tool);
            break;
        case Magnifier: step(second ? -1 : 1, v); break;
        case Fill:
            if (img.rect().contains(px)) change([&](QImage &i) { flood(i, px, (second ? c2 : c1).rgb()); });
            break;
        case Select: case Lasso: mode = Banding, band = {p, QSizeF()}, trail = {p}; break;
        case Words: mode = Banding, band = {p, QSizeF()}; break;
        case Form:
            base = img.copy();
            ob = {Object::Figure, {p, QSizeF()}, {}, {}, true, shape, {}};
            if (shape == Line || shape == Curve || shape == Polygon) ob.points = {{0, 0}, {1, 1}};
            mode = Making;
            break;
        default:
            base = img.copy();
            layer = QImage(img.size(), QImage::Format_ARGB32_Premultiplied);
            layer.fill(Qt::transparent);
            mode = Drawing, far = 0;
            if (tool == Brush && brush == 4) {
                bristles.clear();
                const qreal r = width() / 2.0;
                for (int i = 0, n = int(6 + r * 2.4); i < n; ++i) {
                    const qreal a = rnd.generateDouble() * 2 * M_PI, d = std::sqrt(rnd.generateDouble()) * r;
                    bristles << Bristle{{std::cos(a) * d, std::sin(a) * d}, rnd.generateDouble() * .5 - .25, 1 + rnd.generateDouble() * r * .16};
                }
            }
            stroke(p, p);
            if (tool == Brush && brush == 3) spray.start();
        }
        viewport()->update();
    }

    void mouseMoveEvent(QMouseEvent *e) override {
        const QPointF v = e->position();
        QPointF p = toImage(v);
        emit moved(QRectF(img.rect()).contains(p) ? QPoint(int(p.x()), int(p.y())) : QPoint(-1, -1));
        const bool shift = e->modifiers() & Qt::ShiftModifier;
        switch (mode) {
        case Drawing:
            if (shift) std::abs(p.x() - start.x()) > std::abs(p.y() - start.y()) ? p.setY(start.y()) : p.setX(start.x());
            stroke(last, p), last = p;
            return;
        case Banding: {
            const QPointF q(std::clamp(p.x(), 0.0, qreal(img.width())), std::clamp(p.y(), 0.0, qreal(img.height())));
            if (tool == Lasso) trail << q;
            const QPointF a(std::floor(std::min(start.x(), q.x())), std::floor(std::min(start.y(), q.y()))), b(std::ceil(std::max(start.x(), q.x())), std::ceil(std::max(start.y(), q.y())));
            band = QRectF(a, b);
            emit measured(band.size().toSize());
            break;
        }
        case Making: {
            QPointF d = p - start;
            if (shift && shape < 2) { const qreal a = std::round(std::atan2(d.y(), d.x()) / (M_PI / 4)) * M_PI / 4, l = std::hypot(d.x(), d.y()); d = {std::cos(a) * l, std::sin(a) * l}; }
            else if (shift) { const qreal m = std::max(std::abs(d.x()), std::abs(d.y())); d = {std::copysign(m, d.x()), std::copysign(m, d.y())}; }
            ob.box = QRectF(QPointF(std::round(start.x()), std::round(start.y())), QSizeF(std::round(d.x()), std::round(d.y())));
            emit measured(sizeOfPick());
            break;
        }
        case Joining: if (e->buttons() & Qt::LeftButton) { ob.points.last() = p; } break;
        case Bending: if (e->buttons() & Qt::LeftButton) bend(p); break;
        case Dragging: {
            lift();
            const QPointF d = p - start;
            ob.box = from.translated(std::round(d.x()), std::round(d.y()));
            if (shift && picked()) stamp();
            place();
            break;
        }
        case Scaling: scale(p, shift), emit measured(sizeOfPick()); break;
        case Resizing: {
            next = {held != 5 ? std::max(1, int(std::round(p.x()))) : img.width(), held != 3 ? std::max(1, int(std::round(p.y()))) : img.height()};
            emit measured(next);
            break;
        }
        case Idle: hover(v); return;
        }
        viewport()->update();
    }

    void mouseReleaseEvent(QMouseEvent *e) override {
        const Mode was = mode;
        const QPointF p = toImage(e->position());
        spray.stop();
        mode = Idle;
        switch (was) {
        case Drawing: {
            const QImage b = base;
            base = {}, layer = {};
            commit(b), emit changed();
            break;
        }
        case Banding:
            if (tool == Words) {
                write(band.width() < 12 || band.height() < 12 ? QRectF(std::floor(start.x()), std::floor(start.y()), std::min(220.0, std::max(60.0, img.width() - start.x())), 0) : band);
                break;
            }
            if (band.width() < 2 || band.height() < 2) { emit measured({}); break; }
            if (tool == Lasso) {
                QPainterPath h;
                h.addPolygon(trail), h.closeSubpath();
                pick(QRectF(h.boundingRect().toAlignedRect() & img.rect()), h);
            } else pick(band, {});
            break;
        case Making:
            if (ob.box.width() == 0 && ob.box.height() == 0) { cancel(); break; }
            if (shape == Curve) mode = Bending, bends = 0, ob.points = {start, start, p, p}, ob.box = {};
            else if (shape == Polygon) mode = Joining, ob.points = {ob.box.topLeft(), ob.box.bottomRight()}, ob.box = {};
            emit changed();
            break;
        case Bending:
            bend(p);
            if (++bends < 2) mode = Bending;
            else enclose();
            break;
        case Joining:
            if (ob.points.size() > 2 && std::hypot(ob.points.first().x() - p.x(), ob.points.first().y() - p.y()) * zoom < 8) { ob.points.removeLast(), enclose(); break; }
            ob.points.last() = p;
            ob.points << p;
            mode = Joining;
            break;
        case Scaling: case Dragging: place(), emit changed(); break;
        case Resizing: if (next != img.size()) canvas(next); break;
        case Idle: break;
        }
        hover(e->position());
        viewport()->update();
    }

    void mouseDoubleClickEvent(QMouseEvent *e) override {
        if (mode == Joining && ob.points.size() > 3) ob.points.removeLast(), enclose(), viewport()->update();
        else mousePressEvent(e);
    }

    void keyPressEvent(QKeyEvent *e) override {
        QPointF d;
        switch (e->key()) {
        case Qt::Key_Escape: mode = Idle, picked() && ob.lifted ? settle() : cancel(); return;
        case Qt::Key_Return: case Qt::Key_Enter: return settle();
        case Qt::Key_Delete: return remove();
        case Qt::Key_Left: d = {-1, 0}; break;
        case Qt::Key_Right: d = {1, 0}; break;
        case Qt::Key_Up: d = {0, -1}; break;
        case Qt::Key_Down: d = {0, 1}; break;
        default: return QAbstractScrollArea::keyPressEvent(e);
        }
        if (!holds()) return QAbstractScrollArea::keyPressEvent(e);
        lift(), ob.box.translate(d), place(), viewport()->update();
    }

private:
    enum Mode { Idle, Drawing, Banding, Making, Joining, Bending, Dragging, Scaling, Resizing } mode = Idle;
    struct Bristle { QPointF at; qreal tone, width; };
    QImage base, layer;
    QList<Step> steps;
    int at = 0, clean = 0, held = 0, bends = 0;
    Object ob;
    QPointF start, last;
    QRectF band, from;
    QPolygonF trail;
    QSize next;
    bool second = false;
    qreal far = 0;
    Tool back = Brush;
    QList<Bristle> bristles;
    QRandomGenerator rnd{7};
    QTimer spray;
    QTextEdit *words = nullptr;

    qreal pad() const { return rulers ? 25 : 5; }
    QPointF fromImage(QPointF p) const { return p * zoom + QPointF(pad() - horizontalScrollBar()->value(), pad() - verticalScrollBar()->value()); }
    QPointF toImage(QPointF v) const { return (v - QPointF(pad() - horizontalScrollBar()->value(), pad() - verticalScrollBar()->value())) / zoom; }
    QRectF toView(const QRectF &r) const { return QRectF(fromImage(r.topLeft()), r.size() * zoom).adjusted(-.5, -.5, .5, .5); }
    static QPointF corner(const QRectF &r, int i) {
        constexpr int x[8] = {0, 1, 2, 2, 2, 1, 0, 0}, y[8] = {0, 0, 0, 1, 2, 2, 2, 1};
        return {r.x() + r.width() * x[i] / 2, r.y() + r.height() * y[i] / 2};
    }
    QPointF grip(int i) const { return fromImage(corner(ob.box, i)); }
    QPointF edge(int i) const { return fromImage(corner(QRectF(img.rect()).adjusted(0, 0, 0, 0), i)) + QPointF(i != 5 ? 3 : 0, i != 3 ? 3 : 0); }

public:
    void fit() {
        const QSize s = (QSizeF(img.size()) * zoom).toSize() + QSize(int(pad()) + 12, int(pad()) + 12), v = viewport()->size();
        horizontalScrollBar()->setRange(0, std::max(0, s.width() - v.width())), horizontalScrollBar()->setPageStep(v.width()), horizontalScrollBar()->setSingleStep(20);
        verticalScrollBar()->setRange(0, std::max(0, s.height() - v.height())), verticalScrollBar()->setPageStep(v.height()), verticalScrollBar()->setSingleStep(20);
        place(), viewport()->update();
    }

private:
    void grow(QSize to) {
        QImage n(to, QImage::Format_RGB32);
        n.fill(c2);
        QPainter(&n).drawImage(0, 0, img);
        img = n;
        fit();
    }

    void drop() {
        ob = {}, base = {}, mode = Idle;
        if (words) words->hide(), words->deleteLater(), words = nullptr;
        emit measured({});
    }

    void abandon() {
        spray.stop();
        const bool drew = mode == Drawing;
        mode = Idle;
        if (drew) img = base, base = {}, layer = {};
        else cancel();
        viewport()->update();
    }

    void commit(const QImage &was) {
        Step s{was, img.copy(), {-1, -1}};
        if (was.size() == img.size()) {
            int top = 0, bottom = img.height() - 1, left = img.width(), right = -1;
            const int bytes = img.width() * 4;
            while (top <= bottom && !std::memcmp(was.constScanLine(top), img.constScanLine(top), bytes)) ++top;
            while (bottom >= top && !std::memcmp(was.constScanLine(bottom), img.constScanLine(bottom), bytes)) --bottom;
            if (top > bottom) return;
            for (int y = top; y <= bottom; ++y) {
                const auto *a = reinterpret_cast<const QRgb *>(was.constScanLine(y)), *b = reinterpret_cast<const QRgb *>(img.constScanLine(y));
                for (int x = 0; x < left; ++x) if (a[x] != b[x]) left = x;
                for (int x = img.width() - 1; x > right; --x) if (a[x] != b[x]) right = x;
            }
            const QRect r(QPoint(left, top), QPoint(right, bottom));
            s = {was.copy(r), img.copy(r), r.topLeft()};
        }
        steps.resize(at);
        if (clean > at) clean = -1;
        steps << s, ++at;
        if (steps.size() > 50) steps.removeFirst(), --at, --clean;
    }

    void apply(const Step &s, bool ahead) {
        const QImage &i = ahead ? s.after : s.before;
        if (s.at.x() < 0) img = i, fit();
        else {
            QPainter p(&img);
            p.setCompositionMode(QPainter::CompositionMode_Source);
            p.drawImage(s.at, i);
        }
        viewport()->update(), emit changed();
    }

    void pick(const QRectF &r, const QPainterPath &hole) {
        QImage i = img.copy(r.toRect()).convertToFormat(QImage::Format_ARGB32_Premultiplied);
        if (!hole.isEmpty()) {
            QPainterPath out;
            out.addRect(r);
            QPainter p(&i);
            p.setCompositionMode(QPainter::CompositionMode_Clear);
            p.fillPath(out.subtracted(hole).translated(-r.topLeft()), Qt::black);
        }
        ob = {Object::Picture, r, i, hole, false, 0, {}};
        emit measured(r.size().toSize()), emit changed();
        viewport()->update();
    }

    void lift() {
        if (ob.kind != Object::Picture || ob.lifted) return;
        base = img.copy();
        QPainter p(&img);
        if (ob.hole.isEmpty()) p.fillRect(ob.box, c2);
        else p.fillPath(ob.hole, c2);
        ob.lifted = true;
    }

    void stamp() {
        if (!ob.lifted) base = img.copy(), ob.lifted = true;
        QPainter p(&img);
        draw(&p);
    }

    QRect reach() const {
        const qreal w = sizes.value(Form, 3) + 2;
        const QRectF b = ob.box.isNull() ? ob.points.boundingRect() : ob.box.normalized();
        return b.adjusted(-w, -w, w, w).toAlignedRect();
    }

    void draw(QPainter *p) const {
        if (ob.kind == Object::Picture) {
            QImage i = ob.picture;
            if (see) {
                i = i.convertToFormat(QImage::Format_ARGB32);
                for (int y = 0; y < i.height(); ++y) for (auto *q = reinterpret_cast<QRgb *>(i.scanLine(y)), *z = q + i.width(); q < z; ++q) if ((*q | 0xff000000) == c2.rgb()) *q = 0;
            }
            p->setRenderHint(QPainter::SmoothPixmapTransform, ob.box.size() != QSizeF(i.size()));
            return p->drawImage(ob.box, i);
        }
        QPainterPath s;
        const QRectF b = ob.box;
        if (!ob.points.isEmpty()) {
            QPolygonF q = ob.points;
            if (!b.isNull()) q = (QTransform::fromScale(b.width(), b.height()) * QTransform::fromTranslate(b.x(), b.y())).map(q);
            if (ob.shape == Curve && q.size() == 4) s.moveTo(q[0]), s.cubicTo(q[1], q[2], q[3]);
            else s.addPolygon(q);
            if (ob.shape == Polygon && !b.isNull()) s.closeSubpath();
        } else {
            const QRectF n = b.normalized();
            s = figure(ob.shape, n);
            const QPointF c = n.center();
            s = (QTransform::fromTranslate(-c.x(), -c.y()) * QTransform::fromScale(b.width() < 0 ? -1 : 1, b.height() < 0 ? -1 : 1) * QTransform::fromTranslate(c.x(), c.y())).map(s);
        }
        const int w = sizes.value(Form, 3);
        const QColor a = second ? c2 : c1, z = second ? c1 : c2;
        p->setRenderHint(QPainter::Antialiasing);
        if (w % 2 && line != None) p->translate(.5, .5);
        if (fill != None && ob.shape != Line && ob.shape != Curve && !(ob.shape == Polygon && b.isNull())) p->fillPath(s, inked(z, fill));
        if (line != None || ob.shape == Line || ob.shape == Curve) p->strokePath(s, QPen(inked(a, line == None ? Solid : line), w, Qt::SolidLine, Qt::RoundCap, ob.shape < 3 || ob.shape == Rounded ? Qt::RoundJoin : Qt::MiterJoin));
        if (w % 2 && line != None) p->translate(-.5, -.5);
    }

    void enclose() {
        QRectF b = ob.points.boundingRect();
        if (ob.shape == Curve) { QPainterPath s; s.moveTo(ob.points[0]), s.cubicTo(ob.points[1], ob.points[2], ob.points[3]); b = s.boundingRect(); }
        b.setSize(b.size().expandedTo({1, 1}));
        for (auto &q : ob.points) q = {(q.x() - b.x()) / b.width(), (q.y() - b.y()) / b.height()};
        ob.box = b;
        mode = Idle;
        emit measured(sizeOfPick()), emit changed();
    }

    void bend(QPointF p) {
        if (bends == 0) ob.points[1] = ob.points[2] = p;
        else ob.points[2] = p;
    }

    void scale(QPointF p, bool keep) {
        QRectF b = from;
        const qreal x = std::round(p.x()), y = std::round(p.y());
        if (held == 0 || held == 6 || held == 7) b.setLeft(x);
        if (held == 2 || held == 3 || held == 4) b.setRight(x);
        if (held == 0 || held == 1 || held == 2) b.setTop(y);
        if (held == 4 || held == 5 || held == 6) b.setBottom(y);
        if (keep && held % 2 == 0 && from.width() && from.height()) {
            const qreal h = b.width() * from.height() / from.width();
            held < 3 ? b.setTop(b.bottom() - h) : b.setBottom(b.top() + h);
        }
        if (ob.kind != Object::Figure) {
            if (b.width() < 1) b.setWidth(1);
            if (b.height() < 1) b.setHeight(1);
        }
        lift();
        ob.box = b;
        place();
    }

    void hover(QPointF v) {
        static const Qt::CursorShape sides[8] = {Qt::SizeFDiagCursor, Qt::SizeVerCursor, Qt::SizeBDiagCursor, Qt::SizeHorCursor, Qt::SizeFDiagCursor, Qt::SizeVerCursor, Qt::SizeBDiagCursor, Qt::SizeHorCursor};
        if (holds()) {
            for (int i = 0; i < 8; ++i) if (QRectF(grip(i) - QPointF(5, 5), QSizeF(10, 10)).contains(v)) return viewport()->setCursor(sides[i]);
            if (toView(ob.box.normalized()).adjusted(-3, -3, 3, 3).contains(v)) return viewport()->setCursor(Qt::SizeAllCursor);
        } else for (int i : {3, 4, 5}) if (QRectF(edge(i) - QPointF(6, 6), QSizeF(12, 12)).contains(v)) return viewport()->setCursor(sides[i]);
        QRectF(fromImage({0, 0}), QSizeF(img.size()) * zoom).contains(v) ? viewport()->setCursor(shown) : viewport()->setCursor(Qt::ArrowCursor);
    }

    QCursor shown;
    void aim() {
        auto from = [&](const char *name, QPoint hot) { return QCursor(look::icon(QLatin1String(name)).pixmap(QSize(24, 24), devicePixelRatioF()), hot.x(), hot.y()); };
        switch (tool) {
        case Pencil: shown = from("draw-freehand", {2, 21}); break;
        case Fill: shown = from("fill-color", {3, 20}); break;
        case Picker: shown = from("color-picker", {2, 21}); break;
        case Magnifier: shown = from("zoom-in", {9, 9}); break;
        case Words: shown = Qt::IBeamCursor; break;
        case Eraser: {
            const int s = std::clamp(int(width() * zoom), 4, 80);
            QPixmap m(s + 2, s + 2);
            m.fill(c2);
            QPainter p(&m);
            p.drawRect(0, 0, s + 1, s + 1);
            p.end();
            shown = QCursor(m);
            break;
        }
        default: shown = Qt::CrossCursor;
        }
        viewport()->setCursor(shown);
    }

    void stroke(QPointF a, QPointF b) {
        const int w = width();
        const QColor c = second ? c2 : c1;
        QRectF hit = QRectF(QPointF(std::min(a.x(), b.x()), std::min(a.y(), b.y())), QPointF(std::max(a.x(), b.x()), std::max(a.y(), b.y()))).adjusted(-w - 2, -w - 2, w + 2, w + 2);
        if (tool == Pencil) {
            QPainter p(&img);
            p.setPen(QPen(c, w, Qt::SolidLine, w > 2 ? Qt::RoundCap : Qt::SquareCap));
            const QPoint i(int(std::floor(a.x())), int(std::floor(a.y()))), j(int(std::floor(b.x())), int(std::floor(b.y())));
            i == j && w == 1 ? p.drawPoint(i) : p.drawLine(i, j);
        } else if (tool == Eraser) {
            const int n = std::max(1, int(std::max(std::abs(b.x() - a.x()), std::abs(b.y() - a.y()))));
            for (int k = 0; k <= n; ++k) {
                const QRect r = QRect(int(a.x() + (b.x() - a.x()) * k / n - w / 2.0), int(a.y() + (b.y() - a.y()) * k / n - w / 2.0), w, w) & img.rect();
                for (int y = r.top(); y <= r.bottom(); ++y) for (int x = r.left(); x <= r.right(); ++x) if (auto *q = reinterpret_cast<QRgb *>(img.scanLine(y)) + x; !second || (*q | 0xff000000) == c1.rgb()) *q = c2.rgb();
            }
        } else {
            QPainter p(&layer);
            p.setRenderHint(QPainter::Antialiasing);
            auto run = [&](const QBrush &q, qreal width, Qt::PenCapStyle cap = Qt::RoundCap) {
                p.setPen(QPen(q, width, Qt::SolidLine, cap, Qt::RoundJoin));
                a == b ? p.drawPoint(a) : p.drawLine(a, b);
            };
            const qreal step = std::hypot(b.x() - a.x(), b.y() - a.y());
            QPainter::CompositionMode how = QPainter::CompositionMode_SourceOver;
            qreal strong = 1;
            switch (brush) {
            case 1: case 2: {
                const QPointF v = QPointF(.7071, brush == 1 ? -.7071 : .7071) * (w / 2.0);
                p.setPen(QPen(c, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.setBrush(c);
                p.drawPolygon(QPolygonF{a - v, a + v, b + v, b - v});
                break;
            }
            case 3:
                p.setRenderHint(QPainter::Antialiasing, false);
                p.setPen(c);
                for (int i = 0, n = 3 + w / 2 + int(step / 3); i < n; ++i) {
                    const qreal t = rnd.generateDouble() * 2 * M_PI, d = std::sqrt(rnd.generateDouble()) * w, k = rnd.generateDouble();
                    p.drawPoint(a + (b - a) * k + QPointF(std::cos(t) * d, std::sin(t) * d));
                }
                break;
            case 4:
                for (const auto &q : std::as_const(bristles)) {
                    p.setPen(QPen(QColor::fromHslF(std::max(0.f, c.hslHueF()), c.hslSaturationF(), std::clamp(c.lightnessF() + float(q.tone * .42), 0.f, 1.f), .82f), q.width, Qt::SolidLine, Qt::RoundCap));
                    a == b ? p.drawPoint(a + q.at) : p.drawLine(a + q.at, b + q.at);
                }
                break;
            case 5: run(grain(c, Crayon), w); break;
            case 6: run(c, w, Qt::SquareCap), how = QPainter::CompositionMode_Multiply, strong = .72; break;
            case 7: run(grain(c, Natural), std::max(2.0, w * .5)); break;
            case 8: {
                const qreal gap = std::max(1.0, w / 9.0);
                p.setPen(Qt::NoPen);
                for (qreal d = 0; d <= step; d += gap) {
                    const QPointF q = step > 0 ? a + (b - a) * (d / step) : a;
                    const qreal run_ = std::max(.12, 1 - far / (w * 34.0));
                    QRadialGradient g(q, w / 2.0);
                    QColor k = c;
                    k.setAlphaF(float(.20 * run_)), g.setColorAt(0, k), g.setColorAt(.72, k);
                    k.setAlphaF(float(.26 * run_)), g.setColorAt(.88, k);
                    k.setAlphaF(0), g.setColorAt(1, k);
                    p.setBrush(g), p.drawEllipse(q, w / 2.0, w / 2.0);
                    far += gap;
                }
                how = QPainter::CompositionMode_Multiply, strong = .9;
                break;
            }
            default: run(c, w);
            }
            p.end();
            const QRect r = hit.toAlignedRect() & img.rect();
            QPainter q(&img);
            q.setCompositionMode(QPainter::CompositionMode_Source), q.drawImage(r.topLeft(), base, r);
            q.setCompositionMode(how), q.setOpacity(strong), q.drawImage(r.topLeft(), layer, r);
        }
        viewport()->update(QRectF(fromImage(hit.topLeft()), hit.size() * zoom).toAlignedRect().adjusted(-2, -2, 2, 2));
    }

    static void flood(QImage &i, QPoint at, QRgb to) {
        const int w = i.width(), h = i.height();
        auto row = [&](int y) { return reinterpret_cast<QRgb *>(i.scanLine(y)); };
        const QRgb was = row(at.y())[at.x()];
        if ((was | 0xff000000) == (to | 0xff000000)) return;
        QList<QPoint> list{at};
        while (!list.isEmpty()) {
            const QPoint p = list.takeLast();
            QRgb *r = row(p.y());
            if (r[p.x()] != was) continue;
            int l = p.x(), z = p.x();
            while (l > 0 && r[l - 1] == was) --l;
            while (z + 1 < w && r[z + 1] == was) ++z;
            for (int x = l; x <= z; ++x) r[x] = to;
            for (int y : {p.y() - 1, p.y() + 1}) {
                if (y < 0 || y >= h) continue;
                const QRgb *n = row(y);
                for (int x = l; x <= z; ++x) if (n[x] == was && (x == l || n[x - 1] != was)) list << QPoint(x, y);
            }
        }
    }

    void write(QRectF r) {
        base = img.copy();
        words = new QTextEdit(viewport());
        words->setFrameShape(QFrame::NoFrame);
        words->setAcceptRichText(false);
        words->document()->setDocumentMargin(0);
        words->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff), words->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        ob = {Object::Text, r, {}, {}, true, 0, {}};
        dress();
        if (r.height() < 1) ob.box.setHeight(QFontMetricsF(words->document()->defaultFont()).height() / zoom + 4);
        connect(words, &QTextEdit::textChanged, this, [this] {
            const qreal h = words->document()->size().height() / zoom + 2;
            if (h > ob.box.height()) ob.box.setHeight(std::ceil(h)), place(), viewport()->update();
        });
        place();
        words->show(), words->setFocus();
        emit changed();
    }

    void dress() {
        QFont f = font;
        f.setPixelSize(std::max(1, int(std::round(font.pointSizeF() * 96 / 72 * zoom))));
        words->document()->setDefaultFont(f);
        QPalette q = words->palette();
        q.setColor(QPalette::Text, c1), q.setColor(QPalette::Base, solid ? c2 : QColor(Qt::transparent));
        words->setPalette(q);
        words->viewport()->setAutoFillBackground(solid);
    }

    void place() {
        if (!words) return;
        dress();
        words->setGeometry(toView(ob.box).toAlignedRect().adjusted(3, 3, -3, -3));
    }

    void print(QPainter *p) {
        QTextDocument d;
        QFont f = font;
        f.setPixelSize(int(std::round(font.pointSizeF() * 96 / 72)));
        d.setDefaultFont(f);
        d.setDocumentMargin(0);
        d.setPlainText(words->toPlainText());
        d.setTextWidth(ob.box.width() - 6 / zoom);
        if (solid) p->fillRect(ob.box, c2);
        p->translate(ob.box.topLeft() + QPointF(3, 3) / zoom);
        QAbstractTextDocumentLayout::PaintContext c;
        c.palette.setColor(QPalette::Text, c1);
        d.documentLayout()->draw(p, c);
    }

    void measure(QPainter *p, const QRect &view) const {
        const QPointF o = fromImage({0, 0});
        p->fillRect(0, 0, view.width(), 20, look::tone(0xf5f8fc)), p->fillRect(0, 0, 20, view.height(), look::tone(0xf5f8fc));
        p->setPen(look::tone(0xa9b9cc));
        p->drawLine(20, 20, view.width(), 20), p->drawLine(20, 20, 20, view.height());
        qreal unit = 100;
        while (unit * zoom > 160) unit /= unit > 50 ? 2 : 5;
        while (unit * zoom < 50) unit *= 2;
        p->setFont(look::font(7));
        p->setPen(look::tone(0x5c7191));
        for (int i = std::max(0, int(-o.x() / zoom / unit)); o.x() + i * unit * zoom < view.width(); ++i) {
            const qreal x = o.x() + i * unit * zoom;
            if (x < 20) continue;
            p->drawLine(QPointF(x, 2), QPointF(x, 20)), p->drawText(QPointF(x + 2, 10), QString::number(int(i * unit)));
            for (int k = 1; k < 10; ++k) p->drawLine(QPointF(x + k * unit * zoom / 10, k == 5 ? 13 : 16), QPointF(x + k * unit * zoom / 10, 20));
        }
        for (int i = std::max(0, int(-o.y() / zoom / unit)); o.y() + i * unit * zoom < view.height(); ++i) {
            const qreal y = o.y() + i * unit * zoom;
            if (y < 20) continue;
            p->drawLine(QPointF(2, y), QPointF(20, y));
            p->save(), p->translate(10, y + 2), p->rotate(90), p->drawText(QPointF(0, 0), QString::number(int(i * unit))), p->restore();
            for (int k = 1; k < 10; ++k) p->drawLine(QPointF(k == 5 ? 13 : 16, y + k * unit * zoom / 10), QPointF(20, y + k * unit * zoom / 10));
        }
        p->fillRect(0, 0, 20, 20, look::tone(0xf5f8fc));
    }
};

class Colors : public QWidget {
    Q_OBJECT
public:
    explicit Colors(const QList<QColor> &own, QWidget *parent = nullptr) : QWidget(parent), own(own) {
        setFixedSize(222, 66);
        setMouseTracking(true);
    }
    QList<QColor> own;

signals:
    void picked(QColor c, bool second);

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        for (int i = 0; i < 30; ++i) {
            const QRect r = cell(i);
            const QColor c = color(i);
            p.setPen(look::tone(i == hot && c.isValid() ? 0x3c7fb1 : 0xa3b3c8));
            p.setBrush(look::tone(i == hot && c.isValid() ? 0xd9f0fc : 0xffffff));
            p.drawRect(r.adjusted(0, 0, -1, -1));
            if (c.isValid()) p.fillRect(r.adjusted(2, 2, -2, -2), c);
            else p.fillRect(r.adjusted(2, 2, -2, -2), look::tone(0xf0f4fa));
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override { hot = -1; for (int i = 0; i < 30; ++i) if (cell(i).contains(e->pos())) hot = i; update(); }
    void leaveEvent(QEvent *) override { hot = -1, update(); }
    void mousePressEvent(QMouseEvent *e) override {
        for (int i = 0; i < 30; ++i) if (cell(i).contains(e->pos()) && color(i).isValid()) emit picked(color(i), e->button() == Qt::RightButton);
    }

private:
    int hot = -1;
    static QRect cell(int i) { return {1 + i % 10 * 22, i / 10 * 22 + 1, 20, 20}; }
    QColor color(int i) const { return i < 20 ? QColor(swatches[i]) : own.value(i - 20); }
};

class Foot : public QWidget {
public:
    Foot() { setFixedHeight(25); }
    QString at, pick, size, disk;

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), look::vertical(rect(), {{0, 0xfff5f9fd}, {1, 0xffe3ebf6}}));
        p.fillRect(0, 0, width(), 1, look::tone(0xbccbdd));
        const QColor ink = look::tone(0x1e395b), soft = look::tone(0x5c7191);
        const QString text[4] = {at, pick, size, disk};
        const int x[5] = {6, 146, 286, 426, 566};
        p.setRenderHint(QPainter::Antialiasing);
        for (int i = 0; i < 4; ++i) {
            if (x[i] + 60 > width() - 190) break;
            const QPointF o(x[i], 5);
            p.setPen(QPen(soft, 1.2));
            p.setBrush(Qt::NoBrush);
            if (i == 0) p.drawLine(o + QPointF(8, 1), o + QPointF(8, 15)), p.drawLine(o + QPointF(1, 8), o + QPointF(15, 8));
            else if (i == 1) { QPen d(soft, 1.2); d.setDashPattern({2, 1.6}); p.setPen(d), p.drawRect(QRectF(o + QPointF(1.5, 2.5), QSizeF(13, 11))); }
            else if (i == 2) {
                p.drawRect(QRectF(o + QPointF(1.5, 1.5), QSizeF(9, 9)));
                p.drawLine(o + QPointF(1.5, 14), o + QPointF(10.5, 14)), p.drawLine(o + QPointF(14, 1.5), o + QPointF(14, 10.5));
            } else look::icon(QStringLiteral("document-save")).paint(&p, QRect(x[i], 5, 16, 16));
            p.setPen(ink);
            p.drawText(QRect(x[i] + 22, 0, 112, 25), Qt::AlignVCenter, text[i]);
            p.fillRect(QRectF(x[i + 1] - 8, 4, 1, 17), look::tone(0xc3d0e1)), p.fillRect(QRectF(x[i + 1] - 7, 4, 1, 17), look::etch(190));
        }
    }
};

class Paint : public QWidget {
    Q_OBJECT
public:
    explicit Paint(const QString &path) {
        setAttribute(Qt::WA_DeleteOnClose);
        setAcceptDrops(true);
        look::remember(this, QStringLiteral("paint"), {1040, 700}, true);
        setMinimumSize(420, 320);
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0), v->setSpacing(0);
        v->addWidget(bar = new Ribbon(this)), v->addWidget(sheet = new Sheet, 1), v->addWidget(foot = new Foot);
        auto *zoom = new ZoomBar({.125, .25, .5, 1, 2, 3, 4, 5, 6, 7, 8}, foot);
        auto *f = new QHBoxLayout(foot);
        f->setContentsMargins(0, 1, 6, 0), f->addStretch(), f->addWidget(zoom);
        connect(zoom, &ZoomBar::changed, sheet, [this](qreal z) { sheet->setZoom(z); });
        connect(sheet, &Sheet::zoomed, zoom, &ZoomBar::setValue);
        foot->setVisible(conf.value("status", true).toBool());

        for (const auto &c : conf.value("colors").toStringList()) own << QColor(c);
        files(), home(), view(), text();
        connect(sheet, &Sheet::changed, this, &Paint::sync);
        connect(sheet, &Sheet::moved, this, [this](QPoint p) { foot->at = p.x() < 0 ? QString() : tr("%1, %2px").arg(p.x()).arg(p.y()), foot->update(); });
        connect(sheet, &Sheet::measured, this, [this](QSize s) { foot->pick = s.isEmpty() ? QString() : tr("%1 × %2px").arg(s.width()).arg(s.height()), foot->update(); });
        connect(sheet, &Sheet::colored, this, [this](bool second, QColor c) { (second ? sheet->c2 : sheet->c1) = c, sync(); });
        connect(sheet, &Sheet::done, this, [this](int) { sync(); });
        connect(QApplication::clipboard(), &QClipboard::dataChanged, this, &Paint::sync);
        sheet->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(sheet, &QWidget::customContextMenuRequested, this, [this](QPoint p) {
            if (sheet->tool != Select && sheet->tool != Lasso) return;
            QMenu m(this);
            m.addActions({cut, copy, paste}), m.addSeparator();
            m.addActions({crop, all, invert, del}), m.addSeparator();
            m.addMenu(turn->menu())->setText(tr("Rotate"));
            m.addAction(size);
            m.exec(sheet->viewport()->mapToGlobal(p));
        });
        path.isEmpty() ? sync() : load(path);
        sheet->setFocus();
    }

protected:
    void closeEvent(QCloseEvent *e) override {
        if (!keep()) return e->ignore();
        QStringList l;
        for (const auto &c : std::as_const(own)) l << c.name();
        conf.setValue("colors", l);
        e->accept();
    }
    void dragEnterEvent(QDragEnterEvent *e) override { if (e->mimeData()->hasUrls() || e->mimeData()->hasImage()) e->acceptProposedAction(); }
    void dropEvent(QDropEvent *e) override {
        if (const auto u = e->mimeData()->urls().value(0); u.isLocalFile()) { if (keep()) load(u.toLocalFile()); }
        else sheet->paste(qvariant_cast<QImage>(e->mimeData()->imageData()));
    }

private:
    QSettings conf{QStringLiteral("heptane-paint")};
    Ribbon *bar;
    Sheet *sheet;
    Foot *foot;
    QString name;
    QList<QColor> own;
    QList<Colors *> palettes;
    QList<RibbonButton *> swatch;
    QAction *undo, *redo, *save, *cut, *copy, *paste, *all, *invert, *del, *crop, *turn, *size, *see, *picks, *brushes, *outline, *fill, *sizes, *one, *two;
    QActionGroup *tools;
    GalleryBox *shapes;
    Gallery *strokes, *widths;
    int words = 0;
    bool to2 = false;
    std::unique_ptr<QPrinter> out;

    QAction *make(const QString &icon, const QString &text, const QKeySequence &key = {}, std::function<void()> f = {}) {
        auto *a = new QAction(look::icon(icon), text, this);
        a->setShortcut(key);
        if (f) connect(a, &QAction::triggered, this, f);
        addAction(a);
        return a;
    }

    void files() {
        auto kind = [this](const QString &t, const QString &note, const QString &ext, const QString &icon) {
            auto *a = make(icon, t, {}, [this, ext] { store({}, ext); });
            a->setStatusTip(note);
            return a;
        };
        auto *fresh = make("document-new", tr("&New"), QKeySequence::New, [this] { if (keep()) blank(); });
        auto *open = make("document-open", tr("&Open"), QKeySequence::Open, [this] {
            if (!keep()) return;
            const QString p = QFileDialog::getOpenFileName(this, tr("Open"), folder(), tr("All Picture Files (*.png *.jpg *.jpeg *.bmp *.gif *.tif *.tiff *.webp *.ico *.dib);;All Files (*)"));
            if (!p.isEmpty()) load(p);
        });
        save = make("document-save", tr("&Save"), QKeySequence::Save, [this] { store(name, "png"); });
        auto *as = make("document-save-as", tr("Save &as"), QKeySequence(Qt::Key_F12), [this] { store({}, "png"); });
        auto *print = make("document-print", tr("P&rint"), QKeySequence::Print, [this] { sheet->settle(); if (prints::ask(printer(), this, 1)) lay(printer()); });
        auto *page = make("document-properties", tr("Page set&up"), {}, [this] { prints::setup(printer(), this); });
        page->setStatusTip(tr("Set the paper size, orientation, and margins."));
        auto *before = make("document-print-preview", tr("Print previe&w"), {}, [this] {
            sheet->settle();
            prints::preview(printer(), this, [this](QPrinter *p) { lay(p); });
        });
        before->setStatusTip(tr("Preview and change pages before printing."));
        auto *now = make("document-print", tr("&Print"), {}, [print] { print->trigger(); });
        now->setStatusTip(tr("Select a printer, number of copies, and other printing options."));
        auto *scan = make("scanner", tr("From s&canner or camera"), {}, [] { QProcess::startDetached("simple-scan", {}); });
        auto *mail = make("mail-message-new", tr("Send in &e-mail"), {}, [this] { if (settled()) QProcess::startDetached("xdg-email", {"--attach", name}); });
        auto wall = [this](const QString &t, const char *how, const QString &note) {
            auto *a = make("preferences-desktop-wallpaper", t, {}, [this, how] {
                if (settled()) QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall("org.heptane.Shell", "/Shell", "org.heptane.Shell", "Backdrop") << name << QString::fromLatin1(how));
            });
            a->setStatusTip(note);
            return a;
        };
        auto *walls = make("preferences-desktop-wallpaper", tr("Set as desktop &background"), {}, [this] { if (settled()) QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall("org.heptane.Shell", "/Shell", "org.heptane.Shell", "Backdrop") << name << "Fill"); });
        auto *props = make("document-properties", tr("Prop&erties"), QKeySequence(Qt::CTRL | Qt::Key_E), [this] { properties(); });
        auto *about = make("help-browser", tr("Abou&t Paint"), {}, [] { QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall("org.heptane.Shell", "/Shell", "org.heptane.Shell", "About")); });
        auto *leave = make("dialog-close", tr("E&xit"), {}, [this] { close(); });
        auto *m = new AppMenu({{fresh, {}, {}}, {open, {}, {}}, {save, {}, {}},
                               {as, tr("Save as"), {kind(tr("&PNG picture"), tr("Save a photo or drawing with high quality and use it on your computer or the web."), "png", "image-png"), kind(tr("&JPEG picture"), tr("Save a photo with good quality and use it on your computer, in e-mail, or the web."), "jpg", "image-jpeg"),
                                                    kind(tr("&BMP picture"), tr("Save any kind of picture with high quality and use it on your computer."), "bmp", "image-bmp"), kind(tr("&Other formats"), tr("Open the Save As dialog box to select from all possible file types."), {}, "document-save-as")}, true},
                               {print, tr("Preview and print the document"), {now, page, before}}, {scan, {}, {}}, {mail, {}, {}},
                               {walls, tr("Set as desktop background"), {wall(tr("&Fill"), "Fill", tr("Fill the entire screen with the picture.")), wall(tr("&Tile"), "Tile", tr("Tile the picture so it repeats and fills the entire screen.")), wall(tr("&Center"), "Center", tr("Center the picture in the middle of the screen."))}, true},
                               {props, {}, {}, true}, {about, {}, {}}, {leave, {}, {}}},
                              tr("Recent pictures"), this);
        m->recent = [this] { return conf.value("recent").toStringList(); };
        m->open = [this](const QString &p) { if (keep()) load(p); };
        bar->setFile(m);
        bar->help = [about] { about->trigger(); };
        undo = make("edit-undo", tr("Undo"), QKeySequence::Undo, [this] { sheet->undo(); });
        redo = make("edit-redo", tr("Redo"), QKeySequence(Qt::CTRL | Qt::Key_Y), [this] { sheet->redo(); });
        bar->setQuick({save, undo, redo});
    }

    void clip(int tab) {
        auto *g = bar->group(tab, tr("Clipboard"), "edit-paste", 0);
        g->addWidget(new RibbonButton(paste, RibbonButton::Large, true)), g->addWidget(Ribbon::stack({new RibbonButton(cut, RibbonButton::Small), new RibbonButton(copy, RibbonButton::Small)}));
    }

    void dyes(int tab) {
        auto *g = bar->group(tab, tr("Colors"), "color-management", 5);
        for (int i : {0, 1}) {
            auto *b = new RibbonButton(i ? two : one);
            b->art = [this, i](QPainter *p, const QRect &r) {
                const QRect q = i ? r.adjusted(5, 7, -5, -3) : r.adjusted(2, 2, -2, -2);
                p->setPen(QColor(0x8a9bb2)), p->setBrush(Qt::white), p->drawRect(q.adjusted(0, 0, -1, -1));
                p->fillRect(q.adjusted(2, 2, -2, -2), i ? sheet->c2 : sheet->c1);
            };
            swatch << b;
            g->addWidget(b);
        }
        auto *c = new Colors(own);
        connect(c, &Colors::picked, this, [this](QColor k, bool second) { ((second != to2) ? sheet->c2 : sheet->c1) = k, sheet->restyle(), sync(); });
        palettes << c;
        g->addSpacing(3), g->addWidget(c, 0, Qt::AlignTop), g->addSpacing(2);
        auto *e = new RibbonButton(edit());
        e->art = [](QPainter *p, const QRect &r) {
            QImage i(26, 26, QImage::Format_RGB32);
            for (int y = 0; y < 26; ++y) for (int x = 0; x < 26; ++x) i.setPixelColor(x, y, QColor::fromHslF(float(x) / 26, 1 - float(y) / 40, .5f + float(y) / 80));
            p->setPen(QColor(0x8a9bb2)), p->setBrush(Qt::white), p->drawRect(r.adjusted(1, 1, -2, -2));
            p->drawImage(r.topLeft() + QPoint(3, 3), i);
        };
        g->addWidget(e);
    }

    QAction *edit() {
        static QAction *a = nullptr;
        if (a && a->parent() == this) return a;
        return a = make({}, tr("Edit\ncolors"), {}, [this] {
            QColorDialog d(to2 ? sheet->c2 : sheet->c1, this);
            d.setWindowTitle(tr("Edit Colors"));
            if (d.exec() != QDialog::Accepted) return;
            const QColor c = d.selectedColor();
            (to2 ? sheet->c2 : sheet->c1) = c;
            if (std::ranges::none_of(swatches, [&](QRgb s) { return s == c.rgb(); }) && !own.contains(c)) {
                if (own.size() > 9) own.removeLast();
                own.prepend(c);
            }
            for (auto *p : std::as_const(palettes)) p->own = own, p->update();
            sheet->restyle(), sync();
        });
    }

    void home() {
        const int tab = bar->tab(tr("Home"));
        paste = make("edit-paste", tr("Paste"), QKeySequence::Paste, [this] { sheet->paste(QApplication::clipboard()->image()); });
        cut = make("edit-cut", tr("Cut"), QKeySequence::Cut, [this] { copy->trigger(), sheet->remove(); });
        copy = make("edit-copy", tr("Copy"), QKeySequence::Copy, [this] { if (sheet->picked()) QApplication::clipboard()->setImage(sheet->copy()); });
        auto *from = new QMenu(this);
        from->addAction(paste);
        from->addAction(make("document-open", tr("Paste &from"), {}, [this] {
            const QString p = QFileDialog::getOpenFileName(this, tr("Paste From"), folder());
            if (!p.isEmpty()) sheet->paste(read(p));
        }));
        auto *stick = new QAction(paste->icon(), paste->text(), this);
        connect(stick, &QAction::triggered, paste, &QAction::trigger);
        connect(paste, &QAction::changed, stick, [this, stick] { stick->setEnabled(paste->isEnabled()); });
        stick->setMenu(from);
        std::swap(paste, stick);
        clip(tab);

        tools = new QActionGroup(this);
        auto tool = [this](Tool t, const QString &icon, const QString &text) {
            auto *a = make(icon, text, {}, [this, t] { sheet->use(t); });
            a->setCheckable(true), a->setData(t), tools->addAction(a);
            return a;
        };
        auto *g = bar->group(tab, tr("Image"), "select-rectangular", 1);
        picks = tool(Select, "select-rectangular", tr("Select"));
        auto *m = new QMenu(this);
        m->addSection(tr("Selection shapes"));
        m->addAction(look::icon("select-rectangular"), tr("&Rectangular selection"), this, [this] { picks->setData(Select), sheet->use(Select); });
        m->addAction(look::icon("draw-path"), tr("&Free-form selection"), this, [this] { picks->setData(Lasso), sheet->use(Lasso); });
        m->addSection(tr("Selection options"));
        all = make("edit-select-all", tr("Select &all"), QKeySequence::SelectAll, [this] { sheet->all(); });
        invert = make("edit-select", tr("&Invert selection"), {}, [this] { sheet->invert(); });
        del = make("edit-delete", tr("&Delete"), {}, [this] { sheet->remove(); });
        see = make({}, tr("&Transparent selection"), {}, [this] { sheet->see = see->isChecked(), sheet->viewport()->update(); });
        see->setCheckable(true);
        m->addActions({all, invert, del, see});
        disconnect(picks, &QAction::triggered, nullptr, nullptr);
        connect(picks, &QAction::triggered, this, [this] { sheet->use(Tool(picks->data().toInt())); });
        picks->setMenu(m);
        g->addWidget(new RibbonButton(picks, RibbonButton::Large, true));
        crop = make("transform-crop", tr("Crop"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_X), [this] { sheet->crop(); });
        size = make("transform-scale", tr("Resize"), QKeySequence(Qt::CTRL | Qt::Key_W), [this] { resizeSkew(); });
        turn = make("object-rotate-right", tr("Rotate"));
        auto *r = new QMenu(this);
        auto spin = [&](const char *icon, const QString &t, const QTransform &x) { r->addAction(look::icon(icon), t, this, [this, x] { sheet->turn(x); }); };
        spin("object-rotate-right", tr("Rotate &right 90°"), QTransform().rotate(90)), spin("object-rotate-left", tr("Rotate &left 90°"), QTransform().rotate(-90)), spin("transform-rotate", tr("Ro&tate 180°"), QTransform().rotate(180));
        spin("object-flip-vertical", tr("Flip &vertical"), QTransform::fromScale(1, -1)), spin("object-flip-horizontal", tr("Flip &horizontal"), QTransform::fromScale(-1, 1));
        turn->setMenu(r);
        g->addWidget(Ribbon::stack({new RibbonButton(crop, RibbonButton::Small), new RibbonButton(size, RibbonButton::Small), new RibbonButton(turn, RibbonButton::Small)}));

        g = bar->group(tab, tr("Tools"), "draw-freehand", 3);
        auto *grid = new QWidget;
        auto *l = new QGridLayout(grid);
        l->setContentsMargins(0, 9, 0, 9), l->setSpacing(3);
        const std::tuple<Tool, const char *, QString> six[] = {{Pencil, "draw-freehand", tr("Pencil")}, {Fill, "fill-color", tr("Fill with color")}, {Words, "draw-text", tr("Text")}, {Eraser, "draw-eraser", tr("Eraser")}, {Picker, "color-picker", tr("Color picker")}, {Magnifier, "zoom", tr("Magnifier")}};
        for (int i = 0; i < 6; ++i) l->addWidget(new RibbonButton(tool(std::get<0>(six[i]), QLatin1String(std::get<1>(six[i])), std::get<2>(six[i])), RibbonButton::Tiny), i / 3, i % 3);
        g->addWidget(grid);

        g = bar->group(tab, tr(" "), {}, 99);
        brushes = tool(Brush, {}, tr("Brushes"));
        strokes = new Gallery(4, {42, 42}, {tr("Brush"), tr("Calligraphy brush 1"), tr("Calligraphy brush 2"), tr("Airbrush"), tr("Oil brush"), tr("Crayon"), tr("Marker"), tr("Natural pencil"), tr("Watercolor brush")}, [](QPainter *p, const QRect &r, int i) { dab(p, r.adjusted(5, 5, -5, -5), i); });
        connect(strokes, &Gallery::picked, this, [this](int i) { sheet->brush = i, sheet->use(Brush), sync(); });
        brushes->setMenu(Gallery::menu(strokes, this));
        auto *b = new RibbonButton(brushes, RibbonButton::Large, true);
        b->art = [this](QPainter *p, const QRect &q) { dab(p, q, sheet->brush); };
        g->addWidget(b);

        g = bar->group(tab, tr("Shapes"), "draw-polygon", 2);
        shapes = new GalleryBox(new Gallery(7, {20, 20}, {tr("Line"), tr("Curve"), tr("Oval"), tr("Rectangle"), tr("Rounded rectangle"), tr("Polygon"), tr("Triangle"), tr("Right triangle"), tr("Diamond"), tr("Pentagon"), tr("Hexagon"), tr("Right arrow"), tr("Left arrow"), tr("Up arrow"), tr("Down arrow"), tr("Four-point star"), tr("Five-point star"), tr("Six-point star"), tr("Rounded rectangular callout"), tr("Oval callout"), tr("Cloud callout"), tr("Heart"), tr("Lightning")}, [](QPainter *p, const QRect &r, int i) { sketch(p, r, i); }), 3);
        connect(shapes, &GalleryBox::picked, this, [this](int i) { sheet->shape = i, sheet->use(Form), sync(); });
        g->addWidget(shapes, 0, Qt::AlignTop);
        auto inks = [&](QAction *&a, const QString &t, const QString &none, Ink Sheet::*slot, const char *icon) {
            a = make(icon, t);
            auto *k = new QMenu(this);
            auto *set = new QActionGroup(k);
            const QString names[] = {none, tr("Solid color"), tr("Crayon"), tr("Marker"), tr("Oil"), tr("Natural pencil"), tr("Watercolor")};
            for (int i = 0; i < 7; ++i) {
                auto *q = k->addAction(names[i], this, [this, i, slot] { sheet->*slot = Ink(i), sheet->viewport()->update(); });
                q->setCheckable(true), q->setChecked(sheet->*slot == Ink(i)), set->addAction(q);
            }
            a->setMenu(k);
        };
        inks(outline, tr("Outline"), tr("No outline"), &Sheet::line, "format-stroke-color"), inks(fill, tr("Fill"), tr("No fill"), &Sheet::fill, "format-fill-color");
        g->addSpacing(2), g->addWidget(Ribbon::stack({new RibbonButton(outline, RibbonButton::Small), new RibbonButton(fill, RibbonButton::Small)}));

        g = bar->group(tab, tr(" "), {}, 99);
        sizes = make({}, tr("Size"));
        widths = new Gallery(1, {170, 34}, {{}, {}, {}, {}}, [this](QPainter *p, const QRect &r, int i) {
            const int w = Sheet::widths(sheet->key()).value(i);
            p->fillRect(QRectF(r.left() + 14, r.center().y() - std::min(w, 26) / 2.0, r.width() - 28, std::min(w, 26)), look::tone(0x222222));
        });
        connect(widths, &Gallery::picked, this, [this](int i) { sheet->sizes[sheet->key()] = Sheet::widths(sheet->key()).value(i), sheet->restyle(), sync(); });
        sizes->setMenu(Gallery::menu(widths, this));
        auto *s = new RibbonButton(sizes);
        s->art = [](QPainter *p, const QRect &q) { for (int i = 0, y = 4; i < 4; ++i, y += i * 2 + 3) p->fillRect(QRect(q.left() + 3, q.top() + y, 26, i * 2 + 1 - (i > 2)), look::tone(0x2b3a50)); };
        g->addWidget(s);

        one = make({}, tr("Color\n1"), {}, [this] { to2 = false, sync(); }), two = make({}, tr("Color\n2"), {}, [this] { to2 = true, sync(); });
        one->setCheckable(true), two->setCheckable(true);
        dyes(tab);
        for (auto [k, by] : {std::pair{Qt::Key_Plus, 1}, {Qt::Key_Minus, -1}}) make({}, {}, QKeySequence(Qt::CTRL | k), [this, by] {
            const auto l = Sheet::widths(sheet->key());
            if (l.isEmpty()) return;
            sheet->sizes[sheet->key()] = std::clamp(sheet->width() + by, 1, 80), sheet->restyle();
        });
    }

    static void dab(QPainter *p, const QRect &r, int i) {
        p->setRenderHint(QPainter::Antialiasing);
        const QColor paint(0x2b6cc4);
        QPainterPath s;
        s.moveTo(r.left() + 3, r.bottom() - 6), s.cubicTo(r.left() + r.width() * .3, r.top() - 2, r.left() + r.width() * .55, r.bottom() + 6, r.right() - 3, r.top() + 7);
        switch (i) {
        case 1: case 2: {
            p->setPen(Qt::NoPen), p->setBrush(paint);
            const QPointF v(3, i == 1 ? -3 : 3);
            for (qreal t = 0; t <= 1; t += .02) { const QPointF a = s.pointAtPercent(t), b = s.pointAtPercent(std::min(1.0, t + .03)); p->drawPolygon(QPolygonF{a - v, a + v, b + v, b - v}); }
            break;
        }
        case 3: {
            QRandomGenerator g(3);
            p->setPen(QPen(paint, 1));
            for (int k = 0; k < 190; ++k) { const qreal a = g.generateDouble() * 6.283, d = std::sqrt(g.generateDouble()) * 5.5; p->drawPoint(s.pointAtPercent(g.generateDouble()) + QPointF(std::cos(a) * d, std::sin(a) * d)); }
            break;
        }
        case 4: for (int k = -3; k <= 3; ++k) p->strokePath(s.translated(0, k * 1.5), QPen(QColor(0x2b6cc4).lighter(100 + (k * 37 % 5) * 14), 1.8, Qt::SolidLine, Qt::RoundCap)); break;
        case 5: p->strokePath(s, QPen(QBrush(grain(paint, Crayon)), 8, Qt::SolidLine, Qt::RoundCap)); break;
        case 6: p->strokePath(s, QPen(QColor(0x2b, 0x6c, 0xc4, 170), 9, Qt::SolidLine, Qt::SquareCap)); break;
        case 7: p->strokePath(s, QPen(QBrush(grain(paint, Natural)), 4.5, Qt::SolidLine, Qt::RoundCap)); break;
        case 8: for (int k : {11, 8, 5}) p->strokePath(s, QPen(QColor(0x2b, 0x6c, 0xc4, 70), k, Qt::SolidLine, Qt::RoundCap)); break;
        default: p->strokePath(s, QPen(paint, 6, Qt::SolidLine, Qt::RoundCap));
        }
    }

    static void sketch(QPainter *p, const QRect &r, int i) {
        p->setRenderHint(QPainter::Antialiasing);
        const QRectF b = QRectF(r).adjusted(4, 5, -4, -5);
        p->setPen(QPen(QColor(0x2d5a96), 1.1, Qt::SolidLine, Qt::RoundCap, Qt::MiterJoin));
        p->setBrush(QColor(0xe6f0fb));
        if (i == Line) p->drawLine(b.topLeft(), b.bottomRight());
        else if (i == Curve) { QPainterPath s; s.moveTo(b.left(), b.bottom()), s.cubicTo(b.left() + 2, b.top() - 6, b.right() - 3, b.bottom() + 7, b.right(), b.top()); p->setBrush(Qt::NoBrush), p->drawPath(s); }
        else if (i == Polygon) p->drawPath(poly(b, {{0, .35}, {.42, 0}, {1, .25}, {.78, 1}, {.45, .62}, {.12, 1}}));
        else p->drawPath(figure(i, i == Oval || i == Box || i == Rounded ? b.adjusted(-1, 1, 1, -1) : b.adjusted(0, -1, 0, 1)));
    }

    void view() {
        const int tab = bar->tab(tr("View"));
        auto *g = bar->group(tab, tr("Zoom"));
        g->addWidget(new RibbonButton(make("zoom-in", tr("Zoom\nin"), QKeySequence(Qt::CTRL | Qt::Key_PageUp), [this] { sheet->step(1); })));
        g->addWidget(new RibbonButton(make("zoom-out", tr("Zoom\nout"), QKeySequence(Qt::CTRL | Qt::Key_PageDown), [this] { sheet->step(-1); })));
        g->addWidget(new RibbonButton(make("zoom-original", tr("100\n%"), {}, [this] { sheet->setZoom(1); })));
        g = bar->group(tab, tr("Show or hide"));
        auto check = [this](const QString &t, bool on, const QKeySequence &k, std::function<void(bool)> f) {
            auto *c = new QCheckBox(t);
            c->setChecked(on), c->setFixedHeight(22), c->setFocusPolicy(Qt::NoFocus);
            connect(c, &QCheckBox::toggled, this, f);
            if (!k.isEmpty()) make({}, {}, k, [c] { c->toggle(); });
            return c;
        };
        g->addSpacing(4);
        g->addWidget(Ribbon::stack({check(tr("Rulers"), false, QKeySequence(Qt::CTRL | Qt::Key_R), [this](bool on) { sheet->rulers = on, sheet->fit(); }), check(tr("Gridlines"), false, QKeySequence(Qt::CTRL | Qt::Key_G), [this](bool on) { sheet->grid = on, sheet->viewport()->update(); }), check(tr("Status bar"), !foot->isHidden(), {}, [this](bool on) { conf.setValue("status", on), foot->setVisible(on); })}));
        g = bar->group(tab, tr("Display"));
        g->addWidget(new RibbonButton(make("view-fullscreen", tr("Full\nscreen"), QKeySequence(Qt::Key_F11), [this] { full(); })));
        auto *t = make("view-preview", tr("Thumbnail"));
        t->setCheckable(true);
        connect(t, &QAction::toggled, this, [this, t](bool on) { mini(on, t); });
        g->addWidget(new RibbonButton(t));
    }

    void text() {
        const int tab = words = bar->tab(tr("Text"));
        clip(tab);
        auto *g = bar->group(tab, tr("Font"));
        auto *w = new QWidget;
        auto *l = new QGridLayout(w);
        l->setContentsMargins(3, 6, 3, 6), l->setSpacing(4);
        auto *f = new QFontComboBox;
        f->setCurrentFont(sheet->font), f->setFixedWidth(172), f->setFontFilters(QFontComboBox::ScalableFonts);
        auto *s = new QComboBox;
        s->setEditable(true), s->setFixedWidth(52);
        for (int i : {8, 9, 10, 11, 12, 14, 16, 18, 20, 22, 24, 26, 28, 36, 48, 72}) s->addItem(QString::number(i));
        s->setCurrentText(QString::number(sheet->font.pointSize()));
        connect(f, &QFontComboBox::currentFontChanged, this, [this](const QFont &x) { sheet->font.setFamily(x.family()), sheet->restyle(); });
        connect(s, &QComboBox::currentTextChanged, this, [this](const QString &x) { if (const int n = x.toInt(); n > 0) sheet->font.setPointSize(std::min(n, 500)), sheet->restyle(); });
        l->addWidget(f, 0, 0, 1, 5), l->addWidget(s, 0, 5);
        int c = 0;
        auto style = [&](const char *icon, const QString &t, void (QFont::*set)(bool), const QKeySequence &k) {
            auto *a = make(icon, t, k);
            a->setCheckable(true);
            connect(a, &QAction::toggled, this, [this, set](bool on) { (sheet->font.*set)(on), sheet->restyle(); });
            l->addWidget(new RibbonButton(a, RibbonButton::Tiny), 1, c++);
        };
        style("format-text-bold", tr("Bold"), &QFont::setBold, QKeySequence::Bold), style("format-text-italic", tr("Italic"), &QFont::setItalic, QKeySequence::Italic);
        style("format-text-underline", tr("Underline"), &QFont::setUnderline, QKeySequence::Underline), style("format-text-strikethrough", tr("Strikethrough"), &QFont::setStrikeOut, {});
        g->addWidget(w);
        g = bar->group(tab, tr("Background"));
        auto *set = new QActionGroup(this);
        auto *clear = make("select-rectangular", tr("Transparent"), {}, [this] { sheet->solid = false, sheet->restyle(); }), *full = make("fill-color", tr("Opaque"), {}, [this] { sheet->solid = true, sheet->restyle(); });
        for (auto *a : {full, clear}) a->setCheckable(true), set->addAction(a);
        clear->setChecked(true);
        g->addWidget(Ribbon::stack({new RibbonButton(full, RibbonButton::Small), new RibbonButton(clear, RibbonButton::Small)}));
        dyes(tab);
        bar->reveal(words, false);
        bar->go(0);
    }

    void sync() {
        const bool typing = sheet->editor();
        bar->reveal(words, typing);
        const auto k = sheet->key();
        for (auto *a : tools->actions()) a->setChecked(a == picks ? sheet->tool == Select || sheet->tool == Lasso : a->data().toInt() == sheet->tool);
        if (sheet->tool == Form) if (auto *a = tools->checkedAction()) a->setChecked(false);
        shapes->setCurrent(sheet->tool == Form ? sheet->shape : -1);
        outline->setEnabled(sheet->tool == Form), fill->setEnabled(sheet->tool == Form);
        strokes->setCurrent(sheet->brush);
        sizes->setEnabled(!Sheet::widths(k).isEmpty());
        widths->setCurrent(int(Sheet::widths(k).indexOf(sheet->width())));
        one->setChecked(!to2), two->setChecked(to2);
        const bool on = sheet->picked();
        cut->setEnabled(on), copy->setEnabled(on), del->setEnabled(on), crop->setEnabled(on), invert->setEnabled(on);
        paste->setEnabled(QApplication::clipboard()->mimeData() && QApplication::clipboard()->mimeData()->hasImage());
        undo->setEnabled(sheet->canUndo()), redo->setEnabled(sheet->canRedo());
        for (auto *b : std::as_const(swatch)) b->update();
        foot->size = tr("%1 × %2px").arg(sheet->img.width()).arg(sheet->img.height()), foot->update();
        bar->setTitle(tr("%1 - Paint").arg(name.isEmpty() ? tr("Untitled") : QFileInfo(name).fileName()));
    }

    QString folder() const { return name.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) : QFileInfo(name).path(); }

    static QImage read(const QString &p) {
        QImageReader r(p);
        r.setAutoTransform(true), r.setDecideFormatFromContent(true);
        return r.read();
    }

    void blank() {
        QImage i(conf.value("canvas", QSize(819, 460)).toSize(), QImage::Format_RGB32);
        i.fill(Qt::white);
        name.clear(), foot->disk.clear(), sheet->load(i);
    }

    void load(const QString &p) {
        const QImage i = read(p);
        if (i.isNull()) return void(QMessageBox::critical(this, tr("Paint"), tr("Paint cannot read this file.\nThis is not a valid picture file, or its format is not currently supported.")));
        name = QFileInfo(p).absoluteFilePath();
        sheet->load(i), note();
    }

    void note() {
        auto l = conf.value("recent").toStringList();
        l.removeAll(name), l.prepend(name);
        conf.setValue("recent", l.mid(0, 9));
        foot->disk = tr("Size: %1").arg(bytes(QFileInfo(name).size()));
        sync();
    }

    bool store(QString p, const QString &ext) {
        sheet->settle();
        const auto kind = [](const QString &f) {
            const QByteArray s = QFileInfo(f).suffix().toLower().toLatin1();
            return s == "jpe" || s == "jfif" ? QByteArray("jpg") : s == "dib" ? QByteArray("bmp") : s;
        };
        if (!QImageWriter::supportedImageFormats().contains(kind(p))) p.clear();
        if (p.isEmpty()) {
            const QList<QPair<QString, QString>> kinds{{"png", tr("PNG (*.png)")}, {"jpg", tr("JPEG (*.jpg *.jpeg *.jpe *.jfif)")}, {"bmp", tr("24-bit Bitmap (*.bmp *.dib)")}, {"tif", tr("TIFF (*.tif *.tiff)")}, {"webp", tr("WebP (*.webp)")}};
            QStringList l;
            QString first;
            for (const auto &k : kinds) l << k.second, first = k.first == ext ? k.second : first;
            const QString base = name.isEmpty() ? tr("Untitled") : QFileInfo(name).completeBaseName(), end = ext.isEmpty() ? QFileInfo(name).suffix() : ext;
            p = QFileDialog::getSaveFileName(this, tr("Save As"), folder() + u'/' + base + u'.' + (end.isEmpty() ? QStringLiteral("png") : end), l.join(";;"), &first);
            if (p.isEmpty()) return false;
            if (QFileInfo(p).suffix().isEmpty()) for (const auto &k : kinds) if (k.second == first) p += u'.' + k.first;
        }
        QImageWriter w(p, kind(p));
        w.setQuality(kind(p).startsWith('j') ? 92 : -1);
        if (!w.write(sheet->img)) return QMessageBox::critical(this, tr("Paint"), w.errorString()), false;
        name = QFileInfo(p).absoluteFilePath();
        sheet->saved(), note();
        return true;
    }

    bool keep() {
        if (!sheet->dirty()) return true;
        const auto r = look::ask(this, tr("Paint"), tr("Do you want to save changes to %1?").arg(name.isEmpty() ? tr("Untitled") : QFileInfo(name).fileName()), {{tr("&Save"), QMessageBox::Save}, {tr("Do&n't Save"), QMessageBox::Discard}, {tr("Cancel"), QMessageBox::Cancel}});
        return r == QMessageBox::Discard || (r == QMessageBox::Save && store(name, "png"));
    }

    bool settled() { return !name.isEmpty() && !sheet->dirty() ? true : store(name, "png"); }

    QPrinter *printer() { if (!out) out = std::make_unique<QPrinter>(QPrinter::HighResolution); return out.get(); }
    void lay(QPrinter *to) {
        QPainter p(to);
        const QRectF page = to->pageRect(QPrinter::DevicePixel);
        QSizeF s = QSizeF(sheet->img.size()) * to->resolution() / 96.0;
        if (s.width() > page.width() || s.height() > page.height()) s.scale(page.size(), Qt::KeepAspectRatio);
        p.drawImage(QRectF({0, 0}, s), sheet->img);
    }

    void full() {
        sheet->settle();
        struct Screen : QWidget {
            QImage i;
            void paintEvent(QPaintEvent *) override {
                QPainter p(this);
                p.fillRect(rect(), Qt::black);
                QSize s = i.size();
                if (s.width() > width() || s.height() > height()) s.scale(size(), Qt::KeepAspectRatio);
                p.setRenderHint(QPainter::SmoothPixmapTransform);
                p.drawImage(QRect(QPoint((width() - s.width()) / 2, (height() - s.height()) / 2), s), i);
            }
            void mousePressEvent(QMouseEvent *) override { close(); }
            void keyPressEvent(QKeyEvent *) override { close(); }
        };
        auto *w = new Screen;
        w->i = sheet->img;
        w->setAttribute(Qt::WA_DeleteOnClose);
        w->showFullScreen();
    }

    void mini(bool on, QAction *a) {
        static QPointer<QWidget> w;
        if (w) w->close();
        if (!on) return;
        struct Small : QWidget {
            Sheet *s;
            Small(Sheet *s, QWidget *on) : QWidget(on, Qt::Tool), s(s) {}
            void paintEvent(QPaintEvent *) override {
                QPainter p(this);
                p.fillRect(rect(), look::tone(0xc9d3e2));
                p.setRenderHint(QPainter::SmoothPixmapTransform);
                const QSize z = s->img.size().scaled(size() - QSize(8, 8), Qt::KeepAspectRatio);
                p.drawImage(QRect(QPoint((width() - z.width()) / 2, (height() - z.height()) / 2), z), s->img);
            }
        };
        w = new Small(sheet, this);
        w->setAttribute(Qt::WA_DeleteOnClose);
        w->setWindowTitle(tr("Thumbnail"));
        w->resize(200, 160);
        connect(sheet, &Sheet::changed, w, qOverload<>(&QWidget::update));
        connect(w, &QObject::destroyed, a, [a] { a->setChecked(false); });
        w->show();
    }

    void resizeSkew() {
        const QSize was = sheet->picked() ? sheet->sizeOfPick() : sheet->img.size();
        QDialog d(this);
        d.setWindowTitle(tr("Resize and Skew"));
        auto *v = new QVBoxLayout(&d);
        auto *a = new QGroupBox(tr("Resize")), *b = new QGroupBox(tr("Skew (Degrees)"));
        auto *g = new QGridLayout(a), *k = new QGridLayout(b);
        auto *pc = new QRadioButton(tr("P&ercentage")), *px = new QRadioButton(tr("Pi&xels"));
        pc->setChecked(true);
        auto edge = [](int lo, int hi, int at) { auto *s = new QSpinBox; s->setRange(lo, hi), s->setValue(at), s->setButtonSymbols(QAbstractSpinBox::NoButtons), s->setFixedWidth(62); return s; };
        auto *w = edge(1, 500, 100), *h = edge(1, 500, 100), *x = edge(-89, 89, 0), *y = edge(-89, 89, 0);
        auto *lock = new QCheckBox(tr("&Maintain aspect ratio"));
        lock->setChecked(true);
        auto tag = [](const QString &t, QWidget *to) { auto *l = new QLabel(t); l->setBuddy(to); return l; };
        auto pic = [](const char *n) { auto *l = new QLabel; l->setPixmap(look::icon(n).pixmap(32, 32)); return l; };
        g->addWidget(new QLabel(tr("By:")), 0, 0), g->addWidget(pc, 0, 1), g->addWidget(px, 0, 2);
        g->addWidget(pic("transform-scale"), 1, 0), g->addWidget(tag(tr("&Horizontal:"), w), 1, 1), g->addWidget(w, 1, 2);
        g->addWidget(pic("transform-scale"), 2, 0), g->addWidget(tag(tr("&Vertical:"), h), 2, 1), g->addWidget(h, 2, 2);
        g->addWidget(lock, 3, 0, 1, 3);
        k->addWidget(pic("transform-shear-right"), 0, 0), k->addWidget(tag(tr("H&orizontal:"), x), 0, 1), k->addWidget(x, 0, 2);
        k->addWidget(pic("transform-shear-up"), 1, 0), k->addWidget(tag(tr("Ve&rtical:"), y), 1, 1), k->addWidget(y, 1, 2);
        auto *o = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        connect(o, &QDialogButtonBox::accepted, &d, &QDialog::accept), connect(o, &QDialogButtonBox::rejected, &d, &QDialog::reject);
        v->addWidget(a), v->addWidget(b), v->addWidget(o);
        v->setSizeConstraint(QLayout::SetFixedSize);
        bool busy = false;
        auto pair = [&](QSpinBox *from, QSpinBox *to, qreal k_) {
            connect(from, &QSpinBox::valueChanged, &d, [&, to, k_](int n) { if (busy || !lock->isChecked()) return; busy = true, to->setValue(px->isChecked() ? std::max(1, int(std::round(n * k_))) : n), busy = false; });
        };
        pair(w, h, qreal(was.height()) / was.width()), pair(h, w, qreal(was.width()) / was.height());
        connect(px, &QRadioButton::toggled, &d, [&](bool on) {
            busy = true;
            const int a_ = w->value(), b_ = h->value();
            w->setMaximum(on ? 20000 : 500), h->setMaximum(on ? 20000 : 500);
            w->setValue(on ? int(std::round(was.width() * a_ / 100.0)) : int(std::round(a_ * 100.0 / was.width()))), h->setValue(on ? int(std::round(was.height() * b_ / 100.0)) : int(std::round(b_ * 100.0 / was.height())));
            busy = false;
        });
        w->setFocus(), w->selectAll();
        if (d.exec() != QDialog::Accepted) return;
        const QSize to = px->isChecked() ? QSize(w->value(), h->value()) : QSize(std::max(1, int(std::round(was.width() * w->value() / 100.0))), std::max(1, int(std::round(was.height() * h->value() / 100.0))));
        if (to != was || x->value() || y->value()) sheet->reshape(to, x->value(), y->value());
    }

    void properties() {
        QDialog d(this);
        d.setWindowTitle(tr("Image Properties"));
        auto *v = new QVBoxLayout(&d);
        auto *a = new QGroupBox(tr("File Attributes"));
        auto *g = new QGridLayout(a);
        const QFileInfo f(name);
        const QString none = tr("Not Available");
        const QString left[] = {tr("Last Saved:"), tr("Size on disk:"), tr("Resolution:")}, right[] = {name.isEmpty() ? none : QLocale().toString(f.lastModified(), QLocale::ShortFormat), name.isEmpty() ? none : bytes(f.size()), tr("96 DPI")};
        for (int i = 0; i < 3; ++i) g->addWidget(new QLabel(left[i]), i, 0), g->addWidget(new QLabel(right[i]), i, 1);
        auto *row = new QHBoxLayout;
        auto *u = new QGroupBox(tr("Units")), *c = new QGroupBox(tr("Colors"));
        auto *uv = new QVBoxLayout(u), *cv = new QVBoxLayout(c);
        auto *in = new QRadioButton(tr("&Inches")), *cm = new QRadioButton(tr("Ce&ntimeters")), *px = new QRadioButton(tr("&Pixels")), *bw = new QRadioButton(tr("&Black and white")), *co = new QRadioButton(tr("Co&lor"));
        px->setChecked(true), co->setChecked(true);
        for (auto *q : {in, cm, px}) uv->addWidget(q);
        cv->addWidget(bw), cv->addWidget(co), cv->addStretch();
        row->addWidget(u), row->addWidget(c);
        auto *w = new QDoubleSpinBox, *h = new QDoubleSpinBox;
        QSizeF s = sheet->img.size();
        auto unit = [&] { return in->isChecked() ? 96.0 : cm->isChecked() ? 96 / 2.54 : 1.0; };
        for (auto *q : {w, h}) q->setRange(.01, 20000), q->setDecimals(0), q->setButtonSymbols(QAbstractSpinBox::NoButtons), q->setFixedWidth(70);
        w->setValue(s.width()), h->setValue(s.height());
        auto show = [&] { for (auto *q : {w, h}) q->blockSignals(true), q->setDecimals(px->isChecked() ? 0 : 2); w->setValue(s.width() / unit()), h->setValue(s.height() / unit()); w->blockSignals(false), h->blockSignals(false); };
        for (auto *q : {in, cm, px}) connect(q, &QRadioButton::toggled, &d, show);
        connect(w, &QDoubleSpinBox::valueChanged, &d, [&](double n) { s.setWidth(n * unit()); }), connect(h, &QDoubleSpinBox::valueChanged, &d, [&](double n) { s.setHeight(n * unit()); });
        auto *dim = new QHBoxLayout;
        auto *def = new QPushButton(tr("&Default"));
        connect(def, &QPushButton::clicked, &d, [&] { s = QSizeF(819, 460), show(); });
        dim->addWidget(new QLabel(tr("Width:"))), dim->addWidget(w), dim->addWidget(new QLabel(tr("Height:"))), dim->addWidget(h), dim->addStretch(), dim->addWidget(def);
        auto *o = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        connect(o, &QDialogButtonBox::accepted, &d, &QDialog::accept), connect(o, &QDialogButtonBox::rejected, &d, &QDialog::reject);
        v->addWidget(a), v->addLayout(row), v->addLayout(dim), v->addWidget(o);
        v->setSizeConstraint(QLayout::SetFixedSize);
        if (d.exec() != QDialog::Accepted) return;
        const QSize to = QSize(std::max(1, int(std::round(s.width()))), std::max(1, int(std::round(s.height()))));
        if (to != sheet->img.size()) sheet->canvas(to), conf.setValue("canvas", to);
        if (bw->isChecked()) sheet->change([](QImage &i) { i = i.convertToFormat(QImage::Format_Mono, Qt::ThresholdDither).convertToFormat(QImage::Format_RGB32); });
    }
};

}

QWidget *paint() { return new Paint(qApp->arguments().value(1)); }

#include "paint.moc"
