#include "art.h"

namespace art {
const char *const decks[4]{QT_TRANSLATE_NOOP("Games", "Classic"), QT_TRANSLATE_NOOP("Games", "Crimson"), QT_TRANSLATE_NOOP("Games", "Evergreen"), QT_TRANSLATE_NOOP("Games", "Midnight")};
const char *const grounds[4]{QT_TRANSLATE_NOOP("Games", "Green Felt"), QT_TRANSLATE_NOOP("Games", "Blue Felt"), QT_TRANSLATE_NOOP("Games", "Red Felt"), QT_TRANSLATE_NOOP("Games", "Walnut")};
static constexpr qreal Round = .055;

QPainterPath pip(int suit) {
    QPainterPath p;
    if (suit == Heart) {
        p.moveTo(0, .50);
        p.cubicTo(-.10, .28, -.46, .10, -.46, -.18), p.cubicTo(-.46, -.38, -.33, -.47, -.22, -.47), p.cubicTo(-.10, -.47, -.02, -.38, 0, -.26);
        p.cubicTo(.02, -.38, .10, -.47, .22, -.47), p.cubicTo(.33, -.47, .46, -.38, .46, -.18), p.cubicTo(.46, .10, .10, .28, 0, .50);
    } else if (suit == Diamond) {
        p.moveTo(0, -.52), p.quadTo(.13, -.24, .38, 0), p.quadTo(.13, .24, 0, .52), p.quadTo(-.13, .24, -.38, 0), p.quadTo(-.13, -.24, 0, -.52);
    } else {
        QPainterPath stem;
        stem.moveTo(-.02, .12), stem.cubicTo(-.02, .34, -.06, .44, -.20, .50), stem.lineTo(.20, .50), stem.cubicTo(.06, .44, .02, .34, .02, .12), stem.closeSubpath();
        if (suit == Spade) {
            p.moveTo(0, -.52);
            p.cubicTo(.08, -.30, .46, -.12, .46, .13), p.cubicTo(.46, .30, .34, .37, .23, .37), p.cubicTo(.12, .37, .04, .31, 0, .20);
            p.cubicTo(-.04, .31, -.12, .37, -.23, .37), p.cubicTo(-.34, .37, -.46, .30, -.46, .13), p.cubicTo(-.46, -.12, -.08, -.30, 0, -.52);
        } else {
            for (const QPointF c : {QPointF(0, -.28), QPointF(-.235, .08), QPointF(.235, .08)}) { QPainterPath e; e.addEllipse(c, .222, .222), p = p.united(e); }
            QPainterPath mid;
            mid.addPolygon(QPolygonF{{0, -.22}, {-.12, .12}, {.12, .12}}), p = p.united(mid.simplified());
        }
        p = p.united(stem);
    }
    return p;
}

static void put(QPainter *p, int suit, QPointF at, qreal size, bool over = false) {
    p->save();
    p->translate(at), p->scale(size, over ? -size : size);
    QLinearGradient g(0, over ? .5 : -.5, 0, over ? -.5 : .5);
    if (red(suit)) g.setColorAt(0, QColor(0xe2332c)), g.setColorAt(1, QColor(0xb0100f));
    else g.setColorAt(0, QColor(0x3a3b42)), g.setColorAt(1, QColor(0x0c0c10));
    p->setPen(Qt::NoPen), p->setBrush(g), p->drawPath(pip(suit));
    p->restore();
}

static QPainterPath outline(const QRectF &r) { QPainterPath p; const qreal k = r.width() * Round; p.addRoundedRect(r, k, k); return p; }

static void grain(QImage *i, int seed, int amount, bool weave) {
    QRandomGenerator g(seed);
    for (int y = 0; y < i->height(); ++y) {
        auto *l = reinterpret_cast<QRgb *>(i->scanLine(y));
        for (int x = 0; x < i->width(); ++x) {
            const int n = int(g.bounded(2 * amount + 1)) - amount + (weave ? ((x / 2 + y / 2) % 2 ? 1 : -1) : 0);
            const QRgb c = l[x];
            l[x] = qRgba(std::clamp(qRed(c) + n, 0, qAlpha(c)), std::clamp(qGreen(c) + n, 0, qAlpha(c)), std::clamp(qBlue(c) + n, 0, qAlpha(c)), qAlpha(c));
        }
    }
}

static QImage sheet(QSize s, qreal dpr) {
    QImage i(s * dpr, QImage::Format_ARGB32_Premultiplied);
    i.setDevicePixelRatio(dpr), i.fill(Qt::transparent);
    QPainter p(&i);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient g(0, 0, s.width(), s.height());
    g.setColorAt(0, QColor(0xffffff)), g.setColorAt(.6, QColor(0xfcfbf8)), g.setColorAt(1, QColor(0xf1efe9));
    p.setPen(Qt::NoPen), p.setBrush(g), p.drawPath(outline(QRectF(QPointF(), s).adjusted(.5, .5, -.5, -.5)));
    p.end(), grain(&i, 7, 1, false);
    return i;
}

static void edge(QPainter *p, QSize s) {
    p->setBrush(Qt::NoBrush);
    p->setPen(QPen(QColor(255, 255, 255, 190), 1)), p->drawPath(outline(QRectF(QPointF(), s).adjusted(1.5, 1.5, -1.5, -1.5)));
    p->setPen(QPen(QColor(40, 44, 54, 150), 1)), p->drawPath(outline(QRectF(QPointF(), s).adjusted(.5, .5, -.5, -.5)));
}

QPixmap face(int suit, int rank, QSize s, qreal dpr) {
    QImage i = sheet(s, dpr);
    QPainter p(&i);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform | QPainter::TextAntialiasing);
    const qreal w = s.width(), h = s.height();
    static const char *names[]{"jack", "queen", "king"}, *suits[]{"spade", "heart", "club", "diamond"};
    if (rank > 10) {
        const QImage c(QStringLiteral("/usr/share/heptane/games/courts/%1-%2.png").arg(QLatin1String(names[rank - 11]), QLatin1String(suits[suit])));
        const QRectF in(w * .15, h * .05, w * .70, h * .90);
        QSizeF q = QSizeF(c.size()).scaled(in.size() * 1.0, Qt::KeepAspectRatio);
        const QRectF at(in.center() - QPointF(q.width(), q.height()) / 2, q);
        const QImage small = c.scaled((q * dpr).toSize(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
        p.setCompositionMode(QPainter::CompositionMode_Multiply), p.drawImage(at, small), p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        p.setPen(QPen(QColor(0x2a3f78), std::max(.7, w / 150))), p.setBrush(Qt::NoBrush), p.drawRect(at.adjusted(-1, -1, 1, 1));
    } else if (rank == 1) {
        put(&p, suit, {w / 2, h / 2}, w * (suit == Spade ? .60 : .42));
        if (suit == Spade) {
            p.save(), p.translate(w / 2, h * .505), p.setPen(QPen(QColor(255, 255, 255, 215), std::max(.6, w / 190))), p.setBrush(Qt::NoBrush);
            for (int k = 0; k < 18; ++k) p.rotate(20), p.drawEllipse(QPointF(0, w * .052), w * .021, w * .052);
            p.restore();
        }
    } else {
        const qreal a = .315, b = .5, c = .685, t = .175, m = .5;
        QList<QPointF> l;
        auto rows = [&](std::initializer_list<qreal> ys) { for (qreal y : ys) l << QPointF(a, y) << QPointF(c, y); };
        const qreal t3 = t + (1 - 2 * t) / 3, t4 = 1 - t3;
        switch (rank) {
        case 2: l = {{b, t}, {b, 1 - t}}; break;
        case 3: l = {{b, t}, {b, m}, {b, 1 - t}}; break;
        case 4: rows({t, 1 - t}); break;
        case 5: rows({t, 1 - t}), l << QPointF(b, m); break;
        case 6: rows({t, m, 1 - t}); break;
        case 7: rows({t, m, 1 - t}), l << QPointF(b, (t + m) / 2); break;
        case 8: rows({t, m, 1 - t}), l << QPointF(b, (t + m) / 2) << QPointF(b, 1 - (t + m) / 2); break;
        case 9: rows({t, t3, t4, 1 - t}), l << QPointF(b, m); break;
        case 10: rows({t, t3, t4, 1 - t}), l << QPointF(b, (t + t3) / 2) << QPointF(b, 1 - (t + t3) / 2); break;
        }
        for (const auto &q : l) put(&p, suit, {q.x() * w, q.y() * h}, w * .205, q.y() > .51);
    }
    const QString n = rank == 1 ? QStringLiteral("A") : rank == 11 ? QStringLiteral("J") : rank == 12 ? QStringLiteral("Q") : rank == 13 ? QStringLiteral("K") : QString::number(rank);
    QFont f(QStringLiteral("Liberation Serif"));
    f.setWeight(QFont::Bold), f.setPixelSize(std::max(8, qRound(w * .235)));
    QPainterPath text;
    text.addText(0, 0, f, n);
    const QRectF br = text.boundingRect();
    const qreal kx = std::min(1., w * (rank == 10 ? .165 : .14) / br.width()), ky = h * .118 / br.height();
    for (int turn : {0, 1}) {
        p.save();
        if (turn) p.translate(w, h), p.rotate(180);
        p.save(), p.translate(w * .092, h * .045), p.scale(kx, ky), p.translate(-br.center().x(), -br.top());
        p.setPen(Qt::NoPen), p.setBrush(red(suit) ? QColor(0xc4181a) : QColor(0x15151a)), p.drawPath(text), p.restore();
        put(&p, suit, {w * .092, h * .222}, w * .125);
        p.restore();
    }
    edge(&p, s);
    p.end();
    return QPixmap::fromImage(i);
}

QPixmap back(int deck, QSize s, qreal dpr) {
    static const QRgb tones[4][3]{{0x1c4f9c, 0x3f8ede, 0x0c2c66}, {0x9c1f22, 0xd9513f, 0x5c0c12}, {0x1b6b3a, 0x4fae5c, 0x0a3d20}, {0x23283a, 0x59648a, 0x0d101c}};
    const auto &c = tones[std::clamp(deck, 0, 3)];
    QImage i = sheet(s, dpr);
    QPainter p(&i);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal w = s.width(), h = s.height();
    const QRectF in(w * .055, w * .055, w * .89, h - w * .11);
    QPainterPath clip;
    clip.addRoundedRect(in, w * .03, w * .03);
    p.save(), p.setClipPath(clip);
    QRadialGradient g(in.center() - QPointF(0, h * .12), h * .72);
    g.setColorAt(0, QColor(c[1])), g.setColorAt(.55, QColor(c[0])), g.setColorAt(1, QColor(c[2]));
    p.fillRect(in, g);
    p.translate(in.center());
    const qreal fine = std::max(.45, w / 260);
    for (const auto &[R, r, d, alpha] : {std::tuple{.62, .205, .30, 70}, {.80, .117, .20, 60}, {.44, .083, .17, 95}}) {
        QPainterPath q;
        const int turns = 24;
        for (int k = 0; k <= turns * 60; ++k) {
            const qreal t = 2 * M_PI * k / 60, z = (R - r) / r * t;
            const QPointF v(((R - r) * std::cos(t) + d * std::cos(z)) * w * .62, ((R - r) * std::sin(t) - d * std::sin(z)) * w * .88);
            k ? q.lineTo(v) : q.moveTo(v);
        }
        p.setPen(QPen(QColor(255, 255, 255, alpha), fine)), p.setBrush(Qt::NoBrush), p.drawPath(q);
    }
    QRadialGradient glow(QPointF(), w * .30);
    glow.setColorAt(0, QColor(c[0])), glow.setColorAt(.75, QColor(c[0])), glow.setColorAt(1, Qt::transparent);
    p.setPen(Qt::NoPen), p.setBrush(glow), p.drawEllipse(QPointF(), w * .30, w * .30);
    p.setPen(QPen(QColor(255, 255, 255, 150), fine * 1.6)), p.setBrush(Qt::NoBrush), p.drawEllipse(QPointF(), w * .225, w * .225), p.drawEllipse(QPointF(), w * .205, w * .205);
    for (int k = 0; k < 4; ++k) {
        p.save(), p.rotate(k * 90), p.translate(0, -w * .083), p.rotate(45);
        const QRectF d(-w * .046, -w * .046, w * .092, w * .092);
        p.setPen(Qt::NoPen), p.setBrush(look::vertical(d, {{0, 0xffffffff}, {1, 0xffc9d6ea}})), p.drawRoundedRect(d, w * .014, w * .014), p.restore();
    }
    p.restore();
    p.setPen(QPen(QColor(c[2]), std::max(.8, w / 110))), p.setBrush(Qt::NoBrush), p.drawPath(clip);
    QPainterPath line;
    line.addRoundedRect(in.adjusted(w * .03, w * .03, -w * .03, -w * .03), w * .02, w * .02);
    p.setPen(QPen(QColor(255, 255, 255, 170), fine * 1.6)), p.drawPath(line);
    QLinearGradient sheen(0, 0, w, h);
    sheen.setColorAt(0, QColor(255, 255, 255, 56)), sheen.setColorAt(.42, QColor(255, 255, 255, 8)), sheen.setColorAt(.43, Qt::transparent);
    p.setPen(Qt::NoPen), p.setBrush(sheen), p.drawPath(clip);
    edge(&p, s);
    p.end();
    return QPixmap::fromImage(i);
}

QPixmap shadow(QSize s, qreal blur, qreal dark, qreal dpr) {
    const int b = int(std::ceil(blur * 2));
    const QSize all = s + QSize(b * 2, b * 2);
    QImage i(all * dpr, QImage::Format_ARGB32_Premultiplied);
    i.fill(Qt::transparent);
    for (int y = 0; y < i.height(); ++y) {
        auto *l = reinterpret_cast<QRgb *>(i.scanLine(y));
        for (int x = 0; x < i.width(); ++x) {
            auto f = [&](qreal v, qreal n) { return (std::erf((v - b) / blur) - std::erf((v - b - n) / blur)) / 2; };
            l[x] = qRgba(0, 0, 0, int(255 * dark * std::max(0., f((x + .5) / dpr, s.width()) * f((y + .5) / dpr, s.height()))));
        }
    }
    i.setDevicePixelRatio(dpr);
    return QPixmap::fromImage(i);
}

static QImage noise(int n, int seed, int cells) {
    QRandomGenerator g(seed);
    QList<float> v(cells * cells);
    for (auto &x : v) x = float(g.generateDouble());
    QImage o(n, n, QImage::Format_Grayscale8);
    for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
        const qreal fx = qreal(x) * cells / n, fy = qreal(y) * cells / n;
        const int a = int(fx), b = int(fy);
        const qreal u = fx - a, w = fy - b, s = u * u * (3 - 2 * u), t = w * w * (3 - 2 * w);
        auto at = [&](int i, int j) { return v[(j % cells) * cells + i % cells]; };
        o.scanLine(y)[x] = uchar(255 * ((at(a, b) * (1 - s) + at(a + 1, b) * s) * (1 - t) + (at(a, b + 1) * (1 - s) + at(a + 1, b + 1) * s) * t));
    }
    return o;
}

static QImage felt(QRgb tone) {
    constexpr int n = 384;
    QImage i(n, n, QImage::Format_RGB32);
    i.fill(tone);
    QPainter p(&i);
    QRandomGenerator g(11);
    p.setRenderHint(QPainter::Antialiasing);
    for (int k = 0; k < 26000; ++k) {
        const QPointF a(g.bounded(double(n)), g.bounded(double(n)));
        const qreal t = g.generateDouble() * 2 * M_PI, l = 2 + g.bounded(6.);
        const QPointF b(std::cos(t) * l, std::sin(t) * l), c(b.y() * .35, -b.x() * .35);
        QColor q = QColor(tone).lighter(k % 2 ? 122 : 100);
        if (!(k % 2)) q = QColor(tone).darker(128);
        q.setAlpha(70);
        p.setPen(QPen(q, .8));
        for (int dx : {-n, 0, n}) for (int dy : {-n, 0, n}) {
            const QPointF o = a + QPointF(dx, dy);
            if (o.x() < -9 || o.y() < -9 || o.x() > n + 9 || o.y() > n + 9) continue;
            QPainterPath f(o);
            f.quadTo(o + b / 2 + c, o + b), p.drawPath(f);
        }
    }
    p.end();
    const QImage soft = noise(n, 5, 9);
    for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
        const int d = (soft.constScanLine(y)[x] - 128) / 26;
        auto &c = reinterpret_cast<QRgb *>(i.scanLine(y))[x];
        c = qRgb(std::clamp(qRed(c) + d, 0, 255), std::clamp(qGreen(c) + d, 0, 255), std::clamp(qBlue(c) + d, 0, 255));
    }
    return i;
}

static QImage wood() {
    constexpr int w = 1024, h = 512;
    QImage i(w, h, QImage::Format_RGB32);
    const QImage a = noise(1024, 3, 7), b = noise(1024, 9, 90);
    QRandomGenerator g(4);
    QList<int> fine(h * 4);
    for (auto &v : fine) v = int(g.bounded(22)) - 11;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const int plank = y / 128;
        const int sx = (x + plank * 371) % 1024;
        const qreal warp = a.constScanLine((y * 2 + plank * 97) % 1024)[sx / 4 * 1] / 255.;
        const qreal ring = .5 + .5 * std::sin((y % 128) * .16 + warp * 17 + plank * 2);
        const int grit = fine[(y * 4 + int(warp * 9)) % fine.size()] + (b.constScanLine((y * 8) % 1024)[sx] - 128) / 12;
        const qreal k = .62 + .38 * ring;
        const qreal seam = std::min(1., std::min(y % 128, 127 - y % 128) / 1.6 + .25);
        reinterpret_cast<QRgb *>(i.scanLine(y))[x] = qRgb(std::clamp(int((104 * k + grit + plank % 2 * 6) * seam), 0, 255), std::clamp(int((64 * k + grit * .8) * seam), 0, 255), std::clamp(int((38 * k + grit * .6) * seam), 0, 255));
    }
    return i;
}

QPixmap table(int ground, QSize s, qreal dpr) {
    static int had = -1;
    static QPixmap tile;
    if (had != ground) {
        static const QRgb tones[]{0xff1b7a35, 0xff1d5590, 0xff8e2227};
        tile = QPixmap::fromImage(ground == 3 ? wood() : felt(tones[std::clamp(ground, 0, 2)])), had = ground;
    }
    QPixmap o(s * dpr);
    o.setDevicePixelRatio(dpr);
    QPainter p(&o);
    p.drawTiledPixmap(QRect({}, s), tile);
    QRadialGradient g(s.width() * .5, s.height() * .34, std::hypot(s.width(), s.height()) * .62);
    g.setColorAt(0, QColor(255, 255, 220, 62)), g.setColorAt(.38, QColor(255, 255, 220, 14)), g.setColorAt(.55, QColor(0, 0, 0, 14)), g.setColorAt(1, QColor(0, 0, 0, 150));
    p.fillRect(QRect({}, s), g);
    return o;
}
}
