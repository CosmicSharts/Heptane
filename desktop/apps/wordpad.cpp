#include "../lib/print.h"
#include "../lib/ribbon.h"
#include "apps.h"
#include "rtf.h"
#include <QTextBlock>
#include <QTextList>
#include <QTextTable>

enum Wrap { None, Window, Rule };
enum Unit { Inch, Centi, Point, Pica };
static constexpr qreal Units[]{96, 96 / 2.54, 96 / 72., 16};
static QString shown(qreal px, int u) { return QLocale().toString(px / Units[u], 'f', 2).remove(QRegularExpression(QStringLiteral("[.,]?0+$"))) + QStringList{QStringLiteral("\""), QStringLiteral(" cm"), QStringLiteral(" pt"), QStringLiteral(" pi")}[u]; }
static qreal meant(const QString &t, int u) { return QLocale().toDouble(QString(t).remove(QRegularExpression(QStringLiteral("[^0-9.,-]")))) * Units[u]; }

class Editor : public QTextEdit {
    Q_OBJECT
public:
    rtf::Page page;
    Wrap wrap = Rule;
    int unit = Inch;
    bool ruled = true;

    Editor() {
        setFrameShape(QFrame::NoFrame);
        setTabChangesFocus(false);
        setCursorWidth(1);
        setMouseTracking(true), viewport()->setMouseTracking(true);
        QPalette p = palette();
        p.setColor(QPalette::Base, Qt::white), p.setColor(QPalette::Text, Qt::black), setPalette(p);
        connect(this, &QTextEdit::cursorPositionChanged, this, [this] { update(), viewport()->update(); });
        connect(horizontalScrollBar(), &QScrollBar::valueChanged, this, [this] { update(); });
    }

    void fresh() {
        auto *d = new QTextDocument(this);
        QFont f(QStringLiteral("Calibri"));
        f.setPointSize(11);
        d->setDefaultFont(f);
        d->setDocumentMargin(0), d->setIndentWidth(48);
        QTextOption o = d->defaultTextOption();
        o.setTabStopDistance(48), d->setDefaultTextOption(o);
        const QPointer<QTextDocument> old = document();
        setDocument(d);
        if (old && old->parent() == this) old->deleteLater();
        lay();
    }

    qreal zoom() const { return scale; }
    void setZoom(qreal z) { scale = z, lay(), emit zoomed(z); }

    void lay() {
        auto *d = document();
        const bool was = d->isModified(), undo = d->isUndoRedoEnabled();
        ink = QImage(1, 1, QImage::Format_RGB32);
        ink.setDotsPerMeterX(qRound(96 * scale / .0254)), ink.setDotsPerMeterY(qRound(96 * scale / .0254));
        const qreal l = wrap == Rule ? page.left / 15. : 12, r = wrap == Rule ? page.right / 15. : 12;
        auto f = d->rootFrame()->frameFormat();
        if (f.leftMargin() != l || f.rightMargin() != r || f.topMargin() != 16) {
            if (undo && !d->isUndoAvailable()) d->setUndoRedoEnabled(false);
            f.setLeftMargin(l), f.setRightMargin(r), f.setTopMargin(16), f.setBottomMargin(24), d->rootFrame()->setFrameFormat(f);
            d->setUndoRedoEnabled(undo), d->setModified(was);
        }
        d->documentLayout()->setPaintDevice(&ink);
        setLineWrapMode(wrap == Rule ? FixedPixelWidth : wrap == Window ? WidgetWidth : NoWrap);
        if (wrap == Rule) setLineWrapColumnOrWidth(sheet());
        margins();
        d->markContentsDirty(0, d->characterCount());
        viewport()->update(), update();
    }

    int sheet() const { return qRound(page.wide / 15. * scale); }
    qreal room() const { return wrap == Rule ? (page.wide - page.left - page.right) / 15. : viewport()->width() / scale - 24; }

    template<typename F> void blocks(F f) {
        QTextCursor c = textCursor();
        const int a = c.selectionStart(), b = c.selectionEnd();
        c.beginEditBlock();
        for (auto k = document()->findBlock(a); k.isValid() && k.position() <= b; k = k.next()) {
            if (k.position() == b && a != b) break;
            QTextCursor q(k);
            auto m = k.blockFormat();
            f(q, m);
        }
        c.endEditBlock();
        viewport()->update(), update();
    }

    QTextCursor picture() const {
        const auto c = textCursor();
        return c.selectionEnd() - c.selectionStart() == 1 && c.charFormat().isImageFormat() ? c : QTextCursor();
    }
    void insert(const QImage &i) {
        QTextImageFormat f;
        f.setName(rtf::keep(document(), i));
        const qreal k = std::min(1., room() / i.width());
        f.setWidth(i.width() * k), f.setHeight(i.height() * k);
        textCursor().insertImage(f);
    }
    void resize(const QTextCursor &c, QSizeF s) {
        auto f = c.charFormat().toImageFormat();
        f.setWidth(std::max(8., s.width())), f.setHeight(std::max(8., s.height()));
        QTextCursor q = c;
        q.setPosition(c.selectionStart()), q.setPosition(c.selectionEnd(), QTextCursor::KeepAnchor), q.setCharFormat(f);
    }

    QMimeData *createMimeDataFromSelection() const override {
        QTextDocument d;
        d.setDefaultFont(document()->defaultFont()), d.setIndentWidth(48);
        QTextCursor(&d).insertFragment(textCursor().selection());
        const QByteArray b = rtf::write(&d, {}, document());
        auto *m = new QMimeData;
        m->setText(textCursor().selection().toPlainText());
        m->setData(QStringLiteral("text/rtf"), b), m->setData(QStringLiteral("application/rtf"), b), m->setData(QStringLiteral("text/html"), textCursor().selection().toHtml().toUtf8());
        if (const auto p = picture(); !p.isNull()) m->setImageData(rtf::picture(document(), p.charFormat().toImageFormat()));
        return m;
    }
    bool canInsertFromMimeData(const QMimeData *m) const override { return m->hasImage() || m->hasFormat(QStringLiteral("text/rtf")) || QTextEdit::canInsertFromMimeData(m); }
    void insertFromMimeData(const QMimeData *m) override {
        for (const auto *k : {"text/rtf", "application/rtf"})
            if (const auto b = m->data(QLatin1String(k)); rtf::is(b)) { textCursor().removeSelectedText(); return rtf::read(b, textCursor()), ensureCursorVisible(); }
        if (const QImage i = m->hasImage() ? qvariant_cast<QImage>(m->imageData()) : QImage(); !i.isNull()) return insert(i);
        QTextEdit::insertFromMimeData(m);
    }

signals:
    void zoomed(qreal z);
    void paragraph();

protected:
    static constexpr int Band = 24;

    void margins() {
        const int bar = verticalScrollBar()->isVisible() ? verticalScrollBar()->width() : 0, w = wrap == Rule ? std::max(0, (width() - bar - sheet()) / 2) : 0;
        const QMargins m(w, ruled ? Band : 0, wrap == Rule ? std::max(0, width() - bar - sheet() - w) : 0, 0);
        if (viewportMargins() != m) setViewportMargins(m);
        const auto side = wrap == None || (wrap == Rule && sheet() > width() - bar) ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff;
        if (horizontalScrollBarPolicy() != side) setHorizontalScrollBarPolicy(side);
    }
    void resizeEvent(QResizeEvent *e) override { QTextEdit::resizeEvent(e), margins(), update(); }

    bool event(QEvent *e) override {
        if (e->type() == QEvent::Paint) return ruler(), true;
        if (e->type() == QEvent::MouseButtonPress && press(static_cast<QMouseEvent *>(e))) return true;
        if (e->type() == QEvent::MouseMove && move(static_cast<QMouseEvent *>(e))) return true;
        if (e->type() == QEvent::MouseButtonRelease && held) return drop(static_cast<QMouseEvent *>(e)), true;
        if (e->type() == QEvent::MouseButtonDblClick && ruled && static_cast<QMouseEvent *>(e)->position().y() < Band) return emit paragraph(), true;
        return QTextEdit::event(e);
    }

    qreal zero() const { return viewport()->x() - horizontalScrollBar()->value() + (wrap == Rule ? page.left / 15. : 12) * scale; }

    void ruler() {
        QPainter p(this);
        p.fillRect(rect(), look::vertical(rect(), {{0, 0xffdce6f4}, {.35, 0xffcbd8ea}, {1, 0xffb9c9df}}));
        if (!ruled) return;
        const qreal o = zero(), w = room() * scale, u = Units[unit] * scale;
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF all(viewport()->x() - (wrap == Rule ? horizontalScrollBar()->value() : 0) + .5, 4.5, (wrap == Rule ? sheet() : viewport()->width()) - 1, 14);
        p.setPen(look::tone(0x9fb0c8)), p.setBrush(look::tone(0xd3dfee)), p.drawRect(all);
        p.fillRect(QRectF(o, 5, w, 13), look::tone(0xffffff));
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setFont(look::font(7)), p.setPen(look::tone(0x51617a));
        const int step = unit == Point ? 72 : unit == Pica ? 6 : 1, parts = unit == Inch || unit == Point ? 8 : unit == Pica ? 6 : 2;
        for (int k = -40 * parts; k < 80 * parts; ++k) {
            const qreal x = o + k * u * step / parts;
            if (x < all.left() + 4 || x > all.right() - 4) continue;
            if (k % parts == 0) { if (k) p.drawText(QRectF(x - 14, 4, 28, 15), Qt::AlignCenter, QString::number(std::abs(k / parts) * step)); }
            else { const int h = parts > 2 && k % (parts / 2) == 0 ? 5 : 2; p.drawLine(QPointF(x, 12 - (h + 1) / 2), QPointF(x, 12 + h / 2)); }
        }
        const auto b = textCursor().block();
        const auto f = b.blockFormat();
        p.setRenderHint(QPainter::Antialiasing);
        for (int i = 0; i < f.tabPositions().size(); ++i) {
            const qreal x = o + (held == Tab && i == which ? spot : f.tabPositions()[i].position) * scale;
            p.setPen(QPen(look::tone(0x22334d), 2)), p.drawLine(QPointF(x, 9), QPointF(x, 16)), p.drawLine(QPointF(x, 16), QPointF(x + 5, 16));
        }
        const qreal in = inset(b), first = held == First ? spot : in + f.textIndent(), left = held == Left || held == Both ? spot : in, right = held == Right ? spot : room() - f.rightMargin();
        mark(&p, o + (held == Both ? spot + f.textIndent() : first) * scale, false, held == First || held == Both);
        mark(&p, o + left * scale, true, held == Left || held == Both);
        mark(&p, o + right * scale, true, held == Right, false);
    }
    static void mark(QPainter *p, qreal x, bool up, bool hot, bool box = true) {
        QPolygonF q = up ? QPolygonF{{x, 11}, {x + 4.5, 15}, {x + 4.5, 18}, {x - 4.5, 18}, {x - 4.5, 15}} : QPolygonF{{x, 11}, {x + 4.5, 7}, {x + 4.5, 3}, {x - 4.5, 3}, {x - 4.5, 7}};
        p->setPen(QPen(look::tone(hot ? 0x3c7fb1 : 0x5b6f8e), 1));
        const QRectF r = q.boundingRect();
        p->setBrush(hot ? look::vertical(r, {{0, 0xffe5f4fc}, {1, 0xffa9dbf5}}) : look::vertical(r, {{0, 0xfffefefe}, {1, 0xffd2dce9}}));
        p->drawPolygon(q);
        if (up && box) p->drawRect(QRectF(x - 4.5, 18, 9, 4.5));
    }
    qreal inset(const QTextBlock &b) const { return b.textList() ? b.textList()->format().indent() * 48. + b.blockFormat().leftMargin() : b.blockFormat().leftMargin() + b.blockFormat().indent() * 48.; }

    enum Grip { Nothing, First, Left, Both, Right, Tab };
    Grip grip(QPointF q) const {
        const auto b = textCursor().block();
        const auto f = b.blockFormat();
        const qreal o = zero();
        auto near = [&](qreal v) { return std::abs(q.x() - o - v * scale) < 6; };
        const qreal in = inset(b);
        if (q.y() < 11 && near(in + f.textIndent())) return First;
        if (q.y() >= 18 && near(in)) return Both;
        if (q.y() >= 11 && near(in)) return Left;
        if (q.y() >= 9 && near(room() - f.rightMargin())) return Right;
        return Nothing;
    }
    bool press(QMouseEvent *e) {
        if (!ruled || e->button() != Qt::LeftButton || e->position().y() >= Band) return false;
        held = grip(e->position());
        const auto b = textCursor().block();
        const auto f = b.blockFormat();
        spot = held == First ? inset(b) + f.textIndent() : held == Right ? room() - f.rightMargin() : inset(b);
        if (held) return update(), true;
        const qreal x = (e->position().x() - zero()) / scale;
        if (x < 0 || x > room()) return true;
        auto l = f.tabPositions();
        which = -1;
        for (int i = 0; i < l.size(); ++i) if (std::abs(l[i].position - x) * scale < 6) which = i;
        if (which < 0) {
            l << QTextOption::Tab(snap(x), QTextOption::LeftTab);
            std::ranges::sort(l, {}, &QTextOption::Tab::position);
            blocks([&](QTextCursor &c, QTextBlockFormat &m) { m.setTabPositions(l), c.setBlockFormat(m); });
            for (int i = 0; i < l.size(); ++i) if (l[i].position == snap(x)) which = i;
        }
        held = Tab, spot = l[which].position;
        return true;
    }
    qreal snap(qreal x) const { const qreal u = Units[unit] / (unit == Point ? 1. / 4.5 : unit == Pica ? 2 : 16); return qRound(x / u) * u; }
    bool move(QMouseEvent *e) {
        if (!held) return false;
        spot = std::clamp(snap((e->position().x() - zero()) / scale), 0., room());
        off = e->position().y() > Band + 24;
        return update(), true;
    }
    void drop(QMouseEvent *) {
        const Grip g = std::exchange(held, Nothing);
        const qreal at = spot;
        const auto t = textCursor().block().blockFormat().tabPositions();
        blocks([&](QTextCursor &c, QTextBlockFormat &m) {
            const qreal in = inset(c.block());
            if (g == First) m.setTextIndent(at - in);
            else if (g == Left) m.setTextIndent(m.textIndent() + in - at), m.setLeftMargin(m.leftMargin() + at - in);
            else if (g == Both) m.setLeftMargin(m.leftMargin() + at - in);
            else if (g == Right) m.setRightMargin(room() - at);
            else if (g == Tab) {
                auto l = t;
                if (off) l.removeAt(which);
                else l[which].position = at;
                std::ranges::sort(l, {}, &QTextOption::Tab::position);
                m.setTabPositions(l);
            }
            c.setBlockFormat(m);
        });
        off = false;
    }

    QRectF frame(const QTextCursor &c) const {
        QTextCursor q(document());
        q.setPosition(c.selectionStart());
        const auto f = c.charFormat().toImageFormat();
        const auto b = q.block();
        const auto *l = b.layout();
        const auto n = l->lineForTextPosition(q.positionInBlock());
        if (!n.isValid()) return {};
        const QPointF o = document()->documentLayout()->blockBoundingRect(b).topLeft() - QPointF(horizontalScrollBar()->value(), verticalScrollBar()->value());
        const QSizeF s(f.width() * scale, f.height() * scale);
        return {o + QPointF(n.cursorToX(q.positionInBlock()), n.y() + n.ascent() - s.height()), s};
    }
    static QList<QPointF> knobs(const QRectF &r) { return {r.topLeft(), {r.center().x(), r.top()}, r.topRight(), {r.right(), r.center().y()}, r.bottomRight(), {r.center().x(), r.bottom()}, r.bottomLeft(), {r.left(), r.center().y()}}; }

    void paintEvent(QPaintEvent *e) override {
        const auto c = picture();
        if (c.isNull()) return QTextEdit::paintEvent(e);
        QTextEdit::paintEvent(e);
        QPainter p(viewport());
        const QRectF r = pull < 0 ? frame(c) : size;
        const QImage i = rtf::picture(document(), c.charFormat().toImageFormat());
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        if (pull < 0) p.drawImage(r, i);
        else p.setOpacity(.5), p.drawImage(r, i), p.setOpacity(1);
        p.setPen(QPen(look::tone(0x5b6f8e), 1, Qt::DashLine)), p.setBrush(Qt::NoBrush), p.drawRect(r);
        p.setPen(QColor(0x3c5a86)), p.setBrush(QColor(0xeaf3fd));
        for (const auto &k : knobs(r)) p.drawRect(QRectF(k - QPointF(3, 3), QSizeF(6, 6)));
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton) {
            if (const auto c = picture(); !c.isNull()) {
                const auto r = frame(c);
                const auto l = knobs(r);
                for (int i = 0; i < 8; ++i) if (QRectF(l[i] - QPointF(6, 6), QSizeF(12, 12)).contains(e->position())) return pull = i, size = base = r, void();
            }
            const int at = document()->documentLayout()->hitTest(e->position() + QPointF(horizontalScrollBar()->value(), verticalScrollBar()->value()), Qt::ExactHit);
            for (int k : {at, at - 1}) {
                if (k < 0) continue;
                QTextCursor c(document());
                c.setPosition(k), c.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
                if (c.charFormat().isImageFormat() && frame(c).contains(e->position())) return setTextCursor(c);
            }
            if (const QString a = anchorAt(e->position().toPoint()); !a.isEmpty() && e->modifiers() & Qt::ControlModifier) return void(QDesktopServices::openUrl(QUrl(a)));
        }
        QTextEdit::mousePressEvent(e);
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (pull >= 0) {
            const QPointF q = e->position();
            size = base;
            if (pull == 0 || pull >= 6) size.setLeft(std::min(q.x(), base.right() - 8));
            if (pull >= 2 && pull <= 4) size.setRight(std::max(q.x(), base.left() + 8));
            if (pull <= 2) size.setTop(std::min(q.y(), base.bottom() - 8));
            if (pull >= 4 && pull <= 6) size.setBottom(std::max(q.y(), base.top() + 8));
            if (pull % 2 == 0) {
                const qreal k = std::max(size.width() / base.width(), size.height() / base.height());
                const QSizeF s = base.size() * k;
                if (pull == 0 || pull == 6) size.setLeft(size.right() - s.width()); else size.setRight(size.left() + s.width());
                if (pull <= 2) size.setTop(size.bottom() - s.height()); else size.setBottom(size.top() + s.height());
            }
            return viewport()->update();
        }
        if (const auto c = picture(); !c.isNull() && !e->buttons()) {
            const auto l = knobs(frame(c));
            static const Qt::CursorShape shapes[]{Qt::SizeFDiagCursor, Qt::SizeVerCursor, Qt::SizeBDiagCursor, Qt::SizeHorCursor};
            for (int i = 0; i < 8; ++i) if (QRectF(l[i] - QPointF(6, 6), QSizeF(12, 12)).contains(e->position())) return viewport()->setCursor(shapes[i % 4]);
        }
        viewport()->setCursor(Qt::IBeamCursor);
        QTextEdit::mouseMoveEvent(e);
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (pull < 0) return QTextEdit::mouseReleaseEvent(e);
        pull = -1;
        resize(picture(), size.size() / scale);
    }
    void wheelEvent(QWheelEvent *e) override {
        if (e->modifiers() & Qt::ControlModifier) return emit stepped(e->angleDelta().y() > 0 ? 1 : -1);
        QTextEdit::wheelEvent(e);
    }

signals:
    void stepped(int by);

private:
    QImage ink;
    qreal scale = 1, spot = 0;
    Grip held = Nothing;
    int which = -1, pull = -1;
    bool off = false;
    QRectF size, base;
};

static const QList<std::pair<const char *, QRgb>> Dyes{{"Black", 0x000000}, {"Dark gray", 0x404040}, {"Gray", 0x7f7f7f}, {"Light gray", 0xbfbfbf}, {"White", 0xffffff}, {"Dark red", 0x9b0000}, {"Red", 0xed1c24}, {"Orange", 0xff7f27}, {"Yellow", 0xfff200}, {"Light green", 0xa8e61d}, {"Green", 0x22b14c}, {"Dark green", 0x0b6623}, {"Aqua", 0x00b7ef}, {"Blue", 0x4d6df3}, {"Dark blue", 0x2f3699}, {"Purple", 0x6f3198}, {"Violet", 0xb5a5d5}, {"Pink", 0xffa3b1}, {"Tan", 0xe5aa7a}, {"Brown", 0x9c5a3c}};
static const QList<std::pair<const char *, QRgb>> Marks{{"Yellow", 0xffff00}, {"Bright green", 0x00ff00}, {"Turquoise", 0x00ffff}, {"Pink", 0xff00ff}, {"Blue", 0x0000ff}, {"Red", 0xff0000}, {"Dark blue", 0x000080}, {"Teal", 0x008080}, {"Green", 0x008000}, {"Violet", 0x800080}, {"Dark red", 0x800000}, {"Dark yellow", 0x808000}, {"Gray 50%", 0x808080}, {"Gray 25%", 0xc0c0c0}, {"Black", 0x000000}};

class WordPad : public QWidget {
    Q_OBJECT
public:
    explicit WordPad(const QString &path) {
        setAttribute(Qt::WA_DeleteOnClose);
        look::remember(this, QStringLiteral("wordpad"), {900, 700});
        setMinimumSize(420, 320);
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0), v->setSpacing(0);
        v->addWidget(bar = new Ribbon(this)), v->addWidget(text = new Editor, 1), v->addWidget(foot = new QWidget);
        foot->setFixedHeight(25), foot->setObjectName(QStringLiteral("foot")), foot->installEventFilter(this);
        auto *zoom = new ZoomBar(steps, foot);
        auto *f = new QHBoxLayout(foot);
        f->setContentsMargins(0, 1, 6, 0), f->addStretch(), f->addWidget(zoom);
        connect(zoom, &ZoomBar::changed, text, &Editor::setZoom);
        connect(text, &Editor::zoomed, zoom, &ZoomBar::setValue);
        connect(text, &Editor::stepped, this, &WordPad::step);
        connect(text, &Editor::paragraph, this, &WordPad::paragraph);
        text->wrap = Wrap(conf.value("wrap", Rule).toInt()), text->unit = conf.value("unit", Inch).toInt(), text->ruled = conf.value("ruler", true).toBool();
        foot->setVisible(conf.value("status", true).toBool());
        files(), home(), view();
        connect(text, &QTextEdit::currentCharFormatChanged, this, &WordPad::sync);
        connect(text, &QTextEdit::cursorPositionChanged, this, &WordPad::sync);
        connect(text, &QTextEdit::copyAvailable, this, &WordPad::sync);
        connect(QApplication::clipboard(), &QClipboard::dataChanged, this, &WordPad::sync);
        text->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(text, &QWidget::customContextMenuRequested, this, [this](QPoint p) {
            QMenu m(this);
            m.addActions({cut, copy, paste}), m.addSeparator();
            if (!text->picture().isNull()) m.addActions(photo->menu()->actions().mid(1));
            else m.addAction(para), m.addMenu(bullets->menu())->setText(tr("Lists"));
            m.exec(text->viewport()->mapToGlobal(p));
        });
        blank();
        if (!path.isEmpty()) load(path);
        text->setFocus();
    }

protected:
    void closeEvent(QCloseEvent *e) override { settle() ? e->accept() : e->ignore(); }
    bool eventFilter(QObject *o, QEvent *e) override {
        if (o != foot || e->type() != QEvent::Paint) return false;
        QPainter p(foot);
        p.fillRect(foot->rect(), look::vertical(foot->rect(), {{0, 0xfff5f9fd}, {1, 0xffe3ebf6}}));
        p.fillRect(0, 0, foot->width(), 1, look::tone(0xbccbdd));
        return false;
    }

private:
    inline static const QList<qreal> steps{.1, .25, .5, .75, 1, 1.25, 1.5, 2, 3, 4, 5};
    QSettings conf{QStringLiteral("heptane-wordpad")};
    Ribbon *bar;
    Editor *text;
    QWidget *foot;
    QString name, what;
    QFontComboBox *face;
    QComboBox *size;
    QAction *undo, *redo, *save, *cut, *copy, *paste, *para, *bullets, *photo, *bold, *italic, *under, *strike, *low, *high, *aligns[4];
    QColor ink = Qt::black, glow = QColor(0xffff00);
    QTextListFormat::Style last = QTextListFormat::ListDisc;
    QPointer<QDialog> box;
    std::unique_ptr<QPrinter> out;
    bool sense = false, whole = false, plain = false, busy = false;

    QAction *make(const QString &icon, const QString &t, const QKeySequence &key = {}, std::function<void()> f = {}, bool check = false) {
        auto *a = new QAction(icon.isEmpty() ? QIcon() : look::icon(icon), t, this);
        a->setShortcut(key), a->setCheckable(check);
        if (f) connect(a, &QAction::triggered, this, f);
        addAction(a);
        return a;
    }

    void step(int by) {
        int at = 0;
        for (int i = 0; i < steps.size(); ++i) if (steps[i] <= text->zoom() + .001) at = i;
        text->setZoom(steps[std::clamp<int>(at + by, 0, int(steps.size()) - 1)]);
    }

    static QString filters() { return tr("Rich Text Format (*.rtf);;Office Open XML Document (*.docx);;OpenDocument Text (*.odt);;Text Documents (*.txt)"); }

    void files() {
        auto kind = [this](const QString &t, const QString &note, const QString &ext, const QString &icon) {
            auto *a = make(icon, t, {}, [this, ext] { store({}, ext); });
            return a->setStatusTip(note), a;
        };
        auto *fresh = make("document-new", tr("&New"), QKeySequence::New, [this] { if (settle()) blank(); });
        auto *open = make("document-open", tr("&Open"), QKeySequence::Open, [this] {
            if (!settle()) return;
            const QString p = QFileDialog::getOpenFileName(this, tr("Open"), folder(), tr("All WordPad Documents (*.rtf *.docx *.odt *.doc *.txt);;") + filters() + tr(";;All Documents (*)"));
            if (!p.isEmpty()) load(p);
        });
        save = make("document-save", tr("&Save"), QKeySequence::Save, [this] { store(name, {}); });
        auto *as = make("document-save-as", tr("Save &as"), QKeySequence(Qt::Key_F12), [this] { store({}, {}); });
        auto *print = make("document-print", tr("&Print"), QKeySequence::Print, [this] { if (prints::ask(printer(), this, 0, text->textCursor().hasSelection())) lay(printer()); });
        auto *quick = make("document-print", tr("&Quick print"), {}, [this] { lay(printer()); });
        auto *before = make("document-print-preview", tr("Print pre&view"), {}, [this] { prints::preview(printer(), this, [this](QPrinter *p) { fit(), lay(p); }); });
        auto *now = make("document-print", tr("&Print"), {}, [print] { print->trigger(); });
        now->setStatusTip(tr("Select a printer, number of copies, and other printing options before printing."));
        quick->setStatusTip(tr("Send the document directly to the default printer without making changes."));
        before->setStatusTip(tr("Preview and make changes to pages before printing."));
        auto *setup = make("document-properties", tr("Page set&up"), {}, [this] { if (prints::setup(printer(), this)) fit(); });
        auto *mail = make("mail-message-new", tr("Send in &e-mail"), {}, [this] { if (!name.isEmpty() ? settle() : store({}, {})) QProcess::startDetached("xdg-email", {"--attach", name}); });
        auto *about = make("help-browser", tr("Abou&t WordPad"), {}, [] { QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall("org.heptane.Shell", "/Shell", "org.heptane.Shell", "About")); });
        auto *leave = make("dialog-close", tr("E&xit"), {}, [this] { close(); });
        auto *m = new AppMenu({{fresh, {}, {}}, {open, {}, {}}, {save, {}, {}},
                               {as, tr("Save a copy of the document"), {kind(tr("&Rich Text document"), tr("Save the document in the Rich Text file format."), "rtf", "application-rtf"), kind(tr("Office Open &XML document"), tr("Save the document in the Office Open XML file format."), "docx", "application-vnd.openxmlformats-officedocument.wordprocessingml.document"),
                                                                        kind(tr("Open&Document text"), tr("Save the document in the OpenDocument file format."), "odt", "application-vnd.oasis.opendocument.text"), kind(tr("&Plain text document"), tr("Save the document as plain text without line breaks or formatting."), "txt", "text-plain"), kind(tr("&Other formats"), tr("Open the Save As dialog box to select from all possible file types."), {}, "document-save-as")}},
                               {print, tr("Preview and print the document"), {now, quick, before}}, {setup, {}, {}}, {mail, {}, {}, true}, {about, {}, {}}, {leave, {}, {}}},
                              tr("Recent documents"), this);
        m->recent = [this] { return conf.value("recent").toStringList(); };
        m->open = [this](const QString &p) { if (settle()) load(p); };
        bar->setFile(m);
        bar->help = [about] { about->trigger(); };
        undo = make("edit-undo", tr("Undo"), QKeySequence::Undo, [this] { text->undo(); });
        redo = make("edit-redo", tr("Redo"), QKeySequence(Qt::CTRL | Qt::Key_Y), [this] { text->redo(); });
        connect(text, &QTextEdit::undoAvailable, undo, &QAction::setEnabled), connect(text, &QTextEdit::redoAvailable, redo, &QAction::setEnabled);
        undo->setEnabled(false), redo->setEnabled(false);
        bar->setQuick({save, undo, redo});
    }

    void style(const QTextCharFormat &f) { text->mergeCurrentCharFormat(f), text->setFocus(), sync(); }

    RibbonButton *tiny(QAction *a, std::function<void(QPainter *, const QRect &)> art, bool split = false) {
        auto *b = new RibbonButton(a, RibbonButton::Tiny, split);
        b->art = [art](QPainter *p, const QRect &r) { p->setPen(look::tone(0x1b2b45)), art(p, r); };
        return b;
    }
    static std::function<void(QPainter *, const QRect &)> letter(const QString &t, std::function<void(QFont &)> f, qreal size = 11) {
        return [=](QPainter *p, const QRect &r) {
            QFont x(QStringLiteral("Liberation Serif"));
            x.setPixelSize(qRound(size * 1.35)), f(x), p->setFont(x);
            p->drawText(r.adjusted(-4, -3, 4, 3), Qt::AlignCenter, t);
        };
    }
    static void lines(QPainter *p, const QRect &r, std::initializer_list<std::pair<int, int>> l) {
        int y = r.top() + 2;
        for (auto [a, b] : l) p->fillRect(r.left() + a, y, b - a, 1, look::tone(0x2a3a55)), y += 3;
    }

    QWidget *rows(const QList<QWidget *> &a, const QList<QWidget *> &b) {
        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        v->setContentsMargins(2, 6, 2, 0), v->setSpacing(6);
        for (const auto &l : {a, b}) {
            auto *h = new QHBoxLayout;
            h->setContentsMargins(0, 0, 0, 0), h->setSpacing(0);
            for (auto *q : l) if (q) h->addWidget(q); else h->addSpacing(4);
            h->addStretch(), v->addLayout(h);
        }
        v->addStretch();
        return w->setFixedHeight(66), w;
    }

    QMenu *dyes(const QList<std::pair<const char *, QRgb>> &l, int cols, const QString &none, bool more, std::function<void(QColor)> f) {
        QStringList names;
        for (auto [n, c] : l) names << tr(n);
        auto *g = new Gallery(cols, {22, 22}, names, [l](QPainter *p, const QRect &r, int i) { p->fillRect(r.adjusted(4, 4, -4, -4), QColor(l[i].second)), p->setPen(QColor(0xa3b3c8)), p->setBrush(Qt::NoBrush), p->drawRect(r.adjusted(3, 3, -4, -4)); });
        connect(g, &Gallery::picked, this, [l, f](int i) { f(QColor(l[i].second)); });
        auto *m = Gallery::menu(g, this);
        auto *a = new QAction(none, m);
        connect(a, &QAction::triggered, this, [f] { f({}); });
        m->insertAction(m->actions().value(0), a);
        if (more) m->addAction(tr("&More colors..."), this, [this, f] { if (const auto c = QColorDialog::getColor(ink, this, tr("Edit Colors")); c.isValid()) f(c); });
        return m;
    }

    void home() {
        const int tab = bar->tab(tr("Home"));
        paste = make("edit-paste", tr("Paste"), QKeySequence::Paste, [this] { text->paste(); });
        cut = make("edit-cut", tr("Cut"), QKeySequence::Cut, [this] { text->cut(); });
        copy = make("edit-copy", tr("Copy"), QKeySequence::Copy, [this] { text->copy(); });
        auto *stick = new QAction(paste->icon(), paste->text(), this);
        connect(stick, &QAction::triggered, paste, &QAction::trigger);
        auto *from = new QMenu(this);
        from->addAction(paste), from->addAction(tr("Paste &special"), this, [this] { special(); });
        stick->setMenu(from);
        auto *g = bar->group(tab, tr("Clipboard"), "edit-paste", 0);
        g->addWidget(new RibbonButton(stick, RibbonButton::Large, true)), g->addWidget(Ribbon::stack({new RibbonButton(cut, RibbonButton::Small), new RibbonButton(copy, RibbonButton::Small)}));

        g = bar->group(tab, tr("Font"), "preferences-desktop-font", 4);
        face = new QFontComboBox;
        face->setFixedWidth(140), face->setFontFilters(QFontComboBox::ScalableFonts), face->setMaxVisibleItems(18);
        connect(face, &QComboBox::activated, this, [this] { if (busy) return; QTextCharFormat f; f.setFontFamilies({face->currentFont().family()}), style(f); });
        connect(face->lineEdit(), &QLineEdit::returnPressed, this, [this] { QTextCharFormat f; f.setFontFamilies({face->currentText()}), style(f); });
        size = new QComboBox;
        size->setEditable(true), size->setFixedWidth(50), size->setMaxVisibleItems(18);
        for (int i : sizes) size->addItem(QString::number(i));
        auto sized = [this] { if (const qreal n = QLocale().toDouble(size->currentText()); n >= 1 && n <= 1638) { QTextCharFormat f; f.setFontPointSize(qRound(n * 2) / 2.), style(f); } else sync(); };
        connect(size, &QComboBox::activated, this, sized), connect(size->lineEdit(), &QLineEdit::returnPressed, this, sized);
        auto *grow = make({}, tr("Grow font"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Greater), [this] { nudge(1); });
        auto *shrink = make({}, tr("Shrink font"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Less), [this] { nudge(-1); });
        bold = make({}, tr("Bold"), QKeySequence::Bold, [this] { QTextCharFormat f; f.setFontWeight(bold->isChecked() ? QFont::Bold : QFont::Normal), style(f); }, true);
        italic = make({}, tr("Italic"), QKeySequence::Italic, [this] { QTextCharFormat f; f.setFontItalic(italic->isChecked()), style(f); }, true);
        under = make({}, tr("Underline"), QKeySequence::Underline, [this] { QTextCharFormat f; f.setFontUnderline(under->isChecked()), style(f); }, true);
        strike = make({}, tr("Strikethrough"), {}, [this] { QTextCharFormat f; f.setFontStrikeOut(strike->isChecked()), style(f); }, true);
        low = make({}, tr("Subscript"), QKeySequence(Qt::CTRL | Qt::Key_Equal), [this] { QTextCharFormat f; f.setVerticalAlignment(low->isChecked() ? QTextCharFormat::AlignSubScript : QTextCharFormat::AlignNormal), style(f); }, true);
        high = make({}, tr("Superscript"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Plus), [this] { QTextCharFormat f; f.setVerticalAlignment(high->isChecked() ? QTextCharFormat::AlignSuperScript : QTextCharFormat::AlignNormal), style(f); }, true);
        auto tinted = [this](bool back, QColor c) {
            if (back) { if (c.isValid()) glow = c; } else ink = c.isValid() ? c : QColor(Qt::black);
            QTextCursor q = text->textCursor();
            QTextCharFormat f;
            if (c.isValid()) back ? f.setBackground(c) : f.setForeground(c);
            else back ? f.setBackground(QBrush(Qt::NoBrush)) : f.setForeground(QBrush(Qt::NoBrush));
            style(f);
        };
        auto *tint = make({}, tr("Text color"), {}, [=, this] { tinted(false, ink); });
        tint->setMenu(dyes(Dyes, 5, tr("&Automatic"), true, [=](QColor c) { tinted(false, c); }));
        auto *light = make({}, tr("Text highlight color"), {}, [=, this] { tinted(true, glow); });
        light->setMenu(dyes(Marks, 5, tr("&No color"), false, [=](QColor c) { tinted(true, c); }));
        auto big = [](bool up) { return [up](QPainter *p, const QRect &r) {
            QFont x(QStringLiteral("Liberation Serif"));
            x.setPixelSize(up ? 16 : 13), p->setFont(x);
            p->drawText(r.adjusted(-3, 0, -3, 1), Qt::AlignCenter | Qt::AlignBottom, QStringLiteral("A"));
            p->setRenderHint(QPainter::Antialiasing), p->setPen(Qt::NoPen), p->setBrush(look::tone(0x2b6cc4));
            const QPointF c(r.right() - 1, r.top() + 4);
            p->drawPolygon(up ? QPolygonF{{c.x() - 3, c.y() + 2}, {c.x() + 3, c.y() + 2}, {c.x(), c.y() - 2}} : QPolygonF{{c.x() - 3, c.y() - 2}, {c.x() + 3, c.y() - 2}, {c.x(), c.y() + 2}});
        }; };
        auto script = [](bool up) { return [up](QPainter *p, const QRect &r) {
            QFont x(QStringLiteral("Liberation Serif"));
            x.setPixelSize(15), p->setFont(x), p->drawText(r.adjusted(-2, -3, -5, 2), Qt::AlignCenter, QStringLiteral("x"));
            x.setPixelSize(9), p->setFont(x), p->setPen(look::tone(0x2b6cc4)), p->drawText(QRect(r.right() - 6, up ? r.top() - 1 : r.top() + 7, 8, 10), Qt::AlignCenter, QStringLiteral("2"));
        }; };
        g->addWidget(rows({face, nullptr, size, nullptr, tiny(grow, big(true)), tiny(shrink, big(false))},
                          {tiny(bold, letter(QStringLiteral("B"), [](QFont &f) { f.setBold(true); }, 12)), tiny(italic, letter(QStringLiteral("I"), [](QFont &f) { f.setItalic(true), f.setBold(true); }, 12)), tiny(under, letter(QStringLiteral("U"), [](QFont &f) { f.setUnderline(true); }, 12)),
                           tiny(strike, letter(QStringLiteral("abc"), [](QFont &f) { f.setStrikeOut(true); }, 9)), tiny(low, script(false)), tiny(high, script(true)), nullptr,
                           tiny(light, [this](QPainter *p, const QRect &r) {
                               p->setRenderHint(QPainter::Antialiasing);
                               p->setPen(QPen(QColor(0x55657d), 1)), p->setBrush([&] { const look::Day day; return look::vertical(QRectF(r), {{0, 0xfffdfdfd}, {1, 0xffb9c6d8}}); }());
                               p->drawPolygon(QPolygonF{{r.x() + 11., r.y() + 0.}, {r.x() + 15.5, r.y() + 4.}, {r.x() + 8.5, r.y() + 11.}, {r.x() + 4., r.y() + 7.}});
                               p->setBrush(glow), p->drawPolygon(QPolygonF{{r.x() + 4., r.y() + 7.}, {r.x() + 8.5, r.y() + 11.}, {r.x() + 3., r.y() + 11.}});
                               p->setRenderHint(QPainter::Antialiasing, false), p->fillRect(r.x(), r.y() + 13, 16, 3, glow);
                           }, true),
                           tiny(tint, [this](QPainter *p, const QRect &r) {
                               QFont x(QStringLiteral("Liberation Serif"));
                               x.setPixelSize(15), x.setBold(true), p->setFont(x), p->drawText(r.adjusted(0, -3, 0, -3), Qt::AlignCenter, QStringLiteral("A")), p->fillRect(r.x(), r.y() + 13, 16, 3, ink);
                           }, true)}));

        g = bar->group(tab, tr("Paragraph"), "format-justify-left", 3);
        auto dent = [](bool in) { return [in](QPainter *p, const QRect &r) {
            lines(p, r, {{0, 16}, {8, 16}, {8, 16}, {8, 16}, {0, 16}});
            p->setRenderHint(QPainter::Antialiasing), p->setPen(Qt::NoPen), p->setBrush(look::tone(0x2b6cc4));
            const qreal x = r.x() + (in ? 1 : 5), k = in ? 1 : -1, y = r.y() + 8.5;
            p->drawPolygon(QPolygonF{{x, y - 3.5}, {x + 4 * k, y}, {x, y + 3.5}});
        }; };
        auto *less = make({}, tr("Decrease indent"), {}, [this] { indent(-1); }), *more = make({}, tr("Increase indent"), {}, [this] { indent(1); });
        bullets = make({}, tr("Start a list"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_L), [this] { list(text->textCursor().currentList() ? 0 : last); }, true);
        static const int kinds[]{0, QTextListFormat::ListDisc, QTextListFormat::ListDecimal, QTextListFormat::ListLowerAlpha, QTextListFormat::ListUpperAlpha, QTextListFormat::ListLowerRoman, QTextListFormat::ListUpperRoman};
        auto *lists = new Gallery(3, {74, 74}, {tr("None"), tr("Bullet"), tr("Numbering"), tr("Alphabet - Lower case"), tr("Alphabet - Upper case"), tr("Roman numeral - Lower case"), tr("Roman numeral - Upper case")}, [](QPainter *p, const QRect &r, int i) {
            const QRect q = r.adjusted(5, 5, -5, -5);
            p->setPen(QColor(0xb7c4d6)), p->setBrush(Qt::white), p->drawRect(q.adjusted(0, 0, -1, -1));
            p->setPen(Qt::black);
            if (!i) return void(p->drawText(q, Qt::AlignCenter, tr("None")));
            static const QStringList t[]{{}, {"•", "•", "•"}, {"1.", "2.", "3."}, {"a.", "b.", "c."}, {"A.", "B.", "C."}, {"i.", "ii.", "iii."}, {"I.", "II.", "III."}};
            for (int k = 0; k < 3; ++k) p->drawText(QRect(q.x() + 4, q.y() + 4 + k * 18, 18, 18), Qt::AlignCenter, t[i][k]), p->fillRect(q.x() + 26, q.y() + 13 + k * 18, 30, 1, QColor(0x8090a8));
        });
        connect(lists, &Gallery::picked, this, [this](int i) { if (i) last = QTextListFormat::Style(kinds[i]); list(kinds[i]); });
        bullets->setMenu(Gallery::menu(lists, this));
        auto *space = make({}, tr("Line spacing"));
        auto *sm = new QMenu(this);
        auto *sg = new QActionGroup(this);
        for (qreal k : {1., 1.15, 1.5, 2.}) {
            auto *a = sm->addAction(QLocale().toString(k, 'f', k == 1.15 ? 2 : 1), this, [this, k] { text->blocks([k](QTextCursor &c, QTextBlockFormat &m) { m.setLineHeight(k * 100, QTextBlockFormat::ProportionalHeight), c.setBlockFormat(m); }); });
            a->setCheckable(true), a->setData(k), sg->addAction(a);
        }
        sm->addSeparator();
        auto *after = sm->addAction(tr("&Add 10pt space after paragraphs"), this, [this](bool on) { text->blocks([on](QTextCursor &c, QTextBlockFormat &m) { m.setBottomMargin(on ? 40 / 3. : 0), c.setBlockFormat(m); }); });
        after->setCheckable(true);
        connect(sm, &QMenu::aboutToShow, this, [this, sg, after] {
            const auto f = text->textCursor().blockFormat();
            const qreal k = f.lineHeightType() == QTextBlockFormat::ProportionalHeight ? f.lineHeight() / 100 : f.lineHeightType() ? 0 : 1;
            sg->setExclusive(false);
            for (auto *a : sg->actions()) a->setChecked(std::abs(a->data().toDouble() - k) < .01);
            sg->setExclusive(true), after->setChecked(f.bottomMargin() > 1);
        });
        space->setMenu(sm);
        para = make({}, tr("Paragraph..."), {}, [this] { paragraph(); });
        auto *side = new QActionGroup(this);
        const std::tuple<QString, Qt::Alignment, Qt::Key> ways[]{{tr("Align text left"), Qt::AlignLeft, Qt::Key_L}, {tr("Center"), Qt::AlignHCenter, Qt::Key_E}, {tr("Align text right"), Qt::AlignRight, Qt::Key_R}, {tr("Justify"), Qt::AlignJustify, Qt::Key_J}};
        QList<QWidget *> under_;
        for (int i = 0; i < 4; ++i) {
            aligns[i] = make({}, std::get<0>(ways[i]), QKeySequence(Qt::CTRL | std::get<2>(ways[i])), [this, a = std::get<1>(ways[i])] { text->blocks([a](QTextCursor &c, QTextBlockFormat &m) { m.setAlignment(a), c.setBlockFormat(m); }), sync(); }, true);
            side->addAction(aligns[i]);
            under_ << tiny(aligns[i], [i](QPainter *p, const QRect &r) {
                if (i == 0) lines(p, r, {{0, 15}, {0, 10}, {0, 15}, {0, 9}, {0, 13}});
                else if (i == 1) lines(p, r, {{0, 16}, {3, 13}, {0, 16}, {4, 12}, {1, 15}});
                else if (i == 2) lines(p, r, {{1, 16}, {6, 16}, {1, 16}, {7, 16}, {3, 16}});
                else lines(p, r, {{0, 16}, {0, 16}, {0, 16}, {0, 16}, {0, 16}});
            });
        }
        under_ << nullptr << tiny(para, [](QPainter *p, const QRect &r) { p->setPen(QColor(0x6b7f9c)), p->setBrush(Qt::white), p->drawRect(r.adjusted(1, 1, -2, -2)), p->fillRect(r.adjusted(2, 2, -2, -12), QColor(0x5b93d6)), lines(p, r.adjusted(4, 4, 0, 0), {{0, 8}, {2, 8}, {2, 8}}); });
        g->addWidget(rows({tiny(less, dent(false)), tiny(more, dent(true)), nullptr,
                           tiny(bullets, [](QPainter *p, const QRect &r) { p->setRenderHint(QPainter::Antialiasing), p->setPen(Qt::NoPen), p->setBrush(look::tone(0x2b6cc4)); for (int k = 0; k < 3; ++k) p->drawEllipse(QRectF(r.x() + 1, r.y() + 1.5 + k * 5, 3.4, 3.4)), p->fillRect(r.x() + 7, r.y() + 3 + k * 5, 9, 1, look::tone(0x2a3a55)); }, true),
                           tiny(space, [](QPainter *p, const QRect &r) {
                               lines(p, r.adjusted(7, 0, 0, 0), {{0, 9}, {0, 9}, {0, 9}, {0, 9}, {0, 9}});
                               p->setRenderHint(QPainter::Antialiasing), p->setPen(QPen(look::tone(0x2b6cc4), 1.3)), p->setBrush(look::tone(0x2b6cc4));
                               const qreal x = r.x() + 3, y = r.y();
                               p->drawLine(QPointF(x, y + 3), QPointF(x, y + 13)), p->setPen(Qt::NoPen);
                               p->drawPolygon(QPolygonF{{x - 3, y + 4}, {x + 3, y + 4}, {x, y}}), p->drawPolygon(QPolygonF{{x - 3, y + 12}, {x + 3, y + 12}, {x, y + 16}});
                           })}, under_));

        g = bar->group(tab, tr("Insert"), "insert-image", 2);
        photo = make("insert-image", tr("Picture"), {}, [this] { picture(false); });
        auto *pm = new QMenu(this);
        pm->addAction(photo->icon(), tr("&Picture"), this, [this] { picture(false); });
        auto *swap = pm->addAction(tr("&Change picture"), this, [this] { picture(true); }), *shape = pm->addAction(tr("&Resize picture"), this, [this] { reshape(); });
        connect(pm, &QMenu::aboutToShow, this, [this, swap, shape] { for (auto *a : {swap, shape}) a->setEnabled(!text->picture().isNull()); });
        photo->setMenu(pm);
        g->addWidget(new RibbonButton(photo, RibbonButton::Large, true));
        g->addWidget(new RibbonButton(make("heptane-paint", tr("Paint\ndrawing"), QKeySequence(Qt::CTRL | Qt::Key_D), [this] { drawing(); })));
        g->addWidget(new RibbonButton(make("view-calendar-day", tr("Date and\ntime"), {}, [this] { date(); })));

        g = bar->group(tab, tr("Editing"), "edit-find", 1);
        g->addWidget(Ribbon::stack({new RibbonButton(make("edit-find", tr("Find"), QKeySequence::Find, [this] { find(false); }), RibbonButton::Small), new RibbonButton(make("edit-find-replace", tr("Replace"), QKeySequence(Qt::CTRL | Qt::Key_H), [this] { find(true); }), RibbonButton::Small),
                                    new RibbonButton(make("edit-select-all", tr("Select all"), QKeySequence::SelectAll, [this] { text->selectAll(); }), RibbonButton::Small)}));
        make({}, {}, QKeySequence(Qt::Key_F3), [this] { what.isEmpty() ? find(false) : void(next()); });
    }

    void view() {
        const int tab = bar->tab(tr("View"));
        auto *g = bar->group(tab, tr("Zoom"));
        g->addWidget(new RibbonButton(make("zoom-in", tr("Zoom\nin"), {}, [this] { step(1); })));
        g->addWidget(new RibbonButton(make("zoom-out", tr("Zoom\nout"), {}, [this] { step(-1); })));
        g->addWidget(new RibbonButton(make("zoom-original", tr("100\n%"), {}, [this] { text->setZoom(1); })));
        g = bar->group(tab, tr("Show or hide"));
        auto check = [this](const QString &t, bool on, std::function<void(bool)> f) {
            auto *c = new QCheckBox(t);
            c->setChecked(on), c->setFixedHeight(22), c->setFocusPolicy(Qt::NoFocus);
            connect(c, &QCheckBox::toggled, this, f);
            return c;
        };
        g->addSpacing(4);
        g->addWidget(Ribbon::stack({check(tr("Ruler"), text->ruled, [this](bool on) { conf.setValue("ruler", on), text->ruled = on, text->lay(); }), check(tr("Status bar"), !foot->isHidden(), [this](bool on) { conf.setValue("status", on), foot->setVisible(on); })}));
        g = bar->group(tab, tr("Settings"));
        auto pick = [this](const QString &icon, const QString &t, const QStringList &l, int now, std::function<void(int)> f) {
            auto *a = make(icon, t);
            auto *m = new QMenu(this);
            auto *k = new QActionGroup(this);
            for (int i = 0; i < l.size(); ++i) {
                auto *x = m->addAction(l[i], this, [f, i] { f(i); });
                x->setCheckable(true), x->setChecked(i == now), k->addAction(x);
            }
            a->setMenu(m);
            return new RibbonButton(a, RibbonButton::Small);
        };
        g->addWidget(Ribbon::stack({pick("format-justify-fill", tr("Word wrap"), {tr("&No wrap"), tr("Wrap to &window"), tr("Wrap to &ruler")}, text->wrap, [this](int i) { conf.setValue("wrap", i), text->wrap = Wrap(i), text->lay(); }),
                                    pick("measure", tr("Measurement units"), {tr("&Inches"), tr("&Centimeters"), tr("&Points"), tr("P&icas")}, text->unit, [this](int i) { conf.setValue("unit", i), text->unit = i, text->update(); })}));
        bar->go(0);
    }

    inline static const QList<int> sizes{8, 9, 10, 11, 12, 14, 16, 18, 20, 22, 24, 26, 28, 36, 48, 72};
    void nudge(int by) {
        const qreal now = text->currentCharFormat().fontPointSize() > 0 ? text->currentCharFormat().fontPointSize() : 11;
        qreal to = now + by * (now >= 80 ? 10 : 1);
        if (by > 0) { for (int s : sizes) if (s > now) { to = s; break; } } else for (int s : sizes) if (s < now && now <= 72) to = s;
        QTextCharFormat f;
        f.setFontPointSize(std::max(1., to)), style(f);
    }

    void indent(int by) {
        text->blocks([by](QTextCursor &c, QTextBlockFormat &m) {
            if (auto *l = c.currentList()) {
                auto f = l->format();
                if (f.indent() + by < 1) return;
                f.setIndent(f.indent() + by), c.createList(f);
            } else m.setLeftMargin(std::max(0., m.leftMargin() + by * 48)), c.setBlockFormat(m);
        });
        sync();
    }

    void list(int kind) {
        QTextList *l = nullptr;
        text->blocks([&](QTextCursor &c, QTextBlockFormat &m) {
            if (auto *was = c.currentList()) was->remove(c.block()), m = c.blockFormat(), m.setIndent(0), c.setBlockFormat(m);
            if (!kind) return;
            m.setLeftMargin(0), m.setTextIndent(0), c.setBlockFormat(m);
            if (l) return l->add(c.block());
            QTextListFormat f;
            f.setStyle(QTextListFormat::Style(kind)), f.setIndent(1), l = c.createList(f);
        });
        sync();
    }

    void sync() {
        busy = true;
        const auto f = text->currentCharFormat();
        const QFont d = text->document()->defaultFont();
        face->lineEdit()->setText(f.fontFamilies().toStringList().value(0, d.family()));
        size->lineEdit()->setText(QLocale().toString(f.fontPointSize() > 0 ? f.fontPointSize() : d.pointSizeF()));
        bold->setChecked(f.fontWeight() > QFont::Medium), italic->setChecked(f.fontItalic()), under->setChecked(f.fontUnderline()), strike->setChecked(f.fontStrikeOut());
        low->setChecked(f.verticalAlignment() == QTextCharFormat::AlignSubScript), high->setChecked(f.verticalAlignment() == QTextCharFormat::AlignSuperScript);
        bullets->setChecked(text->textCursor().currentList());
        const auto a = text->textCursor().blockFormat().alignment();
        aligns[a & Qt::AlignHCenter ? 1 : a & Qt::AlignRight ? 2 : a & Qt::AlignJustify ? 3 : 0]->setChecked(true);
        const bool some = text->textCursor().hasSelection();
        cut->setEnabled(some), copy->setEnabled(some), paste->setEnabled(text->canPaste());
        busy = false;
    }

    void blank() {
        name.clear(), plain = false;
        text->page = {}, text->fresh();
        QTextBlockFormat b;
        b.setLineHeight(115, QTextBlockFormat::ProportionalHeight), b.setBottomMargin(40 / 3.);
        text->textCursor().setBlockFormat(b);
        ready();
    }
    void ready() {
        text->document()->clearUndoRedoStacks(), text->document()->setModified(false);
        text->moveCursor(QTextCursor::Start);
        connect(text->document(), &QTextDocument::modificationChanged, this, &QWidget::setWindowModified);
        bar->setTitle(tr("%1 - WordPad").arg(name.isEmpty() ? tr("Document") : QFileInfo(name).fileName()));
        sync();
    }
    void note() {
        auto l = conf.value("recent").toStringList();
        l.removeAll(name), l.prepend(name);
        conf.setValue("recent", l.mid(0, 9));
    }
    QString folder() const { return name.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) : QFileInfo(name).path(); }

    static QString convert(const QString &from, const QString &ext, const QString &into) {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        QProcess p;
        QEventLoop l;
        QObject::connect(&p, &QProcess::finished, &l, &QEventLoop::quit), QObject::connect(&p, &QProcess::errorOccurred, &l, &QEventLoop::quit);
        QTimer::singleShot(90000, &l, &QEventLoop::quit);
        p.start(QStringLiteral("soffice"), {QStringLiteral("-env:UserInstallation=file://") + QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/heptane-convert"), QStringLiteral("--headless"), QStringLiteral("--convert-to"), ext, QStringLiteral("--outdir"), into, from});
        l.exec(QEventLoop::ExcludeUserInputEvents);
        p.kill(), p.waitForFinished(1000);
        QApplication::restoreOverrideCursor();
        const QString to = into + u'/' + QFileInfo(from).completeBaseName() + u'.' + ext;
        return QFile::exists(to) ? to : QString();
    }

    void load(QString p) {
        p = QFileInfo(p).absoluteFilePath();
        QFile f(p);
        if (!f.open(QIODevice::ReadOnly)) return void(QMessageBox::warning(this, tr("WordPad"), look::path(p) + u'\n' + (f.exists() ? tr("Access is denied.") : tr("File not found.\nCheck the file name and try again."))));
        QByteArray b = f.readAll();
        const bool pack = b.startsWith("PK") || b.startsWith("\xD0\xCF\x11\xE0");
        if (pack) {
            QTemporaryDir dir;
            QFile r(convert(p, QStringLiteral("rtf"), dir.path()));
            if (r.fileName().isEmpty() || !r.open(QIODevice::ReadOnly)) return void(QMessageBox::warning(this, tr("WordPad"), look::path(p) + u'\n' + tr("WordPad cannot open this document.")));
            b = r.readAll();
        }
        text->page = {}, text->fresh();
        plain = !rtf::is(b);
        if (plain) {
            QStringDecoder d(QStringConverter::encodingForData(b).value_or(QStringConverter::Utf8));
            QString t = d(b);
            if (d.hasError()) t = QString::fromLatin1(b);
            QTextCharFormat c;
            c.setFontFamilies({QStringLiteral("Courier New")}), c.setFontPointSize(10);
            text->textCursor().insertText(t.remove(u'\r'), c);
        } else rtf::read(b, text->textCursor(), &text->page), text->lay();
        name = p, note(), ready();
    }

    bool store(QString p, QString ext) {
        if (p.isEmpty()) {
            const QStringList all = filters().split(QStringLiteral(";;"));
            if (ext.isEmpty()) ext = QFileInfo(name).suffix().toLower();
            QString pick = all.value(ext == u"docx" ? 1 : ext == u"odt" ? 2 : ext == u"txt" ? 3 : 0);
            p = QFileDialog::getSaveFileName(this, tr("Save As"), folder() + u'/' + (name.isEmpty() ? tr("Document") : QFileInfo(name).completeBaseName()) + u'.' + pick.section(u'.', -1).chopped(1), all.join(QStringLiteral(";;")), &pick);
            if (p.isEmpty()) return false;
            if (QFileInfo(p).suffix().isEmpty()) p += u'.' + pick.section(u'.', -1).chopped(1);
        }
        ext = QFileInfo(p).suffix().toLower();
        const bool bare = ext == u"txt" || (plain && p == name);
        if (bare && !(plain && p == name) && QMessageBox::warning(this, tr("WordPad"), tr("You are about to save the document in a Text-Only format, which will remove all formatting. Are you sure you want to do this?"), QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) return false;
        QByteArray b = bare ? text->toPlainText().toUtf8() : rtf::write(text->document(), text->page);
        if (!bare && (ext == u"docx" || ext == u"odt" || ext == u"doc")) {
            QTemporaryDir dir;
            QFile w(dir.filePath(QStringLiteral("document.rtf")));
            QDir(dir.path()).mkdir(QStringLiteral("out"));
            if (w.open(QIODevice::WriteOnly)) w.write(b), w.close();
            QFile r(convert(w.fileName(), ext, dir.filePath(QStringLiteral("out"))));
            if (r.fileName().isEmpty() || !r.open(QIODevice::ReadOnly)) return QMessageBox::critical(this, tr("WordPad"), tr("The document could not be saved in this format.")), false;
            b = r.readAll();
        }
        QSaveFile f(p);
        f.setDirectWriteFallback(true);
        if (!f.open(QIODevice::WriteOnly) || f.write(b) != b.size() || !f.commit()) return QMessageBox::critical(this, tr("WordPad"), look::path(p) + u'\n' + f.errorString()), false;
        name = p, plain = bare, note();
        text->document()->setModified(false);
        bar->setTitle(tr("%1 - WordPad").arg(QFileInfo(name).fileName()));
        return true;
    }

    bool settle() {
        if (!text->document()->isModified() || (name.isEmpty() && text->document()->isEmpty())) return true;
        const auto r = look::ask(this, tr("WordPad"), tr("Do you want to save changes to %1?").arg(name.isEmpty() ? tr("Document") : QFileInfo(name).fileName()), {{tr("&Save"), QMessageBox::Save}, {tr("Do&n't Save"), QMessageBox::Discard}, {tr("Cancel"), QMessageBox::Cancel}});
        return r == QMessageBox::Discard || (r == QMessageBox::Save && store(name, {}));
    }

    QPrinter *printer() {
        if (!out) out = std::make_unique<QPrinter>(QPrinter::HighResolution);
        const auto &g = text->page;
        const QSizeF s(g.wide / 20., g.high / 20.);
        const bool side = s.width() > s.height();
        out->setPageLayout(QPageLayout(QPageSize(side ? s.transposed() : s, QPageSize::Point, {}, QPageSize::FuzzyMatch), side ? QPageLayout::Landscape : QPageLayout::Portrait, QMarginsF(g.left, g.top, g.right, g.bottom) / 20., QPageLayout::Point));
        out->setDocName(name.isEmpty() ? tr("Document") : QFileInfo(name).fileName());
        return out.get();
    }
    void fit() {
        const auto l = out->pageLayout();
        const auto s = l.fullRectPoints().size();
        const auto m = l.margins(QPageLayout::Point);
        const rtf::Page g{s.width() * 20, s.height() * 20, qRound(m.left() * 20), qRound(m.top() * 20), qRound(m.right() * 20), qRound(m.bottom() * 20)};
        if (std::memcmp(&g, &text->page, sizeof g)) text->page = g, text->document()->setModified(true), text->lay();
    }
    void lay(QPrinter *p) {
        std::unique_ptr<QTextDocument> d(text->document()->clone());
        if (p->printRange() == QPrinter::Selection) d->clear(), QTextCursor(d.get()).insertFragment(text->textCursor().selection());
        auto f = d->rootFrame()->frameFormat();
        f.setMargin(0), f.setLeftMargin(0), f.setRightMargin(0), f.setTopMargin(0), f.setBottomMargin(0), d->rootFrame()->setFrameFormat(f);
        d->documentLayout()->setPaintDevice(nullptr);
        d->setPageSize(QSizeF(p->pageLayout().paintRectPoints().size()) * 96 / 72. + QSizeF(2, 0));
        d->print(p);
    }

    QDialog *ask(const QString &title) {
        delete box;
        box = new QDialog(this);
        box->setAttribute(Qt::WA_DeleteOnClose), box->setWindowTitle(title);
        return box;
    }

    void special() {
        const auto *m = QApplication::clipboard()->mimeData();
        auto *d = ask(tr("Paste Special"));
        auto *g = new QGridLayout(d);
        auto *l = new QListWidget;
        l->setMinimumSize(260, 110);
        if (m->hasFormat(QStringLiteral("text/rtf"))) l->addItem(tr("Rich Text (RTF)"));
        if (m->hasText()) l->addItem(tr("Unformatted Text"));
        if (m->hasImage()) l->addItem(tr("Picture"));
        l->setCurrentRow(0);
        auto *ok = new QPushButton(tr("OK")), *no = new QPushButton(tr("Cancel"));
        ok->setDefault(true), ok->setEnabled(l->count());
        auto *as = new QLabel(tr("&As:"));
        as->setBuddy(l);
        g->addWidget(as, 0, 0), g->addWidget(l, 1, 0, 3, 1), g->addWidget(ok, 1, 1), g->addWidget(no, 2, 1);
        connect(no, &QPushButton::clicked, d, &QDialog::close);
        connect(ok, &QPushButton::clicked, d, [=, this] {
            const QString t = l->currentItem()->text();
            const auto *m = QApplication::clipboard()->mimeData();
            if (t == tr("Unformatted Text")) text->textCursor().insertText(m->text());
            else if (t == tr("Picture")) text->insert(qvariant_cast<QImage>(m->imageData()));
            else text->paste();
            d->close();
        });
        g->setSizeConstraint(QLayout::SetFixedSize), d->show();
    }

    void picture(bool swap) {
        const QString p = QFileDialog::getOpenFileName(this, tr("Select Picture"), QStandardPaths::writableLocation(QStandardPaths::PicturesLocation), tr("All Pictures (*.png *.jpg *.jpeg *.bmp *.gif *.tif *.tiff *.webp *.ico);;All Files (*)"));
        if (p.isEmpty()) return;
        QImageReader r(p);
        r.setAutoTransform(true);
        const QImage i = r.read();
        if (i.isNull()) return void(QMessageBox::warning(this, tr("WordPad"), look::path(p) + u'\n' + tr("WordPad cannot read this picture.")));
        if (const auto c = text->picture(); swap && !c.isNull()) {
            const auto f = c.charFormat().toImageFormat();
            text->insert(i);
            QTextCursor q = text->textCursor();
            q.movePosition(QTextCursor::PreviousCharacter, QTextCursor::KeepAnchor);
            text->resize(q, {f.width(), f.width() * i.height() / i.width()});
        } else text->insert(i);
        text->setFocus();
    }

    void reshape() {
        const auto c = text->picture();
        const auto f = c.charFormat().toImageFormat();
        const QImage i = rtf::picture(text->document(), f);
        if (c.isNull() || i.isNull()) return;
        auto *d = ask(tr("Resize"));
        auto *g = new QGridLayout(d);
        auto spin = [&](qreal v) { auto *s = new QSpinBox; s->setRange(1, 1000), s->setValue(qRound(v)); return s; };
        auto *w = spin(f.width() * 100 / i.width()), *h = spin(f.height() * 100 / i.height());
        auto *lock = new QCheckBox(tr("&Lock aspect ratio"));
        lock->setChecked(true);
        g->addWidget(new QLabel(tr("Horizontal (%):")), 0, 0), g->addWidget(w, 0, 1), g->addWidget(new QLabel(tr("Vertical (%):")), 1, 0), g->addWidget(h, 1, 1), g->addWidget(lock, 2, 0, 1, 2);
        connect(w, &QSpinBox::valueChanged, d, [=](int v) { if (lock->isChecked()) h->setValue(v); });
        connect(h, &QSpinBox::valueChanged, d, [=](int v) { if (lock->isChecked()) w->setValue(v); });
        auto *b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        g->addWidget(b, 3, 0, 1, 2);
        connect(b, &QDialogButtonBox::rejected, d, &QDialog::close);
        connect(b, &QDialogButtonBox::accepted, d, [=, this] { text->resize(c, {i.width() * w->value() / 100., i.height() * h->value() / 100.}), d->close(); });
        g->setSizeConstraint(QLayout::SetFixedSize), d->show();
    }

    void drawing() {
        auto *t = new QTemporaryDir;
        const QString p = t->filePath(tr("Drawing.png"));
        QImage i(480, 320, QImage::Format_RGB32);
        const auto c = text->picture();
        if (!c.isNull()) i = rtf::picture(text->document(), c.charFormat().toImageFormat());
        else i.fill(Qt::white);
        i.save(p);
        const auto was = QFileInfo(p).lastModified();
        auto *run = new QProcess(this);
        connect(run, &QProcess::finished, this, [=, this] {
            if (const QImage n(p); QFileInfo(p).lastModified() != was && !n.isNull()) text->insert(n);
            delete t, run->deleteLater();
        });
        run->start(QStringLiteral("heptane-paint"), {p});
    }

    void date() {
        auto *d = ask(tr("Date and Time"));
        auto *g = new QGridLayout(d);
        auto *l = new QListWidget;
        const auto now = QDateTime::currentDateTime();
        for (const char *f : {"M/d/yyyy", "M/d/yy", "MM/dd/yy", "MM/dd/yyyy", "yy/MM/dd", "yyyy-MM-dd", "dd-MMM-yy", "dddd, MMMM dd, yyyy", "MMMM dd, yyyy", "dddd, dd MMMM, yyyy", "dd MMMM, yyyy", "h:mm:ss AP", "hh:mm:ss AP", "H:mm:ss", "HH:mm:ss"}) l->addItem(QLocale().toString(now, QLatin1String(f)));
        l->setCurrentRow(0), l->setMinimumSize(220, 220);
        auto *a = new QLabel(tr("&Available formats:"));
        a->setBuddy(l);
        auto *ok = new QPushButton(tr("OK")), *no = new QPushButton(tr("Cancel"));
        ok->setDefault(true);
        g->addWidget(a, 0, 0), g->addWidget(l, 1, 0, 3, 1), g->addWidget(ok, 1, 1), g->addWidget(no, 2, 1), g->setRowStretch(3, 1);
        connect(no, &QPushButton::clicked, d, &QDialog::close);
        auto put = [=, this] { text->textCursor().insertText(l->currentItem()->text()), d->close(), text->setFocus(); };
        connect(ok, &QPushButton::clicked, d, put), connect(l, &QListWidget::itemDoubleClicked, d, put);
        g->setSizeConstraint(QLayout::SetFixedSize), d->show();
    }

    void paragraph() {
        const auto f = text->textCursor().blockFormat();
        const int u = text->unit;
        auto *d = ask(tr("Paragraph"));
        auto *v = new QVBoxLayout(d);
        auto *a = new QGroupBox(tr("Indentation")), *b = new QGroupBox(tr("Spacing"));
        auto *ag = new QGridLayout(a), *bg = new QGridLayout(b);
        auto field = [&](const QString &t, qreal x, int row) {
            auto *e = new QLineEdit(shown(x, u));
            auto *l = new QLabel(t);
            l->setBuddy(e), e->setFixedWidth(80), ag->addWidget(l, row, 0), ag->addWidget(e, row, 1, Qt::AlignLeft);
            return e;
        };
        auto *left = field(tr("&Left:"), f.leftMargin(), 0), *right = field(tr("&Right:"), f.rightMargin(), 1), *first = field(tr("&First line:"), f.textIndent(), 2);
        ag->setColumnStretch(1, 1);
        auto *line = new QComboBox;
        for (qreal k : {1., 1.15, 1.5, 2.}) line->addItem(QLocale().toString(k, 'f', 2), k);
        const qreal k = f.lineHeightType() == QTextBlockFormat::ProportionalHeight ? f.lineHeight() / 100 : 1;
        int at = -1;
        for (int i = 0; i < 4; ++i) if (std::abs(line->itemData(i).toDouble() - k) < .01) at = i;
        if (at < 0) line->addItem(QLocale().toString(k, 'f', 2), k), at = 4;
        line->setCurrentIndex(at);
        auto *ls = new QLabel(tr("Line &spacing:"));
        ls->setBuddy(line);
        auto *after = new QCheckBox(tr("&Add 10pt space after paragraphs"));
        after->setChecked(f.bottomMargin() > 1);
        bg->addWidget(ls, 0, 0), bg->addWidget(line, 0, 1, Qt::AlignLeft), bg->addWidget(after, 1, 0, 1, 2);
        auto *side = new QComboBox;
        const Qt::Alignment ways[]{Qt::AlignLeft, Qt::AlignRight, Qt::AlignHCenter, Qt::AlignJustify};
        side->addItems({tr("Left"), tr("Right"), tr("Center"), tr("Justified")});
        for (int i = 0; i < 4; ++i) if (f.alignment() & ways[i]) side->setCurrentIndex(i);
        auto *sl = new QLabel(tr("Ali&gnment:"));
        sl->setBuddy(side);
        auto *h = new QHBoxLayout;
        h->addWidget(sl), h->addWidget(side), h->addStretch();
        auto *foot = new QHBoxLayout;
        auto *ok = new QPushButton(tr("OK")), *no = new QPushButton(tr("Cancel")), *stops = new QPushButton(tr("&Tabs..."));
        ok->setDefault(true), foot->addWidget(ok), foot->addWidget(no), foot->addWidget(stops);
        v->addWidget(a), v->addWidget(b), v->addLayout(h), v->addLayout(foot);
        connect(no, &QPushButton::clicked, d, &QDialog::close);
        auto apply = [=, this] {
            const auto way = QList<Qt::Alignment>{Qt::AlignLeft, Qt::AlignRight, Qt::AlignHCenter, Qt::AlignJustify}[side->currentIndex()];
            text->blocks([&](QTextCursor &c, QTextBlockFormat &m) {
                m.setLeftMargin(meant(left->text(), u)), m.setRightMargin(meant(right->text(), u)), m.setTextIndent(meant(first->text(), u));
                m.setLineHeight(line->currentData().toDouble() * 100, QTextBlockFormat::ProportionalHeight), m.setBottomMargin(after->isChecked() ? 40 / 3. : 0), m.setAlignment(way), c.setBlockFormat(m);
            });
            d->close(), sync();
        };
        connect(ok, &QPushButton::clicked, d, apply), connect(stops, &QPushButton::clicked, d, [=, this] { apply(), QTimer::singleShot(0, this, &WordPad::tabs); });
        v->setSizeConstraint(QLayout::SetFixedSize), d->show();
    }

    void tabs() {
        auto *d = ask(tr("Tabs"));
        auto *g = new QGridLayout(d);
        auto *e = new QLineEdit;
        auto *l = new QListWidget;
        const int u = text->unit;
        for (const auto &t : text->textCursor().blockFormat().tabPositions()) l->addItem(shown(t.position, u));
        l->setFixedSize(130, 90), e->setFixedWidth(130);
        auto *ok = new QPushButton(tr("OK")), *no = new QPushButton(tr("Cancel")), *set = new QPushButton(tr("&Set")), *clear = new QPushButton(tr("&Clear")), *all = new QPushButton(tr("Clear &All"));
        ok->setDefault(true);
        g->addWidget(new QLabel(tr("Tab stop position:")), 0, 0), g->addWidget(e, 1, 0), g->addWidget(l, 2, 0, 4, 1);
        int r = 1;
        for (auto *b : {ok, no, set, clear, all}) g->addWidget(b, r++, 1);
        connect(set, &QPushButton::clicked, d, [=] { if (const qreal x = meant(e->text(), u); x > 0 && l->findItems(shown(x, u), Qt::MatchExactly).isEmpty()) l->addItem(shown(x, u)); e->clear(), e->setFocus(); });
        connect(clear, &QPushButton::clicked, d, [=] { delete l->takeItem(l->currentRow()); }), connect(all, &QPushButton::clicked, l, &QListWidget::clear), connect(no, &QPushButton::clicked, d, &QDialog::close);
        connect(ok, &QPushButton::clicked, d, [=, this] {
            if (!e->text().isEmpty()) set->click();
            QList<QTextOption::Tab> t;
            for (int i = 0; i < l->count(); ++i) t << QTextOption::Tab(meant(l->item(i)->text(), u), QTextOption::LeftTab);
            std::ranges::sort(t, {}, &QTextOption::Tab::position);
            text->blocks([&](QTextCursor &c, QTextBlockFormat &m) { m.setTabPositions(t), c.setBlockFormat(m); });
            d->close();
        });
        g->setSizeConstraint(QLayout::SetFixedSize), d->show();
    }

    QTextDocument::FindFlags how() const { return (sense ? QTextDocument::FindCaseSensitively : QTextDocument::FindFlags()) | (whole ? QTextDocument::FindWholeWords : QTextDocument::FindFlags()); }
    bool next() {
        QTextCursor c = text->document()->find(what, text->textCursor(), how());
        if (c.isNull()) c = text->document()->find(what, 0, how());
        if (!c.isNull()) return text->setTextCursor(c), true;
        QMessageBox::information(box ? static_cast<QWidget *>(box) : this, tr("WordPad"), tr("WordPad has finished searching the document."));
        return false;
    }
    void find(bool swap) {
        const QString had = text->textCursor().selectedText();
        auto *d = ask(swap ? tr("Replace") : tr("Find"));
        auto *g = new QGridLayout(d);
        auto *a = new QLineEdit(had.isEmpty() || had.contains(QChar::ParagraphSeparator) ? what : had), *b = new QLineEdit;
        a->setMinimumWidth(200), a->selectAll();
        auto *fl = new QLabel(tr("Fi&nd what:")), *rl = new QLabel(tr("Re&place with:"));
        fl->setBuddy(a), rl->setBuddy(b);
        auto *go = new QPushButton(tr("&Find Next")), *one = new QPushButton(tr("&Replace")), *all = new QPushButton(tr("Replace &All")), *stop = new QPushButton(tr("Cancel"));
        auto *w = new QCheckBox(tr("Match &whole word only")), *m = new QCheckBox(tr("Match &case"));
        w->setChecked(whole), m->setChecked(sense);
        g->addWidget(fl, 0, 0), g->addWidget(a, 0, 1), g->addWidget(go, 0, 2);
        if (swap) g->addWidget(rl, 1, 0), g->addWidget(b, 1, 1), g->addWidget(one, 1, 2), g->addWidget(all, 2, 2), g->addWidget(stop, 3, 2);
        else g->addWidget(stop, 1, 2), one->deleteLater(), all->deleteLater(), rl->deleteLater(), b->deleteLater();
        g->addWidget(w, 2, 0, 1, 2), g->addWidget(m, 3, 0, 1, 2);
        auto take = [=, this] { what = a->text(), sense = m->isChecked(), whole = w->isChecked(); };
        auto ready = [=] { for (auto *x : swap ? QList<QPushButton *>{go, one, all} : QList<QPushButton *>{go}) x->setEnabled(!a->text().isEmpty()); };
        ready(), go->setDefault(true);
        connect(a, &QLineEdit::textChanged, d, ready), connect(stop, &QPushButton::clicked, d, &QDialog::close);
        connect(go, &QPushButton::clicked, d, [=, this] { take(), next(); });
        if (swap) {
            connect(one, &QPushButton::clicked, d, [=, this] { take(); if (!text->textCursor().selectedText().compare(what, sense ? Qt::CaseSensitive : Qt::CaseInsensitive)) text->textCursor().insertText(b->text()); next(); });
            connect(all, &QPushButton::clicked, d, [=, this] {
                take();
                QTextCursor e(text->document());
                e.beginEditBlock();
                for (auto c = text->document()->find(what, 0, how()); !c.isNull(); c = text->document()->find(what, c, how())) c.insertText(b->text());
                e.endEditBlock();
                QMessageBox::information(d, tr("WordPad"), tr("WordPad has finished searching the document."));
            });
        }
        g->setSizeConstraint(QLayout::SetFixedSize), d->show();
    }
};

QWidget *wordpad() {
    const QString p = qApp->arguments().value(1);
    return new WordPad(p.startsWith(u"file:") ? QUrl(p).toLocalFile() : p);
}

#include "wordpad.moc"
