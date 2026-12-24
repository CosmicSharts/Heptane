#include "gadget.h"
#include <QtDBus>

class Host : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.heptane.Gadgets")
public:
    QList<Gadget *> all;

    void restore() {
        for (const auto &e : Gadget::list().readEntry("List", QStringList())) show(e.section(u':', 0, 0), e);
    }

public Q_SLOTS:
    void Gallery() {
        if (!window) window = gallery([this](const QString &kind) { add(kind); });
        window->show();
        window->activateWindow();
    }
    void Front() {
        for (auto *g : std::as_const(all)) g->front(true);
        QTimer::singleShot(4000, this, [this] { for (auto *g : std::as_const(all)) g->front(false); });
    }

private:
    QPointer<QWidget> window;

    void show(const QString &kind, const QString &id) {
        auto *g = Gadget::make(kind, id);
        if (!g) return;
        all << g;
        connect(g, &Gadget::closed, this, [this](Gadget *g) {
            all.removeOne(g);
            KSharedConfig::openConfig(QStringLiteral("heptane-gadgets"))->deleteGroup(g->id);
            g->deleteLater();
            save();
            if (all.isEmpty() && (!window || !window->isVisible())) qApp->quit();
        });
        connect(g, &Gadget::gallery, this, &Host::Gallery);
        g->show();
    }
    void add(const QString &kind) {
        const auto *s = QGuiApplication::primaryScreen();
        const QString id = QStringLiteral("%1:%2").arg(kind, QString::number(QDateTime::currentMSecsSinceEpoch(), 36));
        QSize z{160, 140};
        for (const auto &k : Gadget::kinds()) if (kind == QLatin1String(k.id)) z = k.small;
        QPoint p(s->size().width() - z.width() - Gadget::Strip - 12, 14);
        auto hits = [&] { for (auto *g : std::as_const(all)) if (QRect(g->at, g->size()).intersects(QRect(p, z + QSize(Gadget::Strip, 0)))) return g; return static_cast<Gadget *>(nullptr); };
        while (auto *g = hits()) {
            p.setY(g->at.y() + g->height() + 8);
            if (p.y() + z.height() > s->size().height() - 60) p = {p.x() - 180, 14};
            if (p.x() < 0) { p = {s->size().width() / 2, s->size().height() / 3}; break; }
        }
        KSharedConfig::openConfig(QStringLiteral("heptane-gadgets"))->group(id).writeEntry("At", p);
        show(kind, id);
        save();
    }
    void save() {
        QStringList l;
        for (auto *g : std::as_const(all)) l << g->id;
        auto c = Gadget::list();
        c.writeEntry("List", l), c.sync();
    }
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("heptane-gadgets"));
    app.setDesktopFileName(QStringLiteral("heptane-gadgets"));
    app.setWindowIcon(look::icon(QStringLiteral("heptane-gadgets"), QStringLiteral("preferences-desktop-theme")));
    app.setQuitOnLastWindowClosed(false);
    const QString what = app.arguments().value(1);
    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerService(QStringLiteral("org.heptane.Gadgets"))) {
        bus.call(QDBusMessage::createMethodCall("org.heptane.Gadgets", "/Gadgets", "org.heptane.Gadgets", what == u"gallery" ? "Gallery" : "Front"));
        return 0;
    }
    Host host;
    bus.registerObject(QStringLiteral("/Gadgets"), &host, QDBusConnection::ExportAllSlots);
    host.restore();
    if (what == u"gallery") host.Gallery();
    else if (host.all.isEmpty()) return 0;
    return app.exec();
}

#include "main.moc"
