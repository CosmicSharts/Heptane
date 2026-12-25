#include "../lib/look.h"
#include <KDecoration3/DecoratedWindow>
#include <KDecoration3/Decoration>
#include <KDecoration3/DecorationButton>
#include <KDecoration3/DecorationSettings>
#include <KDecoration3/DecorationShadow>
#include <KConfigGroup>
#include <KPluginFactory>
#include <KSharedConfig>
#include <QVariantAnimation>
#include <QtDBus>

using namespace KDecoration3;
using Kind = DecorationButtonType;

namespace {

constexpr int Side = 8, Grip = 4, Caption = 30, Tight = 22, Radius = 6, StripHeight = 33;

bool dusky = false;
QColor gleam(int alpha) { return QColor(255, 255, 255, dusky ? alpha * 3 / 10 : alpha); }

struct Paint {
    Paint() { dusky = glass.dark; }
    look::Glass glass = look::Glass::load();
    QString engine = KSharedConfig::openConfig(QStringLiteral("heptanerc"))->group(QStringLiteral("Glass")).readEntry("Engine", "glass");
    bool clear() const { return glass.transparent && engine != QLatin1String("none"); }
};

QPainterPath frame(const QRectF &r, qreal radius) {
    QPainterPath p;
    p.addRoundedRect(r, radius, radius);
    return p;
}

class Button : public DecorationButton {
    Q_OBJECT
public:
    Button(Kind type, Decoration *d) : DecorationButton(type, d, d) {
        fade.setDuration(160);
        fade.setStartValue(0.0);
        fade.setEndValue(1.0);
        connect(&fade, &QVariantAnimation::valueChanged, this, [this] { update(geometry().adjusted(-8, -4, 8, 10)); });
        connect(this, &DecorationButton::hoveredChanged, this, [this](bool on) {
            fade.setDirection(on ? QVariantAnimation::Forward : QVariantAnimation::Backward);
            if (fade.state() != QVariantAnimation::Running) fade.start();
        });
    }

    void paint(QPainter *p, const QRectF &) override {
        if (!isVisible()) return;
        auto *w = decoration()->window();
        const QRectF r = geometry().adjusted(.5, -.5, -.5, -.5);
        const bool close = type() == Kind::Close, active = w->isActive(), last = close, first = leading;
        const qreal hot = isEnabled() ? fade.currentValue().toReal() : 0;
        const bool down = isPressed() && isHovered();

        QPainterPath shape;
        const qreal k = 4.5, bl = first ? k : 0, br = last ? k : 0;
        shape.moveTo(r.topLeft());
        shape.lineTo(r.topRight());
        shape.lineTo(r.right(), r.bottom() - br);
        if (br) shape.quadTo(r.bottomRight(), {r.right() - br, r.bottom()});
        shape.lineTo(r.left() + bl, r.bottom());
        if (bl) shape.quadTo(r.bottomLeft(), {r.left(), r.bottom() - bl});
        shape.closeSubpath();

        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        auto fill = [&](qreal opacity, QRgb a, QRgb b, QRgb c, QRgb d, QRgb glow) {
            p->setOpacity(opacity);
            p->fillPath(shape, look::vertical(r, {{0, a}, {.46, b}, {.47, c}, {1, d}}));
            if (glow) {
                QRadialGradient g(QPointF(r.center().x(), r.bottom()), r.width() * .62);
                g.setColorAt(0, QColor::fromRgba(glow));
                g.setColorAt(1, QColor::fromRgba(glow & 0xffffff));
                p->fillPath(shape, g);
            }
        };
        if (dusky && !(close && active)) fill(active ? 1 : .6, 0x26ffffff, 0x14ffffff, 0x06ffffff, 0x12ffffff, 0x10ffffff);
        else if (dusky) fill(1, 0xe8a85c4c, 0xe88c3626, 0xf06c1206, 0xf088281a, 0x60e08058);
        else if (close && active) fill(1, 0xd8e8b9ae, 0xd8d07a69, 0xe8b02a16, 0xe8c8452c, 0x90f3a183);
        else fill(active ? 1 : .7, 0x70ffffff, 0x38ffffff, 0x10ffffff, 0x38ffffff, 0x30ffffff);
        if (hot > 0) {
            if (close) fill(hot, 0xfffbd0c4, 0xfff08a72, 0xffd2230a, 0xffe4502a, 0xe0ffd878);
            else fill(hot, 0xe8d3eefb, 0xe88cc4ec, 0xf02b7fc2, 0xf03fa9dd, 0xe09df6ff);
        }
        if (down) {
            if (close) fill(1, 0xffc79a90, 0xffa9503f, 0xff7a1204, 0xffa32a12, 0xa0ff9a40);
            else fill(1, 0xf08fb0c4, 0xf04c7f9f, 0xf00f4470, 0xf02a73a0, 0xa050d8f0);
        }
        p->setOpacity(1);
        p->setClipPath(shape);
        p->setPen(QPen(gleam(active ? 120 : 80), 2.6));
        p->setBrush(Qt::NoBrush);
        p->drawPath(shape);
        p->setClipping(false);
        p->setPen(QPen(dusky ? QColor(0, 0, 0, active ? 210 : 150) : QColor(20, 24, 34, active ? 150 : 95), 1));
        p->drawPath(shape);
        glyph(p, r, isEnabled() ? 1 : .35, w->isMaximized());
        p->restore();
    }

    bool leading = false;

private:
    QVariantAnimation fade;

    void glyph(QPainter *p, const QRectF &r, qreal alpha, bool maximized) {
        const QPointF c(std::round(r.center().x()), std::round(r.center().y()));
        QPainterPath g;
        g.setFillRule(Qt::OddEvenFill);
        switch (type()) {
        case Kind::Minimize: g.addRect(QRectF(c.x() - 5, c.y() + 1, 10, 3)); break;
        case Kind::Maximize:
            if (maximized) {
                g.addRect(QRectF(c.x() - 2, c.y() - 5, 8, 7)), g.addRect(QRectF(c.x(), c.y() - 2, 4, 2));
                QPainterPath cut, low;
                cut.addRect(QRectF(c.x() - 6, c.y() - 2, 8, 7));
                g = g.subtracted(cut);
                low.setFillRule(Qt::OddEvenFill);
                low.addRect(QRectF(c.x() - 5, c.y() - 1, 7, 6)), low.addRect(QRectF(c.x() - 3, c.y() + 2, 3, 1));
                g.addPath(low);
            } else g.addRect(QRectF(c.x() - 5, c.y() - 4, 10, 8)), g.addRect(QRectF(c.x() - 3, c.y() - 1, 6, 3));
            break;
        case Kind::ContextHelp: {
            QFont f = look::font(9, QFont::Bold);
            p->setFont(f);
            p->setPen(QColor(255, 255, 255, int(255 * alpha)));
            p->drawText(r, Qt::AlignCenter, QStringLiteral("?"));
            return;
        }
        default: {
            QPainterPath x;
            x.moveTo(c.x() - 4, c.y() - 3.5), x.lineTo(c.x() + 4, c.y() + 3.5);
            x.moveTo(c.x() + 4, c.y() - 3.5), x.lineTo(c.x() - 4, c.y() + 3.5);
            QPainterPathStroker s;
            s.setWidth(2.9);
            s.setCapStyle(Qt::FlatCap);
            g = s.createStroke(x);
            g.setFillRule(Qt::WindingFill);
            g = g.simplified();
        }
        }
        p->setPen(QPen(QColor(56, 60, 76, int(210 * alpha)), 2, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        p->setBrush(Qt::NoBrush);
        p->drawPath(g);
        p->fillPath(g, QColor(255, 255, 255, int(255 * alpha)));
    }
};

class Quick : public DecorationButton {
    Q_OBJECT
public:
    Quick(int index, bool on, Decoration *d) : DecorationButton(Kind::Custom, d, d), index(index), on(on) {
        setEnabled(on);
        for (auto s : {&DecorationButton::hoveredChanged, &DecorationButton::pressedChanged}) connect(this, s, this, [this] { update(); });
        connect(this, &DecorationButton::clicked, this, [index] {
            QDBusConnection::sessionBus().send(QDBusMessage::createSignal(QStringLiteral("/Frame"), QStringLiteral("org.heptane.Frame"), QStringLiteral("Quick")) << index);
        });
    }
    void paint(QPainter *p, const QRectF &) override {
        static const char *const names[] = {"document-save", "edit-undo", "edit-redo"};
        const QRect r = geometry().toRect();
        if (isHovered() && on) look::panel(p, r, 2.5, isPressed() ? look::vertical(r, {{0, 0x90587ea8}, {1, 0x60a8d0f0}}) : look::vertical(r, {{0, 0xc0ffffff}, {.5, 0x70ffffff}, {1, 0xa0dcf0ff}}), 0xa0405a78, 0xb0ffffff);
        if (index < 3) return look::icon(QLatin1String(names[index])).paint(p, QRect(r.left() + 3, r.top() + 2, 16, 16), Qt::AlignCenter, on ? QIcon::Normal : QIcon::Disabled);
        p->fillRect(QRectF(r.center().x() - 2, r.top() + 7, 6, 1), QColor(dusky ? 0xc8d0da : 0x2b3a50));
        look::arrow(p, QPointF(r.center().x() + 1, r.top() + 11.5), 6, Qt::DownArrow, QColor(dusky ? 0xc8d0da : 0x2b3a50));
    }

private:
    const int index;
    const bool on;
};

class Back : public DecorationButton {
    Q_OBJECT
public:
    explicit Back(Decoration *d) : DecorationButton(Kind::Custom, d, d) {
        for (auto s : {&DecorationButton::hoveredChanged, &DecorationButton::pressedChanged}) connect(this, s, this, [this] { update(); });
        connect(this, &DecorationButton::clicked, this, [] { QDBusConnection::sessionBus().send(QDBusMessage::createSignal(QStringLiteral("/Frame"), QStringLiteral("org.heptane.Frame"), QStringLiteral("Back"))); });
    }
    void paint(QPainter *p, const QRectF &) override {
        if (!isVisible()) return;
        const QRectF r = geometry().adjusted(1, 1, -1, -1);
        const QPointF m = r.center();
        QPainterPath c;
        c.addEllipse(r);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->fillPath(c, isPressed() ? look::vertical(r, {{0, 0xff6f93b8}, {.49, 0xff2f649c}, {.5, 0xff0c3a78}, {1, 0xff2a7cb8}}) : isHovered() ? look::vertical(r, {{0, 0xffd3ecff}, {.49, 0xff64b0ea}, {.5, 0xff1f76cc}, {1, 0xff7ee0ff}}) : look::vertical(r, {{0, 0xffa9c8ea}, {.49, 0xff4d86c4}, {.5, 0xff164f9c}, {1, 0xff3f9be0}}));
        p->setBrush(Qt::NoBrush);
        p->setPen(QPen(QColor(255, 255, 255, 190), 1)), p->drawEllipse(r.adjusted(.8, .8, -.8, -.8));
        p->setPen(QPen(QColor(16, 36, 70, 220), 1)), p->drawEllipse(r);
        p->setPen(QPen(Qt::white, 2.6, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
        p->drawLine(m - QPointF(3.5, 0), m + QPointF(5.5, 0)), p->drawPolyline(QPolygonF{m + QPointF(.5, -4.5), m + QPointF(-4, 0), m + QPointF(.5, 4.5)});
        p->restore();
    }
};

class Frame : public Decoration {
    Q_OBJECT
public:
    explicit Frame(QObject *parent = nullptr, const QVariantList &args = {}) : Decoration(parent, args) {}

    bool init() override {
        auto *w = window();
        for (auto k : {Kind::ContextHelp, Kind::Minimize, Kind::Maximize, Kind::Close}) buttons << new Button(k, this);
        icon = new IconButton(this), back = new Back(this);
        auto again = [this] { arrange(); update(); };
        connect(w, &DecoratedWindow::sizeChanged, this, again);
        connect(w, &DecoratedWindow::maximizedChanged, this, again);
        connect(w, &DecoratedWindow::activeChanged, this, [this] { cast(); update(); });
        connect(w, &DecoratedWindow::captionChanged, this, [this] {
            const int was = std::exchange(strip, stripOf(window()->caption()));
            arrange();
            was == strip ? update(top()) : update();
        });
        strip = stripOf(w->caption());
        connect(w, &DecoratedWindow::iconChanged, this, [this] { update(top()); });
        connect(w, &DecoratedWindow::minimizeableChanged, this, again);
        connect(w, &DecoratedWindow::maximizeableChanged, this, again);
        connect(w, &DecoratedWindow::closeableChanged, this, again);
        connect(settings().get(), &DecorationSettings::reconfigured, this, [this] { look_ = Paint(); arrange(); cast(); update(); });
        arrange();
        cast();
        return true;
    }

    void menu(QPoint at, bool caption) {
        QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall(QStringLiteral("org.heptane.Shell"), QStringLiteral("/Shell"), QStringLiteral("org.heptane.Shell"), QStringLiteral("Frame"))
                                           << parent()->property("internalId").toUuid().toString() << at.x() << at.y() << caption);
    }

    void mouseReleaseEvent(QMouseEvent *e) override {
        Decoration::mouseReleaseEvent(e);
        if (e->button() == Qt::RightButton && titleBar().contains(e->position())) menu(e->globalPosition().toPoint(), true);
    }

    void paint(QPainter *p, const QRectF &area) override {
        const look::Day day;
        auto *w = window();
        const bool active = w->isActive(), max = w->isMaximized(), clear = look_.clear();
        const QRectF r = rect();
        p->save();
        p->setClipRect(area, Qt::IntersectClip);
        p->setRenderHint(QPainter::Antialiasing);
        const QRectF body = max ? QRectF(0, 0, r.width(), Tight) : r;
        const QPainterPath outer = max ? [&] { QPainterPath q; q.addRect(body); return q; }() : frame(r.adjusted(.5, .5, -.5, -.5), Radius);

        if (!clear) {
            const QColor a = look_.glass.flat(active ? .02 : .1), b = look_.glass.flat(active ? -.06 : .06);
            QLinearGradient g(0, 0, 0, Caption);
            g.setColorAt(0, a), g.setColorAt(.5, b), g.setColorAt(1, look_.glass.flat(active ? 0 : .09));
            p->fillPath(outer, g);
        } else {
            if (look_.engine == QLatin1String("blur")) {
                QColor t = look_.glass.color;
                t.setAlphaF(look_.glass.intensity * (active ? 1 : .6));
                p->fillPath(outer, t);
            }
            if (dusky && look_.engine == QLatin1String("blur")) p->fillPath(outer, QColor(8, 10, 14, 170));
            if (!active) p->fillPath(outer, QColor(255, 255, 255, dusky ? 10 : 46));
            p->fillPath(outer, look::vertical({0, 0, 1, Caption}, {{0, gleam(0x38).rgba()}, {.5, gleam(0x14).rgba()}, {1, 0x00ffffff}}));
            for (qreal x : {0.0, r.width()}) {
                QRadialGradient g(0, 0, 150);
                g.setColorAt(0, gleam(96)), g.setColorAt(1, QColor(255, 255, 255, 0));
                QBrush b(g);
                b.setTransform(QTransform::fromScale(1, .2) * QTransform::fromTranslate(x, 0));
                p->fillPath(outer, b);
            }
        }

        if (!max) {
            const QRectF hi = r.adjusted(1.5, 1.5, -1.5, -1.5);
            p->setBrush(Qt::NoBrush);
            p->setPen(QPen(gleam(active ? 190 : 140), 1));
            p->drawPath(frame(hi, Radius - 1));
            if (clear) {
                const qreal h = std::min(r.height() * .42, 260.0);
                auto shine = look::vertical({0, Caption, 1, h}, {{0, 0x00ffffff}, {.12, gleam(0x88).rgba()}, {.55, gleam(0x60).rgba()}, {1, 0x00ffffff}});
                p->fillRect(QRectF(2, Caption, 5, h), shine);
                p->fillRect(QRectF(r.width() - 7, Caption, 5, h), shine);
            }
            p->setPen(QPen(dusky ? QColor(0, 0, 0, active ? 235 : 190) : QColor(16, 20, 28, active ? 205 : 130), 1));
            p->drawPath(outer);
            const QRectF in = r.adjusted(Side - 1.5, Caption + strip - 1.5, -Side + 1.5, -Side + 1.5);
            p->setRenderHint(QPainter::Antialiasing, false);
            p->setPen(QPen(gleam(active ? 170 : 120), 1));
            p->drawRect(in.toAlignedRect().adjusted(0, 0, -1, -1));
            p->setPen(QPen(QColor(22, 28, 38, active ? 150 : 100), 1));
            p->drawRect(in.toAlignedRect().adjusted(1, 1, -2, -2));
        } else {
            if (!strip) p->fillRect(QRectF(0, Tight - 1, r.width(), 1), QColor(22, 28, 38, 110));
        }

        for (auto *b : buttons) b->paint(p, area);
        if (w->caption().endsWith(QChar(0x200b))) return p->restore();
        for (auto *b : quick) b->paint(p, area);
        const int first = bare() ? 10 : (max ? 26 : 30) + (back->isVisible() ? 27 : 0), left = quick.isEmpty() ? first : int(quick.last()->geometry().right()) + 8;
        if (!quick.isEmpty()) for (const int x : {first, left - 5}) p->fillRect(QRect(x, max ? 4 : 8, 1, 15), QColor(40, 60, 85, 110)), p->fillRect(QRect(x + 1, max ? 4 : 8, 1, 15), gleam(130));
        const int right = int(r.width() - buttonsLeft) + 8;
        const QRect title(left, max ? 1 : 2, std::max(0, int(r.width()) - left - right), (max ? Tight : Caption) - 3);
        const QFontMetrics fm(look::font());
        look::halo(p, title, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, fm.elidedText(w->caption().section(QChar(0x2063), 0, 0), Qt::ElideRight, title.width()),
                   look::font(), dusky ? QColor(active ? 0xf4f5f7 : 0x9a9fa7) : active ? QColor(Qt::black) : QColor(0x3c3c3c), dusky ? QColor(0, 0, 0, 150) : QColor(255, 255, 255, active ? 200 : 130), 7);
        if (icon->isVisible()) icon->paint(p, area);
        back->paint(p, area);
        p->restore();
    }

private:
    class IconButton : public DecorationButton {
    public:
        explicit IconButton(Frame *d) : DecorationButton(Kind::Custom, d, d) {
            late.setSingleShot(true), late.setInterval(QGuiApplication::styleHints()->mouseDoubleClickInterval() / 2);
            QObject::connect(&late, &QTimer::timeout, d, [d] { d->menu({}, false); });
            QObject::connect(this, &DecorationButton::pressed, d, [this, d] {
                if (late.isActive()) return late.stop(), d->requestClose();
                late.start();
            });
        }
        QTimer late;
        void paint(QPainter *p, const QRectF &) override { decoration()->window()->icon().paint(p, geometry().toRect()); }
    };

    QList<Button *> buttons;
    QList<Quick *> quick;
    QString marks;
    IconButton *icon = nullptr;
    Back *back = nullptr;
    qreal buttonsLeft = 0;
    int strip = 0;
    QRectF top() const { return {0, 0, size().width(), borderTop()}; }
    bool bare() const { return window()->caption().endsWith(QChar(0x2061)); }
    static int stripOf(const QString &s) { return s.endsWith(QChar(0x200b)) || s.endsWith(QChar(0x200c)) ? StripHeight : 0; }
    Paint look_;

    void arrange() {
        auto *w = window();
        const bool max = w->isMaximized();
        const qreal width = w->width() + (max ? 0 : 2 * Side);
        setBorders(max ? QMarginsF(0, Tight, 0, 0) : QMarginsF(Side, Caption, Side, Side));
        setTitleBar(max ? QRectF(0, 0, width, Tight) : QRectF(Side, Grip, width - 2 * Side, Caption - Grip));
        setResizeOnlyBorders({});

        const bool pair = !w->caption().contains(QChar(0x2061)) && (w->isMaximizeable() || (w->isMinimizeable() && w->caption().endsWith(QChar(0x2060))));
        qreal x = width - (max ? 2 : 6);
        const qreal y = max ? 0 : 1, h = max ? 18 : 20;
        Button *leftmost = nullptr;
        for (int i = buttons.size() - 1; i >= 0; --i) {
            auto *b = buttons[i];
            bool show = true, on = true;
            qreal bw = 48;
            if (b->type() == Kind::Close) on = w->isCloseable();
            else if (b->type() == Kind::Maximize) show = pair, on = w->isMaximizeable(), bw = 27;
            else if (b->type() == Kind::Minimize) show = pair, on = w->isMinimizeable(), bw = 28;
            else show = w->providesContextHelp() && !pair, bw = 27;
            b->setVisible(show);
            b->setEnabled(on);
            b->leading = false;
            if (!show) continue;
            x -= bw - 1;
            b->setGeometry(QRectF(x, y, bw, h));
            leftmost = b;
        }
        if (leftmost) leftmost->leading = true;
        buttonsLeft = x;
        back->setVisible(w->caption().endsWith(QChar(0x2062)));
        back->setGeometry(QRectF(7, 3, 24, 24));
        icon->setGeometry(QRectF((max ? 5 : 9) + (back->isVisible() ? 27 : 0), max ? 3 : 7, 16, 16));
        icon->setVisible(!bare());
        if (const QString now = w->caption().section(QChar(0x2063), 1); now != marks) {
            qDeleteAll(quick);
            quick.clear();
            for (marks = now; const QChar c : now) quick << new Quick(int(quick.size()), c == QChar(0x2064), this);
            if (!quick.isEmpty()) quick << new Quick(int(quick.size()), true, this);
        }
        for (int i = 0, x = max ? 30 : 34; i < quick.size(); x += 22, ++i) quick[i]->setGeometry(QRectF(x, max ? 1 : 5, i + 1 < quick.size() ? 22 : 13, 20));

        setOpaque(!look_.clear() && max);
        if (look_.clear()) {
            const QRect all(0, 0, int(std::round(width)), int(std::round(w->height())) + (max ? Tight : Caption + Side));
            QRegion region = max ? QRegion(0, 0, all.width(), Tight) : QRegion(frame(QRectF(all), Radius).toFillPolygon().toPolygon());
            if (!max) region -= QRect(Side, Caption, int(w->width()), int(w->height()));
            setBlurRegion(region);
        } else setBlurRegion({});
    }

    void cast() {
        static std::shared_ptr<DecorationShadow> made[2];
        const bool active = window()->isActive();
        auto &s = made[active];
        if (!s) {
            const int size = active ? 20 : 14, drop = 3;
            QImage img = look::shadow(size, Radius, active ? .72 : .42);
            const QRectF hole(size, size - drop, img.width() - 2 * size, img.height() - 2 * size);
            QPainter p(&img);
            p.setRenderHint(QPainter::Antialiasing);
            p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
            p.setBrush(Qt::black);
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(hole.adjusted(.5, .5, -.5, -.5), Radius, Radius);
            p.end();
            s = std::make_shared<DecorationShadow>();
            s->setPadding(QMarginsF(size, size - drop, size, size + drop));
            s->setInnerShadowRect(QRectF(img.width() / 2, img.height() / 2, 1, 1));
            s->setShadow(img);
        }
        setShadow(s);
    }
};

}

K_PLUGIN_FACTORY_WITH_JSON(FrameFactory, "deco.json", registerPlugin<Frame>();)

#include "deco.moc"
