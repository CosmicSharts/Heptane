#include "apps.h"
#include "../lib/print.h"
#include <QtConcurrent>
#include <exiv2/exiv2.hpp>

class Photos : public QMainWindow {
    Q_OBJECT
public:
    explicit Photos(const QString &path) {
        setAttribute(Qt::WA_DeleteOnClose);
        look::remember(this, QStringLiteral("photos"), {860, 640}, true);
        setMinimumSize(480, 320);
        bar = new Bar(this), view = new View(this), deck = new Deck(this);
        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        v->setContentsMargins(0, 0, 0, 0), v->setSpacing(0);
        v->addWidget(bar), v->addWidget(view, 1), v->addWidget(deck);
        setCentralWidget(w);
        show_.setInterval(5000);
        connect(&show_, &QTimer::timeout, this, [this] { step(1); });
        for (auto [k, f] : std::initializer_list<std::pair<QKeySequence, void (Photos::*)()>>{{QKeySequence(Qt::CTRL | Qt::Key_Period), &Photos::right}, {QKeySequence(Qt::CTRL | Qt::Key_Comma), &Photos::left}, {QKeySequence::Delete, &Photos::remove}, {QKeySequence::Print, &Photos::print}, {QKeySequence::Copy, &Photos::copy}, {QKeySequence(Qt::Key_F11), &Photos::slides}})
            connect(new QShortcut(k, this), &QShortcut::activated, this, f);
        path.isEmpty() ? choose() : open(path);
    }

    void step(int d) { if (files.size() > 1) at = (at + d + files.size()) % files.size(), load(); }
    void left() { turn(-90); }
    void right() { turn(90); }

    void turn(int by) {
        if (image.isNull() || !ready) return;
        image = image.transformed(QTransform().rotate(by)), angle = (angle + by + 360) % 360;
        scaled = {}, view->update();
    }

    void remove() {
        if (files.isEmpty()) return;
        if (look::asksFirst()) {
            auto *never = new QCheckBox(tr("Don't ask me again"));
            bool off = false;
            connect(never, &QCheckBox::toggled, never, [&off](bool on) { off = on; });
            if (look::ask(this, tr("Delete File"), tr("Are you sure you want to move this file to the Recycle Bin?"), {{tr("Yes"), QMessageBox::Yes}, {tr("No"), QMessageBox::No}}, QFileInfo(files[at]).fileName(), never) != QMessageBox::Yes) return;
            if (off) look::askNoMore();
        }
        if (!QFile::moveToTrash(files[at])) return void(QMessageBox::critical(this, tr("Delete File"), tr("The file could not be deleted.")));
        files.removeAt(at), angle = 0;
        if (files.isEmpty()) return void(close());
        at %= files.size(), load();
    }

    void slides() {
        if (isFullScreen()) return leave();
        was = windowState();
        bar->hide(), deck->hide(), showFullScreen(), show_.start(), view->setCursor(Qt::BlankCursor), view->update();
    }
    void leave() { show_.stop(), bar->show(), deck->show(), view->unsetCursor(), setWindowState(was), show(); }

    void copy() { QGuiApplication::clipboard()->setImage(image); }
    void print() {
        QPrinter out;
        if (image.isNull() || !prints::ask(&out, this, 1)) return;
        QPainter p(&out);
        const QRect v = p.viewport();
        const QSize s = image.size().scaled(v.size(), Qt::KeepAspectRatio);
        p.drawImage(QRect(QPoint((v.width() - s.width()) / 2, (v.height() - s.height()) / 2), s), image);
    }
    void choose() {
        const QString f = QFileDialog::getOpenFileName(this, tr("Open"), QStandardPaths::writableLocation(QStandardPaths::PicturesLocation), tr("Pictures (*.png *.jpg *.jpeg *.gif *.bmp *.webp *.tif *.tiff *.svg *.avif *.heic *.ico)"));
        if (!f.isEmpty()) open(f);
    }

    void open(const QString &f) {
        static const QStringList kinds = [] { QStringList l; for (const auto &k : QImageReader::supportedImageFormats()) l << QStringLiteral("*.") + QString::fromLatin1(k); return l; }();
        const QFileInfo i(f);
        QCollator c;
        c.setNumericMode(true), c.setCaseSensitivity(Qt::CaseInsensitive);
        auto l = i.dir().entryList(kinds, QDir::Files);
        std::ranges::sort(l, [&](const QString &a, const QString &b) { return c.compare(a, b) < 0; });
        if (!l.contains(i.fileName())) l << i.fileName();
        files.clear();
        for (const auto &n : std::as_const(l)) files << i.dir().filePath(n);
        at = l.indexOf(i.fileName());
        load();
    }

protected:
    void closeEvent(QCloseEvent *) override { commit(); }
    void keyPressEvent(QKeyEvent *e) override {
        switch (e->key()) {
        case Qt::Key_Left: case Qt::Key_Up: case Qt::Key_PageUp: return step(-1);
        case Qt::Key_Right: case Qt::Key_Down: case Qt::Key_PageDown: case Qt::Key_Space: return step(1);
        case Qt::Key_Escape: return isFullScreen() ? leave() : void(close());
        case Qt::Key_Plus: case Qt::Key_Equal: return view->zoomBy(1.25);
        case Qt::Key_Minus: return view->zoomBy(.8);
        }
    }

private:
    static QImage read(const QString &f) {
        QImageReader r(f);
        r.setAutoTransform(true), r.setAllocationLimit(1024);
        return r.read();
    }

    void commit() {
        if (!angle || edited.isEmpty()) return;
        const QString f = std::exchange(edited, {});
        QImageReader r(f);
        const auto kind = r.format();
        if (kind != "svg" && kind != "gif" && QImageWriter::supportedImageFormats().contains(kind)) {
            const std::string name = QFile::encodeName(f).toStdString();
            Exiv2::Image::UniquePtr old;
            if (kind == "jpeg" || kind == "png" || kind == "webp") try { old = Exiv2::ImageFactory::open(name), old->readMetadata(); } catch (const Exiv2::Error &) { old.reset(); }
            QSaveFile out(f);
            if (!out.open(QIODevice::WriteOnly) || !image.save(&out, kind.constData(), 95) || !out.commit()) old.reset(), QMessageBox::warning(this, tr("Photo Viewer"), tr("You can't rotate this picture. The file might be in use or open in another program, or the file or folder might be read-only.") + u'\n' + look::path(f));
            if (old) try {
                const auto to = Exiv2::ImageFactory::open(name);
                to->readMetadata(), to->setMetadata(*old);
                if (auto &x = to->exifData(); !x.empty()) x["Exif.Image.Orientation"] = uint16_t(1);
                to->writeMetadata();
            } catch (const Exiv2::Error &) {}
        }
        angle = 0;
    }

    void load() {
        commit();
        const QString f = files[at];
        edited = f;
        setWindowTitle(tr("%1 - Photo Viewer").arg(QFileInfo(f).fileName()));
        delete movie, ready = false;
        if (QImageReader m(f); m.supportsAnimation() && m.imageCount() > 1) {
            movie = new QMovie(f, {}, this);
            connect(movie, &QMovie::frameChanged, this, [this] { if (!angle) image = movie->currentImage(), ready = true; scaled = {}, view->update(); });
            movie->start();
            return view->fit();
        }
        const int ticket = ++serial;
        auto show = [this](const QImage &i) { image = i, ready = true, failed = i.isNull(), scaled = {}, view->fit(); };
        if (cache.contains(f)) show(cache[f]);
        else QtConcurrent::run(read, f).then(this, [this, ticket, f, show](const QImage &i) { cache[f] = i; if (ticket == serial) show(i); });
        QSet<QString> keep{f};
        for (int d : {1, -1}) {
            const QString n = files[(at + d + files.size()) % files.size()];
            keep << n;
            if (!cache.contains(n)) QtConcurrent::run(read, n).then(this, [this, n](const QImage &i) { cache[n] = i; });
        }
        cache.removeIf([&](auto it) { return !keep.contains(it.key()); });
    }

    class Bar : public QWidget {
    public:
        explicit Bar(Photos *p) {
            auto *h = new QHBoxLayout(this);
            h->setContentsMargins(6, 3, 6, 3), h->setSpacing(2);
            setFixedHeight(31);
            auto add = [&](const QString &t, auto go) { auto *b = new QToolButton; b->setText(t), b->setAutoRaise(true), b->setFocusPolicy(Qt::NoFocus), b->setProperty("heptane-bar", true); connect(b, &QToolButton::clicked, p, go); h->addWidget(b); return b; };
            auto *f = add(tr("File"), [] {});
            auto *m = new QMenu(f);
            m->addAction(tr("Open..."), p, [p] { p->choose(); }), m->addAction(tr("Copy"), p, &Photos::copy), m->addAction(tr("Delete"), p, &Photos::remove);
            m->addSeparator();
            m->addAction(tr("Exit"), p, &QWidget::close);
            f->setMenu(m), f->setPopupMode(QToolButton::InstantPopup);
            add(tr("Print"), [p] { p->print(); });
            add(tr("E-mail"), [p] { if (!p->files.isEmpty()) QProcess::startDetached(QStringLiteral("xdg-email"), {QStringLiteral("--attach"), p->files[p->at]}); });
            add(tr("Open file location"), [p] {
                if (p->files.isEmpty()) return;
                auto c = QDBusMessage::createMethodCall("org.heptane.Shell", "/Shell", "org.heptane.Shell", "Explore");
                QDBusConnection::sessionBus().send(c << QFileInfo(p->files[p->at]).path());
            });
            h->addStretch();
        }

    protected:
        void paintEvent(QPaintEvent *) override { QPainter p(this); look::commandBar(&p, rect()); }
    };

    class View : public QWidget {
    public:
        Photos *p;
        qreal zoom = 0;
        QPointF pan;
        explicit View(Photos *p) : p(p) { setAttribute(Qt::WA_OpaquePaintEvent); }
        void fit() { zoom = 0, pan = {}, update(); if (p->deck) p->deck->update(); }
        qreal natural() const {
            const QSizeF s = p->image.size() / devicePixelRatioF(), room = p->isFullScreen() ? size() : size() - QSize(24, 24);
            return s.isEmpty() ? 1 : std::min({1.0, room.width() / s.width(), room.height() / s.height()});
        }
        qreal now() const { return zoom > 0 ? zoom : natural(); }
        void zoomTo(qreal z, QPointF about) {
            const qreal n = natural(), old = now();
            z = std::clamp(z, n, 12.0);
            const QPointF c = about - rect().center();
            pan = c - (c - pan) * (z / old);
            zoom = z <= n * 1.001 ? 0 : z;
            clampPan(), update(), p->deck->update();
        }
        void zoomBy(qreal f) { zoomTo(now() * f, rect().center()); }

    protected:
        void clampPan() {
            const QSizeF s = QSizeF(p->image.size()) / devicePixelRatioF() * now();
            const qreal x = std::max(0.0, (s.width() - width()) / 2), y = std::max(0.0, (s.height() - height()) / 2);
            pan = {std::clamp(pan.x(), -x, x), std::clamp(pan.y(), -y, y)};
        }
        void paintEvent(QPaintEvent *) override {
            QPainter q(this);
            q.fillRect(rect(), p->isFullScreen() ? QColor(Qt::black) : look::tone(0xeef3fa));
            if (p->image.isNull()) {
                q.setFont(look::font());
                if (p->failed) q.drawText(rect(), Qt::AlignCenter, tr("Photo Viewer can't open this picture because the file appears to be damaged, corrupted, or is too large."));
                return;
            }
            const qreal d = devicePixelRatioF(), z = now();
            const QSizeF s = QSizeF(p->image.size()) / d * z;
            const QRectF to(QPointF(rect().center()) + pan - QPointF(s.width() / 2, s.height() / 2) + QPointF(.5, .5), s);
            if (z < 1) {
                const QSize px = (s * d).toSize();
                if (p->scaled.size() != px) p->scaled = QPixmap::fromImage(p->image.scaled(px, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)), p->scaled.setDevicePixelRatio(d);
                q.drawPixmap(to.topLeft().toPoint(), p->scaled);
            } else q.setRenderHint(QPainter::SmoothPixmapTransform, z < 4), q.drawImage(to, p->image);
        }
        void wheelEvent(QWheelEvent *e) override { zoomTo(now() * std::pow(1.0015, e->angleDelta().y()), e->position()); }
        void mousePressEvent(QMouseEvent *e) override { from = e->position(), start = pan; if (zoom > 0) setCursor(Qt::ClosedHandCursor); }
        void mouseMoveEvent(QMouseEvent *e) override { if (zoom > 0 && e->buttons()) pan = start + e->position() - from, clampPan(), update(); }
        void mouseReleaseEvent(QMouseEvent *) override { if (!p->isFullScreen()) unsetCursor(); }
        void mouseDoubleClickEvent(QMouseEvent *e) override { zoom > 0 ? fit() : zoomTo(1, e->position()); }
        void resizeEvent(QResizeEvent *) override { clampPan(); }
        void contextMenuEvent(QContextMenuEvent *e) override {
            QMenu m(this);
            if (p->isFullScreen()) m.addAction(tr("Exit"), p, &Photos::leave);
            else {
                m.addAction(tr("Set as desktop background"), p, [this] { QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall("org.heptane.Shell", "/Shell", "org.heptane.Shell", "Wallpaper") << p->files.value(p->at)); });
                m.addSeparator();
                m.addAction(tr("Rotate clockwise"), p, &Photos::right), m.addAction(tr("Rotate counterclockwise"), p, &Photos::left);
                m.addSeparator();
                m.addAction(tr("Copy"), p, &Photos::copy), m.addAction(tr("Delete"), p, &Photos::remove);
            }
            m.exec(e->globalPos());
        }

    private:
        QPointF from, start;
    };

    class Deck : public QWidget {
    public:
        enum { None, Zoom, Fit, Prev, Play, Next, Left, Right, Delete };
        Photos *p;
        int hot = None, down = None;
        explicit Deck(Photos *p) : p(p) { setFixedHeight(58), setMouseTracking(true); }

    protected:
        QRect cell(int i) const {
            const int c = width() / 2, y = height() / 2;
            switch (i) {
            case Zoom: return {c - 186, y - 13, 38, 26};
            case Fit: return {c - 142, y - 13, 30, 26};
            case Prev: return {c - 76, y - 14, 58, 28};
            case Play: return {c - 24, y - 24, 48, 48};
            case Next: return {c + 18, y - 14, 58, 28};
            case Left: return {c + 98, y - 13, 28, 26};
            case Right: return {c + 128, y - 13, 28, 26};
            case Delete: return {c + 164, y - 13, 28, 26};
            }
            return {};
        }
        int at(QPoint q) const { for (int i : {Play, Zoom, Fit, Prev, Next, Left, Right, Delete}) if (cell(i).contains(q)) return i; return None; }
        void paintEvent(QPaintEvent *) override {
            QPainter q(this);
            q.fillRect(rect(), look::vertical(rect(), {{0, 0xffe8f0fa}, {.5, 0xffd6e3f3}, {.51, 0xffc7d8ed}, {1, 0xffdbe8f7}}));
            q.fillRect(0, 0, width(), 1, look::tone(0xaebfd4));
            q.setRenderHint(QPainter::Antialiasing);
            const QRect pill(cell(Zoom).left() - 8, height() / 2 - 17, cell(Delete).right() - cell(Zoom).left() + 17, 34);
            look::panel(&q, pill, 17, look::vertical(pill, {{0, 0xfff6fafe}, {.5, 0xffdfeaf6}, {.51, 0xffcfdeef}, {1, 0xffe6f0fa}}), 0xff9fb4cd, 0xffffffff);
            for (int i : {Zoom, Fit, Prev, Next, Left, Right, Delete}) {
                const qreal f = look::Fade::value(this, i, hot == i, this);
                if (f <= 0 && down != i) continue;
                q.setOpacity(down == i ? 1 : f);
                const QRectF r = QRectF(cell(i)).adjusted(1, 0, -1, 0);
                look::panel(&q, r, i == Prev || i == Next ? 13 : 4, look::vertical(r, down == i ? look::Stops{{0, 0xff9cc4e8}, {1, 0xffc8e2f7}} : look::Stops{{0, 0xffeaf6ff}, {.5, 0xffc2e2fa}, {.51, 0xffa6d4f5}, {1, 0xffd2efff}}), 0xff6f9cc4, 0xb0ffffff);
                q.setOpacity(1);
            }
            const QColor ink = look::tone(0x2c4f7c);
            auto pen = [&](qreal w) { q.setPen(QPen(ink, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)), q.setBrush(Qt::NoBrush); };
            QPointF c = QRectF(cell(Zoom)).center() - QPointF(5, 0);
            pen(2), q.drawEllipse(c - QPointF(1, 2), 5, 5), q.drawLine(c + QPointF(3, 2), c + QPointF(6.5, 5.5));
            look::arrow(&q, c + QPointF(13, 0), 6, Qt::DownArrow, ink);
            c = QRectF(cell(Fit)).center();
            pen(1.6), q.drawRect(QRectF(c.x() - 8, c.y() - 6, 16, 12));
            if (p->view->zoom > 0) q.fillRect(QRectF(c.x() - 5, c.y() - 3, 10, 6), ink);
            else for (int s : {-1, 1}) q.drawLine(c + QPointF(s * 2, s * 1.2), c + QPointF(s * 5, s * 3));
            for (int i : {Prev, Next}) {
                const int s = i == Prev ? -1 : 1;
                c = QRectF(cell(i)).center() + QPointF(s * 6, 0);
                q.setPen(Qt::NoPen), q.setBrush(ink);
                q.drawPolygon(QPolygonF{c + QPointF(-5 * s, -6), c + QPointF(4 * s, 0), c + QPointF(-5 * s, 6)});
                q.drawRect(QRectF(c.x() + (s > 0 ? 4 : -6), c.y() - 6, 2, 12));
            }
            const QRectF o = cell(Play);
            const qreal f = look::Fade::value(this, Play, hot == Play, this);
            QRadialGradient g(o.center() + QPointF(0, 12), 34);
            g.setColorAt(0, QColor::fromHslF(.56, .95, .72 + .08 * f)), g.setColorAt(.6, QColor::fromHslF(.59, .85, .46 + .08 * f)), g.setColorAt(1, QColor(0x123a70));
            q.setPen(QPen(QColor(0x40608a), 1)), q.setBrush(QColor(0xf4f9ff)), q.drawEllipse(o.adjusted(1, 1, -1, -1));
            q.setPen(Qt::NoPen), q.setBrush(g), q.drawEllipse(o.adjusted(4, 4, -4, -4));
            q.setBrush(look::vertical(QRectF(o.left(), o.top() + 5, o.width(), 18), {{0, 0xc0ffffff}, {1, 0x20ffffff}})), q.drawEllipse(QRectF(o.left() + 9, o.top() + 5, o.width() - 18, 18));
            q.setPen(QPen(Qt::white, 1.8)), q.setBrush(Qt::NoBrush), q.drawRect(QRectF(o.center().x() - 9, o.center().y() - 6, 18, 12)), q.drawLine(o.center() + QPointF(-5, 10), o.center() + QPointF(5, 10)), q.drawLine(o.center() + QPointF(0, 6), o.center() + QPointF(0, 10));
            for (int i : {Left, Right}) {
                const int s = i == Left ? 1 : -1;
                c = QRectF(cell(i)).center();
                pen(2), q.drawArc(QRectF(c.x() - 6, c.y() - 6, 12, 12), (s > 0 ? 150 : 30) * 16, s * 250 * 16);
                const QPointF tip = c + QPointF(-5.2 * s, -3);
                q.setPen(Qt::NoPen), q.setBrush(ink), q.drawPolygon(QPolygonF{tip + QPointF(-3.8 * s, -3.4), tip + QPointF(3.8 * s, -1), tip + QPointF(-1.8 * s, 4)});
            }
            c = QRectF(cell(Delete)).center();
            q.setPen(QPen(QColor(0xd02818), 3, Qt::SolidLine, Qt::RoundCap)), q.drawLine(c - QPointF(4.5, 4.5), c + QPointF(4.5, 4.5)), q.drawLine(c - QPointF(4.5, -4.5), c + QPointF(4.5, -4.5));
        }
        void mouseMoveEvent(QMouseEvent *e) override { if (const int h = at(e->position().toPoint()); h != hot) hot = h, update(); }
        void leaveEvent(QEvent *) override { hot = None, update(); }
        void mousePressEvent(QMouseEvent *e) override { down = at(e->position().toPoint()), update(); }
        void mouseReleaseEvent(QMouseEvent *e) override {
            const int d = std::exchange(down, None);
            update();
            if (d != at(e->position().toPoint())) return;
            switch (d) {
            case Prev: return p->step(-1);
            case Next: return p->step(1);
            case Play: return p->slides();
            case Left: return p->left();
            case Right: return p->right();
            case Delete: return p->remove();
            case Fit: return p->view->zoom > 0 ? p->view->fit() : p->view->zoomTo(1, p->view->rect().center());
            case Zoom: {
                QMenu m(this);
                auto *a = new QWidgetAction(&m);
                auto *s = new QSlider(Qt::Vertical);
                s->setFixedSize(34, 130), s->setRange(0, 100);
                const qreal lo = std::log(p->view->natural()), hi = std::log(8.0);
                s->setValue(int(100 * (std::log(p->view->now()) - lo) / (hi - lo)));
                connect(s, &QSlider::valueChanged, this, [=, this](int v) { p->view->zoomTo(std::exp(lo + (hi - lo) * v / 100), p->view->rect().center()); });
                a->setDefaultWidget(s), m.addAction(a);
                m.exec(mapToGlobal(cell(Zoom).topLeft()) - QPoint(0, 140));
            }
            }
        }
    };

    QSettings conf{QStringLiteral("heptane"), QStringLiteral("photos")};
    Bar *bar = nullptr;
    View *view = nullptr;
    Deck *deck = nullptr;
    QStringList files;
    int at = 0, angle = 0, serial = 0;
    QString edited;
    QImage image;
    QPixmap scaled;
    QHash<QString, QImage> cache;
    QPointer<QMovie> movie;
    QTimer show_;
    Qt::WindowStates was;
    bool failed = false, ready = false;
};

QWidget *photos() {
    const QString p = qApp->arguments().value(1);
    return new Photos(p.startsWith(u"file:") ? QUrl(p).toLocalFile() : p);
}

#include "photos.moc"
