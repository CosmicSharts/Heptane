#include "shell.h"

class Balloon : public QWidget {
public:
    static Balloon *self() {
        static auto *b = new Balloon;
        return b;
    }
    void push(const Note &n) {
        for (auto &q : queue) if (q.id == n.id) return void(q = n);
        if (isVisible() && now.id == n.id) return present(n);
        queue << n;
        if (!isVisible()) next();
    }
    void drop(uint id) {
        queue.removeIf([id](const Note &n) { return n.id == id; });
        if (isVisible() && now.id == id) next();
    }

private:
    Balloon() {
        setMouseTracking(true);
        setWindowTitle(QStringLiteral("Notification"));
        resize(280, 80);
        dock(this, Layer::LayerOverlay, {Layer::AnchorBottom | Layer::AnchorRight});
        life.setSingleShot(true);
        connect(&life, &QTimer::timeout, this, [this] { Notes::self()->close(now.id, 1); });
    }
    void next() {
        if (queue.isEmpty()) return hide(), life.stop();
        present(queue.takeFirst());
    }
    void present(const Note &n) {
        now = n;
        const QFontMetrics fm(look::font());
        const int text = 300;
        const QRect t = fm.boundingRect(QRect(0, 0, text, 400), Qt::TextWordWrap, n.body);
        const int head = QFontMetrics(look::font(9, QFont::Bold)).horizontalAdvance(n.title);
        const int w = std::clamp(std::max(t.width(), head + 26), 160, text) + 24 + (n.image.isNull() ? 24 : 58);
        buttons.clear();
        int x = 14;
        for (int i = 0; i + 1 < n.actions.size(); i += 2)
            if (n.actions[i] != QLatin1String("default")) {
                const int a = fm.horizontalAdvance(n.actions[i + 1]);
                buttons << qMakePair(QRect(x, 0, a, 18), n.actions[i]);
                x += a + 18;
            }
        const int h = 14 + 20 + std::max(t.height(), n.image.isNull() ? 0 : 32) + (buttons.isEmpty() ? 0 : 24) + 12 + Stem;
        for (auto &b : buttons) b.first.moveTop(h - Stem - 30);
        setFixedSize(std::max(w, x), h);
        Layer::get(windowHandle())->setMargins({0, 0, 26, 0});
        show();
        update();
        if (!n.urgent) life.start(std::clamp(3000 + int(n.body.size()) * 60, 5000, 12000));
        else life.stop();
    }
    QRect cross() const { return {width() - 23, 8, 15, 15}; }

    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath s;
        const qreal b = height() - Stem - .5, r = 6, w = width() - .5, at = width() - 96;
        s.addRoundedRect(QRectF(.5, .5, w - .5, b - .5), r, r);
        QPainterPath tail;
        tail.addPolygon(QPolygonF{{at, b - 1}, {at + 18, b + Stem - .5}, {at + 18, b - 1}, {at, b - 1}});
        s = s.united(tail);
        p.setPen(look::tone(0x636363));
        p.setBrush(look::vertical(QRectF(0, 0, w, b), {{0, 0xffffffff}, {1, 0xffe4e5f0}}));
        p.drawPath(s);
        int x = 12;
        if (!now.image.isNull()) {
            p.drawImage(QRect(x, 14, 40, 40), now.image);
            x += 50;
        } else {
            p.drawPixmap(x, 13, look::pixmap(look::icon(now.icon, now.urgent ? QStringLiteral("dialog-warning") : QStringLiteral("dialog-information")), 16, this));
            x += 22;
        }
        p.setFont(look::font(9, QFont::Bold));
        p.setPen(look::tone(0x003399));
        p.drawText(QRect(x, 11, width() - x - 28, 20), Qt::AlignVCenter, p.fontMetrics().elidedText(now.title, Qt::ElideRight, width() - x - 28));
        p.setFont(look::font());
        p.setPen(look::tone(0x4c4c4c));
        p.drawText(QRect(x, 34, width() - x - 12, height()), Qt::TextWordWrap, now.body);
        for (const auto &[rect, key] : std::as_const(buttons)) {
            QFont f = look::font();
            f.setUnderline(rect.contains(mouse));
            p.setFont(f);
            p.setPen(look::tone(0x0066cc));
            p.drawText(rect, Qt::AlignVCenter, now.actions[now.actions.indexOf(key) + 1]);
        }
        const QRect c = cross();
        if (c.contains(mouse)) look::panel(&p, c, 2, look::halves(c, 0xfff0a090, 0xffd86850, 0xffc03018, 0xffe86040), 0xff802010);
        p.setPen(QPen(c.contains(mouse) ? Qt::white : look::tone(0x8c8c94), 1.5));
        const QPointF m = QRectF(c).center();
        p.drawLine(m + QPointF(-2.8, -2.8), m + QPointF(2.8, 2.8));
        p.drawLine(m + QPointF(2.8, -2.8), m + QPointF(-2.8, 2.8));
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        mouse = e->position().toPoint();
        if (life.isActive()) life.start();
        update();
    }
    void leaveEvent(QEvent *) override { mouse = {-1, -1}, update(); }
    void mouseReleaseEvent(QMouseEvent *e) override {
        const QPoint q = e->position().toPoint();
        if (cross().contains(q)) return Notes::self()->close(now.id, 2);
        for (const auto &[rect, key] : std::as_const(buttons)) if (rect.contains(q)) return Notes::self()->act(now.id, key);
        if (now.actions.contains(QStringLiteral("default"))) Notes::self()->act(now.id, QStringLiteral("default"));
        else Notes::self()->close(now.id, 2);
    }

    static constexpr int Stem = 18;
    QList<Note> queue;
    Note now;
    QList<QPair<QRect, QString>> buttons;
    QPoint mouse{-1, -1};
    QTimer life;
};

Notes *Notes::self() {
    static auto *n = new Notes;
    return n;
}

Notes::Notes() {
    auto bus = QDBusConnection::sessionBus();
    bus.registerObject(QStringLiteral("/org/freedesktop/Notifications"), this, QDBusConnection::ExportAllSlots | QDBusConnection::ExportNonScriptableSignals);
    bus.registerService(QStringLiteral("org.freedesktop.Notifications"));
    auto *w = new QFileSystemWatcher({QStringLiteral("/run/heptane")}, this);
    static auto news = [](const char *file, QString &was) {
        QFile f(QString::fromLatin1(file));
        const QString now = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
        return now == std::exchange(was, now) ? QString() : now;
    };
    auto look = [this] {
        static QString drivers, features;
        static uint id = 0, extra = 0;
        const QString now = news("/run/heptane/drivers", drivers), more = news("/run/heptane/features", features), pic = QStringLiteral("applications-other");
        if (more == u"busy") extra = Notify({}, extra, pic, Bar::tr("Installing optional features"), {}, {}, {}, 0);
        if (more == u"done") extra = Notify({}, extra, pic, Bar::tr("Optional features were installed successfully"), {}, {}, {}, 0);
        if (more.startsWith(u"failed ")) extra = Notify({}, extra, pic, Bar::tr("Some optional features could not be installed"), more.mid(7), {}, {}, 0);
        if (now == u"busy") id = Notify({}, id, QStringLiteral("video-display"), Bar::tr("Installing device driver software"), {}, {}, {}, 0);
        if (now == u"done") id = Notify({}, id, QStringLiteral("video-display"), Bar::tr("Device driver software installed successfully"), Bar::tr("Restart your computer to finish."), {QStringLiteral("restart"), Bar::tr("Restart now")}, {}, 0);
    };
    connect(w, &QFileSystemWatcher::directoryChanged, this, look);
    QTimer::singleShot(4000, this, look);
}

static QImage picture(const QVariantMap &hints) {
    for (const char *k : {"image-data", "image_data", "icon_data"}) {
        const auto v = hints.value(QLatin1String(k));
        if (!v.canConvert<QDBusArgument>()) continue;
        const auto a = v.value<QDBusArgument>();
        int w, h, stride, bits, channels;
        bool alpha;
        QByteArray d;
        a.beginStructure();
        a >> w >> h >> stride >> alpha >> bits >> channels >> d;
        a.endStructure();
        if (bits != 8 || w <= 0 || h <= 0 || w > 4096 || h > 4096 || channels != (alpha ? 4 : 3) || stride < w * channels || d.size() < qint64(h - 1) * stride + qint64(w) * channels) return {};
        return QImage(reinterpret_cast<const uchar *>(d.constData()), w, h, stride, alpha ? QImage::Format_RGBA8888 : QImage::Format_RGB888).copy();
    }
    for (const char *k : {"image-path", "image_path"}) {
        const QString s = hints.value(QLatin1String(k)).toString();
        if (s.startsWith(u'/') || s.startsWith(u"file:")) return QImage(s.startsWith(u'/') ? s : QUrl(s).toLocalFile());
    }
    return {};
}

uint Notes::Notify(const QString &app, uint replaces, const QString &icon, const QString &title, const QString &body, const QStringList &actions, const QVariantMap &hints, int) {
    const uint id = replaces ? replaces : ++last;
    const auto entry = hints.value(QStringLiteral("desktop-entry")).toString();
    const auto service = entry.isEmpty() ? KService::Ptr() : KService::serviceByDesktopName(entry);
    Note n{id, app, title.isEmpty() ? app : title, QTextDocumentFragment::fromHtml(QString(body).replace(u'\n', QStringLiteral("<br>"))).toPlainText(),
           !icon.isEmpty() ? icon : service ? service->icon() : QString(), picture(hints), actions, QDateTime::currentDateTime(), hints.value(QStringLiteral("urgency")).toInt() == 2};
    log.removeIf([id](const Note &x) { return x.id == id; });
    if (!hints.value(QStringLiteral("transient")).toBool()) log << n;
    if (log.size() > 50) log.removeFirst();
    Balloon::self()->push(n);
    if (!hints.value(QStringLiteral("suppress-sound")).toBool()) {
        const QString own = hints.value(QStringLiteral("sound-file")).toString();
        if (own.endsWith(QLatin1String(".wav"))) Audio::self()->ring(own);
        else sound(hints.value(QStringLiteral("category")).toString().startsWith(QLatin1String("email")) ? QStringLiteral("message-new-email") : QStringLiteral("message-new-instant"));
    }
    Q_EMIT changed();
    return id;
}

void Notes::act(uint id, const QString &key) {
    if (key == u"restart" && std::ranges::any_of(log, [id](const Note &n) { return n.id == id && n.app.isEmpty(); })) endSession(QStringLiteral("Reboot"));
    Q_EMIT ActionInvoked(id, key);
    close(id, 2);
}

void Notes::close(uint id, uint reason) {
    if (reason != 1) log.removeIf([id](const Note &n) { return n.id == id; });
    Balloon::self()->drop(id);
    Q_EMIT NotificationClosed(id, reason);
    Q_EMIT changed();
}

QString Notes::GetServerInformation(QString &vendor, QString &version, QString &spec) {
    vendor = QStringLiteral("Heptane"), version = QStringLiteral(HEPTANE_VERSION), spec = QStringLiteral("1.2");
    return QStringLiteral("Heptane");
}
