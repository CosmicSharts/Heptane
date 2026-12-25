#include "gadget.h"

class Gallery : public QWidget {
public:
    explicit Gallery(std::function<void(const QString &)> add) : add(std::move(add)) {
        setWindowTitle(QStringLiteral("Gadgets"));
        setFixedSize(612, 420);
        setMouseTracking(true);
        search = new QLineEdit(this);
        search->setPlaceholderText(QStringLiteral("Search gadgets"));
        search->setGeometry(width() - 196, 10, 184, 24);
        connect(search, &QLineEdit::textChanged, this, [this] { fill(); });
        for (const auto &k : Gadget::kinds()) pics[QLatin1String(k.id)] = Gadget::portrait(QLatin1String(k.id), 84, devicePixelRatioF());
        fill();
    }

private:
    std::function<void(const QString &)> add;
    QLineEdit *search;
    QHash<QString, QPixmap> pics;
    QList<const Kind *> shown;
    int hot = -1, picked = -1;
    bool details = false;
    QPoint grab;

    void fill() {
        shown.clear();
        for (const auto &k : Gadget::kinds()) if (QString::fromLatin1(k.name).contains(search->text(), Qt::CaseInsensitive)) shown << &k;
        picked = shown.isEmpty() ? -1 : std::clamp(picked, -1, int(shown.size()) - 1);
        update();
    }
    QRect cell(int i) const { return {24 + i % 4 * 142, 58 + i / 4 * 138, 136, 130}; }
    QRect toggle() const { return {10, height() - 32, 110, 24}; }
    int at(QPoint p) const {
        for (int i = 0; i < shown.size(); ++i) if (cell(i).contains(p)) return i;
        return -1;
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), look::vertical(rect(), look::dark() ? look::Stops{{0, 0xff0d141b}, {.35, 0xff131e28}, {1, 0xff213442}} : look::Stops{{0, 0xff16232f}, {.35, 0xff2b4357}, {1, 0xff5d8aa6}}));
        QRadialGradient g(QPointF(width() * .5, height() * 1.1), width() * .75);
        g.setColorAt(0, QColor(170, 225, 255, look::dark() ? 34 : 120)), g.setColorAt(1, Qt::transparent);
        p.fillRect(rect(), g);
        p.fillRect(QRect(0, 0, width(), 44), look::halves(QRect(0, 0, width(), 44), 0x50ffffff, 0x22ffffff, 0x08ffffff, 0x18ffffff));
        p.fillRect(0, 44, width(), 1, QColor(0, 0, 0, 90)), p.fillRect(0, 45, width(), 1, QColor(255, 255, 255, 40));
        p.setFont(look::font());
        p.setPen(QColor(0xdbe9f4));
        p.drawText(QRect(16, 0, 200, 44), Qt::AlignVCenter, QStringLiteral("Page 1 of 1"));
        for (int i = 0; i < shown.size(); ++i) {
            const QRect c = cell(i);
            if (i == hot || i == picked) look::panel(&p, c, 4, look::vertical(c, i == picked ? look::Stops{{0, 0x60ffffff}, {.5, 0x38ffffff}, {.51, 0x22ffffff}, {1, 0x50ffffff}} : look::Stops{{0, 0x30ffffff}, {1, 0x18ffffff}}), 0x90ffffff, 0x30ffffff);
            const auto &m = pics[QLatin1String(shown[i]->id)];
            p.drawPixmap(c.left() + (c.width() - 84) / 2, c.top() + 10, m);
            const QRect t(c.left(), c.bottom() - 28, c.width(), 22);
            p.setPen(QColor(0, 0, 0, 170)), p.drawText(t.translated(0, 1), Qt::AlignCenter, QLatin1String(shown[i]->name));
            p.setPen(Qt::white), p.drawText(t, Qt::AlignCenter, QLatin1String(shown[i]->name));
        }
        const int foot = height() - 40;
        p.fillRect(0, foot, width(), 40, QColor(0, 0, 0, 60)), p.fillRect(0, foot, width(), 1, QColor(0, 0, 0, 90)), p.fillRect(0, foot + 1, width(), 1, QColor(255, 255, 255, 30));
        const QRect t = toggle();
        p.setPen(QPen(Qt::white, 1.6)), p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(t.left() + 11, t.center().y() + .5), 8, 8);
        const qreal y = t.center().y() + (details ? 1.8 : -.8), s = details ? -3 : 3;
        p.drawPolyline(QPolygonF{{t.left() + 7.5, y}, {t.left() + 11.0, y + s}, {t.left() + 14.5, y}});
        p.drawText(t.adjusted(26, 0, 0, 0), Qt::AlignVCenter, details ? QStringLiteral("Hide details") : QStringLiteral("Show details"));
        if (!details || picked < 0) return;
        const QRect d(0, foot - 92, width(), 92);
        p.fillRect(d, QColor(12, 21, 30, 240)), p.fillRect(d.left(), d.top(), d.width(), 1, QColor(255, 255, 255, 50));
        p.drawPixmap(QRect(18, d.top() + 14, 64, 64), pics[QLatin1String(shown[picked]->id)]);
        p.setPen(Qt::white), p.setFont(look::font(11)), p.drawText(QRect(98, d.top() + 14, 460, 24), Qt::AlignVCenter, QLatin1String(shown[picked]->name));
        p.setFont(look::font()), p.setPen(QColor(0xc9dbe8)), p.drawText(QRect(98, d.top() + 40, 460, 40), Qt::TextWordWrap, QLatin1String(shown[picked]->text));
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (e->buttons() & Qt::LeftButton && picked >= 0 && (e->pos() - grab).manhattanLength() > QApplication::startDragDistance()) {
            auto *d = new QDrag(this);
            auto *m = new QMimeData;
            m->setData(QStringLiteral("application/x-heptane-gadget"), shown[picked]->id);
            d->setMimeData(m), d->setPixmap(pics[QLatin1String(shown[picked]->id)]), d->setHotSpot({42, 42});
            const QString id = QLatin1String(shown[picked]->id);
            if (d->exec(Qt::CopyAction) == Qt::IgnoreAction && !underMouse()) add(id);
            return;
        }
        const int h = at(e->pos());
        if (h != hot) hot = h, update();
    }
    void mousePressEvent(QMouseEvent *e) override {
        grab = e->pos();
        if (toggle().contains(grab)) return details = !details, update();
        if (grab.y() < height() - 40) picked = at(grab);
        update();
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override { if (const int i = at(e->pos()); i >= 0) add(QLatin1String(shown[i]->id)); }
    void contextMenuEvent(QContextMenuEvent *e) override {
        const int i = at(e->pos());
        if (i < 0) return;
        QMenu m(this);
        m.setDefaultAction(m.addAction(QStringLiteral("Add"), this, [=, this] { add(QLatin1String(shown[i]->id)); }));
        m.exec(e->globalPos());
    }
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key() == Qt::Key_Return && picked >= 0) return add(QLatin1String(shown[picked]->id));
        if (e->key() == Qt::Key_Right || e->key() == Qt::Key_Left) return picked = std::clamp(picked + (e->key() == Qt::Key_Right ? 1 : -1), 0, int(shown.size()) - 1), update();
        if (e->key() == Qt::Key_Escape) close();
    }
    void leaveEvent(QEvent *) override { hot = -1, update(); }
};

QWidget *gallery(std::function<void(const QString &)> add) {
    auto *g = new Gallery(std::move(add));
    g->setAttribute(Qt::WA_DeleteOnClose);
    return g;
}
