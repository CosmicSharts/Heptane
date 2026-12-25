#include "songs.h"
#include "visual.h"
#include <QOpenGLContext>
#include <QOpenGLWidget>
#include <QtConcurrent>
#include <QtDBus>
#include <mpv/client.h>
#include <mpv/render_gl.h>
#include <taglib/fileref.h>
#include <taglib/tag.h>

static Track inspect(const QString &f) {
    static const QSet<QString> films{"mp4", "mkv", "webm", "mov", "avi", "wmv", "mpg", "mpeg", "ogv", "flv", "3gp", "ts", "m4v"};
    const QFileInfo i(f);
    Track t{f, i.completeBaseName(), {}, {}, {}};
    t.video = films.contains(i.suffix().toLower());
    const TagLib::FileRef r(QFile::encodeName(f).constData(), true, TagLib::AudioProperties::Fast);
    if (r.isNull()) return t;
    if (const auto *g = r.tag()) {
        const auto s = [](const TagLib::String &x) { return QString::fromStdWString(x.toWString()).trimmed(); };
        if (!s(g->title()).isEmpty()) t.title = s(g->title());
        t.artist = s(g->artist()), t.album = s(g->album()), t.genre = s(g->genre()), t.number = int(g->track()), t.year = int(g->year());
    }
    if (r.audioProperties()) t.seconds = r.audioProperties()->lengthInSeconds();
    return t;
}

class Mpv : public QObject {
    Q_OBJECT
public:
    mpv_handle *h = mpv_create();
    double position = 0, duration = 0;
    bool paused = false, idle = true, film = false;

    Mpv() {
        for (auto [k, v] : {std::pair{"vo", "libmpv"}, {"hwdec", "auto-safe"}, {"audio-display", "no"}, {"keep-open", "no"}, {"osc", "no"}, {"input-default-bindings", "no"}, {"terminal", "no"}, {"audio-client-name", "Media Player"}}) mpv_set_option_string(h, k, v);
        if (QDir("/dev/dri").entryList({"renderD*"}, QDir::System).isEmpty()) mpv_set_option_string(h, "profile", "fast"), mpv_set_option_string(h, "hwdec", "no");
        mpv_initialize(h);
        mpv_observe_property(h, 0, "time-pos", MPV_FORMAT_DOUBLE), mpv_observe_property(h, 0, "duration", MPV_FORMAT_DOUBLE), mpv_observe_property(h, 0, "pause", MPV_FORMAT_FLAG), mpv_observe_property(h, 0, "idle-active", MPV_FORMAT_FLAG), mpv_observe_property(h, 0, "video-params/w", MPV_FORMAT_INT64);
        mpv_set_wakeup_callback(h, [](void *p) { QMetaObject::invokeMethod(static_cast<Mpv *>(p), &Mpv::drain, Qt::QueuedConnection); }, this);
    }
    ~Mpv() override { mpv_terminate_destroy(h); }
    void run(const QStringList &l) {
        QList<QByteArray> b;
        for (const auto &s : l) b << s.toUtf8();
        QList<const char *> c;
        for (const auto &s : b) c << s.constData();
        c << nullptr;
        mpv_command_async(h, 0, c.data());
    }
    void set(const char *k, const QString &v) { mpv_set_property_string(h, k, v.toUtf8().constData()); }
Q_SIGNALS:
    void moved();
    void changed();
    void ended(bool bad);

private:
    void drain() {
        while (const auto *e = mpv_wait_event(h, 0)) {
            if (e->event_id == MPV_EVENT_NONE) break;
            if (e->event_id == MPV_EVENT_END_FILE) {
                const auto why = static_cast<mpv_event_end_file *>(e->data)->reason;
                if (why == MPV_END_FILE_REASON_EOF || why == MPV_END_FILE_REASON_ERROR) Q_EMIT ended(why == MPV_END_FILE_REASON_ERROR);
            }
            if (e->event_id != MPV_EVENT_PROPERTY_CHANGE) continue;
            const auto *p = static_cast<mpv_event_property *>(e->data);
            const QLatin1String n(p->name);
            const auto num = [p] { return p->format == MPV_FORMAT_DOUBLE ? *static_cast<double *>(p->data) : 0; };
            const auto flag = [p] { return p->format == MPV_FORMAT_FLAG && *static_cast<int *>(p->data); };
            if (n == "time-pos") position = num(), Q_EMIT moved();
            else if (n == "duration") duration = num(), Q_EMIT moved();
            else if (n == "pause") paused = flag(), Q_EMIT changed();
            else if (n == "idle-active") idle = flag(), Q_EMIT changed();
            else if (n == "video-params/w") film = p->format == MPV_FORMAT_INT64 && *static_cast<int64_t *>(p->data) > 0, Q_EMIT changed();
        }
    }
};

class Video : public QOpenGLWidget {
    Q_OBJECT
public:
    explicit Video(Mpv *m) : m(m) { setMouseTracking(true); }
    bool live() const { return r; }
    ~Video() override {
        makeCurrent();
        if (r) mpv_render_context_free(r);
        doneCurrent();
    }
Q_SIGNALS:
    void ready();

protected:
    void initializeGL() override {
        if (r) return;
        mpv_opengl_init_params gl{[](void *, const char *n) { auto *c = QOpenGLContext::currentContext(); return c ? reinterpret_cast<void *>(c->getProcAddress(n)) : nullptr; }, nullptr};
        mpv_render_param p[]{{MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)}, {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl}, {MPV_RENDER_PARAM_INVALID, nullptr}, {MPV_RENDER_PARAM_INVALID, nullptr}};
        if (auto *w = qApp->nativeInterface<QNativeInterface::QWaylandApplication>()) p[2] = {MPV_RENDER_PARAM_WL_DISPLAY, w->display()};
        if (mpv_render_context_create(&r, m->h, p) < 0) return void(r = nullptr);
        mpv_render_context_set_update_callback(r, [](void *v) { QMetaObject::invokeMethod(static_cast<Video *>(v), qOverload<>(&QWidget::update), Qt::QueuedConnection); }, this);
        QMetaObject::invokeMethod(this, &Video::ready, Qt::QueuedConnection);
    }
    void paintGL() override {
        if (!r) return;
        const qreal d = devicePixelRatioF();
        mpv_opengl_fbo f{int(defaultFramebufferObject()), int(width() * d), int(height() * d), 0};
        int flip = 1;
        mpv_render_param p[]{{MPV_RENDER_PARAM_OPENGL_FBO, &f}, {MPV_RENDER_PARAM_FLIP_Y, &flip}, {MPV_RENDER_PARAM_INVALID, nullptr}};
        mpv_render_context_render(r, p);
    }

private:
    Mpv *m;
    mpv_render_context *r = nullptr;
};

class Transport : public QWidget {
    Q_OBJECT
public:
    enum { None, Shuffle, Repeat, Stop, Prev, Play, Next, Mute, Volume, Seek, Switch };
    bool playing = false, shuffle = false, repeat = false, mute = false, dark = false, active = false;
    int volume = 80;
    double at = 0, length = 0;
    QString title, note;
    Transport() { setFixedHeight(68), setMouseTracking(true); }
Q_SIGNALS:
    void hit(int what);
    void seek(double to);
    void level(int v);

protected:
    QRect cell(int i) const {
        const int c = width() / 2, y = 38;
        switch (i) {
        case Shuffle: return {c - 160, y - 12, 28, 24};
        case Repeat: return {c - 130, y - 12, 28, 24};
        case Stop: return {c - 92, y - 13, 28, 26};
        case Prev: return {c - 62, y - 13, 44, 26};
        case Play: return {c - 23, y - 24, 47, 47};
        case Next: return {c + 18, y - 13, 44, 26};
        case Mute: return {c + 70, y - 12, 26, 24};
        case Volume: return {c + 98, y - 8, 70, 16};
        case Seek: return {0, 0, width(), 12};
        case Switch: return {width() - 40, y - 12, 28, 24};
        }
        return {};
    }
    int find(QPoint q) const { for (int i : {Seek, Play, Shuffle, Repeat, Stop, Prev, Next, Mute, Volume, Switch}) if (cell(i).contains(q)) return i; return None; }

    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        const bool dark = this->dark || look::dark();
        p.fillRect(rect(), look::vertical(rect(), dark ? look::Stops{{0, 0xff2a3440}, {.5, 0xff161d26}, {.51, 0xff0c1118}, {1, 0xff1c2630}} : look::Stops{{0, 0xffeaf2fb}, {.5, 0xffd4e2f3}, {.51, 0xffc4d6ec}, {1, 0xffdde9f7}}));
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF track(0, 4, width(), 4);
        p.fillRect(track, dark ? QColor(0x46525f) : QColor(0xb4c4d8));
        if (active && length > 0) {
            const qreal x = width() * std::clamp(at / length, 0.0, 1.0);
            p.fillRect(QRectF(0, 4, x, 4), look::vertical(track, {{0, 0xff8fd8ff}, {1, 0xff2a8ad8}}));
            if (hot == Seek) p.setPen(QColor(0x3a6ea5)), p.setBrush(QColor(0xf4faff)), p.drawEllipse(QPointF(std::clamp(x, 6.0, width() - 6.0), 6), 5, 5);
        }
        const QColor ink = dark ? QColor(0xdfe9f4) : QColor(0x2c4f7c);
        p.setPen(ink), p.setFont(look::font());
        p.drawText(QRect(14, 19, width() / 2 - 190, 18), Qt::AlignVCenter, p.fontMetrics().elidedText(title, Qt::ElideRight, width() / 2 - 190));
        p.setPen(dark ? QColor(0x9fb0c2) : QColor(0x5a6f88));
        p.drawText(QRect(14, 37, width() / 2 - 190, 18), Qt::AlignVCenter, p.fontMetrics().elidedText(note, Qt::ElideRight, width() / 2 - 190));
        if (active) p.drawText(QRect(width() / 2 + 180, 28, width() / 2 - 230, 20), Qt::AlignVCenter | Qt::AlignRight, clock(int(at)) + (length > 0 ? QStringLiteral(" / ") + clock(int(length)) : QString()));
        const QRect pill(cell(Shuffle).left() - 8, 21, cell(Volume).right() - cell(Shuffle).left() + 22, 34);
        look::panel(&p, pill, 17, look::vertical(pill, dark ? look::Stops{{0, 0xff4a5868}, {.5, 0xff2b3643}, {.51, 0xff19212b}, {1, 0xff33404e}} : look::Stops{{0, 0xfff6fafe}, {.5, 0xffdfeaf6}, {.51, 0xffcfdeef}, {1, 0xffe6f0fa}}), dark ? 0xff101820 : 0xff9fb4cd, dark ? 0x40ffffff : 0xffffffff);
        for (int i : {Shuffle, Repeat, Stop, Prev, Next, Mute, Switch}) {
            const bool on = (i == Shuffle && shuffle) || (i == Repeat && repeat);
            const qreal f = std::max(on ? .55 : 0.0, look::Fade::value(this, i, hot == i, this));
            if (f <= 0) continue;
            p.setOpacity(f);
            look::panel(&p, QRectF(cell(i)).adjusted(1, 0, -1, 0), i == Prev || i == Next ? 12 : 4, look::vertical(cell(i), {{0, 0xffeaf6ff}, {.5, 0xffc2e2fa}, {.51, 0xffa6d4f5}, {1, 0xffd2efff}}), 0xff6f9cc4, 0xb0ffffff);
            p.setOpacity(1);
        }
        auto shade = [&](int i) { return hot == i || (i == Shuffle && shuffle) || (i == Repeat && repeat) ? look::tone(0x1e3f6c) : ink; };
        QPointF c = QRectF(cell(Shuffle)).center();
        auto line = [&](const QColor &k, qreal w = 1.8) { p.setPen(QPen(k, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)), p.setBrush(Qt::NoBrush); };
        auto head = [&](QPointF at, const QColor &k, int dir = 1) { p.setPen(Qt::NoPen), p.setBrush(k), p.drawPolygon(QPolygonF{at + QPointF(4 * dir, 0), at + QPointF(-1 * dir, -3.4), at + QPointF(-1 * dir, 3.4)}); };
        line(shade(Shuffle));
        QPainterPath a(c + QPointF(-8, -4)), b(c + QPointF(-8, 4));
        a.cubicTo(c + QPointF(0, -4), c + QPointF(-1, 4), c + QPointF(5, 4)), b.cubicTo(c + QPointF(0, 4), c + QPointF(-1, -4), c + QPointF(5, -4));
        p.drawPath(a), p.drawPath(b), head(c + QPointF(5, 4), shade(Shuffle)), head(c + QPointF(5, -4), shade(Shuffle));
        c = QRectF(cell(Repeat)).center();
        line(shade(Repeat)), p.drawArc(QRectF(c.x() - 7, c.y() - 5, 14, 10), 60 * 16, 290 * 16), head(c + QPointF(2, -5), shade(Repeat));
        c = QRectF(cell(Stop)).center();
        p.setPen(Qt::NoPen), p.setBrush(shade(Stop)), p.drawRect(QRectF(c.x() - 5, c.y() - 5, 10, 10));
        for (int i : {Prev, Next}) {
            const int s = i == Prev ? -1 : 1;
            c = QRectF(cell(i)).center() + QPointF(s * 3, 0);
            p.setPen(Qt::NoPen), p.setBrush(shade(i));
            for (int k : {-4, 3}) p.drawPolygon(QPolygonF{c + QPointF(s * (k - 3), -5), c + QPointF(s * (k + 4), 0), c + QPointF(s * (k - 3), 5)});
        }
        const QRectF o = cell(Play);
        const qreal f = look::Fade::value(this, Play, hot == Play, this);
        QRadialGradient g(o.center() + QPointF(0, 12), 32);
        g.setColorAt(0, QColor::fromHslF(.56, .95, .72 + .08 * f)), g.setColorAt(.6, QColor::fromHslF(.59, .85, .46 + .08 * f)), g.setColorAt(1, QColor(0x123a70));
        p.setPen(QPen(QColor(0x40608a), 1)), p.setBrush(QColor(0xf4f9ff)), p.drawEllipse(o.adjusted(1, 1, -1, -1));
        p.setPen(Qt::NoPen), p.setBrush(g), p.drawEllipse(o.adjusted(4, 4, -4, -4));
        p.setBrush(look::vertical(QRectF(o.left(), o.top() + 5, o.width(), 17), {{0, 0xc0ffffff}, {1, 0x20ffffff}})), p.drawEllipse(QRectF(o.left() + 9, o.top() + 5, o.width() - 18, 17));
        p.setBrush(Qt::white);
        c = o.center();
        if (playing) p.drawRect(QRectF(c.x() - 7, c.y() - 8, 5, 16)), p.drawRect(QRectF(c.x() + 2, c.y() - 8, 5, 16));
        else p.drawPolygon(QPolygonF{c + QPointF(-6, -9), c + QPointF(9, 0), c + QPointF(-6, 9)});
        c = QRectF(cell(Mute)).center() - QPointF(3, 0);
        p.setBrush(shade(Mute)), p.drawPolygon(QPolygonF{c + QPointF(-6, -3), c + QPointF(-3, -3), c + QPointF(2, -7), c + QPointF(2, 7), c + QPointF(-3, 3), c + QPointF(-6, 3)});
        if (mute) line(QColor(0xd02818), 2.2), p.drawLine(c + QPointF(5, -3.5), c + QPointF(11, 3.5)), p.drawLine(c + QPointF(5, 3.5), c + QPointF(11, -3.5));
        else line(shade(Mute), 1.5), p.drawArc(QRectF(c.x(), c.y() - 4, 8, 8), -55 * 16, 110 * 16), p.drawArc(QRectF(c.x() - 1, c.y() - 7, 14, 14), -50 * 16, 100 * 16);
        const QRectF v = cell(Volume);
        p.setPen(Qt::NoPen), p.setBrush(dark ? QColor(0x55616e) : QColor(0x9db2c9)), p.drawRoundedRect(QRectF(v.left(), v.center().y() - 2, v.width(), 4), 2, 2);
        p.setBrush(QColor(0x3d94dc)), p.drawRoundedRect(QRectF(v.left(), v.center().y() - 2, v.width() * volume / 100, 4), 2, 2);
        p.setPen(QColor(0x5a7a9c)), p.setBrush(QColor(0xf6fbff)), p.drawEllipse(QPointF(v.left() + v.width() * volume / 100, v.center().y()), 5, 5);
        c = QRectF(cell(Switch)).center();
        p.setPen(Qt::NoPen), p.setBrush(shade(Switch));
        for (int i = 0; i < 3; ++i) p.drawRect(QRectF(c.x() - 8 + i * 6, c.y() - 6, 4, 4));
        line(shade(Switch), 1.6), p.drawLine(c + QPointF(-7, 5), c + QPointF(6, 5)), head(c + QPointF(4, 5), shade(Switch));
    }
    void drag(QPointF q) {
        if (down == Seek && length > 0) Q_EMIT seek(length * std::clamp(q.x() / width(), 0.0, 1.0));
        if (down == Volume) volume = int(std::clamp((q.x() - cell(Volume).left()) / cell(Volume).width(), 0.0, 1.0) * 100), Q_EMIT level(volume), update();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (down) return drag(e->position());
        if (const int h = find(e->position().toPoint()); h != hot) hot = h, update();
    }
    void leaveEvent(QEvent *) override { hot = None, update(); }
    void mousePressEvent(QMouseEvent *e) override { down = find(e->position().toPoint()), drag(e->position()); }
    void mouseReleaseEvent(QMouseEvent *e) override { if (const int d = std::exchange(down, None); d && d == find(e->position().toPoint()) && d != Seek && d != Volume) Q_EMIT hit(d); }
    void wheelEvent(QWheelEvent *e) override { volume = std::clamp(volume + e->angleDelta().y() / 24, 0, 100), Q_EMIT level(volume), update(); }

private:
    int hot = None, down = None;
};

class Player : public QMainWindow {
    Q_OBJECT
    Mpv mpv;
    Transport *bar = new Transport;
    QTreeWidget *nav = new QTreeWidget, *queue = new QTreeWidget;
    Songs *list = new Songs;
    Crumbs *top = new Crumbs;
    Card *card = new Card;
    QWidget *side = new QWidget;
    QLabel *total = new QLabel;
    QStringList past, future;
    QString place = QStringLiteral("music");
    QLineEdit *search = new QLineEdit;
    QStackedWidget *stage = new QStackedWidget;
    QWidget *library, *head, *dark;
    QLabel *art = new QLabel, *caption = new QLabel;
    Video *video = nullptr;
    Visual *visual = new Visual;
    QString waiting;
    QList<Track> all;
    QList<Track> order;
    int now = -1, broken = 0;
    QSettings conf{QStringLiteral("heptane"), QStringLiteral("player")};
    QTimer hide_;

public:
    Player() {
        setWindowTitle(tr("Media Player"));
        look::remember(this, QStringLiteral("player"), {860, 590}, true);
        setAcceptDrops(true);
        library = new QWidget;
        auto *v = new QVBoxLayout(library);
        v->setContentsMargins(0, 0, 0, 0), v->setSpacing(0);
        class Strip : public QWidget { void paintEvent(QPaintEvent *) override { QPainter p(this); look::commandBar(&p, rect()); } };
        head = new Strip;
        auto *h = new QHBoxLayout(head);
        h->setContentsMargins(6, 3, 8, 4), h->setSpacing(4);
        auto button = [&](const QString &t, std::function<void(QMenu *)> fill) {
            auto *b = new QToolButton;
            b->setText(t), b->setAutoRaise(true), b->setPopupMode(QToolButton::InstantPopup), b->setFocusPolicy(Qt::NoFocus);
            auto *m = new QMenu(b);
            fill(m), b->setMenu(m), h->addWidget(b);
        };
        button(tr("Organize"), [this](QMenu *m) {
            m->addAction(tr("Open..."), QKeySequence::Open, this, [this] { open(); }), m->addAction(tr("Open URL..."), QKeySequence(Qt::CTRL | Qt::Key_U), this, [this] {
                bool ok;
                const QString u = QInputDialog::getText(this, tr("Open URL"), tr("Enter the URL of a media file on the Internet:"), QLineEdit::Normal, {}, &ok);
                if (ok && !u.isEmpty()) start({Track{.file = u, .title = u}}, 0);
            });
            m->addSeparator(), m->addAction(tr("Refresh"), QKeySequence(Qt::Key_F5), this, [this] { scan(); });
            m->addSeparator(), m->addAction(tr("Exit"), this, &QWidget::close);
        });
        button(tr("Playlist"), [this](QMenu *m) {
            m->addAction(tr("Save list..."), this, [this] {
                const QString f = QFileDialog::getSaveFileName(this, tr("Save As"), QStandardPaths::writableLocation(QStandardPaths::MusicLocation) + QStringLiteral("/Playlist.m3u"), tr("Playlist (*.m3u)"));
                QFile o(f);
                if (f.isEmpty()) return;
                if (!o.open(QIODevice::WriteOnly)) return void(QMessageBox::critical(this, tr("Media Player"), o.errorString()));
                for (const auto &t : std::as_const(order)) o.write(t.file.toUtf8() + '\n');
            });
            m->addAction(tr("Clear list"), this, [this] { empty(); });
        });
        h->addStretch();
        search->setPlaceholderText(tr("Search")), search->setFixedWidth(200), search->setClearButtonEnabled(true);
        h->addWidget(search);
        connect(search, &QLineEdit::textChanged, this, [this] { filter(); });
        v->addWidget(top), v->addWidget(head);
        auto *s = new QSplitter;
        s->setHandleWidth(3), s->setChildrenCollapsible(false);
        nav->setHeaderHidden(true), nav->setFrameShape(QFrame::NoFrame), nav->setIndentation(14), nav->setMinimumWidth(150);
        look::css(nav, QStringLiteral("QTreeWidget{background:#fbfdff}"));
        queue->setHeaderHidden(true), queue->setColumnCount(2), queue->setRootIsDecorated(false), queue->setFrameShape(QFrame::NoFrame), queue->setUniformRowHeights(true), queue->setAllColumnsShowFocus(true), queue->setSelectionMode(QAbstractItemView::ExtendedSelection);
        queue->header()->setStretchLastSection(false), queue->header()->setSectionResizeMode(0, QHeaderView::Stretch), queue->setColumnWidth(1, 48);
        auto *q = new QVBoxLayout(side);
        q->setContentsMargins(0, 0, 0, 0), q->setSpacing(0), side->setMinimumWidth(180);
        auto *row = new QHBoxLayout;
        row->setContentsMargins(10, 5, 10, 5);
        auto *name = new QLabel(tr("Unsaved list"));
        QFont bold = name->font();
        bold.setBold(true), name->setFont(bold), look::css(name, QStringLiteral("color:#1e395b"));
        auto *clear = new QLabel;
        look::rich(clear, QStringLiteral("<a href='c' style='color:#0066cc;text-decoration:none'>%1</a>").arg(tr("Clear list")));
        row->addWidget(name), row->addStretch(), row->addWidget(clear);
        total->setAlignment(Qt::AlignCenter), total->setFixedHeight(22), look::css(total, QStringLiteral("color:#53677f"));
        q->addWidget(card), q->addLayout(row), q->addWidget(queue, 1), q->addWidget(total);
        side->setAutoFillBackground(true), side->setBackgroundRole(QPalette::Base);
        connect(clear, &QLabel::linkActivated, this, [this] { empty(); });
        s->addWidget(nav), s->addWidget(list), s->addWidget(side), s->setSizes({160, 500, 200}), s->setStretchFactor(1, 1);
        side->setVisible(conf.value("pane", true).toBool()), top->pane = !side->isHidden();
        top->toggle = [this] { side->setVisible(side->isHidden()), conf.setValue("pane", !side->isHidden()), top->pane = !side->isHidden(), top->update(); };
        top->open = [this](const QString &k) { reach(k); };
        top->go = [this](int d) { auto &from = d < 0 ? past : future, &to = d < 0 ? future : past; if (!from.isEmpty()) to << place, place = from.takeLast(), reach(place, false); };
        Covers::self()->ready = [this] { list->viewport()->update(), card->update(), cover(); };
        v->addWidget(s, 1);

        dark = new QWidget;
        dark->setAutoFillBackground(true), dark->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(dark, &QWidget::customContextMenuRequested, this, [this](QPoint q) { scenes(dark->mapToGlobal(q)); });
        QPalette p = dark->palette();
        p.setColor(QPalette::Window, Qt::black), p.setColor(QPalette::WindowText, Qt::white);
        dark->setPalette(p);
        auto *d = new QVBoxLayout(dark);
        d->setContentsMargins(0, 0, 0, 0), d->setSpacing(10);
        art->setPixmap(look::pixmap(look::icon(QStringLiteral("heptane-player")), 128, this)), art->setAlignment(Qt::AlignCenter), caption->setAlignment(Qt::AlignCenter), caption->setFont(look::font(12));
        d->addStretch(), d->addWidget(art), d->addWidget(caption), d->addStretch(), d->addWidget(visual), d->setStretchFactor(visual, 1000), visual->hide();
        stage->addWidget(library), stage->addWidget(dark);

        auto *w = new QWidget;
        auto *o = new QVBoxLayout(w);
        o->setContentsMargins(0, 0, 0, 0), o->setSpacing(0);
        o->addWidget(stage, 1), o->addWidget(bar);
        setCentralWidget(w);

        connect(nav, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *i) {
            if (const QString k = i ? i->data(0, Qt::UserRole).toString() : QString(); !k.isEmpty() && k != place) past << place, future.clear(), place = k;
            filter();
        });
        list->play = [this](const QList<int> &l, int at) {
            QList<Track> t;
            for (int i : l) t << all[i];
            start(t, at);
        };
        connect(queue, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *i) { play(queue->indexOfTopLevelItem(i)); });
        list->menu = [this](QPoint at, const QList<int> &l) {
            QMenu m(this);
            m.setDefaultAction(m.addAction(tr("Play"), this, [this, l] { list->play(l, 0); }));
            m.addAction(tr("Add to play list"), this, [this, l] { for (int i : l) order << all[i]; refill(); });
            m.addSeparator();
            m.addAction(tr("Open file location"), this, [this, l] { QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall("org.heptane.Shell", "/Shell", "org.heptane.Shell", "Explore") << QFileInfo(all[l.first()].file).absolutePath()); });
            m.exec(at);
        };
        connect(&mpv, &Mpv::moved, this, [this] { bar->at = mpv.position, bar->length = mpv.duration, bar->update(); });
        connect(&mpv, &Mpv::changed, this, &Player::sync);
        connect(&mpv, &Mpv::ended, this, [this](bool bad) {
            broken = bad ? broken + 1 : 0;
            if (broken < std::max<int>(1, order.size())) return step(1, true);
            broken = 0, stop();
            QMessageBox::warning(this, tr("Media Player"), tr("Media Player cannot play the file. The Player might not support the file type or might not support the codec that was used to compress the file."));
        });
        connect(bar, &Transport::seek, this, [this](double t) { mpv.run({"seek", QString::number(t), "absolute"}); });
        connect(bar, &Transport::level, this, [this](int n) { mpv.set("volume", QString::number(n)), conf.setValue("volume", n); });
        connect(bar, &Transport::hit, this, &Player::act);
        bar->volume = conf.value("volume", 80).toInt(), bar->shuffle = conf.value("shuffle").toBool(), bar->repeat = conf.value("repeat").toBool();
        mpv.set("volume", QString::number(bar->volume));
        hide_.setSingleShot(true), hide_.setInterval(2500);
        connect(&hide_, &QTimer::timeout, this, [this] { if (isFullScreen()) bar->hide(), setCursor(Qt::BlankCursor); });
        for (auto [k, a] : std::initializer_list<std::pair<QKeySequence, int>>{{QKeySequence(Qt::CTRL | Qt::Key_P), Transport::Play}, {QKeySequence(Qt::CTRL | Qt::Key_S), Transport::Stop}, {QKeySequence(Qt::CTRL | Qt::Key_F), Transport::Next}, {QKeySequence(Qt::CTRL | Qt::Key_B), Transport::Prev}, {QKeySequence(Qt::Key_F7), Transport::Mute}, {QKeySequence(Qt::CTRL | Qt::Key_T), Transport::Repeat}, {QKeySequence(Qt::CTRL | Qt::Key_H), Transport::Shuffle}})
            connect(new QShortcut(k, this), &QShortcut::activated, this, [this, a] { act(a); });
        connect(new QShortcut(Qt::CTRL | Qt::Key_1, this), &QShortcut::activated, this, [this] { if (isFullScreen()) full(); view(false); });
        connect(new QShortcut(Qt::CTRL | Qt::Key_3, this), &QShortcut::activated, this, [this] { view(true); });
        connect(new QShortcut(QKeySequence(Qt::ALT | Qt::Key_Return), this), &QShortcut::activated, this, [this] { full(); });
        qApp->installEventFilter(this);
        tree();
        scan();
        list->setFocus();
    }

    static QList<Track> read(const QString &a) {
        if (a.contains(u"://") && !a.startsWith(u"file:")) return {Track{.file = a, .title = a, .video = true}};
        const QFileInfo i(a.startsWith(u"file:") ? QUrl(a).toLocalFile() : a);
        QFile f(i.absoluteFilePath());
        if (!i.suffix().startsWith(u"m3u", Qt::CaseInsensitive) || !f.open(QIODevice::ReadOnly)) return {inspect(i.absoluteFilePath())};
        QList<Track> t;
        for (const auto &x : f.readAll().split('\n')) if (const QString s = QString::fromUtf8(x).trimmed(); !s.isEmpty() && !s.startsWith(u'#')) t << (s.contains(u"://") ? read(s) : QList<Track>{inspect(i.dir().absoluteFilePath(s))});
        return t;
    }
    void openFiles(const QStringList &l) {
        QList<Track> t;
        for (const auto &a : l) t << read(a);
        if (!t.isEmpty()) start(t, 0);
    }
    void act(int a) {
        switch (a) {
        case Transport::Play:
            if (mpv.idle) order.isEmpty() ? (list->items().isEmpty() ? open() : list->play(list->items(), std::max(0, list->current()))) : play(std::max(0, now));
            else mpv.run({"cycle", "pause"});
            break;
        case Transport::Stop: stop(); break;
        case Transport::Prev: mpv.position > 5 ? mpv.run({"seek", "0", "absolute"}) : step(-1); break;
        case Transport::Next: step(1); break;
        case Transport::Shuffle: conf.setValue("shuffle", bar->shuffle = !bar->shuffle), bar->update(); break;
        case Transport::Repeat: conf.setValue("repeat", bar->repeat = !bar->repeat), bar->update(); break;
        case Transport::Mute: bar->mute = !bar->mute, mpv.set("mute", bar->mute ? QStringLiteral("yes") : QStringLiteral("no")), bar->update(); break;
        case Transport::Switch: view(stage->currentWidget() == library); break;
        }
    }
    bool playing() const { return !mpv.idle && !mpv.paused; }
    bool stopped() const { return mpv.idle; }
    Track track() const { return order.value(now); }

Q_SIGNALS:
    void status();

protected:
    void dragEnterEvent(QDragEnterEvent *e) override { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }
    void dropEvent(QDropEvent *e) override { QStringList l; for (const auto &u : e->mimeData()->urls()) l << u.toString(); openFiles(l); }
    bool eventFilter(QObject *o, QEvent *e) override {
        if (e->type() == QEvent::MouseMove && isFullScreen()) bar->show(), unsetCursor(), hide_.start();
        if (e->type() == QEvent::MouseButtonDblClick && (o == video || o == dark || o == visual)) return full(), true;
        if (e->type() == QEvent::KeyPress && o == focusWidget() && !qobject_cast<QLineEdit *>(o)) {
            const int k = static_cast<QKeyEvent *>(e)->key();
            if (k == Qt::Key_Escape && isFullScreen()) return full(), true;
            if (k == Qt::Key_Space) return act(Transport::Play), true;
            if (stage->currentWidget() == dark && (k == Qt::Key_Left || k == Qt::Key_Right)) return mpv.run({"seek", k == Qt::Key_Left ? "-10" : "10"}), true;
        }
        return QMainWindow::eventFilter(o, e);
    }

private:
    void view(bool dim) { stage->setCurrentWidget(dim ? dark : library), bar->dark = dim, bar->update(); }
    void full() {
        if (isFullScreen()) hide_.stop(), bar->show(), unsetCursor(), showNormal();
        else view(true), showFullScreen(), hide_.start();
    }
    void open() {
        const auto l = QFileDialog::getOpenFileNames(this, tr("Open"), QStandardPaths::writableLocation(QStandardPaths::MusicLocation), tr("Media files (*.mp3 *.m4a *.flac *.ogg *.opus *.wav *.wma *.aac *.mp4 *.mkv *.webm *.mov *.avi *.wmv *.mpg *.mpeg *.ogv *.m3u);;All files (*)"));
        if (!l.isEmpty()) openFiles(l);
    }
    void start(const QList<Track> &l, int at) { order = l, refill(), play(at); }
    void refill() {
        queue->clear();
        for (const auto &t : std::as_const(order)) new QTreeWidgetItem(queue, {t.title, t.seconds ? clock(t.seconds) : QString()});
        if (auto *i = queue->topLevelItem(now)) queue->setCurrentItem(i);
        int s = 0;
        for (const auto &t : std::as_const(order)) s += t.seconds;
        total->setText(order.isEmpty() ? QString() : (order.size() == 1 ? tr("1 item") : tr("%1 items").arg(order.size())) + QStringLiteral(", ") + (s < 60 ? tr("%1 seconds").arg(s) : s < 120 ? tr("1 minute") : tr("%1 minutes").arg(s / 60)));
        card->any = !order.isEmpty(), card->track = order.value(std::max(0, now)), card->update();
    }
    void empty() { stop(), order.clear(), now = -1, refill(); }
    void cover() {
        const QPixmap m = Covers::self()->get(track());
        const qreal d = devicePixelRatioF();
        QPixmap b(QSize(276, 276) * d);
        b.setDevicePixelRatio(d), b.fill(Qt::transparent);
        QPainter p(&b);
        if (track().file.isEmpty()) p.drawPixmap(74, 74, look::pixmap(look::icon(QStringLiteral("heptane-player")), 128, this));
        else Covers::self()->draw(&p, QRectF(8, 8, 256, 256), track());
        p.end(), art->setPixmap(b);
    }
    void reach(const QString &k, bool note = true) {
        for (QTreeWidgetItemIterator i(nav); *i; ++i) {
            if ((*i)->data(0, Qt::UserRole).toString() != k) continue;
            const QSignalBlocker b(nav);
            if (note && k != place) past << place, future.clear();
            place = k, nav->setCurrentItem(*i), filter();
            return;
        }
    }
    void play(int i) {
        if (i < 0 || i >= order.size()) return;
        now = i;
        waiting.clear();
        mpv.set("pause", QStringLiteral("no"));
        if (auto *q = queue->topLevelItem(i)) queue->setCurrentItem(q);
        view(order[i].video || stage->currentWidget() == dark);
        if (order[i].video && !(video && video->live())) waiting = order[i].file, screen();
        else mpv.run({"loadfile", order[i].file});
        sync();
    }
    void scenes(QPoint at) {
        QMenu m(this);
        auto *g = m.addMenu(tr("Visualizations"));
        for (auto [t, k] : {std::pair{tr("No visualization"), "none"}, {tr("Album art"), ""}, {tr("Alchemy"), "alchemy"}, {tr("Bars"), "bars"}, {tr("Waves"), "waves"}}) {
            auto *a = g->addAction(t, this, [this, k] {
                conf.setValue("visual", QString::fromLatin1(k)), sync();
            });
            a->setCheckable(true), a->setChecked(conf.value("visual").toString() == QLatin1String(k));
        }
        m.addSeparator();
        m.addAction(isFullScreen() ? tr("Exit full screen") : tr("Full screen"), this, [this] { full(); });
        m.addAction(tr("Go to Library"), this, [this] { if (isFullScreen()) full(); view(false); });
        m.exec(at);
    }
    void stop() { mpv.run({"stop"}); if (isFullScreen()) full(); view(false); }
    void step(int d, bool own = false) {
        if (order.isEmpty()) return;
        int n = bar->shuffle && d > 0 && order.size() > 1 ? int(QRandomGenerator::global()->bounded(order.size() - 1)) : now + d;
        if (bar->shuffle && d > 0 && n >= now) ++n;
        if (n >= order.size()) { if (own && !bar->repeat) return stop(); n = 0; }
        play(n < 0 ? int(order.size()) - 1 : n);
    }
    void screen() {
        if (video) return;
        video = new Video(&mpv);
        dark->layout()->addWidget(video);
        static_cast<QVBoxLayout *>(dark->layout())->setStretchFactor(video, 1000);
        connect(video, &Video::ready, this, [this] { if (!waiting.isEmpty()) mpv.run({"loadfile", std::exchange(waiting, {})}); });
    }
    void sync() {
        const auto t = track();
        const bool on = !mpv.idle;
        bar->playing = on && !mpv.paused, bar->active = on;
        bar->title = on ? t.title : QString(), bar->note = on ? (t.artist.isEmpty() ? t.album : t.album.isEmpty() ? t.artist : t.artist + QStringLiteral(" - ") + t.album) : QString();
        caption->setText(bar->title), cover();
        list->playing = on ? t.file : QString(), list->viewport()->update();
        if (on) card->track = t, card->any = true, card->update();
        const bool film = !waiting.isEmpty() || (on && mpv.film);
        if (video) video->setVisible(film);
        const QString k = conf.value("visual").toString();
        const bool drawn = !film && on && !k.isEmpty();
        visual->set(k, drawn && bar->playing), visual->setVisible(drawn), art->setVisible(!film && !drawn), caption->setVisible(!film && !drawn);
        setWindowTitle(on && !t.title.isEmpty() ? tr("%1 - Media Player").arg(t.title) : tr("Media Player"));
        bar->update();
        Q_EMIT status();
    }
    void tree() {
        const auto was = nav->currentItem() ? nav->currentItem()->data(0, Qt::UserRole) : QVariant(QStringLiteral("music"));
        const QSignalBlocker b(nav);
        nav->clear();
        auto add = [&](QTreeWidgetItem *in, const QString &t, const QString &key, const QString &icon) {
            auto *i = in ? new QTreeWidgetItem(in, {t}) : new QTreeWidgetItem(nav, {t});
            i->setData(0, Qt::UserRole, key), i->setIcon(0, look::icon(icon));
            if (key == was.toString()) nav->setCurrentItem(i);
            return i;
        };
        auto *m = add(nullptr, tr("Music"), QStringLiteral("music"), QStringLiteral("folder-music"));
        for (auto [t, k, f] : {std::tuple{tr("Artist"), "artist", &Track::artist}, {tr("Album"), "album", &Track::album}, {tr("Genre"), "genre", &Track::genre}}) {
            auto *g = add(m, t, QStringLiteral("music:") + QLatin1String(k), QStringLiteral("folder"));
            QSet<QString> seen;
            for (const auto &x : std::as_const(all)) if (!x.video && !(x.*f).isEmpty()) seen << x.*f;
            auto l = seen.values();
            std::ranges::sort(l, [](const QString &a, const QString &c) { return QString::localeAwareCompare(a, c) < 0; });
            for (const auto &x : std::as_const(l)) add(g, x, QLatin1String(k) + u':' + x, QStringLiteral("audio-x-generic"));
        }
        add(nullptr, tr("Videos"), QStringLiteral("video"), QStringLiteral("folder-videos"));
        m->setExpanded(true);
        if (!nav->currentItem()) nav->setCurrentItem(m);
    }
    void scan() {
        QtConcurrent::run([] {
            QList<Track> l;
            for (auto loc : {QStandardPaths::MusicLocation, QStandardPaths::MoviesLocation}) {
                QDirIterator i(QStandardPaths::writableLocation(loc), {"*.mp3", "*.m4a", "*.flac", "*.ogg", "*.opus", "*.wav", "*.wma", "*.aac", "*.mp4", "*.mkv", "*.webm", "*.mov", "*.avi", "*.wmv", "*.mpg", "*.mpeg", "*.ogv", "*.m4v"}, QDir::Files, QDirIterator::Subdirectories);
                while (i.hasNext()) l << inspect(i.next());
            }
            return l;
        }).then(this, [this](const QList<Track> &l) { all = l, tree(), filter(); });
    }
    void filter() {
        const QString key = nav->currentItem() ? nav->currentItem()->data(0, Qt::UserRole).toString() : QStringLiteral("music"), kind = key.section(u':', 0, 0), what = key.section(u':', 1), s = search->text();
        QList<int> l;
        for (int i = 0; i < all.size(); ++i) {
            const auto &t = all[i];
            if (t.video != (kind == u"video") || (kind == u"artist" && t.artist != what) || (kind == u"album" && t.album != what) || (kind == u"genre" && t.genre != what)) continue;
            if (!s.isEmpty() && !t.title.contains(s, Qt::CaseInsensitive) && !t.artist.contains(s, Qt::CaseInsensitive) && !t.album.contains(s, Qt::CaseInsensitive)) continue;
            l << i;
        }
        list->set(all, l);
        top->trail = {{tr("Library"), QStringLiteral("music")}};
        if (kind == u"video") top->trail << QPair{tr("Videos"), kind} << QPair{tr("All videos"), kind};
        else {
            top->trail << QPair{tr("Music"), QStringLiteral("music")};
            const QString by = kind == u"music" ? what : kind;
            if (!by.isEmpty()) top->trail << QPair{by == u"artist" ? tr("Artist") : by == u"album" ? tr("Album") : tr("Genre"), QStringLiteral("music:") + by};
            top->trail << (kind == u"music" ? QPair{tr("All music"), key} : QPair{what, key});
        }
        top->back = !past.isEmpty(), top->on = !future.isEmpty(), top->update();
    }
};

class Root : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(QString Identity READ identity)
    Q_PROPERTY(QString DesktopEntry READ entry)
    Q_PROPERTY(bool CanQuit READ yes)
    Q_PROPERTY(bool CanRaise READ yes)
public:
    explicit Root(Player *p) : QDBusAbstractAdaptor(p), p(p) {}
    QString identity() const { return tr("Media Player"); }
    QString entry() const { return QStringLiteral("heptane-player"); }
    bool yes() const { return true; }
public Q_SLOTS:
    void Raise() { p->show(), p->raise(), p->activateWindow(); }
    void Quit() { p->close(); }

private:
    Player *p;
};

class Remote : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ state)
    Q_PROPERTY(QVariantMap Metadata READ data)
    Q_PROPERTY(bool CanPlay READ yes)
    Q_PROPERTY(bool CanPause READ yes)
    Q_PROPERTY(bool CanGoNext READ yes)
    Q_PROPERTY(bool CanGoPrevious READ yes)
    Q_PROPERTY(bool CanControl READ yes)
public:
    explicit Remote(Player *p) : QDBusAbstractAdaptor(p), p(p) {
        connect(p, &Player::status, this, [this] {
            auto m = QDBusMessage::createSignal("/org/mpris/MediaPlayer2", "org.freedesktop.DBus.Properties", "PropertiesChanged");
            QDBusConnection::sessionBus().send(m << "org.mpris.MediaPlayer2.Player" << QVariantMap{{"PlaybackStatus", state()}, {"Metadata", data()}} << QStringList());
        });
    }
    QString state() const { return p->stopped() ? QStringLiteral("Stopped") : p->playing() ? QStringLiteral("Playing") : QStringLiteral("Paused"); }
    QVariantMap data() const {
        const auto t = p->track();
        return {{"mpris:trackid", QVariant::fromValue(QDBusObjectPath("/org/heptane/track"))}, {"xesam:title", t.title}, {"xesam:artist", QStringList{t.artist}}, {"xesam:album", t.album}, {"mpris:length", qlonglong(t.seconds) * 1000000}};
    }
    bool yes() const { return true; }
public Q_SLOTS:
    void PlayPause() { p->act(Transport::Play); }
    void Play() { if (!p->playing()) p->act(Transport::Play); }
    void Pause() { if (p->playing()) p->act(Transport::Play); }
    void Stop() { p->act(Transport::Stop); }
    void Next() { p->act(Transport::Next); }
    void Previous() { p->act(Transport::Prev); }

private:
    Player *p;
};

class Files : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.heptane.Player")
public:
    explicit Files(Player *p) : QDBusAbstractAdaptor(p), p(p) {}
public Q_SLOTS:
    void Open(const QStringList &l) { p->openFiles(l), p->show(), p->activateWindow(); }

private:
    Player *p;
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    setlocale(LC_NUMERIC, "C");
    app.setApplicationName(QStringLiteral("heptane-player"));
    app.setDesktopFileName(QStringLiteral("heptane-player"));
    app.setWindowIcon(look::icon(QStringLiteral("heptane-player")));
    auto bus = QDBusConnection::sessionBus();
    auto l = app.arguments().mid(1);
    for (auto &f : l) if (!f.contains(u"://")) f = QFileInfo(f).absoluteFilePath();
    if (!bus.registerService(QStringLiteral("org.mpris.MediaPlayer2.heptane"))) {
        bus.call(QDBusMessage::createMethodCall("org.mpris.MediaPlayer2.heptane", "/org/mpris/MediaPlayer2", "org.heptane.Player", "Open") << l);
        return 0;
    }
    Player p;
    new Root(&p), new Remote(&p), new Files(&p);
    bus.registerObject(QStringLiteral("/org/mpris/MediaPlayer2"), &p, QDBusConnection::ExportAdaptors);
    p.show();
    if (!l.isEmpty()) p.openFiles(l);
    return app.exec();
}

#include "player.moc"
