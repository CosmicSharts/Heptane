#include "savers.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <QtConcurrent>
#include <random>

static std::mt19937 dice{std::random_device{}()};
static qreal roll(qreal a, qreal b) { return std::uniform_real_distribution<qreal>(a, b)(dice); }
static KConfigGroup options() { return KSharedConfig::openConfig(QStringLiteral("heptanerc"))->group(QStringLiteral("Saver")); }

class Blank : public Saver {
    QRegion step(qreal) override { return {}; }
    void paint(QPainter *) override {}
};

class Bubbles : public Saver {
    struct Ball { QPointF at, go; qreal r, spin, turn; QPixmap skin; };
    QList<Ball> balls;

    void resize(QSize s) override {
        Saver::resize(s);
        balls.clear();
        static const QImage film(QStringLiteral("/usr/share/heptane/bubble.png"));
        const qreal unit = std::min(s.width(), s.height());
        for (int i = 0, n = s.width() < 400 ? 5 : 11; i < n; ++i) {
            Ball b{.r = unit * roll(.07, .15), .spin = roll(-18, 18), .turn = roll(0, 360)};
            b.at = {roll(b.r, s.width() - b.r), roll(b.r, s.height() - b.r)};
            const qreal a = roll(0, 2 * M_PI), v = unit * roll(.07, .13);
            b.go = {v * std::cos(a), v * std::sin(a)};
            b.skin = QPixmap::fromImage(film.scaled(QSize(1, 1) * std::max(8, int(b.r * 2)), Qt::KeepAspectRatio, Qt::SmoothTransformation));
            balls << b;
        }
    }
    static QRect box(const Ball &b) { return QRectF(b.at.x() - b.r, b.at.y() - b.r, 2 * b.r, 2 * b.r).toAlignedRect().adjusted(-2, -2, 2, 2); }
    QRegion step(qreal dt) override {
        QRegion dirty;
        for (auto &b : balls) {
            dirty += box(b);
            b.at += b.go * dt, b.turn += b.spin * dt;
            if (b.at.x() < b.r) b.at.setX(b.r), b.go.setX(std::abs(b.go.x()));
            if (b.at.x() > size.width() - b.r) b.at.setX(size.width() - b.r), b.go.setX(-std::abs(b.go.x()));
            if (b.at.y() < b.r) b.at.setY(b.r), b.go.setY(std::abs(b.go.y()));
            if (b.at.y() > size.height() - b.r) b.at.setY(size.height() - b.r), b.go.setY(-std::abs(b.go.y()));
        }
        for (int i = 0; i < balls.size(); ++i)
            for (int j = i + 1; j < balls.size(); ++j) {
                auto &a = balls[i], &b = balls[j];
                const QPointF d = b.at - a.at;
                const qreal l = std::hypot(d.x(), d.y()), gap = a.r + b.r - l;
                if (gap <= 0 || l < .01) continue;
                const QPointF n = d / l;
                a.at -= n * gap / 2, b.at += n * gap / 2;
                const qreal ma = a.r * a.r, mb = b.r * b.r, k = 2 * QPointF::dotProduct(a.go - b.go, n) / (ma + mb);
                if (k > 0) a.go -= n * k * mb, b.go += n * k * ma;
            }
        for (const auto &b : std::as_const(balls)) dirty += box(b);
        return dirty;
    }
    void paint(QPainter *p) override {
        p->setRenderHint(QPainter::SmoothPixmapTransform);
        for (const auto &b : std::as_const(balls)) p->drawPixmap(QPointF(b.at.x() - b.skin.width() / 2.0, b.at.y() - b.skin.height() / 2.0), b.skin);
    }
    bool solid() const override { return false; }
};

class Mystify : public Saver {
    struct Shape { QPointF at[4], go[4]; QList<std::array<QPointF, 4>> trail; qreal hue, drift; };
    Shape shapes[2];
    qreal wait = 0;

    void resize(QSize s) override {
        Saver::resize(s);
        for (auto &h : shapes) {
            h.hue = roll(0, 1), h.drift = roll(.012, .03), h.trail.clear();
            for (int i = 0; i < 4; ++i) {
                h.at[i] = {roll(0, s.width()), roll(0, s.height())};
                h.go[i] = QPointF(roll(.08, .22) * (roll(0, 1) < .5 ? -1 : 1), roll(.08, .22) * (roll(0, 1) < .5 ? -1 : 1)) * s.width();
            }
        }
    }
    QRegion step(qreal dt) override {
        wait += dt;
        const bool keep = wait > .034;
        if (keep) wait = 0;
        for (auto &h : shapes) {
            for (int i = 0; i < 4; ++i) {
                h.at[i] += h.go[i] * dt;
                if (h.at[i].x() < 0 || h.at[i].x() > size.width()) h.go[i].rx() *= -1, h.at[i].setX(std::clamp<qreal>(h.at[i].x(), 0, size.width()));
                if (h.at[i].y() < 0 || h.at[i].y() > size.height()) h.go[i].ry() *= -1, h.at[i].setY(std::clamp<qreal>(h.at[i].y(), 0, size.height()));
            }
            h.hue = std::fmod(h.hue + h.drift * dt, 1.0);
            if (keep) {
                h.trail.prepend({h.at[0], h.at[1], h.at[2], h.at[3]});
                if (h.trail.size() > 26) h.trail.removeLast();
            }
        }
        return QRect(QPoint(), size);
    }
    void paint(QPainter *p) override {
        p->setRenderHint(QPainter::Antialiasing);
        p->setCompositionMode(QPainter::CompositionMode_Plus);
        const qreal w = std::max(1.0, size.width() / 1100.0);
        for (const auto &h : shapes)
            for (int k = h.trail.size() - 1; k >= 0; --k) {
                const auto &t = h.trail[k];
                QPainterPath path((t[0] + t[3]) / 2);
                for (int i = 0; i < 4; ++i) path.quadTo(t[i], (t[i] + t[(i + 1) % 4]) / 2);
                QColor c = QColor::fromHsvF(std::fmod(h.hue + k * .004, 1.0), .75, 1);
                c.setAlphaF(k ? .34 * std::pow(1 - k / 26.0, 1.5) : .95);
                p->setPen(QPen(c, k ? w : w * 1.5));
                p->drawPath(path);
            }
        p->setCompositionMode(QPainter::CompositionMode_SourceOver);
    }
};

class Ribbons : public Saver {
    struct Ribbon { QVector3D at, go, side; QPointF a, b; qreal hue, life, phase; bool fresh; };
    QList<Ribbon> all;
    QImage canvas;
    qreal rest = 0;

    void resize(QSize s) override {
        Saver::resize(s);
        canvas = QImage(s, QImage::Format_RGB32);
        canvas.fill(Qt::black);
        all.clear();
    }
    void spawn() {
        const QVector3D from(roll(.1, .9) * size.width(), roll(.1, .9) * size.height(), 0);
        const qreal a = roll(0, 2 * M_PI);
        all << Ribbon{from, QVector3D(std::cos(a), std::sin(a), 0), {}, {}, {}, roll(0, 1), roll(5, 9), roll(0, 9), true};
    }
    QRegion step(qreal dt) override {
        QRegion dirty;
        rest += dt;
        while (all.size() < (size.width() < 400 ? 3 : 6)) spawn();
        QPainter p(&canvas);
        if (rest > .06) {
            p.fillRect(canvas.rect(), QColor(0, 0, 0, 5));
            dirty = canvas.rect(), rest = 0;
        }
        p.setRenderHint(QPainter::Antialiasing);
        const qreal unit = std::min(size.width(), size.height());
        for (int n = 0; n < 3; ++n)
            for (auto &r : all) {
                r.life -= dt / 3, r.phase += dt / 3;
                const QVector3D turn(std::sin(r.phase * 1.3 + r.hue * 9), std::cos(r.phase * 1.7 + r.hue * 5), std::sin(r.phase * 2.1));
                r.go = (r.go + turn * float(dt * 1.1)).normalized();
                const QVector3D mid(size.width() / 2.f, size.height() / 2.f, 0);
                r.go = (r.go + (mid - r.at).normalized() * float(dt * .30)).normalized();
                r.at += r.go * float(unit * .22 * dt);
                const QVector3D side = QVector3D::crossProduct(r.go, QVector3D(std::cos(r.phase), std::sin(r.phase * .8), .8f)).normalized();
                const qreal w = unit * .052 * std::min(1.0, std::min(r.life, 1.2)) * std::min(1.0, r.phase > 0 ? 1.0 : 0.0);
                const QPointF a(r.at.x() + side.x() * w, r.at.y() + side.y() * w), b(r.at.x() - side.x() * w, r.at.y() - side.y() * w);
                if (!r.fresh) {
                    const QVector3D normal = QVector3D::crossProduct(side, r.go);
                    const qreal lit = std::abs(QVector3D::dotProduct(normal, QVector3D(.35f, -.5f, .79f).normalized())), shine = std::pow(lit, 18);
                    QColor c = QColor::fromHsvF(std::fmod(r.hue + r.phase * .015, 1.0), std::max(0.0, .82 - shine * .7), std::min(1.0, .18 + lit * .75 + shine * .3));
                    QPolygonF q{r.a, r.b, b, a};
                    p.setRenderHint(QPainter::Antialiasing, false);
                    p.setPen(Qt::NoPen);
                    p.setBrush(c);
                    p.drawPolygon(q);
                    p.setRenderHint(QPainter::Antialiasing);
                    p.setPen(QPen(c, 1.4, Qt::SolidLine, Qt::FlatCap));
                    p.drawLine(r.a, a), p.drawLine(r.b, b);
                    dirty += q.boundingRect().toAlignedRect().adjusted(-2, -2, 2, 2);
                }
                r.a = a, r.b = b, r.fresh = false;
            }
        all.removeIf([](const Ribbon &r) { return r.life <= 0; });
        return dirty;
    }
    void paint(QPainter *p) override { p->drawImage(0, 0, canvas); }
};

class Text : public Saver {
    QString words;
    qreal turn = 0, tilt = 0, hue = .56;
    QPointF at, go;
    QList<QPolygonF> rings;

    void resize(QSize s) override {
        Saver::resize(s);
        at = {s.width() / 2.0, s.height() / 2.0}, go = QPointF(.045, .032) * s.width();
        rings.clear();
        build();
    }
    void build() {
        QString t = options().readEntry("Clock", false) ? QLocale().toString(QTime::currentTime(), QStringLiteral("h:mm:ss")) : options().readEntry("Text", QStringLiteral("Heptane"));
        if (t.trimmed().isEmpty()) t = QStringLiteral("Heptane");
        if (t == words && !rings.isEmpty()) return;
        words = t;
        QPainterPath path;
        QFont f = look::font(10, QFont::Bold);
        f.setPixelSize(200);
        path.addText(0, 0, f, t);
        const QRectF b = path.boundingRect();
        const qreal k = std::min(size.width() * .46 / b.width(), size.height() * .24 / b.height());
        rings = QTransform::fromScale(k, k).map(path.translated(-b.center())).toSubpathPolygons();
    }
    QRegion step(qreal dt) override {
        build();
        turn += dt * 42, tilt += dt * .7, hue = std::fmod(hue + dt * .008, 1.0);
        const QRect was = room();
        at += go * dt;
        const qreal mx = size.width() * .27, my = size.height() * .2;
        if (at.x() < mx || at.x() > size.width() - mx) go.rx() *= -1, at.setX(std::clamp(at.x(), mx, size.width() - mx));
        if (at.y() < my || at.y() > size.height() - my) go.ry() *= -1, at.setY(std::clamp(at.y(), my, size.height() - my));
        return was | room();
    }
    QRect room() const { return QRectF(at.x() - size.width() * .28, at.y() - size.height() * .24, size.width() * .56, size.height() * .48).toAlignedRect(); }
    void paint(QPainter *p) override {
        const qreal deep = size.height() * .035, a = qDegreesToRadians(turn), b = .22 * std::sin(tilt), far = size.width() * 1.6;
        auto spot = [&](QPointF q, qreal z) {
            const qreal x = q.x() * std::cos(a) + z * std::sin(a), w = -q.x() * std::sin(a) + z * std::cos(a);
            const qreal y = q.y() * std::cos(b) - w * std::sin(b), d = q.y() * std::sin(b) + w * std::cos(b);
            return QVector3D(x * far / (far + d), y * far / (far + d), d);
        };
        struct Face { QPolygonF shape; qreal depth; QColor color; };
        QList<Face> faces;
        for (const auto &r : std::as_const(rings))
            for (int i = 0; i + 1 < r.size(); ++i) {
                const auto c1 = spot(r[i], -deep), c2 = spot(r[i + 1], -deep), c3 = spot(r[i + 1], deep), c4 = spot(r[i], deep);
                const QVector3D n = QVector3D::normal(c2 - c1, c4 - c1);
                const qreal lit = std::abs(QVector3D::dotProduct(n, QVector3D(-.4f, -.6f, -.69f)));
                faces << Face{{c1.toPointF(), c2.toPointF(), c3.toPointF(), c4.toPointF()}, (c1.z() + c2.z() + c3.z() + c4.z()) / 4, QColor::fromHsvF(hue, .8, .22 + .6 * lit)};
            }
        std::ranges::sort(faces, std::ranges::greater{}, &Face::depth);
        p->translate(at);
        p->setRenderHint(QPainter::Antialiasing);
        const bool front = std::cos(a) > 0;
        auto cap = [&](qreal z, qreal light) {
            QPainterPath path;
            for (const auto &r : std::as_const(rings)) {
                QPolygonF q;
                for (const auto &v : r) q << spot(v, z).toPointF();
                path.addPolygon(q), path.closeSubpath();
            }
            const QRectF box = path.boundingRect();
            QLinearGradient g(box.topLeft(), box.bottomRight());
            g.setColorAt(0, QColor::fromHsvF(hue, .35, 1 * light)), g.setColorAt(.5, QColor::fromHsvF(hue, .75, .85 * light)), g.setColorAt(1, QColor::fromHsvF(hue, .85, .6 * light));
            p->setPen(Qt::NoPen);
            p->setBrush(g);
            p->drawPath(path);
        };
        cap(front ? deep : -deep, .3);
        for (const auto &f : std::as_const(faces)) p->setPen(QPen(f.color, .8)), p->setBrush(f.color), p->drawPolygon(f.shape);
        cap(front ? -deep : deep, .55 + .45 * std::abs(std::cos(a)));
        p->resetTransform();
    }
};

class Photos : public Saver {
    QStringList files;
    QPixmap now, next;
    qreal age = 0, fade = 1;
    int i = 0, bad = 0;
    QFuture<QImage> load;

    void resize(QSize s) override {
        Saver::resize(s);
        files.clear(), now = {}, next = {}, age = 0, fade = 1, i = bad = 0;
        const QString folder = options().readEntry("Folder", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
        QDirIterator it(folder, {"*.jpg", "*.jpeg", "*.png", "*.webp", "*.bmp"}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext() && files.size() < 2000) files << it.next();
        if (files.isEmpty()) for (const auto &f : QDir(QStringLiteral("/usr/share/heptane/wallpaper")).entryInfoList({"*.jpg"})) files << f.filePath();
        std::ranges::shuffle(files, dice);
        fetch();
    }
    void fetch() {
        if (files.isEmpty()) return;
        load = QtConcurrent::run([f = files[i++ % files.size()], s = size] {
            QImageReader r(f);
            r.setAutoTransform(true);
            r.setScaledSize(r.size().scaled(s, Qt::KeepAspectRatio));
            return r.read();
        });
    }
    QRegion step(qreal dt) override {
        if (load.isFinished() && load.resultCount() && next.isNull()) {
            next = QPixmap::fromImage(load.result());
            if (next.isNull() && ++bad < files.size()) fetch();
            else if (!next.isNull()) bad = 0;
        }
        age += dt;
        if (!next.isNull() && (now.isNull() || age > 6)) {
            fade = std::max(0.0, fade - dt * .9);
            if (fade == 0) now = next, next = {}, fade = 1, age = 0, fetch();
            return QRect(QPoint(), size);
        }
        return {};
    }
    void paint(QPainter *p) override {
        auto put = [&](const QPixmap &m, qreal o) { p->setOpacity(o), p->drawPixmap((size.width() - m.width()) / 2, (size.height() - m.height()) / 2, m); };
        if (!now.isNull()) put(now, next.isNull() ? 1 : fade);
        if (!next.isNull()) put(next, 1 - fade);
        p->setOpacity(1);
    }
};

const QList<std::pair<QString, QString>> &Saver::all() {
    static const QList<std::pair<QString, QString>> l{{"", "(None)"}, {"text", "3D Text"}, {"blank", "Blank"}, {"bubbles", "Bubbles"}, {"mystify", "Mystify"}, {"photos", "Photos"}, {"ribbons", "Ribbons"}};
    return l;
}

std::unique_ptr<Saver> Saver::make(const QString &id) {
    if (id == u"text") return std::make_unique<Text>();
    if (id == u"bubbles") return std::make_unique<Bubbles>();
    if (id == u"mystify") return std::make_unique<Mystify>();
    if (id == u"photos") return std::make_unique<Photos>();
    if (id == u"ribbons") return std::make_unique<Ribbons>();
    return std::make_unique<Blank>();
}
