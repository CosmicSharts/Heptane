#include "songs.h"
#include <QtConcurrent>
#include <taglib/fileref.h>
#include <taglib/tag.h>
#include <taglib/tvariant.h>

static QString tr(const char *s) { return QCoreApplication::translate("Player", s); }

QString clock(int s) { return s >= 3600 ? QStringLiteral("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0')) : QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0')); }

Covers *Covers::self() {
    static auto *c = new Covers;
    return c;
}

QPixmap Covers::get(const Track &t) {
    if (t.file.isEmpty() || t.file.contains(u"://")) return {};
    const QString key = t.album.isEmpty() ? t.file : QFileInfo(t.file).path() + u'|' + t.album;
    if (const auto i = all.constFind(key); i != all.cend()) return *i;
    if (asked.contains(key)) return {};
    asked << key;
    QtConcurrent::run([file = t.file] {
        QImage m;
        const TagLib::FileRef r(QFile::encodeName(file).constData(), false);
        if (!r.isNull()) for (const auto &x : r.complexProperties("PICTURE")) {
            const auto d = x["data"].toByteVector();
            if (m.loadFromData(reinterpret_cast<const uchar *>(d.data()), int(d.size()))) break;
        }
        if (m.isNull()) {
            const QDir d = QFileInfo(file).dir();
            const auto l = d.entryList({"cover.*", "folder.*", "front.*", "albumart*.*"}, QDir::Files);
            for (const auto &f : l) if (m.load(d.filePath(f))) break;
        }
        return m.isNull() ? m : m.scaled(400, 400, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }).then(this, [this, key](const QImage &m) { all[key] = QPixmap::fromImage(m); if (ready) ready(); });
    return {};
}

void Covers::draw(QPainter *p, const QRectF &box, const Track &t) {
    const QPixmap m = get(t);
    const QSizeF s = m.isNull() ? box.size() : QSizeF(m.size()).scaled(box.size(), Qt::KeepAspectRatio);
    const QRectF r(QPointF(box.center().x() - s.width() / 2, box.bottom() - s.height()).toPoint(), s.toSize());
    p->save();
    p->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    for (int k = 4; k; --k) p->setPen(Qt::NoPen), p->setBrush(QColor(0, 0, 0, 14)), p->drawRoundedRect(r.adjusted(-k * .5, k * .3, k, k * 1.2), 2, 2);
    if (!m.isNull()) p->drawPixmap(r, m, QRectF(m.rect()));
    else {
        QLinearGradient g(r.topLeft(), r.bottomRight());
        g.setColorAt(0, QColor(0x6f8fb0)), g.setColorAt(.5, QColor(0x3f6188)), g.setColorAt(1, QColor(0x1c3454)), p->fillRect(r, g);
        QRadialGradient b(r.bottomLeft() + QPointF(r.width() * .3, 0), r.width() * .8);
        b.setColorAt(0, QColor(130, 200, 255, 130)), b.setColorAt(1, Qt::transparent), p->fillRect(r, b);
        const look::Day day;
        const qreal u = r.width() / 100;
        p->translate(r.topLeft()), p->scale(u, u);
        QPainterPath n;
        n.setFillRule(Qt::WindingFill);
        n.addPolygon(QPolygonF{{40, 30}, {72, 22}, {72, 33}, {45, 40}, {45, 70}, {40, 70}}), n.addPolygon(QPolygonF{{67, 28}, {72, 28}, {72, 63}, {67, 63}});
        n.addEllipse(QPointF(37, 70), 9, 6.6), n.addEllipse(QPointF(64, 63), 9, 6.6);
        p->translate(1, 2), p->fillPath(n, QColor(0, 0, 0, 60)), p->translate(-1, -2), p->fillPath(n, look::vertical(QRectF(0, 20, 100, 58), {{0, 0xffffffff}, {1, 0xffbcd6ee}}));
        p->resetTransform();
    }
    p->restore();
    p->save(), p->setRenderHint(QPainter::Antialiasing);
    QPainterPath g(r.topLeft());
    g.lineTo(r.topRight()), g.lineTo(r.right(), r.top() + r.height() * .26), g.quadTo(r.center().x(), r.top() + r.height() * .42, r.left(), r.top() + r.height() * .62);
    p->fillPath(g, look::vertical(QRectF(r.left(), r.top(), r.width(), r.height() * .6), {{0, 0x46ffffff}, {1, 0x0cffffff}}));
    p->setPen(QColor(0, 0, 0, 90)), p->setBrush(Qt::NoBrush), p->drawRect(r.adjusted(.5, .5, -.5, -.5)), p->setPen(QColor(255, 255, 255, 70)), p->drawRect(r.adjusted(1.5, 1.5, -1.5, -1.5));
    p->restore();
}

Songs::Songs() {
    setFrameShape(QFrame::NoFrame), setFocusPolicy(Qt::StrongFocus), viewport()->setMouseTracking(true), viewport()->setAutoFillBackground(false), setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    verticalScrollBar()->setSingleStep(Row * 2);
}

void Songs::set(const QList<Track> &t, const QList<int> &l) {
    all = t, order = l, picked.clear(), now = anchor = hot = -1;
    arrange(), verticalScrollBar()->setValue(0);
}

QList<int> Songs::chosen() const {
    QList<int> l;
    for (int i = 0; i < order.size(); ++i) if (picked.contains(i)) l << order[i];
    return l;
}

void Songs::arrange() {
    auto less = [](const QString &a, const QString &b) { return QString::localeAwareCompare(a, b); };
    std::ranges::stable_sort(order, [&](int x, int y) {
        const auto &a = all[x], &b = all[y];
        if (sort == Length) return a.seconds < b.seconds;
        if (sort != Album) if (const int d = sort == Artist ? less(a.artist, b.artist) : sort == Genre ? less(a.genre, b.genre) : less(a.title, b.title)) return d < 0;
        if (a.album.isEmpty() != b.album.isEmpty()) return b.album.isEmpty();
        if (const int d = less(a.album, b.album)) return d < 0;
        return a.number != b.number ? a.number < b.number : less(a.title, b.title) < 0;
    });
    layOut();
}

void Songs::layOut() {
    groups.clear();
    int h = 0;
    if (grouped()) {
        for (int i = 0; i < order.size();) {
            int j = i;
            while (j < order.size() && all[order[j]].album == all[order[i]].album) ++j;
            const int n = std::max((j - i) * Row + 8, 174);
            groups << Group{i, j, h, n}, h += n, i = j;
        }
    } else h = int(order.size()) * Row + 6;
    verticalScrollBar()->setRange(0, std::max(0, h - viewport()->height() + Top)), verticalScrollBar()->setPageStep(viewport()->height() - Top), viewport()->update();
}

int Songs::width(int c) const {
    const int w = viewport()->width();
    const bool wide = w > 640;
    switch (c) {
    case Album: return grouped() ? 164 : w > 500 ? 130 : 0;
    case Number: return 30;
    case Length: return 54;
    case Artist: return w > 430 ? 136 : 0;
    case Genre: return wide ? 100 : 0;
    default: return std::max(80, w - width(Album) - width(Number) - width(Length) - width(Artist) - width(Genre));
    }
}
int Songs::left(int c) const { int x = 0; for (int i = 0; i < c; ++i) x += width(i); return x; }
int Songs::y(int i) const {
    if (!grouped()) return i * Row + 2;
    for (const auto &g : groups) if (i < g.last) return g.y + 6 + (i - g.first) * Row;
    return 0;
}

int Songs::at(QPoint p, int *group) const {
    if (group) *group = -1;
    const int v = p.y() - Top + verticalScrollBar()->value();
    if (p.y() < Top) return -1;
    if (!grouped()) return v - 2 >= 0 && (v - 2) / Row < order.size() ? (v - 2) / Row : -1;
    for (int k = 0; k < groups.size(); ++k) {
        const auto &g = groups[k];
        if (v < g.y || v >= g.y + g.h) continue;
        if (p.x() < width(Album)) { if (group) *group = k; return -1; }
        const int i = g.first + (v - g.y - 6) / Row;
        return v >= g.y + 6 && i < g.last ? i : -1;
    }
    return -1;
}

void Songs::paintEvent(QPaintEvent *) {
    QPainter p(viewport());
    const QRect r = viewport()->rect();
    p.fillRect(r, look::tone(0xffffff)), p.setFont(look::font());
    const int off = Top - verticalScrollBar()->value(), x0 = left(Number);
    const bool live = hasFocus();
    for (const auto &g : groups) {
        const int t = g.y + off;
        if (t > r.bottom() || t + g.h < Top) continue;
        const auto &a = all[order[g.first]];
        Covers::self()->draw(&p, QRectF(14, t + 9, 100, 100), a);
        const QStringList lines{a.album.isEmpty() ? tr("Unknown album") : a.album, a.artist.isEmpty() ? tr("Unknown artist") : a.artist, a.genre, a.year ? QString::number(a.year) : QString()};
        int n = t + 114;
        for (int k = 0; k < lines.size(); ++k) {
            if (lines[k].isEmpty() || n + 15 > t + g.h) continue;
            p.setPen(k ? look::tone(0x6d7f94) : look::tone(0x1e395b)), p.drawText(QRect(13, n, width(Album) - 20, 15), Qt::AlignVCenter, p.fontMetrics().elidedText(lines[k], Qt::ElideRight, width(Album) - 20)), n += 15;
        }
        if (g.last < order.size()) p.fillRect(8, t + g.h - 1, r.width() - 16, 1, look::tone(0xe4ecf5));
    }
    for (int i = 0; i < order.size(); ++i) {
        const int t = y(i) + off;
        if (t > r.bottom()) break;
        if (t + Row < Top) continue;
        const auto &a = all[order[i]];
        const QRect row(grouped() ? x0 : 1, t, r.width() - (grouped() ? x0 : 1) - 2, Row);
        look::item(&p, row, picked.contains(i), i == hot, live);
        if (i == now && live && !picked.contains(i)) p.setPen(QPen(look::tone(0x7da2ce), 1, Qt::DotLine)), p.setBrush(Qt::NoBrush), p.drawRect(row.adjusted(1, 1, -2, -2));
        const bool on = !playing.isEmpty() && a.file == playing;
        auto cell = [&](int c, const QString &s, int align = Qt::AlignLeft) {
            const QRect b(left(c) + 6, t, width(c) - 12, Row);
            if (b.width() > 8) p.setPen(on ? look::tone(0x0a6cce) : c == Title ? look::tone(0x101418) : look::tone(0x53677f)), p.drawText(b, Qt::AlignVCenter | align, p.fontMetrics().elidedText(s, Qt::ElideRight, b.width()));
        };
        if (!grouped()) cell(Album, a.album);
        if (on) p.setPen(Qt::NoPen), p.setBrush(look::tone(0x0a6cce)), p.setRenderHint(QPainter::Antialiasing), p.drawPolygon(QPolygonF{QPointF(left(Number) + 13, t + 6), QPointF(left(Number) + 20, t + 10), QPointF(left(Number) + 13, t + 14)}), p.setRenderHint(QPainter::Antialiasing, false);
        else if (a.number) cell(Number, QString::number(a.number), Qt::AlignRight);
        cell(Title, a.title), cell(Length, a.seconds ? clock(a.seconds) : QString(), Qt::AlignRight), cell(Artist, a.artist), cell(Genre, a.genre);
    }
    const QRect h(0, 0, r.width(), Top - 1);
    p.fillRect(h, look::vertical(h, {{0, 0xffffffff}, {.45, 0xffffffff}, {.46, 0xfff7f8fa}, {1, 0xfff1f2f4}})), p.fillRect(0, Top - 2, r.width(), 1, look::tone(0xd5d5d5));
    const char *names[]{"Album", "#", "Title", "Length", "Contributing artist", "Genre"};
    for (int c = 0; c < Count; ++c) {
        if (!width(c)) continue;
        const QRect b(left(c), 0, width(c), Top - 1);
        if (c == head) look::panel(&p, QRectF(b).adjusted(.5, -2, -.5, -.5), 2, look::vertical(b, {{0, 0xfff1faff}, {.45, 0xffe3f5fe}, {.46, 0xffbde8fc}, {1, 0xffa9dff8}}), 0xff93c9e3);
        p.fillRect(b.right(), 0, 1, Top - 2, look::tone(0xe5e5e5)), p.setPen(look::tone(0x4c607a)), p.drawText(b.adjusted(6, 1, -6, 0), Qt::AlignVCenter | (c == Number || c == Length ? Qt::AlignRight : Qt::AlignLeft), tr(names[c]));
        if (c == sort) p.setRenderHint(QPainter::Antialiasing), p.setPen(Qt::NoPen), p.setBrush(look::tone(0x7ba7c9)), p.drawPolygon(QPolygonF{QPointF(b.center().x() - 4, 5), QPointF(b.center().x(), 1.5), QPointF(b.center().x() + 4, 5)}), p.setRenderHint(QPainter::Antialiasing, false);
    }
    if (order.isEmpty()) p.setPen(look::tone(0x6d7f94)), p.drawText(QRect(0, Top + 40, r.width(), 20), Qt::AlignCenter, tr("There are no items in this view."));
}

void Songs::move(int to, Qt::KeyboardModifiers m) {
    if (to < 0 || to >= order.size()) return;
    if (m & Qt::ShiftModifier) {
        if (anchor < 0) anchor = std::max(0, now);
        picked.clear();
        for (int i = std::min(anchor, to); i <= std::max(anchor, to); ++i) picked << i;
    } else if (!(m & Qt::ControlModifier)) picked = {to}, anchor = to;
    now = to;
    auto *b = verticalScrollBar();
    if (const int t = y(to); t < b->value()) b->setValue(t - 6);
    else if (t + Row > b->value() + viewport()->height() - Top) b->setValue(t + Row + 4 - viewport()->height() + Top);
    viewport()->update();
}

void Songs::mouseMoveEvent(QMouseEvent *e) {
    if (band) { if (const int i = at(e->pos()); i >= 0) move(i, Qt::ShiftModifier); return; }
    const int h = e->pos().y() < Top ? [&] { for (int c = Count - 1; c >= 0; --c) if (width(c) && e->pos().x() >= left(c)) return c == Number ? -1 : c; return -1; }() : -1, i = at(e->pos());
    if (h != head || i != hot) head = h, hot = i, viewport()->update();
}

void Songs::mousePressEvent(QMouseEvent *e) {
    if (e->pos().y() < Top) {
        if (head >= 0 && head != sort) sort = head, picked.clear(), now = -1, arrange();
        return;
    }
    int g;
    const int i = at(e->pos(), &g);
    if (g >= 0) {
        if (!(e->modifiers() & Qt::ControlModifier)) picked.clear();
        for (int k = groups[g].first; k < groups[g].last; ++k) picked << k;
        now = anchor = groups[g].first, viewport()->update();
    } else if (i < 0) picked.clear(), viewport()->update();
    else if (e->button() == Qt::RightButton && picked.contains(i)) now = i;
    else if (e->modifiers() & Qt::ControlModifier) picked.contains(i) ? void(picked.remove(i)) : void(picked << i), now = anchor = i, viewport()->update();
    else move(i, e->modifiers()), band = e->button() == Qt::LeftButton;
}

void Songs::mouseDoubleClickEvent(QMouseEvent *e) {
    int g;
    const int i = at(e->pos(), &g);
    if (e->button() != Qt::LeftButton) return;
    if (g >= 0) play(order.mid(groups[g].first, groups[g].last - groups[g].first), 0);
    else if (i >= 0) play(order, i);
}

void Songs::contextMenuEvent(QContextMenuEvent *e) {
    band = false;
    if (!picked.isEmpty()) menu(e->reason() == QContextMenuEvent::Keyboard ? viewport()->mapToGlobal(QPoint(left(Title) + 20, y(std::max(0, now)) + Top - verticalScrollBar()->value() + Row)) : e->globalPos(), chosen());
}

void Songs::keyPressEvent(QKeyEvent *e) {
    const int k = e->key(), page = (viewport()->height() - Top) / Row, n = int(order.size());
    if (e->matches(QKeySequence::SelectAll)) { for (int i = 0; i < n; ++i) picked << i; return viewport()->update(); }
    if ((k == Qt::Key_Return || k == Qt::Key_Enter) && now >= 0) return play(order, now);
    const int to = k == Qt::Key_Up ? now - 1 : k == Qt::Key_Down ? now + 1 : k == Qt::Key_Home ? 0 : k == Qt::Key_End ? n - 1 : k == Qt::Key_PageUp ? std::max(0, now - page) : k == Qt::Key_PageDown ? std::min(n - 1, now + page) : -2;
    if (to != -2) return move(std::clamp(to, 0, std::max(0, n - 1)), e->modifiers());
    if (!e->text().isEmpty() && e->text()[0].isPrint() && !(e->modifiers() & (Qt::ControlModifier | Qt::AltModifier))) {
        typed = typing.isValid() && typing.elapsed() < 900 ? typed + e->text() : e->text(), typing.start();
        for (int d = typed.size() > 1 ? 0 : 1; d <= n; ++d) if (const int i = (std::max(0, now) + d) % std::max(1, n); i < n && all[order[i]].title.startsWith(typed, Qt::CaseInsensitive)) return move(i, {});
        return;
    }
    QAbstractScrollArea::keyPressEvent(e);
}

Crumbs::Crumbs() { setFixedHeight(34), setMouseTracking(true); }

void Crumbs::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.fillRect(rect(), look::vertical(rect(), {{0, 0xffdceaf8}, {.5, 0xffeaf3fc}, {1, 0xfff6fafe}}));
    p.setRenderHint(QPainter::Antialiasing), p.setFont(look::font());
    spots.clear();
    for (int i = 0; i < 2; ++i) {
        const QRectF r(9 + i * 27, 5, 24, 24);
        const bool can = i ? on : back;
        if (can) spots << QPair{r.toRect(), i};
        const qreal f = can && hot == i ? .10 : 0;
        p.setPen(Qt::NoPen), p.setBrush(QColor(255, 255, 255, 190)), p.drawEllipse(r);
        QRadialGradient g(r.center() + QPointF(0, 8), 18);
        if (can) g.setColorAt(0, QColor::fromHslF(.54, .95, .68 + f)), g.setColorAt(.6, QColor::fromHslF(.58, .80, .45 + f)), g.setColorAt(1, QColor(0x14407c));
        else g.setColorAt(0, look::tone(0xe6eef7)), g.setColorAt(1, look::tone(0xc0cfe0));
        p.setBrush(g), p.setPen(QPen(can ? QColor(0x27507f) : QColor(0xa9bbd0), .8)), p.drawEllipse(r.adjusted(1.5, 1.5, -1.5, -1.5));
        p.setPen(Qt::NoPen), p.setBrush(look::vertical(QRectF(r.left(), r.top() + 2, 24, 11), {{0, 0xb0ffffff}, {1, 0x18ffffff}})), p.drawEllipse(QRectF(r.left() + 4, r.top() + 2.5, 16, 10));
        const qreal s = i ? 1 : -1;
        const QPointF c = r.center();
        p.setPen(QPen(can ? Qt::white : QColor(0xf4f8fc), 2.3, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin)), p.setBrush(Qt::NoBrush);
        p.drawLine(c + QPointF(-5 * s, 0), c + QPointF(4 * s, 0)), p.drawPolyline(QPolygonF{c + QPointF(.3 * s, -4.4), c + QPointF(4.7 * s, 0), c + QPointF(.3 * s, 4.4)});
    }
    int x = 74;
    for (int i = 0; i < trail.size(); ++i) {
        const int w = p.fontMetrics().horizontalAdvance(trail[i].first);
        const QRect b(x - 5, 6, w + 10, 22);
        if (hot == 10 + i) look::panel(&p, QRectF(b).adjusted(.5, .5, -.5, -.5), 2, look::vertical(b, {{0, 0xfff4faff}, {.5, 0xffdbeefc}, {.51, 0xffc6e4fa}, {1, 0xffe0f3ff}}), 0xff8fbbe0);
        spots << QPair{b, 10 + i};
        p.setPen(look::tone(0x1e4a7e)), p.drawText(b, Qt::AlignCenter, trail[i].first), x += w + 10;
        if (i + 1 < trail.size()) p.setPen(Qt::NoPen), p.setBrush(look::tone(0x4a6f98)), p.drawPolygon(QPolygonF{QPointF(x, 13.5), QPointF(x + 4, 17), QPointF(x, 20.5)}), x += 13;
    }
    const QRect b(width() - 74, 7, 62, 27);
    spots << QPair{b, 40};
    if (pane || hot == 40) {
        QPainterPath t;
        t.addRoundedRect(QRectF(b).adjusted(.5, .5, -.5, 6), 3, 3);
        p.setClipRect(rect()), p.fillPath(t, look::vertical(b, pane ? look::Stops{{0, 0xffffffff}, {1, 0xfffbfdff}} : look::Stops{{0, 0xb0ffffff}, {1, 0x50ffffff}})), p.setPen(look::tone(0xa9c1dc)), p.setBrush(Qt::NoBrush), p.drawPath(t);
    }
    p.setPen(look::tone(0x1e4a7e)), p.drawText(b, Qt::AlignCenter, tr("Play"));
}

void Crumbs::mouseMoveEvent(QMouseEvent *e) {
    int h = -1;
    for (const auto &[r, i] : std::as_const(spots)) if (r.contains(e->pos())) h = i;
    if (h != hot) hot = h, update();
}

void Crumbs::mousePressEvent(QMouseEvent *e) {
    mouseMoveEvent(e);
    if (hot == 40) toggle();
    else if (hot >= 10) open(trail[hot - 10].second);
    else if (hot >= 0) go(hot ? 1 : -1);
}

Card::Card() { setFixedHeight(152); }

void Card::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.fillRect(rect(), look::vertical(rect(), {{0, 0xfffbfdff}, {1, 0xffeef4fb}})), p.fillRect(0, height() - 1, width(), 1, look::tone(0xd6e3f1));
    p.setFont(look::font());
    if (!any) {
        p.setPen(look::tone(0x5a6f88)), p.drawText(rect().adjusted(14, 0, -14, 0), Qt::AlignCenter | Qt::TextWordWrap, tr("Drag items here to create a play list."));
        return;
    }
    Covers::self()->draw(&p, QRectF(width() / 2 - 48, 10, 96, 96), track);
    p.setPen(look::tone(0x101418)), p.drawText(QRect(8, 112, width() - 16, 16), Qt::AlignCenter, p.fontMetrics().elidedText(track.title, Qt::ElideRight, width() - 16));
    p.setPen(look::tone(0x53677f)), p.drawText(QRect(8, 128, width() - 16, 16), Qt::AlignCenter, p.fontMetrics().elidedText(track.artist.isEmpty() ? track.album : track.artist, Qt::ElideRight, width() - 16));
}
