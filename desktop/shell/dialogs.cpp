#include "explorer.h"
#include "files.h"
#include <sys/utsname.h>

static QString tr(const char *s) { return QCoreApplication::translate("Dialogs", s); }

bool runLine(const QString &s) {
    static const QHash<QString, QString> pages{{"control", ""}, {"appwiz.cpl", "programs"}, {"desk.cpl", "display"}, {"firewall.cpl", "firewall"}, {"main.cpl", "mouse"}, {"mmsys.cpl", "sound"}, {"ncpa.cpl", "adapters"},
                                               {"powercfg.cpl", "power"}, {"sysdm.cpl", "system"}, {"timedate.cpl", "date"}, {"intl.cpl", "region"}, {"devmgmt.msc", "hardware"}, {"wscui.cpl", "action"}, {"netplwiz", "users"}, {"msconfig", "startup"}, {"services.msc", "startup"}, {"mblctr", "mobility"}, {"lusrmgr.msc", "users"}, {"compmgmt.msc", "hardware"}, {"hdwwiz.cpl", "hardware"}, {"inetcpl.cpl", "network"}, {"access.cpl", "ease"}, {"utilman", "ease"}, {"fonts", "fonts"}, {"printers", "devices"}, {"scrnsave.cpl", "saver"}, {"wuapp", "update"}, {"gettingstarted", "welcome"}, {"cleanmgr", "cleanup"}, {"dfrg.msc", "defrag"}, {"dfrgui", "defrag"}, {"optionalfeatures", "features"}};
    static const QHash<QString, QString> apps{{"notepad", "heptane-notepad"}, {"calc", "heptane-calc"}, {"sol", "heptane-solitaire"}, {"solitaire", "heptane-solitaire"}, {"freecell", "heptane-freecell"}, {"spider", "heptane-spider"}, {"spidersolitaire", "heptane-spider"}, {"taskmgr", "heptane-taskmgr"}, {"snippingtool", "heptane-snip"}, {"stikynot", "heptane-notes"}, {"wmplayer", "heptane-player"}, {"mspaint", "heptane-paint"},
                                              {"cmd", "heptane-cmd"}, {"command", "heptane-cmd"}, {"powershell", "heptane-terminal"}, {"terminal", "heptane-terminal"}, {"winword", "ai.storyteller.wordcraft"}, {"excel", "ai.storyteller.gridcraft"}, {"powerpnt", "ai.storyteller.deckcraft"}, {"iexplore", "firefox"}, {"osk", "heptane-osk"}, {"narrator", "heptane-narrator"}, {"soundrecorder", "heptane-recorder"}, {"write", "heptane-wordpad"}, {"wordpad", "heptane-wordpad"}, {"resmon", "heptane-taskmgr"}, {"perfmon", "heptane-taskmgr"}, {"charmap", "heptane-charmap"}, {"magnify", "heptane-magnifier"}, {"diskmgmt.msc", "org.gnome.DiskUtility"}, {"sidebar", "heptane-gadgets"}, {"mstsc", "org.remmina.Remmina"}, {"msimn", "thunderbird"}, {"winmine", "heptane-minesweeper"}, {"rattlecraft", "dev.rattlecraft.studio"}};
    QString first = s.section(u' ', 0, 0).toLower();
    if (first.endsWith(QLatin1String(".exe"))) first.chop(4);
    if (first == u"control" && s.contains(u' ')) {
        static const QHash<QString, QString> parts{{"folders", "folders"}, {"printers", "devices"}, {"fonts", "fonts"}, {"mouse", "mouse"}, {"keyboard", "keyboard"}, {"desktop", "personalize"}, {"color", "color"}, {"userpasswords", "users"}, {"userpasswords2", "users"}, {"netconnections", "adapters"}, {"date/time", "date"}, {"international", "region"}, {"system", "system"}, {"update", "update"}};
        QString what = s.section(u' ', 1).trimmed().toLower();
        if (what.contains(QLatin1String("pagewallpaper"))) return control(QStringLiteral("background")), true;
        if (what.contains(QLatin1String("pagecolorization"))) return control(QStringLiteral("color")), true;
        if (what.startsWith(QLatin1String("/name microsoft."))) {
            what = what.mid(16).section(u' ', 0, 0).remove(QStringLiteral("windows"));
            for (const auto &c : controlPages()) if (QString::fromLatin1(c.name).remove(u' ').toLower().remove(QStringLiteral("heptane")) == what) return control(QLatin1String(c.id)), true;
        }
        return control(parts.value(what, pages.value(what.section(u',', 0, 0)))), true;
    }
    if (first == u"winver") return aboutDialog(), true;
    if (first == u"explorer") return explore(s.contains(u' ') ? files::parse(s.section(u' ', 1)) : QUrl()), true;
    if (first == u"logoff") return endSession({}), true;
    if (first == u"displayswitch") return projector(), true;
    if (first == u"cmd" && s.contains(u' ')) return command(QStringLiteral("heptane-cmd ") + s.section(u' ', 1)), true;
    if (pages.contains(first)) return control(pages[first]), true;
    if (apps.contains(first))
        if (const auto a = KService::serviceByDesktopName(apps[first])) return launch(a, s.contains(u' ') ? QList<QUrl>{files::parse(s.section(u' ', 1))} : QList<QUrl>{}), true;
    if (const auto a = KService::serviceByDesktopName(first)) return launch(a), true;
    const QUrl u = files::parse(s);
    if (u.isLocalFile() ? QFile::exists(u.toLocalFile()) : u.isValid() && (files::zipped(u) || s.contains(QLatin1String("://")) || s.startsWith(QLatin1String("www.")) || s.startsWith(u'\\'))) return open(u), true;
    if (!QStandardPaths::findExecutable(s.section(u' ', 0, 0)).isEmpty()) return command(s), true;
    return false;
}

void runDialog() {
    static QPointer<QDialog> d;
    if (d) return d->activateWindow();
    d = new QDialog;
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setWindowTitle(tr("Run"));
    d->setWindowIcon(look::icon(QStringLiteral("system-run")));
    d->setFixedSize(397, 178);
    auto *v = new QVBoxLayout(d);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    auto *top = new QWidget;
    top->setAutoFillBackground(true);
    top->setBackgroundRole(QPalette::Base);
    auto *g = new QGridLayout(top);
    g->setContentsMargins(12, 18, 12, 14);
    g->setHorizontalSpacing(12);
    auto *pic = new QLabel;
    pic->setPixmap(look::pixmap(look::icon(QStringLiteral("system-run")), 32, d));
    auto *say = new QLabel(tr("Type the name of a program, folder, document, or Internet\nresource, and Heptane will open it for you."));
    auto *box = new QComboBox;
    box->setEditable(true);
    auto conf = settings("Run");
    box->addItems(conf.readEntry("History", QStringList()));
    box->lineEdit()->selectAll();
    auto *list = new QStringListModel(d);
    auto *c = new QCompleter(list, d);
    c->setCaseSensitivity(Qt::CaseInsensitive), c->setMaxVisibleItems(3);
    box->setCompleter(c);
    QObject::connect(box->lineEdit(), &QLineEdit::textEdited, d, [=](const QString &t) {
        const auto cut = t.lastIndexOf(u'\\');
        QStringList l = conf.readEntry("History", QStringList());
        if (const QUrl u = cut > 0 ? files::parse(t.left(cut + 1)) : QUrl(); u.isLocalFile()) for (const auto &n : QDir(u.toLocalFile()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::DirsFirst | QDir::IgnoreCase)) l << t.left(cut + 1) + n;
        l.removeDuplicates();
        list->setStringList(l);
    });
    g->addWidget(pic, 0, 0), g->addWidget(say, 0, 1);
    g->addWidget(new QLabel(tr("Open:")), 1, 0), g->addWidget(box, 1, 1);
    g->setColumnStretch(1, 1);
    v->addWidget(top, 1);
    auto *row = new QHBoxLayout;
    row->setContentsMargins(12, 10, 12, 10);
    row->setSpacing(7);
    auto *ok = new QPushButton(tr("OK")), *cancel = new QPushButton(tr("Cancel")), *browse = new QPushButton(tr("Browse..."));
    ok->setDefault(true);
    row->addStretch(), row->addWidget(ok), row->addWidget(cancel), row->addWidget(browse);
    v->addLayout(row);
    auto check = [=] { ok->setEnabled(!box->currentText().trimmed().isEmpty()); };
    QObject::connect(box, &QComboBox::editTextChanged, d, check);
    check();
    QObject::connect(box->lineEdit(), &QLineEdit::returnPressed, ok, &QPushButton::click);
    QObject::connect(cancel, &QPushButton::clicked, d, &QDialog::close);
    QObject::connect(browse, &QPushButton::clicked, d, [=] {
        choose(Choice{.title = tr("Browse"), .done = [box = QPointer(box)](const QList<QUrl> &l, int) { if (box && !l.isEmpty()) box->setEditText(files::shown(l.first())); }}, QDir::homePath());
    });
    QObject::connect(ok, &QPushButton::clicked, d, [=]() mutable {
        const QString s = box->currentText().trimmed();
        if (!d->isVisible()) return;
        d->hide();
        auto l = conf.readEntry("History", QStringList());
        l.removeAll(s), l.prepend(s);
        conf.writeEntry("History", l.mid(0, 26));
        conf.sync();
        d->close();
        if (runLine(s)) return;
        QMessageBox::critical(nullptr, s, tr("Heptane cannot find '%1'. Make sure you typed the name correctly, and then try again.").arg(s));
        runDialog();
    });
    present(d, "heptane-run");
}

void aboutDialog() {
    auto *d = new QDialog;
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setWindowTitle(tr("About Heptane"));
    d->setFixedSize(456, 330);
    auto *v = new QVBoxLayout(d);
    v->setContentsMargins(0, 0, 0, 12);
    auto *banner = new QLabel;
    banner->setPixmap(QPixmap(look::night(QStringLiteral("/usr/share/heptane/banner.png"))));
    banner->setFixedHeight(80);
    banner->setAlignment(Qt::AlignCenter);
    look::css(banner, QStringLiteral("background:white;border-bottom:1px solid #a0a0a0"));
    v->addWidget(banner);
    struct utsname u;
    uname(&u);
    auto *t = new QLabel(tr("Heptane Professional\nVersion %4 (Ubuntu %1, Linux %2)\n\n\nThis product is licensed under the GNU General Public License to:\n\n        %3").arg(QSysInfo::productVersion(), QString::fromLatin1(u.release), userName(), QStringLiteral(HEPTANE_VERSION)));
    t->setContentsMargins(50, 16, 20, 0);
    v->addWidget(t, 1, Qt::AlignTop);
    auto *ok = new QPushButton(tr("OK"));
    QObject::connect(ok, &QPushButton::clicked, d, &QDialog::accept);
    auto *row = new QHBoxLayout;
    row->setContentsMargins(50, 0, 14, 0);
    auto *thank = new QLabel(QStringLiteral("<a href='https://buy.stripe.com/7sY9AU05e2sGfv57ge6g801'>%1</a>").arg(tr("Say thank you")));
    QObject::connect(thank, &QLabel::linkActivated, d, [](const QString &u) { open(QUrl(u)); });
    row->addWidget(thank), row->addStretch(), row->addWidget(ok);
    v->addLayout(row);
    d->show(), ok->setFocus();
}

void shutdownDialog() {
    auto *d = new QDialog;
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setWindowTitle(tr("Shut Down Heptane"));
    d->setFixedSize(413, 262);
    auto *v = new QVBoxLayout(d);
    v->setContentsMargins(0, 0, 0, 12);
    auto *banner = new QLabel;
    banner->setPixmap(QPixmap(look::night(QStringLiteral("/usr/share/heptane/banner.png"))));
    banner->setFixedHeight(76);
    banner->setAlignment(Qt::AlignCenter);
    look::css(banner, QStringLiteral("background:white;border-bottom:1px solid #a0a0a0"));
    v->addWidget(banner);
    auto *g = new QGridLayout;
    g->setContentsMargins(18, 12, 18, 6);
    auto *pic = new QLabel;
    pic->setPixmap(look::pixmap(look::icon(QStringLiteral("system-shutdown")), 32, d));
    auto *box = new QComboBox;
    const QList<std::tuple<QString, QString, QString>> what{{tr("Shut down"), QStringLiteral("PowerOff"), tr("Closes all open programs, shuts down Heptane, and then\nturns off your computer.")}, {tr("Restart"), QStringLiteral("Reboot"), tr("Closes all open programs, shuts down Heptane, and then\nstarts Heptane again.")},
                                                            {tr("Log off"), QString(), tr("Closes all open programs and logs you off.")}, {tr("Sleep"), QStringLiteral("Suspend"), tr("Keeps your session in memory and puts the computer in a\nlow-power state so that you can quickly resume working.")}};
    for (const auto &w : what) box->addItem(std::get<0>(w));
    auto *text = new QLabel(std::get<2>(what[0]));
    QObject::connect(box, &QComboBox::currentIndexChanged, d, [=](int i) { text->setText(std::get<2>(what[i])); });
    g->addWidget(pic, 0, 0, 2, 1, Qt::AlignTop);
    g->addWidget(new QLabel(tr("What do you want the computer to do?")), 0, 1);
    g->addWidget(box, 1, 1), g->addWidget(text, 2, 1);
    g->setColumnMinimumWidth(0, 44), g->setColumnStretch(1, 1);
    v->addLayout(g, 1);
    auto *b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    b->setContentsMargins(0, 0, 14, 0);
    v->addWidget(b);
    QObject::connect(b, &QDialogButtonBox::rejected, d, &QDialog::reject);
    QObject::connect(b, &QDialogButtonBox::accepted, d, [=] {
        const QString m = std::get<1>(what[box->currentIndex()]);
        d->close();
        m == u"Suspend" ? Power::act(m) : endSession(m);
    });
    d->show();
    b->button(QDialogButtonBox::Ok)->setFocus();
}

class FullScreen : public QWidget {
public:
    explicit FullScreen(QScreen *s = nullptr) {
        setAttribute(Qt::WA_DeleteOnClose);
        if (s) setScreen(s);
        dock(this, Layer::LayerOverlay, {Layer::AnchorTop | Layer::AnchorBottom | Layer::AnchorLeft | Layer::AnchorRight}, -1, Layer::KeyboardInteractivityExclusive);
        resize(screen()->size());
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        static QPixmap back;
        if (back.deviceIndependentSize().toSize() != size()) back = look::picture(look::night(QStringLiteral("/usr/share/heptane/logon.jpg")), size(), devicePixelRatio());
        p.drawPixmap(0, 0, back);
        const QPixmap brand(QStringLiteral("/usr/share/heptane/brand.png"));
        p.drawPixmap((width() - brand.width()) / 2, height() - 86, brand);
    }
    void keyPressEvent(QKeyEvent *e) override { if (e->key() == Qt::Key_Escape) close(); }
};

using look::glassy;

void securityScreen() {
    static QPointer<FullScreen> f;
    if (f) return;
    f = new FullScreen;
    auto *v = new QVBoxLayout(f);
    v->addStretch();
    auto add = [&](const QString &t, auto go) {
        auto *b = new QPushButton(t);
        b->setCursor(Qt::PointingHandCursor);
        b->setFlat(true);
        b->setFont(look::font(12));
        b->setIcon(QIcon(QStringLiteral("/usr/share/heptane/arrow.png")));
        b->setIconSize({24, 24});
        b->setStyleSheet(QStringLiteral("QPushButton{color:white;text-align:left;padding:6px 14px;border:1px solid transparent;border-radius:3px;background:transparent}QPushButton:hover,QPushButton:focus{background:rgba(255,255,255,40);border-color:rgba(255,255,255,90)}"));
        b->setFixedWidth(280);
        QObject::connect(b, &QPushButton::clicked, f, [go] { f->close(); go(); });
        v->addWidget(b, 0, Qt::AlignHCenter);
    };
    add(tr("Lock this computer"), [] { Power::lock(); });
    add(tr("Log off"), [] { endSession({}); });
    add(tr("Change a password..."), [] { control(QStringLiteral("users")); });
    add(tr("Start Task Manager"), [] { launch(QStringLiteral("heptane-taskmgr.desktop")); });
    v->addSpacing(40);
    auto *c = glassy(tr("Cancel"));
    QObject::connect(c, &QPushButton::clicked, f, &QWidget::close);
    v->addWidget(c, 0, Qt::AlignHCenter);
    v->addStretch();
    f->show();
}

class Leaving : public FullScreen {
public:
    Leaving(QScreen *s, const QString &text) : FullScreen(s), text(text) {
        connect(&beat, &QTimer::timeout, this, [this] { ++step, update(); });
        beat.start(40);
    }

protected:
    void paintEvent(QPaintEvent *e) override {
        FullScreen::paintEvent(e);
        QPainter p(this);
        const QFont f = look::font(12);
        const int w = QFontMetrics(f).horizontalAdvance(text) + 32, x = (width() - w) / 2, y = height() / 2;
        look::ring(&p, QRectF(x, y + 3, 22, 22), step);
        p.setFont(f);
        p.setPen(QColor(0, 0, 0, 120)), p.drawText(QRect(x + 31, y + 1, w, 28), Qt::AlignVCenter, text);
        p.setPen(Qt::white), p.drawText(QRect(x + 30, y, w, 28), Qt::AlignVCenter, text);
    }
    void keyPressEvent(QKeyEvent *) override {}

private:
    QString text;
    QTimer beat;
    int step = 0;
};

static void leave(const QString &then) {
    static bool gone = false;
    if (std::exchange(gone, true)) return;
    for (auto *s : QGuiApplication::screens()) (new Leaving(s, then.isEmpty() ? tr("Logging off...") : then == u"Reboot" ? tr("Restarting...") : tr("Shutting down...")))->show();
    const bool heard = sound(then.isEmpty() ? QStringLiteral("desktop-logout") : QStringLiteral("system-shutdown"));
    QTimer::singleShot(heard ? 1000 : 60, qApp, [then] { then.isEmpty() ? QCoreApplication::exit(0) : Power::act(then); });
}

void endSession(const QString &then) {
    static bool busy = false;
    if (busy) return;
    busy = true;
    auto remaining = [] {
        QList<Window *> l;
        for (auto *w : std::as_const(Windows::self()->all)) if (!w->skipTaskbar() && !w->parentWindow()) l << w;
        return l;
    };
    QStringList kept;
    for (auto *w : QApplication::topLevelWidgets()) if (const QUrl u = w->isVisible() ? w->property("url").toUrl() : QUrl(); !u.isEmpty()) kept << u.toString();
    settings("Explorer").writeEntry("Open", kept);
    for (auto *w : remaining()) w->requestClose();
    if (remaining().isEmpty()) return leave(then);
    auto *f = new FullScreen;
    auto *v = new QVBoxLayout(f);
    v->addStretch();
    auto *head = new QLabel;
    head->setFont(look::font(15));
    head->setStyleSheet(QStringLiteral("color:white"));
    auto *list = new QVBoxLayout;
    auto *row = new QHBoxLayout;
    auto *force = glassy(then.isEmpty() ? tr("Force log off") : then == u"Reboot" ? tr("Force restart") : tr("Force shut down")), *cancel = glassy(tr("Cancel"));
    force->setFixedWidth(130);
    row->addStretch(), row->addWidget(force), row->addSpacing(12), row->addWidget(cancel), row->addStretch();
    auto *hold = new QWidget;
    hold->setFixedWidth(460);
    auto *h = new QVBoxLayout(hold);
    h->addWidget(head), h->addSpacing(16), h->addLayout(list), h->addSpacing(28), h->addLayout(row);
    v->addWidget(hold, 0, Qt::AlignHCenter);
    v->addStretch();
    auto fill = [=] {
        while (auto *i = list->takeAt(0)) {
            delete i->widget();
            delete i;
        }
        const auto l = remaining();
        head->setText(l.size() == 1 ? tr("1 program still needs to close:") : tr("%1 programs still need to close:").arg(l.size()));
        for (auto *w : l) {
            auto *b = new QPushButton(look::icon(Windows::self()->app(w) ? Windows::self()->app(w)->icon() : QString(), QStringLiteral("application-x-executable")), QStringLiteral("  ") + Windows::title(w));
            b->setIconSize({32, 32});
            b->setFlat(true);
            b->setFont(look::font(10));
            b->setStyleSheet(QStringLiteral("color:white;text-align:left;padding:4px;background:transparent;border:0"));
            QObject::connect(b, &QPushButton::clicked, f, [=] { f->close(); w->requestActivate(); });
            list->addWidget(b);
        }
        if (l.isEmpty()) leave(then);
    };
    QObject::connect(Windows::self(), &Windows::changed, f, [=] { fill(); });
    QObject::connect(force, &QPushButton::clicked, f, [=] { leave(then); });
    QObject::connect(cancel, &QPushButton::clicked, f, &QWidget::close);
    QObject::connect(f, &QObject::destroyed, [] { busy = false; });
    QTimer::singleShot(1200, f, [=] { if (fill(); !remaining().isEmpty()) f->show(); });
}
