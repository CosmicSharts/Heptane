#include "explorer.h"
#include "shell.h"
#include <KWayland/Client/connection_thread.h>
#include <KWayland/Client/plasmashell.h>
#include <KWayland/Client/registry.h>
#include <KWayland/Client/surface.h>
#include "../lib/print.h"

static void moveWindow(QWidget *w, QPoint to) {
    using namespace KWayland::Client;
    static PlasmaShell *shell = [] {
        auto *c = ConnectionThread::fromApplication(qApp);
        auto *r = new Registry(qApp);
        PlasmaShell *s = nullptr;
        QObject::connect(r, &Registry::plasmaShellAnnounced, qApp, [&](quint32 n, quint32 v) { s = r->createPlasmaShell(n, v, qApp); });
        r->create(c), r->setup(), c->roundtrip();
        return s;
    }();
    if (!shell) return;
    if (auto *s = Surface::fromWindow(w->windowHandle())) shell->createSurface(s, w)->setPosition(to);
}

class Sticky : public QWidget {
public:
    static inline QList<Sticky *> all;
    struct Tone { const char *name; QRgb top, a, b; };
    static constexpr Tone tones[6]{{"Blue", 0xffc9ecf8, 0xffd9f3fb, 0xffb8dbf4}, {"Green", 0xffc5f7c1, 0xffd2ffcc, 0xffb1e8ae}, {"Pink", 0xfff1c3f1, 0xfff6d3f6, 0xffebaeeb}, {"Purple", 0xffd4cdf3, 0xffddd9fe, 0xffc6b8fe}, {"White", 0xfff5f5f5, 0xffffffff, 0xffebebeb}, {"Yellow", 0xfff8f7b6, 0xfffdfdca, 0xfffcf9a1}};

    Sticky(const QJsonObject &o) : tone(o["tone"].toInt(5)), id(o["id"].toString(QUuid::createUuid().toString(QUuid::Id128))) {
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowFlag(Qt::FramelessWindowHint);
        setWindowTitle(tr("Sticky Notes"));
        setWindowIcon(look::icon(QStringLiteral("heptane-notes")));
        setMinimumSize(140, 110);
        resize(o["w"].toInt(204), o["h"].toInt(204));
        text = new QTextEdit(this);
        text->setFrameShape(QFrame::NoFrame);
        text->viewport()->setAutoFillBackground(false);
        text->setFont(QFont(QStringLiteral("Segoe Print"), 11));
        text->setPalette(look::palette(false));
        text->setPlainText(o["text"].toString());
        text->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        text->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(text, &QTextEdit::customContextMenuRequested, this, [this](QPoint p) { menu(text->mapTo(this, p)); });
        connect(text, &QTextEdit::textChanged, this, [] { later(); });
        setMouseTracking(true);
        all << this;
        present(this, "heptane-notes");
        if (o.contains("x")) moveWindow(this, {o["x"].toInt(), o["y"].toInt()});
    }
    ~Sticky() override { all.removeOne(this); }

    static QString file() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/heptane/notes.json"); }
    static void later() {
        static QTimer *t = [] { auto *t = new QTimer(qApp); t->setSingleShot(true), t->setInterval(600), connect(t, &QTimer::timeout, &Sticky::save); return t; }();
        t->start();
    }
    static void save() {
        QJsonArray a;
        for (auto *n : all) {
            QJsonObject o{{"id", n->id}, {"tone", n->tone}, {"w", n->width()}, {"h", n->height()}, {"text", n->text->toPlainText()}};
            for (auto *w : std::as_const(Windows::self()->all)) if (w->pid() == quint32(QCoreApplication::applicationPid()) && w->title() == n->windowTitle() && w->geometry().size() == n->size() && !o.contains("x")) o["x"] = w->geometry().x(), o["y"] = w->geometry().y();
            a << o;
        }
        QDir().mkpath(QFileInfo(file()).path());
        QSaveFile f(file());
        if (f.open(QIODevice::WriteOnly)) f.write(QJsonDocument(a).toJson(QJsonDocument::Compact)), f.commit();
    }

protected:
    void resizeEvent(QResizeEvent *) override { text->setGeometry(8, 28, width() - 12, height() - 40), later(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        const auto &t = tones[tone];
        const look::Day day;
        p.fillRect(rect(), look::vertical(rect(), {{0, t.a}, {1, t.b}}));
        p.fillRect(0, 0, width(), 25, QColor::fromRgba(t.top));
        if (!isActiveWindow() && !underMouse()) return;
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor(0, 0, 0, 120), 2));
        const QPointF a(15, 13), b(width() - 14, 13);
        p.drawLine(a - QPointF(4.5, 0), a + QPointF(4.5, 0)), p.drawLine(a - QPointF(0, 4.5), a + QPointF(0, 4.5));
        p.drawLine(b - QPointF(4, 4), b + QPointF(4, 4)), p.drawLine(b - QPointF(4, -4), b + QPointF(4, -4));
        for (int i = 0; i < 3; ++i) for (int k = 0; k <= i; ++k) p.fillRect(width() - 5 - k * 4, height() - 13 + i * 4, 2, 2, QColor(0, 0, 0, 60));
    }
    bool event(QEvent *e) override {
        if (e->type() == QEvent::WindowActivate || e->type() == QEvent::WindowDeactivate) update(), later();
        return QWidget::event(e);
    }
    void enterEvent(QEnterEvent *) override { update(); }
    void leaveEvent(QEvent *) override { update(); }
    void mouseMoveEvent(QMouseEvent *e) override { setCursor(e->position().x() > width() - 16 && e->position().y() > height() - 16 ? Qt::SizeFDiagCursor : Qt::ArrowCursor); }
    void mousePressEvent(QMouseEvent *e) override {
        const QPoint q = e->position().toPoint();
        if (q.x() > width() - 16 && q.y() > height() - 16) windowHandle()->startSystemResize(Qt::RightEdge | Qt::BottomEdge);
        else if (q.y() < 26 && q.x() > 28 && q.x() < width() - 28) windowHandle()->startSystemMove();
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        const QPoint q = e->position().toPoint();
        if (q.y() < 26 && q.x() <= 28) new Sticky({{"tone", tone}});
        else if (q.y() < 26 && q.x() >= width() - 28) remove();
    }
    void keyPressEvent(QKeyEvent *e) override {
        if (e->matches(QKeySequence::New)) new Sticky({{"tone", tone}});
        else if (e->key() == Qt::Key_D && e->modifiers() & Qt::ControlModifier) remove();
    }

private:
    void remove() {
        if (!text->toPlainText().isEmpty() && look::ask(this, tr("Sticky Notes"), tr("Are you sure you want to delete this note?"), {{tr("Yes"), QMessageBox::Yes}, {tr("No"), QMessageBox::No}}) != QMessageBox::Yes) return;
        close(), later();
    }
    void menu(QPoint at) {
        auto *m = text->createStandardContextMenu();
        m->addSeparator();
        for (int i = 0; i < 6; ++i) m->addAction(tr(tones[i].name), this, [this, i] { tone = i, update(), later(); });
        showMenu(m, this, at);
    }
    int tone;
    QString id;
    QTextEdit *text;
};

void stickyNotes(bool add) {
    QFile f(Sticky::file());
    if (Sticky::all.isEmpty() && f.open(QIODevice::ReadOnly)) for (const auto &v : QJsonDocument::fromJson(f.readAll()).array()) new Sticky(v.toObject()), add = false;
    if (!add) return;
    if (Sticky::all.isEmpty()) new Sticky({});
    else for (auto *n : std::as_const(Sticky::all)) n->activateWindow();
}

class Canvas : public QWidget {
public:
    enum Tool { Pen, Marker, Eraser };
    struct Stroke { QPainterPath path; QColor ink; qreal width; bool marker; };
    QImage image;
    QList<Stroke> strokes;
    Tool tool = Pen;
    QColor ink = QColor(0xd01010);

    explicit Canvas(const QImage &i) : image(i) { setFixedSize(i.deviceIndependentSize().toSize()), setCursor(Qt::CrossCursor); }
    QImage result() const {
        QImage r = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QPainter p(&r);
        draw(p);
        return r;
    }

protected:
    void draw(QPainter &p) const {
        p.setRenderHint(QPainter::Antialiasing);
        for (const auto &s : strokes) {
            p.setCompositionMode(s.marker ? QPainter::CompositionMode_Multiply : QPainter::CompositionMode_SourceOver);
            p.strokePath(s.path, QPen(s.ink, s.width, Qt::SolidLine, s.marker ? Qt::FlatCap : Qt::RoundCap, Qt::RoundJoin));
        }
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.drawImage(0, 0, image);
        draw(p);
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (tool == Eraser) return erase(e->position());
        QPainterPath path(e->position());
        path.lineTo(e->position() + QPointF(.01, 0));
        strokes << Stroke{path, tool == Pen ? ink : QColor(0xffff40), tool == Pen ? 2.5 : 14, tool == Marker};
        update();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (tool == Eraser) return erase(e->position());
        if (!strokes.isEmpty()) strokes.last().path.lineTo(e->position()), update();
    }
    void erase(QPointF at) {
        QPainterPath spot;
        spot.addEllipse(at, 6, 6);
        strokes.removeIf([&](const Stroke &s) { QPainterPathStroker w; w.setWidth(s.width); return w.createStroke(s.path).intersects(spot); });
        update();
    }
};

class Veil : public QWidget {
public:
    enum Kind { Rectangle, Freeform, Whole };
    static inline QList<Veil *> all;
    static inline std::function<void(QImage)> done;

    Veil(QScreen *s, const QImage &shot, Kind k) : shot(shot), kind(k) {
        setAttribute(Qt::WA_DeleteOnClose);
        setAttribute(Qt::WA_NativeWindow);
        windowHandle()->setScreen(s);
        dock(this, Layer::LayerOverlay, {Layer::AnchorTop | Layer::AnchorBottom | Layer::AnchorLeft | Layer::AnchorRight}, -1, Layer::KeyboardInteractivityExclusive);
        resize(s->size());
        setCursor(Qt::CrossCursor);
        all << this;
        show();
    }
    ~Veil() override { all.removeOne(this); }
    static void end(const QImage &i) {
        for (auto *v : std::as_const(all)) v->close();
        if (auto f = std::exchange(done, {})) f(i);
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.drawImage(0, 0, shot);
        QPainterPath veil;
        veil.addRect(rect());
        if (!path.isEmpty()) veil = veil.subtracted(path);
        p.fillPath(veil, QColor(255, 255, 255, 115));
        p.setRenderHint(QPainter::Antialiasing, kind == Freeform);
        p.strokePath(path, QPen(QColor(0xe02020), 2));
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() != Qt::LeftButton) return end({});
        from = e->position();
        path = QPainterPath(from);
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (!(e->buttons() & Qt::LeftButton)) return;
        if (kind == Freeform) path.lineTo(e->position());
        else path = {}, path.addRect(QRectF(from, e->position()).normalized().toRect());
        update();
    }
    void mouseReleaseEvent(QMouseEvent *) override {
        const qreal d = shot.devicePixelRatio();
        const QRect r = path.boundingRect().toRect().intersected(rect());
        if (r.width() < 3 || r.height() < 3) return end({});
        QImage out = shot.copy(QRectF(r.x() * d, r.y() * d, r.width() * d, r.height() * d).toRect());
        out.setDevicePixelRatio(d);
        if (kind == Freeform) {
            QImage cut(out.size(), QImage::Format_ARGB32_Premultiplied);
            cut.setDevicePixelRatio(d);
            cut.fill(Qt::white);
            QPainter p(&cut);
            p.setRenderHint(QPainter::Antialiasing);
            p.setClipPath(path.translated(-r.topLeft()));
            p.drawImage(0, 0, out);
            p.end();
            out = cut;
        }
        end(out);
    }
    void keyPressEvent(QKeyEvent *e) override { if (e->key() == Qt::Key_Escape) end({}); }

private:
    QImage shot;
    Kind kind;
    QPointF from;
    QPainterPath path;
};

class Snip : public QMainWindow {
public:
    Snip() {
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowTitle(tr("Snipping Tool"));
        setWindowIcon(look::icon(QStringLiteral("heptane-snip")));
        bar = addToolBar(QString());
        bar->setMovable(false), bar->setContextMenuPolicy(Qt::PreventContextMenu);
        bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        auto *b = new QToolButton;
        b->setText(tr("New")), b->setIcon(look::icon(QStringLiteral("heptane-snip"))), b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon), b->setPopupMode(QToolButton::MenuButtonPopup);
        auto *m = new QMenu(b);
        auto *g = new QActionGroup(m);
        for (auto [t, k] : {std::pair{tr("Free-form Snip"), Veil::Freeform}, {tr("Rectangular Snip"), Veil::Rectangle}, {tr("Full-screen Snip"), Veil::Whole}}) {
            auto *a = m->addAction(t, this, [this, k] { kind = k, start(); });
            a->setCheckable(true), a->setChecked(k == kind), g->addAction(a);
        }
        b->setMenu(m);
        connect(b, &QToolButton::clicked, this, [this] { start(); });
        bar->addWidget(b);
        blank();
    }

    void start() {
        if (busy) return;
        busy = true;
        setVisible(false);
        QTimer::singleShot(isVisible() ? 250 : 180, this, [this] {
            auto left = std::make_shared<int>(int(QGuiApplication::screens().size()));
            Veil::done = [this](const QImage &i) { busy = false, i.isNull() ? raise() : edit(i); };
            for (auto *s : QGuiApplication::screens())
                Windows::self()->captureScreen(s->name(), this, [this, s, left](const QImage &i) {
                    if (!i.isNull() && kind == Veil::Whole && s == QGuiApplication::primaryScreen()) busy = false, edit(i);
                    else if (!i.isNull() && kind != Veil::Whole) new Veil(s, i, kind);
                    if (--*left == 0 && busy && Veil::all.isEmpty()) {
                        busy = false, raise();
                        QMessageBox::warning(this, windowTitle(), tr("The screen could not be captured."));
                    }
                });
        });
    }

private:
    void raise() { present(this, "heptane-snip"); }
    void blank() {
        auto *l = new QLabel(tr("Select a snip type from the menu\nor click the New button."));
        l->setContentsMargins(12, 10, 12, 14);
        l->setAutoFillBackground(true), l->setBackgroundRole(QPalette::Base);
        setCentralWidget(l);
        bar->addAction(tr("Cancel"), this, &QWidget::close);
        setFixedSize(310, 108);
    }
    void edit(const QImage &i) {
        setMinimumSize(320, 200), setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
        const bool first = !canvas;
        canvas = new Canvas(i);
        auto *area = new QScrollArea;
        area->setWidget(canvas), area->setAlignment(Qt::AlignCenter), area->setFrameShape(QFrame::NoFrame);
        setCentralWidget(area);
        copy(i);
        if (first) {
            for (auto *a : bar->actions().mid(1)) bar->removeAction(a);
            auto tip = [this](const QString &icon, const QString &t, auto go) { auto *a = bar->addAction(look::icon(icon), t, this, go); static_cast<QToolButton *>(bar->widgetForAction(a))->setToolButtonStyle(Qt::ToolButtonIconOnly); return a; };
            tip(QStringLiteral("document-save"), tr("Save Snip"), [this] { save(); })->setShortcut(QKeySequence::Save);
            tip(QStringLiteral("edit-copy"), tr("Copy"), [this] { copy(canvas->result()); })->setShortcut(QKeySequence::Copy);
            tip(QStringLiteral("document-print"), tr("Print"), [this] { print(); })->setShortcut(QKeySequence::Print);
            bar->addSeparator();
            auto *g = new QActionGroup(this);
            for (auto [icon, t, k] : {std::tuple{"draw-freehand", tr("Pen"), Canvas::Pen}, {"draw-highlight", tr("Highlighter"), Canvas::Marker}, {"draw-eraser", tr("Eraser"), Canvas::Eraser}}) {
                auto *a = tip(QLatin1String(icon), t, [this, k] { tool = k, canvas->tool = k; });
                a->setCheckable(true), a->setChecked(k == Canvas::Pen), g->addAction(a);
            }
        }
        canvas->tool = tool;
        resize((canvas->size() + QSize(24, 60)).boundedTo(screen()->availableSize() * 4 / 5).expandedTo({420, 260}));
        raise();
    }
    void save() {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        choose(Choice{.kind = Choice::Save, .title = tr("Save As"), .name = QStringLiteral("Capture.png"), .filters = {{tr("PNG file"), {"*.png"}, {}}, {tr("JPEG file"), {"*.jpg"}, {}}}, .done = [me = QPointer(this)](const QList<QUrl> &l, int) {
            if (me && !l.isEmpty() && !me->canvas->result().save(l.first().toLocalFile())) QMessageBox::critical(me, me->windowTitle(), tr("The file could not be saved."));
        }}, dir);
    }
    void print() {
        QPrinter out;
        if (!prints::ask(&out, this, 1)) return;
        QPainter p(&out);
        const QImage i = canvas->result();
        const QSize s = i.size().scaled(p.viewport().size(), Qt::KeepAspectRatio);
        p.drawImage(QRect(QPoint(), s), i);
    }

    QToolBar *bar;
    QPointer<Canvas> canvas;
    Canvas::Tool tool = Canvas::Pen;
    Veil::Kind kind = Veil::Rectangle;
    bool busy = false;
};

void snippingTool() {
    static QPointer<Snip> s;
    if (!s) s = new Snip;
    s->start();
}
