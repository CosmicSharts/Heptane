#include "explorer.h"
#include "tags.h"
#include "shelf.h"
#include "../lib/paths.h"
#include <KApplicationTrader>
#include <KDesktopFile>
#include <KDirLister>
#include <KDirNotify>
#include <KDirModel>
#include "folds.h"
#include <KFilePreviewGenerator>
#include <KIO/PreviewJob>
#include <KWindowEffects>
#include <QtConcurrent>

#define Ink look::tone(0x1e395b)
#define Quiet look::tone(0x6d6d6d)

static void triangle(QPainter *p, QPointF c, bool open, bool hot) {
    p->setPen(QPen(look::tone(hot ? 0x27c7f7 : open ? 0x262626 : 0x989898), 1));
    p->setBrush(open ? QBrush(look::tone(hot ? 0x82dffb : 0x595959)) : QBrush(look::tone(0xffffff)));
    if (open) p->drawPolygon(QPolygonF{{c.x() + 2.5, c.y() - 3.5}, {c.x() + 2.5, c.y() + 2.5}, {c.x() - 3.5, c.y() + 2.5}});
    else p->drawPolygon(QPolygonF{{c.x() - 2, c.y() - 4}, {c.x() + 2.4, c.y()}, {c.x() - 2, c.y() + 4}});
}

static constexpr int Fold = 20;

static void heading(QPainter *p, const QRect &r, const QString &t, bool open, bool over, bool on, bool lively, QPoint mouse) {
    p->save();
    p->setClipping(false);
    if (over || on) look::item(p, r, on, over, lively);
    p->setRenderHint(QPainter::Antialiasing);
    triangle(p, {r.left() + 10.0, r.center().y() + 1.5}, open, over && mouse.x() < r.left() + Fold);
    p->setRenderHint(QPainter::Antialiasing, false);
    p->setFont(look::font(9));
    p->setPen(look::tone(0x1e3287));
    p->drawText(r.adjusted(Fold, 0, 0, 0), Qt::AlignVCenter, t);
    const int x = r.left() + Fold + p->fontMetrics().horizontalAdvance(t) + 9;
    p->fillRect(x, r.center().y() + 1, r.right() - 4 - x, 1, look::tone(0xdadada));
    p->restore();
}

Tiles::Tiles(QWidget *parent, QSize c, int i) : QAbstractScrollArea(parent), cell(c), icon(i) {
    setFrameShape(QFrame::NoFrame);
    viewport()->setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    verticalScrollBar()->setSingleStep(24);
    connect(verticalScrollBar(), &QScrollBar::valueChanged, viewport(), qOverload<>(&QWidget::update));
}

void Tiles::set(QList<Group> g) {
    groups = std::move(g);
    now = hot = hotTop = -1;
    layoutTiles();
}

const Tiles::Tile *Tiles::current() const { return now >= 0 && now < flat.size() ? &flat[now].second : nullptr; }

void Tiles::layoutTiles() {
    flat.clear(), heads.clear();
    int y = 8;
    const int w = viewport()->width(), cols = std::max(1, (w - 20) / cell.width());
    for (const auto &g : std::as_const(groups)) {
        if (g.tiles.isEmpty()) continue;
        if (!g.title.isEmpty()) heads << Top{{6, y, w - 12, 24}, g.title, int(g.tiles.size())}, y += 32;
        if (!g.title.isEmpty() && shut.contains(g.title)) continue;
        for (int i = 0; i < g.tiles.size(); ++i) flat << qMakePair(QRect(QPoint(14 + i % cols * cell.width(), y + i / cols * cell.height()), cell - QSize(4, 4)), g.tiles[i]);
        y += (int(g.tiles.size()) + cols - 1) / cols * cell.height() + 10;
    }
    tall = y;
    verticalScrollBar()->setPageStep(viewport()->height());
    verticalScrollBar()->setRange(0, std::max(0, tall - viewport()->height()));
    viewport()->update();
}

void Tiles::resizeEvent(QResizeEvent *) { layoutTiles(); }

int Tiles::at(QPoint p) const {
    p.ry() += verticalScrollBar()->value();
    for (int i = 0; i < flat.size(); ++i) if (flat[i].first.contains(p)) return i;
    return -1;
}

int Tiles::topAt(QPoint p) const {
    p.ry() += verticalScrollBar()->value();
    for (int i = 0; i < heads.size(); ++i) if (heads[i].r.contains(p)) return i;
    return -1;
}

void Tiles::paintEvent(QPaintEvent *e) {
    QPainter p(viewport());
    p.fillRect(e->rect(), look::tone(0xffffff));
    p.translate(0, -verticalScrollBar()->value());
    p.setRenderHint(QPainter::Antialiasing);
    for (int i = 0; i < heads.size(); ++i) heading(&p, heads[i].r, QStringLiteral("%1 (%2)").arg(heads[i].title).arg(heads[i].count), !shut.contains(heads[i].title), i == hotTop, false, isActiveWindow(), viewport()->mapFromGlobal(QCursor::pos()));
    p.setFont(look::font());
    for (int i = 0; i < flat.size(); ++i) {
        const auto &[r, t] = flat[i];
        look::item(&p, r, i == now, i == hot, isActiveWindow());
        if (captions) {
            p.drawPixmap(r.center().x() - icon / 2, r.top() + 6, look::pixmap(t.icon, icon, this));
            p.setPen(look::tone(0));
            p.drawText(r.adjusted(3, icon + 10, -3, -2), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, t.title);
            continue;
        }
        p.drawPixmap(r.left() + 5, r.center().y() - icon / 2, look::pixmap(t.icon, icon, this));
        const QRect b(r.left() + icon + 13, r.top(), r.width() - icon - 18, r.height());
        const int lines = 1 + (t.used >= 0) + !t.note.isEmpty() + !t.extra.isEmpty();
        int y = r.center().y() - (lines * 15 + (t.used >= 0 ? 3 : 0)) / 2 + 1;
        auto line = [&](const QString &s, const QColor &c) {
            p.setPen(c);
            p.drawText(QRect(b.left(), y, b.width(), 15), Qt::AlignVCenter, p.fontMetrics().elidedText(s, Qt::ElideRight, b.width()));
            y += 15;
        };
        line(t.title, look::tone(0));
        if (t.used >= 0) {
            const QRect g(b.left(), y + 1, std::min(b.width() - 6, 180), 14);
            p.setRenderHint(QPainter::Antialiasing, false);
            p.fillRect(g, look::tone(0xb2b2b2));
            p.fillRect(g.adjusted(1, 1, -1, -1), look::vertical(g, {{0, 0xfff3f3f3}, {.5, 0xffdedede}, {.51, 0xffcfcfcf}, {1, 0xffe6e6e6}}));
            QRect f = g.adjusted(1, 1, -1, -1);
            f.setWidth(int(f.width() * t.used));
            p.fillRect(f, t.used > .9 ? look::vertical(g, {{0, 0xfff4a8a0}, {.5, 0xffe05a50}, {.51, 0xffda2618}, {1, 0xffe8584a}}) : look::vertical(g, {{0, 0xff9adcee}, {.5, 0xff4bbbd8}, {.51, 0xff26a0c5}, {1, 0xff52c0dc}}));
            p.setRenderHint(QPainter::Antialiasing);
            y += 18;
        }
        if (!t.note.isEmpty()) line(t.note, Quiet);
        if (!t.extra.isEmpty()) line(t.extra, Quiet);
    }
}

void Tiles::mouseMoveEvent(QMouseEvent *e) {
    const int i = at(e->position().toPoint());
    const int t = topAt(e->position().toPoint());
    if (i != hot || t >= 0 || t != hotTop) hot = i, hotTop = t, viewport()->update();
    viewport()->setCursor(singleClick && hot >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

void Tiles::mousePressEvent(QMouseEvent *e) {
    now = at(e->position().toPoint());
    if (const int t = topAt(e->position().toPoint()); t >= 0 && e->button() == Qt::LeftButton && e->position().x() < heads[t].r.left() + Fold) {
        if (!shut.remove(heads[t].title)) shut.insert(heads[t].title);
        layoutTiles();
    }
    viewport()->update();
    Q_EMIT selectionChanged();
}

void Tiles::mouseReleaseEvent(QMouseEvent *e) {
    if (now < 0 || now >= flat.size()) return;
    const Tile t = flat[now].second;
    if (e->button() == Qt::RightButton && t.menu) {
        auto *m = new QMenu(this);
        t.menu(m);
        showMenu(m, viewport(), e->position().toPoint());
    } else if (e->button() == Qt::LeftButton && singleClick && t.open) t.open();
}

void Tiles::mouseDoubleClickEvent(QMouseEvent *e) {
    if (const int t = topAt(e->position().toPoint()); t >= 0 && e->button() == Qt::LeftButton) {
        if (!shut.remove(heads[t].title)) shut.insert(heads[t].title);
        return layoutTiles();
    }
    if (e->button() != Qt::LeftButton || singleClick || now < 0) return;
    if (const Tile t = flat[now].second; t.open) t.open();
}

void Tiles::leaveEvent(QEvent *) { hot = hotTop = -1, viewport()->update(); }

void Tiles::keyPressEvent(QKeyEvent *e) {
    const int cols = std::max(1, (viewport()->width() - 20) / cell.width());
    int to = now;
    switch (e->key()) {
    case Qt::Key_Right: ++to; break;
    case Qt::Key_Left: --to; break;
    case Qt::Key_Down: to += cols; break;
    case Qt::Key_Up: to -= cols; break;
    case Qt::Key_Return: case Qt::Key_Enter: if (const auto *t = current(); t && t->open) return t->open(); return;
    default: return QAbstractScrollArea::keyPressEvent(e);
    }
    if (flat.isEmpty()) return;
    now = std::clamp<int>(to, 0, flat.size() - 1);
    viewport()->update();
    Q_EMIT selectionChanged();
}

class BarButton : public QToolButton {
public:
    explicit BarButton(QWidget *parent) : QToolButton(parent) {
        setFont(look::font());
        setFocusPolicy(Qt::NoFocus);
        setIconSize({16, 16});
    }
    bool drops = false;
    void opens(std::function<void(QMenu *)> fill) {
        drops = true;
        connect(this, &QToolButton::pressed, this, [this, fill] {
            auto *m = new QMenu(this);
            fill(m);
            setProperty("open", true);
            connect(m, &QMenu::aboutToHide, this, [this] { setProperty("open", false), setDown(false), setAttribute(Qt::WA_UnderMouse, rect().contains(mapFromGlobal(QCursor::pos()))), update(); });
            ::showMenu(m, this, {0, height()});
        });
    }
    QSize sizeHint() const override {
        const int t = text().isEmpty() ? 0 : fontMetrics().horizontalAdvance(text());
        return {t + (icon().isNull() ? 0 : 16 + (t ? 6 : 0)) + (drops ? 14 : 0) + 16, 25};
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        const qreal f = look::Fade::value(this, 0, underMouse() && isEnabled(), this, 140);
        if (isDown() || property("open").toBool() || isChecked()) look::barButton(&p, rect(), look::Pressed);
        else if (f > 0) p.setOpacity(f), look::barButton(&p, rect(), look::Hot), p.setOpacity(1);
        int x = 8;
        if (!icon().isNull()) p.drawPixmap(x, (height() - 16) / 2, look::pixmap(icon(), 16, this)), x += 22;
        p.setPen(isEnabled() ? Ink : look::tone(0xa0a8b4));
        p.drawText(QRect(x, 0, width(), height()), Qt::AlignVCenter, text());
        if (drops) look::arrow(&p, {width() - 11.0, height() / 2.0 + .5}, 7, Qt::DownArrow, isEnabled() ? Ink : look::tone(0xa0a8b4));
    }
};

CommandBar::CommandBar(QWidget *parent) : QWidget(parent) {
    setFixedHeight(32);
    auto *l = new QHBoxLayout(this);
    l->setContentsMargins(6, 2, 8, 4);
    l->setSpacing(0);
    left = new QHBoxLayout, right = new QHBoxLayout;
    left->setSpacing(0), right->setSpacing(1);
    l->addLayout(left), l->addStretch(1), l->addLayout(right);
}

void CommandBar::paintEvent(QPaintEvent *) {
    QPainter p(this);
    look::commandBar(&p, rect());
}

void CommandBar::clear() {
    for (auto *l : {left, right})
        while (auto *i = l->takeAt(0)) {
            if (i->widget()) i->widget()->hide(), i->widget()->deleteLater();
            delete i;
        }
}

QToolButton *CommandBar::add(const QString &text, std::function<void()> go, const QIcon &icon, bool r) {
    auto *b = new BarButton(this);
    b->setText(text), b->setIcon(icon);
    (r ? right : left)->addWidget(b);
    connect(b, &QToolButton::clicked, this, [go] { go(); });
    return b;
}

QToolButton *CommandBar::addMenu(const QString &text, std::function<void(QMenu *)> fill, const QIcon &icon, bool r) {
    auto *b = new BarButton(this);
    b->setText(text), b->setIcon(icon);
    (r ? right : left)->addWidget(b);
    b->opens(std::move(fill));
    return b;
}

class Address : public QWidget {
public:
    std::function<void(const QUrl &)> go;
    std::function<void()> refresh;
    qreal progress = -1;

    explicit Address(QWidget *parent) : QWidget(parent) {
        setMouseTracking(true);
        edit = new QLineEdit(this);
        edit->setFrame(false);
        edit->setFont(look::font());
        look::css(edit, QStringLiteral("QLineEdit{border:0;background:white;padding:0 2px}"));
        edit->hide();
        connect(edit, &QLineEdit::returnPressed, this, [this] {
            const QUrl u = files::parse(edit->text(), url);
            leave();
            if (u.isLocalFile() && QFileInfo(u.toLocalFile()).isFile()) return open(u);
            if (u.isLocalFile() ? QFileInfo::exists(u.toLocalFile()) : u.isValid() && u.scheme() != u"http" && u.scheme() != u"https") return go(u);
            if (u.scheme().startsWith(u"http")) return open(u);
            QMessageBox::critical(window(), tr("Explorer"), tr("Heptane can't find '%1'. Check the spelling and try again.").arg(edit->text()));
        });
        edit->installEventFilter(this);
    }
    void set(const QUrl &u) {
        url = u;
        crumbs = files::crumbs(u);
        icon = files::iconFor(u);
        leave();
        measure();
        update();
    }
    void type() {
        edit->setText(files::shown(url));
        edit->setGeometry(24, 2, width() - 24 - 46, height() - 4);
        edit->show();
        edit->setFocus();
        edit->selectAll();
        update();
    }

protected:
    enum { Root = -2, History = -3, Reload = -4 };
    struct Zone { QRect r; int crumb; bool arrow; };

    void measure() {
        zones.clear();
        const QFontMetrics fm(look::font());
        const int end = width() - 48;
        int first = 0;
        QList<int> widths;
        int total = 24 + 16;
        for (const auto &c : std::as_const(crumbs)) widths << fm.horizontalAdvance(files::label(c)) + 10, total += widths.last() + 16;
        while (first < crumbs.size() - 1 && total > end) total -= widths[first++] + 16;
        int x = 24;
        zones << Zone{{x, 1, 16, height() - 2}, Root, true};
        x += 16;
        for (int i = first; i < crumbs.size(); ++i) {
            const int w = std::min(widths[i], std::max(20, end - x - 16));
            zones << Zone{{x, 1, w, height() - 2}, i, false};
            x += w;
            zones << Zone{{x, 1, 16, height() - 2}, i, true};
            x += 16;
        }
        zones << Zone{{width() - 46, 1, 18, height() - 2}, History, true} << Zone{{width() - 26, 1, 25, height() - 2}, Reload, false};
        if (hot >= zones.size()) hot = -1;
    }
    void resizeEvent(QResizeEvent *) override {
        measure();
        if (edit->isVisible()) edit->setGeometry(24, 2, width() - 70, height() - 4);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        const bool lit = underMouse() || edit->isVisible();
        p.fillRect(rect(), veil(lit));
        if (progress >= 0) {
            QRect g(1, 1, int((width() - 2) * std::min(progress, 1.0)), height() - 2);
            p.fillRect(g, look::vertical(g, {{0, 0xffc8f4c8}, {.5, 0xff8ce28c}, {.51, 0xff66d466}, {1, 0xffa6eca6}}));
        }
        p.setPen(QColor(0x5a, 0x6c, 0x80, 200));
        p.drawRect(rect().adjusted(0, 0, -1, -1));
        p.drawPixmap(4, (height() - 16) / 2, look::pixmap(icon, 16, this));
        p.setFont(look::font());
        for (int i = 0; i < zones.size(); ++i) {
            const auto &z = zones[i];
            const bool typing = edit->isVisible();
            if (typing && z.crumb >= Root) continue;
            const bool mate = hot >= 0 && hot < zones.size() && z.crumb >= 0 && zones[hot].crumb == z.crumb;
            if (i == hot || mate || i == menuAt) {
                const QRect r = z.r.adjusted(0, 0, 0, 0);
                const bool main = i == hot || i == menuAt;
                p.fillRect(r, main ? look::halves(r, 0xffeaf6fd, 0xffd7effc, 0xffbde6fd, 0xffa6d9f4) : look::halves(r, 0xfff2f2f2, 0xffebebeb, 0xffdddddd, 0xffcfcfcf));
                p.setPen(look::tone(main ? 0x3c7fb1 : 0x8e8f8f));
                p.drawRect(r.adjusted(0, -1, -1, 0));
            }
            if (z.crumb == Reload) {
                p.fillRect(z.r.left() - 1, 1, 1, height() - 2, look::tone(0xb6c4d4));
                p.drawPixmap(z.r.center() - QPoint(7, 7), look::pixmap(look::icon(QStringLiteral("view-refresh")), 16, this));
            } else if (z.arrow) look::arrow(&p, QRectF(z.r).center(), z.crumb == History ? 7 : 6, z.crumb == History || i == menuAt ? Qt::DownArrow : Qt::RightArrow, look::tone(0));
            else p.setPen(look::tone(0)), p.drawText(z.r.adjusted(5, 0, -4, 0), Qt::AlignVCenter, p.fontMetrics().elidedText(files::label(crumbs[z.crumb]), Qt::ElideRight, z.r.width() - 8));
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        int now = -1;
        for (int i = 0; i < zones.size(); ++i) if (zones[i].r.contains(e->position().toPoint())) now = i;
        if (now != hot) hot = now, update();
    }
    void leaveEvent(QEvent *) override { hot = -1, update(); }
    void mousePressEvent(QMouseEvent *e) override {
        mouseMoveEvent(e);
        if (hot < 0) return type();
        const Zone z = zones[hot];
        if (!z.arrow) return;
        auto *m = new QMenu(this);
        auto item = [&](const QUrl &u, bool bold = false) {
            auto *a = m->addAction(files::iconFor(u), files::label(u), this, [this, u] { go(u); });
            if (bold) m->setDefaultAction(a);
        };
        if (z.crumb == Root)
            for (const auto &u : {QUrl::fromLocalFile(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)), QUrl("libraries:/"), QUrl::fromLocalFile(QDir::homePath()), QUrl("computer:/"), QUrl("network:/"), QUrl("control:/"), QUrl("trash:/")}) item(u);
        else if (z.crumb == History)
            for (const auto &s : settings("Explorer").readEntry("Typed", QStringList())) item(QUrl(s));
        else {
            const QUrl u = crumbs[z.crumb], next = crumbs.value(z.crumb + 1);
            if (u.scheme() == u"computer") {
                for (const auto &d : files::drives()) m->addAction(look::icon(d.icon()), d.title(), this, [this, d] { files::openDrive(d, go); });
            } else if (u.isLocalFile())
                for (const auto &i : QDir(u.toLocalFile()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::LocaleAware | QDir::IgnoreCase).mid(0, 400)) {
                    if (const QUrl c = QUrl::fromLocalFile(i.filePath()); !files::guarded(KFileItem(c)) || !files::option("Protected", true)) item(c, i.filePath() == next.toLocalFile());
                }
            else if (u.scheme() == u"control")
                for (const auto &c : controlPages()) m->addAction(look::icon(QLatin1String(c.icon)), tr(c.name), this, [id = QString::fromLatin1(c.id)] { ::control(id); });
        }
        if (m->isEmpty()) return delete m;
        menuAt = hot;
        connect(m, &QMenu::aboutToHide, this, [this] { menuAt = -1, update(); });
        showMenu(m, this, z.r.bottomLeft() + QPoint(-20, 2));
        update();
    }
    void mouseReleaseEvent(QMouseEvent *) override {
        if (hot < 0 || zones[hot].arrow) return;
        if (zones[hot].crumb == Reload) refresh();
        else go(crumbs[zones[hot].crumb]);
    }
    bool eventFilter(QObject *, QEvent *e) override {
        if (e->type() == QEvent::FocusOut && static_cast<QFocusEvent *>(e)->reason() != Qt::PopupFocusReason) leave();
        if (e->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) return leave(), true;
        return false;
    }

private:
    void leave() { edit->hide(), update(); }
    QUrl url;
    QList<QUrl> crumbs;
    QList<Zone> zones;
    QIcon icon;
    QLineEdit *edit;
    int hot = -1, menuAt = -1;
};

class Strip : public QWidget {
public:
    explicit Strip(Explorer *e) : QWidget(e), owner(e) {
        setFixedHeight(Explorer::StripHeight);
        setMouseTracking(true);
        address = new Address(this);
        address->go = [e](const QUrl &u) { e->go(u); };
        address->refresh = [e] { e->reload(); };
        search = new SearchBox(this);
    }
    Address *address;
    SearchBox *search;

protected:
    QRect orb(int i) const { return {5 + i * 28, 3, 27, 27}; }
    void resizeEvent(QResizeEvent *) override {
        const int wish = settings("Explorer").readEntry("SearchWidth", 0), s = std::clamp(wish ? wish : std::min(width() / 4, 240), 120, std::max(120, width() - 330));
        search->setGeometry(width() - s - 6, 5, s, 23);
        address->setGeometry(80, 5, width() - s - 80 - 14, 23);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool can[2] = {owner->at > 0, owner->at + 1 < owner->back.size()};
        QPainterPath bed;
        bed.addRoundedRect(QRectF(orb(0)).united(orb(1)).adjusted(-1, -1, 1, 1), 14.5, 14.5);
        p.fillPath(bed, QColor(20, 40, 70, 60));
        for (int i = 0; i < 2; ++i) {
            const QRectF r = QRectF(orb(i)).adjusted(1, 1, -1, -1);
            const qreal f = look::Fade::value(this, i, hot == i && can[i], this, 160);
            QPainterPath c;
            c.addEllipse(r);
            if (can[i]) {
                p.fillPath(c, look::vertical(r, {{0, 0xffa9c8ea}, {.49, 0xff4d86c4}, {.5, 0xff164f9c}, {1, 0xff3f9be0}}));
                if (f > 0) p.setOpacity(f), p.fillPath(c, look::vertical(r, {{0, 0xffd3ecff}, {.49, 0xff64b0ea}, {.5, 0xff1f76cc}, {1, 0xff7ee0ff}})), p.setOpacity(1);
                if (down == i) p.fillPath(c, QColor(0, 20, 60, 90));
            } else p.fillPath(c, look::vertical(r, {{0, 0x70ffffff}, {.5, 0x38ffffff}, {.51, 0x18ffffff}, {1, 0x40ffffff}}));
            p.setPen(QPen(QColor(255, 255, 255, can[i] ? 190 : 120), 1));
            p.drawEllipse(r.adjusted(.8, .8, -.8, -.8));
            p.setPen(QPen(QColor(16, 36, 70, can[i] ? 220 : 110), 1));
            p.drawEllipse(r);
            const QPointF m = r.center();
            const qreal d = i ? -1 : 1;
            QPainterPath a;
            a.addPolygon(QPolygonF{{m.x() - 6.5 * d, m.y()}, {m.x() - .4 * d, m.y() - 6}, {m.x() + 1.9 * d, m.y() - 3.7}, {m.x() - .3 * d, m.y() - 1.6}, {m.x() + 6.3 * d, m.y() - 1.6}, {m.x() + 6.3 * d, m.y() + 1.6}, {m.x() - .3 * d, m.y() + 1.6}, {m.x() + 1.9 * d, m.y() + 3.7}, {m.x() - .4 * d, m.y() + 6}});
            p.setPen(Qt::NoPen);
            if (can[i]) p.fillPath(a.translated(0, 1), QColor(0, 20, 60, 120));
            p.fillPath(a, QColor(255, 255, 255, can[i] ? 255 : 150));
        }
        if (hot == 2) look::panel(&p, {62, 5, 15, 23}, 2.5, QColor(255, 255, 255, 90), 0x60203040);
        look::arrow(&p, {69.5, 17}, 7, Qt::DownArrow, QColor(20, 30, 50, owner->back.size() > 1 ? 230 : 90));
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        const QPoint q = e->position().toPoint();
        if (down == 3) {
            auto g = settings("Explorer");
            g.writeEntry("SearchWidth", std::max(120, width() - 6 - q.x() - 4));
            return resizeEvent(nullptr);
        }
        const int now = orb(0).contains(q) ? 0 : orb(1).contains(q) ? 1 : QRect(62, 4, 15, 25).contains(q) ? 2 : q.x() > address->geometry().right() && q.x() < search->x() ? 3 : -1;
        if (now != hot) hot = now, setCursor(hot == 3 ? Qt::SplitHCursor : Qt::ArrowCursor), update();
    }
    void leaveEvent(QEvent *) override { hot = -1, update(); }
    void mousePressEvent(QMouseEvent *e) override {
        mouseMoveEvent(e);
        down = hot;
        if (hot < 0) return QWidget::mousePressEvent(e);
        if (hot == 3) return;
        if (hot == 2 || e->button() == Qt::RightButton) {
            auto *m = new QMenu(this);
            for (int i = int(owner->back.size()) - 1; i >= 0; --i) {
                auto *a = m->addAction(files::label(owner->back[i]), owner, [this, i] { owner->at = i; owner->go(owner->back[i], false); });
                if (i == owner->at) a->setCheckable(true), a->setChecked(true);
            }
            showMenu(m, this, {4, height() - 2});
        }
        update();
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (down == hot && hot >= 0 && hot < 2 && e->button() == Qt::LeftButton) step(hot ? 1 : -1);
        down = -1;
        update();
    }

public:
    void step(int d) {
        const int to = owner->at + d;
        if (to < 0 || to >= owner->back.size()) return;
        owner->at = to;
        owner->go(owner->back[to], false);
    }

private:
    Explorer *owner;
    int hot = -1, down = -1;
};

class Nav : public QTreeWidget {
public:
    std::function<void(const QUrl &)> go;
    std::function<void(const QUrl &, QPoint)> context;

    explicit Nav(QWidget *parent) : QTreeWidget(parent) {
        setHeaderHidden(true);
        setFrameShape(QFrame::NoFrame);
        setIndentation(12);
        setIconSize({16, 16});
        setMouseTracking(true);
        setRootIsDecorated(true);
        setFont(look::font());
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        setAcceptDrops(true);
        setAnimated(false);
        setExpandsOnDoubleClick(false);
        connect(this, &QTreeWidget::itemExpanded, this, &Nav::grow);
        connect(this, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *i) { visit(i); });
        fill();
    }
    void fill() {
        clear();
        auto root = [&](const QString &t, const QString &icon, const QUrl &u, bool open = true) {
            auto *i = new QTreeWidgetItem(this, {t});
            i->setIcon(0, look::icon(icon));
            i->setData(0, Qt::UserRole, u);
            i->setData(0, Qt::UserRole + 1, true);
            i->setExpanded(open);
            return i;
        };
        auto leaf = [&](QTreeWidgetItem *p, const QString &t, const QIcon &icon, const QUrl &u, bool lazy) {
            auto *i = new QTreeWidgetItem(p, {t});
            i->setIcon(0, icon);
            i->setData(0, Qt::UserRole, u);
            if (lazy) i->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
            return i;
        };
        const auto home = [](QStandardPaths::StandardLocation l) { return QUrl::fromLocalFile(QStandardPaths::writableLocation(l)); };
        auto *fav = root(tr("Favorites"), QStringLiteral("favorites"), {});
        for (auto l : {QStandardPaths::DesktopLocation, QStandardPaths::DownloadLocation}) leaf(fav, files::label(home(l)), files::iconFor(home(l)), home(l), false);
        for (const auto &s : settings("Explorer").readEntry("Favorites", QStringList())) leaf(fav, files::label(QUrl(s)), files::iconFor(QUrl(s)), QUrl(s), false);
        const bool every = files::option("NavAll");
        auto *top = every ? root(tr("Desktop"), QStringLiteral("user-desktop"), home(QStandardPaths::DesktopLocation)) : nullptr;
        auto part = [&](const QString &t, const QString &icon, const QUrl &u) { return top ? leaf(top, t, look::icon(icon), u, false) : root(t, icon, u); };
        auto *lib = part(tr("Libraries"), QStringLiteral("library"), QUrl(QStringLiteral("libraries:/")));
        for (auto l : {QStandardPaths::DocumentsLocation, QStandardPaths::MusicLocation, QStandardPaths::PicturesLocation, QStandardPaths::MoviesLocation}) leaf(lib, files::label(home(l)), files::iconFor(home(l)), home(l), true);
        if (top) leaf(top, userName(), look::icon(QStringLiteral("user-home")), QUrl::fromLocalFile(QDir::homePath()), true);
        computer = part(tr("Computer"), QStringLiteral("computer"), QUrl(QStringLiteral("computer:/")));
        refreshDrives();
        auto *net = part(tr("Network"), QStringLiteral("network-workgroup"), QUrl(QStringLiteral("network:/")));
        net->setChildIndicatorPolicy(QTreeWidgetItem::DontShowIndicatorWhenChildless);
        if (top) part(tr("Control Panel"), QStringLiteral("preferences-system"), QUrl(QStringLiteral("control:/"))), part(tr("Recycle Bin"), QStringLiteral("user-trash"), QUrl(QStringLiteral("trash:/")));
        for (int i = 0; i < topLevelItemCount(); ++i) topLevelItem(i)->setExpanded(topLevelItem(i) != net);
        if (top) computer->setExpanded(true);
    }
    void refreshDrives() {
        qDeleteAll(computer->takeChildren());
        for (const auto &d : files::drives()) {
            auto *i = new QTreeWidgetItem(computer, {d.title()});
            i->setIcon(0, look::icon(d.icon()));
            i->setData(0, Qt::UserRole, d.mounted ? QUrl::fromLocalFile(d.path) : QUrl());
            i->setData(0, Qt::UserRole + 2, d.udi);
            if (d.mounted) i->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
        }
    }
    void mark(const QUrl &u) {
        setCurrentItem(nullptr);
        for (QTreeWidgetItemIterator it(this); *it; ++it)
            if ((*it)->data(0, Qt::UserRole).toUrl().matches(u, QUrl::StripTrailingSlash)) return setCurrentItem(*it), scrollToItem(*it);
        if (!u.isLocalFile() || !files::option("NavFollow")) return;
        QTreeWidgetItem *best = nullptr;
        for (QTreeWidgetItemIterator it(this); *it; ++it) {
            const QUrl p = (*it)->data(0, Qt::UserRole).toUrl();
            if (p.isParentOf(u) && (!best || p.path().size() > best->data(0, Qt::UserRole).toUrl().path().size())) best = *it;
        }
        while (best) {
            best->setExpanded(true);
            QTreeWidgetItem *next = nullptr;
            for (int i = 0; i < best->childCount(); ++i) if (const QUrl p = best->child(i)->data(0, Qt::UserRole).toUrl(); p == u || p.isParentOf(u)) next = best->child(i);
            if (next && next->data(0, Qt::UserRole).toUrl() == u) return setCurrentItem(next), scrollToItem(next);
            best = next;
        }
    }

protected:
    void grow(QTreeWidgetItem *i) {
        const QUrl u = i->data(0, Qt::UserRole).toUrl();
        if (i->childCount() || !u.isLocalFile()) return;
        const bool all = settings("Explorer").readEntry("Hidden", false);
        for (const auto &d : QDir(u.toLocalFile()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | (all ? QDir::Hidden : QDir::Filters()), QDir::Name | QDir::LocaleAware | QDir::IgnoreCase)) {
            const QUrl c = QUrl::fromLocalFile(d.filePath());
            if (files::guarded(KFileItem(c)) && files::option("Protected", true)) continue;
            auto *n = new QTreeWidgetItem(i, {files::label(c)});
            n->setIcon(0, files::iconFor(c));
            n->setData(0, Qt::UserRole, c);
            bool deep = false;
            for (QDirIterator it(d.filePath(), QDir::Dirs | QDir::NoDotAndDotDot); it.hasNext() && !deep;) it.next(), deep = true;
            if (deep) n->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
        }
        if (!i->childCount()) i->setChildIndicatorPolicy(QTreeWidgetItem::DontShowIndicator);
    }
    void visit(QTreeWidgetItem *i) {
        const QUrl u = i->data(0, Qt::UserRole).toUrl();
        const QString udi = i->data(0, Qt::UserRole + 2).toString();
        if (!udi.isEmpty() && u.isEmpty())
            for (const auto &d : files::drives()) if (d.udi == udi) return files::openDrive(d, go);
        if (!u.isEmpty()) go(u);
        else i->setExpanded(!i->isExpanded());
    }
    void drawRow(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &x) const override {
        const bool selected = selectionModel()->isSelected(x), over = o.rect.contains(viewport()->mapFromGlobal(QCursor::pos())) && underMouse(), root = x.data(Qt::UserRole + 1).toBool();
        QRect r = o.rect;
        if (root) r.setTop(r.bottom() - 21);
        look::item(p, r.adjusted(2, 0, -2, 0), selected, over, hasFocus() || true);
        int depth = 0;
        for (auto i = x.parent(); i.isValid(); i = i.parent()) ++depth;
        const int left = 6 + depth * indentation();
        const auto *it = itemFromIndex(x);
        const qreal f = look::Fade::value(this, 0, underMouse(), viewport(), 300);
        if (f > 0 && (it->childCount() || it->childIndicatorPolicy() == QTreeWidgetItem::ShowIndicator)) {
            p->save();
            p->setOpacity(f);
            p->setRenderHint(QPainter::Antialiasing);
            const QPointF c(left + 5, r.center().y() + .5);
            triangle(p, c, isExpanded(x), over && std::abs(viewport()->mapFromGlobal(QCursor::pos()).x() - c.x()) < 8);
            p->restore();
        }
        p->drawPixmap(left + 14, r.center().y() - 7, look::pixmap(x.data(Qt::DecorationRole).value<QIcon>(), 16, this));
        p->setPen(root ? QColor(Ink) : look::tone(0));
        p->setFont(font());
        p->drawText(QRect(left + 35, r.top(), r.right() - left - 37, r.height()), Qt::AlignVCenter, p->fontMetrics().elidedText(x.data().toString(), Qt::ElideRight, r.right() - left - 38));
    }
    void drawBranches(QPainter *, const QRect &, const QModelIndex &) const override {}
    QSize sizeHintFor(const QModelIndex &x) const { return {100, x.data(Qt::UserRole + 1).toBool() ? 32 : 22}; }
    class Height : public QStyledItemDelegate {
    public:
        using QStyledItemDelegate::QStyledItemDelegate;
        QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &x) const override { return {80, x.data(Qt::UserRole + 1).toBool() ? 32 : 22}; }
    };
    void showEvent(QShowEvent *e) override {
        if (!dynamic_cast<Height *>(itemDelegate())) setItemDelegate(new Height(this));
        QTreeWidget::showEvent(e);
    }
    void mousePressEvent(QMouseEvent *e) override {
        auto *i = itemAt(e->position().toPoint());
        if (!i) return;
        int depth = 0;
        for (auto *p = i->parent(); p; p = p->parent()) ++depth;
        if (e->button() == Qt::RightButton) {
            if (const QUrl u = i->data(0, Qt::UserRole).toUrl(); !u.isEmpty()) context(u, e->globalPosition().toPoint());
            return;
        }
        if (std::abs(e->position().x() - (11 + depth * indentation())) < 9) return i->setExpanded(!i->isExpanded());
        QTreeWidget::mousePressEvent(e);
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override {
        if (auto *i = itemAt(e->position().toPoint())) i->setExpanded(!i->isExpanded());
    }
    void mouseMoveEvent(QMouseEvent *) override { viewport()->update(); }
    void enterEvent(QEnterEvent *) override { viewport()->update(); }
    void leaveEvent(QEvent *) override { viewport()->update(); }
    void dragEnterEvent(QDragEnterEvent *e) override { if (e->mimeData()->hasUrls()) before = currentIndex(), e->accept(); }
    void dragLeaveEvent(QDragLeaveEvent *) override { setCurrentIndex(before); }
    void dragMoveEvent(QDragMoveEvent *e) override {
        auto *i = itemAt(e->position().toPoint());
        const QUrl u = i ? i->data(0, Qt::UserRole).toUrl() : QUrl();
        if (!u.isLocalFile()) return e->ignore();
        setCurrentItem(i);
        e->setDropAction(files::guess(e->mimeData()->urls(), u, e->modifiers()));
        e->accept();
    }
    void dropEvent(QDropEvent *e) override {
        auto *i = itemAt(e->position().toPoint());
        setCurrentIndex(before);
        if (const QUrl u = i ? i->data(0, Qt::UserRole).toUrl() : QUrl(); u.isLocalFile() && e->mimeData()->hasFormat(QLatin1String(files::RightDrag))) return files::dropMenu(e->mimeData()->urls(), u, window(), viewport()->mapTo(window(), e->position().toPoint()));
        if (const QUrl u = i ? i->data(0, Qt::UserRole).toUrl() : QUrl(); u.isLocalFile()) files::transfer(e->mimeData()->urls(), u, files::guess(e->mimeData()->urls(), u, e->modifiers()), window());
    }

private:
    QTreeWidgetItem *computer = nullptr;
    QPersistentModelIndex before;
};

class Cell : public QStyledItemDelegate {
public:
    Explorer::Mode mode = Explorer::Details;
    using QStyledItemDelegate::QStyledItemDelegate;

    static int iconSize(Explorer::Mode m) {
        static constexpr int s[] = {256, 96, 48, 16, 16, 16, 48, 32};
        return s[m];
    }
    QSize cell(int width) const {
        switch (mode) {
        case Explorer::Huge: return {272, 306};
        case Explorer::Large: return {114, 146};
        case Explorer::Medium: return {76, 98};
        case Explorer::Small: return {220, 22};
        case Explorer::List: return {230, 22};
        case Explorer::Tile: return {256, 60};
        default: return {std::max(200, width), 52};
        }
    }
    QSize sizeHint(const QStyleOptionViewItem &o, const QModelIndex &x) const override {
        const auto *a = qobject_cast<const QAbstractItemView *>(o.widget);
        if (x.data(Shelf::Head).isValid()) return {mode == Explorer::Details ? 0 : a ? a->viewport()->width() - 8 : 400, 30};
        if (mode == Explorer::Details) {
            return {QFontMetrics(look::font()).horizontalAdvance(Sorted::field(x.data(KDirModel::FileItemRole).value<KFileItem>(), x.column(), kind(x))) + (x.column() ? 14 : 32), 22};
        }
        const auto *v = qobject_cast<const QListView *>(o.widget);
        return cell(v ? v->viewport()->width() - 4 : 400);
    }

    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &x) const override {
        const auto *v = qobject_cast<const QAbstractItemView *>(o.widget);
        if (const int t = x.data(Hits::Tail).toInt()) return tail(p, o.rect, x, t, v);
        if (const int g = x.data(Shelf::Head).toInt()) return top(p, o.rect, x, g - 1, v);
        const auto f = x.data(KDirModel::FileItemRole).value<KFileItem>();
        const auto find = v ? v->property("find").toStringList() : QStringList();
        const bool selected = o.state & QStyle::State_Selected, hot = o.state & QStyle::State_MouseOver, lively = v && v->window()->isActiveWindow();
        p->save();
        p->setFont(look::font());
        p->setPen(x.column() && mode == Explorer::Details ? Quiet : look::tone(0));
        if (mode == Explorer::Details) {
            QRect r = o.rect.adjusted(6, 0, -4, 0);
            if (x.column() == KDirModel::Name) {
                if (ticks) {
                    if (selected || hot) tick(p, box(o.rect), selected, v);
                    r.setLeft(r.left() + 18);
                }
                draw(p, x, f, QRect(r.left() - 2, r.center().y() - 7, 16, 16), 16, v);
                underline(p, hot);
                const QString n = p->fontMetrics().elidedText(name(x), Qt::ElideRight, r.width() - 18);
                mark(p, find, n, r.left() + 18, r.center().y() - 7);
                p->drawText(r.adjusted(18, 0, 0, 0), Qt::AlignVCenter, n);
            } else {
                const bool size = x.column() == KDirModel::Size;
                const QString t = Sorted::field(f, x.column(), kind(x));
                p->drawText(r, Qt::AlignVCenter | (size ? Qt::AlignRight : Qt::AlignLeft), p->fontMetrics().elidedText(t, Qt::ElideRight, r.width()));
            }
            p->restore();
            return;
        }
        const int s = iconSize(mode);
        const QRect r = o.rect.adjusted(1, 1, -1, -1);
        if (mode == Explorer::Content) p->fillRect(r.left() + 3, o.rect.bottom(), r.width() - 6, 1, look::tone(0xe5e5e5));
        look::item(p, r, selected, hot, lively);
        if (ticks && (selected || hot)) tick(p, box(o.rect), selected, v);
        underline(p, hot);
        if (mode <= Explorer::Medium) {
            draw(p, x, f, QRect(r.center().x() - s / 2 + 1, r.top() + 4, s, s), s, v);
            const QRect t(r.left() + 3, r.top() + s + 6, r.width() - 6, r.height() - s - 7);
            QTextLayout l(name(x), look::font());
            QTextOption opt(Qt::AlignHCenter);
            opt.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
            l.setTextOption(opt);
            l.beginLayout();
            const int most = std::max(1, t.height() / 15);
            const QString text = l.text();
            for (int k = 0; k < most; ++k) {
                auto line = l.createLine();
                if (!line.isValid()) break;
                line.setLineWidth(t.width());
                const bool last = k == most - 1 && line.textStart() + line.textLength() < text.size();
                p->drawText(QRect(t.left(), t.top() + k * 15, t.width(), 15), Qt::AlignCenter, last ? p->fontMetrics().elidedText(text.mid(line.textStart()), Qt::ElideRight, t.width()) : text.mid(line.textStart(), line.textLength()).trimmed());
            }
            l.endLayout();
        } else if (mode == Explorer::Small || mode == Explorer::List) {
            draw(p, x, f, QRect(r.left() + 3, r.center().y() - 7, 16, 16), 16, v);
            p->drawText(r.adjusted(23, 0, -3, 0), Qt::AlignVCenter, p->fontMetrics().elidedText(name(x), Qt::ElideRight, r.width() - 26));
        } else {
            draw(p, x, f, QRect(r.left() + 5, r.center().y() - s / 2 + 1, s, s), s, v);
            const QRect t(r.left() + s + 13, r.top(), r.width() - s - 18, r.height());
            const bool wide = mode == Explorer::Content;
            const int half = wide ? t.width() * 6 / 10 : t.width();
            const QString where = x.data(Hits::Where).toString(), text = wide ? x.data(Hits::Line).toString() : QString();
            const bool three = (!wide && !f.isDir()) || !text.isEmpty();
            int y = r.center().y() - (three ? 22 : 14);
            auto line = [&](const QString &str, const QColor &c, int left = 0, int width = 0) {
                p->setPen(c);
                p->drawText(QRect(t.left() + left, y, width ? width : half, 15), Qt::AlignVCenter, p->fontMetrics().elidedText(str, Qt::ElideRight, width ? width : half));
            };
            mark(p, find, p->fontMetrics().elidedText(name(x), Qt::ElideRight, half), t.left(), y);
            line(name(x), look::tone(0));
            if (wide) line(tr("Date modified: %1").arg(brief(f.time(KFileItem::ModificationTime))), Quiet, half + 10, t.width() - half - 10);
            y += 15;
            line(where.isEmpty() ? files::type(f) : where, Quiet);
            if (wide && !f.isDir()) line(tr("Size: %1").arg(files::bytes(qint64(f.size()))), Quiet, half + 10, t.width() - half - 10);
            y += 15;
            if (!text.isEmpty()) mark(p, find, p->fontMetrics().elidedText(text, Qt::ElideRight, half), t.left(), y), line(text, look::tone(0x3c3c3c));
            else if (three) line(files::bytes(qint64(f.size())), Quiet);
        }
        p->restore();
    }

    static int kind(const QModelIndex &x) { return static_cast<const Shelf *>(x.model())->kind; }
    static void top(QPainter *p, const QRect &r, const QModelIndex &x, int g, const QAbstractItemView *v) {
        if (x.column()) return;
        const auto *m = static_cast<const Shelf *>(x.model());
        const QRect row(2, r.top() + 4, v->viewport()->width() - 4, r.height() - 6);
        const QPoint q = v->viewport()->mapFromGlobal(QCursor::pos());
        bool on = v->selectionModel()->hasSelection() && !m->folded(g);
        if (on) for (const auto &i : m->items(g)) for (int k = i.top(); on && k <= i.bottom(); ++k) on = v->selectionModel()->isSelected(m->index(k, 0));
        heading(p, row, QStringLiteral("%1 (%2)").arg(m->groups[g].title, QLocale().toString(m->groups[g].rows.size())), !m->folded(g), v->viewport()->underMouse() && row.contains(q), on, v->window()->isActiveWindow(), q);
    }
    static void mark(QPainter *p, const QStringList &find, const QString &s, int x, int y) {
        const auto fm = p->fontMetrics();
        for (const auto &w : find)
            for (qsizetype i = s.indexOf(w, 0, Qt::CaseInsensitive); i >= 0; i = s.indexOf(w, i + w.size(), Qt::CaseInsensitive)) p->fillRect(x + fm.horizontalAdvance(s, i), y, fm.horizontalAdvance(s, i + w.size()) - fm.horizontalAdvance(s, i), 15, look::tone(0xffee80));
    }
    static void tail(QPainter *p, const QRect &r, const QModelIndex &x, int part, const QWidget *w) {
        if (x.column()) return;
        const auto *m = static_cast<const Hits *>(static_cast<const Shelf *>(x.model())->source);
        const QRect row(0, r.top(), qobject_cast<const QAbstractScrollArea *>(w)->viewport()->width(), r.height());
        p->save();
        p->setClipping(false);
        QFont f = look::font();
        for (const auto &a : m->again(row, part, QFontMetrics(f))) {
            f.setUnderline(a.id && a.id == m->hot), p->setFont(f);
            p->setPen(look::tone(!a.id ? 0x6d6d6d : a.id == m->hot ? 0x3399ff : 0x0066cc));
            const int s = a.id ? r.height() > 30 ? 24 : 16 : 0;
            if (s) p->drawPixmap(a.r.left(), a.r.center().y() - s / 2 + 1, look::pixmap(look::icon(a.icon), s, w));
            p->drawText(a.r.adjusted(s ? s + 5 : 0, 0, 0, 0), Qt::AlignVCenter, a.text);
        }
        p->restore();
    }

    static bool ticks, link, always, stamp;
    QRect box(const QRect &r) const { return mode == Explorer::Details || mode == Explorer::Small || mode == Explorer::List || mode == Explorer::Content ? QRect(r.left() + 4, r.center().y() - 6, 13, 13) : QRect(r.left() + 4, r.top() + 4, 13, 13); }
    static void tick(QPainter *p, const QRect &r, bool on, const QWidget *w) {
        QStyleOptionButton b;
        b.rect = r, b.state = QStyle::State_Enabled | (on ? QStyle::State_On : QStyle::State_Off);
        w->style()->drawPrimitive(QStyle::PE_IndicatorCheckBox, &b, p);
    }
    static void underline(QPainter *p, bool hot) {
        if (!link || !(always || hot)) return;
        QFont f = p->font();
        f.setUnderline(true), p->setFont(f);
    }

    static QString name(const QModelIndex &x) { return files::title(x.data(KDirModel::FileItemRole).value<KFileItem>()); }
    static QString suffix(const KFileItem &f) { return f.isDir() ? QString() : files::suffix(f.name()); }

    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &, const QModelIndex &) const override {
        auto *e = new QLineEdit(parent);
        e->setFrame(false);
        e->setFont(look::font());
        if (mode <= Explorer::Medium) e->setAlignment(Qt::AlignCenter);
        look::css(e, QStringLiteral("QLineEdit{background:white;border:1px solid black;padding:0}"));
        return e;
    }
    void setEditorData(QWidget *w, const QModelIndex &x) const override {
        auto *e = static_cast<QLineEdit *>(w);
        const auto f = x.data(KDirModel::FileItemRole).value<KFileItem>();
        const QString s = suffix(f), n = f.name().chopped(s.size());
        e->setText(n);
        const int dot = f.isDir() || !s.isEmpty() ? -1 : n.size() - QFileInfo(n).completeSuffix().size() - 1;
        QTimer::singleShot(0, e, [=] { e->setSelection(0, dot > 0 ? dot : n.size()); });
    }
    void setModelData(QWidget *w, QAbstractItemModel *, const QModelIndex &x) const override {
        const auto f = x.data(KDirModel::FileItemRole).value<KFileItem>();
        if (const QString n = static_cast<QLineEdit *>(w)->text().trimmed(); !n.isEmpty()) files::rename(f.url(), n + suffix(f), w->window(), [e = QPointer(qobject_cast<Explorer *>(w->window()))](const auto &l) { if (e) e->choose(l); });
    }
    void updateEditorGeometry(QWidget *w, const QStyleOptionViewItem &o, const QModelIndex &) const override {
        const int s = iconSize(mode);
        if (mode <= Explorer::Medium) w->setGeometry(o.rect.left() + 1, o.rect.top() + s + 6, o.rect.width() - 2, 19);
        else if (mode <= Explorer::Details) w->setGeometry(o.rect.left() + 21, o.rect.top() + 1, o.rect.width() - 24, 20);
        else w->setGeometry(o.rect.left() + s + 12, o.rect.center().y() - 16, o.rect.width() - s - 16, 19);
    }

private:
    static void draw(QPainter *p, const QModelIndex &x, const KFileItem &f, const QRect &at, int s, const QWidget *w) {
        QIcon icon = x.siblingAtColumn(0).data(Qt::DecorationRole).value<QIcon>();
        if (icon.isNull() || f.isDir()) icon = f.isDir() ? files::iconFor(f.url()) : look::icon(f.iconName(), QStringLiteral("text-x-generic"));
        QPixmap m = f.isDir() ? Folds::self()->get(f, s, w) : QPixmap();
        if (m.isNull()) m = look::pixmap(icon, s, w);
        const QSizeF z = m.deviceIndependentSize();
        if (f.isHidden() || files::guarded(f)) p->setOpacity(.5);
        const QRectF to(at.center().x() - z.width() / 2 + .5, at.bottom() + 1 - z.height() - (at.height() - z.height()) / (s > 32 ? 2 : 2), z.width(), z.height());
        if (icon.name().isEmpty() && s >= 48 && !f.isDir()) {
            const qreal b = s >= 96 ? 3 : 1;
            const QRectF in = to.adjusted(b + 1, b + 1, -b - 2, -b - 2), out = in.adjusted(-b, -b, b, b);
            for (int k = 3; k; --k) p->fillRect(out.adjusted(-.5, 0, k * .7, k), QColor(0, 0, 0, 16));
            p->fillRect(out, Qt::white);
            p->setPen(QColor(0, 0, 0, 70)), p->setBrush(Qt::NoBrush), p->drawRect(out.adjusted(-.5, -.5, .5, .5)), p->setPen(look::tone(0));
            p->setRenderHint(QPainter::SmoothPixmapTransform);
            p->drawPixmap(in, m, QRectF(m.rect()));
            if (stamp) {
                static QHash<QString, QIcon> apps;
                auto it = apps.constFind(f.mimetype());
                if (it == apps.constEnd()) { const auto a = KApplicationTrader::preferredService(f.mimetype()); it = apps.insert(f.mimetype(), a ? look::icon(a->icon()) : QIcon()); }
                const int z = s >= 256 ? 48 : s >= 96 ? 24 : 16;
                if (!it->isNull()) p->drawPixmap(QPointF(out.right() - z + 3, out.bottom() - z + 3), look::pixmap(*it, z, w));
            }
        } else p->drawPixmap(to.topLeft(), m);
        if (files::shortcut(f) || f.isLink()) p->drawPixmap(at.left(), at.bottom() - std::min(s / 2, 16) + 1, look::pixmap(look::icon(QStringLiteral("emblem-symbolic-link")), std::min(s / 2, 16), w));
        p->setOpacity(1);
    }
};

bool Cell::ticks, Cell::link, Cell::always, Cell::stamp;

static void refresh() {
    Cell::ticks = files::option("Checks"), Cell::link = files::option("SingleClick"), Cell::always = !files::option("UnderlineHover"), Cell::stamp = files::option("TypeIcon", true);
}

class Rows : public QTreeView {
public:
    using QTreeView::QTreeView;

protected:
    void drawRow(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &x) const override {
        if (x.data(Hits::Tail).toInt() || x.data(Shelf::Head).toInt()) return itemDelegate()->paint(p, o, x.siblingAtColumn(0));
        const int c = header()->sortIndicatorSection();
        if (c >= 0) p->fillRect(header()->sectionViewportPosition(c), o.rect.top(), header()->sectionSize(c), o.rect.height(), look::tone(0xf7f8fa));
        const bool over = underMouse() && o.rect.contains(viewport()->mapFromGlobal(QCursor::pos()));
        look::item(p, QRect(1, o.rect.top(), std::min(viewport()->width(), header()->length()) - 2, o.rect.height()), selectionModel()->isSelected(x.siblingAtColumn(0)), over, isActiveWindow());
        QTreeView::drawRow(p, o, x);
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        QTreeView::mouseMoveEvent(e);
        viewport()->update();
    }
    void leaveEvent(QEvent *e) override { QTreeView::leaveEvent(e), viewport()->update(); }
};

class Sieve : public QWidget {
public:
    Sieve(Shelf *s, int c, QWidget *parent) : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint), shelf(s), column(c), on(s->only.value(c)) {
        setAttribute(Qt::WA_DeleteOnClose);
        setProperty("shadow", true);
        setMouseTracking(true);
        const QFontMetrics fm(look::font());
        icons = c == KDirModel::Type, dated = Shelf::dated(c, s->kind);
        int w = 120;
        for (const auto &[k, f] : s->keys(c)) rows << Row{k.second, icons ? f.isDir() ? files::iconFor(f.url()) : look::icon(f.iconName(), QStringLiteral("text-x-generic")) : QIcon()}, w = std::max(w, fm.horizontalAdvance(k.second) + (icons ? 60 : 40));
        from = dated ? Calendar::Size.height() + 34 : 4;
        if (dated) w = std::max({w, Calendar::Size.width() + 20, fm.horizontalAdvance(Explorer::tr("Select a date or date range:")) + 40}), calendar.at = {(w - Calendar::Size.width()) / 2, 27};
        if (on.from.isValid()) calendar.month = {on.from.year(), on.from.month(), 1};
        shown = std::min<int>(16, rows.size());
        setFixedSize(w + (rows.size() > shown ? 17 : 0), from + shown * 20 + 4);
        bar = new QScrollBar(Qt::Vertical, this);
        bar->setGeometry(width() - 18, from, 17, shown * 20), bar->setRange(0, int(rows.size()) - shown), bar->setPageStep(shown), bar->setVisible(rows.size() > shown);
        connect(bar, &QScrollBar::valueChanged, this, qOverload<>(&QWidget::update));
    }

protected:
    struct Row { QString title; QIcon icon; };
    int row(QPoint q) const { return q.y() < from || q.y() >= from + shown * 20 ? -1 : (q.y() - from) / 20 + bar->value(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), look::tone(0xffffff));
        p.setPen(look::tone(0x979797)), p.drawRect(rect().adjusted(0, 0, -1, -1));
        p.setFont(look::font());
        auto line = [&](int y, bool ticked, bool hot, const QString &t, const QIcon &icon) {
            QStyleOptionButton b;
            b.rect = {9, y + 3, 13, 13}, b.state = QStyle::State_Enabled | (ticked ? QStyle::State_On : QStyle::State_Off) | (hot ? QStyle::State_MouseOver : QStyle::State_None);
            style()->drawPrimitive(QStyle::PE_IndicatorCheckBox, &b, &p);
            if (!icon.isNull()) p.drawPixmap(28, y + 2, look::pixmap(icon, 16, this));
            p.setPen(look::tone(0));
            p.drawText(QRect(icon.isNull() ? 28 : 49, y, width(), 20), Qt::AlignVCenter, t);
        };
        const QPoint q = mapFromGlobal(QCursor::pos());
        if (dated) line(4, on.from.isValid(), QRect(0, 4, width(), 20).contains(q), Explorer::tr("Select a date or date range:"), {}), calendar.paint(&p, q);
        for (int i = 0; i < shown; ++i) if (const auto &r = rows[i + bar->value()]; true) line(from + i * 20, on.titles.contains(r.title), row(q) == i + bar->value(), r.title, r.icon);
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (!rect().contains(e->position().toPoint())) return void(close());
        if (dated) calendar.press(e->position().toPoint()), update();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (e->buttons()) calendar.drag(e->position().toPoint());
        update();
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        const QPoint q = e->position().toPoint();
        if (dated && calendar.picked(&on.from, &on.to)) return apply();
        if (dated && on.from.isValid() && QRect(0, 4, width(), 20).contains(q)) return on.from = on.to = {}, apply();
        const int i = rect().contains(q) ? row(q) : -1;
        if (i < 0 || i >= rows.size()) return;
        if (!on.titles.remove(rows[i].title)) on.titles.insert(rows[i].title);
        apply();
    }
    void wheelEvent(QWheelEvent *e) override { QCoreApplication::sendEvent(bar, e); }
    void apply() { shelf->filter(column, on), parentWidget()->update(), update(); }

private:
    Shelf *shelf;
    int column, from, shown;
    Shelf::Sieve on;
    QList<Row> rows;
    QScrollBar *bar;
    Calendar calendar;
    bool icons, dated;
};

class Heads : public QHeaderView {
public:
    Heads(Shelf *s, QWidget *parent) : QHeaderView(Qt::Horizontal, parent), shelf(s) { setSectionsClickable(true), setSectionsMovable(true); }

protected:
    QRect button(int c) const { return {sectionViewportPosition(c) + sectionSize(c) - 18, 0, 17, height() - 1}; }
    void paintSection(QPainter *p, const QRect &r, int c) const override {
        p->save();
        QHeaderView::paintSection(p, r, c);
        p->restore();
        const QPoint q = viewport()->mapFromGlobal(QCursor::pos());
        const bool over = c == open || (viewport()->underMouse() && r.contains(q)), on = shelf->only.contains(c);
        if ((!over && !on) || r.width() < 40) return;
        const QRect b = button(c);
        if (over) {
            const bool hot = c == open || b.contains(q);
            p->fillRect(b.adjusted(1, 0, 0, 0), c == open ? look::halves(b, 0xffbce4f9, 0xffbce4f9, 0xff8dd6f7, 0xff8ad1f5) : hot ? look::halves(b, 0xffd4f2ff, 0xffd4f2ff, 0xff9fe2ff, 0xff9adfff) : look::halves(b, 0xffe3f7ff, 0xffe3f7ff, 0xffbdedff, 0xffb7e7fb));
            p->fillRect(b.left(), 0, 1, b.height(), look::tone(c == open ? 0x7a9eb1 : 0x69bbe3));
        }
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        if (on) p->setPen(QPen(look::tone(0x1f4d9c), 1.7)), p->setBrush(Qt::NoBrush), p->drawPolyline(QPolygonF{{b.center().x() - 3.5, b.center().y() + .5}, {b.center().x() - .5, b.center().y() + 3.5}, {b.center().x() + 4.5, b.center().y() - 3.5}});
        else look::arrow(p, {b.center().x() + 1.0, b.center().y() + 1.0}, 7, Qt::DownArrow, look::tone(0));
        p->restore();
    }
    void mousePressEvent(QMouseEvent *e) override {
        const QPoint q = e->position().toPoint();
        const int c = logicalIndexAt(q);
        if (c < 0 || e->button() != Qt::LeftButton || sectionSize(c) < 40 || !button(c).adjusted(0, 0, -3, 0).contains(q)) return QHeaderView::mousePressEvent(e);
        auto *s = new Sieve(shelf, c, viewport());
        open = c, viewport()->update();
        connect(s, &QObject::destroyed, viewport(), [this] { open = -1, viewport()->update(); });
        s->move(viewport()->mapToGlobal(QPoint(std::max(sectionViewportPosition(c), button(c).right() + 1 - s->width()), height())));
        s->show();
    }
    void mouseMoveEvent(QMouseEvent *e) override { QHeaderView::mouseMoveEvent(e), viewport()->update(); }
    void leaveEvent(QEvent *e) override { QHeaderView::leaveEvent(e), viewport()->update(); }

private:
    Shelf *shelf;
    int open = -1;
};

QVariant Sorted::headerData(int s, Qt::Orientation o, int role) const {
    return role == Qt::DisplayRole ? heading(s, kind) : KDirSortFilterProxyModel::headerData(s, o, role);
}

QString Sorted::heading(int column, int kind) {
    const bool bin = kind == Bin;
    switch (column) {
    case KDirModel::Size: return Explorer::tr("Size");
    case KDirModel::ModifiedTime: return Explorer::tr("Date modified");
    case KDirModel::Type: return bin ? Explorer::tr("Item type") : Explorer::tr("Type");
    case KDirModel::Permissions: return bin ? Explorer::tr("Original Location") : kind == Found ? Explorer::tr("Folder path") : Explorer::tr("Date accessed");
    case KDirModel::Owner: return bin ? Explorer::tr("Date Deleted") : Explorer::tr("Owner");
    case KDirModel::Group: return Explorer::tr("Date created");
    case KDirModel::Name: return Explorer::tr("Name");
    default: return tags::heading(column);
    }
}

QString Sorted::field(const KFileItem &f, int column, int kind) {
    const bool bin = kind == Bin;
    switch (column) {
    case KDirModel::Size: return f.isDir() ? QString() : files::kilobytes(qint64(f.size()));
    case KDirModel::ModifiedTime: return brief(f.time(KFileItem::ModificationTime));
    case KDirModel::Type: return files::type(f);
    case KDirModel::Permissions: return bin ? files::origin(f) : kind == Found ? files::shown(f.url().adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash)) : brief(f.time(KFileItem::AccessTime));
    case KDirModel::Owner: return bin ? brief(files::buried(f)) : f.user();
    case KDirModel::Group: return brief(f.time(KFileItem::CreationTime));
    case KDirModel::Name: return files::title(f);
    default: return tags::text(tags::of(f), column);
    }
}

QVariant Sorted::data(const QModelIndex &i, int role) const {
    if (role == Qt::DisplayRole && i.column() == KDirModel::Name) return files::title(KDirSortFilterProxyModel::data(i, KDirModel::FileItemRole).value<KFileItem>());
    return KDirSortFilterProxyModel::data(i, role);
}

bool Sorted::filterAcceptsRow(int row, const QModelIndex &parent) const {
    static bool hide = true;
    if (!row) hide = files::option("Protected", true);
    if (hide && files::guarded(sourceModel()->index(row, 0, parent).data(KDirModel::FileItemRole).value<KFileItem>())) return false;
    return KDirSortFilterProxyModel::filterAcceptsRow(row, parent);
}

int Sorted::compare(const KFileItem &x, const KFileItem &y, int c, int kind) {
    static const QCollator by = [] { QCollator c; c.setNumericMode(true), c.setCaseSensitivity(Qt::CaseInsensitive); return c; }();
    const auto called = [](const KFileItem &f) { return f.isDir() || files::shortcut(f) ? files::title(f) : f.text(); };
    const auto order = [](const auto &a, const auto &b) { return a < b ? -1 : b < a ? 1 : 0; };
    using F = KFileItem;
    int d = 0;
    if (c >= tags::Track) d = tags::compare(x, y, c);
    else if (c == KDirModel::Size) d = x.isDir() ? 0 : order(x.size(), y.size());
    else if (c == KDirModel::ModifiedTime) d = order(x.time(F::ModificationTime), y.time(F::ModificationTime));
    else if (c == KDirModel::Group) d = order(x.time(F::CreationTime), y.time(F::CreationTime));
    else if (c == KDirModel::Permissions && kind == Plain) d = order(x.time(F::AccessTime), y.time(F::AccessTime));
    else if (c == KDirModel::Owner && kind == Bin) d = order(files::buried(x), files::buried(y));
    else if (c != KDirModel::Name) d = field(x, c, kind).localeAwareCompare(field(y, c, kind));
    return d ? d : by.compare(called(x), called(y));
}

void Sorted::sort(int c, Qt::SortOrder o) {
    const bool same = by == c || c < 0;
    if (c >= 0) by = c;
    KDirSortFilterProxyModel::sort(c >= KDirModel::ColumnCount ? 0 : c, o);
    if (!same) invalidate();
}

bool Sorted::subSortLessThan(const QModelIndex &a, const QModelIndex &b) const {
    const auto x = a.data(KDirModel::FileItemRole).value<KFileItem>(), y = b.data(KDirModel::FileItemRole).value<KFileItem>();
    if (x.isDir() != y.isDir()) return x.isDir() == (sortOrder() == Qt::AscendingOrder);
    return compare(x, y, by, kind) < 0;
}

Hits::Hits(QObject *parent) : QAbstractTableModel(parent) {
    auto *n = new org::kde::KDirNotify(QString(), QString(), QDBusConnection::sessionBus(), this);
    connect(n, &org::kde::KDirNotify::FilesRemoved, this, [this](const QStringList &l) {
        const QSet<QString> gone(l.begin(), l.end());
        for (int i = int(rows.size()) - 1; i >= 0; --i)
            if (gone.contains(rows[i].item.url().toString()) || gone.contains(rows[i].item.localPath())) beginRemoveRows({}, i, i), rows.removeAt(i), endRemoveRows();
    });
    connect(n, &org::kde::KDirNotify::FileRenamed, this, [this](const QString &from, const QString &to) {
        for (int i = 0; i < rows.size(); ++i)
            if (rows[i].item.url() == QUrl(from)) rows[i].item = KFileItem(QUrl(to)), Q_EMIT dataChanged(index(i, 0), index(i, columnCount() - 1));
    });
}

int Hits::columnCount(const QModelIndex &) const { return KDirModel::ColumnCount; }

void Hits::clear() { beginResetModel(), rows.clear(), icons.clear(), asked.clear(), gap = links = hot = 0, endResetModel(); }

void Hits::add(const QList<seek::Hit> &l) {
    static QHash<QString, QString> places;
    if (places.size() > 5000) places.clear();
    beginInsertRows({}, int(rows.size()), int(rows.size() + l.size()) - 1);
    for (const auto &h : l) {
        const QUrl u = QUrl::fromLocalFile(h.path);
        const QString dir = h.path.left(std::max<qsizetype>(1, h.path.lastIndexOf(u'/')));
        auto it = places.constFind(dir);
        if (it == places.constEnd()) it = places.insert(dir, files::shown(QUrl::fromLocalFile(dir)));
        rows << Row{h.folder || h.path.lastIndexOf(u'.') <= dir.size() ? KFileItem(u) : KFileItem(u, KFileItem::SkipMimeTypeFromContent), *it, h.line};
    }
    endInsertRows();
}

void Hits::end(int g, int n) {
    if (gap + links) beginRemoveRows({}, int(rows.size()), rowCount() - 1), gap = links = 0, endRemoveRows();
    if (g + n) beginInsertRows({}, int(rows.size()), int(rows.size()) + g + n - 1), gap = g, links = n, endInsertRows();
}

Qt::ItemFlags Hits::flags(const QModelIndex &i) const { return i.isValid() && i.row() < rows.size() ? Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled : Qt::NoItemFlags; }

QVariant Hits::data(const QModelIndex &i, int role) const {
    if (!i.isValid()) return {};
    if (i.row() >= rows.size()) return role == Tail ? QVariant(i.row() - int(rows.size()) < gap ? -1 : i.row() - int(rows.size()) - gap + 1) : QVariant();
    const Row &r = rows[i.row()];
    switch (role) {
    case KDirModel::FileItemRole: return QVariant::fromValue(r.item);
    case Qt::DisplayRole: return Sorted::field(r.item, i.column(), Sorted::Found);
    case Qt::DecorationRole: {
        if (i.column()) return {};
        auto &k = icons[r.item.url()];
        if (k.isNull()) k = r.item.isDir() ? files::iconFor(r.item.url()) : look::icon(r.item.iconName(), QStringLiteral("text-x-generic"));
        return k;
    }
    case Where: return r.where;
    case Line: return r.line;
    default: return {};
    }
}

QVariant Hits::headerData(int s, Qt::Orientation o, int role) const { return o == Qt::Horizontal && role == Qt::DisplayRole ? QVariant(Sorted::heading(s, Sorted::Found)) : QVariant(); }

QMimeData *Hits::mimeData(const QModelIndexList &l) const {
    QList<QUrl> u;
    for (const auto &i : l) if (!i.column() && i.row() < rows.size()) u << rows[i.row()].item.url();
    auto *m = new QMimeData;
    m->setUrls(u);
    return m;
}

void Hits::sort(int c, Qt::SortOrder o) {
    if (c < 0 || rows.size() < 2) return;
    Q_EMIT layoutAboutToBeChanged({}, VerticalSortHint);
    QList<int> to(rows.size());
    std::iota(to.begin(), to.end(), 0);
    std::ranges::stable_sort(to, [&](int a, int b) {
        const auto &x = rows[a].item, &y = rows[b].item;
        if (x.isDir() != y.isDir()) return x.isDir();
        const int d = Sorted::compare(x, y, c, Sorted::Found);
        return o == Qt::AscendingOrder ? d < 0 : d > 0;
    });
    QList<Row> next;
    QList<int> now(rows.size());
    for (int i = 0; i < to.size(); ++i) next << rows[to[i]], now[to[i]] = i;
    rows = std::move(next);
    for (const auto &i : persistentIndexList()) if (i.row() < rows.size()) changePersistentIndex(i, index(now[i.row()], i.column()));
    Q_EMIT layoutChanged({}, VerticalSortHint);
}

KFileItemList Hits::blank(int s) {
    if (s > size) size = s, asked.clear();
    KFileItemList l;
    for (const auto &r : std::as_const(rows)) {
        if (l.size() == 300) break;
        if (r.item.isDir() || asked.contains(r.item.url())) continue;
        const QString m = r.item.mimetype();
        if (m.startsWith(u"image/") || m.startsWith(u"video/") || m == u"application/pdf") l << r.item, asked << r.item.url();
    }
    return l;
}

void Hits::picture(const QUrl &u, const QPixmap &p) {
    icons[u] = QIcon(p);
    Q_EMIT dataChanged(index(0, 0), index(std::max(0, int(rows.size()) - 1), 0), {Qt::DecorationRole});
}

QList<Hits::Again> Hits::again(const QRect &row, int part, const QFontMetrics &fm) const {
    QList<Again> l;
    const bool tall = row.height() > 30;
    if (part < 1) return l;
    if (part == 1) l << Again{{12, row.top() + (tall ? 3 : 4), 200, 16}, Explorer::tr("Search again in:"), {}, 0};
    if (part == 1 && !tall) return l;
    int x = 12;
    auto add = [&](int id, const QString &t, const char *icon) {
        const int w = fm.horizontalAdvance(t) + (tall ? 29 : 21);
        l << Again{{x, tall ? row.top() + 22 : row.top(), w, tall ? 26 : 20}, t, QLatin1String(icon), id}, x += w + 18;
    };
    if (in.scheme() != u"libraries") add(1, Explorer::tr("Libraries"), "library");
    if (in.scheme() != u"computer") add(2, Explorer::tr("Computer"), "computer");
    add(3, Explorer::tr("Custom..."), "folder-open");
    add(4, Explorer::tr("Internet"), "applications-internet");
    if (!deep) add(5, Explorer::tr("File Contents"), "text-x-generic");
    return l;
}

class Foot : public QWidget {
public:
    using QWidget::QWidget;
    QPixmap picture;
    QString title, kind;
    QList<QPair<QString, QString>> facts;

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), look::vertical(rect(), {{0, 0xfff1f5fb}, {1, 0xffe3ecf7}}));
        p.fillRect(0, 0, width(), 1, look::tone(0xccd9ea));
        p.fillRect(0, 1, width(), 1, look::tone(0xffffff));
        const QSizeF s = picture.deviceIndependentSize();
        p.drawPixmap(QPointF(12 + (48 - s.width()) / 2, (height() - s.height()) / 2), picture);
        p.setFont(look::font());
        const int rows = std::max(1, (height() - 14) / 18);
        int x = 74, y = 10, i = 0;
        const int first = std::clamp(std::max(p.fontMetrics().horizontalAdvance(title), p.fontMetrics().horizontalAdvance(kind)) + 2, 120, 260);
        p.setPen(look::tone(0));
        p.drawText(QRect(x, y, first, 18), Qt::AlignVCenter, p.fontMetrics().elidedText(title, Qt::ElideRight, first));
        p.setPen(look::tone(0x5a6779));
        p.drawText(QRect(x, y + 18, first, 18), Qt::AlignVCenter, p.fontMetrics().elidedText(kind, Qt::ElideRight, first));
        x += first + 20;
        while (i < facts.size() && x < width()) {
            int a = 0, b = 0;
            for (int k = 0; k < rows && i + k < facts.size(); ++k) a = std::max(a, p.fontMetrics().horizontalAdvance(facts[i + k].first)), b = std::max(b, p.fontMetrics().horizontalAdvance(facts[i + k].second));
            for (int k = 0; k < rows && i < facts.size(); ++k, ++i) {
                p.setPen(look::tone(0x5a6779));
                p.drawText(QRect(x, y + k * 18, a, 18), Qt::AlignVCenter | Qt::AlignRight, facts[i].first);
                p.setPen(look::tone(0));
                p.drawText(QRect(x + a + 5, y + k * 18, b + 4, 18), Qt::AlignVCenter, facts[i].second);
            }
            x += a + b + 30;
        }
    }
};

Explorer::Explorer(const QUrl &start) {
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_TranslucentBackground);
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    connect(tags::news(), &tags::News::read, this, [this] {
        if (!isVisible() || !files()) return;
        if (tree->header()->sortIndicatorSection() >= tags::Track) flat() ? results->sort(tree->header()->sortIndicatorSection(), tree->header()->sortIndicatorOrder()) : sorted->invalidate();
        shelf->again(), view()->viewport()->update(), footer.start();
    });
    strip = new Strip(this);
    bar = new CommandBar(this);
    menu = new QMenuBar(this);
    menu->setNativeMenuBar(false);
    menus();
    refresh();
    split = new QSplitter(this);
    split->setHandleWidth(5);
    split->setChildrenCollapsible(false);
    nav = new Nav(split);
    nav->go = [this](const QUrl &u) { go(u); };
    nav->context = [this](const QUrl &u, QPoint at) {
        auto *m = new QMenu(this);
        files::itemMenu(m, {KFileItem(u)}, this, [=, this] { go(u); }, [] {});
        showMenu(m, this, mapFromGlobal(at));
    };
    stack = new QStackedWidget(split);
    side = new QWidget(split);
    foot = new Foot(this);
    foot->setFixedHeight(56);
    split->addWidget(nav), split->addWidget(stack), split->addWidget(side);
    split->setStretchFactor(1, 1);
    split->setSizes({194, 700, 260});
    v->addWidget(strip), v->addWidget(menu), v->addWidget(bar), v->addWidget(split, 1), v->addWidget(foot);

    auto *sl = new QVBoxLayout(side);
    side->setAutoFillBackground(true);
    side->setBackgroundRole(QPalette::Base);
    sidePicture = new QLabel;
    sidePicture->setAlignment(Qt::AlignCenter);
    sidePicture->setWordWrap(true);
    sidePicture->setMinimumWidth(160);
    sideText = new QPlainTextEdit;
    sideText->setReadOnly(true);
    sideText->setFrameShape(QFrame::NoFrame);
    sl->addWidget(sidePicture, 1), sl->addWidget(sideText, 1);
    side->setVisible(settings("Explorer").readEntry("PreviewPane", false));

    listPage = new QWidget;
    auto *lp = new QVBoxLayout(listPage);
    lp->setContentsMargins(0, 0, 0, 0);
    lp->setSpacing(0);
    listPage->setAutoFillBackground(true);
    listPage->setBackgroundRole(QPalette::Base);
    library = new QWidget;
    auto *lh = new QHBoxLayout(library);
    lh->setContentsMargins(16, 8, 8, 8);
    lh->setSpacing(2);
    auto *ll = new QVBoxLayout;
    ll->setSpacing(1);
    auto *by = new QLabel(tr("Arrange by:"));
    look::css(by, QStringLiteral("color:#1e395b"));
    arrangeButton = new BarButton(library);
    arrangeButton->opens([this](QMenu *m) { arrangeMenu(m); });
    lh->addLayout(ll), lh->addStretch(1), lh->addWidget(by, 0, Qt::AlignBottom), lh->addWidget(arrangeButton, 0, Qt::AlignBottom);
    by->setFixedHeight(25), by->setAlignment(Qt::AlignVCenter);
    libraryName = new QLabel;
    libraryName->setFont(look::font(12));
    look::css(libraryName, QStringLiteral("color:#003399"));
    libraryNote = new QLabel;
    ll->addWidget(libraryName), ll->addWidget(libraryNote);
    lp->addWidget(library);

    model = new KDirModel(this);
    lister = model->dirLister();
    lister->setAutoErrorHandlingEnabled(false);
    sorted = new Sorted(this);
    sorted->setSourceModel(model);
    sorted->setSortFoldersFirst(true);
    sorted->setDynamicSortFilter(true);
    results = new Hits(this);
    shelf = new Shelf(this);
    shelf->over(sorted);
    list = new QListView;
    tree = new Rows;
    tree->setHeader(new Heads(shelf, tree));
    for (QAbstractItemView *w : std::initializer_list<QAbstractItemView *>{list, tree}) {
        w->setFrameShape(QFrame::NoFrame);
        w->setItemDelegate(new Cell(w));
        w->setSelectionMode(QAbstractItemView::ExtendedSelection);
        w->setEditTriggers(QAbstractItemView::EditKeyPressed);
        w->setContextMenuPolicy(Qt::CustomContextMenu);
        w->setDragEnabled(true);
        w->setAcceptDrops(true);
        w->setDragDropMode(QAbstractItemView::DragDrop);
        w->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        w->setMouseTracking(true);
        w->viewport()->setAttribute(Qt::WA_Hover);
        w->installEventFilter(this);
        w->viewport()->installEventFilter(this);
        w->verticalScrollBar()->setSingleStep(24);
        connect(w, &QWidget::customContextMenuRequested, this, [=, this](QPoint p) { contextMenu(w->viewport()->mapToGlobal(p)); });
        connect(w, &QAbstractItemView::doubleClicked, this, [this](const QModelIndex &x) { if (!Cell::link) openItems({item(x)}); });
        connect(w, &QAbstractItemView::clicked, this, [this](const QModelIndex &x) { if (Cell::link && !QGuiApplication::keyboardModifiers()) openItems({item(x)}); });
        connect(w, &QAbstractItemView::entered, this, [this](const QModelIndex &x) { if (Cell::link) under = x, hover.start(); });
        connect(w, &QAbstractItemView::viewportEntered, &hover, &QTimer::stop);
        lp->addWidget(w, 1);
    }
    list->setUniformItemSizes(true);
    list->setResizeMode(QListView::Adjust);
    list->setMovement(QListView::Static);
    tree->setRootIsDecorated(false);
    tree->setItemsExpandable(false);
    tree->setUniformRowHeights(true);
    tree->setSortingEnabled(true);
    tree->setAllColumnsShowFocus(true);
    tree->header()->setStretchLastSection(false);
    tree->header()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    empty = new QLabel(tr("This folder is empty."), listPage);
    empty->setAlignment(Qt::AlignHCenter);
    look::css(empty, QStringLiteral("color:#6d6d6d"));
    empty->setAttribute(Qt::WA_TransparentForMouseEvents);
    empty->hide();
    stack->addWidget(listPage);
    tiles = new Tiles;
    stack->addWidget(tiles);
    connect(tiles, &Tiles::selectionChanged, this, [this] { commands(); footer.start(); });

    list->setModel(sorted);
    thumbs = new KFilePreviewGenerator(list);
    auto plugins = KIO::PreviewJob::defaultPlugins();
    plugins.removeAll(QStringLiteral("directorythumbnail")), thumbs->setEnabledPlugins(plugins);
    list->setModel(shelf), tree->setModel(shelf);
    connect(Folds::self(), &Folds::ready, list, [this] { list->viewport()->update(); });
    list->setSelectionModel(tree->selectionModel());
    connect(tree->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] {
        if (shelf->grouped()) view()->viewport()->update();
        if (!moving) commands(), footer.start();
    });
    connect(shelf, &QAbstractItemModel::modelAboutToBeReset, this, [this] { moving ? held.clear() : void(held = selected().urlList()), scrolled = moving ? 0 : view()->verticalScrollBar()->value(); });
    connect(shelf, &QAbstractItemModel::modelReset, this, [this] {
        footer.start();
        if (held.isEmpty() && !scrolled) return;
        QItemSelection s;
        for (const auto &u : std::as_const(held)) if (const auto x = find(u); x.isValid()) s.select(x, x.siblingAtColumn(shelf->columnCount() - 1));
        if (!s.isEmpty()) tree->selectionModel()->setCurrentIndex(s.first().topLeft(), QItemSelectionModel::NoUpdate), tree->selectionModel()->select(s, QItemSelectionModel::ClearAndSelect);
        view()->doItemsLayout(), view()->verticalScrollBar()->setValue(scrolled);
    });
    tree->header()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(tree->header(), &QWidget::customContextMenuRequested, this, [this](QPoint p) { columnMenu(tree->header()->mapToGlobal(p)); });
    connect(tree->header(), &QHeaderView::sortIndicatorChanged, this, [this](int c, Qt::SortOrder o) {
        if (headed < 0 || searching) return;
        auto g = settings("Explorer");
        g.writeEntry(spot("Sort:"), QList<int>{c, int(o)});
    });
    columns(0);

    connect(&rootWatch, &QFileSystemWatcher::directoryChanged, this, [this] { lister->updateDirectory(url); });
    hover.setSingleShot(true), hover.setInterval(450);
    connect(&hover, &QTimer::timeout, this, [this] {
        if (QGuiApplication::mouseButtons() || !under.isValid()) return;
        const auto k = QGuiApplication::keyboardModifiers();
        view()->selectionModel()->setCurrentIndex(under, (k & Qt::ControlModifier ? QItemSelectionModel::Toggle : k & Qt::ShiftModifier ? QItemSelectionModel::SelectCurrent : QItemSelectionModel::ClearAndSelect) | QItemSelectionModel::Rows);
    });
    footer.setSingleShot(true), footer.setInterval(30);
    connect(&footer, &QTimer::timeout, this, [this] { details(); preview(); });
    auto arrived = [this] {
        if (!flat()) empty->setVisible(sorted->rowCount() == 0);
        footer.start();
        if (!pending.isEmpty()) made(pending);
        if (!fresh.isEmpty()) choose(fresh);
    };
    spin.setInterval(40);
    connect(&spin, &QTimer::timeout, this, [this] {
        auto &p = strip->address->progress;
        p += (1 - p) * .025;
        strip->address->update();
    });
    connect(lister, &KCoreDirLister::started, this, [this] { QTimer::singleShot(350, this, [this] { if (!lister->isFinished() && !searching) busy(true); }); });
    connect(lister, &KCoreDirLister::completed, this, [=, this] { if (!flat()) busy(false); listed = true, arrived(); });
    connect(lister, &KCoreDirLister::canceled, this, [this] { if (!searching) busy(false); });
    connect(lister, &KCoreDirLister::itemsAdded, this, [=, this] {
        if (listed && !searching && flat()) results->clear(), gather();
        arrived();
    });
    connect(lister, &KCoreDirLister::itemsDeleted, this, arrived);
    connect(lister, &KCoreDirLister::redirection, this, [this](const QUrl &, const QUrl &to) { url = to; strip->address->set(to); });
    connect(lister, &KCoreDirLister::jobError, this, [this](KIO::Job *j) {
        empty->setText(j->error() == KIO::ERR_ACCESS_DENIED || j->error() == KIO::ERR_CANNOT_ENTER_DIRECTORY ? tr("You don't currently have permission to access this folder.") : j->errorString());
        empty->show();
    });

    typing.setSingleShot(true), typing.setInterval(160);
    connect(strip->search, &QLineEdit::textChanged, &typing, qOverload<>(&QTimer::start));
    connect(&typing, &QTimer::timeout, this, [this] { search(strip->search->text().trimmed()); });
    strip->search->types = [this] {
        QSet<QString> s;
        QElapsedTimer t;
        t.start();
        for (QDirIterator it(url.isLocalFile() ? url.toLocalFile() : QDir::homePath(), QDir::Files, QDirIterator::Subdirectories); it.hasNext() && t.elapsed() < 80;)
            if (const QString e = QFileInfo(it.next()).suffix().toLower(); !e.isEmpty() && e.size() < 9) s << u'.' + e;
        QStringList l(s.begin(), s.end());
        l.sort();
        return l;
    };

    auto key = [this](const char *s, auto fn) { connect(new QShortcut(QKeySequence(QLatin1String(s)), this), &QShortcut::activated, this, fn); };
    const auto pick = [this] { return selected().urlList(); };
    key("Alt+Left", [this] { strip->step(-1); });
    key("Backspace", [this] { strip->step(-1); });
    key("Alt+Right", [this] { strip->step(1); });
    key("Alt+Up", [this] { if (const auto c = files::crumbs(url); c.size() > 1) go(c[c.size() - 2]); });
    key("F5", [this] { reload(); });
    key("Alt+D", [this] { strip->address->type(); });
    key("F4", [this] { strip->address->type(); });
    for (const char *k : {"Ctrl+E", "Ctrl+F", "F3"}) key(k, [this] { strip->search->begin(); });
    key("Ctrl+N", [this] { explore(searching ? hunting : url); });
    key("Ctrl+W", [this] { close(); });
    key("F2", [this] { rename(); });
    key("F11", [this] { setWindowState(windowState() ^ Qt::WindowFullScreen); });
    key("Ctrl+A", [this] { if (files()) view()->selectAll(); });
    key("Ctrl+C", [=, this] { files::clip(pick(), false); });
    key("Ctrl+X", [=, this] { files::clip(pick(), true); });
    key("Ctrl+V", [this] { if (files::takes(url)) files::paste(url, this, false, [this](const auto &l) { choose(l); }); });
    key("Ctrl+Z", [this] { files::undo(this); });
    key("Delete", [=, this] { files::trash(pick(), this); });
    key("Ctrl+D", [=, this] { files::trash(pick(), this); });
    key("Shift+Delete", [=, this] { files::erase(pick(), this); });
    key("Alt+Return", [=, this] {
        if (url.scheme() == u"computer") {
            if (const auto *t = tiles->current()) for (const auto &d : files::drives()) if (d.udi == t->data.toString() && d.title() == t->title) return d.mounted ? files::properties({QUrl::fromLocalFile(d.path)}, this) : void();
            return ::control(QStringLiteral("system"));
        }
        files::properties(selected().isEmpty() ? QList<QUrl>{url} : pick(), this);
    });
    key("Ctrl+Shift+N", [this] {
        QMenu m;
        files::newMenu(&m, url, this, [this](const QUrl &u) { made(u); });
        if (url.isLocalFile()) m.actions().first()->trigger();
    });
    for (int i = 0; i < 8; ++i) key(qPrintable(QStringLiteral("Ctrl+Shift+%1").arg(i + 1)), [=, this] { setMode(Mode(i)); });
    key("Alt+P", [this] { settings("Explorer").writeEntry("PreviewPane", !side->isVisible()), side->setVisible(!side->isVisible()), commands(), preview(); });
    key("Ctrl+Shift+E", [this] { auto g = settings("Explorer"); g.writeEntry("NavFollow", true), nav->mark(url), g.writeEntry("NavFollow", false); });
    if (start.isValid()) go(start);
}

void Explorer::options() {
    refresh();
    menu->setVisible(!choice && files::option("Menus"));
    nav->fill();
    reload();
    view()->viewport()->update();
}

void Explorer::everywhere(bool on) {
    auto g = settings("Explorer");
    for (const auto &k : g.keyList()) if (k.startsWith(QLatin1String("View:")) || k.startsWith(QLatin1String("Sort:")) || k.startsWith(QLatin1String("Group:"))) g.deleteEntry(k);
    if (on) g.writeEntry("DefaultView", int(mode)), g.writeEntry("DefaultSort", QList<int>{tree->header()->sortIndicatorSection(), int(tree->header()->sortIndicatorOrder())}), keepColumns();
    else {
        g.deleteEntry("DefaultView"), g.deleteEntry("DefaultSort"), headed = -1;
        for (int i = 0; i < 7; ++i) g.deleteEntry(QStringLiteral("Columns%1").arg(i));
    }
    g.sync();
}

void Explorer::menus() {
    auto fill = [this](const QString &t, std::function<void(QMenu *)> f) {
        auto *m = menu->addMenu(t);
        connect(m, &QMenu::aboutToShow, this, [=] { m->clear(), f(m); });
        connect(m, &QMenu::aboutToHide, this, &Explorer::fold);
    };
    const auto pick = [this] { return selected().urlList(); };
    fill(tr("&File"), [=, this](QMenu *m) {
        const auto l = selected();
        if (!l.isEmpty()) files::itemMenu(m, l, this, [=, this] { openItems(l); }, [this] { rename(); });
        else {
            auto *n = m->addMenu(tr("Ne&w"));
            files::newMenu(n, url, this, [this](const QUrl &u) { made(u); });
            n->setEnabled(url.isLocalFile());
            m->addSeparator();
            for (const auto &t : {tr("Create &shortcut"), tr("&Delete"), tr("Rena&me")}) m->addAction(t)->setEnabled(false);
            m->addAction(tr("P&roperties"), this, [this] { files::properties({url}, this); });
        }
        m->addSeparator();
        m->addAction(tr("&Close"), this, &QWidget::close);
    });
    fill(tr("&Edit"), [=, this](QMenu *m) {
        const bool any = !selected().isEmpty(), here = url.isLocalFile();
        auto add = [&](const QString &t, const char *k, bool on, auto fn) { auto *a = m->addAction(t, this, fn); a->setShortcut(QKeySequence(QLatin1String(k))), a->setShortcutContext(Qt::WidgetShortcut), a->setEnabled(on); };
        add(tr("&Undo"), "Ctrl+Z", true, [this] { files::undo(this); });
        m->addSeparator();
        add(tr("Cu&t"), "Ctrl+X", any, [=] { files::clip(pick(), true); });
        add(tr("&Copy"), "Ctrl+C", any, [=] { files::clip(pick(), false); });
        add(tr("&Paste"), "Ctrl+V", here && files::canPaste(), [this] { files::paste(url, this, false, [this](const auto &l) { choose(l); }); });
        add(tr("Paste &shortcut"), "", here && files::canPaste(), [this] { files::paste(url, this, true); });
        m->addSeparator();
        add(tr("Copy to &folder..."), "", any, [this] { send(Qt::CopyAction); });
        add(tr("Mo&ve to folder..."), "", any, [this] { send(Qt::MoveAction); });
        m->addSeparator();
        add(tr("Select &all"), "Ctrl+A", files(), [this] { view()->selectAll(); });
        add(tr("&Invert selection"), "", files(), [this] {
            const auto *m = view()->model();
            view()->selectionModel()->select(QItemSelection(m->index(0, 0), m->index(m->rowCount() - 1, m->columnCount() - 1)), QItemSelectionModel::Toggle);
        });
    });
    fill(tr("&View"), [this](QMenu *m) {
        static const char *names[] = {"E&xtra large icons", "La&rge icons", "&Medium icons", "S&mall icons", "&List", "&Details", "Tile&s", "Co&ntent"};
        auto *g = new QActionGroup(m);
        for (int i = 0; i < 8; ++i) {
            auto *a = m->addAction(tr(names[i]), this, [=, this] { setMode(Mode(i)); });
            a->setCheckable(true), a->setChecked(i == mode), a->setEnabled(files()), g->addAction(a);
        }
        m->addSeparator();
        sortMenu(m->addMenu(tr("S&ort by")));
        groupMenu(m->addMenu(tr("Grou&p by")));
        m->addSeparator();
        m->addAction(tr("&Choose details..."), this, &Explorer::columnChoice)->setEnabled(files());
        auto *to = m->addMenu(tr("&Go to"));
        to->addAction(tr("&Back"), this, [this] { strip->step(-1); })->setEnabled(at > 0);
        to->addAction(tr("&Forward"), this, [this] { strip->step(1); })->setEnabled(at + 1 < back.size());
        to->addAction(tr("&Up one level"), this, [this] { if (const auto c = files::crumbs(url); c.size() > 1) go(c[c.size() - 2]); });
        m->addAction(tr("&Refresh"), this, &Explorer::reload);
    });
    fill(tr("&Tools"), [](QMenu *m) { m->addAction(tr("Folder &options..."), [] { ::control(QStringLiteral("folders")); }); });
    fill(tr("&Help"), [](QMenu *m) { m->addAction(tr("&About Heptane"), [] { aboutDialog(); }); });
    menu->installEventFilter(this);
    menu->setVisible(files::option("Menus"));
}

void Explorer::fold() {
    QTimer::singleShot(0, this, [this] { if (!menu->activeAction() && !QApplication::activePopupWidget()) menu->setVisible(!choice && files::option("Menus")); });
}

void Explorer::send(Qt::DropAction how) {
    const auto urls = selected().urlList();
    auto *e = new Explorer({});
    e->choose(Choice{.kind = Choice::Folder, .title = how == Qt::MoveAction ? tr("Move Items") : tr("Copy Items"), .done = [=, w = QPointer(this)](const QList<QUrl> &l, int) { if (!l.isEmpty()) files::transfer(urls, l.first(), how, w); }});
    e->go(url);
    present(e, "heptane-explorer");
}

void Explorer::columnChoice() {
    auto *d = new QDialog(this);
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setWindowTitle(tr("Choose Details"));
    auto *v = new QVBoxLayout(d);
    v->setContentsMargins(11, 11, 11, 11), v->setSpacing(8);
    v->addWidget(new QLabel(tr("Select the details you want to display for the items in this folder.")));
    v->addWidget(new QLabel(tr("Details:")));
    auto *l = new QListWidget;
    auto *h = tree->header();
    for (int i = 0; i < h->count(); ++i) {
        const int c = h->logicalIndex(i);
        if (headed == Sorted::Bin && c >= tags::Track) continue;
        auto *x = new QListWidgetItem(Sorted::heading(c, headed), l);
        x->setData(Qt::UserRole, c), x->setCheckState(h->isSectionHidden(c) ? Qt::Unchecked : Qt::Checked);
        if (c == KDirModel::Name) x->setFlags(x->flags() & ~Qt::ItemIsEnabled);
    }
    auto *side = new QVBoxLayout;
    auto *up = new QPushButton(tr("Move &Up")), *down = new QPushButton(tr("Move &Down"));
    side->addWidget(up), side->addWidget(down), side->addStretch();
    auto shift = [=](int by) { const int r = l->currentRow(), to = r + by; if (r < 1 || to < 1 || to >= l->count()) return; l->insertItem(to, l->takeItem(r)), l->setCurrentRow(to); };
    connect(up, &QPushButton::clicked, d, [=] { shift(-1); });
    connect(down, &QPushButton::clicked, d, [=] { shift(1); });
    auto *row = new QHBoxLayout;
    row->addWidget(l, 1), row->addLayout(side), v->addLayout(row);
    auto *b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    v->addWidget(b);
    connect(b, &QDialogButtonBox::rejected, d, &QDialog::close);
    connect(b, &QDialogButtonBox::accepted, d, [=, this] {
        for (int i = 0; i < l->count(); ++i) {
            const int c = l->item(i)->data(Qt::UserRole).toInt();
            h->setSectionHidden(c, l->item(i)->checkState() != Qt::Checked);
            if (!h->isSectionHidden(c) && h->sectionSize(c) < 60) h->resizeSection(c, 140);
            h->moveSection(h->visualIndex(c), i);
        }
        keepColumns(), d->close();
    });
    d->resize(380, 330);
    d->show();
}

void choose(const Choice &c, const QString &at) {
    auto *e = new Explorer({});
    e->choose(c);
    e->go(QUrl::fromLocalFile(at));
    present(e, "heptane-explorer");
}

void Explorer::choose(const Choice &c) {
    choice = std::make_unique<Choice>(c);
    foot->deleteLater();
    foot = new QWidget;
    foot->setAutoFillBackground(true);
    layout()->addWidget(foot);
    auto *g = new QGridLayout(foot);
    g->setContentsMargins(12, 12, 12, 12);
    g->setHorizontalSpacing(8);
    name = new QLineEdit(c.name);
    kinds = new QComboBox;
    kinds->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    kinds->setMinimumContentsLength(24);
    for (const auto &f : c.filters) kinds->addItem(f.globs.isEmpty() ? f.name : QStringLiteral("%1 (%2)").arg(f.name.section(u'(', 0, 0).trimmed(), f.globs.mid(0, 4).join(QStringLiteral("; "))));
    kinds->setCurrentIndex(c.filter);
    kinds->setVisible(!c.filters.isEmpty() && c.kind != Choice::Folder);
    connect(kinds, &QComboBox::activated, this, &Explorer::narrow);
    auto *ok = new QPushButton(c.kind == Choice::Save ? tr("Save") : c.kind == Choice::Folder ? tr("Select Folder") : tr("Open")), *no = new QPushButton(tr("Cancel"));
    ok->setDefault(true);
    connect(ok, &QPushButton::clicked, this, &Explorer::accept);
    connect(name, &QLineEdit::returnPressed, this, &Explorer::accept);
    connect(no, &QPushButton::clicked, this, &QWidget::close);
    auto *l = new QLabel(c.kind == Choice::Folder ? tr("Folder:") : tr("File name:"));
    l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    l->setMinimumWidth(100);
    g->addWidget(l, 0, 0), g->addWidget(name, 0, 1);
    auto *row = new QHBoxLayout;
    row->addWidget(ok), row->addWidget(no);
    if (c.kind == Choice::Save) {
        auto *t = new QLabel(tr("Save as type:"));
        t->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        t->setVisible(!c.filters.isEmpty());
        g->addWidget(t, 1, 0), g->addWidget(kinds, 1, 1);
        g->addLayout(row, 2, 1, Qt::AlignRight);
    } else g->addWidget(kinds, 0, 2), g->addLayout(row, 1, 1, 1, 2, Qt::AlignRight);
    g->setColumnStretch(1, 1);
    tree->setSelectionMode(c.multiple ? QAbstractItemView::ExtendedSelection : QAbstractItemView::SingleSelection);
    list->setSelectionMode(tree->selectionMode());
    if (c.kind == Choice::Folder) lister->setDirOnlyMode(true);
    narrow(c.filter);
    look::remember(this, QStringLiteral("dialog"), {800, 520});
    connect(new QShortcut(Qt::Key_Escape, this), &QShortcut::activated, this, &QWidget::close);
    QTimer::singleShot(50, name, [this] {
        name->setFocus();
        name->selectAll();
    });
}

void Explorer::narrow(int i) {
    if (i < 0 || i >= choice->filters.size()) return;
    choice->filter = i;
    const auto &f = choice->filters[i];
    lister->setNameFilter(f.globs.join(u' '));
    lister->setMimeFilter(f.globs.isEmpty() ? f.mimes : QStringList());
    if (choice->kind == Choice::Save && name && !f.globs.isEmpty() && f.globs.first().startsWith(QLatin1String("*.")) && !name->text().isEmpty()) {
        const QString ext = QFileInfo(name->text()).suffix();
        const bool known = std::ranges::any_of(choice->filters, [&](const auto &x) { return x.globs.contains(QStringLiteral("*.") + ext); });
        if (known) name->setText(name->text().chopped(ext.size()) + f.globs.first().mid(2));
    }
    if (url.isValid()) lister->emitChanges();
}

void Explorer::accept() {
    QList<QUrl> urls;
    const QString text = name->text().trimmed();
    const auto l = selected();
    if (choice->kind == Choice::Folder) {
        QUrl u = l.size() == 1 && l.first().isDir() ? l.first().url() : url;
        if (const QString shown = l.size() == 1 ? l.first().name() : files::label(url); !text.isEmpty() && text != shown) {
            u = files::parse(text, url);
            if (!QFileInfo(u.toLocalFile()).isDir()) return void(QMessageBox::warning(this, choice->title, tr("%1\nFolder not found.\nCheck the folder name and try again.").arg(text)));
        }
        if (!u.isLocalFile() && !choice->anywhere) return;
        urls << u;
    }
    else if (l.size() > 1) urls = l.urlList();
    else {
        if (text.isEmpty()) return;
        const QUrl u = files::parse(text, url);
        if (QFileInfo(u.toLocalFile()).isDir()) return name->clear(), go(u);
        urls << u;
        QString p = u.toLocalFile();
        if (choice->kind == Choice::Save) {
            const auto globs = choice->filters.isEmpty() ? QStringList() : choice->filters[choice->filter].globs;
            if (QFileInfo(p).suffix().isEmpty() && !globs.isEmpty() && globs.first().startsWith(QLatin1String("*.")) && !globs.first().mid(2).contains(u'*')) p += globs.first().mid(1), urls = {QUrl::fromLocalFile(p)};
            if (QFile::exists(p) && !confirm(this, tr("Confirm Save As"), tr("%1 already exists.\nDo you want to replace it?").arg(QFileInfo(p).fileName()))) return;
        } else if (!QFile::exists(p)) return void(QMessageBox::warning(this, choice->title.isEmpty() ? tr("Open") : choice->title, tr("%1\nFile not found.\nCheck the file name and try again.").arg(text)));
    }
    const auto c = std::move(choice);
    c->done(urls, c->filter);
    close();
}

void Explorer::closeEvent(QCloseEvent *e) {
    if (choice) std::exchange(choice, nullptr)->done({}, 0);
    keepColumns();
    QWidget::closeEvent(e);
}

bool Explorer::files() const { return stack->currentWidget() == listPage; }
QAbstractItemView *Explorer::view() const { return mode == Details ? static_cast<QAbstractItemView *>(tree) : list; }
KFileItem Explorer::item(const QModelIndex &i) const { return i.siblingAtColumn(0).data(KDirModel::FileItemRole).value<KFileItem>(); }

KFileItemList Explorer::selected() const {
    KFileItemList l;
    if (files() && view()->selectionModel())
        for (const auto &i : view()->selectionModel()->selectedIndexes()) if (i.column() == 0) l << item(i);
    return l;
}

void Explorer::go(const QUrl &to, bool remember) {
    QUrl u = to.adjusted(QUrl::StripTrailingSlash | QUrl::NormalizePathSegments);
    if (u.scheme() == u"control" && u.path().size() > 1 && controlDialog(u.path().mid(1))) return;
    if (u.isLocalFile() && u.path().endsWith(QLatin1String(".search-ms"))) return go(seek::saved(u.toLocalFile()));
    if (files::zip(KFileItem(u))) return go(files::zipped(u.toLocalFile()));
    if (u.isLocalFile() && !QFileInfo(u.toLocalFile()).isDir()) return open(u);
    if (searching && u == hunting) return place(u);
    fresh.clear();
    if (u != url && isVisible() && !choice) sound(QStringLiteral("button-pressed"));
    if (remember && u != url) {
        back.resize(at + 1);
        back << u;
        ++at;
    }
    place(u);
}

void Explorer::reload() {
    if (files() && !flat()) lister->openUrl(url, KDirLister::Reload);
    else place(searching ? hunting : url);
    nav->refreshDrives();
}

static const QList<QPair<int, const char *>> &arrangements(const QUrl &u) {
    using K = KDirModel;
    static const QList<QPair<int, const char *>> pictures{{Shelf::None, "Folder"}, {Shelf::Month, "Month"}, {Shelf::Day, "Day"}, {tags::Words, "Tag"}}, videos{{Shelf::None, "Folder"}, {Shelf::Year, "Year"}, {K::Type, "Type"}, {tags::Length, "Length"}, {Shelf::Flat, "Name"}},
        music{{Shelf::None, "Folder"}, {tags::Album, "Album"}, {tags::Artist, "Artist"}, {Shelf::Flat, "Song"}, {tags::Genre, "Genre"}, {tags::Length, "Length"}},
        others{{Shelf::None, "Folder"}, {tags::Authors, "Author"}, {K::ModifiedTime, "Date modified"}, {tags::Words, "Tag"}, {K::Type, "Type"}, {Shelf::Flat, "Name"}};
    const QString p = u.toLocalFile();
    return p == QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) ? pictures : p == QStandardPaths::writableLocation(QStandardPaths::MoviesLocation) ? videos : p == QStandardPaths::writableLocation(QStandardPaths::MusicLocation) ? music : others;
}

void Explorer::place(const QUrl &u, bool focus) {
    if (u.scheme() == u"search") {
        const QUrl in = seek::where(u);
        const bool here = strip->search->hasFocus();
        place(in.isValid() ? in : QUrl(QStringLiteral("libraries:/")), !here);
        hunting = u, searching = true;
        strip->search->put(seek::what(u));
        if (!in.isValid()) strip->search->setPlaceholderText(tr("Search"));
        search(seek::what(u), seek::deep(u));
        if (!here && !seek::what(u).isEmpty()) view()->setFocus();
        return commands();
    }
    url = u;
    QScopedValueRollback busyNow(moving, true);
    if (hunt) *hunt = true;
    if (std::exchange(searching, false) || flat()) busy(false), seek::forget();
    typing.stop();
    sorted->setFilterFixedString({});
    list->setProperty("find", {}), tree->setProperty("find", {});
    strip->search->put({});
    strip->search->setPlaceholderText(tr("Search %1").arg(files::label(u)));
    const QString home = QDir::homePath(), here = u.toLocalFile();
    const bool known = std::ranges::any_of(std::initializer_list<QStandardPaths::StandardLocation>{QStandardPaths::DocumentsLocation, QStandardPaths::MusicLocation, QStandardPaths::PicturesLocation, QStandardPaths::MoviesLocation}, [&](auto l) { return here == QStandardPaths::writableLocation(l); });
    strip->search->filters = u.scheme() == u"libraries" || here == home ? QStringList{"kind", "datemodified", "type", "name"} : known ? QStringList{"type", "datemodified", "size"} : u.isLocalFile() || u.scheme() == u"computer" ? QStringList{"datemodified", "size"} : QStringList();
    strip->address->set(u);
    strip->update();
    if (choice) setWindowTitle((choice->title.isEmpty() ? tr("Open") : choice->title) + QChar(0x2061) + QChar(0x200c));
    else setWindowTitle((u.scheme() == u"control" && u.path().size() > 1 ? [&] {
        for (const auto &c : controlPages()) if (u.path().mid(1) == QLatin1String(c.id)) return tr(c.name);
        return tr("Control Panel");
    }() : files::label(u)) + QChar(0x200b));
    setWindowIcon(files::iconFor(u));
    const bool panel = u.scheme() == u"control";
    menu->setVisible(!choice && files::option("Menus"));
    nav->setVisible(!panel && settings("Explorer").readEntry("NavPane", true)), bar->setVisible(!panel), foot->setVisible(choice || (!panel && settings("Explorer").readEntry("DetailsPane", true)));
    side->setVisible(!panel && settings("Explorer").readEntry("PreviewPane", false));
    if (control) control->deleteLater(), control = nullptr;
    if (panel) {
        control = controlPage(u.path().mid(1), this);
        stack->addWidget(control);
        stack->setCurrentWidget(control);
        control->setFocus();
        return;
    }
    nav->mark(u);
    if (u.scheme() == u"computer" || u.scheme() == u"libraries" || u.scheme() == u"games") {
        showTiles();
        stack->setCurrentWidget(tiles);
        if (focus) tiles->setFocus();
        commands(), details(), preview();
        return;
    }
    stack->setCurrentWidget(listPage);
    empty->setText(tr("This folder is empty."));
    empty->hide();
    const QString p = u.toLocalFile();
    QString lib;
    for (auto l : {QStandardPaths::DocumentsLocation, QStandardPaths::MusicLocation, QStandardPaths::PicturesLocation, QStandardPaths::MoviesLocation})
        if (p == QStandardPaths::writableLocation(l)) lib = files::label(u);
    library->setVisible(!lib.isEmpty());
    arranged = lib.isEmpty() || choice ? int(Shelf::None) : settings("Explorer").readEntry("Arrange:" + u.toString(), int(Shelf::None));
    shelf->only.clear();
    listed = false;
    for (const auto &[by, t] : arrangements(u)) if (by == arranged) arrangeButton->setText(tr(t));
    if (flat()) results->clear(), results->in = u;
    shelf->over(flat() ? static_cast<QAbstractItemModel *>(results) : sorted);
    libraryName->setText(tr("%1 library").arg(lib));
    look::rich(libraryNote, tr("Includes: <span style='color:#0066cc'>1 location</span>"));
    lister->setShowHiddenFiles(settings("Explorer").readEntry("Hidden", false));
    const bool top = p == u"/";
    lister->setAutoUpdate(!top);
    if (!rootWatch.directories().isEmpty()) rootWatch.removePath(QStringLiteral("/"));
    if (top) rootWatch.addPath(p);
    model->openUrl(u);
    columns(u.scheme() == u"trash" ? int(Sorted::Bin) : music());
    const auto order = settings("Explorer").readEntry(spot("Sort:"), settings("Explorer").readEntry("DefaultSort", QList<int>{arranged == tags::Album ? int(tags::Track) : int(KDirModel::Name), Qt::AscendingOrder}));
    if (order.size() == 2) {
        const int was = std::exchange(headed, -1);
        tree->sortByColumn(order[0], Qt::SortOrder(order[1]));
        headed = was;
    }
    const bool pictures = p.startsWith(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)) || p.startsWith(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation));
    const auto parts = settings("Explorer").readEntry(spot("Group:"), QList<int>{arranged, Shelf::dated(arranged) ? Qt::DescendingOrder : Qt::AscendingOrder});
    shelf->group(parts.value(0, Shelf::None), Qt::SortOrder(parts.value(1)));
    setMode(Mode(settings("Explorer").readEntry(spot("View:"), pictures ? int(Large) : settings("Explorer").readEntry("DefaultView", int(Details)))), false);
    if (flat()) gather();
    commands(), level();
    if (focus) view()->setFocus();
}

bool Explorer::flat() const { return searching || arranged != Shelf::None; }

QString Explorer::spot(const char *k) const { return QLatin1String(k) + url.toString() + (arranged == Shelf::None ? QString() : QStringLiteral("#%1").arg(arranged)); }

void Explorer::arrange(int by) {
    auto g = settings("Explorer");
    by == Shelf::None ? g.deleteEntry("Arrange:" + url.toString()) : g.writeEntry("Arrange:" + url.toString(), by);
    place(url);
}

void Explorer::arrangeMenu(QMenu *m) {
    auto *g = new QActionGroup(m);
    for (const auto &[by, t] : arrangements(url)) {
        auto *a = m->addAction(tr(t), this, [=, this] { arrange(by); });
        a->setCheckable(true), a->setChecked(by == arranged), g->addAction(a);
    }
    m->addSeparator();
    m->addAction(tr("Clear changes"), this, [this] {
        auto s = settings("Explorer");
        for (const char *k : {"View:", "Sort:", "Group:"}) s.deleteEntry(spot(k));
        place(url);
    });
}

void Explorer::gather() {
    empty->hide();
    fetch(seek::url(url, QStringLiteral("NOT kind:folder")), [this] { empty->setVisible(results->rows.isEmpty()); });
}

void Explorer::showTiles() {
    using T = Tiles::Tile;
    QList<Tiles::Group> g;
    if (url.scheme() == u"computer") {
        QList<T> fixed, movable;
        for (const auto &d : files::drives()) {
            T t{.title = d.title(), .icon = look::icon(d.icon()), .data = d.udi, .open = [=, this] { files::openDrive(d, [this](const QUrl &u) { go(u); }); }};
            if (d.size > 0) t.used = qreal(d.size - d.free) / d.size, t.note = tr("%1 free of %2").arg(files::bytes(d.free), files::bytes(d.size));
            t.menu = [=, this](QMenu *m) {
                m->setDefaultAction(m->addAction(tr("Open"), t.open));
                m->addAction(tr("Open in new window"), [=] { files::openDrive(d, [](const QUrl &u) { explore(u); }); });
                m->addSeparator();
                if (d.kind != Drive::Fixed) m->addAction(tr("Eject"), this, [=, this] { files::eject(d); QTimer::singleShot(900, this, &Explorer::reload); });
                else m->addAction(tr("Disk management"), [] { launch(QStringLiteral("org.gnome.DiskUtility.desktop")); });
                m->addSeparator();
                if (d.mounted) m->addAction(tr("Properties"), this, [=, this] { files::properties({QUrl::fromLocalFile(d.path)}, this); });
            };
            (d.kind == Drive::Fixed ? fixed : movable) << t;
        }
        g = {{tr("Hard Disk Drives"), fixed}, {tr("Devices with Removable Storage"), movable}};
    } else if (url.scheme() == u"libraries") {
        QList<T> l;
        for (auto s : {QStandardPaths::DocumentsLocation, QStandardPaths::MusicLocation, QStandardPaths::PicturesLocation, QStandardPaths::MoviesLocation}) {
            const QUrl u = QUrl::fromLocalFile(QStandardPaths::writableLocation(s));
            l << T{.title = files::label(u), .note = tr("Library"), .icon = files::iconFor(u), .open = [=, this] { go(u); }};
        }
        g = {{QString(), l}};
    } else {
        QList<T> l;
        for (const auto &s : KService::allServices())
            if (!s->noDisplay() && s->categories().contains(QStringLiteral("Game"))) l << T{.title = s->name(), .icon = look::icon(s->icon()), .open = [s] { launch(s); }};
        std::ranges::sort(l, {}, &T::title);
        g = {{tr("Games"), l}};
    }
    tiles->set(g);
}

void Explorer::setMode(Mode m, bool remember) {
    mode = m;
    if (remember) {
        auto g = settings("Explorer");
        g.writeEntry(spot("View:"), int(m));
        g.sync();
    }
    const bool here = list->hasFocus() || tree->hasFocus();
    tree->setVisible(m == Details), list->setVisible(m != Details);
    if (here) view()->setFocus();
    static_cast<Cell *>(list->itemDelegate())->mode = m;
    static_cast<Cell *>(tree->itemDelegate())->mode = Details;
    if (m != Details) {
        const int s = Cell::iconSize(m);
        list->setIconSize({s, s});
        const bool down = m == Content || (m == List && !shelf->grouped());
        list->setViewMode(down ? QListView::ListMode : QListView::IconMode);
        list->setFlow(down ? QListView::TopToBottom : QListView::LeftToRight);
        list->setWrapping(m != Content);
        list->setHorizontalScrollBarPolicy(m == Content ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded);
        list->setMovement(QListView::Static);
        list->setDragEnabled(true);
        list->setGridSize({});
        list->setSpacing(m <= Medium ? 2 : 0);
        list->setUniformItemSizes(!shelf->grouped());
        list->setSelectionRectVisible(true);
        thumbs->setPreviewShown(s > 16 && !files::option("NoThumbs"));
        thumbs->updateIcons();
    }
    tree->setUniformRowHeights(!shelf->grouped());
    if (searching) results->end(0, 0);
    if (flat() && spin.property("over").toBool()) {
        if (searching) finish();
        portraits();
    }
    if (view()->selectionModel()->hasSelection()) QTimer::singleShot(0, this, [this] { view()->scrollTo(view()->currentIndex()); });
    if (remember) commands();
    empty->raise();
}

QModelIndex Explorer::find(const QUrl &u) const {
    if (shelf->source == sorted) return shelf->from(sorted->mapFromSource(model->indexForUrl(u)));
    for (int i = 0; i < results->rows.size(); ++i) if (results->rows[i].item.url() == u) return shelf->from(results->index(i, 0));
    return {};
}

void Explorer::openItems(const KFileItemList &l, bool fresh) {
    if (l.size() == 1) {
        const KFileItem i = l.first();
        if (i.isNull()) return;
        if (i.isDir()) return (fresh || files::option("OwnWindow")) && !choice ? explore(i.url()) : go(i.url());
        if (choice) return accept();
        if (files::zip(i)) return fresh || files::option("OwnWindow") ? explore(files::zipped(i.localPath())) : go(files::zipped(i.localPath()));
        if (searching) strip->search->keep();
        if (i.url().path().endsWith(QLatin1String(".search-ms"))) return go(i.url());
        if (url.scheme() == u"trash") return files::properties({i.url()}, this);
        if (files::archive(i) && settings("Explorer").readEntry("Extract", true)) return files::extract(i.url(), this);
        if (files::shortcut(i) && i.isLocalFile()) {
            KDesktopFile f(i.localPath());
            if (f.readType() == u"Link")
                if (const QUrl u(f.readUrl()); u.isLocalFile() && QFileInfo(u.toLocalFile()).isDir()) return go(u);
        }
    }
    if (choice) return accept();
    for (const auto &i : l) i.isDir() ? explore(i.url()) : open(i.url());
}

void Explorer::commands() {
    bar->clear();
    bar->addMenu(tr("Organize"), [this](QMenu *m) { organize(m); });
    const auto l = selected();
    if (searching && l.isEmpty()) {
        if (!choice && !strip->search->text().isEmpty()) bar->add(tr("Save search"), [this] { saveSearch(); }, look::icon(QStringLiteral("document-save")));
    } else if (url.scheme() == u"computer" && !searching) {
        bar->add(tr("System properties"), [] { ::control(QStringLiteral("system")); });
        bar->add(tr("Uninstall or change a program"), [] { ::control(QStringLiteral("programs")); });
        bar->add(tr("Open Control Panel"), [] { ::control(); });
    } else if (url.scheme() == u"trash") {
        if (l.isEmpty()) {
            bar->add(tr("Empty the Recycle Bin"), [this] { files::emptyTrash(this); });
            bar->add(tr("Restore all items"), [this] {
                QList<QUrl> all;
                for (const auto &i : lister->items()) all << i.url();
                files::restore(all, this);
            });
        } else bar->add(l.size() == 1 ? tr("Restore this item") : tr("Restore the selected items"), [this] { files::restore(selected().urlList(), this); });
    } else if (files()) {
        if (files::zipped(url) && !choice) bar->add(tr("Extract all files"), [this] { files::extract(QUrl::fromLocalFile(files::holder(url)), this); });
        else if (l.isEmpty() || choice) {
        } else if (l.size() == 1 && l.first().isDir()) bar->add(tr("Open"), [this] { openItems(selected()); }, look::icon(QStringLiteral("folder-open")));
        else {
            bar->add(files::archive(l.first()) && !files::zip(l.first()) ? tr("Extract all files") : tr("Open"), [this] { files::archive(selected().value(0)) && !files::zip(selected().value(0)) ? files::extract(selected().first().url(), this) : openItems(selected()); });
            if (!l.first().isDir()) bar->add(tr("E-mail"), [this] { command(QStringLiteral("xdg-email --attach \"%1\"").arg(selected().value(0).localPath())); });
        }
        if (!l.isEmpty() && !choice) bar->add(tr("Delete"), [this] { files::trash(selected().urlList(), this); })->setToolTip(tr("Delete the selected items."));
        if (url.isLocalFile() && !searching) bar->add(tr("New folder"), [this] {
            QMenu m;
            files::newMenu(&m, url, this, [this](const QUrl &u) { made(u); });
            m.actions().first()->trigger();
        });
    }
    if (files() || url.scheme() == u"computer" || url.scheme() == u"libraries") {
        bar->addMenu({}, [this](QMenu *m) { viewMenu(m); }, look::icon(mode <= Large ? QStringLiteral("view-list-icons") : mode == Details ? QStringLiteral("view-list-details") : mode == List ? QStringLiteral("view-list-text") : QStringLiteral("view-list-icons")), true)->setToolTip(tr("Change your view."));
        auto *b = bar->add({}, [this] {
            const bool on = !side->isVisible();
            auto g = settings("Explorer");
            g.writeEntry("PreviewPane", on);
            g.sync();
            side->setVisible(on);
            commands(), preview();
        }, look::icon(QStringLiteral("view-right-close")), true);
        b->setToolTip(side->isHidden() ? tr("Show the preview pane.") : tr("Hide the preview pane."));
        b->setCheckable(true), b->setChecked(!side->isHidden());
    }
}

void Explorer::organize(QMenu *m) {
    const auto urls = selected().urlList();
    const bool any = !urls.isEmpty();
    m->addAction(look::icon(QStringLiteral("edit-cut")), tr("Cut"), this, [=] { files::clip(urls, true); })->setEnabled(any);
    m->addAction(look::icon(QStringLiteral("edit-copy")), tr("Copy"), this, [=] { files::clip(urls, false); })->setEnabled(any);
    m->addAction(look::icon(QStringLiteral("edit-paste")), tr("Paste"), this, [this] { files::paste(url, this, false, [this](const auto &l) { choose(l); }); })->setEnabled(files::takes(url) && files::canPaste());
    m->addAction(look::icon(QStringLiteral("edit-undo")), tr("Undo"), this, [this] { files::undo(this); });
    m->addSeparator();
    m->addAction(tr("Select all"), this, [this] { view()->selectAll(); })->setEnabled(files());
    m->addSeparator();
    auto *l = m->addMenu(look::icon(QStringLiteral("view-split-left-right")), tr("Layout"));
    auto pane = [&](const QString &t, const char *k, bool d, QWidget *w) {
        auto *a = l->addAction(t);
        a->setCheckable(true), a->setChecked(settings("Explorer").readEntry(k, d));
        connect(a, &QAction::toggled, this, [=, this](bool on) {
            auto g = settings("Explorer");
            g.writeEntry(k, on);
            g.sync();
            w->setVisible(on);
            preview();
        });
    };
    pane(tr("Details pane"), "DetailsPane", true, foot);
    pane(tr("Preview pane"), "PreviewPane", false, side);
    pane(tr("Navigation pane"), "NavPane", true, nav);
    m->addAction(tr("Folder and search options"), [] { ::control(QStringLiteral("folders")); });
    m->addSeparator();
    m->addAction(look::icon(QStringLiteral("edit-delete")), tr("Delete"), this, [=, this] { files::trash(urls, this); })->setEnabled(any);
    m->addAction(tr("Rename"), this, &Explorer::rename)->setEnabled(any);
    m->addAction(look::icon(QStringLiteral("document-properties")), tr("Properties"), this, [=, this] { files::properties(any ? urls : QList<QUrl>{url}, this); });
    m->addSeparator();
    m->addAction(look::icon(QStringLiteral("window-close")), tr("Close"), this, &QWidget::close);
}

class Slide : public QWidget {
public:
    Slide(QWidget *parent, int now, std::function<void(int)> f) : QWidget(parent), at(now), pick(std::move(f)) { setMouseTracking(true), setFixedSize(162, 8 * 25 + 10); }

protected:
    QRect row(int i) const { return {30, 5 + i * 25, width() - 34, 24}; }
    void paintEvent(QPaintEvent *) override {
        static const char *names[] = {"Extra Large Icons", "Large Icons", "Medium Icons", "Small Icons", "List", "Details", "Tiles", "Content"};
        static const char *icons[] = {"view-list-icons", "view-list-icons", "view-list-icons", "view-list-icons", "view-list-text", "view-list-details", "view-list-tree", "view-list-text"};
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setFont(look::font());
        for (int i = 0; i < 8; ++i) {
            if (i == hot) look::menuItem(&p, row(i));
            p.drawPixmap(row(i).left() + 5, row(i).top() + 4, look::pixmap(look::icon(QLatin1String(icons[i])), 16, this));
            p.setPen(look::tone(0));
            p.drawText(row(i).adjusted(28, 0, 0, 0), Qt::AlignVCenter, Explorer::tr(names[i]));
        }
        look::panel(&p, QRectF(13, 14, 5, height() - 28), 2, look::tone(0xe7eaea), 0xffb8bcc0);
        const QRectF t(7, row(at).center().y() - 5, 17, 11);
        look::panel(&p, t, 2.5, look::halves(t, 0xfff2f2f2, 0xffebebeb, 0xffdddddd, 0xffcfcfcf), hot >= 0 || dragging ? 0xff3c7fb1 : 0xff707070, 0xfffcfcfc);
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        const int i = std::clamp(int(e->position().y() - 5) / 25, 0, 7);
        if (dragging && i != at) at = i, pick(i);
        hot = e->position().x() > 28 ? i : -1;
        update();
    }
    void mousePressEvent(QMouseEvent *e) override { dragging = e->position().x() <= 28, mouseMoveEvent(e); }
    void mouseReleaseEvent(QMouseEvent *) override {
        if (!dragging && hot >= 0) pick(hot);
        dragging = false;
        for (auto *w = parentWidget(); w; w = w->parentWidget()) if (auto *m = qobject_cast<QMenu *>(w)) return void(m->close());
    }

private:
    int at, hot = -1;
    bool dragging = false;
    std::function<void(int)> pick;
};

void Explorer::viewMenu(QMenu *m) {
    auto *a = new QWidgetAction(m);
    a->setDefaultWidget(new Slide(m, mode, [this](int i) { setMode(Mode(i)); }));
    m->addAction(a);
}

void Explorer::sortMenu(QMenu *m) {
    auto *keys = new QActionGroup(m), *ways = new QActionGroup(m);
    auto *h = tree->header();
    for (int v = 0; v < h->count(); ++v) {
        const int c = h->logicalIndex(v);
        if (h->isSectionHidden(c)) continue;
        auto *a = m->addAction(Sorted::heading(c, headed), this, [=, this] { tree->sortByColumn(c, h->sortIndicatorOrder()); });
        a->setCheckable(true), a->setChecked(h->sortIndicatorSection() == c), keys->addAction(a);
    }
    m->addSeparator();
    for (auto [t, o] : {std::pair{tr("Ascending"), Qt::AscendingOrder}, {tr("Descending"), Qt::DescendingOrder}}) {
        auto *a = m->addAction(t, this, [=, this] { tree->sortByColumn(h->sortIndicatorSection(), o); });
        a->setCheckable(true), a->setChecked(h->sortIndicatorOrder() == o), ways->addAction(a);
    }
    m->addSeparator();
    m->addAction(tr("More..."), this, &Explorer::columnChoice);
}

void Explorer::groupMenu(QMenu *m) {
    auto *keys = new QActionGroup(m), *ways = new QActionGroup(m);
    auto *h = tree->header();
    auto set = [this](int by, Qt::SortOrder way) {
        if (!searching) settings("Explorer").writeEntry(spot("Group:"), QList<int>{by, int(way)});
        shelf->group(by, way), setMode(mode, false);
    };
    auto add = [&](const QString &t, int by) {
        auto *a = m->addAction(t, this, [=, this] { set(by, by == shelf->by ? shelf->way : Shelf::dated(by) || by == KDirModel::Size ? Qt::DescendingOrder : Qt::AscendingOrder); });
        a->setCheckable(true), a->setChecked(shelf->by == by), keys->addAction(a);
    };
    for (int v = 0; v < h->count(); ++v) if (const int c = h->logicalIndex(v); !h->isSectionHidden(c)) add(Sorted::heading(c, headed), c);
    if (shelf->grouped()) add(tr("(None)"), Shelf::None);
    m->addSeparator();
    for (auto [t, o] : {std::pair{tr("Ascending"), Qt::AscendingOrder}, {tr("Descending"), Qt::DescendingOrder}}) {
        auto *a = m->addAction(t, this, [=, this] { set(shelf->by, o); });
        a->setCheckable(true), a->setChecked(shelf->grouped() && shelf->way == o), a->setEnabled(shelf->grouped()), ways->addAction(a);
    }
    m->addSeparator();
    m->addAction(tr("More..."), this, &Explorer::columnChoice);
}

int Explorer::music() const {
    if (files::zipped(url)) return 6;
    const QString p = url.toLocalFile() + u'/';
    for (int n = 3; auto l : {QStandardPaths::MusicLocation, QStandardPaths::PicturesLocation, QStandardPaths::MoviesLocation}) {
        if (p.startsWith(QStandardPaths::writableLocation(l) + u'/')) return n;
        ++n;
    }
    return Sorted::Plain;
}

static QString headers(int set) { return QStringLiteral("Columns%1").arg(set); }

void Explorer::columns(int set) {
    if (headed == set) return;
    const int kind = set > Sorted::Found ? int(Sorted::Plain) : set;
    keepColumns();
    headed = -1;
    if (kind != Sorted::Found) sorted->setKind(kind);
    shelf->kind = kind;
    auto *h = tree->header();
    const QByteArray s = QByteArray::fromBase64(settings("Explorer").readEntry(headers(set), QByteArray()));
    if (s.isEmpty() || !h->restoreState(s)) {
        using K = KDirModel;
        static const QList<QPair<int, int>> sets[] = {{{K::Name, 260}, {K::ModifiedTime, 140}, {K::Type, 130}, {K::Size, 90}},
                                                      {{K::Name, 200}, {K::Permissions, 220}, {K::Owner, 140}, {K::Size, 80}, {K::Type, 140}, {K::ModifiedTime, 140}},
                                                      {{K::Name, 220}, {K::ModifiedTime, 140}, {K::Type, 130}, {K::Size, 80}, {K::Permissions, 240}},
                                                      {{K::Name, 220}, {tags::Track, 40}, {tags::Title, 150}, {tags::Artist, 140}, {tags::Album, 140}},
                                                      {{K::Name, 220}, {tags::Taken, 140}, {tags::Words, 120}, {K::Size, 80}, {tags::Dimensions, 100}},
                                                      {{K::Name, 240}, {K::ModifiedTime, 140}, {K::Type, 120}, {K::Size, 80}, {tags::Length, 70}},
                                                      {{K::Name, 240}, {K::Type, 150}, {K::Size, 80}, {K::ModifiedTime, 140}}};
        for (int c = 0; c < h->count(); ++c) h->hideSection(c);
        for (int v = 0; const auto &[c, w] : sets[set]) h->showSection(c), h->resizeSection(c, w), h->moveSection(h->visualIndex(c), v++);
    }
    if (kind != Sorted::Bin) {
        using K = KDirModel;
        QTimer::singleShot(0, this, [=, this] {
            const int part = kind == Sorted::Found ? K::Permissions : K::Name;
            if (const int over = h->length() - tree->viewport()->width(); over > 0) h->resizeSection(part, std::max(150, h->sectionSize(part) - over));
        });
    }
    headed = set;
}

void Explorer::keepColumns() {
    if (headed < 0) return;
    auto g = settings("Explorer");
    g.writeEntry(headers(headed), tree->header()->saveState().toBase64());
}

void Explorer::columnMenu(QPoint at) {
    auto *m = new QMenu(this);
    auto *h = tree->header();
    const int here = h->logicalIndexAt(h->mapFromGlobal(at));
    m->addAction(tr("Size Column to Fit"), this, [this, here] { tree->resizeColumnToContents(here); })->setEnabled(here >= 0);
    m->addAction(tr("Size All Columns to Fit"), this, [=, this] { for (int c = 0; c < h->count(); ++c) if (!h->isSectionHidden(c)) tree->resizeColumnToContents(c); });
    m->addSeparator();
    using K = KDirModel;
    for (int c : headed == Sorted::Bin ? QList<int>{K::Name, K::Permissions, K::Owner, K::Size, K::Type, K::ModifiedTime, K::Group} : QList<int>{K::Name, K::ModifiedTime, K::Type, K::Size, K::Group, K::Permissions, K::Owner} + (headed == 3 ? QList<int>{tags::Track, tags::Title, tags::Artist, tags::Album, tags::Genre, tags::Year, tags::Length, tags::Rate} : headed == 4 ? QList<int>{tags::Taken, tags::Words, tags::Dimensions, tags::Camera} : headed == 5 ? QList<int>{tags::Length, tags::Dimensions} : headed == 6 ? QList<int>() : QList<int>{tags::Authors, tags::Words, tags::Title})) {
        auto *a = m->addAction(Sorted::heading(c, headed));
        a->setCheckable(true), a->setChecked(!h->isSectionHidden(c)), a->setEnabled(c != K::Name);
        connect(a, &QAction::toggled, this, [=, this](bool on) {
            h->setSectionHidden(c, !on);
            if (on && h->sectionSize(c) < 60) h->resizeSection(c, 140);
            keepColumns();
        });
    }
    m->addSeparator();
    m->addAction(tr("More..."), this, &Explorer::columnChoice);
    showMenu(m, this, mapFromGlobal(at));
}

void Explorer::contextMenu(QPoint at) {
    auto *m = new QMenu(this);
    const auto l = selected();
    if (!l.isEmpty()) {
        files::itemMenu(m, l, this, [=, this] { openItems(l); }, [this] { rename(); });
        if (searching && l.size() == 1 && !files::shortcut(l.first())) {
            auto *a = new QAction(tr("Open file location"), m);
            connect(a, &QAction::triggered, this, [u = l.first().url()] { explore(u.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash), {u}); });
            m->insertAction(m->actions().value(l.first().isDir() ? 2 : 1), a);
        }
    } else {
        auto *v = m->addMenu(tr("View"));
        static const char *names[] = {"Extra large icons", "Large icons", "Medium icons", "Small icons", "List", "Details", "Tiles", "Content"};
        auto *g = new QActionGroup(v);
        for (int i = 0; i < 8; ++i) {
            auto *a = v->addAction(tr(names[i]), this, [=, this] { setMode(Mode(i)); });
            a->setCheckable(true), a->setChecked(i == mode), g->addAction(a);
        }
        if (shelf->grouped()) {
            v->addSeparator();
            v->addAction(tr("Expand all groups"), this, [this] { shelf->foldAll(false); });
            v->addAction(tr("Collapse all groups"), this, [this] { shelf->foldAll(true); });
        }
        sortMenu(m->addMenu(tr("Sort by")));
        groupMenu(m->addMenu(tr("Group by")));
        m->addAction(tr("Refresh"), this, &Explorer::reload);
        if (url.isLocalFile() && !searching) {
            m->addSeparator();
            m->addAction(tr("Paste"), this, [this] { files::paste(url, this, false, [this](const auto &l) { choose(l); }); })->setEnabled(files::canPaste());
            m->addAction(tr("Paste shortcut"), this, [this] { files::paste(url, this, true); })->setEnabled(files::canPaste());
            m->addSeparator();
            if (QGuiApplication::keyboardModifiers() & Qt::ShiftModifier) {
                m->addAction(tr("Open command window here"), this, [this] { files::prompt(url); });
                m->addSeparator();
            }
            files::newMenu(m->addMenu(tr("New")), url, this, [this](const QUrl &u) { made(u); });
        }
        if (files::zipped(url) && !searching) {
            m->addSeparator();
            m->addAction(tr("Paste"), this, [this] { files::paste(url, this, false, [this](const auto &l) { choose(l); }); })->setEnabled(files::canPaste());
            m->addSeparator();
            m->addAction(tr("Extract All..."), this, [this] { files::extract(QUrl::fromLocalFile(files::holder(url)), this); });
        }
        if (url.scheme() == u"trash") m->addSeparator(), m->addAction(tr("Empty Recycle Bin"), this, [this] { files::emptyTrash(this); })->setEnabled(sorted->rowCount());
        m->addSeparator();
        m->addAction(tr("Properties"), this, [this] { files::properties({files::zipped(url) && QFileInfo(url.path()).isFile() ? QUrl::fromLocalFile(url.path()) : url}, this); });
    }
    showMenu(m, this, mapFromGlobal(at));
}

void Explorer::rename() {
    if (files() && view()->currentIndex().isValid() && !selected().isEmpty()) view()->edit(view()->currentIndex().siblingAtColumn(0));
}

void Explorer::made(const QUrl &u) {
    const auto i = find(u);
    if (!i.isValid()) return void(pending = u);
    pending.clear();
    view()->setCurrentIndex(i);
    view()->scrollTo(i);
    QTimer::singleShot(0, this, &Explorer::rename);
}

void Explorer::choose(QList<QUrl> l) {
    fresh.clear();
    if (l.isEmpty() || searching || l.first().adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash) != url) return;
    QItemSelection s;
    for (const auto &u : l) {
        const auto i = find(u);
        if (!i.isValid()) return void(fresh = std::move(l));
        s.select(i, i.siblingAtColumn(shelf->columnCount() - 1));
    }
    view()->selectionModel()->setCurrentIndex(s.first().topLeft(), QItemSelectionModel::NoUpdate);
    view()->selectionModel()->select(s, QItemSelectionModel::ClearAndSelect);
    view()->scrollTo(s.first().topLeft());
}

void Explorer::details() {
    if (choice) {
        const auto l = selected();
        if (l.size() == 1 && l.first().isDir() == (choice->kind == Choice::Folder)) name->setText(l.first().name());
        else if (l.size() > 1) {
            QStringList n;
            for (const auto &i : l) n << u'"' + i.name() + u'"';
            name->setText(n.join(u' '));
        } else if (choice->kind == Choice::Folder && l.isEmpty()) name->setText(files::label(url));
        return;
    }
    auto *f = static_cast<Foot *>(foot);
    f->facts.clear();
    const auto when = [](const QDateTime &t) { return brief(t); };
    if (!files()) {
        const auto *t = tiles->current();
        f->picture = look::pixmap(t ? t->icon : files::iconFor(url), 48, this);
        f->title = t ? t->title : url.scheme() == u"computer" ? QSysInfo::machineHostName().toUpper() : files::label(url);
        f->kind = t ? t->note : url.scheme() == u"computer" ? tr("Workgroup: WORKGROUP") : QString();
        if (!t && url.scheme() == u"computer") {
            static const auto facts = [] {
                QString cpu;
                QFile c(QStringLiteral("/proc/cpuinfo")), m(QStringLiteral("/proc/meminfo"));
                if (c.open(QIODevice::ReadOnly)) for (const auto &l : QString::fromUtf8(c.read(4096)).split(u'\n')) if (l.startsWith(u"model name")) { cpu = l.section(u':', 1).trimmed(); break; }
                qint64 kb = 0;
                if (m.open(QIODevice::ReadOnly)) kb = QString::fromUtf8(m.readLine()).section(u':', 1).trimmed().section(u' ', 0, 0).toLongLong();
                return QList<QPair<QString, QString>>{{tr("Processor:"), cpu}, {tr("Memory:"), files::bytes(kb * 1024)}};
            }();
            f->facts = facts;
        }
        return f->update();
    }
    const auto l = selected();
    if (l.isEmpty()) {
        f->picture = look::pixmap(files::iconFor(url), 48, this);
        const int n = shelf->count();
        f->title = n == 1 ? tr("1 item") : tr("%1 items").arg(QLocale().toString(n));
        f->kind.clear();
    } else if (l.size() == 1) {
        const auto &i = l.first();
        const auto x = view()->selectionModel()->currentIndex().siblingAtColumn(0);
        const QIcon icon = i.isDir() ? files::iconFor(i.url()) : x.isValid() ? x.data(Qt::DecorationRole).value<QIcon>() : look::icon(i.iconName());
        f->picture = look::pixmap(icon.isNull() ? look::icon(i.iconName()) : icon, 48, this);
        f->title = files::title(i), f->kind = files::type(i);
        if (url.scheme() == u"trash") {
            f->facts << qMakePair(tr("Original location:"), files::origin(i)) << qMakePair(tr("Date deleted:"), when(files::buried(i)));
            if (!i.isDir()) f->facts << qMakePair(tr("Size:"), files::bytes(qint64(i.size())));
            return f->update();
        }
        f->facts << qMakePair(tr("Date modified:"), when(i.time(KFileItem::ModificationTime)));
        if (!i.isDir()) f->facts << qMakePair(tr("Size:"), files::bytes(qint64(i.size())));
        if (i.time(KFileItem::CreationTime).isValid()) f->facts << qMakePair(tr("Date created:"), when(i.time(KFileItem::CreationTime)));
        f->facts = tags::facts(i) + f->facts;
    } else {
        f->picture = look::pixmap(look::icon(QStringLiteral("edit-copy")), 48, this);
        f->title = tr("%1 items selected").arg(QLocale().toString(l.size()));
        f->kind.clear();
        qint64 n = 0;
        QDateTime a, b;
        for (const auto &i : l) {
            if (!i.isDir()) n += qint64(i.size());
            const auto t = i.time(KFileItem::ModificationTime);
            if (!a.isValid() || t < a) a = t;
            if (!b.isValid() || t > b) b = t;
        }
        f->facts << qMakePair(tr("Date modified:"), a == b ? when(a) : when(a) + QStringLiteral(" - ") + when(b));
        if (std::ranges::none_of(l, [](const KFileItem &i) { return i.isDir(); })) f->facts << qMakePair(tr("Size:"), files::bytes(n));
    }
    f->update();
}

void Explorer::preview() {
    if (side->isHidden()) return;
    const auto l = selected();
    sideText->hide(), sidePicture->show();
    sidePicture->setPixmap({});
    if (l.size() != 1) return sidePicture->setText(l.isEmpty() ? tr("Select a file to preview.") : tr("%1 items selected.").arg(l.size()));
    const KFileItem i = l.first();
    sidePicture->setText(tr("No preview available."));
    if (i.mimetype().startsWith(u"text/") || QMimeDatabase().mimeTypeForName(i.mimetype()).inherits(QStringLiteral("text/plain"))) {
        QFile f(i.localPath());
        if (!f.open(QIODevice::ReadOnly)) return;
        sideText->setPlainText(QString::fromUtf8(f.read(65536)));
        return sidePicture->hide(), sideText->show();
    }
    if (i.isDir()) return;
    auto *job = new KIO::PreviewJob({i}, side->size() - QSize(24, 24));
    job->setScaleType(KIO::PreviewJob::Scaled);
    connect(job, &KIO::PreviewJob::gotPreview, sidePicture, [this, i](const KFileItem &, const QPixmap &p) { if (const auto n = selected(); n.size() == 1 && n.first().url() == i.url()) sidePicture->setPixmap(p); });
}

Explorer::~Explorer() { lister->disconnect(this); }

void Explorer::busy(bool on) {
    auto *a = strip->address;
    if (on) return a->progress = .02, spin.start();
    if (!spin.isActive()) return void(a->progress = -1);
    spin.stop();
    a->progress = 1, a->update();
    QTimer::singleShot(260, this, [=, this] { if (!spin.isActive()) a->progress = -1, a->update(); });
}

void Explorer::level() { empty->setGeometry(0, searching ? 18 : library->isVisibleTo(listPage) ? 130 : 60, listPage->width(), 40); }

void Explorer::finish() {
    const bool rows = mode == Details;
    if (mode == Details || mode == Content) results->end(results->rows.isEmpty() ? rows ? 3 : 1 : 0, rows ? 2 : 1);
}

void Explorer::search(const QString &text, bool deep) {
    if (hunt) *hunt = true;
    if (url.scheme() == u"control") {
        if (text.isEmpty()) return place(url);
        QList<Tiles::Tile> l;
        const auto words = text.split(u' ', Qt::SkipEmptyParts);
        for (const auto &c : controlPages())
            if (const QString all = tr(c.name) + u' ' + tr(c.words); std::ranges::all_of(words, [&](const QString &x) { return all.contains(x, Qt::CaseInsensitive); })) l << Tiles::Tile{.title = tr(c.name), .icon = look::icon(QLatin1String(c.icon)), .open = [id = QString::fromLatin1(c.id)] { ::control(id); }};
        auto *t = new Tiles;
        t->singleClick = true;
        t->set({{QString(), l}});
        stack->addWidget(t);
        stack->setCurrentWidget(t);
        if (control) control->deleteLater();
        control = t;
        return;
    }
    if (!url.isLocalFile() && url.scheme() != u"computer" && url.scheme() != u"libraries") return sorted->setFilterFixedString(text), empty->setText(text.isEmpty() ? tr("This folder is empty.") : tr("No items match your search.")), empty->setVisible(!sorted->rowCount()), footer.start();
    if (text.isEmpty() && !searching) return;
    if (text.isEmpty() && at > 0 && back[at].scheme() == u"search") {
        back.resize(at--);
        return place(back[at], !strip->search->hasFocus());
    }
    const auto query = seek::read(text);
    if (!text.isEmpty() && !query.ready) return;
    const QUrl in = searching ? seek::where(hunting) : url;
    hunting = seek::url(in, text, deep);
    if (at >= 0 && back[at].scheme() == u"search") back[at] = hunting;
    else back.resize(at + 1), back << hunting, ++at;
    const bool was = std::exchange(searching, true);
    results->clear(), results->in = in, results->deep = deep || files::option("Contents");
    list->setProperty("find", query.words), tree->setProperty("find", query.words);
    strip->address->set(hunting), strip->update();
    if (!choice) setWindowTitle((text.isEmpty() ? QString() : text + QStringLiteral(" - ")) + files::label(hunting) + QChar(0x200b)), setWindowIcon(files::iconFor(hunting));
    stack->setCurrentWidget(listPage);
    library->hide(), empty->hide();
    shelf->only.clear();
    if (!was || shelf->source != results || arranged != Shelf::None) {
        arranged = Shelf::None;
        shelf->over(results), shelf->group(Shelf::None, Qt::AscendingOrder);
        columns(Sorted::Found), tree->header()->setSortIndicator(-1, Qt::AscendingOrder), setMode(Content, false), commands();
    }
    level();
    if (text.isEmpty()) return busy(false), empty->setText(tr("To begin, type in the search box.")), empty->show(), strip->search->setFocus(), footer.start();
    fetch(hunting, [this] {
        empty->setText(tr("No items match your search."));
        empty->setVisible(results->rows.isEmpty());
        finish();
    });
}

void Explorer::fetch(const QUrl &u, std::function<void()> done) {
    hunt = std::make_shared<std::atomic_bool>(false);
    spin.setProperty("over", false);
    busy(true);
    auto *w = new QFutureWatcher<QList<seek::Hit>>(this);
    auto stop = hunt;
    connect(w, &QFutureWatcher<QList<seek::Hit>>::resultReadyAt, this, [=, this](int n) {
        if (*stop) return;
        results->add(w->resultAt(n));
        if (mode == Details || !searching) results->sort(tree->header()->sortIndicatorSection(), tree->header()->sortIndicatorOrder());
        portraits(), footer.start();
    });
    connect(w, &QFutureWatcher<QList<seek::Hit>>::finished, this, [=, this] {
        w->deleteLater();
        if (*stop) return;
        busy(false);
        spin.setProperty("over", true);
        done(), footer.start();
    });
    w->setFuture(seek::run(u, stop));
}

void Explorer::portraits() {
    const int s = Cell::iconSize(mode);
    if (!flat() || s < 32 || files::option("NoThumbs")) return;
    const auto l = results->blank(s);
    if (l.isEmpty()) return;
    auto *job = KIO::filePreview(l, QSize(s, s));
    job->setDevicePixelRatio(devicePixelRatioF());
    connect(job, &KIO::PreviewJob::gotPreview, results, [this](const KFileItem &i, const QPixmap &p) { results->picture(i.url(), p); });
}

void Explorer::again(int id) {
    const QString text = strip->search->text().trimmed();
    results->hot = 0;
    view()->viewport()->unsetCursor();
    if (id == 1) go(seek::url(QUrl(QStringLiteral("libraries:/")), text));
    if (id == 2) go(seek::url(QUrl(QStringLiteral("computer:/")), text));
    if (id == 3) {
        auto *e = new Explorer({});
        e->choose(Choice{.kind = Choice::Folder, .title = tr("Choose Search Location"), .done = [text, w = QPointer(this)](const QList<QUrl> &l, int) { if (w && !l.isEmpty()) w->go(seek::url(l.first(), text)); }, .anywhere = true});
        e->go(QUrl(QStringLiteral("computer:/")));
        present(e, "heptane-explorer");
    }
    if (id == 4) QProcess::startDetached(QStringLiteral("firefox"), {QStringLiteral("--search"), text});
    if (id == 5) search(text, true);
}

void Explorer::saveSearch() {
    const QString dir = QDir::homePath() + QStringLiteral("/Searches"), text = strip->search->text().trimmed();
    QDir().mkpath(dir);
    auto *e = new Explorer({});
    e->choose(Choice{.kind = Choice::Save, .title = tr("Save As"), .name = QString(text).remove(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]"))).trimmed(), .filters = {{tr("Saved Search"), {QStringLiteral("*.search-ms")}, {}}}, .done = [u = hunting](const QList<QUrl> &l, int) {
        if (l.isEmpty()) return;
        seek::save(l.first().toLocalFile(), u);
        auto g = settings("Explorer");
        auto f = g.readEntry("Favorites", QStringList());
        if (!f.contains(l.first().toString())) f << l.first().toString();
        g.writeEntry("Favorites", f), g.sync();
        for (auto *w : QApplication::topLevelWidgets()) if (auto *x = qobject_cast<Explorer *>(w)) x->nav->fill();
    }});
    e->go(QUrl::fromLocalFile(dir));
    present(e, "heptane-explorer");
}

void Explorer::paintEvent(QPaintEvent *) {
    QPainter p(this);
    const QRect s(0, 0, width(), StripHeight);
    const auto g = look::Glass::load();
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.fillRect(rect(), Qt::transparent);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    if (!g.transparent) p.fillRect(s, g.flat(isActiveWindow() ? 0 : .09));
    else if (!isActiveWindow()) p.fillRect(s, QColor(255, 255, 255, g.dark ? 10 : 46));
    p.fillRect(0, StripHeight - 1, width(), 1, QColor(22, 28, 38, 130));
    p.fillRect(QRect(0, StripHeight, width(), height()), look::tone(0xf0f0f0));
}

void Explorer::showEvent(QShowEvent *e) {
    QWidget::showEvent(e);
    windowHandle()->installEventFilter(this);
    frost(this, QRect(0, 0, width(), StripHeight));
}

void Explorer::resizeEvent(QResizeEvent *) {
    if (isVisible()) frost(this, QRect(0, 0, width(), StripHeight));
    level();
}

bool Explorer::event(QEvent *e) {
    if (e->type() == QEvent::WindowActivate || e->type() == QEvent::WindowDeactivate) update();
    return QWidget::event(e);
}

void Explorer::mousePressEvent(QMouseEvent *e) {
    if (e->button() == Qt::BackButton) return strip->step(-1);
    if (e->button() == Qt::ForwardButton) return strip->step(1);
    if (e->button() == Qt::LeftButton && e->position().y() < StripHeight) windowHandle()->startSystemMove();
    if (auto *w = Windows::self()->active(); w && e->button() == Qt::RightButton && e->position().y() < StripHeight) showMenu(windowMenu(w, true, this), this, e->position().toPoint());
}

bool Explorer::eventFilter(QObject *o, QEvent *e) {
    if (o == menu) {
        if (e->type() == QEvent::FocusOut) fold();
        return false;
    }
    if (o == windowHandle()) {
        const auto *k = e->type() == QEvent::KeyPress || e->type() == QEvent::KeyRelease || e->type() == QEvent::ShortcutOverride ? static_cast<QKeyEvent *>(e) : nullptr;
        if (e->type() == QEvent::MouseButtonPress || (k && e->type() != QEvent::KeyRelease)) alone = k && k->key() == Qt::Key_Alt && !choice;
        if (k && !choice && menu->isHidden()) {
            if (e->type() == QEvent::KeyRelease && k->key() == Qt::Key_Alt && std::exchange(alone, false)) {
                menu->show();
                QTimer::singleShot(0, this, [this] {
                    QKeyEvent down(QEvent::ShortcutOverride, Qt::Key_Alt, Qt::NoModifier), up(QEvent::KeyRelease, Qt::Key_Alt, Qt::AltModifier);
                    QCoreApplication::sendEvent(this, &down), QCoreApplication::sendEvent(this, &up);
                });
            }
            if (e->type() == QEvent::KeyPress && k->modifiers() == Qt::AltModifier)
                for (auto *a : menu->actions()) if (a->text().contains(u'&' + QKeySequence(k->key()).toString())) return menu->show(), menu->setActiveAction(a), true;
        }
        return false;
    }
    auto *v = view();
    if (o == v && v->hasFocus() && e->type() == QEvent::KeyPress) {
        static const QList<int> arrows{Qt::Key_Up, Qt::Key_Down, Qt::Key_Left, Qt::Key_Right};
        if (auto *k = static_cast<QKeyEvent *>(e); arrows.contains(k->key()) && !(k->modifiers() & ~Qt::KeypadModifier) && !v->selectionModel()->hasSelection())
            for (int r = 0; r < shelf->rowCount(); ++r) if (const auto x = shelf->index(r, 0); x.flags() & Qt::ItemIsSelectable) return v->setCurrentIndex(x), true;
        const auto *k = static_cast<QKeyEvent *>(e);
        if (!k->text().isEmpty() && k->text()[0].isPrint() && k->key() != Qt::Key_Space && !(k->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) && files::option("TypeSearch")) return strip->search->setFocus(), strip->search->insert(k->text()), true;
        if ((k->key() != Qt::Key_Return && k->key() != Qt::Key_Enter) || k->modifiers() & ~Qt::KeypadModifier || selected().isEmpty()) return false;
        openItems(selected());
        return true;
    }
    if (o != v->viewport()) return false;
    switch (e->type()) {
    case QEvent::Resize:
        if (mode == Content && static_cast<QResizeEvent *>(e)->size().width() != static_cast<QResizeEvent *>(e)->oldSize().width()) QMetaObject::invokeMethod(list, &QListView::doItemsLayout, Qt::QueuedConnection);
        return false;
    case QEvent::Wheel: {
        auto *w = static_cast<QWheelEvent *>(e);
        if (!(w->modifiers() & Qt::ControlModifier)) return false;
        setMode(Mode(std::clamp(mode + (w->angleDelta().y() > 0 ? -1 : 1), 0, 7)));
        return true;
    }
    case QEvent::ToolTip: {
        const auto i = item(v->indexAt(static_cast<QHelpEvent *>(e)->pos()));
        if (i.isNull() || !files::option("Tips", true)) QToolTip::hideText();
        else QToolTip::showText(static_cast<QHelpEvent *>(e)->globalPos(), files::tip(i), v->viewport());
        return true;
    }
    case QEvent::Leave:
        if (hotHead.isValid()) hotHead = QModelIndex(), v->viewport()->update();
        return false;
    case QEvent::MouseButtonDblClick:
        if (const int g = v->indexAt(static_cast<QMouseEvent *>(e)->position().toPoint()).data(Shelf::Head).toInt()) return shelf->fold(g - 1), true;
        return false;
    case QEvent::MouseButtonRelease:
        if (searching && results->hot) return again(results->hot), true;
        return false;
    case QEvent::MouseMove:
        if (auto *m = static_cast<QMouseEvent *>(e); m->buttons() == Qt::RightButton) {
            if (grip.isNull() || (m->position().toPoint() - grip).manhattanLength() < QApplication::startDragDistance()) return true;
            const auto i = item(v->indexAt(grip));
            grip = {};
            if (const auto l = v->selectionModel()->selectedIndexes(); !i.isNull() && !l.isEmpty()) files::pull(v->viewport(), v->model()->mimeData(l), look::pixmap(look::icon(i.iconName()), 48, this));
            return true;
        }
        if (shelf->grouped()) {
            const auto x = v->indexAt(static_cast<QMouseEvent *>(e)->position().toPoint()).siblingAtColumn(0);
            const QPersistentModelIndex on = x.data(Shelf::Head).isValid() ? x : QModelIndex();
            if (on.isValid() || on != hotHead) hotHead = on, v->viewport()->update();
        }
        if (searching) {
            const QPoint q = static_cast<QMouseEvent *>(e)->position().toPoint();
            const auto x = v->indexAt(q);
            int on = 0;
            if (const int t = x.data(Hits::Tail).toInt(); t > 0) for (const auto &a : results->again({0, v->visualRect(x).top(), v->viewport()->width(), v->visualRect(x).height()}, t, QFontMetrics(look::font()))) if (a.id && a.r.contains(q)) on = a.id;
            if (on != results->hot) results->hot = on, v->viewport()->setCursor(on ? Qt::PointingHandCursor : Qt::ArrowCursor), v->viewport()->update();
            if (on) return true;
        }
        if (const bool hand = Cell::link && v->indexAt(static_cast<QMouseEvent *>(e)->position().toPoint()).isValid(); hand != (v->viewport()->cursor().shape() == Qt::PointingHandCursor)) v->viewport()->setCursor(hand ? Qt::PointingHandCursor : Qt::ArrowCursor);
        return false;
    case QEvent::MouseButtonPress:
        if (auto *m = static_cast<QMouseEvent *>(e); m->button() == Qt::RightButton) grip = item(v->indexAt(m->position().toPoint())).isNull() ? QPoint() : m->position().toPoint();
        if (const int g = v->indexAt(static_cast<QMouseEvent *>(e)->position().toPoint()).data(Shelf::Head).toInt()) return press(static_cast<QMouseEvent *>(e), g - 1), true;
        if (auto *m = static_cast<QMouseEvent *>(e); Cell::ticks && m->button() == Qt::LeftButton)
            if (const auto x = v->indexAt(m->position().toPoint()).siblingAtColumn(0); x.isValid() && static_cast<Cell *>(v->itemDelegate())->box(v->visualRect(x)).adjusted(-3, -3, 3, 3).contains(m->position().toPoint())) {
                v->selectionModel()->setCurrentIndex(x, QItemSelectionModel::NoUpdate);
                return v->selectionModel()->select(x, QItemSelectionModel::Toggle | QItemSelectionModel::Rows), true;
            }
        if (auto *m = static_cast<QMouseEvent *>(e); m->button() == Qt::BackButton || m->button() == Qt::ForwardButton) return strip->step(m->button() == Qt::BackButton ? -1 : 1), true;
        return false;
    case QEvent::DragEnter:
    case QEvent::DragMove: {
        auto *d = static_cast<QDragMoveEvent *>(e);
        if (!d->mimeData()->hasUrls()) return true;
        const auto i = item(v->indexAt(d->position().toPoint()));
        const QUrl to = i.isNull() ? url : i.isDir() ? i.url() : files::zip(i) ? files::zipped(i.localPath()) : url;
        if (!files::takes(to) && to.scheme() != u"trash") return d->ignore(), true;
        d->setDropAction(files::guess(d->mimeData()->urls(), to, d->modifiers()));
        d->accept();
        return true;
    }
    case QEvent::Drop: {
        auto *d = static_cast<QDropEvent *>(e);
        const auto urls = d->mimeData()->urls();
        const auto i = item(v->indexAt(d->position().toPoint()));
        const QUrl to = i.isNull() ? url : i.isDir() ? i.url() : files::zip(i) ? files::zipped(i.localPath()) : url;
        d->accept();
        if (d->mimeData()->hasFormat(QLatin1String(files::RightDrag)) && !urls.contains(to)) return files::dropMenu(urls, to, this, v->viewport()->mapTo(this, d->position().toPoint()), [this](const auto &l) { choose(l); }), true;
        if (urls.contains(to) || (to == url && !urls.isEmpty() && urls.first().adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash) == url && !(d->modifiers() & Qt::ControlModifier))) return true;
        files::transfer(urls, to, files::guess(urls, to, d->modifiers()), this, [this](const auto &l) { choose(l); });
        return true;
    }
    default: return false;
    }
}

void Explorer::press(QMouseEvent *e, int g) {
    if (e->button() == Qt::LeftButton && e->position().x() < Fold) return shelf->fold(g);
    if (e->button() != Qt::LeftButton && e->button() != Qt::RightButton) return;
    view()->setFocus();
    view()->selectionModel()->select(shelf->items(g), e->modifiers() & Qt::ControlModifier ? QItemSelectionModel::Select : QItemSelectionModel::ClearAndSelect);
}

static QPointer<Explorer> spare;

void explore(const QUrl &u, const QList<QUrl> &pick) {
    static const auto warm = [] { QTimer::singleShot(1500, qApp, [] { if (!spare) spare = new Explorer({}); }); };
    Explorer *e = spare ? spare.data() : new Explorer({});
    spare = nullptr;
    look::remember(e, QStringLiteral("explorer"), {880, 560}, true);
    e->go(u.isEmpty() ? QUrl(QStringLiteral("libraries:/")) : u);
    if (!pick.isEmpty()) e->choose(pick);
    present(e, u.scheme() == u"control" ? "heptane-control" : "heptane-explorer");
    warm();
}

void control(const QString &id) {
    if (controlDialog(id)) return;
    const QString page = controlTitle(id) == controlTitle({}) ? QString() : id;
    for (auto *w : QApplication::topLevelWidgets())
        if (auto *e = qobject_cast<Explorer *>(w); e && e->isVisible() && e->url.scheme() == u"control" && e->isActiveWindow()) return e->go(QUrl(QStringLiteral("control:/") + page));
    explore(QUrl(QStringLiteral("control:/") + page));
}
