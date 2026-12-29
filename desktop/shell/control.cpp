#include "explorer.h"
#include "control.h"
#include "../lib/features.h"
#include <KApplicationTrader>
#include <KGlobalAccel>
#include <KScreen/Config>
#include <KScreen/GetConfigOperation>
#include <KScreen/Mode>
#include <KScreen/Output>
#include <KScreen/SetConfigOperation>
#include <QtConcurrent>
#include <crypt.h>
#include <grp.h>
#include <pwd.h>
#include <sys/utsname.h>
#include <unistd.h>

static QString tr(const char *s) { return QCoreApplication::translate("Control", s); }

const QList<ControlPage> &controlPages() {
    static const QList<ControlPage> l{
        {"action", QT_TRANSLATE_NOOP("Control", "Action Center"), "flag", "security", "messages problems security maintenance"},
        {"firewall", QT_TRANSLATE_NOOP("Control", "Firewall"), "security-high", "security", "ports block allow"},
        {"system", QT_TRANSLATE_NOOP("Control", "System"), "computer", "security", "about computer name memory processor version ram"},
        {"update", QT_TRANSLATE_NOOP("Control", "Heptane Update"), "system-software-update", "security", "updates install check patch"},
        {"power", QT_TRANSLATE_NOOP("Control", "Power Options"), "battery", "security", "sleep battery plan saver performance hibernate"},
        {"startup", QT_TRANSLATE_NOOP("Control", "System Configuration"), "preferences-other", "security", "msconfig startup services"},
        {"network", QT_TRANSLATE_NOOP("Control", "Network and Sharing Center"), "network-workgroup", "network", "wifi internet ethernet connection ip"},
        {"adapters", QT_TRANSLATE_NOOP("Control", "Network Connections"), "network-wired", "network", "adapter ip address dns"},
        {"devices", QT_TRANSLATE_NOOP("Control", "Devices and Printers"), "printer", "hardware", "printer usb mouse keyboard bluetooth"},
        {"hardware", QT_TRANSLATE_NOOP("Control", "Device Manager"), "audio-card", "hardware", "drivers pci usb hardware"},
        {"sound", QT_TRANSLATE_NOOP("Control", "Sound"), "audio-volume-high", "hardware", "speakers microphone volume playback recording"},
        {"mobility", QT_TRANSLATE_NOOP("Control", "Mobility Center"), "computer-laptop", "hardware", "laptop brightness battery presentation"},
        {"mouse", QT_TRANSLATE_NOOP("Control", "Mouse"), "input-mouse", "hardware", "pointer cursor wheel touchpad speed double click"},
        {"keyboard", QT_TRANSLATE_NOOP("Control", "Keyboard"), "input-keyboard", "hardware", "repeat delay typing"},
        {"programs", QT_TRANSLATE_NOOP("Control", "Programs and Features"), "applications-other", "programs", "uninstall remove change software install"},
        {"features", QT_TRANSLATE_NOOP("Control", "Heptane Features"), "applications-other", "programs", "turn optional features on off add packages ssh server docker"},
        {"defaults", QT_TRANSLATE_NOOP("Control", "Default Programs"), "preferences-desktop-default-applications", "programs", "browser mail player open with"},
        {"users", QT_TRANSLATE_NOOP("Control", "User Accounts"), "system-users", "users", "password picture account name"},
        {"personalize", QT_TRANSLATE_NOOP("Control", "Personalization"), "preferences-desktop-theme", "appearance", "theme look wallpaper glass aero"},
        {"background", QT_TRANSLATE_NOOP("Control", "Desktop Background"), "preferences-desktop-wallpaper", "appearance", "wallpaper picture"},
        {"color", QT_TRANSLATE_NOOP("Control", "Window Color and Appearance"), "preferences-desktop-color", "appearance", "glass transparency aero colour dark mode night theme"},
        {"display", QT_TRANSLATE_NOOP("Control", "Screen Resolution"), "video-display", "appearance", "monitor display scale scaling orientation refresh dpi zoom size of text and other items larger smaller bigger make mouse pointer size cursor size"},
        {"taskbar", QT_TRANSLATE_NOOP("Control", "Taskbar and Start Menu"), "user-desktop", "appearance", "taskbar start small icons"},
        {"notifications", QT_TRANSLATE_NOOP("Control", "Notification Area Icons"), "preferences-desktop-notification", "appearance", "tray icons hidden"},
        {"folders", QT_TRANSLATE_NOOP("Control", "Folder Options"), "folder", "appearance", "hidden files extensions explorer"},
        {"fonts", QT_TRANSLATE_NOOP("Control", "Fonts"), "preferences-desktop-font", "appearance", "typeface"},
        {"date", QT_TRANSLATE_NOOP("Control", "Date and Time"), "preferences-system-time", "clock", "clock time zone"},
        {"region", QT_TRANSLATE_NOOP("Control", "Region and Language"), "preferences-desktop-locale", "clock", "keyboard layout language format"},
        {"ease", QT_TRANSLATE_NOOP("Control", "Ease of Access Center"), "preferences-desktop-accessibility", "ease", "magnifier narrator accessibility sticky keys mouse pointer size cursor size larger bigger text size"},
        {"welcome", QT_TRANSLATE_NOOP("Control", "Getting Started"), "heptane-welcome", "security", "welcome new learn first"},
        {"troubleshoot", QT_TRANSLATE_NOOP("Control", "Troubleshooting"), "help-browser", "security", "fix problems repair network audio"},
    };
    return l;
}

struct Category { const char *id, *name, *icon; QList<QPair<const char *, const char *>> links; };
static const QList<Category> &categories() {
    static const QList<Category> l{
        {"security", "System and Security", "security-high", {{"Review your computer's status", "action"}, {"Check for updates", "update"}, {"Find and fix problems", "troubleshoot"}}},
        {"network", "Network and Internet", "network-workgroup", {{"View network status and tasks", "network"}, {"View network connections", "adapters"}}},
        {"hardware", "Hardware and Sound", "printer", {{"View devices and printers", "devices"}, {"Adjust system volume", "mixer"}}},
        {"programs", "Programs", "applications-other", {{"Uninstall a program", "programs"}, {"Turn Heptane features on or off", "features"}, {"Set your default programs", "defaults"}}},
        {"users", "User Accounts", "system-users", {{"Add or remove user accounts", "users"}}},
        {"appearance", "Appearance and Personalization", "preferences-desktop-theme", {{"Change the theme", "personalize"}, {"Change desktop background", "background"}, {"Make text and other items larger or smaller", "display"}, {"Adjust screen resolution", "display"}}},
        {"clock", "Clock, Language, and Region", "preferences-system-time", {{"Change keyboards or other input methods", "region"}, {"Set the time and date", "date"}}},
        {"ease", "Ease of Access", "preferences-desktop-accessibility", {{"Let Heptane suggest settings", "ease"}, {"Optimize visual display", "ease-see"}}},
    };
    return l;
}

QString controlTitle(const QString &id) {
    if (id.startsWith(u"category-")) {
        for (const auto &c : categories()) if (id.mid(9) == QLatin1String(c.id)) return tr(c.name);
    } else for (const auto &c : controlPages()) if (id == QLatin1String(c.id)) return tr(c.name);
    static const QHash<QString, const char *> ease{{"ease-nosee", "Use the computer without a display"}, {"ease-see", "Make the computer easier to see"}, {"ease-noinput", "Use the computer without a mouse or keyboard"}, {"ease-mouse", "Make the mouse easier to use"}, {"ease-keyboard", "Make the keyboard easier to use"}, {"ease-focus", "Make it easier to focus on tasks"}};
    if (const auto *n = ease.value(id)) return tr(n);
    return tr("Control Panel");
}

QString controlParent(const QString &id) {
    for (const auto &c : controlPages()) if (id == QLatin1String(c.id)) return QStringLiteral("category-") + QLatin1String(c.group);
    return {};
}

QDBusMessage permitted(QDBusMessage m) {
    m.setInteractiveAuthorizationAllowed(true);
    QDBusPendingCallWatcher c(QDBusConnection::systemBus().asyncCall(m, 120000));
    QEventLoop l;
    QObject::connect(&c, &QDBusPendingCallWatcher::finished, &l, &QEventLoop::quit);
    if (!c.isFinished()) l.exec();
    return c.reply();
}

void admin(const QStringList &args, QWidget *w, std::function<void(int, QString)> then) {
    auto *p = new QProcess(w ? static_cast<QObject *>(w) : qApp);
    QObject::connect(p, &QProcess::finished, p, [=](int code) {
        if (then) then(code, QString::fromUtf8(code ? p->readAllStandardError() : p->readAllStandardOutput()));
        p->deleteLater();
    });
    p->start(QStringLiteral("pkexec"), QStringList{QStringLiteral("/usr/lib/heptane/admin")} + args);
}

QLabel *title(const QString &t) {
    auto *l = new QLabel(t);
    l->setFont(look::font(12));
    look::css(l, QStringLiteral("color:#003399"));
    return l;
}

QLabel *section(const QString &t) {
    class Rule : public QLabel {
    public:
        using QLabel::QLabel;

    protected:
        void paintEvent(QPaintEvent *e) override {
            QLabel::paintEvent(e);
            const int x = fontMetrics().horizontalAdvance(text()) + 8;
            QPainter(this).fillRect(x, height() / 2 + 1, width() - x, 1, look::tone(0xd5dfe5));
        }
    };
    return new Rule(t);
}

QLabel *link(const QString &t, std::function<void()> go, const char *color) {
    class Link : public QLabel {
    public:
        std::function<void()> go;
        using QLabel::QLabel;

    protected:
        void enterEvent(QEnterEvent *) override { line(true); }
        void leaveEvent(QEvent *) override { line(false); }
        void line(bool on) {
            QFont f = font();
            f.setUnderline(on);
            setFont(f);
        }
        void mouseReleaseEvent(QMouseEvent *e) override { if (e->button() == Qt::LeftButton && rect().contains(e->position().toPoint())) QTimer::singleShot(0, qApp, go); }
    };
    auto *l = new Link(t);
    l->go = std::move(go);
    l->setFont(look::font());
    l->setCursor(Qt::PointingHandCursor);
    look::css(l, QStringLiteral("color:%1").arg(QLatin1String(color)));
    l->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    return l;
}

Sheet::Sheet(Explorer *w, const QString &head, const QString &intro, const QList<QPair<QString, QString>> &tasks) {
    auto *h = new QHBoxLayout(this);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(0);
    class Side : public QWidget {
    protected:
        void paintEvent(QPaintEvent *) override {
            QPainter p(this);
            p.fillRect(rect(), look::vertical(rect(), {{0, 0xfff8fafd}, {1, 0xffeef3fa}}));
            p.fillRect(width() - 1, 0, 1, height(), look::tone(0xd9e3f1));
        }
    };
    auto *left = new Side;
    left->setFixedWidth(200);
    auto *l = new QVBoxLayout(left);
    l->setContentsMargins(24, 14, 10, 14);
    l->setSpacing(9);
    l->addWidget(link(tr("Control Panel Home"), [w] { w->go(QUrl(QStringLiteral("control:/"))); }, "#1e395b"));
    l->addSpacing(12);
    for (const auto &[t, page] : tasks) l->addWidget(link(t, [=] { page == u"mixer" ? volumeMixer() : w->go(QUrl(QStringLiteral("control:/") + page)); }));
    l->addStretch();
    h->addWidget(left);
    auto *right = new QWidget;
    right->setAutoFillBackground(true);
    right->setBackgroundRole(QPalette::Base);
    auto *r = new QVBoxLayout(right);
    r->setContentsMargins(0, 0, 0, 0);
    r->setSpacing(0);
    auto *scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    auto *page = new QWidget;
    page->setAutoFillBackground(true);
    page->setBackgroundRole(QPalette::Base);
    body = new QVBoxLayout(page);
    body->setContentsMargins(24, 14, 24, 14);
    body->setSpacing(8);
    if (!head.isEmpty()) body->addWidget(title(head));
    if (!intro.isEmpty()) {
        auto *i = new QLabel(intro);
        i->setWordWrap(true);
        body->addWidget(i);
        body->addSpacing(6);
    }
    scroll->setWidget(page);
    r->addWidget(scroll, 1);
    foot = new QWidget;
    foot->hide();
    foot->setAutoFillBackground(true);
    auto *f = new QHBoxLayout(foot);
    f->setContentsMargins(14, 9, 14, 9);
    f->addStretch();
    r->addWidget(foot);
    h->addWidget(right, 1);
}

QPushButton *Sheet::button(const QString &t, std::function<void()> go) {
    auto *b = new QPushButton(t);
    QObject::connect(b, &QPushButton::clicked, this, [go] { go(); });
    foot->layout()->addWidget(b);
    foot->show();
    return b;
}

static QWidget *home(Explorer *w) {
    auto *q = new QWidget;
    q->setAutoFillBackground(true);
    q->setBackgroundRole(QPalette::Base);
    auto *v = new QVBoxLayout(q);
    v->setContentsMargins(28, 14, 28, 8);
    auto *top = new QHBoxLayout;
    top->addWidget(title(tr("Adjust your computer's settings")));
    top->addStretch();
    top->addWidget(new QLabel(tr("View by:")));
    auto *by = new QComboBox;
    by->addItems({tr("Category"), tr("Large icons"), tr("Small icons")});
    by->setCurrentIndex(settings("Explorer").readEntry("ControlView", 0));
    QObject::connect(by, &QComboBox::activated, w, [w](int i) {
        auto g = settings("Explorer");
        g.writeEntry("ControlView", i);
        g.sync();
        w->reload();
    });
    top->addWidget(by);
    v->addLayout(top);
    v->addSpacing(10);
    if (by->currentIndex()) {
        const bool big = by->currentIndex() == 1;
        auto *t = new Tiles(nullptr, big ? QSize(252, 44) : QSize(230, 26), big ? 32 : 16);
        t->singleClick = true;
        QList<Tiles::Tile> l;
        for (const auto &c : controlPages()) l << Tiles::Tile{.title = tr(c.name), .icon = look::icon(QLatin1String(c.icon)), .open = [=, id = QString::fromLatin1(c.id)] { w->go(QUrl(QStringLiteral("control:/") + id)); }};
        std::ranges::sort(l, [](const auto &a, const auto &b) { return a.title.localeAwareCompare(b.title) < 0; });
        t->set({{QString(), l}});
        v->addWidget(t, 1);
        return q;
    }
    auto *g = new QGridLayout;
    g->setHorizontalSpacing(40);
    g->setVerticalSpacing(20);
    int n = 0;
    for (const auto &c : categories()) {
        auto *row = new QHBoxLayout;
        row->setSpacing(14);
        auto *pic = new QLabel;
        pic->setPixmap(look::pixmap(look::icon(QLatin1String(c.icon)), 48, w));
        pic->setAlignment(Qt::AlignTop);
        auto *t = new QVBoxLayout;
        t->setSpacing(3);
        auto *head = link(tr(c.name), [=, id = QString::fromLatin1(c.id)] { w->go(QUrl(QStringLiteral("control:/category-") + id)); }, "#15770d");
        head->setFont(look::font(11));
        t->addWidget(head);
        for (const auto &[text, page] : c.links) t->addWidget(link(tr(text), [=, p = QString::fromLatin1(page)] { p == u"mixer" ? volumeMixer() : w->go(QUrl(QStringLiteral("control:/") + p)); }));
        t->addStretch();
        row->addWidget(pic), row->addLayout(t), row->addStretch(1);
        g->addLayout(row, n / 2, n % 2);
        ++n;
    }
    g->setColumnStretch(0, 1), g->setColumnStretch(1, 1);
    v->addLayout(g);
    v->addStretch();
    return q;
}

static QWidget *category(const QString &id, Explorer *w) {
    QList<QPair<QString, QString>> side;
    for (const auto &c : categories()) side << qMakePair(tr(c.name), QStringLiteral("category-") + QLatin1String(c.id));
    auto *s = new Sheet(w, {}, {}, side);
    for (const auto &c : controlPages()) {
        if (id != QLatin1String(c.group)) continue;
        auto *row = new QHBoxLayout;
        auto *pic = new QLabel;
        pic->setPixmap(look::pixmap(look::icon(QLatin1String(c.icon)), 32, w));
        auto *head = link(tr(c.name), [=, p = QString::fromLatin1(c.id)] { w->go(QUrl(QStringLiteral("control:/") + p)); }, "#15770d");
        head->setFont(look::font(11));
        row->addWidget(pic), row->addSpacing(8), row->addWidget(head, 1);
        s->body->addLayout(row);
        s->body->addSpacing(8);
    }
    s->body->addStretch();
    return s;
}

static QString firstLine(const QString &file, const QString &key = {}) {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return {};
    for (const auto &l : QString::fromUtf8(f.read(65536)).split(u'\n'))
        if (key.isEmpty() || l.startsWith(key)) return key.isEmpty() ? l.trimmed() : l.mid(key.size()).remove(0, 0).section(QRegularExpression(QStringLiteral("[:=]")), 1).trimmed().remove(u'"');
    return {};
}

static void setHost(Explorer *w) {
    bool ok;
    const QString now = QSysInfo::machineHostName(), n = QInputDialog::getText(w, tr("Computer Name"), tr("Computer name:"), QLineEdit::Normal, now, &ok);
    if (!ok || n.isEmpty() || n == now) return;
    auto m = QDBusMessage::createMethodCall("org.freedesktop.hostname1", "/org/freedesktop/hostname1", "org.freedesktop.hostname1", "SetStaticHostname");
    m << n.toLower().replace(QRegularExpression(QStringLiteral("[^a-z0-9-]")), QStringLiteral("-")) << true;
    m.setInteractiveAuthorizationAllowed(true);
    auto *c = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 120000), w);
    QObject::connect(c, &QDBusPendingCallWatcher::finished, w, [w] { w->reload(); });
}

static QWidget *systemPage(Explorer *w) {
    auto *s = new Sheet(w, tr("View basic information about your computer"), {}, {{tr("Device Manager"), QStringLiteral("hardware")}, {tr("Heptane Update"), QStringLiteral("update")}, {tr("System Configuration"), QStringLiteral("startup")}});
    struct utsname u;
    uname(&u);
    auto grid = [&](const QList<QPair<QString, QString>> &rows) {
        auto *g = new QGridLayout;
        g->setContentsMargins(20, 2, 0, 10);
        g->setVerticalSpacing(5);
        g->setColumnMinimumWidth(0, 190);
        g->setColumnStretch(1, 1);
        for (int i = 0; i < rows.size(); ++i) {
            auto *v = new QLabel(rows[i].second);
            v->setTextInteractionFlags(Qt::TextSelectableByMouse);
            g->addWidget(new QLabel(rows[i].first), i, 0), g->addWidget(v, i, 1);
        }
        s->body->addLayout(g);
        return g;
    };
    s->body->addWidget(section(tr("Heptane edition")));
    auto *row = new QHBoxLayout;
    auto *t = new QLabel(tr("Heptane Professional\n\nBased on %1\nLinux %2").arg(firstLine(QStringLiteral("/etc/heptane-base")), QString::fromLatin1(u.release)));
    auto *logo = new QLabel;
    logo->setPixmap(QPixmap(QStringLiteral("/usr/share/heptane/logo-128.png")));
    t->setContentsMargins(20, 2, 0, 8);
    row->addWidget(t, 1), row->addWidget(logo);
    s->body->addLayout(row);
    s->body->addWidget(section(tr("System")));
    const qint64 kb = firstLine(QStringLiteral("/proc/meminfo"), QStringLiteral("MemTotal")).section(u' ', 0, 0).toLongLong();
    grid({{tr("Processor:"), QStringLiteral("%1   (%2)").arg(firstLine(QStringLiteral("/proc/cpuinfo"), QStringLiteral("model name")), tr("%1 cores").arg(QThread::idealThreadCount()))},
          {tr("Installed memory (RAM):"), files::bytes(kb * 1024)},
          {tr("System type:"), QSysInfo::currentCpuArchitecture().contains(u"64") ? tr("64-bit Operating System") : QSysInfo::currentCpuArchitecture()}});
    s->body->addWidget(section(tr("Computer name, domain, and workgroup settings")));
    auto *g = grid({{tr("Computer name:"), QSysInfo::machineHostName()}, {tr("Workgroup:"), QStringLiteral("WORKGROUP")}});
    g->addWidget(link(tr("Change settings"), [w] { setHost(w); }), 0, 2);
    s->body->addStretch();
    return s;
}

static QWidget *banner(const QColor &edge, const QIcon &icon, const QString &head, const QString &text, QPushButton *action, QWidget *w) {
    auto *b = new QFrame;
    b->setObjectName(QStringLiteral("banner"));
    look::css(b, QStringLiteral("QFrame#banner{border:1px solid #b8c4d0;border-left:16px solid %1;background:white}").arg(edge.name()));
    auto *h = new QHBoxLayout(b);
    h->setContentsMargins(16, 14, 16, 14);
    h->setSpacing(16);
    auto *pic = new QLabel;
    pic->setPixmap(look::pixmap(icon, 48, w));
    pic->setAlignment(Qt::AlignTop);
    auto *v = new QVBoxLayout;
    v->addWidget(title(head));
    if (!text.isEmpty()) {
        auto *t = new QLabel(text);
        t->setWordWrap(true);
        v->addWidget(t);
    }
    if (action) v->addWidget(action, 0, Qt::AlignLeft);
    h->addWidget(pic), h->addLayout(v, 1);
    return b;
}

static QWidget *updatePage(Explorer *w) {
    auto *s = new Sheet(w, tr("Heptane Update"), {}, {{tr("Installed programs"), QStringLiteral("programs")}});
    auto *slot = new QVBoxLayout;
    s->body->addLayout(slot);
    auto *list = new QTreeWidget;
    list->setHeaderLabels({tr("Name"), tr("Version")});
    list->setRootIsDecorated(false);
    list->hide();
    s->body->addWidget(list, 1);
    auto *checked = new QLabel;
    s->body->addWidget(checked);
    s->body->addStretch();
    auto put = [=](QWidget *b) {
        while (auto *i = slot->takeAt(0)) {
            i->widget()->deleteLater();
            delete i;
        }
        slot->addWidget(b);
    };
    auto stamp = [=] {
        const QFileInfo i(QStringLiteral("/var/lib/apt/periodic/update-success-stamp"));
        const QFileInfo j(QStringLiteral("/var/lib/apt/lists"));
        checked->setText(tr("Most recent check for updates:   %1").arg(brief(i.exists() ? i.lastModified() : j.lastModified())));
    };
    auto show = std::make_shared<std::function<void()>>();
    auto working = [=](const QString &t) {
        auto *b = banner(QColor(0x3c9f3c), look::icon(QStringLiteral("system-software-update")), t, {}, nullptr, w);
        auto *bar = new QProgressBar;
        bar->setRange(0, 0);
        b->findChild<QVBoxLayout *>()->addWidget(bar);
        put(b);
    };
    auto check = [=] {
        working(tr("Checking for updates..."));
        auto *p = new QProcess(s);
        QObject::connect(p, &QProcess::finished, s, [=] { (*show)(); });
        p->start(QStringLiteral("pkexec"), {QStringLiteral("/usr/lib/heptane/refresh")});
    };
    auto install = [=] {
        working(tr("Installing updates..."));
        admin({QStringLiteral("upgrade")}, s, [=](int code, const QString &why) {
            (*show)();
            if (code && code != 126 && code != 127) QMessageBox::critical(w, tr("Heptane Update"), why.right(2000));
            if (QFile::exists(QStringLiteral("/run/reboot-required"))) Notes::self()->Notify({}, 0, QStringLiteral("system-software-update"), tr("Restart your computer to finish installing important updates"), {}, {QStringLiteral("restart"), tr("Restart now")}, {}, 0);
        });
    };
    *show = [=] {
        auto *p = new QProcess(s);
        QObject::connect(p, &QProcess::finished, s, [=] {
            list->clear();
            for (const auto &l : QString::fromUtf8(p->readAllStandardOutput()).split(u'\n')) if (l.contains(u'/')) new QTreeWidgetItem(list, {l.startsWith(u"heptane-desktop/") ? QStringLiteral("Heptane") : l.section(u'/', 0, 0), l.section(u' ', 1, 1)});
            list->resizeColumnToContents(0);
            const int n = list->topLevelItemCount();
            list->setVisible(n > 0);
            const bool restart = !n && QFile::exists(QStringLiteral("/run/reboot-required"));
            auto *b = new QPushButton(n ? tr("Install updates") : restart ? tr("Restart now") : tr("Check for updates"));
            QObject::connect(b, &QPushButton::clicked, s, [=] { restart ? endSession(QStringLiteral("Reboot")) : n ? install() : check(); });
            put(banner(n || restart ? QColor(0xe8a33d) : QColor(0x3c9f3c), look::icon(n || restart ? QStringLiteral("security-medium") : QStringLiteral("security-high")), n == 1 ? tr("1 important update is available") : n ? tr("%1 important updates are available").arg(n) : restart ? tr("Restart your computer to finish installing updates") : tr("Heptane is up to date"), n || restart ? QString() : tr("There are no new updates available for your computer."), b, w));
            stamp();
        });
        p->start(QStringLiteral("apt"), {QStringLiteral("list"), QStringLiteral("--upgradable")});
    };
    (*show)();
    return s;
}

static QWidget *powerPage(Explorer *w) {
    auto *s = new Sheet(w, tr("Select a power plan"), tr("Power plans can help you maximize your computer's performance or conserve energy."), {{tr("System"), QStringLiteral("system")}, {tr("Screen Resolution"), QStringLiteral("display")}});
    const QString now = Power::self()->profile();
    s->body->addWidget(section(tr("Preferred plans")));
    for (auto [id, name, text] : {std::tuple{"balanced", "Balanced (recommended)", "Automatically balances performance with energy consumption on capable hardware."}, {"power-saver", "Power saver", "Saves energy by reducing your computer's performance where possible."}, {"performance", "High performance", "Favors performance, but may use more energy."}}) {
        auto *r = new QRadioButton(tr(name));
        r->setFont(look::font(9, QFont::Bold));
        r->setChecked(now == QLatin1String(id));
        QObject::connect(r, &QRadioButton::clicked, s, [id] { Power::self()->setProfile(QString::fromLatin1(id)); });
        auto *t = new QLabel(tr(text));
        t->setContentsMargins(20, 0, 0, 4);
        s->body->addWidget(r), s->body->addWidget(t);
    }
    s->body->addSpacing(10);
    s->body->addWidget(section(tr("Plan settings")));
    auto *f = new QFormLayout;
    f->setContentsMargins(20, 4, 0, 0);
    const QList<int> minutes{1, 2, 3, 5, 10, 15, 20, 25, 30, 45, 60, 120, 180, 300, 0};
    for (auto [key, name, d] : {std::tuple{"DisplayOff", "Turn off the display:", 10}, {"Sleep", "Put the computer to sleep:", 30}}) {
        auto *c = new QComboBox;
        for (int m : minutes) c->addItem(m == 0 ? tr("Never") : m == 1 ? tr("1 minute") : m < 60 ? tr("%1 minutes").arg(m) : m == 60 ? tr("1 hour") : tr("%1 hours").arg(m / 60), m);
        c->setCurrentIndex(c->findData(settings("Power").readEntry(key, d)));
        QObject::connect(c, &QComboBox::activated, s, [=] {
            auto g = settings("Power");
            g.writeEntry(key, c->currentData().toInt());
            g.sync();
            idleRules();
        });
        f->addRow(tr(name), c);
    }
    auto *lock = new QCheckBox(tr("Require a password on wakeup"));
    lock->setChecked(settings("Power").readEntry("Lock", true));
    QObject::connect(lock, &QCheckBox::toggled, s, [](bool on) { auto g = settings("Power"); g.writeEntry("Lock", on); g.sync(); });
    f->addRow(QString(), lock);
    s->body->addLayout(f);
    s->body->addStretch();
    return s;
}

static QWidget *actionPage(Explorer *w) {
    auto *s = new Sheet(w, tr("Review recent messages and resolve problems"), {}, {{tr("Heptane Update"), QStringLiteral("update")}, {tr("Firewall"), QStringLiteral("firewall")}, {tr("Power Options"), QStringLiteral("power")}});
    s->body->addWidget(section(tr("Security")));
    const bool wall = firstLine(QStringLiteral("/etc/ufw/ufw.conf"), QStringLiteral("ENABLED")) == u"yes";
    auto line = [&](const QString &k, bool on) {
        auto *h = new QHBoxLayout;
        h->setContentsMargins(20, 0, 0, 0);
        auto *v = new QLabel(on ? tr("On") : tr("Off"));
        v->setFont(look::font(9, QFont::Bold));
        h->addWidget(new QLabel(k), 1), h->addWidget(v);
        s->body->addLayout(h);
    };
    line(tr("Network firewall"), wall);
    line(tr("Automatic updates"), QFile::exists(QStringLiteral("/etc/apt/apt.conf.d/20auto-upgrades")));
    s->body->addSpacing(8);
    s->body->addWidget(section(tr("Messages")));
    const auto &log = Notes::self()->log;
    if (log.isEmpty()) s->body->addWidget(new QLabel(tr("No issues have been detected.")));
    for (int i = log.size() - 1; i >= 0; --i) {
        const Note n = log[i];
        auto *h = new QHBoxLayout;
        auto *t = new QLabel(QStringLiteral("<b>%1</b><br>%2").arg(n.title.toHtmlEscaped(), n.body.toHtmlEscaped()));
        t->setWordWrap(true);
        auto *x = new QPushButton(tr("Archive"));
        QObject::connect(x, &QPushButton::clicked, w, [=] { Notes::self()->close(n.id, 2); w->reload(); });
        h->addWidget(t, 1), h->addWidget(x, 0, Qt::AlignTop);
        s->body->addLayout(h);
    }
    s->body->addStretch();
    return s;
}

static QWidget *firewallPage(Explorer *w) {
    auto *s = new Sheet(w, tr("Help protect your computer with a firewall"), {}, {{tr("Action Center"), QStringLiteral("action")}, {tr("Network and Sharing Center"), QStringLiteral("network")}});
    const bool on = firstLine(QStringLiteral("/etc/ufw/ufw.conf"), QStringLiteral("ENABLED")) == u"yes";
    auto *b = new QPushButton(on ? tr("Turn off the firewall") : tr("Turn on the firewall"));
    QObject::connect(b, &QPushButton::clicked, s, [=] { admin({QStringLiteral("firewall"), on ? QStringLiteral("disable") : QStringLiteral("enable")}, w, [w](int, const QString &) { w->reload(); }); });
    s->body->addWidget(banner(on ? QColor(0x3c9f3c) : QColor(0xc8281e), look::icon(on ? QStringLiteral("security-high") : QStringLiteral("security-low")), on ? tr("The firewall is on") : tr("The firewall is off"), on ? tr("Incoming connections are blocked. Outgoing connections are allowed.") : QString(), b, w));
    s->body->addStretch();
    return s;
}

static QWidget *networkPage(Explorer *w) {
    auto *s = new Sheet(w, tr("View your basic network information and set up connections"), {}, {{tr("Change adapter settings"), QStringLiteral("adapters")}, {tr("Firewall"), QStringLiteral("firewall")}, {tr("Troubleshoot problems"), QStringLiteral("troubleshoot")}});
    const auto *n = Network::self();
    const bool on = n->kind != Network::Offline, net = on && n->kind != Network::Limited;
    class Map : public QWidget {
    public:
        bool on, net;
        QString name;

    protected:
        void paintEvent(QPaintEvent *) override {
            QPainter p(this);
            p.setRenderHint(QPainter::Antialiasing);
            const int step = std::min(190, (width() - 80) / 2);
            const QString labels[3] = {QSysInfo::machineHostName().toUpper(), on ? name : Control::tr("Unidentified"), Control::tr("Internet")};
            const char *icons[3] = {"computer", "network-workgroup", "applications-internet"};
            for (int i = 0; i < 2; ++i) {
                const bool ok = i ? net : on;
                const int x = 72 + i * step, e = step - 60;
                p.setPen(QPen(look::tone(ok ? 0x58b047 : 0xb8b8b8), 3));
                p.drawLine(x, 26, x + e, 26);
                if (!ok) p.setPen(QPen(look::tone(0xd2352b), 3)), p.drawLine(x + e / 2 - 6, 20, x + e / 2 + 6, 32), p.drawLine(x + e / 2 + 6, 20, x + e / 2 - 6, 32);
            }
            p.setFont(look::font());
            p.setPen(look::tone(0));
            for (int i = 0; i < 3; ++i) {
                p.drawPixmap(16 + i * step, 2, look::pixmap(look::icon(QLatin1String(icons[i])), 48, this));
                p.drawText(QRect(16 + i * step - 50, 54, 148, 32), Qt::AlignHCenter | Qt::TextWordWrap, labels[i] + (i ? QString() : Control::tr("\n(This computer)")));
            }
        }
    };
    auto *m = new Map;
    m->on = on, m->net = net, m->name = n->name;
    m->setFixedHeight(92);
    s->body->addWidget(m);
    s->body->addWidget(section(tr("View your active networks")));
    if (on) {
        auto *g = new QGridLayout;
        g->setContentsMargins(20, 4, 0, 10);
        auto *t = new QLabel(QStringLiteral("<b>%1</b><br>%2").arg(n->name.toHtmlEscaped(), tr("Home network")));
        g->addWidget(t, 0, 0, 2, 1);
        g->addWidget(new QLabel(tr("Access type:")), 0, 1), g->addWidget(new QLabel(net ? tr("Internet") : tr("No Internet access")), 0, 2);
        g->addWidget(new QLabel(tr("Connections:")), 1, 1), g->addWidget(link(n->kind == Network::Wireless ? tr("Wireless Network Connection") : tr("Local Area Connection"), [w] { w->go(QUrl(QStringLiteral("control:/adapters"))); }), 1, 2);
        g->setColumnStretch(0, 1);
        s->body->addLayout(g);
    } else s->body->addWidget(new QLabel(tr("You are currently not connected to any networks.")));
    s->body->addWidget(section(tr("Change your networking settings")));
    auto *c = new look::Link(tr("Connect to a network"), tr("Connect or reconnect to a wireless, wired, or VPN network connection."), look::icon(QStringLiteral("network-wireless")));
    QObject::connect(c, &QPushButton::clicked, s, [] { networkFlyout()->toggle(); });
    auto *v = new look::Link(tr("Set up a new connection"), tr("Set up a VPN, broadband, or fixed-address connection."), look::icon(QStringLiteral("network-wired")));
    QObject::connect(v, &QPushButton::clicked, s, [] { command(QStringLiteral("nm-connection-editor")); });
    s->body->addWidget(c), s->body->addWidget(v);
    s->body->addStretch();
    QObject::connect(Network::self(), &Network::changed, m, [=] {
        const bool now = Network::self()->kind != Network::Offline;
        if (now != m->on || Network::self()->name != m->name) QMetaObject::invokeMethod(w, [w] { if (w->url.path() == u"/network") w->reload(); }, Qt::QueuedConnection);
    });
    return s;
}

static QString nmcli(const QStringList &a, QString *wrong = nullptr) {
    QProcess p;
    p.start(QStringLiteral("nmcli"), a);
    p.waitForFinished(4000);
    if (wrong && p.exitCode()) *wrong = QString::fromUtf8(p.readAllStandardError()).trimmed().remove(QStringLiteral("Error: "));
    return QString::fromUtf8(p.readAllStandardOutput());
}

static void adapterDialog(const QString &dev, const QString &shown, Explorer *w) {
    auto *d = new QDialog(w);
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setWindowTitle(tr("%1 Status").arg(shown));
    d->setFixedWidth(380);
    auto *v = new QVBoxLayout(d);
    QHash<QString, QString> h;
    for (const auto &l : nmcli({"-t", "-f", "GENERAL,IP4", "device", "show", dev}).split(u'\n')) h[l.section(u':', 0, 0)] = l.section(u':', 1);
    auto *f = new QFormLayout;
    const QString address = h["IP4.ADDRESS[1]"], uuid = nmcli({"-g", "GENERAL.CON-UUID", "device", "show", dev}).trimmed();
    for (const auto &[k, x] : QList<QPair<QString, QString>>{{tr("Connection:"), h["GENERAL.CONNECTION"]}, {tr("Physical address:"), h["GENERAL.HWADDR"]}, {tr("IPv4 address:"), address.section(u'/', 0, 0)}, {tr("Default gateway:"), h["IP4.GATEWAY"]}, {tr("DNS server:"), h["IP4.DNS[1]"]}}) {
        auto *l = new QLabel(x);
        l->setTextInteractionFlags(Qt::TextSelectableByMouse);
        f->addRow(k, l);
    }
    v->addLayout(f);
    auto *box = new QGroupBox(tr("Internet Protocol Version 4 (TCP/IPv4)"));
    auto *g = new QGridLayout(box);
    auto *automatic = new QRadioButton(tr("Obtain an IP address automatically")), *manual = new QRadioButton(tr("Use the following IP address:"));
    const bool dhcp = nmcli({"-g", "ipv4.method", "connection", "show", uuid}).trimmed() != u"manual";
    automatic->setChecked(dhcp), manual->setChecked(!dhcp);
    auto *ip = new QLineEdit(address), *gw = new QLineEdit(h["IP4.GATEWAY"]), *dns = new QLineEdit(h["IP4.DNS[1]"]);
    g->addWidget(automatic, 0, 0, 1, 2), g->addWidget(manual, 1, 0, 1, 2);
    int r = 2;
    for (auto [t, e] : {std::pair{tr("IP address:"), ip}, {tr("Default gateway:"), gw}, {tr("DNS server:"), dns}}) {
        g->addWidget(new QLabel(t), r, 0), g->addWidget(e, r++, 1);
        e->setEnabled(!dhcp);
        QObject::connect(manual, &QRadioButton::toggled, e, &QWidget::setEnabled);
    }
    box->setEnabled(!uuid.isEmpty());
    v->addWidget(box);
    auto *b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    QObject::connect(b, &QDialogButtonBox::rejected, d, &QDialog::reject);
    QObject::connect(b, &QDialogButtonBox::accepted, d, [=] {
        QString wrong;
        if (manual->isChecked()) nmcli({"connection", "modify", uuid, "ipv4.method", "manual", "ipv4.addresses", ip->text().contains(u'/') ? ip->text() : ip->text() + "/24", "ipv4.gateway", gw->text(), "ipv4.dns", dns->text()}, &wrong);
        else if (!dhcp) nmcli({"connection", "modify", uuid, "ipv4.method", "auto", "ipv4.addresses", "", "ipv4.gateway", "", "ipv4.dns", ""}, &wrong);
        if (!wrong.isEmpty()) return void(QMessageBox::warning(d, d->windowTitle(), wrong));
        if (manual->isChecked() || !dhcp) nmcli({"--wait", "0", "connection", "up", uuid});
        d->accept();
    });
    v->addWidget(b);
    d->show();
}

static QWidget *adaptersPage(Explorer *w) {
    auto *t = new Tiles(nullptr, {290, 66});
    QList<Tiles::Tile> l;
    int wired = 0, air = 0;
    for (const auto &r : nmcli({"-t", "-f", "DEVICE,TYPE,STATE,CONNECTION", "device"}).split(u'\n')) {
        const auto c = r.split(u':');
        if (c.size() < 4 || (c[1] != u"ethernet" && c[1] != u"wifi")) continue;
        const bool wifi = c[1] == u"wifi";
        const int n = wifi ? ++air : ++wired;
        const QString name = (wifi ? tr("Wireless Network Connection") : tr("Local Area Connection")) + (n > 1 ? QStringLiteral(" %1").arg(n) : QString());
        const bool up = c[2].startsWith(u"connected");
        l << Tiles::Tile{.title = name, .note = up ? c[3] : c[2] == u"unavailable" ? tr("Network cable unplugged") : tr("Not connected"), .extra = c[0], .icon = look::icon(wifi ? QStringLiteral("network-wireless") : QStringLiteral("network-wired")),
                         .open = [=] { adapterDialog(c[0], name, w); }, .menu = [=](QMenu *m) {
                             m->addAction(up ? tr("Disable") : tr("Enable"), w, [=] { nmcli({"--wait", "5", "device", up ? "disconnect" : "connect", c[0]}); w->reload(); });
                             m->setDefaultAction(m->addAction(tr("Status"), w, [=] { adapterDialog(c[0], name, w); }));
                         }};
    }
    t->set({{QString(), l}});
    return t;
}

static QWidget *devicesPage(Explorer *w) {
    auto *q = new QWidget;
    auto *v = new QVBoxLayout(q);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    auto *bar = new CommandBar;
    bar->add(tr("Add a device"), [] { command(QStringLiteral("blueman-manager")); });
    bar->add(tr("Add a printer"), [] { command(QStringLiteral("system-config-printer")); });
    v->addWidget(bar);
    auto *t = new Tiles(nullptr, {112, 112});
    t->captions = true;
    v->addWidget(t);
    QList<Tiles::Tile> dev, print;
    dev << Tiles::Tile{.title = QSysInfo::machineHostName().toUpper(), .icon = look::icon(QStringLiteral("computer")), .open = [w] { w->go(QUrl(QStringLiteral("control:/system"))); }};
    for (auto *s : QGuiApplication::screens()) {
        const QString n = (s->manufacturer() + u' ' + s->model()).trimmed();
        dev << Tiles::Tile{.title = n.isEmpty() ? tr("Generic Monitor") : n, .icon = look::icon(QStringLiteral("video-display")), .open = [w] { w->go(QUrl(QStringLiteral("control:/display"))); }};
    }
    QSet<QString> seen;
    QFile f(QStringLiteral("/proc/bus/input/devices"));
    if (f.open(QIODevice::ReadOnly))
        for (const auto &b : QString::fromUtf8(f.readAll()).split(QStringLiteral("\n\n"))) {
            const QString name = b.section(QStringLiteral("Name=\""), 1).section(u'"', 0, 0), handlers = b.section(QStringLiteral("Handlers="), 1).section(u'\n', 0, 0);
            const bool mouse = handlers.contains(u"mouse"), keys = handlers.contains(u"kbd") && b.contains(u"EV=120013");
            if (name.isEmpty() || seen.contains(name) || (!mouse && !keys)) continue;
            seen << name;
            dev << Tiles::Tile{.title = name, .icon = look::icon(mouse ? QStringLiteral("input-mouse") : QStringLiteral("input-keyboard")), .open = [=] { controlDialog(mouse ? QStringLiteral("mouse") : QStringLiteral("keyboard")); }};
        }
    for (const auto &d : files::drives()) if (d.kind == Drive::Removable) dev << Tiles::Tile{.title = d.title(), .icon = look::icon(d.icon()), .open = [d] { files::openDrive(d, [](const QUrl &u) { explore(u); }); }};
    QProcess p;
    p.start(QStringLiteral("lpstat"), {QStringLiteral("-e")});
    p.waitForFinished(1500);
    for (const auto &n : QString::fromUtf8(p.readAllStandardOutput()).split(u'\n', Qt::SkipEmptyParts))
        print << Tiles::Tile{.title = QString(n).replace(u'_', u' '), .icon = look::icon(QStringLiteral("printer")), .open = [n] { command(QStringLiteral("system-config-printer --show-jobs %1").arg(n)); }, .menu = [=](QMenu *m) {
                                 m->addAction(tr("See what's printing"), [n] { command(QStringLiteral("system-config-printer --show-jobs %1").arg(n)); });
                                 m->addAction(tr("Set as default printer"), [n] { command(QStringLiteral("lpoptions -d %1").arg(n)); });
                             }};
    t->set({{tr("Devices"), dev}, {tr("Printers and Faxes"), print}});
    return q;
}

static QWidget *hardwarePage(Explorer *w) {
    auto *s = new Sheet(w, {}, {}, {{tr("System"), QStringLiteral("system")}, {tr("Devices and Printers"), QStringLiteral("devices")}});
    auto *t = new QTreeWidget;
    t->setHeaderHidden(true);
    t->setFrameShape(QFrame::NoFrame);
    auto *root = new QTreeWidgetItem(t, {QSysInfo::machineHostName().toUpper()});
    root->setIcon(0, look::icon(QStringLiteral("computer")));
    root->setExpanded(true);
    s->body->addWidget(t, 1);
    auto *p = new QProcess(s);
    QObject::connect(p, &QProcess::finished, s, [=] {
        struct Kind { const char *match, *name, *icon; };
        static const Kind kinds[] = {{"VGA", "Display adapters", "video-display"}, {"3D controller", "Display adapters", "video-display"}, {"Display", "Display adapters", "video-display"}, {"Audio", "Sound, video and game controllers", "audio-card"}, {"Multimedia", "Sound, video and game controllers", "audio-card"},
                                      {"Ethernet", "Network adapters", "network-wired"}, {"Network", "Network adapters", "network-wireless"}, {"SATA", "Storage controllers", "drive-harddisk"}, {"IDE", "Storage controllers", "drive-harddisk"}, {"Non-Volatile", "Storage controllers", "drive-harddisk"}, {"SCSI", "Storage controllers", "drive-harddisk"},
                                      {"RAID", "Storage controllers", "drive-harddisk"}, {"USB", "Universal Serial Bus controllers", "drive-removable-media-usb"}, {"", "System devices", "audio-card"}};
        QMap<QString, QTreeWidgetItem *> groups;
        auto group = [&](const QString &n, const QString &icon) {
            auto *&g = groups[n];
            if (!g) g = new QTreeWidgetItem({n}), g->setIcon(0, look::icon(icon));
            return g;
        };
        auto *cpu = group(tr("Processors"), QStringLiteral("cpu"));
        const QString model = firstLine(QStringLiteral("/proc/cpuinfo"), QStringLiteral("model name"));
        for (int i = 0; i < QThread::idealThreadCount(); ++i) new QTreeWidgetItem(cpu, {model});
        for (const auto &d : QDir(QStringLiteral("/sys/block")).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
            if (!d.startsWith(u"loop") && !d.startsWith(u"zram") && !d.startsWith(u"ram")) {
                const QString m = firstLine(QStringLiteral("/sys/block/%1/device/model").arg(d));
                new QTreeWidgetItem(group(tr("Disk drives"), QStringLiteral("drive-harddisk")), {m.isEmpty() ? d : m});
            }
        for (const auto &r : QString::fromUtf8(p->readAllStandardOutput()).split(QStringLiteral("\n\n"), Qt::SkipEmptyParts)) {
            QHash<QString, QString> h;
            for (const auto &l : r.split(u'\n')) h[l.section(u':', 0, 0)] = l.section(u':', 1).trimmed();
            for (const auto &k : kinds)
                if (h["Class"].contains(QLatin1String(k.match))) {
                    auto *i = new QTreeWidgetItem(group(tr(k.name), QLatin1String(k.icon)), {h["Device"].isEmpty() ? h["Class"] : h["Vendor"] + u' ' + h["Device"]});
                    i->setToolTip(0, h["Driver"].isEmpty() ? tr("No driver") : tr("Driver: %1").arg(h["Driver"]));
                    break;
                }
        }
        for (auto *g : std::as_const(groups)) {
            root->addChild(g);
            for (int i = 0; i < g->childCount(); ++i) g->child(i)->setIcon(0, g->icon(0));
        }
    });
    p->start(QStringLiteral("lspci"), {QStringLiteral("-vmmk")});
    return s;
}

static QWidget *programsPage(Explorer *w) {
    auto *q = new QWidget;
    q->setAutoFillBackground(true);
    q->setBackgroundRole(QPalette::Base);
    auto *v = new QVBoxLayout(q);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    auto *head = title(tr("Uninstall or change a program"));
    head->setContentsMargins(20, 12, 20, 2);
    auto *say = new QLabel(tr("To uninstall a program, select it from the list and then click Uninstall."));
    say->setContentsMargins(20, 0, 20, 10);
    auto *bar = new CommandBar;
    auto *t = new QTreeWidget;
    t->setHeaderLabels({tr("Name"), tr("Publisher"), tr("Size"), tr("Version")});
    t->setRootIsDecorated(false);
    t->setSortingEnabled(true);
    t->setFrameShape(QFrame::NoFrame);
    t->setColumnWidth(0, 270), t->setColumnWidth(1, 210), t->setColumnWidth(2, 80);
    v->addWidget(head), v->addWidget(say), v->addWidget(bar), v->addWidget(t, 1);
    bar->add(tr("Turn Heptane features on or off"), [] { control(QStringLiteral("features")); });
    bar->add(tr("Get more programs"), [] { command(QStringLiteral("pkexec synaptic")); });
    QPointer<QToolButton> kill = bar->add(tr("Uninstall"), [=] {
        auto *i = t->currentItem();
        if (!i || !confirm(w, tr("Programs and Features"), tr("Are you sure you want to uninstall %1?").arg(i->text(0)))) return;
        t->setEnabled(false);
        admin({QStringLiteral("remove"), i->data(0, Qt::UserRole).toString()}, q, [=](int code, const QString &why) {
            t->setEnabled(true);
            if (code && code != 126) QMessageBox::critical(w, tr("Programs and Features"), why.right(2000));
            w->reload();
        });
    });
    kill->hide();
    QObject::connect(t, &QTreeWidget::itemSelectionChanged, q, [=] { if (kill) kill->setVisible(t->currentItem()); });
    QObject::connect(t, &QTreeWidget::itemDoubleClicked, q, [=] { if (kill) kill->click(); });
    auto *f = new QFutureWatcher<QList<QStringList>>(q);
    QObject::connect(f, &QFutureWatcherBase::finished, q, [=] {
        class Item : public QTreeWidgetItem {
        public:
            using QTreeWidgetItem::QTreeWidgetItem;
            bool operator<(const QTreeWidgetItem &o) const override {
                const int c = treeWidget()->sortColumn();
                return c == 2 ? data(2, Qt::UserRole).toLongLong() < o.data(2, Qt::UserRole).toLongLong() : text(c).localeAwareCompare(o.text(c)) < 0;
            }
        };
        t->setSortingEnabled(false);
        for (const auto &r : f->result()) {
            auto *i = new Item(QStringList{r[0], r[3].section(u'<', 0, 0).trimmed(), files::bytes(r[1].toLongLong() * 1024), r[2]});
            i->setIcon(0, look::icon(r[5], QStringLiteral("application-x-executable")));
            i->setData(0, Qt::UserRole, r[4]), i->setData(2, Qt::UserRole, r[1].toLongLong());
            t->addTopLevelItem(i);
        }
        t->setSortingEnabled(true);
        t->sortByColumn(0, Qt::AscendingOrder);
    });
    QHash<QString, QPair<QString, QString>> names;
    for (const auto &s : KService::allServices()) if (!s->noDisplay() && s->isApplication()) names[QFileInfo(s->entryPath()).fileName()] = {s->name(), s->icon()};
    f->setFuture(QtConcurrent::run([names] {
        QProcess p;
        p.start(QStringLiteral("dpkg-query"), {QStringLiteral("-S"), QStringLiteral("/usr/share/applications/*.desktop")});
        p.waitForFinished();
        QHash<QString, QPair<QString, QString>> owner;
        for (const auto &l : QString::fromUtf8(p.readAllStandardOutput()).split(u'\n', Qt::SkipEmptyParts)) {
            const QString pkg = l.section(QStringLiteral(": "), 0, 0).section(u',', 0, 0).section(u':', 0, 0), file = QFileInfo(l.section(QStringLiteral(": "), 1)).fileName();
            if (names.contains(file) && !owner.contains(pkg)) owner[pkg] = names[file];
        }
        p.start(QStringLiteral("dpkg-query"), QStringList{QStringLiteral("-W"), QStringLiteral("-f=${Package}\t${Installed-Size}\t${Version}\t${Maintainer}\n")} + QStringList(owner.keys()));
        p.waitForFinished();
        QList<QStringList> out;
        for (const auto &l : QString::fromUtf8(p.readAllStandardOutput()).split(u'\n', Qt::SkipEmptyParts)) {
            const auto c = l.split(u'\t');
            if (c.size() == 4) out << QStringList{owner[c[0]].first, c[1], c[2].section(u':', -1).section(u'-', 0, 0), c[3], c[0], owner[c[0]].second};
        }
        return out;
    }));
    return q;
}

QDialog *optional() {
    QProcess p;
    QStringList all;
    for (const auto &f : features::all()) all << f.packages;
    p.start(QStringLiteral("dpkg-query"), QStringList{QStringLiteral("-W"), QStringLiteral("-f=${db:Status-Status} ${Package}\n")} + all), p.waitForFinished(5000);
    const auto have = QString::fromUtf8(p.readAllStandardOutput()).split(u'\n');
    QFile f(QStringLiteral("/etc/heptane/features"));
    const auto soon = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).split(u'\n') : QStringList();
    QSet<QString> on;
    for (const auto &x : features::all()) if (soon.contains(x.id) || std::ranges::all_of(x.packages, [&](const QString &n) { return have.contains(QStringLiteral("installed ") + n); })) on << x.id;

    auto *d = new look::Dialog(tr("Heptane Features"), 430);
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->head(tr("Turn Heptane features on or off"));
    d->say(tr("To turn a feature on, select its check box. To turn a feature off, clear its check box."))->setWordWrap(true);
    auto *text = new QLabel;
    auto *t = features::tree(on, text);
    t->setFixedHeight(270), text->setFixedHeight(48);
    auto *bar = new QProgressBar;
    bar->setRange(0, 0), bar->setTextVisible(false), bar->hide();
    auto keep = bar->sizePolicy();
    keep.setRetainSizeWhenHidden(true), bar->setSizePolicy(keep);
    d->body->addWidget(t), d->body->addWidget(text), d->body->addWidget(bar);
    d->foot->addStretch(1);
    auto *ok = d->button(tr("OK")), *no = d->button(tr("Cancel"), [d] { d->reject(); });
    ok->setIcon(look::icon(QStringLiteral("security-high"))), ok->setDefault(true);
    QObject::connect(ok, &QPushButton::clicked, d, [=] {
        QStringList args{QStringLiteral("features")};
        const auto now = features::ticked(t);
        for (const auto &x : features::all()) if (now.contains(x.id) != on.contains(x.id)) args << (now.contains(x.id) ? u'+' : u'-') + x.id;
        if (args.size() == 1) return d->accept();
        for (QWidget *w : std::initializer_list<QWidget *>{t, ok, no}) w->setEnabled(false);
        text->setText(tr("Please wait while Heptane makes changes to features. This might take several minutes.")), bar->show();
        QPointer<QDialog> q = d;
        admin(args, nullptr, [=](int code, const QString &why) {
            if (code == 126 && q) {
                for (QWidget *w : std::initializer_list<QWidget *>{t, ok, no}) w->setEnabled(true);
                return bar->hide(), text->clear();
            }
            if (code) QMessageBox::critical(q, tr("Heptane Features"), tr("Some features could not be changed. Check that the computer is online, and then try again.") + QStringLiteral("\n\n") + why.right(600).trimmed());
            else if (!q) Notes::self()->Notify({}, 0, QStringLiteral("applications-other"), tr("Heptane has finished changing features"), {}, {}, {}, 0);
            if (q) q->accept();
        });
    });
    return d;
}

static QWidget *defaultsPage(Explorer *w) {
    auto *s = new Sheet(w, tr("Choose the programs that Heptane uses by default"), {}, {{tr("Programs and Features"), QStringLiteral("programs")}});
    struct Kind { const char *name; QStringList mimes; };
    const QList<Kind> kinds{{"Web browser:", {"x-scheme-handler/http", "x-scheme-handler/https", "text/html"}}, {"E-mail:", {"x-scheme-handler/mailto"}}, {"Documents:", {"application/vnd.openxmlformats-officedocument.wordprocessingml.document", "application/msword", "application/vnd.oasis.opendocument.text", "application/rtf"}},
                            {"Spreadsheets:", {"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet", "application/vnd.ms-excel", "application/vnd.oasis.opendocument.spreadsheet", "text/csv"}}, {"Presentations:", {"application/vnd.openxmlformats-officedocument.presentationml.presentation", "application/vnd.ms-powerpoint", "application/vnd.oasis.opendocument.presentation"}},
                            {"PDF files:", {"application/pdf"}}, {"Pictures:", {"image/png", "image/jpeg", "image/gif", "image/webp", "image/bmp", "image/tiff"}}, {"Music:", {"audio/mpeg", "audio/flac", "audio/ogg", "audio/x-wav", "audio/mp4"}}, {"Videos:", {"video/mp4", "video/x-matroska", "video/webm", "video/quicktime", "video/x-msvideo"}}, {"Text files:", {"text/plain"}}};
    auto *f = new QFormLayout;
    f->setVerticalSpacing(9);
    f->setHorizontalSpacing(24);
    for (const auto &k : kinds) {
        auto *c = new QComboBox;
        c->setMinimumWidth(280);
        const auto now = KApplicationTrader::preferredService(k.mimes.first());
        for (const auto &a : KApplicationTrader::queryByMimeType(k.mimes.first())) {
            c->addItem(look::icon(a->icon()), a->name(), a->storageId());
            if (now && a->storageId() == now->storageId()) c->setCurrentIndex(c->count() - 1);
        }
        QObject::connect(c, &QComboBox::activated, s, [=] {
            const auto a = KService::serviceByStorageId(c->currentData().toString());
            for (const auto &m : k.mimes) KApplicationTrader::setPreferredService(m, a);
        });
        f->addRow(tr(k.name), c);
    }
    s->body->addLayout(f);
    s->body->addStretch();
    return s;
}

static QDBusMessage account(const QString &path, const QString &method, const QVariantList &args) {
    auto m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.Accounts"), path, path.contains(u"User") ? QStringLiteral("org.freedesktop.Accounts.User") : QStringLiteral("org.freedesktop.Accounts"), method);
    m.setArguments(args);
    return method.startsWith(u"Find") ? QDBusConnection::systemBus().call(m) : permitted(m);
}

static void setPassword(const QString &path, Explorer *w) {
    QDialog d(w);
    d.setWindowTitle(tr("Change your password"));
    auto *f = new QFormLayout(&d);
    auto *a = new QLineEdit, *b = new QLineEdit;
    a->setEchoMode(QLineEdit::Password), b->setEchoMode(QLineEdit::Password);
    auto *hint = new QLineEdit;
    f->addRow(tr("New password:"), a), f->addRow(tr("Confirm new password:"), b), f->addRow(tr("Password hint:"), hint);
    auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    f->addRow(box);
    QObject::connect(box, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    QObject::connect(box, &QDialogButtonBox::accepted, &d, [&] {
        if (a->text() != b->text()) return void(QMessageBox::critical(&d, tr("User Accounts"), tr("The passwords you typed do not match. Please retype the new password in both boxes.")));
        d.accept();
    });
    if (d.exec() != QDialog::Accepted) return;
    if (a->text().isEmpty()) {
        const auto r = account(path, QStringLiteral("SetPasswordMode"), {2});
        if (r.type() == QDBusMessage::ErrorMessage) QMessageBox::critical(w, tr("User Accounts"), r.errorMessage());
        return;
    }
    char salt[CRYPT_GENSALT_OUTPUT_SIZE];
    crypt_gensalt_rn("$y$", 0, nullptr, 0, salt, sizeof salt);
    const auto r = account(path, QStringLiteral("SetPassword"), {QString::fromLatin1(crypt(a->text().toUtf8().constData(), salt)), hint->text().trimmed()});
    if (r.type() == QDBusMessage::ErrorMessage) QMessageBox::critical(w, tr("User Accounts"), r.errorMessage());
}

static QWidget *usersPage(Explorer *w) {
    auto *s = new Sheet(w, tr("Make changes to your user account"), {}, {{tr("Personalization"), QStringLiteral("personalize")}});
    const auto *me = getpwuid(getuid());
    const QString path = account(QStringLiteral("/org/freedesktop/Accounts"), QStringLiteral("FindUserById"), {qlonglong(getuid())}).arguments().value(0).value<QDBusObjectPath>().path();
    auto *row = new QHBoxLayout;
    auto *links = new QVBoxLayout;
    links->setSpacing(8);
    auto say = [w](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ErrorMessage) QMessageBox::critical(w, tr("User Accounts"), r.errorMessage());
        w->reload();
    };
    links->addWidget(link(tr("Change your password"), [=] { setPassword(path, w), w->reload(); }));
    links->addWidget(link(tr("Change your picture"), [=] {
        choose(Choice{.title = tr("Choose a new picture for your account"), .filters = {{tr("Pictures"), {"*.png", "*.jpg", "*.jpeg", "*.bmp"}, {}}}, .done = [=, w = QPointer(w)](const QList<QUrl> &l, int) {
        if (l.isEmpty() || !w) return;
        const QString f = l.first().toLocalFile();
        const QString small = QDir::homePath() + QStringLiteral("/.face");
        QImage i(f);
        const int e = std::min(i.width(), i.height());
        i.copy((i.width() - e) / 2, (i.height() - e) / 2, e, e).scaled(256, 256, Qt::KeepAspectRatio, Qt::SmoothTransformation).save(small, "PNG");
        say(account(path, QStringLiteral("SetIconFile"), {small}));
        }}, QStringLiteral("/usr/share/heptane/users"));
    }));
    links->addWidget(link(tr("Change your account name"), [=] {
        bool ok;
        const QString n = QInputDialog::getText(w, tr("Change Your Name"), tr("Type a new account name:"), QLineEdit::Normal, userName(), &ok);
        if (ok && !n.isEmpty()) say(account(path, QStringLiteral("SetRealName"), {n}));
    }));
    links->addSpacing(14);
    links->addWidget(link(tr("Create a new account"), [=] {
        bool ok;
        const QString n = QInputDialog::getText(w, tr("Create New Account"), tr("New account name:"), QLineEdit::Normal, {}, &ok);
        if (!ok || n.isEmpty()) return;
        QString login = n.normalized(QString::NormalizationForm_D).toLower().remove(QRegularExpression(QStringLiteral("[^a-z0-9]")));
        if (login.isEmpty() || login[0].isDigit()) login.prepend(QStringLiteral("user"));
        for (const QString first = login.left(28); getpwnam(login.toLatin1().constData()) || getgrnam(login.toLatin1().constData());) login = first + QString::number(login.mid(first.size()).toInt() + 1);
        const auto r = account(QStringLiteral("/org/freedesktop/Accounts"), QStringLiteral("CreateUser"), {login, n, 0});
        if (r.type() == QDBusMessage::ReplyMessage) {
            const QString made = r.arguments().value(0).value<QDBusObjectPath>().path();
            account(made, QStringLiteral("SetPasswordMode"), {2});
            setPassword(made, w);
        }
        say(r);
    }));
    row->addLayout(links, 1), row->addSpacing(40);
    auto card = [&](const QPixmap &p, const QString &name, const QString &kind) {
        auto *c = new QHBoxLayout;
        auto *pic = new QLabel;
        pic->setPixmap(p);
        look::css(pic, QStringLiteral("border:1px solid #9aa7b5;padding:1px"));
        pic->setFixedSize(p.deviceIndependentSize().toSize() + QSize(4, 4));
        auto *t = new QLabel;
        look::rich(t, QStringLiteral("<b>%1</b><br><span style='color:#6d6d6d'>%2</span>").arg(name.toHtmlEscaped(), kind));
        c->addWidget(pic), c->addSpacing(8), c->addWidget(t, 1);
        return c;
    };
    auto kind = [](const char *name) {
        const auto *g = getgrnam("sudo");
        for (char **m = g ? g->gr_mem : nullptr; m && *m; ++m) if (!strcmp(*m, name)) return tr("Administrator");
        return tr("Standard user");
    };
    const bool open = QDBusInterface("org.freedesktop.Accounts", path.isEmpty() ? QStringLiteral("/") : path, "org.freedesktop.Accounts.User", QDBusConnection::systemBus()).property("PasswordMode").toInt() == 2;
    row->addLayout(card(userPicture(64, w->devicePixelRatioF()), userName(), kind(me->pw_name) + (open ? QString() : tr("<br>Password protected"))), 1);
    s->body->addLayout(row);
    s->body->addSpacing(16);
    s->body->addWidget(section(tr("Other accounts")));
    setpwent();
    while (const auto *u = getpwent()) {
        if (u->pw_uid < 1000 || u->pw_uid > 60000 || u->pw_uid == me->pw_uid) continue;
        const QString full = QString::fromUtf8(u->pw_gecos).section(u',', 0, 0), name = full.isEmpty() ? QString::fromLocal8Bit(u->pw_name) : full;
        QImage i(QStringLiteral("/var/lib/AccountsService/icons/%1").arg(QString::fromLocal8Bit(u->pw_name)));
        if (i.isNull()) i = QImage(QStringLiteral("/usr/share/heptane/users/default.png"));
        auto *c = card(QPixmap::fromImage(i.scaled(48, 48, Qt::KeepAspectRatio, Qt::SmoothTransformation)), name, kind(u->pw_name));
        const qlonglong uid = u->pw_uid;
        c->addWidget(link(tr("Delete the account"), [=] {
            if (!confirm(w, tr("Delete Account"), tr("Do you want to delete %1's account? The account's files are kept.").arg(name))) return;
            say(account(QStringLiteral("/org/freedesktop/Accounts"), QStringLiteral("DeleteUser"), {uid, false}));
        }));
        s->body->addLayout(c);
    }
    endpwent();
    s->body->addStretch();
    return s;
}

struct Theme { QString name, wallpaper; QColor color; qreal intensity; };
static QList<Theme> themes() {
    QList<Theme> l;
    for (const auto &i : QDir(QStringLiteral("/usr/share/heptane/themes")).entryInfoList({QStringLiteral("*.theme")}, QDir::Files, QDir::Name)) {
        const auto g = KSharedConfig::openConfig(i.filePath())->group(QStringLiteral("Theme"));
        l << Theme{g.readEntry("Name"), g.readEntry("Wallpaper"), g.readEntry("Color", QColor()), g.readEntry("Intensity", .42)};
    }
    return l;
}

void applyGlass(const look::Glass &g) {
    g.save();
    auto k = KSharedConfig::openConfig(QStringLiteral("kwinrc"));
    auto e = k->group(QStringLiteral("Effect-glass"));
    e.writeEntry("Dark", look::wantsDark()), e.writeEntry("Color", g.color), e.writeEntry("Intensity", g.intensity);
    k->sync();
    auto bus = QDBusConnection::sessionBus();
    auto m = QDBusMessage::createMethodCall("org.kde.KWin", "/Effects", "org.kde.kwin.Effects", "reconfigureEffect");
    m << QStringLiteral("glass");
    bus.send(m);
    bus.send(QDBusMessage::createMethodCall("org.kde.KWin", "/KWin", "org.kde.KWin", "reconfigure"));
    for (auto *w : QApplication::topLevelWidgets()) if (w->isVisible()) w->update();
}

void setWallpaper(const QString &f, const QString &how) {
    auto g = settings("Desktop");
    g.writeEntry("Wallpaper", f);
    if (!how.isEmpty()) g.writeEntry("Position", how);
    g.sync();
    Desktop::reload();
}

static QPixmap thumb(const QString &day, QSize s) {
    const QString f = look::night(day);
    static QHash<QString, QPixmap> cache;
    auto &p = cache[f + QString::number(s.width())];
    if (p.isNull()) {
        QImageReader r(f);
        r.setScaledSize(r.size().scaled(s, Qt::KeepAspectRatioByExpanding));
        const QImage i = r.read();
        p = QPixmap::fromImage(i.copy((i.width() - s.width()) / 2, (i.height() - s.height()) / 2, s.width(), s.height()));
    }
    return p;
}

class Current : public QAbstractButton {
public:
    Current(const QString &name, const QIcon &i, std::function<QString()> says, std::function<void(QPainter *, QRect)> draws) : says(says), draws(draws) { setText(name), setIcon(i), setFixedSize(150, 84), setCursor(Qt::PointingHandCursor), setFocusPolicy(Qt::StrongFocus); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        if (draws) draws(&p, QRect(width() / 2 - 26, 6, 52, 33));
        else p.drawPixmap(width() / 2 - 16, 6, look::pixmap(icon(), 32, this));
        QFont f = look::font();
        f.setUnderline(underMouse());
        p.setFont(f), p.setPen(look::tone(underMouse() ? 0x3399ff : 0x0066cc));
        p.drawText(QRect(0, 44, width(), 18), Qt::AlignCenter, text());
        p.setFont(look::font()), p.setPen(look::tone(0x6d6d6d));
        p.drawText(QRect(0, 61, width(), 18), Qt::AlignCenter, p.fontMetrics().elidedText(says(), Qt::ElideRight, width() - 6));
        if (hasFocus() && window()->testAttribute(Qt::WA_KeyboardFocusChange)) p.setPen(QPen(look::tone(0), 1, Qt::DotLine)), p.setBrush(Qt::NoBrush), p.drawRect(rect().adjusted(0, 0, -1, -1));
    }
    void enterEvent(QEnterEvent *) override { update(); }
    void leaveEvent(QEvent *) override { update(); }

private:
    std::function<QString()> says;
    std::function<void(QPainter *, QRect)> draws;
};

static QWidget *personalizePage(Explorer *w) {
    auto *s = new Sheet(w, tr("Change the visuals and sounds on your computer"), tr("Click a theme to change the desktop background, window color, and sounds all at once."), {{tr("Change desktop icons"), QStringLiteral("icons")}, {tr("Change mouse pointers"), QStringLiteral("mouse")}, {tr("Change your account picture"), QStringLiteral("users")}, {tr("Display"), QStringLiteral("display")}, {tr("Taskbar and Start Menu"), QStringLiteral("taskbar")}});
    class Gallery : public QWidget {
    public:
        QList<Theme> all = themes();
        int hot = -1, now = -1;
        Gallery() {
            setMouseTracking(true);
            setMinimumHeight(((int(all.size()) + 2) / 3) * 142);
            const QString wall = settings("Desktop").readEntry("Wallpaper", QString());
            for (int i = 0; i < all.size(); ++i) if (all[i].wallpaper == wall) now = i;
            if (now < 0 && wall.isEmpty()) now = 0;
        }

    protected:
        int cols() const { return std::max(1, width() / 172); }
        QRect cell(int i) const { return {i % cols() * 172, i / cols() * 142, 164, 134}; }
        void resizeEvent(QResizeEvent *) override { setMinimumHeight((int(all.size()) + cols() - 1) / cols() * 142); }
        void paintEvent(QPaintEvent *) override {
            QPainter p(this);
            p.setRenderHint(QPainter::Antialiasing);
            p.setFont(look::font());
            for (int i = 0; i < all.size(); ++i) {
                const QRect r = cell(i);
                look::item(&p, r, i == now, i == hot);
                const QRect a(r.left() + 10, r.top() + 10, 144, 92);
                p.drawPixmap(a, thumb(all[i].wallpaper, a.size()));
                p.setPen(QColor(0, 0, 0, 90)), p.setBrush(Qt::NoBrush), p.drawRect(a);
                QColor c = all[i].color;
                c.setAlphaF(.35 + all[i].intensity * .5);
                const QRect win(a.right() - 66, a.bottom() - 40, 60, 34);
                look::panel(&p, win, 3, c, 0xa0101820, 0xa0ffffff);
                p.fillRect(win.adjusted(4, 9, -4, -4), look::tone(0xffffff));
                p.setPen(look::tone(0));
                p.drawText(QRect(r.left(), r.bottom() - 26, r.width(), 20), Qt::AlignCenter, all[i].name);
            }
        }
        int at(QPoint q) const { for (int i = 0; i < all.size(); ++i) if (cell(i).contains(q)) return i; return -1; }
        void mouseMoveEvent(QMouseEvent *e) override { hot = at(e->position().toPoint()), update(); }
        void leaveEvent(QEvent *) override { hot = -1, update(); }
        void mouseReleaseEvent(QMouseEvent *e) override {
            const int i = at(e->position().toPoint());
            if (i < 0) return;
            now = i;
            repaint();
            setWallpaper(all[i].wallpaper);
            auto g = look::Glass::load();
            g.color = all[i].color, g.intensity = all[i].intensity;
            applyGlass(g);
            sound(QStringLiteral("theme-changed"));
            for (auto *b : window()->findChildren<QAbstractButton *>()) b->update();
        }
    };
    auto *g = new Gallery;
    s->body->addWidget(section(tr("Aero Themes (%1)").arg(g->all.size())));
    s->body->addWidget(g);
    s->body->addStretch();
    auto *f = static_cast<QHBoxLayout *>(s->foot->layout());
    const std::function<QString()> says[]{
        [] { const auto d = settings("Desktop"); const QString f = d.readEntry("Wallpaper", QString()); for (const auto &t : themes()) if (t.wallpaper == f || (f.isEmpty() && t.wallpaper.endsWith(u"/default.jpg"))) return t.name; return QFileInfo(f).completeBaseName(); },
        [] { const auto c = look::Glass::load().color.rgb(); for (const auto &k : look::tints) if (QColor::fromRgb(k.argb).rgb() == c) return tr(k.name); return tr("Custom"); },
        [] { const QString n = settings("Sounds").readEntry("Scheme", QStringLiteral("*")); return n == u"*" ? tr("Heptane Default") : n == u"-" ? tr("No Sounds") : n; },
        [] { QString n = settings("Saver").readEntry("Name", QString()); if (n == u"text") return tr("3D Text"); if (!n.isEmpty()) n[0] = n[0].toUpper(); return n.isEmpty() ? tr("None") : n; }};
    const std::function<void(QPainter *, QRect)> draws[]{
        [](QPainter *p, QRect r) { p->drawPixmap(r, thumb(settings("Desktop").readEntry("Wallpaper", QStringLiteral("/usr/share/heptane/wallpaper/default.jpg")), r.size() * p->device()->devicePixelRatio())), p->setPen(0x60000000), p->setBrush(Qt::NoBrush), p->drawRect(QRectF(r).adjusted(.5, .5, -.5, -.5)); },
        [](QPainter *p, QRect r) { const QColor k = QColor::fromRgb(look::Glass::load().color.rgb()); look::panel(p, r, 3, look::vertical(r, {{0, k.lighter(150).rgb()}, {.5, k.rgb()}, {.51, k.darker(112).rgb()}, {1, k.lighter(120).rgb()}}), 0xa0304050, 0xb0ffffff); }, {}, {}};
    int at = 0;
    for (auto [name, page, icon] : {std::tuple{"Desktop Background", "background", ""}, {"Window Color", "color", ""}, {"Sounds", "sound:2", "audio-volume-high"}, {"Screen Saver", "saver", "video-display"}}) {
        auto *b = new Current(tr(name), look::icon(QLatin1String(icon)), says[at], draws[at]);
        ++at;
        QObject::connect(b, &QAbstractButton::clicked, s, [=, p = QString::fromLatin1(page)] { w->go(QUrl(QStringLiteral("control:/") + p)); });
        f->addWidget(b);
    }
    f->addStretch();
    s->foot->show();
    return s;
}

static QWidget *backgroundPage(Explorer *w) {
    auto *s = new Sheet(w, tr("Choose your desktop background"), {}, {{tr("Personalization"), QStringLiteral("personalize")}, {tr("Window Color"), QStringLiteral("color")}});
    auto *where = new QComboBox;
    where->addItem(tr("Heptane Desktop Backgrounds"), QStringLiteral("/usr/share/heptane/wallpaper"));
    where->addItem(tr("Pictures Library"), QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
    auto *browse = new QPushButton(tr("Browse..."));
    auto *row = new QHBoxLayout;
    row->addWidget(new QLabel(tr("Picture location:"))), row->addWidget(where, 1), row->addWidget(browse);
    s->body->addLayout(row);
    auto *list = new QListWidget;
    list->setViewMode(QListView::IconMode);
    list->setIconSize({144, 90});
    list->setResizeMode(QListView::Adjust);
    list->setMovement(QListView::Static);
    list->setSpacing(4);
    s->body->addWidget(list, 1);
    auto fill = [=] {
        list->clear();
        for (const auto &i : QDir(where->currentData().toString()).entryInfoList({QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"), QStringLiteral("*.png"), QStringLiteral("*.webp"), QStringLiteral("*.bmp")}, QDir::Files, QDir::Name).mid(0, 200)) {
            auto *x = new QListWidgetItem(QIcon(thumb(i.filePath(), {144, 90})), {}, list);
            x->setData(Qt::UserRole, i.filePath());
            x->setToolTip(i.completeBaseName());
        }
    };
    QObject::connect(where, &QComboBox::activated, s, fill);
    QObject::connect(browse, &QPushButton::clicked, s, [=] {
        choose(Choice{.kind = Choice::Folder, .title = tr("Browse For Folder"), .done = [=, w = QPointer(where)](const QList<QUrl> &l, int) {
            if (!w || l.isEmpty()) return;
            w->addItem(l.first().fileName(), l.first().toLocalFile());
            w->setCurrentIndex(w->count() - 1);
            fill();
        }}, QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
    });
    fill();
    auto *how = new QComboBox;
    for (auto [n, k] : {std::pair{"Fill", "Fill"}, {"Fit", "Fit"}, {"Stretch", "Stretch"}, {"Tile", "Tile"}, {"Center", "Center"}}) how->addItem(tr(n), QString::fromLatin1(k));
    how->setCurrentIndex(std::max(0, how->findData(settings("Desktop").readEntry("Position", "Fill"))));
    const QString before = settings("Desktop").readEntry("Wallpaper", QStringLiteral("/usr/share/heptane/wallpaper/default.jpg")), beforeHow = how->currentData().toString();
    auto *f = static_cast<QHBoxLayout *>(s->foot->layout());
    f->insertWidget(0, how), f->insertWidget(0, new QLabel(tr("Picture position:")));
    QObject::connect(list, &QListWidget::itemClicked, s, [=](QListWidgetItem *i) { setWallpaper(i->data(Qt::UserRole).toString(), how->currentData().toString()); });
    QObject::connect(how, &QComboBox::activated, s, [=] { setWallpaper(settings("Desktop").readEntry("Wallpaper", before), how->currentData().toString()); });
    s->button(tr("Save changes"), [=] { w->go(QUrl(QStringLiteral("control:/personalize"))); });
    s->button(tr("Cancel"), [=] { setWallpaper(before, beforeHow); w->go(QUrl(QStringLiteral("control:/personalize"))); });
    return s;
}

static QWidget *colorPage(Explorer *w) {
    auto *s = new Sheet(w, tr("Change the color of your window borders, Start menu, and taskbar"), {}, {{tr("Personalization"), QStringLiteral("personalize")}, {tr("Desktop Background"), QStringLiteral("background")}});
    static look::Glass before;
    before = look::Glass::load();
    auto now = std::make_shared<look::Glass>(before);
    class Swatches : public QWidget {
    public:
        std::function<void(int)> pick;
        int now = -1, hot = -1;
        Swatches() { setMouseTracking(true), setFixedSize(8 * 66, 2 * 66); }

    protected:
        QRect cell(int i) const { return {i % 8 * 66, i / 8 * 66, 62, 62}; }
        void paintEvent(QPaintEvent *) override {
            QPainter p(this);
            p.setRenderHint(QPainter::Antialiasing);
            for (int i = 0; i < 16; ++i) {
                const QRect r = cell(i);
                look::item(&p, r, i == now, i == hot);
                const QRect c = r.adjusted(6, 6, -6, -6);
                QColor k = QColor::fromRgb(look::tints[i].argb);
                look::panel(&p, c, 4, look::vertical(c, {{0, k.lighter(150).rgb()}, {.5, k.rgb()}, {.51, k.darker(112).rgb()}, {1, k.lighter(120).rgb()}}), 0xa0304050, 0xb0ffffff);
            }
        }
        void mouseMoveEvent(QMouseEvent *e) override {
            hot = -1;
            for (int i = 0; i < 16; ++i) if (cell(i).contains(e->position().toPoint())) hot = i;
            setToolTip(hot < 0 ? QString() : Control::tr(look::tints[hot].name));
            update();
        }
        void mouseReleaseEvent(QMouseEvent *) override { if (hot >= 0) now = hot, pick(hot), update(); }
        void leaveEvent(QEvent *) override { hot = -1, update(); }
    };
    auto *sw = new Swatches;
    auto *name = new QLabel;
    auto label = [=] {
        sw->now = -1;
        for (int i = 0; i < 16; ++i) if (QColor::fromRgb(look::tints[i].argb).rgb() == now->color.rgb()) sw->now = i;
        name->setText(tr("Current color:  %1").arg(sw->now < 0 ? tr("Custom") : tr(look::tints[sw->now].name)));
        sw->update();
    };
    auto *clear = new QCheckBox(tr("Enable transparency"));
    clear->setChecked(now->transparent);
    auto slider = [](int v, int most) {
        auto *l = new QSlider(Qt::Horizontal);
        l->setRange(0, most), l->setValue(v), l->setFixedWidth(260);
        return l;
    };
    auto *strength = slider(int(now->intensity * 100), 85);
    auto *hue = slider(std::max(0, now->color.hsvHue()), 359), *sat = slider(now->color.hsvSaturation(), 255), *val = slider(now->color.value(), 255);
    auto apply = [=] { applyGlass(*now); };
    static bool loading;
    loading = false;
    sw->pick = [=](int i) {
        const QColor c = QColor::fromRgba(look::tints[i].argb);
        now->color = QColor::fromRgb(c.rgb()), now->intensity = std::clamp(c.alphaF(), .1f, .85f);
        loading = true;
        strength->setValue(int(now->intensity * 100)), hue->setValue(std::max(0, c.hsvHue())), sat->setValue(c.hsvSaturation()), val->setValue(c.value());
        loading = false;
        label(), apply();
    };
    auto *night = new QCheckBox(tr("Dark mode"));
    static bool wasDark;
    wasDark = look::wantsDark();
    night->setChecked(wasDark);
    QObject::connect(night, &QCheckBox::toggled, s, [](bool on) { applyDark(on); });
    s->body->addWidget(sw), s->body->addWidget(name), s->body->addWidget(clear), s->body->addWidget(night);
    auto *f = new QFormLayout;
    f->addRow(tr("Color intensity:"), strength);
    s->body->addLayout(f);
    auto *mix = new QWidget;
    auto *m = new QFormLayout(mix);
    m->setContentsMargins(0, 0, 0, 0);
    m->addRow(tr("Hue:"), hue), m->addRow(tr("Saturation:"), sat), m->addRow(tr("Brightness:"), val);
    mix->hide();
    auto *more = new QToolButton;
    more->setAutoRaise(true), more->setArrowType(Qt::DownArrow), more->setToolButtonStyle(Qt::ToolButtonTextBesideIcon), more->setText(tr("Show color mixer"));
    QObject::connect(more, &QToolButton::clicked, s, [=] {
        const bool on = mix->isHidden();
        mix->setVisible(on);
        more->setArrowType(on ? Qt::UpArrow : Qt::DownArrow), more->setText(on ? tr("Hide color mixer") : tr("Show color mixer"));
    });
    s->body->addWidget(more), s->body->addWidget(mix);
    s->body->addStretch();
    QObject::connect(clear, &QCheckBox::toggled, s, [=](bool on) { now->transparent = on, apply(); });
    QObject::connect(strength, &QSlider::valueChanged, s, [=](int v) { if (!loading) now->intensity = v / 100.0, apply(); });
    for (auto *l : {hue, sat, val}) QObject::connect(l, &QSlider::valueChanged, s, [=] { if (!loading) now->color = QColor::fromHsv(hue->value(), sat->value(), val->value()), label(), apply(); });
    label();
    s->button(tr("Save changes"), [=] { w->go(QUrl(QStringLiteral("control:/personalize"))); });
    s->button(tr("Cancel"), [=] { applyGlass(before); if (look::wantsDark() != wasDark) applyDark(wasDark); w->go(QUrl(QStringLiteral("control:/personalize"))); });
    return s;
}

static QWidget *displayPage(Explorer *w) {
    auto *s = new Sheet(w, tr("Change the appearance of your displays"), {}, {{tr("Personalization"), QStringLiteral("personalize")}, {tr("Power Options"), QStringLiteral("power")}});
    auto *op = new KScreen::GetConfigOperation;
    QObject::connect(op, &KScreen::ConfigOperation::finished, s, [=] {
        if (op->hasError()) return void(s->body->addWidget(new QLabel(op->errorString())));
        const KScreen::ConfigPtr conf = op->config();
        QList<KScreen::OutputPtr> outs;
        for (const auto &o : conf->outputs()) if (o->isConnected()) outs << o;
        if (outs.isEmpty()) return;
        class Plan : public QWidget {
        public:
            QList<KScreen::OutputPtr> outs;
            int now = 0;
            std::function<void(int)> pick;

        protected:
            QList<QRect> rects() const {
                QRect all;
                for (const auto &o : outs) all |= o->geometry();
                const qreal k = std::min((width() - 40.0) / std::max(1, all.width()), 110.0 / std::max(1, all.height()));
                QList<QRect> l;
                for (const auto &o : outs) l << QRect(QPoint(int((o->geometry().x() - all.x()) * k + (width() - all.width() * k) / 2), int((o->geometry().y() - all.y()) * k + 15)), QSize(int(o->geometry().width() * k) - 4, int(o->geometry().height() * k) - 4));
                return l;
            }
            void paintEvent(QPaintEvent *) override {
                QPainter p(this);
                look::panel(&p, rect(), 0, look::tone(0xf4f7fb), 0xffc8d2dc);
                const auto l = rects();
                for (int i = 0; i < l.size(); ++i) {
                    look::panel(&p, l[i], 3, look::vertical(l[i], {{0, 0xff8fb8e0}, {.5, 0xff4d86c0}, {1, 0xff3a6ea5}}), i == now ? 0xffffa040 : 0xff203850, i == now ? 0xffffd8a0 : 0x80ffffff);
                    p.setPen(Qt::white);
                    p.setFont(look::font(24));
                    p.drawText(l[i], Qt::AlignCenter, QString::number(i + 1));
                }
            }
            void mousePressEvent(QMouseEvent *e) override {
                const auto l = rects();
                for (int i = 0; i < l.size(); ++i) if (l[i].contains(e->position().toPoint())) now = i, pick(i), update();
            }
        };
        auto *plan = new Plan;
        plan->outs = outs;
        plan->setFixedHeight(142);
        s->body->addWidget(plan);
        auto *f = new QFormLayout;
        f->setVerticalSpacing(10);
        auto *which = new QComboBox, *res = new QComboBox, *rate = new QComboBox, *turn = new QComboBox, *scale = new QComboBox, *multi = new QComboBox, *arrow = new QComboBox;
        for (int i = 0; i < outs.size(); ++i) which->addItem(QStringLiteral("%1. %2").arg(i + 1).arg(outs[i]->model().isEmpty() ? outs[i]->name() : outs[i]->model()));
        for (auto [n, r] : {std::pair{"Landscape", KScreen::Output::None}, {"Portrait", KScreen::Output::Left}, {"Landscape (flipped)", KScreen::Output::Inverted}, {"Portrait (flipped)", KScreen::Output::Right}}) turn->addItem(tr(n), int(r));
        for (int p : {100, 125, 150, 175, 200, 250, 300}) scale->addItem(p == 100 ? tr("Smaller - 100% (default)") : p == 125 ? tr("Medium - 125%") : p == 150 ? tr("Larger - 150%") : QStringLiteral("%1%").arg(p), p / 100.0);
        multi->addItems({tr("Extend these displays"), tr("Duplicate these displays")});
        f->addRow(tr("Display:"), which), f->addRow(tr("Resolution:"), res), f->addRow(tr("Refresh rate:"), rate), f->addRow(tr("Orientation:"), turn), f->addRow(tr("Size of text and other items:"), scale);
        if (outs.size() > 1) f->addRow(tr("Multiple displays:"), multi);
        else multi->deleteLater();
        for (const auto &[n, size] : pointerSizes()) arrow->addItem(tr(n), size);
        arrow->setCurrentIndex(arrow->findData(pointerSize()));
        f->addRow(tr("Mouse pointer size:"), arrow);
        auto touched = std::make_shared<bool>(false);
        for (auto *c : {res, rate, turn, scale, multi}) QObject::connect(c, &QComboBox::activated, s, [=] { *touched = true; });
        s->body->addLayout(f);
        s->body->addStretch();
        auto rates = [=] {
            const auto o = outs[which->currentIndex()];
            rate->clear();
            for (const auto &m : o->modes()) if (m->size() == res->currentData().toSize()) rate->addItem(tr("%1 Hertz").arg(qRound(m->refreshRate())), m->id()), rate->setCurrentIndex(m->id() == o->currentModeId() ? rate->count() - 1 : rate->currentIndex());
        };
        auto load = [=](int i) {
            const auto o = outs[i];
            QSignalBlocker a(which), b(res);
            which->setCurrentIndex(i);
            res->clear();
            QList<QSize> sizes;
            for (const auto &m : o->modes()) if (!sizes.contains(m->size())) sizes << m->size();
            std::ranges::sort(sizes, [](QSize x, QSize y) { return x.width() * x.height() > y.width() * y.height(); });
            const auto best = o->preferredMode();
            for (const auto &z : sizes) res->addItem(QStringLiteral("%1 × %2%3").arg(z.width()).arg(z.height()).arg(best && best->size() == z ? tr(" (recommended)") : QString()), z);
            if (o->currentMode()) res->setCurrentIndex(res->findData(o->currentMode()->size()));
            rates();
            turn->setCurrentIndex(turn->findData(int(o->rotation())));
            int near = 0;
            for (int k = 0; k < scale->count(); ++k) if (std::abs(scale->itemData(k).toDouble() - o->scale()) < std::abs(scale->itemData(near).toDouble() - o->scale())) near = k;
            scale->setCurrentIndex(near);
        };
        plan->pick = load;
        QObject::connect(which, &QComboBox::activated, s, [=](int i) { plan->now = i, plan->update(), load(i); });
        QObject::connect(res, &QComboBox::currentIndexChanged, s, rates);
        load(0);
        s->button(tr("Apply"), [=] {
            setPointerSize(arrow->currentData().toInt());
            if (!*touched) return;
            const KScreen::ConfigPtr old = conf->clone();
            const auto o = outs[which->currentIndex()];
            if (!rate->currentData().toString().isEmpty()) o->setCurrentModeId(rate->currentData().toString());
            o->setRotation(KScreen::Output::Rotation(turn->currentData().toInt()));
            o->setScale(scale->currentData().toDouble());
            if (outs.size() > 1) {
                int x = 0;
                for (const auto &k : outs) k->setReplicationSource(multi->currentIndex() && k != outs[0] ? outs[0]->id() : 0), k->setPos({multi->currentIndex() ? 0 : x, 0}), x += k->geometry().width();
            }
            auto *set = new KScreen::SetConfigOperation(conf);
            QObject::connect(set, &KScreen::ConfigOperation::finished, w, [=] {
                QMessageBox b(QMessageBox::Question, tr("Display Settings"), tr("Do you want to keep these display settings?"), QMessageBox::NoButton, w);
                b.addButton(tr("Keep changes"), QMessageBox::AcceptRole);
                auto *no = b.addButton(tr("Revert"), QMessageBox::RejectRole);
                int left = 15;
                QTimer tick;
                QObject::connect(&tick, &QTimer::timeout, &b, [&] { b.setInformativeText(tr("Reverting to previous display settings in %1 seconds.").arg(--left)); if (left <= 0) no->click(); });
                b.setInformativeText(tr("Reverting to previous display settings in %1 seconds.").arg(left));
                tick.start(1000);
                b.exec();
                if (b.clickedButton() != no) return w->reload();
                QObject::connect(new KScreen::SetConfigOperation(old), &KScreen::ConfigOperation::finished, w, [w] { w->reload(); });
            });
        });
        s->button(tr("Cancel"), [w] { w->go(QUrl(QStringLiteral("control:/category-appearance"))); });
    });
    return s;
}

static QWidget *notificationsPage(Explorer *w) {
    auto *s = new Sheet(w, tr("Select which icons and notifications appear on the taskbar"), tr("If you choose to hide icons and notifications, you won't be notified about changes or updates. To view hidden icons at any time, click the arrow next to the notification area on the taskbar."), {{tr("Taskbar and Start Menu"), QStringLiteral("taskbar")}});
    auto *t = new QTreeWidget;
    t->setHeaderLabels({tr("Icons"), tr("Behaviors")});
    t->setRootIsDecorated(false);
    t->setColumnWidth(0, 280);
    auto show = settings("Taskbar").readEntry("ShowIcons", QStringList());
    for (const auto &i : Tray::self()->items) {
        auto *r = new QTreeWidgetItem(t, {i.tip.section(u'\n', 0, 0).isEmpty() ? i.id : i.tip.section(u'\n', 0, 0)});
        r->setIcon(0, i.icon);
        auto *c = new QComboBox;
        c->addItems({tr("Show icon and notifications"), tr("Only show notifications")});
        c->setCurrentIndex(!show.contains(i.id));
        QObject::connect(c, &QComboBox::activated, s, [id = i.id](int k) {
            auto g = settings("Taskbar");
            auto l = g.readEntry("ShowIcons", QStringList());
            l.removeAll(id);
            if (!k) l << id;
            g.writeEntry("ShowIcons", l);
            g.sync();
            Q_EMIT Tray::self()->changed();
        });
        t->setItemWidget(r, 1, c);
    }
    s->body->addWidget(t, 1);
    s->button(tr("OK"), [w] { w->close(); });
    return s;
}

static QWidget *fontsPage(Explorer *w) {
    auto *t = new Tiles(nullptr, {112, 126}, 80);
    t->captions = true;
    QList<Tiles::Tile> l;
    for (const auto &f : look::fonts()) {
        QPixmap p(160, 160);
        p.fill(Qt::transparent);
        QPainter q(&p);
        q.setRenderHint(QPainter::Antialiasing);
        look::panel(&q, {12, 6, 136, 148}, 3, look::vertical({0, 0, 1, 160}, {{0, 0xffffffff}, {1, 0xffeef2f6}}), 0xffa0aab4);
        QFont k(f);
        k.setPixelSize(56);
        q.setFont(k);
        q.setPen(look::tone(0x20303c));
        q.drawText(QRect(12, 6, 136, 148), Qt::AlignCenter, QStringLiteral("Abg"));
        q.end();
        l << Tiles::Tile{.title = f, .icon = QIcon(p), .open = [=] {
            auto *d = new QDialog(w);
            d->setAttribute(Qt::WA_DeleteOnClose);
            d->setWindowTitle(f);
            auto *v = new QVBoxLayout(d);
            for (int z : {12, 18, 24, 36, 48, 60}) {
                auto *x = new QLabel(tr("The quick brown fox jumps over the lazy dog. 1234567890"));
                QFont n(f);
                n.setPixelSize(z);
                x->setFont(n);
                v->addWidget(x);
            }
            d->resize(700, 380);
            d->show();
        }};
    }
    t->set({{QString(), l}});
    return t;
}

static QWidget *troubleshootPage(Explorer *w) {
    auto *s = new Sheet(w, tr("Troubleshoot computer problems"), {}, {{tr("Action Center"), QStringLiteral("action")}});
    for (auto [name, icon, what] : {std::tuple{"Internet Connections", "network-workgroup", "network"}, {"Playing Audio", "audio-volume-high", "audio"}, {"Printer", "printer", "printer"}, {"Heptane Update", "system-software-update", "packages"}}) {
        auto *b = new look::Link(tr(name), {}, look::icon(QLatin1String(icon)));
        QObject::connect(b, &QPushButton::clicked, s, [=, k = QString::fromLatin1(what)] {
            b->setEnabled(false);
            b->setNote(tr("Repairing..."));
            auto done = [=](int code, const QString &why) { b->setEnabled(true), b->setNote(code ? why : tr("Repaired")); };
            if (k == u"audio") {
                auto *p = new QProcess(s);
                QObject::connect(p, &QProcess::finished, s, [=](int c) { done(c, QString::fromUtf8(p->readAllStandardError())); });
                p->start(QStringLiteral("systemctl"), {QStringLiteral("--user"), QStringLiteral("restart"), QStringLiteral("pipewire"), QStringLiteral("pipewire-pulse"), QStringLiteral("wireplumber")});
            } else admin({QStringLiteral("repair"), k}, s, done);
        });
        s->body->addWidget(b);
    }
    s->body->addStretch();
    return s;
}

QWidget *controlPage(const QString &id, Explorer *w) {
    if (id.isEmpty()) return home(w);
    if (id.startsWith(u"category-")) return category(id.mid(9), w);
    if (id.startsWith(u"ease")) return easePage(id, w);
    static const QHash<QString, QWidget *(*)(Explorer *)> pages{
        {"system", systemPage}, {"update", updatePage}, {"power", powerPage}, {"action", actionPage}, {"firewall", firewallPage}, {"network", networkPage}, {"adapters", adaptersPage}, {"devices", devicesPage}, {"hardware", hardwarePage}, {"programs", programsPage},
        {"defaults", defaultsPage}, {"users", usersPage}, {"personalize", personalizePage}, {"background", backgroundPage}, {"color", colorPage}, {"display", displayPage}, {"notifications", notificationsPage}, {"fonts", fontsPage}, {"welcome", welcomePage}, {"troubleshoot", troubleshootPage}};
    const auto f = pages.value(id);
    return f ? f(w) : home(w);
}
