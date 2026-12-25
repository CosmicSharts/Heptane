#include "../lib/look.h"
#include <KWindowShadow>
#include <QMessageBox>
#include <QProxyStyle>
#include <QStyleFactory>
#include <QStylePlugin>

using namespace look;

namespace {

bool isTipLabel(const QWidget *w) { return w && w->inherits("QTipLabel"); }
bool isComboPopup(const QWidget *w) { return w && w->inherits("QComboBoxPrivateContainer"); }

State stateOf(const QStyleOption *o) {
    if (!(o->state & QStyle::State_Enabled)) return Disabled;
    if (o->state & QStyle::State_Sunken) return Pressed;
    if (o->state & QStyle::State_MouseOver) return Hot;
    return Normal;
}

void crossfade(QPainter *p, const QRect &r, qreal hot, auto draw) {
    if (hot < 1) draw(p, false);
    if (hot <= 0) return;
    const qreal o = p->opacity();
    p->setOpacity(o * hot);
    draw(p, true);
    p->setOpacity(o);
}

void field(QPainter *p, const QRect &r, bool enabled, bool focus, bool hot) {
    const QRgb top = !enabled ? 0xffafafaf : focus ? 0xff3d7bad : hot ? 0xff5794bf : 0xffabadb3;
    const QRgb side = !enabled ? 0xffd9d9d9 : focus ? 0xffa4c9e3 : hot ? 0xffb7d5ea : 0xffe2e3ea;
    const QRgb base = !enabled ? 0xffe6e6e6 : focus ? 0xffb7d9ed : hot ? 0xffc7e2f1 : 0xffe3e9ef;
    p->fillRect(r.left(), r.top(), 1, r.height(), tone(side));
    p->fillRect(r.right(), r.top(), 1, r.height(), tone(side));
    p->fillRect(r.left(), r.bottom(), r.width(), 1, tone(base));
    p->fillRect(r.left(), r.top(), r.width(), 1, tone(top));
}

int lightness(QRgb c) { return QColor(c).lightness(); }

void thumb(QPainter *p, const QRect &r, bool horizontal, State s) {
    const QRectF axis = horizontal ? QRectF(r) : QRectF(r.left(), r.top(), r.width(), r.height());
    QLinearGradient g(axis.topLeft(), horizontal ? axis.bottomLeft() : axis.topRight());
    auto set = [&](QRgb a, QRgb b, QRgb c, QRgb d) {
        if (look::dark() && lightness(c) > 165) std::swap(a, d), std::swap(b, c), a = dusk(a), b = dusk(b), c = dusk(c), d = dusk(d);
        g.setColorAt(0, a), g.setColorAt(.499, b), g.setColorAt(.5, c), g.setColorAt(1, d);
    };
    QRgb edge = 0xff979797;
    if (s == Pressed) set(0xffcfeafa, 0xffb8e1f8, 0xff8fcdf0, 0xff6cb7e2), edge = 0xff18598a;
    else if (s == Hot) set(0xffe8f6fd, 0xffd2eefc, 0xffb1dff7, 0xffa3d4f2), edge = 0xff3c7fb1;
    else set(0xfff5f5f5, 0xffe9e9eb, 0xffd9dadc, 0xffc0c1c4);
    panel(p, r, 2, g, edge, 0xb0ffffff);
    if ((horizontal ? r.width() : r.height()) < 20) return;
    const QPoint c = r.center();
    for (int i = -1; i <= 1; ++i) {
        const QRgb dark = s == Normal ? 0xff8a8d92 : 0xff3c6f98;
        if (horizontal) {
            p->fillRect(c.x() + i * 3, c.y() - 3, 1, 8, tone(dark));
            p->fillRect(c.x() + i * 3 + 1, c.y() - 3, 1, 8, look::dark() ? QColor(255, 255, 255, 30) : QColor(Qt::white));
        } else {
            p->fillRect(c.x() - 3, c.y() + i * 3, 8, 1, tone(dark));
            p->fillRect(c.x() - 3, c.y() + i * 3 + 1, 8, 1, look::dark() ? QColor(255, 255, 255, 30) : QColor(Qt::white));
        }
    }
}

void tick(QPainter *p, const QRectF &r, const QColor &c, qreal width = 2) {
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setPen(QPen(c, width, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
    p->drawPolyline(QPolygonF{{r.left() + r.width() * .18, r.top() + r.height() * .52},
                              {r.left() + r.width() * .42, r.top() + r.height() * .78},
                              {r.left() + r.width() * .84, r.top() + r.height() * .2}});
    p->restore();
}

void mark(QPainter *p, const QRect &r, QStyle::State state, bool round, bool hot) {
    const bool on = state & QStyle::State_Enabled, down = on && state & QStyle::State_Sunken;
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    auto shape = [&](const QRectF &b, const QBrush &f, QRgb pen) {
        p->setBrush(f);
        p->setPen(tone(pen));
        round ? p->drawEllipse(b) : p->drawRect(b);
    };
    const QRectF outer = QRectF(r).adjusted(.5, .5, -.5, -.5), inner = outer.adjusted(2, 2, -2, -2);
    QLinearGradient g(inner.topLeft(), inner.bottomRight());
    g.setColorAt(0, tone(!on ? 0xfff6f6f6 : down ? 0xff9ed0f0 : hot ? 0xffb8dff8 : 0xffcbcfd5));
    g.setColorAt(1, tone(!on ? 0xfffafafa : down ? 0xffd9effa : hot ? 0xffeaf7fe : 0xfff6f6f6));
    shape(outer, tone(!on ? 0xfff6f6f6 : down ? 0xffc2e4f6 : hot ? 0xffdef9fa : 0xfff4f4f4),
          !on ? 0xffb1b1b1 : down ? 0xff2c628b : hot ? 0xff3c7fb1 : 0xff8e8f8f);
    shape(inner, g, !on ? 0xffd5d6d8 : down ? 0xff5eb6f7 : hot ? 0xff79c6f9 : 0xffaeb3b9);
    if (state & QStyle::State_On) {
        const QColor ink = on ? tone(0x31347c) : tone(0xa0a3ab);
        if (round) {
            QRadialGradient dot(r.center() - QPointF(1, 1), 4);
            dot.setColorAt(0, on ? tone(0x7fdcf5) : tone(0xd0d4d8));
            dot.setColorAt(1, on ? tone(0x123c6b) : tone(0x9a9fa6));
            p->setPen(Qt::NoPen);
            p->setBrush(dot);
            p->drawEllipse(QRectF(r).adjusted(3.5, 3.5, -3.5, -3.5));
        } else tick(p, QRectF(r).adjusted(1.5, 1, -1, -1.5), ink, 2);
    } else if (state & QStyle::State_NoChange) {
        p->fillRect(inner.adjusted(1.5, 1.5, -1.5, -1.5), on ? tone(0x3aa0c8) : tone(0xb4bac0));
    }
    p->restore();
}

class Boxes : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject *o, QEvent *e) override {
        if (e->type() == QEvent::Paint) {
            auto *w = static_cast<QWidget *>(o);
            const auto *b = w->findChild<QDialogButtonBox *>();
            const int y = b && b->isVisible() ? b->geometry().bottom() - b->layout()->contentsRect().height() - 10 : w->height();
            QPainter p(w);
            p.fillRect(0, 0, w->width(), y, tone(0xffffff));
            p.fillRect(0, y, w->width(), w->height() - y, tone(0xf0f0f0));
            p.fillRect(0, y, w->width(), 1, tone(0xdfdfdf));
        }
        return false;
    }
};

class Titles : public QObject {
public:
    using QObject::QObject;
    static void mark(QWidget *w) {
        const QString t = w->windowTitle();
        if (w->isWindow() && !t.isEmpty() && t.back().unicode() != 0x200b && t.back().unicode() != 0x200c && (t.back().unicode() < 0x2060 || t.back().unicode() > 0x2064)) w->setWindowTitle(t + QChar(0x2061));
    }
    bool eventFilter(QObject *o, QEvent *e) override {
        if (e->type() == QEvent::WindowTitleChange) mark(static_cast<QWidget *>(o));
        return false;
    }
};

class Cues : public QObject {
public:
    using QObject::QObject;
    static inline bool on = false;
    bool eventFilter(QObject *o, QEvent *e) override {
        const auto t = e->type();
        if ((t != QEvent::KeyPress && t != QEvent::MouseButtonPress && t != QEvent::WindowDeactivate) || !o->isWindowType()) return false;
        const bool was = on, menu = qobject_cast<QMenuBar *>(QApplication::focusWidget());
        const int k = t == QEvent::KeyPress ? static_cast<QKeyEvent *>(e)->key() : 0;
        if (!k) on = false;
        else if (k == Qt::Key_Alt || k == Qt::Key_F10) on = !(on && menu);
        else if (k == Qt::Key_Escape && menu && !QApplication::activePopupWidget()) on = false;
        if (on != was)
            for (auto *w : QApplication::allWidgets())
                if (w->isVisible() && (qobject_cast<QMenuBar *>(w) || qobject_cast<QAbstractButton *>(w) || qobject_cast<QLabel *>(w) || qobject_cast<QGroupBox *>(w) || qobject_cast<QTabBar *>(w))) w->update();
        return false;
    }
};

class Shadows : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject *o, QEvent *e) override {
        if (e->type() == QEvent::Show) {
            auto *w = static_cast<QWidget *>(o);
            QTimer::singleShot(0, w, [w] {
                if (w->isVisible() && w->windowHandle()) attach(w->windowHandle(), w);
            });
        }
        return false;
    }

private:
    static void attach(QWindow *window, QWidget *owner) {
        constexpr int size = 8, radius = 2;
        static const auto tiles = [] {
            const QImage s = shadow(size, radius, .55);
            const int c = size + radius, m = s.width() - 2 * c, e = s.width() - c;
            auto tile = [&](QRect r) {
                auto t = KWindowShadowTile::Ptr::create();
                t->setImage(s.copy(r));
                return t;
            };
            return std::array{tile({c, 0, m, c}), tile({e, 0, c, c}), tile({e, c, c, m}), tile({e, e, c, c}),
                              tile({c, e, m, c}), tile({0, e, c, c}), tile({0, c, c, m}), tile({0, 0, c, c})};
        }();
        auto *s = owner->findChild<KWindowShadow *>(QString(), Qt::FindDirectChildrenOnly);
        if (s) s->destroy();
        else s = new KWindowShadow(owner);
        s->setTopTile(tiles[0]), s->setTopRightTile(tiles[1]), s->setRightTile(tiles[2]), s->setBottomRightTile(tiles[3]);
        s->setBottomTile(tiles[4]), s->setBottomLeftTile(tiles[5]), s->setLeftTile(tiles[6]), s->setTopLeftTile(tiles[7]);
        s->setPadding(QMargins(size - 4, size - 5, size, size));
        s->setWindow(window);
        s->create();
    }
};

class Style : public QProxyStyle {
    Q_OBJECT
public:
    Style() : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion"))) {
        beat.setInterval(33);
        connect(&beat, &QTimer::timeout, this, [this] {
            for (auto *b : std::as_const(bars)) if (b->isVisible()) b->update();
        });
        clock.start();
    }
    Cues cues;
    Titles titles;

    QPalette standardPalette() const override { return look::palette(); }
    void polish(QPalette &p) override { p = standardPalette(); }
    void polish(QApplication *a) override { QProxyStyle::polish(a), a->installEventFilter(&cues); }
    using QProxyStyle::polish;

    void polish(QWidget *w) override {
        QProxyStyle::polish(w);
        if (qobject_cast<QAbstractButton *>(w) || qobject_cast<QComboBox *>(w) || qobject_cast<QAbstractSpinBox *>(w)
            || qobject_cast<QAbstractSlider *>(w) || qobject_cast<QTabBar *>(w) || qobject_cast<QHeaderView *>(w)
            || qobject_cast<QLineEdit *>(w) || qobject_cast<QGroupBox *>(w))
            w->setAttribute(Qt::WA_Hover);
        if (auto *b = qobject_cast<QPushButton *>(w); b && !qobject_cast<QDialog *>(b->window())) b->setAutoDefault(true);
        if (auto *v = qobject_cast<QAbstractItemView *>(w)) {
            v->viewport()->setAttribute(Qt::WA_Hover);
            if (!isComboPopup(v->window())) {
                QPalette p = v->palette();
                p.setColor(QPalette::HighlightedText, p.color(QPalette::Text));
                v->setPalette(p);
            }
        }
        if (qobject_cast<QDialog *>(w) && (w->parentWidget() || qobject_cast<QMessageBox *>(w))) Titles::mark(w), w->installEventFilter(&titles);
        if (auto *m = qobject_cast<QMessageBox *>(w)) {
            if (m->layout()) m->layout()->setContentsMargins(25, 24, 11, 11);
            if (auto *l = m->findChild<QLabel *>(QStringLiteral("qt_msgbox_label"))) l->setContentsMargins(2, 0, 22, 0);
            if (auto *b = m->findChild<QDialogButtonBox *>()) {
                b->setContentsMargins(0, 30, 0, 0);
                for (auto *x : b->buttons()) x->setMinimumSize(88, 26);
            }
            m->installEventFilter(&boxes);
            if (!m->isVisible() && m->icon() != QMessageBox::NoIcon) look::sound(m->icon() == QMessageBox::Information ? "dialog-information" : m->icon() == QMessageBox::Warning ? "dialog-warning" : m->icon() == QMessageBox::Critical ? "dialog-error" : "dialog-question");
        }
        if (qobject_cast<QMenu *>(w) || isTipLabel(w) || isComboPopup(w) || w->property("shadow").toBool()) {
            if (isTipLabel(w)) w->setAttribute(Qt::WA_TranslucentBackground);
            w->installEventFilter(&shadows);
        }
        if (auto *b = qobject_cast<QProgressBar *>(w)) {
            bars.insert(b);
            connect(b, &QObject::destroyed, this, [this, b] { bars.remove(b); if (bars.isEmpty()) beat.stop(); });
            beat.start();
        }
    }

    void unpolish(QWidget *w) override {
        w->removeEventFilter(&shadows), w->removeEventFilter(&boxes);
        bars.remove(static_cast<QProgressBar *>(w));
        QProxyStyle::unpolish(w);
    }

    int pixelMetric(PixelMetric m, const QStyleOption *o, const QWidget *w) const override {
        switch (m) {
        case PM_ScrollBarExtent: return 17;
        case PM_ScrollBarSliderMin: return 17;
        case PM_ButtonDefaultIndicator: case PM_ButtonShiftHorizontal: case PM_ButtonShiftVertical: return 0;
        case PM_ButtonMargin: return 6;
        case PM_DefaultFrameWidth: return isTipLabel(w) ? 0 : 1;
        case PM_ComboBoxFrameWidth: case PM_SpinBoxFrameWidth: return 1;
        case PM_IndicatorWidth: case PM_IndicatorHeight: case PM_ExclusiveIndicatorWidth: case PM_ExclusiveIndicatorHeight: return 13;
        case PM_CheckBoxLabelSpacing: case PM_RadioButtonLabelSpacing: return 5;
        case PM_MenuPanelWidth: return 1;
        case PM_MenuHMargin: case PM_MenuVMargin: return 2;
        case PM_SubMenuOverlap: return -2;
        case PM_MenuBarPanelWidth: case PM_MenuBarVMargin: case PM_MenuBarHMargin: return 0;
        case PM_MenuBarItemSpacing: return 0;
        case PM_ToolBarFrameWidth: case PM_ToolBarItemMargin: return 1;
        case PM_ToolBarItemSpacing: return 1;
        case PM_ToolBarIconSize: case PM_SmallIconSize: case PM_ListViewIconSize: case PM_ButtonIconSize: case PM_TabBarIconSize: return 16;
        case PM_LargeIconSize: return 32;
        case PM_MessageBoxIconSize: return 32;
        case PM_ToolTipLabelFrameWidth: return 5;
        case PM_SplitterWidth: return 5;
        case PM_SliderThickness: case PM_SliderControlThickness: return 21;
        case PM_SliderLength: return 11;
        case PM_TabBarTabOverlap: return 0;
        case PM_TabBarTabHSpace: return 14;
        case PM_TabBarTabVSpace: return 6;
        case PM_TabBarTabShiftVertical: case PM_TabBarTabShiftHorizontal: return 0;
        case PM_TabBarBaseOverlap: return 1;
        case PM_HeaderMargin: return 4;
        case PM_LayoutLeftMargin: case PM_LayoutTopMargin: case PM_LayoutRightMargin: case PM_LayoutBottomMargin: return 11;
        case PM_LayoutHorizontalSpacing: case PM_LayoutVerticalSpacing: return 7;
        case PM_TreeViewIndentation: return 16;
        case PM_FocusFrameHMargin: return 2;
        default: return QProxyStyle::pixelMetric(m, o, w);
        }
    }

    int styleHint(StyleHint h, const QStyleOption *o, const QWidget *w, QStyleHintReturn *r) const override {
        switch (h) {
        case SH_DialogButtonLayout: return QDialogButtonBox::WinLayout;
        case SH_DialogButtonBox_ButtonsHaveIcons: case SH_EtchDisabledText: case SH_ComboBox_Popup: return 0;
        case SH_ItemView_ShowDecorationSelected: case SH_ItemView_ActivateItemOnSingleClick: return h == SH_ItemView_ShowDecorationSelected;
        case SH_Menu_SubMenuPopupDelay: return 120;
        case SH_ToolTip_WakeUpDelay: return 400;
        case SH_ToolButton_PopupDelay: return 300;
        case SH_MenuBar_AltKeyNavigation: case SH_Menu_MouseTracking: case SH_MenuBar_MouseTracking: case SH_Menu_SloppySubMenus: case SH_Menu_SupportsSections: return 1;
        case SH_UnderlineShortcut: return Cues::on || (o && o->state & State_KeyboardFocusChange);
        case SH_ScrollBar_LeftClickAbsolutePosition: return 0;
        case SH_Slider_AbsoluteSetButtons: return 0;
        case SH_GroupBox_TextLabelColor: return int(tone(0).rgb());
        case SH_MessageBox_CenterButtons: return 0;
        case SH_TabBar_Alignment: return Qt::AlignLeft;
        case SH_Table_GridLineColor: return int(tone(0xe3e3e3).rgb());
        case SH_BlinkCursorWhenTextSelected: return 1;
        default: return QProxyStyle::styleHint(h, o, w, r);
        }
    }

    QSize sizeFromContents(ContentsType t, const QStyleOption *o, const QSize &s, const QWidget *w) const override {
        QSize z = QProxyStyle::sizeFromContents(t, o, s, w);
        switch (t) {
        case CT_PushButton: {
            auto *b = qstyleoption_cast<const QStyleOptionButton *>(o);
            z = s + QSize(18, 8);
            if (b && b->features & QStyleOptionButton::HasMenu) z.rwidth() += 12;
            return {b && b->text.isEmpty() ? std::max(z.width() - 8, 23) : std::max(z.width(), 75), std::max(z.height(), 23)};
        }
        case CT_LineEdit: return s + QSize(6, 5);
        case CT_ComboBox: return QSize(s.width() + 28, std::max(s.height() + 6, 23));
        case CT_SpinBox: return QSize(s.width() + 22, std::max(s.height() + 5, 21));
        case CT_MenuBarItem: return s + QSize(14, 6);
        case CT_MenuItem: {
            auto *m = qstyleoption_cast<const QStyleOptionMenuItem *>(o);
            if (!m) return z;
            if (m->menuItemType == QStyleOptionMenuItem::Separator) return m->text.isEmpty() ? QSize(10, 7) : QSize(s.width() + 36, 24);
            int width = s.width() + 32 + 20;
            if (m->text.contains(u'\t')) width += 18;
            if (const QString t = m->text.section(u'\t', 0, 0); m->menuItemType == QStyleOptionMenuItem::DefaultItem) width += QFontMetrics(heavy(m)).horizontalAdvance(t) - QFontMetrics(m->font).horizontalAdvance(t);
            return {width, std::max(22, s.height() + 5)};
        }
        case CT_HeaderSection: return QSize(z.width(), std::max(z.height(), 24));
        case CT_ToolButton: return s + QSize(8, 7);
        case CT_ItemViewItem: return QSize(z.width() + 2, std::max(z.height(), 19));
        case CT_TabBarTab: return QSize(s.width() + 2, std::max(s.height(), 21));
        default: return z;
        }
    }

    QRect subElementRect(SubElement e, const QStyleOption *o, const QWidget *w) const override {
        switch (e) {
        case SE_LineEditContents: return o->rect.adjusted(2, 1, -2, -1);
        case SE_ProgressBarGroove: case SE_ProgressBarContents: case SE_ProgressBarLabel: return o->rect;
        case SE_PushButtonFocusRect: return o->rect.adjusted(3, 3, -3, -3);
        case SE_TabWidgetTabBar: return QProxyStyle::subElementRect(e, o, w);
        default: return QProxyStyle::subElementRect(e, o, w);
        }
    }

    QRect subControlRect(ComplexControl c, const QStyleOptionComplex *o, SubControl s, const QWidget *w) const override {
        if (c == CC_SpinBox) {
            auto *b = qstyleoption_cast<const QStyleOptionSpinBox *>(o);
            const QRect r = o->rect;
            const bool buttons = b->buttonSymbols != QAbstractSpinBox::NoButtons;
            const int bw = buttons ? 17 : 0, half = r.height() / 2;
            switch (s) {
            case SC_SpinBoxUp: return visualRect(o->direction, r, {r.right() - bw, r.top() + 1, bw, half - 1});
            case SC_SpinBoxDown: return visualRect(o->direction, r, {r.right() - bw, r.top() + half, bw, r.height() - half - 1});
            case SC_SpinBoxEditField: return visualRect(o->direction, r, r.adjusted(2, 1, -bw - 2, -1));
            default: return r;
            }
        }
        if (c == CC_ComboBox) {
            auto *b = qstyleoption_cast<const QStyleOptionComboBox *>(o);
            const QRect r = o->rect;
            switch (s) {
            case SC_ComboBoxArrow: return visualRect(o->direction, r, {r.right() - 17, r.top(), 18, r.height()});
            case SC_ComboBoxEditField: return visualRect(o->direction, r, r.adjusted(b->editable ? 2 : 5, 1, b->editable ? -18 : -19, -1));
            case SC_ComboBoxListBoxPopup: return r;
            default: return r;
            }
        }
        if (c == CC_GroupBox) {
            auto *g = qstyleoption_cast<const QStyleOptionGroupBox *>(o);
            const bool label = !g->text.isEmpty() || g->subControls & SC_GroupBoxCheckBox;
            const int th = label ? std::max(g->fontMetrics.height(), 13) : 0;
            const bool check = g->subControls & SC_GroupBoxCheckBox;
            const QRect r = o->rect;
            switch (s) {
            case SC_GroupBoxFrame: return r.adjusted(0, th / 2, 0, 0);
            case SC_GroupBoxContents: return r.adjusted(1, th + 1, -1, -1);
            case SC_GroupBoxCheckBox: return {r.left() + 9, r.top() + (th - 13) / 2, 13, 13};
            case SC_GroupBoxLabel: return {r.left() + 9 + (check ? 18 : 0), r.top(), g->fontMetrics.horizontalAdvance(g->text, -1) + 4, th};
            default: break;
            }
        }
        return QProxyStyle::subControlRect(c, o, s, w);
    }

    void drawPrimitive(PrimitiveElement e, const QStyleOption *o, QPainter *p, const QWidget *w) const override {
        const QRect r = o->rect;
        const bool on = o->state & State_Enabled, hot = on && o->state & State_MouseOver;
        switch (e) {
        case PE_PanelButtonCommand: return bevel(o, p, w);
        case PE_FrameDefaultButton: return;
        case PE_IndicatorButtonDropDown: return button(p, r, stateOf(o));
        case PE_PanelButtonTool: {
            const bool down = o->state & (State_Sunken | State_On);
            if (!(o->state & State_AutoRaise)) return button(p, r, !on ? Disabled : down ? Pressed : hot ? Hot : Normal);
            if (!on) return;
            if (down) return barButton(p, r, Pressed);
            const qreal f = fade(w, 0, hot);
            if (f > 0) p->save(), p->setOpacity(f), barButton(p, r, Hot), p->restore();
            return;
        }
        case PE_FrameFocusRect:
            if (w && o->state & State_KeyboardFocusChange && !qobject_cast<const QAbstractItemView *>(w)) {
                p->save();
                p->setPen(QPen(tone(0), 1, Qt::DotLine));
                p->drawRect(r.adjusted(0, 0, -1, -1));
                p->restore();
            }
            return;
        case PE_IndicatorCheckBox: case PE_IndicatorRadioButton: case PE_IndicatorItemViewItemCheck:
            crossfade(p, r, fade(w, int(e) + 1, hot), [&](QPainter *q, bool h) { mark(q, r, o->state, e == PE_IndicatorRadioButton, h); });
            return;
        case PE_PanelLineEdit:
            if (auto *f = qstyleoption_cast<const QStyleOptionFrame *>(o)) {
                p->fillRect(r, on ? o->palette.brush(QPalette::Base) : QBrush(tone(0xf0f0f0)));
                if (f->lineWidth > 0) drawPrimitive(PE_FrameLineEdit, o, p, w);
            }
            return;
        case PE_FrameLineEdit: return field(p, r, on, o->state & State_HasFocus, hot);
        case PE_Frame:
            if (auto *f = qobject_cast<const QFrame *>(w); f && f->frameShape() == QFrame::NoFrame) return;
            return field(p, r, on, false, false);
        case PE_FrameWindow: case PE_FrameDockWidget: return;
        case PE_FrameGroupBox: return panel(p, r, 3.5, Qt::NoBrush, 0xffd5dfe5, 0x80ffffff);
        case PE_FrameTabWidget:
            p->fillRect(r, tone(0xffffff));
            p->setPen(look::dark() ? QColor(0x55595f) : QColor(0x898c95));
            p->drawRect(r.adjusted(0, 0, -1, -1));
            return;
        case PE_FrameTabBarBase: return;
        case PE_PanelMenu: case PE_FrameMenu:
            if (e == PE_PanelMenu) p->fillRect(r, tone(0xf0f0f0));
            p->setPen(tone(0x979797));
            p->drawRect(r.adjusted(0, 0, -1, -1));
            p->setPen(tone(0xf5f5f5));
            p->drawRect(r.adjusted(1, 1, -2, -2));
            return;
        case PE_PanelMenuBar: return;
        case PE_PanelTipLabel:
            p->save();
            p->setCompositionMode(QPainter::CompositionMode_Source);
            p->fillRect(r, Qt::transparent);
            p->restore();
            return panel(p, r, 2.5, vertical(r, {{0, 0xffffffff}, {1, 0xffe4e5f0}}), 0xff767676);
        case PE_PanelStatusBar:
            p->fillRect(r, tone(0xf0f0f0));
            p->fillRect(r.left(), r.top(), r.width(), 1, tone(0xd7d7d7));
            return;
        case PE_FrameStatusBarItem: return;
        case PE_IndicatorBranch: return branch(o, p);
        case PE_PanelItemViewRow:
            if (auto *v = qstyleoption_cast<const QStyleOptionViewItem *>(o); v && v->features & QStyleOptionViewItem::Alternate && !(v->state & State_Selected))
                p->fillRect(r, v->palette.brush(QPalette::AlternateBase));
            return;
        case PE_PanelItemViewItem: {
            auto *v = qstyleoption_cast<const QStyleOptionViewItem *>(o);
            if (!v) return;
            if (v->backgroundBrush.style() != Qt::NoBrush) p->fillRect(r, v->backgroundBrush);
            if (isComboPopup(w ? w->window() : nullptr)) {
                if (v->state & (State_Selected | State_MouseOver)) p->fillRect(r, tone(0x3399ff));
                return;
            }
            QRect b = r;
            if (v->viewItemPosition == QStyleOptionViewItem::Beginning) b.adjust(0, 0, 8, 0);
            else if (v->viewItemPosition == QStyleOptionViewItem::Middle) b.adjust(-8, 0, 8, 0);
            else if (v->viewItemPosition == QStyleOptionViewItem::End) b.adjust(-8, 0, 0, 0);
            p->save();
            p->setClipRect(r, Qt::IntersectClip);
            item(p, b, v->state & State_Selected, v->state & State_MouseOver, v->state & State_Active);
            p->restore();
            return;
        }
        case PE_IndicatorArrowDown: return arrow(p, QRectF(r).center(), 7, Qt::DownArrow, ink(on));
        case PE_IndicatorArrowUp: return arrow(p, QRectF(r).center(), 7, Qt::UpArrow, ink(on));
        case PE_IndicatorArrowLeft: return arrow(p, QRectF(r).center(), 7, Qt::LeftArrow, ink(on));
        case PE_IndicatorArrowRight: return arrow(p, QRectF(r).center(), 7, Qt::RightArrow, ink(on));
        case PE_IndicatorHeaderArrow:
            if (auto *h = qstyleoption_cast<const QStyleOptionHeader *>(o))
                arrow(p, {r.center().x() + .5, r.top() + 3.0}, 7, h->sortIndicator & QStyleOptionHeader::SortUp ? Qt::DownArrow : Qt::UpArrow, tone(0x5c87a8));
            return;
        case PE_IndicatorToolBarSeparator:
            if (o->state & State_Horizontal) {
                p->fillRect(r.center().x(), r.top() + 3, 1, r.height() - 6, tone(0xb4c0d0));
                p->fillRect(r.center().x() + 1, r.top() + 3, 1, r.height() - 6, tone(0xffffff));
            } else p->fillRect(r.left() + 3, r.center().y(), r.width() - 6, 1, tone(0xb4c0d0));
            return;
        case PE_IndicatorToolBarHandle: return;
        default: QProxyStyle::drawPrimitive(e, o, p, w);
        }
    }

    void drawControl(ControlElement e, const QStyleOption *o, QPainter *p, const QWidget *w) const override {
        const QRect r = o->rect;
        const bool on = o->state & State_Enabled, hot = on && o->state & State_MouseOver;
        switch (e) {
        case CE_PushButtonBevel:
            if (auto *b = qstyleoption_cast<const QStyleOptionButton *>(o)) {
                if (!(b->features & QStyleOptionButton::Flat) || b->state & (State_Sunken | State_On | State_MouseOver)) bevel(o, p, w);
                if (b->features & QStyleOptionButton::HasMenu) arrow(p, {r.right() - 9.0, r.center().y() + 1.0}, 7, Qt::DownArrow, ink(on));
            }
            return;
        case CE_MenuBarEmptyArea: case CE_MenuBarItem: {
            p->fillRect(r, halves(QRectF(r.x(), 0, r.width(), w ? w->height() : r.height()), 0xffffffff, 0xffe5eaf5, 0xffd4dbed, 0xffe1e6f6));
            if (w) p->fillRect(r.left(), w->height() - 1, r.width(), 1, tone(0xb6bccc));
            auto *m = qstyleoption_cast<const QStyleOptionMenuItem *>(o);
            if (e == CE_MenuBarEmptyArea || !m) return;
            if (on && o->state & State_Selected) {
                const bool down = o->state & State_Sunken;
                panel(p, r.adjusted(0, 0, 0, -2), 2, vertical(r, {{0, down ? 0x40688caf : 0xa0ffffff}, {1, down ? 0x20688caf : 0x60c5d9ef}}), 0xff92a9c9, 0x80ffffff);
            }
            drawItemText(p, r.adjusted(0, 0, 0, -1), Qt::AlignCenter | Qt::TextShowMnemonic | (styleHint(SH_UnderlineShortcut, o, w, nullptr) ? 0 : int(Qt::TextHideMnemonic)),
                         m->palette, on, m->text, QPalette::ButtonText);
            return;
        }
        case CE_MenuItem: case CE_MenuEmptyArea: case CE_MenuTearoff: return menuRow(e, o, p, w);
        case CE_ProgressBarGroove:
            return panel(p, r, 2.5, vertical(r, {{0, 0xfff3f3f3}, {.45, 0xffdadada}, {.5, 0xffcbcbcb}, {1, 0xffdcdcdc}}), 0xffb2b2b2, 0x90ffffff);
        case CE_ProgressBarContents: return progress(o, p);
        case CE_ProgressBarLabel: return;
        case CE_ProgressBar:
            drawControl(CE_ProgressBarGroove, o, p, w);
            return drawControl(CE_ProgressBarContents, o, p, w);
        case CE_TabBarTabShape: return tab(o, p, w);
        case CE_TabBarTabLabel:
            if (auto *t = qstyleoption_cast<const QStyleOptionTab *>(o)) {
                QStyleOptionTab c = *t;
                c.state &= ~State_HasFocus;
                QProxyStyle::drawControl(e, &c, p, w);
            }
            return;
        case CE_HeaderSection: case CE_HeaderEmptyArea: {
            const qreal f = e == CE_HeaderSection && hot ? 1 : 0;
            p->fillRect(r, halves(r, 0xffffffff, 0xffffffff, 0xfff7f8fa, 0xfff1f2f4));
            if (f > 0 || o->state & State_Sunken) {
                const bool down = o->state & State_Sunken;
                p->fillRect(r, down ? halves(r, 0xffbce4f9, 0xffbce4f9, 0xff8dd6f7, 0xff8ad1f5) : halves(r, 0xffe3f7ff, 0xffe3f7ff, 0xffbdedff, 0xffb7e7fb));
                p->setPen(tone(down ? 0x7a9eb1 : 0x69bbe3));
                p->drawRect(r.adjusted(-1, -1, -1, -1));
            } else {
                if (e == CE_HeaderSection) p->fillRect(r.right(), r.top(), 1, r.height(), vertical(r, {{0, 0xfff2f2f2}, {1, 0xffdfe0e4}}));
                p->fillRect(r.left(), r.bottom(), r.width(), 1, tone(0xd5d5d5));
            }
            return;
        }
        case CE_ToolBar:
            if (w && w->property("plain").toBool()) return;
            return commandBar(p, r);
        case CE_Splitter: return;
        case CE_SizeGrip:
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j <= i; ++j) p->fillRect(r.right() - 3 - j * 4, r.bottom() - 11 + i * 4, 2, 2, tone(0xbfbfbf));
            return;
        case CE_ItemViewItem:
            if (auto *v = qstyleoption_cast<const QStyleOptionViewItem *>(o)) {
                QStyleOptionViewItem c = *v;
                if (isComboPopup(w ? w->window() : nullptr)) {
                    if (c.state & State_MouseOver) c.state |= State_Selected;
                } else c.palette.setColor(QPalette::HighlightedText, c.palette.color(QPalette::Text));
                c.state &= ~State_HasFocus;
                QProxyStyle::drawControl(e, &c, p, w);
            }
            return;
        case CE_ShapedFrame:
            if (auto *f = qstyleoption_cast<const QStyleOptionFrame *>(o)) {
                if (f->frameShape == QFrame::HLine) return p->fillRect(r.left(), r.center().y(), r.width(), 1, tone(0xd5dfe5));
                if (f->frameShape == QFrame::VLine) return p->fillRect(r.center().x(), r.top(), 1, r.height(), tone(0xd5dfe5));
                if (isComboPopup(w)) { p->setPen(tone(0)); p->drawRect(r.adjusted(0, 0, -1, -1)); return; }
                if (f->frameShape == QFrame::StyledPanel || f->frameShape == QFrame::Box || f->frameShape == QFrame::Panel || f->frameShape == QFrame::WinPanel)
                    return field(p, r, on, false, false);
            }
            return QProxyStyle::drawControl(e, o, p, w);
        default: QProxyStyle::drawControl(e, o, p, w);
        }
    }

    void drawComplexControl(ComplexControl c, const QStyleOptionComplex *o, QPainter *p, const QWidget *w) const override {
        switch (c) {
        case CC_ScrollBar: return scrollBar(qstyleoption_cast<const QStyleOptionSlider *>(o), p, w);
        case CC_ComboBox: return combo(qstyleoption_cast<const QStyleOptionComboBox *>(o), p, w);
        case CC_SpinBox: return spin(qstyleoption_cast<const QStyleOptionSpinBox *>(o), p, w);
        case CC_Slider: return slider(qstyleoption_cast<const QStyleOptionSlider *>(o), p, w);
        case CC_GroupBox: {
            auto *g = qstyleoption_cast<const QStyleOptionGroupBox *>(o);
            const bool label = !g->text.isEmpty(), check = g->subControls & SC_GroupBoxCheckBox;
            const QRect text = subControlRect(c, o, SC_GroupBoxLabel, w), box = subControlRect(c, o, SC_GroupBoxCheckBox, w);
            p->save();
            if (label || check) {
                QRegion clip(o->rect);
                p->setClipRegion(clip - (check ? box.united(text) : text).adjusted(-3, 0, 1, 0));
            }
            if (!(g->features & QStyleOptionFrame::Flat)) panel(p, subControlRect(c, o, SC_GroupBoxFrame, w), 3.5, Qt::NoBrush, 0xffd5dfe5, 0x80ffffff);
            p->restore();
            if (check) {
                QStyleOption b = *o;
                b.rect = box;
                b.state = g->state;
                drawPrimitive(PE_IndicatorCheckBox, &b, p, w);
            }
            if (label) drawItemText(p, text, Qt::AlignVCenter | Qt::TextShowMnemonic | (Cues::on ? 0 : int(Qt::TextHideMnemonic)), o->palette, o->state & State_Enabled, g->text, QPalette::WindowText);
            return;
        }
        case CC_ToolButton: {
            auto *t = qstyleoption_cast<const QStyleOptionToolButton *>(o);
            QStyleOptionToolButton b = *t;
            const bool split = t->features & QStyleOptionToolButton::MenuButtonPopup;
            const QRect body = subControlRect(c, o, SC_ToolButton, w), menu = subControlRect(c, o, SC_ToolButtonMenu, w);
            QStyleOption s = *o;
            s.rect = split ? body.united(menu) : o->rect;
            if (t->activeSubControls & SC_ToolButtonMenu && split) s.state &= ~State_Sunken;
            if (s.state & (State_MouseOver | State_On | State_Sunken) || !(s.state & State_AutoRaise) || (w && fade(w, 0, false) > 0)) drawPrimitive(PE_PanelButtonTool, &s, p, w);
            b.rect = split ? body : o->rect;
            const bool inlineArrow = !split && t->features & QStyleOptionToolButton::HasMenu;
            if (inlineArrow) b.rect.adjust(0, 0, -9, 0);
            b.state &= ~State_Sunken;
            QProxyStyle::drawControl(CE_ToolButtonLabel, &b, p, w);
            if (split || inlineArrow) {
                const QPointF at = split ? QRectF(menu).center() : QPointF(o->rect.right() - 7, o->rect.center().y() + 1);
                arrow(p, at, 6, Qt::DownArrow, ink(o->state & State_Enabled));
            }
            return;
        }
        default: QProxyStyle::drawComplexControl(c, o, p, w);
        }
    }

private:
    mutable QSet<QProgressBar *> bars;
    QTimer beat;
    QElapsedTimer clock;
    Shadows shadows;
    Boxes boxes;

    static QColor ink(bool on) { return on ? tone(0x202020) : tone(0x9a9a9a); }

    static qreal fade(const QWidget *w, int part, bool on) {
        return w ? Fade::value(w, part, on, const_cast<QWidget *>(w)) : on;
    }

    void bevel(const QStyleOption *o, QPainter *p, const QWidget *w) const {
        const bool on = o->state & State_Enabled;
        if (!on) return button(p, o->rect, Disabled);
        if (o->state & (State_Sunken | State_On)) return button(p, o->rect, Pressed);
        auto *b = qstyleoption_cast<const QStyleOptionButton *>(o);
        const bool strong = b && b->features & QStyleOptionButton::DefaultButton;
        crossfade(p, o->rect, fade(w, 0, o->state & State_MouseOver),
                  [&](QPainter *q, bool h) { button(q, o->rect, h ? Hot : strong ? Focused : Normal); });
    }

    void branch(const QStyleOption *o, QPainter *p) const {
        if (!(o->state & State_Children)) return;
        const bool open = o->state & State_Open, hot = o->state & State_MouseOver;
        const QPointF c = QRectF(o->rect).center();
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        if (open) {
            p->setPen(QPen(tone(hot ? 0x1cc4f7 : 0x262626), 1));
            p->setBrush(tone(hot ? 0x82dffb : 0x595959));
            p->drawPolygon(QPolygonF{{c.x() - 2.5, c.y() + 2.5}, {c.x() + 2.5, c.y() + 2.5}, {c.x() + 2.5, c.y() - 2.5}});
        } else {
            p->setPen(QPen(tone(hot ? 0x1cc4f7 : 0xa6a6a6), 1));
            p->setBrush(hot ? tone(0xccedfa) : tone(0xffffff));
            p->drawPolygon(QPolygonF{{c.x() - 2, c.y() - 4}, {c.x() + 2, c.y()}, {c.x() - 2, c.y() + 4}});
        }
        p->restore();
    }

    static QFont heavy(const QStyleOptionMenuItem *m) {
        QFont f = m->font;
        if (m->menuItemType == QStyleOptionMenuItem::DefaultItem) f.setBold(true);
        return f;
    }

    void menuRow(ControlElement e, const QStyleOption *o, QPainter *p, const QWidget *w) const {
        const QRect r = o->rect;
        const int gutter = r.left() + 27;
        if (e == CE_MenuItem) {
            p->fillRect(gutter, r.top(), 1, r.height(), tone(0xe2e3e3));
            p->fillRect(gutter + 1, r.top(), 1, r.height(), tone(0xffffff));
        }
        auto *m = qstyleoption_cast<const QStyleOptionMenuItem *>(o);
        if (!m || e != CE_MenuItem) return;
        if (m->menuItemType == QStyleOptionMenuItem::Separator && !m->text.isEmpty()) {
            p->fillRect(r.adjusted(0, 0, 0, -1), tone(0xeef1f6));
            p->fillRect(r.left(), r.bottom(), r.width(), 1, tone(0xc9d0da));
            QFont f = m->font;
            f.setBold(true);
            p->setFont(f);
            p->setPen(tone(0x1e395b));
            p->drawText(r.adjusted(8, 0, -8, -1), Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextHideMnemonic, m->text);
            return;
        }
        if (m->menuItemType == QStyleOptionMenuItem::Separator) {
            p->fillRect(gutter + 2, r.top() + 3, r.right() - gutter - 2, 1, tone(0xe0e0e0));
            p->fillRect(gutter + 2, r.top() + 4, r.right() - gutter - 2, 1, tone(0xffffff));
            return;
        }
        const bool on = m->state & State_Enabled;
        if (m->state & State_Selected) menuItem(p, r.adjusted(1, 0, -1, 0), on);
        const QRect box(r.left() + 3, r.top() + (r.height() - 22) / 2, 22, 22);
        if (m->checkType != QStyleOptionMenuItem::NotCheckable && m->checked) {
            panel(p, box, 2.5, tone(0xe6eff4), 0xffb8d6e8, 0);
            if (m->icon.isNull()) {
                if (m->checkType == QStyleOptionMenuItem::Exclusive) {
                    p->save();
                    p->setRenderHint(QPainter::Antialiasing);
                    p->setPen(Qt::NoPen);
                    p->setBrush(tone(0x0c12a1));
                    p->drawEllipse(QRectF(box).center() + QPointF(0, 0), 3, 3);
                    p->restore();
                } else tick(p, QRectF(box).adjusted(5, 5, -5, -5), tone(0x0c12a1), 2);
            }
        }
        if (!m->icon.isNull()) {
            const QRect at(box.center() - QPoint(7, 7), QSize(16, 16));
            m->icon.paint(p, at, Qt::AlignCenter, on ? QIcon::Normal : QIcon::Disabled);
        }
        const QStringList parts = m->text.split(u'\t');
        p->setFont(heavy(m));
        const int flags = Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextShowMnemonic | (styleHint(SH_UnderlineShortcut, o, w, nullptr) ? 0 : int(Qt::TextHideMnemonic));
        const QColor c = on ? tone(0) : tone(0x6d6d6d);
        p->setPen(c);
        p->drawText(r.adjusted(34, 0, -18, 0), flags, parts[0]);
        if (parts.size() > 1) p->drawText(r.adjusted(34, 0, -18, 0), Qt::AlignVCenter | Qt::AlignRight | Qt::TextSingleLine, parts[1]);
        if (m->menuItemType == QStyleOptionMenuItem::SubMenu) arrow(p, {r.right() - 9.0, r.center().y() + .5}, 7, Qt::RightArrow, c);
    }

    void progress(const QStyleOption *o, QPainter *p) const {
        auto *b = qstyleoption_cast<const QStyleOptionProgressBar *>(o);
        if (!b) return;
        const QRect g = o->rect.adjusted(1, 1, -1, -1);
        const qint64 t = clock.elapsed();
        p->save();
        p->setClipRect(g);
        if (b->minimum == b->maximum) {
            const int len = std::max(40, g.width() / 4), x = g.left() - len + int((t / 1500.0 - t / 1500) * (g.width() + len));
            QLinearGradient h(x, 0, x + len, 0);
            h.setColorAt(0, Qt::transparent), h.setColorAt(.5, Qt::white), h.setColorAt(1, Qt::transparent);
            QImage layer(g.size(), QImage::Format_ARGB32_Premultiplied);
            layer.fill(Qt::transparent);
            QPainter q(&layer);
            q.translate(-g.topLeft());
            q.fillRect(g, halves(g, 0xffcdffcd, 0xff9ceeac, 0xff00d328, 0xff46e05a));
            q.setCompositionMode(QPainter::CompositionMode_DestinationIn);
            q.fillRect(g, h);
            q.end();
            p->drawImage(g.topLeft(), layer);
        } else {
            const qreal k = qreal(qint64(b->progress) - b->minimum) / std::max<qint64>(1, qint64(b->maximum) - b->minimum);
            const bool upright = !(o->state & State_Horizontal);
            QRect c = g;
            if (upright) c.setTop(g.bottom() - int(g.height() * k) + 1);
            else c.setWidth(int(g.width() * std::clamp(k, 0.0, 1.0)));
            if (!c.isEmpty()) {
                p->fillRect(c, halves(c, 0xffcdffcd, 0xff9ceeac, 0xff00d328, 0xff46e05a));
                QLinearGradient side(c.left(), 0, c.right(), 0);
                const qreal e = std::min(.5, 14.0 / std::max(1, c.width()));
                side.setColorAt(0, QColor(0, 110, 20, 80)), side.setColorAt(e, Qt::transparent);
                side.setColorAt(1 - e, Qt::transparent), side.setColorAt(1, QColor(0, 110, 20, 80));
                p->fillRect(c, side);
                const int x = c.left() - 120 + int((t % 2600) / 1300.0 * (c.width() + 120));
                if (k < 1) {
                    QLinearGradient h(x, 0, x + 120, 0);
                    h.setColorAt(0, Qt::transparent), h.setColorAt(.6, QColor(255, 255, 255, 150)), h.setColorAt(1, Qt::transparent);
                    p->setClipRect(c);
                    p->fillRect(QRect(x, c.top(), 120, c.height()), h);
                }
            }
        }
        p->restore();
        panel(p, o->rect, 2.5, Qt::NoBrush, 0xff9aa79c, 0x70ffffff);
    }

    void tab(const QStyleOption *o, QPainter *p, const QWidget *w) const {
        auto *t = qstyleoption_cast<const QStyleOptionTab *>(o);
        if (!t) return;
        const bool sel = o->state & State_Selected, hot = o->state & State_MouseOver, on = o->state & State_Enabled;
        const int side = t->shape & 3;
        QRect r = o->rect;
        p->save();
        if (side == 1) p->translate(0, r.top() + r.bottom() + 1), p->scale(1, -1);
        else if (side >= 2) {
            p->translate(r.topLeft());
            if (side == 2) p->rotate(-90), p->translate(-r.height(), 0);
            else p->rotate(90), p->translate(0, -r.width());
            r = QRect(0, 0, r.height(), r.width());
        }
        const bool first = t->position == QStyleOptionTab::Beginning || t->position == QStyleOptionTab::OnlyOneTab;
        if (sel) r.adjust(first ? 0 : -2, 0, 2, 0);
        else r.adjust(0, 2, 0, -1);
        const QBrush fill = sel ? QBrush(tone(0xffffff)) : !on ? QBrush(tone(0xf4f4f4)) : QBrush(hot ? halves(r, 0xffeaf6fd, 0xffd9f0fc, 0xffbee6fd, 0xffa7d9f5) : halves(r, 0xfff2f2f2, 0xffebebeb, 0xffdddddd, 0xffcfcfcf));
        p->setPen(hot && !sel ? QColor(0x3c7fb1) : look::dark() ? QColor(0x55595f) : QColor(0x898c95));
        p->setBrush(fill);
        const QRectF f = QRectF(r).adjusted(.5, .5, -.5, sel ? 1.5 : .5);
        p->drawPolyline(QPolygonF{f.bottomLeft(), f.topLeft(), f.topRight(), f.bottomRight()});
        p->fillRect(QRectF(r).adjusted(1, 1, -1, sel ? 1 : 0), fill);
        p->restore();
    }

    void scrollBar(const QStyleOptionSlider *o, QPainter *p, const QWidget *w) const {
        const bool h = o->orientation == Qt::Horizontal, on = o->state & State_Enabled && o->maximum > o->minimum;
        const QRect r = o->rect;
        QLinearGradient g(r.topLeft(), h ? r.bottomLeft() : r.topRight());
        g.setColorAt(0, tone(0xe3e3e3)), g.setColorAt(.3, tone(0xeeeeee)), g.setColorAt(1, tone(0xf2f2f2));
        p->fillRect(r, g);
        const bool over = o->state & State_MouseOver;
        for (auto sc : {SC_ScrollBarSubLine, SC_ScrollBarAddLine}) {
            const QRect b = subControlRect(CC_ScrollBar, o, sc, w);
            const bool active = o->activeSubControls & sc, down = active && o->state & State_Sunken;
            if (on && over) thumbBox(p, b, h, down ? Pressed : active ? Hot : Normal);
            const auto dir = sc == SC_ScrollBarSubLine ? (h ? Qt::LeftArrow : Qt::UpArrow) : (h ? Qt::RightArrow : Qt::DownArrow);
            arrow(p, QRectF(b).center(), 7, dir, on ? tone(0x4a5057) : tone(0xb9bdc2));
        }
        if (!on) return;
        const QRect s = subControlRect(CC_ScrollBar, o, SC_ScrollBarSlider, w);
        const bool active = o->activeSubControls & SC_ScrollBarSlider;
        if (active && o->state & State_Sunken) return thumb(p, s, h, Pressed);
        crossfade(p, s, fade(w, 7, active && over), [&](QPainter *q, bool x) { thumb(q, s, h, x ? Hot : Normal); });
    }

    static void thumbBox(QPainter *p, const QRect &r, bool, look::State s) {
        if (s == Normal) panel(p, r, 2, halves(r, 0xfff5f5f5, 0xffebebeb, 0xffdddddd, 0xffcfcfcf), 0xffa0a0a0, 0xb0ffffff);
        else button(p, r, s);
    }

    void combo(const QStyleOptionComboBox *o, QPainter *p, const QWidget *w) const {
        const bool on = o->state & State_Enabled, hot = on && o->state & State_MouseOver;
        const QRect a = subControlRect(CC_ComboBox, o, SC_ComboBoxArrow, w);
        const bool open = o->state & State_On || (o->activeSubControls == SC_ComboBoxArrow && o->state & State_Sunken);
        if (!o->editable) {
            if (o->frame) {
                if (!on || open) button(p, o->rect, on ? Pressed : Disabled);
                else crossfade(p, o->rect, fade(w, 0, hot), [&](QPainter *q, bool h) { button(q, o->rect, h ? Hot : Normal); });
            }
        } else {
            p->fillRect(o->rect, on ? o->palette.brush(QPalette::Base) : QBrush(tone(0xf0f0f0)));
            field(p, o->rect, on, o->state & State_HasFocus, hot);
            if (on && (hot || open)) button(p, a, open ? Pressed : Hot);
        }
        arrow(p, QRectF(a).center() + QPointF(0, .5), 7, Qt::DownArrow, ink(on));
    }

    void spin(const QStyleOptionSpinBox *o, QPainter *p, const QWidget *w) const {
        const bool on = o->state & State_Enabled;
        p->fillRect(o->rect, on ? o->palette.brush(QPalette::Base) : QBrush(tone(0xf0f0f0)));
        if (o->frame) field(p, o->rect, on, o->state & State_HasFocus, on && o->state & State_MouseOver);
        if (o->buttonSymbols == QAbstractSpinBox::NoButtons) return;
        for (auto sc : {SC_SpinBoxUp, SC_SpinBoxDown}) {
            const bool up = sc == SC_SpinBoxUp, can = on && o->stepEnabled & (up ? QAbstractSpinBox::StepUpEnabled : QAbstractSpinBox::StepDownEnabled);
            const QRect b = subControlRect(CC_SpinBox, o, sc, w);
            const bool active = can && o->activeSubControls & sc;
            button(p, b, !can ? Disabled : active && o->state & State_Sunken ? Pressed : active ? Hot : Normal);
            arrow(p, QRectF(b).center(), 6, up ? Qt::UpArrow : Qt::DownArrow, ink(can));
        }
    }

    void slider(const QStyleOptionSlider *o, QPainter *p, const QWidget *w) const {
        const bool h = o->orientation == Qt::Horizontal, on = o->state & State_Enabled;
        const QRect r = o->rect, s = subControlRect(CC_Slider, o, SC_SliderHandle, w);
        const QRect g = h ? QRect(r.left() + 2, s.center().y() - 2, r.width() - 4, 4) : QRect(s.center().x() - 2, r.top() + 2, 4, r.height() - 4);
        panel(p, g, 1, tone(0xe7eaea), 0xffb0b0b0);
        if (o->tickPosition != QSlider::NoTicks) {
            const int step = std::max(1, o->tickInterval ? o->tickInterval : o->pageStep), span = (h ? r.width() : r.height()) - 11;
            for (qint64 v = o->minimum; v <= o->maximum; v += step) {
                const int at = sliderPositionFromValue(o->minimum, o->maximum, int(v), span, o->upsideDown) + 5;
                if (h) p->fillRect(r.left() + at, s.bottom() + 3, 1, 4, tone(0xb0b0b0));
                else p->fillRect(s.right() + 3, r.top() + at, 4, 1, tone(0xb0b0b0));
            }
        }
        const bool active = o->activeSubControls & SC_SliderHandle && on, down = active && o->state & State_Sunken;
        const QRectF f = QRectF(s).adjusted(.5, .5, -.5, -.5);
        QPainterPath t;
        if (o->tickPosition == QSlider::NoTicks) t.addRoundedRect(f, 2, 2);
        else if (h) t.addPolygon(QPolygonF{f.topLeft(), f.topRight(), {f.right(), f.bottom() - 5}, {f.center().x(), f.bottom()}, {f.left(), f.bottom() - 5}, f.topLeft()});
        else t.addPolygon(QPolygonF{f.topLeft(), {f.right() - 5, f.top()}, {f.right(), f.center().y()}, {f.right() - 5, f.bottom()}, f.bottomLeft(), f.topLeft()});
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(tone(!on ? 0xffadb2b5 : down ? 0xff2c628b : active ? 0xff3c7fb1 : 0xff707070));
        p->setBrush(!on ? QBrush(tone(0xf4f4f4)) : down ? halves(s, 0xffe5f4fc, 0xffc4e5f6, 0xff98d1ef, 0xff68b3db)
                    : active ? halves(s, 0xffeaf6fd, 0xffd9f0fc, 0xffbee6fd, 0xffa7d9f5) : halves(s, 0xfff2f2f2, 0xffebebeb, 0xffdddddd, 0xffcfcfcf));
        p->drawPath(t);
        p->restore();
    }
};

class Plugin : public QStylePlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QStyleFactoryInterface_iid FILE "style.json")
public:
    QStyle *create(const QString &) override { return new Style; }
};

}

#include "style.moc"
