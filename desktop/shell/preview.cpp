#include "shell.h"

static constexpr int TileW = 216, TileH = 160, Pad = 10, ShotW = 192, ShotH = 118;

Preview *Preview::self() {
    static auto *p = new Preview;
    return p;
}

Preview::Preview() {
    setMouseTracking(true);
    setWindowTitle(QStringLiteral("Taskbar thumbnails"));
    resize(TileW + 2 * Pad, TileH + 2 * Pad);
    dock(this, Layer::LayerTop, {Layer::AnchorBottom | Layer::AnchorLeft});
    leave.setSingleShot(true), leave.setInterval(260);
    connect(&leave, &QTimer::timeout, this, &Preview::hideNow);
    live.setInterval(400);
    connect(&live, &QTimer::timeout, this, &Preview::grab);
    peek.setSingleShot(true), peek.setInterval(420);
    connect(&peek, &QTimer::timeout, this, [this] { if (hot >= 0 && hot < windows.size() && windows[hot]) Windows::self()->peek({QString::fromUtf8(windows[hot]->uuid())}); });
}

QRect Preview::tile(int i) const { return {Pad + i * TileW, Pad, TileW, TileH}; }
QRect Preview::cross(int i) const { return {tile(i).right() - 22, tile(i).top() + 6, 15, 15}; }

void Preview::show(int t, int centre) {
    leave.stop();
    if (t < 0 || t >= Bar::self()->tasks.size()) return;
    const auto &task = Bar::self()->tasks[t];
    this->task = t;
    windows.clear();
    for (auto *w : task.windows) windows << w;
    if (windows.isEmpty()) {
        hide();
        live.stop();
        const QString name = task.app ? task.app->name() : task.id;
        QToolTip::showText(Bar::self()->mapToGlobal(QPoint(centre - 20, -46)), name, Bar::self());
        return;
    }
    QToolTip::hideText();
    const int most = std::max(1, (Bar::self()->width() - 2 * Pad) / TileW);
    if (windows.size() > most) windows.resize(most);
    hot = -1;
    const QSize s(int(windows.size()) * TileW + 2 * Pad, TileH + 2 * Pad);
    const int x = std::clamp(centre - s.width() / 2, 2, std::max(2, Bar::self()->width() - s.width() - 2));
    setFixedSize(s);
    Layer::get(windowHandle())->setMargins({x, 0, 0, 2});
    grab();
    live.start();
    QWidget::show();
    frost(this, QRegion(rect()));
    update();
}

void Preview::hideSoon() { if (isVisible() && !leave.isActive()) leave.start(); }

void Preview::hideNow() {
    leave.stop(), live.stop(), peek.stop();
    if (hot >= 0) Windows::self()->peek({});
    hot = -1;
    hide();
    QToolTip::hideText();
}

void Preview::grab() {
    for (const auto &w : std::as_const(windows)) {
        if (!w) continue;
        const QString id = QString::fromUtf8(w->uuid());
        Windows::self()->capture(w, this, [this, id](QImage i) {
            shots[id] = i.scaled(QSize(ShotW, ShotH) * devicePixelRatioF(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
            shots[id].setDevicePixelRatio(devicePixelRatioF());
            update();
        });
    }
    if (shots.size() > 40) shots.clear();
}

void Preview::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    frame(&p, rect());
    p.setFont(look::font());
    for (int i = 0; i < windows.size(); ++i) {
        auto *w = windows[i].data();
        if (!w) continue;
        const QRect r = tile(i);
        const qreal f = look::Fade::value(this, i, i == hot, this, 150);
        if (w->isActive()) look::panel(&p, r.adjusted(1, 0, -1, 0), 3, look::vertical(r, {{0, 0x40ffffff}, {1, 0x18ffffff}}), 0x50000000, 0x40ffffff);
        if (f > 0) {
            p.setOpacity(f);
            look::panel(&p, r.adjusted(1, 0, -1, 0), 3, look::halves(r, 0x90ffffff, 0x50ffffff, 0x38c8e8ff, 0x70c8e8ff), 0x80000000, 0xb0ffffff);
            p.setOpacity(1);
        }
        p.drawPixmap(r.left() + 10, r.top() + 6, look::pixmap(Bar::self()->tasks.value(task).icon, 16, this));
        const QRect t(r.left() + 31, r.top() + 3, r.width() - 40 - (i == hot ? 22 : 0), 22);
        look::halo(&p, t, Qt::AlignVCenter | Qt::AlignLeft, p.fontMetrics().elidedText(Windows::title(w), Qt::ElideRight, t.width()), look::font(), Qt::black, QColor(255, 255, 255, 190), 6);
        const QRect area(r.left() + (TileW - ShotW) / 2, r.top() + 30, ShotW, ShotH);
        const QImage shot = shots.value(QString::fromUtf8(w->uuid()));
        if (!shot.isNull()) {
            const QSizeF s = shot.deviceIndependentSize();
            const QRectF at(area.center().x() - s.width() / 2 + .5, area.center().y() - s.height() / 2 + .5, s.width(), s.height());
            p.setPen(QColor(0, 0, 0, 110));
            p.setBrush(Qt::NoBrush);
            p.drawRect(at.adjusted(-.5, -.5, .5, .5));
            p.drawImage(at.toRect().topLeft(), shot);
        } else p.drawPixmap(area.center() - QPoint(24, 24), look::pixmap(Bar::self()->tasks.value(task).icon, 48, this));
        if (i == hot) {
            const QRect c = cross(i);
            look::panel(&p, c, 2, overCross ? look::halves(c, 0xfff0a090, 0xffd86850, 0xffc03018, 0xffe86040) : look::halves(c, 0xffe8b0a4, 0xffd08070, 0xffb85040, 0xffd07868), 0xc0401008, 0x90ffffff);
            p.setPen(QPen(Qt::white, 1.6));
            const QPointF m = QRectF(c).center();
            p.drawLine(m + QPointF(-2.6, -2.6), m + QPointF(2.6, 2.6));
            p.drawLine(m + QPointF(2.6, -2.6), m + QPointF(-2.6, 2.6));
        }
    }
}

void Preview::mouseMoveEvent(QMouseEvent *e) {
    const QPoint q = e->position().toPoint();
    int now = -1;
    for (int i = 0; i < windows.size(); ++i) if (tile(i).contains(q)) now = i;
    overCross = now >= 0 && cross(now).contains(q);
    if (now != hot) {
        const bool was = hot >= 0;
        hot = now;
        peek.stop();
        if (hot < 0 && was) Windows::self()->peek({});
        if (hot >= 0) peek.start();
    }
    update();
}

void Preview::mouseReleaseEvent(QMouseEvent *e) {
    if (hot < 0 || hot >= windows.size() || !windows[hot]) return;
    auto *w = windows[hot].data();
    if (e->button() == Qt::MiddleButton || (e->button() == Qt::LeftButton && overCross)) {
        Windows::self()->peek({});
        w->requestClose();
        windows.removeAt(hot);
        hot = -1;
        if (windows.isEmpty()) return hideNow();
        setFixedSize(int(windows.size()) * TileW + 2 * Pad, TileH + 2 * Pad);
        return update();
    }
    if (e->button() == Qt::RightButton) {
        auto *m = new QMenu(this);
        auto *a = m->addAction(tr("Restore"), w, [w] { w->isMinimized() ? w->requestToggleMinimized() : w->requestToggleMaximized(); });
        a->setEnabled(w->isMinimized() || w->isMaximized());
        m->addAction(tr("Minimize"), w, [w] { w->requestToggleMinimized(); })->setEnabled(!w->isMinimized());
        m->addAction(tr("Maximize"), w, [w] { w->requestToggleMaximized(); })->setEnabled(!w->isMaximized() && w->isMaximizeable());
        m->addSeparator();
        auto *c = m->addAction(tr("Close"), w, [w] { w->requestClose(); });
        c->setShortcut(QKeySequence(QStringLiteral("Alt+F4")));
        m->setDefaultAction(c);
        return showMenu(m, this, e->position().toPoint());
    }
    hideNow();
    w->requestActivate();
}

void Preview::enterEvent(QEnterEvent *) { leave.stop(); }

void Preview::leaveEvent(QEvent *) {
    if (QApplication::activePopupWidget()) return;
    if (hot >= 0) Windows::self()->peek({});
    hot = -1;
    peek.stop();
    hideSoon();
    update();
}
