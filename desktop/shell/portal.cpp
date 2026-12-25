#include "control.h"
#include <KWindowSystem>
#include <unistd.h>

struct Rule { uint kind; QString pattern; };
struct Filter { QString name; QList<Rule> rules; };
Q_DECLARE_METATYPE(Rule)
Q_DECLARE_METATYPE(Filter)

static QDBusArgument &operator<<(QDBusArgument &a, const Rule &r) { return a.beginStructure(), a << r.kind << r.pattern, a.endStructure(), a; }
static const QDBusArgument &operator>>(const QDBusArgument &a, Rule &r) { return a.beginStructure(), a >> r.kind >> r.pattern, a.endStructure(), a; }
static QDBusArgument &operator<<(QDBusArgument &a, const Filter &f) { return a.beginStructure(), a << f.name << f.rules, a.endStructure(), a; }
static const QDBusArgument &operator>>(const QDBusArgument &a, Filter &f) { return a.beginStructure(), a >> f.name >> f.rules, a.endStructure(), a; }

class Request : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Request")
public:
    QPointer<QWidget> window;
public Q_SLOTS:
    void Close() { if (window) window->close(); }
};

class FileChooser : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.FileChooser")
public:
    explicit FileChooser(QObject *o) : QDBusAbstractAdaptor(o) {}

public Q_SLOTS:
    uint OpenFile(const QDBusObjectPath &handle, const QString &app, const QString &parent, const QString &title, const QVariantMap &options, const QDBusMessage &m, QVariantMap &results) {
        ask(handle, parent, title, options, m, options["directory"].toBool() ? Choice::Folder : Choice::Open);
        return 0;
    }
    uint SaveFile(const QDBusObjectPath &handle, const QString &app, const QString &parent, const QString &title, const QVariantMap &options, const QDBusMessage &m, QVariantMap &results) {
        ask(handle, parent, title, options, m, Choice::Save);
        return 0;
    }

private:
    void ask(const QDBusObjectPath &handle, const QString &parent, const QString &title, const QVariantMap &o, const QDBusMessage &m, Choice::Kind kind) {
        m.setDelayedReply(true);
        Choice c;
        c.kind = kind, c.title = title, c.multiple = o["multiple"].toBool(), c.name = o["current_name"].toString();
        QList<Filter> filters;
        if (o["filters"].canConvert<QDBusArgument>()) o["filters"].value<QDBusArgument>() >> filters;
        for (const auto &f : std::as_const(filters)) {
            Choice::Filter x{f.name, {}, {}};
            for (const auto &r : f.rules) (r.kind ? x.mimes : x.globs) << r.pattern;
            c.filters << x;
        }
        if (o["current_filter"].canConvert<QDBusArgument>()) {
            Filter now;
            o["current_filter"].value<QDBusArgument>() >> now;
            for (int i = 0; i < filters.size(); ++i) if (filters[i].name == now.name) c.filter = i;
        }
        auto path = [&](const char *k) {
            QByteArray b = o[QLatin1String(k)].toByteArray();
            while (b.endsWith('\0')) b.chop(1);
            return QFile::decodeName(b);
        };
        QString folder = path("current_folder");
        if (const QString f = path("current_file"); !f.isEmpty()) folder = QFileInfo(f).path(), c.name = QFileInfo(f).fileName();
        if (folder.isEmpty()) folder = settings("Explorer").readEntry("LastFolder", QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));

        auto *r = new Request;
        auto bus = QDBusConnection::sessionBus();
        bus.registerObject(handle.path(), r, QDBusConnection::ExportAllSlots);
        c.done = [=](const QList<QUrl> &urls, int filter) {
            auto b = bus;
            QVariantMap out;
            if (!urls.isEmpty()) {
                out["uris"] = QUrl::toStringList(urls, QUrl::FullyEncoded);
                if (filter >= 0 && filter < filters.size()) out["current_filter"] = QVariant::fromValue(filters[filter]);
                auto g = settings("Explorer");
                g.writeEntry("LastFolder", QFileInfo(urls.first().toLocalFile()).path());
                g.sync();
            }
            b.send(m.createReply({uint(urls.isEmpty()), out}));
            b.unregisterObject(handle.path());
            r->deleteLater();
        };
        auto *e = new Explorer({});
        e->choose(c);
        e->go(QUrl::fromLocalFile(folder));
        e->winId();
        if (parent.startsWith(QLatin1String("wayland:"))) KWindowSystem::setMainWindow(e->windowHandle(), parent.mid(8));
        r->window = e;
        e->show();
        e->activateWindow();
    }
};

static QMap<QString, QVariantMap> offered() {
    const bool dark = look::wantsDark();
    const QMap<QString, QVariantMap> all{
        {QStringLiteral("org.freedesktop.appearance"), {{QStringLiteral("color-scheme"), dark ? 1u : 2u}}},
        {QStringLiteral("org.gnome.desktop.interface"), {{QStringLiteral("gtk-theme"), dark ? QStringLiteral("Heptane-Dark") : QStringLiteral("Heptane")}, {QStringLiteral("color-scheme"), dark ? QStringLiteral("prefer-dark") : QStringLiteral("default")}, {QStringLiteral("icon-theme"), QStringLiteral("Heptane")},
            {QStringLiteral("cursor-theme"), QStringLiteral("Heptane-Cursors")}, {QStringLiteral("cursor-size"), 24}, {QStringLiteral("text-scaling-factor"), 1.0}, {QStringLiteral("font-name"), QStringLiteral("Segoe UI 9")},
            {QStringLiteral("document-font-name"), QStringLiteral("Segoe UI 9")}, {QStringLiteral("monospace-font-name"), QStringLiteral("Consolas 10")},
            {QStringLiteral("font-antialiasing"), QStringLiteral("grayscale")}, {QStringLiteral("font-hinting"), QStringLiteral("slight")}, {QStringLiteral("font-rgba-order"), QStringLiteral("rgb")}, {QStringLiteral("font-rendering"), QStringLiteral("automatic")},
            {QStringLiteral("enable-animations"), false}, {QStringLiteral("overlay-scrolling"), false}, {QStringLiteral("gtk-enable-primary-paste"), false}}},
        {QStringLiteral("org.gnome.desktop.wm.preferences"), {{QStringLiteral("button-layout"), QStringLiteral("icon:minimize,maximize,close")}}},
        {QStringLiteral("org.gnome.desktop.sound"), {{QStringLiteral("event-sounds"), false}}}};
    return all;
}

class Settings : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Settings")
    Q_PROPERTY(uint version READ version)
public:
    explicit Settings(QObject *o) : QDBusAbstractAdaptor(o) {}
    void tell() {
        const auto now = offered();
        for (const auto &[group, key] : {std::pair{"org.freedesktop.appearance", "color-scheme"}, {"org.gnome.desktop.interface", "gtk-theme"}, {"org.gnome.desktop.interface", "color-scheme"}})
            emit SettingChanged(QLatin1String(group), QLatin1String(key), QDBusVariant(now[QLatin1String(group)][QLatin1String(key)]));
    }
    uint version() const { return 1; }

public Q_SLOTS:
    QMap<QString, QVariantMap> ReadAll(const QStringList &wanted) {
        auto out = offered();
        out.removeIf([&](auto i) {
            return !wanted.isEmpty() && std::none_of(wanted.begin(), wanted.end(), [&](const QString &w) { return w.isEmpty() || (w.endsWith(u'*') ? i.key().startsWith(w.chopped(1)) : i.key() == w); });
        });
        return out;
    }
    QDBusVariant Read(const QString &group, const QString &key, const QDBusMessage &m) {
        if (const auto v = offered().value(group).value(key); v.isValid()) return QDBusVariant(v);
        QDBusConnection::sessionBus().send(m.createErrorReply(QStringLiteral("org.freedesktop.portal.Error.NotFound"), {}));
        m.setDelayedReply(true);
        return {};
    }
Q_SIGNALS:
    void SettingChanged(const QString &group, const QString &key, const QDBusVariant &value);
};

static Settings *offers;

void applyDark(bool on) {
    auto g = settings("Look");
    g.writeEntry("Dark", on);
    g.sync();
    auto k = KSharedConfig::openConfig(QStringLiteral("kdeglobals"));
    const QPalette p = look::palette(on);
    for (const auto &[name, back, other, text] : {std::tuple{"Window", QPalette::Window, QPalette::AlternateBase, QPalette::WindowText}, {"View", QPalette::Base, QPalette::AlternateBase, QPalette::Text}, {"Button", QPalette::Button, QPalette::Midlight, QPalette::ButtonText},
             {"Selection", QPalette::Highlight, QPalette::Highlight, QPalette::HighlightedText}, {"Tooltip", QPalette::ToolTipBase, QPalette::ToolTipBase, QPalette::ToolTipText}}) {
        auto c = k->group(QStringLiteral("Colors:") + QLatin1String(name));
        if (!on) {
            for (const QString &key : c.keyList()) c.revertToDefault(key);
            continue;
        }
        c.writeEntry("BackgroundNormal", p.color(back)), c.writeEntry("BackgroundAlternate", p.color(other)), c.writeEntry("ForegroundNormal", p.color(text));
        c.writeEntry("ForegroundInactive", p.color(QPalette::PlaceholderText)), c.writeEntry("ForegroundActive", p.color(QPalette::Link)), c.writeEntry("ForegroundLink", p.color(QPalette::Link)), c.writeEntry("ForegroundVisited", p.color(QPalette::Link));
    }
    k->sync();
    auto bus = QDBusConnection::sessionBus();
    bus.send(QDBusMessage::createSignal(QStringLiteral("/Look"), QStringLiteral("org.heptane.Look"), QStringLiteral("Changed")));
    if (offers) offers->tell();
    auto m = QDBusMessage::createMethodCall("org.freedesktop.Accounts", "/org/freedesktop/Accounts/User" + QString::number(getuid()), "org.freedesktop.Accounts.User", "SetBackgroundFile");
    QDBusConnection::systemBus().send(m << (on ? QStringLiteral("/usr/share/heptane/logon-night.jpg") : QString()));
    applyGlass(look::Glass::load());
    Desktop::reload();
}

void startPortal() {
    qDBusRegisterMetaType<Rule>();
    qDBusRegisterMetaType<QList<Rule>>();
    qDBusRegisterMetaType<Filter>();
    qDBusRegisterMetaType<QList<Filter>>();
    qDBusRegisterMetaType<QMap<QString, QVariantMap>>();
    auto *root = new QObject(qApp);
    new FileChooser(root);
    offers = new Settings(root);
    auto bus = QDBusConnection::sessionBus();
    bus.registerObject(QStringLiteral("/org/freedesktop/portal/desktop"), root, QDBusConnection::ExportAdaptors);
    bus.registerService(QStringLiteral("org.freedesktop.impl.portal.desktop.heptane"));
}

void installPackage(const QString &path) {
    QProcess p;
    p.start(QStringLiteral("dpkg-deb"), {QStringLiteral("-f"), path, QStringLiteral("Package"), QStringLiteral("Version"), QStringLiteral("Maintainer"), QStringLiteral("Description")});
    p.waitForFinished(5000);
    const QString info = QString::fromUtf8(p.readAllStandardOutput());
    auto field = [&](const char *k) {
        const auto m = QRegularExpression(QStringLiteral("^%1: (.*)$").arg(QLatin1String(k)), QRegularExpression::MultilineOption).match(info);
        return m.captured(1);
    };
    const QString name = field("Package") == u"heptane-desktop" ? QStringLiteral("Heptane") : field("Package");
    if (name.isEmpty()) return void(QMessageBox::critical(nullptr, Control::tr("Install Program"), Control::tr("This installation package could not be opened.")));
    auto *d = new QDialog;
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setWindowTitle(Control::tr("%1 Setup").arg(name));
    d->setFixedSize(497, 340);
    auto *v = new QVBoxLayout(d);
    v->setContentsMargins(0, 0, 0, 10);
    auto *top = new QWidget;
    top->setAutoFillBackground(true);
    top->setBackgroundRole(QPalette::Base);
    auto *h = new QHBoxLayout(top);
    h->setContentsMargins(24, 22, 24, 22);
    h->setSpacing(20);
    auto *pic = new QLabel;
    pic->setPixmap(look::pixmap(look::icon(QStringLiteral("package-x-generic")), 64, d));
    pic->setAlignment(Qt::AlignTop);
    auto *t = new QVBoxLayout;
    auto *head = title(Control::tr("Install %1").arg(name));
    auto *text = new QLabel(QStringLiteral("%1\n\n%2\n%3").arg(field("Description"), Control::tr("Version: %1").arg(field("Version")), Control::tr("Publisher: %1").arg(field("Maintainer").section(u'<', 0, 0).trimmed())));
    text->setWordWrap(true);
    auto *bar = new QProgressBar;
    bar->setRange(0, 0);
    bar->hide();
    t->addWidget(head), t->addSpacing(8), t->addWidget(text), t->addStretch(), t->addWidget(bar);
    h->addWidget(pic), h->addLayout(t, 1);
    v->addWidget(top, 1);
    auto *row = new QHBoxLayout;
    row->setContentsMargins(12, 8, 12, 0);
    auto *go = new QPushButton(look::icon(QStringLiteral("security-high")), Control::tr("Install")), *no = new QPushButton(Control::tr("Cancel"));
    row->addStretch(), row->addWidget(go), row->addWidget(no);
    v->addLayout(row);
    QObject::connect(no, &QPushButton::clicked, d, &QDialog::close);
    QObject::connect(go, &QPushButton::clicked, d, [=] {
        go->setEnabled(false), no->setEnabled(false), bar->show();
        admin({QStringLiteral("install"), path}, d, [=](int code, const QString &why) {
            bar->hide();
            no->setEnabled(true);
            if (code == 126 || code == 127) return go->setEnabled(true);
            no->setText(Control::tr("Finish"));
            go->hide();
            head->setText(code ? Control::tr("Setup did not finish") : Control::tr("%1 was installed").arg(name));
            text->setText(code ? why.right(900) : QFile::exists(QStringLiteral("/run/reboot-required")) ? Control::tr("Restart your computer to finish.") : QString());
        });
    });
    d->show();
}

#include "portal.moc"
