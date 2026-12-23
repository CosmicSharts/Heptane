#include "shell.h"

static constexpr auto ItemInterface = "org.kde.StatusNotifierItem";

struct Pixels { int w = 0, h = 0; QByteArray data; };
Q_DECLARE_METATYPE(Pixels)

static QIcon iconFrom(const QVariant &v) {
    if (!v.canConvert<QDBusArgument>()) return {};
    const auto a = v.value<QDBusArgument>();
    QIcon icon;
    a.beginArray();
    while (!a.atEnd()) {
        Pixels x;
        a.beginStructure();
        a >> x.w >> x.h >> x.data;
        a.endStructure();
        if (x.w <= 0 || x.h <= 0 || x.data.size() < x.w * x.h * 4) continue;
        QImage img(x.w, x.h, QImage::Format_ARGB32);
        for (int y = 0; y < x.h; ++y) {
            auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
            for (int i = 0; i < x.w; ++i) line[i] = qFromBigEndian<quint32>(x.data.constData() + (y * x.w + i) * 4);
        }
        icon.addPixmap(QPixmap::fromImage(img));
    }
    a.endArray();
    return icon;
}

Tray *Tray::self() {
    static auto *t = new Tray;
    return t;
}

Tray::Tray() {
    auto bus = QDBusConnection::sessionBus();
    bus.registerObject("/StatusNotifierWatcher", this, QDBusConnection::ExportAllContents);
    bus.registerService("org.kde.StatusNotifierWatcher");
    bus.registerService(QStringLiteral("org.kde.StatusNotifierHost-%1").arg(QCoreApplication::applicationPid()));
    connect(bus.interface(), &QDBusConnectionInterface::serviceOwnerChanged, this, [this](const QString &name, const QString &, const QString &now) { if (now.isEmpty()) drop(name); });
    for (const char *s : {"NewIcon", "NewAttentionIcon", "NewStatus", "NewToolTip", "NewTitle", "NewOverlayIcon"})
        bus.connect({}, {}, ItemInterface, s, this, SLOT(refresh(QDBusMessage)));
    Q_EMIT StatusNotifierHostRegistered();
}

QStringList Tray::registered() const {
    QStringList l;
    for (const auto &i : items) l << i.service + i.path;
    return l;
}

void Tray::RegisterStatusNotifierItem(const QString &s) {
    const bool path = s.startsWith(u'/');
    const QString service = path || !s.startsWith(u':') ? (path ? message().service() : s) : s;
    load(service, path ? s : QStringLiteral("/StatusNotifierItem"));
}

void Tray::drop(const QString &service) {
    if (items.removeIf([&](const TrayItem &i) { return i.service == service; })) {
        Q_EMIT StatusNotifierItemUnregistered(service);
        Q_EMIT changed();
    }
}

void Tray::refresh(const QDBusMessage &m) {
    for (const auto &i : std::as_const(items))
        if (i.path == m.path() && (i.service == m.service() || QDBusConnection::sessionBus().interface()->serviceOwner(i.service).value() == m.service())) return load(i.service, i.path);
}

void Tray::load(const QString &service, const QString &path) {
    auto m = QDBusMessage::createMethodCall(service, path, "org.freedesktop.DBus.Properties", "GetAll");
    m << QString::fromLatin1(ItemInterface);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [=, this] {
        w->deleteLater();
        const QDBusPendingReply<QVariantMap> r = *w;
        if (r.isError()) return;
        const auto v = r.value();
        TrayItem t{.service = service, .path = path, .id = v["Id"].toString(), .tip = v["Title"].toString(), .category = v["Category"].toString()};
        t.menu = v["Menu"].value<QDBusObjectPath>().path();
        t.attention = v["Status"].toString() == QLatin1String("NeedsAttention");
        t.passive = v["Status"].toString() == QLatin1String("Passive");
        if (v["ToolTip"].canConvert<QDBusArgument>()) {
            const auto a = v["ToolTip"].value<QDBusArgument>();
            QString icon, title, body;
            a.beginStructure();
            a >> icon;
            a.beginArray();
            while (!a.atEnd()) {
                Pixels x;
                a.beginStructure();
                a >> x.w >> x.h >> x.data;
                a.endStructure();
            }
            a.endArray();
            a >> title >> body;
            a.endStructure();
            if (!title.isEmpty()) t.tip = title;
            if (!body.isEmpty()) t.tip += QLatin1Char('\n') + QTextDocumentFragment::fromHtml(body).toPlainText();
        }
        const QString name = v[t.attention ? "AttentionIconName" : "IconName"].toString(), dir = v["IconThemePath"].toString();
        if (!name.isEmpty()) {
            if (!dir.isEmpty())
                for (QDirIterator it(dir, {name + ".png", name + ".svg"}, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) t.icon.addFile(it.next());
            if (t.icon.isNull()) t.icon = look::icon(name);
        }
        if (t.icon.isNull()) t.icon = iconFrom(v[t.attention ? "AttentionIconPixmap" : "IconPixmap"]);
        if (t.icon.isNull()) t.icon = look::icon(QStringLiteral("application-x-executable"));
        auto it = std::ranges::find_if(items, [&](const TrayItem &i) { return i.service == service && i.path == path; });
        if (it != items.end()) *it = t;
        else items << t, Q_EMIT StatusNotifierItemRegistered(service + path);
        Q_EMIT changed();
    });
}

void Tray::activate(int i, QPoint at) {
    if (i < 0 || i >= items.size()) return;
    auto m = QDBusMessage::createMethodCall(items[i].service, items[i].path, ItemInterface, "Activate");
    m << at.x() << at.y();
    QDBusConnection::sessionBus().send(m);
}

void Tray::scroll(int i, int delta) {
    auto m = QDBusMessage::createMethodCall(items[i].service, items[i].path, ItemInterface, "Scroll");
    m << delta << QStringLiteral("vertical");
    QDBusConnection::sessionBus().send(m);
}

void Tray::context(int i, QWidget *owner, QPoint local) {
    if (i < 0 || i >= items.size()) return;
    const auto &t = items[i];
    if (t.menu.size() > 1)
        if (auto *m = remoteMenu(t.service, t.menu, owner)) return showMenu(m, owner, local);
    auto m = QDBusMessage::createMethodCall(t.service, t.path, ItemInterface, "ContextMenu");
    const QPoint g = owner->mapToGlobal(local);
    m << g.x() << g.y();
    QDBusConnection::sessionBus().send(m);
}

static constexpr auto MenuInterface = "com.canonical.dbusmenu";

static void fillMenu(QMenu *menu, const QDBusArgument &children, const QString &service, const QString &path) {
    children.beginArray();
    while (!children.atEnd()) {
        QDBusVariant v;
        children >> v;
        const auto a = v.variant().value<QDBusArgument>();
        int id;
        QVariantMap p;
        a.beginStructure();
        a >> id >> p;
        if (p.value("visible", true).toBool()) {
            const QString label = p["label"].toString().replace(QLatin1String("&"), QLatin1String("&&")).replace(QRegularExpression("_(?!_)"), "&");
            QAction *act = nullptr;
            if (p["type"].toString() == QLatin1String("separator")) act = menu->addSeparator();
            else if (p["children-display"].toString() == QLatin1String("submenu")) {
                auto *sub = menu->addMenu(label);
                act = sub->menuAction();
                fillMenu(sub, a, service, path);
            } else {
                act = menu->addAction(label, [=] {
                    auto m = QDBusMessage::createMethodCall(service, path, MenuInterface, "Event");
                    m << id << QStringLiteral("clicked") << QVariant::fromValue(QDBusVariant(QString())) << uint(QDateTime::currentSecsSinceEpoch());
                    QDBusConnection::sessionBus().send(m);
                });
            }
            act->setEnabled(p.value("enabled", true).toBool());
            const QString toggle = p["toggle-type"].toString();
            if (!toggle.isEmpty()) {
                act->setCheckable(true);
                act->setChecked(p["toggle-state"].toInt() == 1);
                if (toggle == QLatin1String("radio")) (new QActionGroup(act))->addAction(act);
            }
            if (const QString icon = p["icon-name"].toString(); !icon.isEmpty()) act->setIcon(look::icon(icon));
            else if (const auto data = p["icon-data"].toByteArray(); !data.isEmpty()) {
                QPixmap x;
                x.loadFromData(data);
                act->setIcon(x);
            }
            if (p["children-display"].toString() != QLatin1String("submenu")) {
                a.beginArray();
                a.endArray();
            }
        }
        a.endStructure();
    }
    children.endArray();
}

QMenu *remoteMenu(const QString &service, const QString &path, QWidget *parent) {
    auto bus = QDBusConnection::sessionBus();
    auto about = QDBusMessage::createMethodCall(service, path, MenuInterface, "AboutToShow");
    about << 0;
    bus.call(about, QDBus::Block, 250);
    auto get = QDBusMessage::createMethodCall(service, path, MenuInterface, "GetLayout");
    get << 0 << -1 << QStringList();
    const auto r = bus.call(get, QDBus::Block, 700);
    if (r.type() != QDBusMessage::ReplyMessage || r.arguments().size() < 2) return nullptr;
    const auto a = r.arguments().at(1).value<QDBusArgument>();
    int id;
    QVariantMap p;
    auto *menu = new QMenu(parent);
    a.beginStructure();
    a >> id >> p;
    fillMenu(menu, a, service, path);
    a.endStructure();
    return menu;
}
