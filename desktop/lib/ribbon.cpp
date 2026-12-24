#include "ribbon.h"
#include <QtDBus>

using namespace look;

static void face(QPainter *p, const QRect &r, bool hot, bool down, bool on) {
    if (down) panel(p, r, 2.5, halves(r, 0xffcfe2f6, 0xffbdd7f2, 0xffaacbee, 0xffc4def8), 0xff7a9fca, 0x50597ea8);
    else if (on) panel(p, r, 2.5, halves(r, 0xffdfedfc, 0xffcde2f9, 0xffbcd8f6, 0xffd4e9fe), 0xff86aed9, hot ? 0xd0ffffff : 0x90ffffff);
    else if (hot) panel(p, r, 2.5, halves(r, 0xfffafdff, 0xffedf5fd, 0xffdcebfb, 0xffe6f3fe), 0xffa3c3e6, 0xe0ffffff);
}

static void ground(QPainter *p, const QRect &r) {
    p->fillRect(r, vertical(r, {{0, 0xfffbfdff}, {.45, 0xffeef4fc}, {1, 0xffdce7f5}}));
}

static QString plain(QString t) { return t.remove(u'&'); }

RibbonButton::RibbonButton(QAction *a, Size s, bool split) : act(a), kind(s), split(split) {
    setMouseTracking(true);
    setFocusPolicy(Qt::NoFocus);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(a, &QAction::changed, this, &RibbonButton::sync);
    connect(this, &QAbstractButton::clicked, act, &QAction::trigger);
    sync();
}

void RibbonButton::sync() {
    setEnabled(act->isEnabled());
    const auto key = act->shortcut().toString(QKeySequence::NativeText);
    const auto tip = plain(act->toolTip()).replace(u'\n', u' ').remove(QStringLiteral("..."));
    setToolTip(key.isEmpty() ? tip : tip + QStringLiteral(" (%1)").arg(key));
    updateGeometry();
    update();
}

QSize RibbonButton::sizeHint() const {
    const QFontMetrics fm(look::font());
    const auto lines = plain(act->text()).split(u'\n');
    if (kind == Tiny) return {opens() ? 34 : 23, 22};
    if (kind == Small) return {(act->icon().isNull() && !art ? 8 : 25) + fm.horizontalAdvance(lines[0]) + (opens() ? 15 : 5), 22};
    int w = 0;
    for (const auto &l : lines) w = std::max(w, fm.horizontalAdvance(l));
    return {std::max(42, w + 10 + (lines.size() > 1 && opens() ? 9 : 0)), 66};
}

QRect RibbonButton::arrowPart() const {
    if (!split) return opens() ? rect() : QRect();
    return kind == Large ? rect().adjusted(0, 38, 0, 0) : rect().adjusted(width() - 13, 0, 0, 0);
}

void RibbonButton::paintEvent(QPaintEvent *) {
    QPainter p(this);
    const bool on = isEnabled(), hover = on && underMouse(), menu = opens();
    const QRect r = rect(), low_ = arrowPart();
    if (split && (hover || isDown())) {
        face(&p, r, true, false, false);
        p.save();
        p.setClipRect(low ? low_ : r.adjusted(0, 0, kind == Large ? 0 : -low_.width(), kind == Large ? -low_.height() : 0));
        face(&p, r, true, isDown(), act->isChecked() || !isDown());
        p.restore();
        p.setPen(QColor(0xa3c3e6));
        kind == Large ? p.drawLine(1, low_.top(), r.right() - 1, low_.top()) : p.drawLine(low_.left(), 1, low_.left(), r.bottom() - 1);
    } else face(&p, r, hover, isDown() && (hover || menu), act->isChecked());

    const QRect spot = kind == Large ? QRect((width() - 32) / 2, 4, 32, 32) : kind == Small ? QRect(4, 3, 16, 16) : QRect(3, 3, 16, 16);
    if (art) p.save(), p.setOpacity(on ? 1 : .4), art(&p, spot), p.restore();
    else act->icon().paint(&p, spot, Qt::AlignCenter, on ? QIcon::Normal : QIcon::Disabled);
    const QColor ink(on ? 0x1e395b : 0x8d9aab);
    p.setPen(ink);
    const auto lines = plain(act->text()).split(u'\n');
    const QFontMetrics fm(font());
    if (kind == Small) {
        const bool bare = act->icon().isNull() && !art;
        p.drawText(r.adjusted(bare ? 4 : 23, 0, 0, -1), Qt::AlignVCenter | Qt::AlignLeft, lines[0]);
    } else if (kind == Large) {
        const int more = lines.size() > 1 && menu ? 9 : 0;
        for (int i = 0; i < lines.size(); ++i) p.drawText(QRect(0, 37 + i * 13, width() - (i ? more : 0), 14), Qt::AlignCenter, lines[i]);
        if (menu) arrow(&p, lines.size() > 1 ? QPointF((width() + fm.horizontalAdvance(lines[1])) / 2.0 + 1, 58) : QPointF(width() / 2.0, 58), 6, Qt::DownArrow, ink);
    }
    if (menu && kind != Large) arrow(&p, {width() - 7.5, 11.5}, 6, Qt::DownArrow, ink);
}

void RibbonButton::mouseMoveEvent(QMouseEvent *e) {
    if (const bool was = std::exchange(low, split && arrowPart().contains(e->pos())); was != low) update();
    if (e->buttons()) QAbstractButton::mouseMoveEvent(e);
}

void RibbonButton::leaveEvent(QEvent *) { low = false, update(); }

void RibbonButton::mousePressEvent(QMouseEvent *e) {
    if (!opens() || !arrowPart().contains(e->pos())) return QAbstractButton::mousePressEvent(e);
    if (e->button() != Qt::LeftButton) return;
    setDown(true);
    if (drop) return drop();
    connect(act->menu(), &QMenu::aboutToHide, this, [this] { setDown(false), update(); }, Qt::SingleShotConnection);
    act->menu()->popup(mapToGlobal(QPoint(0, height())));
}

Gallery::Gallery(int columns, QSize cell, const QStringList &names, Draw draw, QWidget *parent) : QWidget(parent), columns(columns), cell(cell), names(names), draw(std::move(draw)) {
    setMouseTracking(true);
    setFixedSize(sizeHint());
}

int Gallery::at(QPointF p) const {
    const int i = int(p.y()) / cell.height() * columns + int(p.x()) / cell.width();
    return rect().contains(p.toPoint()) && int(p.x()) / cell.width() < columns && i < names.size() ? i : -1;
}

bool Gallery::event(QEvent *e) {
    switch (e->type()) {
    case QEvent::MouseMove: hot = at(static_cast<QMouseEvent *>(e)->position()), update(); break;
    case QEvent::Leave: hot = -1, update(); break;
    case QEvent::MouseButtonPress: return true;
    case QEvent::MouseButtonRelease:
        if (const int i = at(static_cast<QMouseEvent *>(e)->position()); i >= 0) emit picked(i);
        return true;
    case QEvent::ToolTip: {
        auto *h = static_cast<QHelpEvent *>(e);
        const int i = at(h->pos());
        i < 0 ? QToolTip::hideText() : QToolTip::showText(h->globalPos(), names[i], this);
        return true;
    }
    default:;
    }
    return QWidget::event(e);
}

void Gallery::paintEvent(QPaintEvent *e) {
    QPainter p(this);
    for (int i = 0; i < names.size(); ++i) {
        const QRect r(QPoint(i % columns * cell.width(), i / columns * cell.height()), cell);
        if (!r.intersects(e->rect())) continue;
        face(&p, r, i == hot, false, i == current);
        p.save(), draw(&p, r, i), p.restore();
    }
}

QMenu *Gallery::menu(Gallery *g, QWidget *parent, const QString &title) {
    auto *m = new QMenu(parent);
    if (!title.isEmpty()) m->addSection(title);
    auto *a = new QWidgetAction(m);
    a->setDefaultWidget(g);
    m->addAction(a);
    QObject::connect(g, &Gallery::picked, m, &QMenu::close);
    return m;
}

GalleryBox::GalleryBox(Gallery *g, int rows) : view(new QWidget(this)), inner(g), whole(new Gallery(g->columns, g->cell, g->names, g->draw)), more(Gallery::menu(whole, this)), rows(rows) {
    setMouseTracking(true);
    inner->setParent(view);
    view->setGeometry(2, 2, inner->width(), rows * inner->cell.height());
    setFixedSize(inner->width() + 19, view->height() + 4);
    for (auto *q : {inner, whole}) connect(q, &Gallery::picked, this, &GalleryBox::picked);
}

void GalleryBox::setCurrent(int i) {
    inner->setCurrent(i), whole->setCurrent(i);
    if (i >= 0) if (const int r = i / inner->columns; r < top || r >= top + rows) top = std::max(0, r - rows + 1), roll(0);
}

void GalleryBox::roll(int by) {
    top = std::clamp(top + by, 0, std::max(0, inner->height() / inner->cell.height() - rows));
    inner->move(0, -top * inner->cell.height());
}

void GalleryBox::paintEvent(QPaintEvent *) {
    QPainter p(this);
    panel(&p, rect(), 2, QColor(0xfcfdfe), 0xffb6cbe3);
    const int x = width() - 17, h = height();
    for (int i = 0; i < 3; ++i) {
        const QRect b(x, i * h / 3, 17, (i + 1) * h / 3 - i * h / 3 + (i < 2));
        panel(&p, b, 1.5, vertical(b, {{0, 0xfff6fafe}, {1, 0xffdfeaf7}}), 0xffb6cbe3);
        if (hot == i) face(&p, b, true, false, false);
        const QPointF c(x + 8.5, b.center().y() + 1);
        arrow(&p, i == 2 ? c + QPointF(0, 1) : c, 6, i ? Qt::DownArrow : Qt::UpArrow, QColor(0x4a6184));
        if (i == 2) p.fillRect(QRectF(c.x() - 3, c.y() - 3.5, 6, 1), QColor(0x4a6184));
    }
}

void GalleryBox::mouseMoveEvent(QMouseEvent *e) { hot = part(e->position()), update(); }

void GalleryBox::mousePressEvent(QMouseEvent *e) {
    const int i = part(e->position());
    if (i == 2) more->popup(mapToGlobal(QPoint(0, 0)));
    else if (i >= 0) roll(i ? 1 : -1);
}

AppMenu::AppMenu(const QList<AppItem> &items, const QString &title, QWidget *parent) : QWidget(parent, Qt::Popup), items(items), title(title) {
    setMouseTracking(true);
    setAttribute(Qt::WA_NoMouseReplay);
    resize(506, row(int(items.size()) - 1).bottom() + 5);
}

QRect AppMenu::row(int i) const {
    int y = 3;
    for (int k = 0; k < i; ++k) y += items[k].line ? 41 : 38;
    return {3, y, 214, 38};
}

QRect AppMenu::side(int i) const {
    if (open_ >= 0) return {221, 32 + i * 46, 281, 45};
    return {221, 32 + i * 23, 281, 23};
}

void AppMenu::showEvent(QShowEvent *) {
    files = recent ? recent() : QStringList();
    hot = over = open_ = -1;
}

void AppMenu::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.fillRect(rect(), QColor(0xfdfeff));
    p.fillRect(QRect(219, 1, width() - 220, height() - 2), QColor(0xf1f5fb));
    p.fillRect(QRect(219, 1, 1, height() - 2), QColor(0xd3deec));
    p.setPen(QColor(0x8fa7c4));
    p.drawRect(rect().adjusted(0, 0, -1, -1));
    const QColor ink(0x1e395b);
    auto dim = [&](const QAction *a) { return a->isEnabled() ? ink : QColor(0x9aa7b8); };
    for (int i = 0; i < items.size(); ++i) {
        const auto &t = items[i];
        const QRect r = row(i);
        if ((i == hot || i == open_) && t.act->isEnabled()) face(&p, r, true, false, i == open_);
        t.act->icon().paint(&p, r.adjusted(4, 3, 0, 0).topLeft().x(), r.top() + 3, 32, 32, Qt::AlignCenter, t.act->isEnabled() ? QIcon::Normal : QIcon::Disabled);
        p.setPen(dim(t.act));
        p.drawText(r.adjusted(43, 0, 0, 0), Qt::AlignVCenter | Qt::TextShowMnemonic, t.act->text());
        if (!t.more.isEmpty()) arrow(&p, QPointF(r.right() - 9, r.center().y() + 1), 8, Qt::RightArrow, dim(t.act));
        if (t.line) p.fillRect(QRect(r.left() + 40, r.bottom() + 2, r.width() - 42, 1), QColor(0xd3deec));
    }
    p.setPen(ink);
    p.setFont(look::font(9, QFont::DemiBold));
    p.drawText(QRect(228, 4, 270, 22), Qt::AlignVCenter, open_ < 0 ? title : items[open_].head);
    p.fillRect(QRect(224, 27, 276, 1), QColor(0xd3deec));
    p.setFont(look::font());
    if (open_ < 0) {
        const QFontMetrics fm(font());
        for (int i = 0; i < files.size(); ++i) {
            const QRect r = side(i);
            if (i == over) face(&p, r, true, false, false);
            p.setPen(ink);
            const QString key = QString::number(i + 1);
            p.drawText(r.adjusted(7, 0, 0, 0), Qt::AlignVCenter, key);
            if (i < 9) p.drawLine(r.left() + 7, r.top() + 18, r.left() + 6 + fm.horizontalAdvance(key), r.top() + 18);
            p.drawText(r.adjusted(24, 0, -6, 0), Qt::AlignVCenter, fm.elidedText(QFileInfo(files[i]).fileName(), Qt::ElideMiddle, r.width() - 32));
        }
        return;
    }
    const auto &more = items[open_].more;
    for (int i = 0; i < more.size(); ++i) {
        const QRect r = side(i);
        if (i == over && more[i]->isEnabled()) face(&p, r, true, false, false);
        more[i]->icon().paint(&p, r.left() + 5, r.top() + 6, 32, 32);
        p.setPen(dim(more[i]));
        const bool note = !more[i]->statusTip().isEmpty();
        p.setFont(look::font(9, note ? QFont::DemiBold : QFont::Normal));
        p.drawText(QRect(r.left() + 44, r.top() + (note ? 3 : 0), r.width() - 48, note ? 15 : r.height()), Qt::AlignVCenter | Qt::TextShowMnemonic, more[i]->text());
        p.setFont(look::font(8));
        if (note) p.drawText(QRect(r.left() + 44, r.top() + 17, r.width() - 48, 29), Qt::TextWordWrap, more[i]->statusTip());
        p.setFont(look::font());
    }
}

void AppMenu::mouseMoveEvent(QMouseEvent *e) {
    int h = -1, o = -1;
    for (int i = 0; i < items.size(); ++i) if (row(i).contains(e->pos())) h = i;
    if (h >= 0) open_ = items[h].more.isEmpty() || !items[h].act->isEnabled() ? -1 : h;
    const int n = open_ < 0 ? int(files.size()) : int(items[open_].more.size());
    for (int i = 0; i < n; ++i) if (side(i).contains(e->pos())) o = i;
    if (h != hot || o != over) hot = h, over = o, update();
}

void AppMenu::run(QAction *a) {
    hide();
    QTimer::singleShot(0, a, &QAction::trigger);
}

void AppMenu::mouseReleaseEvent(QMouseEvent *e) {
    mouseMoveEvent(e);
    if (over >= 0 && open_ >= 0) return run(items[open_].more[over]);
    if (over >= 0) {
        const QString f = files[over];
        hide();
        return QTimer::singleShot(0, this, [this, f] { open(f); }), void();
    }
    if (hot >= 0 && items[hot].act->isEnabled()) run(items[hot].act);
}

void AppMenu::keyPressEvent(QKeyEvent *e) {
    const int n = int(items.size());
    if (e->key() == Qt::Key_Escape) hide();
    else if (e->key() == Qt::Key_Down) hot = (hot + 1) % n, open_ = items[hot].more.isEmpty() ? -1 : hot, update();
    else if (e->key() == Qt::Key_Up) hot = (hot + n - (hot < 0 ? 0 : 1)) % n, open_ = items[hot].more.isEmpty() ? -1 : hot, update();
    else if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && hot >= 0) run(items[hot].act);
    else if (const int d = e->text().toInt(); d > 0 && d <= files.size()) hide(), open(files[d - 1]);
    else for (const auto &t : items) if (const int k = int(t.act->text().indexOf(u'&')); k >= 0 && !e->text().isEmpty() && t.act->text().mid(k + 1, 1).compare(e->text(), Qt::CaseInsensitive) == 0) return run(t.act);
}

namespace {

class Group : public QWidget {
public:
    Group(const QString &name, const QIcon &icon, int rank, QWidget *parent) : QWidget(parent), name(name), rank(rank), body(new QWidget(this)), row(new QHBoxLayout(body)), act(new QAction(icon, name, this)), button(new RibbonButton(act)) {
        row->setContentsMargins(4, 3, 4, 0), row->setSpacing(1), row->setSizeConstraint(QLayout::SetMinimumSize);
        button->setParent(this);
        button->move(4, 3);
        button->hide();
        button->drop = [this] {
            auto *w = new QWidget(this, Qt::Popup);
            w->setAttribute(Qt::WA_DeleteOnClose);
            w->installEventFilter(this);
            body->setParent(w);
            body->move(1, 1);
            body->resize(body->sizeHint());
            w->setFixedSize(body->size() + QSize(2, 8));
            for (auto *b : body->findChildren<RibbonButton *>()) connect(b, &QAbstractButton::clicked, w, &QWidget::close);
            body->show();
            w->move(button->mapToGlobal(QPoint(0, button->height())));
            w->show();
        };
    }
    int full() const { return std::max(body->sizeHint().width(), QFontMetrics(look::font()).horizontalAdvance(name) + 12) + 2; }
    int least() const { return button->sizeHint().width() + 10; }
    void place(int x, int h, bool tight) {
        setGeometry(x, 0, tight ? least() : full(), h);
        if (body->parentWidget() == this) body->setVisible(!tight), body->setGeometry((width() - 2 - body->sizeHint().width()) / 2, 0, body->sizeHint().width(), 70);
        button->setVisible(tight);
        folded = tight;
    }
    const QString name;
    const int rank;
    QWidget *body;
    QHBoxLayout *row;

protected:
    bool eventFilter(QObject *o, QEvent *e) override {
        auto *w = static_cast<QWidget *>(o);
        if (e->type() == QEvent::Paint) {
            QPainter p(w);
            ground(&p, w->rect());
            p.setPen(QColor(0x8fa7c4));
            p.drawRect(w->rect().adjusted(0, 0, -1, -1));
        } else if (e->type() == QEvent::Close || e->type() == QEvent::Hide) {
            if (body->parentWidget() == w) body->setParent(this), body->setVisible(!folded);
            button->setDown(false);
        }
        return false;
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        const int x = width() - 2, h = height();
        p.fillRect(QRect(x, 3, 1, h - 8), vertical({0, 3, 1, qreal(h - 8)}, {{0, 0x30a9bdd4}, {.4, 0xffc3d2e4}, {1, 0xffb4c6db}}));
        p.fillRect(QRect(x + 1, 3, 1, h - 8), QColor(255, 255, 255, 190));
        if (folded) return;
        p.setPen(QColor(0x5c7191));
        p.drawText(QRect(0, h - 20, x, 15), Qt::AlignCenter, name);
    }

private:
    QAction *act;
    RibbonButton *button;
    bool folded = false;
};

class Page : public QWidget {
public:
    using QWidget::QWidget;
    QList<Group *> groups;
    void lay() {
        int need = 2;
        for (auto *g : groups) need += g->full();
        auto order = groups;
        std::ranges::stable_sort(order, {}, &Group::rank);
        QSet<Group *> tight;
        for (auto *g : order) if (need > width() && g->rank < 99) need -= g->full() - g->least(), tight << g;
        int x = 2;
        for (auto *g : groups) g->place(x, height(), tight.contains(g)), x += g->width();
    }

protected:
    void resizeEvent(QResizeEvent *) override { lay(); }
    void showEvent(QShowEvent *) override { lay(); }
    bool event(QEvent *e) override {
        if (e->type() == QEvent::LayoutRequest) lay();
        return QWidget::event(e);
    }
};

}

Ribbon::Ribbon(QWidget *window) : QWidget(window) {
    setMouseTracking(true);
    setFixedHeight(117);
    setFont(look::font());
    QDBusConnection::sessionBus().connect({}, QStringLiteral("/Frame"), QStringLiteral("org.heptane.Frame"), QStringLiteral("Quick"), this, SLOT(press(int)));
}

int Ribbon::tab(const QString &name) {
    tabs << Tab{name, new Page(this)};
    tabs.last().page->setVisible(tabs.size() == 1);
    return int(tabs.size()) - 1;
}

QHBoxLayout *Ribbon::group(int tab, const QString &name, const QString &icon, int rank) {
    auto *page = static_cast<Page *>(tabs[tab].page);
    auto *g = new Group(name, look::icon(icon), rank, page);
    page->groups << g;
    return g->row;
}

QWidget *Ribbon::stack(const QList<QWidget *> &list, int gap) {
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(0, 0, 0, 0), v->setSpacing(gap);
    if (list.size() < 3) v->addStretch();
    for (auto *i : list) v->addWidget(i, 0, Qt::AlignLeft);
    if (list.size() < 3) v->addStretch();
    w->setFixedHeight(66);
    return w;
}

QRect Ribbon::rect(int i) const {
    if (i == 0) return file ? QRect(2, 1, 55, 22) : QRect();
    const QFontMetrics fm(look::font());
    int x = file ? 60 : 4;
    for (int k = 0; k < i; ++k) {
        const int w = tabs[k].on ? fm.horizontalAdvance(tabs[k].name) + 25 : 0;
        if (k == i - 1) return {x, 1, w, 23};
        x += w + (w ? 1 : 0);
    }
    return {};
}

int Ribbon::at(QPointF p) const {
    if (QRectF(width() - 45, 2, 20, 20).contains(p)) return 100;
    if (QRectF(width() - 24, 2, 20, 20).contains(p)) return 101;
    for (int i = 0; i <= tabs.size(); ++i) if (rect(i).contains(p.toPoint())) return i;
    return -1;
}

void Ribbon::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRect top(0, 0, width(), 24), low(0, 24, width(), height() - 24);
    p.fillRect(top, vertical(top, {{0, 0xffeaf2fb}, {1, 0xffdde8f5}}));
    p.fillRect(QRect(0, 23, width(), 1), QColor(0xbacadb));
    if (!tight) {
        ground(&p, low);
        p.fillRect(QRect(0, height() - 2, width(), 1), QColor(0xaebfd3));
        p.fillRect(QRect(0, height() - 1, width(), 1), QColor(0xe9f0f8));
    }
    if (const QRect f = rect(0); file) {
    const bool down = file && file->isVisible(), lit = hot == 0 && !down;
    panel(&p, f, 2.5, down ? halves(f, 0xff2a69b0, 0xff1c569b, 0xff10447f, 0xff2a75bf) : lit ? halves(f, 0xff6db4ef, 0xff3f8fdc, 0xff1f70c4, 0xff55b4f2) : halves(f, 0xff5698dc, 0xff2f74c1, 0xff1a5ba9, 0xff3d8edb), 0xff164a87, lit ? 0xa0d8efff : 0x70bfe0ff);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 240));
    p.drawRoundedRect(QRectF(16, 6, 13, 13), 1, 1);
    p.setBrush(QColor(0x2f74c1));
    for (int i = 0; i < 3; ++i) p.drawRect(QRectF(18, 8.5 + i * 3, i == 2 ? 6 : 9, 1.2));
    arrow(&p, {41.5, 13}, 7, Qt::DownArrow, QColor(255, 255, 255, 245));
    }
    for (int i = 1; i <= tabs.size(); ++i) {
        if (!tabs[i - 1].on) continue;
        const QRect r = rect(i);
        const bool on = i - 1 == now && !tight;
        if (on || hot == i) {
            QPainterPath s;
            const QRectF b = QRectF(r).adjusted(.5, .5, -.5, 1);
            s.moveTo(b.bottomLeft()), s.lineTo(b.left(), b.top() + 3), s.quadTo(b.topLeft(), {b.left() + 3, b.top()});
            s.lineTo(b.right() - 3, b.top()), s.quadTo(b.topRight(), {b.right(), b.top() + 3}), s.lineTo(b.bottomRight());
            p.setBrush(on ? QBrush(QColor(0xfbfdff)) : QBrush(vertical(r, {{0, 0xc0ffffff}, {1, 0x60ffffff}})));
            p.setPen(QColor(on ? 0xbacadb : 0xcbd9e8));
            p.drawPath(s);
            if (on) p.fillRect(QRectF(r.left() + 1, 23, r.width() - 2, 1), QColor(0xfbfdff));
        }
        p.setPen(QColor(0x1e395b));
        p.drawText(r, Qt::AlignCenter, tabs[i - 1].name);
    }
    if (hot >= 100) face(&p, QRect(width() - (hot == 100 ? 45 : 24), 2, 20, 20), true, false, false);
    p.setPen(QPen(QColor(0x4a6184), 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    const qreal cx = width() - 35, d = tight ? 2 : -2;
    p.drawPolyline(QPolygonF{{cx - 3.5, 12.5 - d}, {cx, 12.5 + d}, {cx + 3.5, 12.5 - d}});
    const QRectF q(width() - 21.5, 5, 15, 15);
    p.setPen(QPen(QColor(0x1b559d), 1));
    p.setBrush(halves(q, 0xff8cc5f3, 0xff4b95dc, 0xff2b74c4, 0xff63b6ef));
    p.drawEllipse(q);
    p.setPen(Qt::white);
    p.setFont(look::font(8.5, QFont::Bold));
    p.drawText(q, Qt::AlignCenter, QStringLiteral("?"));
}

void Ribbon::mouseMoveEvent(QMouseEvent *e) {
    if (const int h = at(e->position()); h != hot) hot = h, update(0, 0, width(), 24);
}

void Ribbon::mousePressEvent(QMouseEvent *e) {
    const int i = at(e->position());
    if (e->button() != Qt::LeftButton || i < 0) return;
    if (i == 100) return fold(!tight);
    if (i == 101) return help ? help() : void();
    if (i == 0) {
        if (!file) return;
        file->move(mapToGlobal(QPoint(2, 23)));
        file->show();
        return update();
    }
    fold(false);
    go(i - 1);
}

void Ribbon::mouseDoubleClickEvent(QMouseEvent *e) {
    if (const int i = at(e->position()); i > 0 && i < 100) fold(true);
}

void Ribbon::wheelEvent(QWheelEvent *e) {
    const int by = e->angleDelta().y() > 0 ? -1 : 1;
    for (int i = now + by; i >= 0 && i < tabs.size(); i += by) if (tabs[i].on) return go(i);
}

void Ribbon::resizeEvent(QResizeEvent *) { for (const auto &t : std::as_const(tabs)) t.page->setGeometry(0, 24, width(), 91); }

void Ribbon::go(int i) {
    now = i;
    for (int k = 0; k < tabs.size(); ++k) tabs[k].page->setVisible(k == i && !tight);
    resizeEvent(nullptr);
    update();
}

void Ribbon::reveal(int i, bool on) {
    if (tabs[i].on == on && (!on || now == i)) return;
    tabs[i].on = on;
    go(on ? i : now == i ? 0 : now);
}

void Ribbon::fold(bool on) {
    if (tight == on) return;
    tight = on;
    setFixedHeight(on ? 24 : 117);
    go(now);
}

void Ribbon::setQuick(const QList<QAction *> &list) {
    quick = list;
    for (auto *a : list) connect(a, &QAction::changed, this, [this] { setTitle(name); });
}

void Ribbon::setTitle(const QString &t) {
    QString s = name = t;
    s += QChar(0x2063);
    for (auto *a : std::as_const(quick)) s += QChar(a->isEnabled() ? 0x2064 : 0x2062);
    if (window()->windowTitle() != s) window()->setWindowTitle(s);
}

void Ribbon::press(int i) {
    if (!isVisible() || !window()->isActiveWindow() || QApplication::activeModalWidget()) return;
    if (i < quick.size()) return quick[i]->trigger();
    auto *m = new QMenu(this);
    m->setAttribute(Qt::WA_DeleteOnClose);
    auto *a = m->addAction(tr("Mi&nimize the Ribbon"), this, [this] { fold(!tight); });
    a->setCheckable(true), a->setChecked(tight);
    m->popup(mapToGlobal(QPoint(34 + int(quick.size()) * 23, 0)));
}

ZoomBar::ZoomBar(const QList<qreal> &steps, QWidget *parent) : QWidget(parent), steps(steps) {
    setFixedSize(186, 22);
}

int ZoomBar::index() const {
    int best = 0;
    for (int i = 0; i < steps.size(); ++i) if (std::abs(steps[i] - value) < std::abs(steps[best] - value)) best = i;
    return best;
}

void ZoomBar::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setPen(QColor(0x1e395b));
    p.drawText(QRect(0, 0, 42, 22), Qt::AlignVCenter | Qt::AlignRight, QLocale().toString(qRound(value * 100)) + u'%');
    p.setRenderHint(QPainter::Antialiasing);
    const QPoint m = mapFromGlobal(QCursor::pos());
    for (int k : {0, 1}) {
        const QRectF b(k ? 168.5 : 47.5, 4, 14, 14);
        const bool hot = underMouse() && b.contains(m);
        p.setPen(QColor(hot ? 0x3c7fb1 : 0x7d92ad));
        p.setBrush(hot ? halves(b, 0xffeaf6fd, 0xffd9f0fc, 0xffbee6fd, 0xffa7d9f5) : halves(b, 0xfffdfeff, 0xffeef3f9, 0xffdde6f1, 0xffeff5fb));
        p.drawEllipse(b);
        p.setPen(QPen(QColor(0x3f587c), 1.8));
        const QPointF c = b.center();
        p.drawLine(c - QPointF(3, 0), c + QPointF(3, 0));
        if (k) p.drawLine(c - QPointF(0, 3), c + QPointF(0, 3));
    }
    p.setPen(QColor(0x8699b1));
    p.drawLine(QPointF(66, 11.5), QPointF(164, 11.5));
    p.setPen(QColor(255, 255, 255, 200));
    p.drawLine(QPointF(66, 12.5), QPointF(164, 12.5));
    if (const auto one = steps.indexOf(1); one >= 0) p.setPen(QColor(0x8699b1)), p.drawLine(QPointF(spot(int(one)) + .5, 8), QPointF(spot(int(one)) + .5, 15));
    const qreal x = spot(index());
    QPainterPath t;
    t.addPolygon(QPolygonF{{x - 4, 4.5}, {x + 4, 4.5}, {x + 4, 13.5}, {x, 17.5}, {x - 4, 13.5}});
    t.closeSubpath();
    p.setPen(QColor(0x6b7f9b));
    p.setBrush(halves({x - 4, 4, 8, 14}, 0xffffffff, 0xffeef2f8, 0xffd5deeb, 0xffe6edf6));
    p.drawPath(t);
}

void ZoomBar::mousePressEvent(QMouseEvent *e) {
    const int i = index();
    if (e->position().x() < 62) emit changed(steps[std::max(0, i - 1)]);
    else if (e->position().x() > 168) emit changed(steps[std::min(int(steps.size()) - 1, i + 1)]);
    else mouseMoveEvent(e);
}

void ZoomBar::mouseMoveEvent(QMouseEvent *e) {
    if (!(e->buttons() & Qt::LeftButton) || e->position().x() < 62 || e->position().x() > 168) return;
    const int i = std::clamp(int(std::lround((e->position().x() - 70) * (steps.size() - 1) / 90)), 0, int(steps.size()) - 1);
    if (!qFuzzyCompare(steps[i], value)) emit changed(steps[i]);
}
