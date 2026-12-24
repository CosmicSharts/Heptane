#include "explorer.h"
#include "control.h"
#include "../lib/world.h"
#include <KDesktopFile>

static QString tr(const char *s) { return Control::tr(s); }

struct Property : QDialog {
    QTabWidget *tabs = new QTabWidget;
    std::function<void()> apply;
    Property(const QString &t, QSize size) {
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowTitle(t);
        setFixedSize(size);
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(7, 7, 7, 8);
        v->addWidget(tabs);
        auto *b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply);
        v->addWidget(b);
        connect(b, &QDialogButtonBox::accepted, this, [this] { if (apply) apply(); accept(); });
        connect(b, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(b->button(QDialogButtonBox::Apply), &QPushButton::clicked, this, [this] { if (apply) apply(); });
    }
    QVBoxLayout *tab(const QString &t) {
        auto *w = new QWidget;
        auto *l = new QVBoxLayout(w);
        l->setContentsMargins(12, 12, 12, 12);
        l->setSpacing(10);
        tabs->addTab(w, t);
        return l;
    }
};

static QVBoxLayout *box(QVBoxLayout *in, const QString &t) {
    auto *g = new QGroupBox(t);
    auto *l = new QVBoxLayout(g);
    in->addWidget(g);
    return l;
}

static QCheckBox *check(QVBoxLayout *in, const QString &t, bool on) {
    auto *c = new QCheckBox(t);
    c->setChecked(on);
    in->addWidget(c);
    return c;
}

static QString output(const QString &program, const QStringList &args) {
    QProcess p;
    p.start(program, args);
    p.waitForFinished(4000);
    return QString::fromUtf8(p.readAllStandardOutput());
}

static void kwinReload() { QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall("org.kde.KWin", "/KWin", "org.kde.KWin", "reconfigure")); }

static QDialog *taskbar() {
    auto *d = new Property(tr("Taskbar and Start Menu Properties"), {413, 470});
    auto g = settings("Taskbar");
    auto *t = d->tab(tr("Taskbar"));
    auto *look = box(t, tr("Taskbar appearance"));
    auto *small = check(look, tr("Use small icons"), g.readEntry("Small", false));
    auto *note = box(t, tr("Notification area"));
    note->addWidget(new QLabel(tr("Customize which icons and notifications appear in the\nnotification area.")));
    auto *c = new QPushButton(tr("Customize..."));
    QObject::connect(c, &QPushButton::clicked, d, [] { control(QStringLiteral("notifications")); });
    note->addWidget(c, 0, Qt::AlignRight);
    auto *peek = box(t, tr("Preview desktop with Aero Peek"));
    auto *use = check(peek, tr("Use Aero Peek to preview the desktop"), g.readEntry("Peek", true));
    t->addStretch();
    auto *s = d->tab(tr("Start Menu"));
    auto *priv = box(s, tr("Privacy"));
    auto *keep = check(priv, tr("Store and display recently opened programs in the Start menu"), settings("Start").readEntry("Recent", true));
    s->addStretch();
    d->apply = [=]() mutable {
        const bool changed = small->isChecked() != g.readEntry("Small", false);
        g.writeEntry("Small", small->isChecked()), g.writeEntry("Peek", use->isChecked());
        auto st = settings("Start");
        st.writeEntry("Recent", keep->isChecked());
        if (!keep->isChecked()) settings("Used").deleteGroup();
        g.sync();
        if (changed) Bar::self()->restyle();
    };
    return d;
}

struct Ticks : QTreeWidget {
    enum { Kind = Qt::UserRole, On, Key, Normal, Flip };
    struct Row : QStyledItemDelegate {
        using QStyledItemDelegate::QStyledItemDelegate;
        void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &x) const override {
            const int kind = x.data(Kind).toInt();
            const bool chosen = o.state & QStyle::State_Selected, on = o.widget->isEnabled();
            if (kind) {
                QStyleOptionButton b;
                b.rect = {o.rect.left() + 1, o.rect.center().y() - 6, 13, 13};
                b.state = (on ? QStyle::State_Enabled : QStyle::State_None) | (x.data(On).toBool() ? QStyle::State_On : QStyle::State_Off) | (o.state & QStyle::State_MouseOver ? QStyle::State_MouseOver : QStyle::State_None);
                o.widget->style()->drawPrimitive(kind == 2 ? QStyle::PE_IndicatorRadioButton : QStyle::PE_IndicatorCheckBox, &b, p);
            } else p->drawPixmap(o.rect.left(), o.rect.center().y() - 7, look::pixmap(look::icon(QStringLiteral("folder")), 16, o.widget));
            const QString t = x.data().toString();
            const QRect r(o.rect.left() + 19, o.rect.top(), p->fontMetrics().horizontalAdvance(t) + 6, o.rect.height());
            if (chosen) p->fillRect(r, QColor(0x3399ff));
            p->setPen(chosen ? Qt::white : on ? Qt::black : QColor(0x838383));
            p->drawText(r.adjusted(3, 0, 0, 0), Qt::AlignVCenter, t);
        }
        QSize sizeHint(const QStyleOptionViewItem &o, const QModelIndex &x) const override { return {o.fontMetrics.horizontalAdvance(x.data().toString()) + 28, 18}; }
    };
    Ticks() {
        setHeaderHidden(true), setRootIsDecorated(false), setIndentation(19), setItemDelegate(new Row(this));
        connect(this, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *i) { flip(i); });
    }
    QTreeWidgetItem *group(const QString &t, QTreeWidgetItem *in = nullptr) {
        auto *i = in ? new QTreeWidgetItem(in, {t}) : new QTreeWidgetItem(this, {t});
        i->setExpanded(true);
        return i;
    }
    void add(QTreeWidgetItem *in, const QString &t, const char *key, bool normal, bool flip = false, int kind = 1) {
        auto *i = new QTreeWidgetItem(in, {t});
        i->setData(0, Kind, kind), i->setData(0, Key, key), i->setData(0, Normal, normal), i->setData(0, Flip, flip);
        i->setData(0, On, files::option(key, normal) != flip);
    }
    void pair(QTreeWidgetItem *in, const QString &off, const QString &on, const char *key) { add(in, off, key, false, true, 2), add(in, on, key, false, false, 2); }
    void drawBranches(QPainter *, const QRect &, const QModelIndex &) const override {}
    void flip(QTreeWidgetItem *i) {
        const int kind = i->data(0, Kind).toInt();
        if (i->data(0, Key).toString() == u"Protected" && i->data(0, On).toBool()
            && QMessageBox::warning(this, tr("Warning"), tr("You have chosen to display protected operating system files (files labeled System and Hidden) in Explorer.\n\nThese files are required to start and run Heptane. Deleting or editing them can make your computer inoperable.\n\nAre you sure you want to display these files?"), QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
        if (kind == 1) i->setData(0, On, !i->data(0, On).toBool());
        if (kind == 2) for (int k = 0; k < i->parent()->childCount(); ++k) i->parent()->child(k)->setData(0, On, i->parent()->child(k) == i);
    }
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key() == Qt::Key_Space && currentItem()) flip(currentItem());
        else QTreeWidget::keyPressEvent(e);
    }
    void each(std::function<void(QTreeWidgetItem *)> f) { for (QTreeWidgetItemIterator it(this); *it; ++it) if ((*it)->data(0, Kind).toInt()) f(*it); }
    void normal() { each([](QTreeWidgetItem *i) { i->setData(0, On, i->data(0, Normal).toBool() != i->data(0, Flip).toBool()); }); }
    void save(KConfigGroup g) { each([&](QTreeWidgetItem *i) { if (!i->data(0, Flip).toBool()) g.writeEntry(i->data(0, Key).toString(), i->data(0, On).toBool()); }); }
};

static QRadioButton *radio(QVBoxLayout *in, const QString &t, bool on, int left = 0) {
    auto *r = new QRadioButton(t);
    r->setChecked(on);
    auto *h = new QHBoxLayout;
    h->setContentsMargins(left, 0, 0, 0), h->addWidget(r), in->addLayout(h);
    return r;
}

static QVBoxLayout *pictured(QVBoxLayout *in, const QString &t, const QString &icon) {
    auto *b = box(in, t);
    auto *h = new QHBoxLayout;
    auto *p = new QLabel;
    p->setPixmap(look::pixmap(look::icon(icon), 32, p)), p->setFixedWidth(44), p->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    auto *v = new QVBoxLayout;
    v->setSpacing(6);
    h->addWidget(p), h->addLayout(v, 1), b->addLayout(h);
    return v;
}

static void restore(QVBoxLayout *in, std::function<void()> f) {
    auto *b = new QPushButton(tr("Restore &Defaults"));
    QObject::connect(b, &QPushButton::clicked, b, f);
    in->addWidget(b, 0, Qt::AlignRight);
}

static QDialog *folders() {
    auto *d = new Property(tr("Folder Options"), {412, 470});
    auto g = settings("Explorer");
    Explorer *from = nullptr;
    for (auto *w : QApplication::topLevelWidgets()) if (auto *e = qobject_cast<Explorer *>(w); e && e->isVisible() && e->url.scheme() != u"control" && (!from || e->isActiveWindow())) from = e;

    auto *t = d->tab(tr("General"));
    auto *browse = pictured(t, tr("Browse folders"), QStringLiteral("folder"));
    auto *same = radio(browse, tr("Open each folder in the sa&me window"), !files::option("OwnWindow"));
    auto *own = radio(browse, tr("Open each folder in its own &window"), files::option("OwnWindow"));
    auto *click = pictured(t, tr("Click items as follows"), QStringLiteral("input-mouse"));
    const bool single = files::option("SingleClick");
    auto *one = new QRadioButton(tr("&Single-click to open an item (point to select)")), *two = new QRadioButton(tr("&Double-click to open an item (single-click to select)"));
    auto *lines = new QWidget;
    auto *lv = new QVBoxLayout(lines);
    lv->setContentsMargins(19, 0, 0, 0), lv->setSpacing(6);
    auto *always = radio(lv, tr("Underline icon titles consistent with my &browser"), !files::option("UnderlineHover"));
    auto *hover = radio(lv, tr("Underline icon titles only when I &point at them"), files::option("UnderlineHover"));
    click->addWidget(one), click->addWidget(lines), click->addWidget(two);
    auto *either = new QButtonGroup(d);
    either->addButton(one), either->addButton(two);
    QObject::connect(one, &QRadioButton::toggled, lines, &QWidget::setEnabled);
    one->setChecked(single), two->setChecked(!single), lines->setEnabled(single);
    auto *nav = box(t, tr("Navigation pane"));
    auto *all = check(nav, tr("Show all &folders"), files::option("NavAll")), *follow = check(nav, tr("Automatically e&xpand to current folder"), files::option("NavFollow"));
    restore(t, [=] { same->setChecked(true), two->setChecked(true), always->setChecked(true), all->setChecked(false), follow->setChecked(false); });
    t->addStretch();

    auto *v = d->tab(tr("View"));
    auto *kinds = pictured(v, tr("Folder views"), QStringLiteral("view-list-icons"));
    auto *say = new QLabel(tr("You can apply the view (such as Details or Icons) that you are using for this folder to all folders of this type."));
    say->setWordWrap(true);
    auto *row = new QHBoxLayout;
    auto *put = new QPushButton(tr("App&ly to Folders")), *reset = new QPushButton(tr("&Reset Folders"));
    put->setEnabled(from), row->addWidget(put), row->addWidget(reset), row->addStretch();
    kinds->addWidget(say), kinds->addLayout(row);
    auto views = [=](bool on) {
        const QString q = on ? tr("Do you want all folders of this type to match this folder's view settings?") : tr("Do you want to reset the view of all folders to the default settings?");
        if (QMessageBox::question(d, tr("Folder Views"), q) != QMessageBox::Yes) return;
        if (from) from->everywhere(on);
        else Explorer({}).everywhere(false);
        for (auto *w : QApplication::topLevelWidgets()) if (auto *e = qobject_cast<Explorer *>(w); e && e->isVisible()) e->reload();
    };
    QObject::connect(put, &QPushButton::clicked, d, [=] { views(true); });
    QObject::connect(reset, &QPushButton::clicked, d, [=] { views(false); });
    v->addWidget(new QLabel(tr("Advanced settings:")));
    auto *list = new Ticks;
    v->addWidget(list, 1);
    auto *top = list->group(tr("Files and Folders"));
    list->add(top, tr("Always show icons, never thumbnails"), "NoThumbs", false);
    list->add(top, tr("Always show menus"), "Menus", false);
    list->add(top, tr("Display file icon on thumbnails"), "TypeIcon", true);
    list->add(top, tr("Display file size information in folder tips"), "TipSize", true);
    list->pair(list->group(tr("Hidden files and folders"), top), tr("Don't show hidden files, folders, or drives"), tr("Show hidden files, folders, and drives"), "Hidden");
    list->add(top, tr("Hide extensions for known file types"), "HideExtensions", true);
    list->add(top, tr("Hide protected operating system files (Recommended)"), "Protected", true);
    list->add(top, tr("Restore previous folder windows at logon"), "Restore", false);
    list->add(top, tr("Show drive letters"), "Letters", true);
    list->add(top, tr("Show pop-up description for folder and desktop items"), "Tips", true);
    list->add(top, tr("Use check boxes to select items"), "Checks", false);
    list->pair(list->group(tr("When typing into list view"), top), tr("Select the typed item in the view"), tr("Automatically type into the Search Box"), "TypeSearch");
    restore(v, [=] { list->normal(); });

    auto *s = d->tab(tr("Search"));
    auto *what = box(s, tr("What to search"));
    auto *names = radio(what, tr("Search file names only"), !files::option("Contents"));
    auto *inside = radio(what, tr("Always search file names and contents\n(this might take several minutes)"), files::option("Contents"));
    auto *how = box(s, tr("How to search"));
    auto *deep = check(how, tr("Include subfolders in search results when searching in\nfile folders"), files::option("Subfolders", true));
    auto *part = check(how, tr("Find partial matches"), files::option("Partial", true));
    auto *where = box(s, tr("When searching the whole computer"));
    auto *system = check(where, tr("Include system directories"), files::option("SystemDirs"));
    restore(s, [=] { names->setChecked(true), deep->setChecked(true), part->setChecked(true), system->setChecked(false); });
    s->addStretch();

    d->apply = [=]() mutable {
        const QPair<const char *, bool> l[]{{"OwnWindow", own->isChecked()}, {"SingleClick", one->isChecked()}, {"UnderlineHover", hover->isChecked()}, {"NavAll", all->isChecked()}, {"NavFollow", follow->isChecked()},
                                            {"Contents", inside->isChecked()}, {"Subfolders", deep->isChecked()}, {"Partial", part->isChecked()}, {"SystemDirs", system->isChecked()}};
        for (const auto &[k, on] : l) g.writeEntry(k, on);
        list->save(g);
        g.sync();
        for (auto *w : QApplication::topLevelWidgets()) if (auto *e = qobject_cast<Explorer *>(w)) e->options();
        Desktop::reload();
    };
    return d;
}

static QDialog *bin() {
    struct Place { QString path, group; int most, all; bool skip; };
    auto *d = new Property(tr("Recycle Bin Properties"), {374, 424});
    auto *t = d->tab(tr("General"));
    auto *l = new QTreeWidget;
    l->setRootIsDecorated(false), l->setUniformRowHeights(true), l->setFixedHeight(120);
    l->setHeaderLabels({tr("Recycle Bin Location"), tr("Space Available")});
    l->header()->setStretchLastSection(true);
    t->addWidget(l);
    auto places = std::make_shared<QList<Place>>();
    const auto conf = KSharedConfig::openConfig(QStringLiteral("ktrashrc"), KConfig::SimpleConfig);
    const auto skip = settings("Trash").readEntry("Skip", QStringList());
    for (const auto &x : files::drives()) {
        if (!x.mounted || x.kind != Drive::Fixed) continue;
        const QString at = x.path == u"/" ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Trash") : x.path + QStringLiteral("/.Trash-%1").arg(getuid());
        const int all = int(x.size >> 20);
        *places << Place{x.path, at, int(std::lround(conf->group(at).readEntry("Percent", 10.) * all / 100)), all, skip.contains(x.path)};
        auto *i = new QTreeWidgetItem(l, {x.title(), files::bytes(x.size)});
        i->setIcon(0, look::icon(x.icon()));
    }
    l->setColumnWidth(0, 210);
    auto *b = box(t, tr("Settings for selected location"));
    auto *custom = new QRadioButton(tr("&Custom size:")), *none = new QRadioButton;
    auto *size = new QLineEdit;
    size->setValidator(new QIntValidator(1, 1 << 30, size)), size->setFixedWidth(82);
    auto *row = new QHBoxLayout;
    row->setContentsMargins(19, 0, 0, 0);
    row->addWidget(new QLabel(tr("Maximum size (MB):"))), row->addStretch(), row->addWidget(size);
    auto *no = new QLabel(tr("Don't move files to the Recycle Bin. Remove files immediately when deleted."));
    no->setWordWrap(true);
    auto *last = new QHBoxLayout;
    last->setSpacing(4);
    last->addWidget(none, 0, Qt::AlignTop), last->addWidget(no, 1);
    b->addWidget(custom), b->addLayout(row), b->addLayout(last);
    auto *ask = check(t, tr("Display delete confirmation dialog"), settings("Trash").readEntry("Confirm", true));
    t->addStretch();
    auto now = [=]() -> Place * { const int i = l->currentIndex().row(); return i < 0 ? nullptr : &(*places)[i]; };
    QObject::connect(l, &QTreeWidget::currentItemChanged, d, [=] {
        const auto *p = now();
        if (!p) return;
        const QSignalBlocker x(none), y(size);
        size->setText(QString::number(p->most)), size->setEnabled(!p->skip);
        (p->skip ? none : custom)->setChecked(true);
    });
    QObject::connect(none, &QRadioButton::toggled, d, [=](bool on) { if (auto *p = now()) p->skip = on, size->setEnabled(!on); });
    QObject::connect(size, &QLineEdit::textChanged, d, [=](const QString &s) { if (auto *p = now()) p->most = std::clamp(s.toInt(), 1, std::max(1, p->all)); });
    if (l->topLevelItemCount()) l->setCurrentItem(l->topLevelItem(0));
    d->apply = [=] {
        QStringList off;
        for (const auto &p : std::as_const(*places)) {
            if (p.skip) off << p.path;
            auto g = conf->group(p.group);
            g.writeEntry("UseSizeLimit", true), g.writeEntry("Percent", p.most * 100. / std::max(1, p.all));
        }
        conf->sync();
        auto g = settings("Trash");
        g.writeEntry("Skip", off), g.writeEntry("Confirm", ask->isChecked());
        g.sync();
    };
    return d;
}

static QDialog *icons() {
    auto *d = new Property(tr("Desktop Icon Settings"), {360, 300});
    auto g = settings("Desktop");
    const auto on = g.readEntry("Icons", QStringList{QStringLiteral("trash")});
    auto *b = box(d->tab(tr("Desktop Icons")), tr("Desktop icons"));
    QList<QPair<QCheckBox *, QString>> l;
    for (auto [id, name] : {std::pair{"computer", "Computer"}, {"home", "User's Files"}, {"network", "Network"}, {"trash", "Recycle Bin"}, {"control", "Control Panel"}}) l << qMakePair(check(b, tr(name), on.contains(QLatin1String(id))), QString::fromLatin1(id));
    d->apply = [=]() mutable {
        QStringList now;
        for (const auto &[c, id] : l) if (c->isChecked()) now << id;
        g.writeEntry("Icons", now);
        g.sync();
        Desktop::reload();
    };
    return d;
}

static void schemes(Property *d) {
    static const QHash<QString, QString> names{{"bell", "Ding"}, {"dialog-information", "Information"}, {"dialog-error", "Critical Stop"}, {"dialog-warning", "Exclamation"}, {"dialog-question", "Question"}, {"message-new-instant", "Balloon"}, {"message-new-email", "Notify Email"},
                                               {"desktop-login", "Logon Sound"}, {"desktop-logout", "Logoff Sound"}, {"system-shutdown", "Shutdown"}, {"authentication-request", "User Account Control"}, {"device-added", "Hardware Insert"}, {"device-removed", "Hardware Remove"},
                                               {"battery-low", "Battery Low"}, {"battery-caution", "Battery Critical"}, {"complete", "Notify"}, {"trash-empty", "Recycle"}, {"button-pressed", "Navigation Start"}};
    using Set = QMap<QString, QString>;
    auto *t = d->tab(tr("Sounds"));
    t->setSpacing(6);
    auto line = [t](const QString &s) { auto *l = new QLabel(s); l->setWordWrap(true), t->addWidget(l); return l; };
    line(tr("A sound theme is a set of sounds applied to events in Heptane and programs.  You can select an existing scheme or save one you have modified."));
    auto *scheme = new QComboBox;
    line(tr("Sound Sc&heme:"))->setBuddy(scheme);
    auto *row = new QHBoxLayout;
    auto *keep = new QPushButton(tr("Sav&e As...")), *drop = new QPushButton(tr("&Delete"));
    row->setSpacing(6), row->addWidget(scheme, 1), row->addWidget(keep), row->addWidget(drop);
    t->addLayout(row), t->addSpacing(4);
    line(tr("To change sounds, click a program event in the following list and then select a sound to apply.  You can save the changes as a new sound scheme."));
    auto *tree = new QTreeWidget;
    line(tr("Program E&vents:"))->setBuddy(tree);
    tree->setHeaderHidden(true), tree->setIndentation(17), tree->setIconSize({16, 16});
    t->addWidget(tree, 1);
    auto g = settings("Sounds"), saved = settings("Sound Schemes");
    auto *play = check(t, tr("&Play Heptane Startup sound"), g.readEntry("Startup", true));
    auto *what = line(tr("&Sounds:"));
    auto *low = new QHBoxLayout;
    auto *file = new QComboBox;
    auto *test = new QPushButton(look::icon(QStringLiteral("media-playback-start")), tr("&Test")), *find = new QPushButton(tr("&Browse..."));
    low->setSpacing(6), low->addWidget(file, 1), low->addWidget(test), low->addWidget(find);
    t->addLayout(low);
    what->setBuddy(file);

    auto *now = new Set;
    QObject::connect(d, &QObject::destroyed, [now] { delete now; });
    Set normal, none;
    for (const auto &s : sounds) normal[s.id] = s.file, none[s.id] = QString(), (*now)[s.id] = g.readEntry(s.id, QString::fromLatin1(s.file)).remove(QRegularExpression(QStringLiteral("^none$")));
    auto stored = [=](const QString &n) {
        Set r = normal;
        for (const auto &e : saved.readEntry(n, QStringList())) r[e.section(u'=', 0, 0)] = e.section(u'=', 1);
        return r;
    };
    auto pack = [](const Set &s) { QStringList l; for (auto i = s.begin(); i != s.end(); ++i) l << i.key() + u'=' + i.value(); return l; };

    QIcon mute, loud = look::icon(QStringLiteral("audio-volume-high"));
    QPixmap blank(16, 16);
    blank.fill(Qt::transparent), mute.addPixmap(blank);
    QHash<QString, QTreeWidgetItem *> roots;
    for (const auto &s : sounds) {
        auto *&r = roots[QLatin1String(s.group)];
        if (!r) r = new QTreeWidgetItem(tree, {tr(s.group)}), r->setIcon(0, look::icon(s.group == QLatin1String("Explorer") ? QStringLiteral("folder") : QStringLiteral("heptane"))), r->setExpanded(true);
        (new QTreeWidgetItem(r, {tr(s.name)}))->setData(0, Qt::UserRole, QLatin1String(s.id));
    }
    file->addItem(tr("(None)"), QString());
    QMap<QString, QString> sorted;
    for (auto i = names.begin(); i != names.end(); ++i) sorted[tr("Heptane ") + i.value()] = i.key();
    for (auto i = sorted.begin(); i != sorted.end(); ++i) file->addItem(i.key(), i.value());

    auto id = [tree] { return tree->currentItem() ? tree->currentItem()->data(0, Qt::UserRole).toString() : QString(); };
    auto paint = [=] {
        for (QTreeWidgetItemIterator i(tree); *i; ++i) if (const QString k = (*i)->data(0, Qt::UserRole).toString(); !k.isEmpty()) (*i)->setIcon(0, now->value(k).isEmpty() ? mute : loud);
    };
    auto pick = [=] {
        const QString k = id(), v = now->value(k);
        const QSignalBlocker b(file);
        int at = file->findData(v);
        if (at < 0) file->addItem(QFileInfo(v).completeBaseName(), v), at = file->count() - 1;
        file->setCurrentIndex(k.isEmpty() ? -1 : at);
        for (QWidget *w : {static_cast<QWidget *>(file), static_cast<QWidget *>(find), static_cast<QWidget *>(what)}) w->setEnabled(!k.isEmpty());
        test->setEnabled(!v.isEmpty());
    };
    auto fill = [=](const QString &n) {
        const QSignalBlocker b(scheme);
        scheme->clear();
        scheme->addItem(tr("Heptane Default"), QStringLiteral("*")), scheme->addItem(tr("No Sounds"), QStringLiteral("-"));
        for (const auto &k : saved.keyList()) scheme->addItem(k, k);
        const Set s = n == u"-" ? none : n == u"*" ? normal : stored(n);
        int at = std::max(0, scheme->findData(n));
        if (s != *now) scheme->addItem(scheme->itemText(at) + tr(" (modified)"), scheme->itemData(at)), at = scheme->count() - 1;
        scheme->setCurrentIndex(at);
        drop->setEnabled(n != u"*" && n != u"-");
    };
    auto put = [=](const QString &v) { (*now)[id()] = v, paint(), pick(), fill(scheme->currentData().toString()); };
    paint(), pick(), fill(g.readEntry("Scheme", QStringLiteral("*")));
    QObject::connect(tree, &QTreeWidget::currentItemChanged, d, pick);
    QObject::connect(tree, &QTreeWidget::itemDoubleClicked, d, [=] { Audio::self()->ring(soundPath(now->value(id()))); });
    QObject::connect(file, &QComboBox::activated, d, [=] { put(file->currentData().toString()); });
    QObject::connect(test, &QPushButton::clicked, d, [=] { Audio::self()->ring(soundPath(now->value(id()))); });
    QObject::connect(find, &QPushButton::clicked, d, [=] {
        choose(Choice{.title = tr("Browse for new %1 sound.").arg(tree->currentItem()->text(0)), .filters = {{tr("Sound Files"), {"*.wav"}, {}}}, .done = [=, d = QPointer(d)](const QList<QUrl> &l, int) { if (d && !l.isEmpty()) put(l.first().toLocalFile()); }}, QStringLiteral("/usr/share/sounds"));
    });
    QObject::connect(scheme, &QComboBox::activated, d, [=] {
        const QString n = scheme->currentData().toString();
        *now = n == u"-" ? none : n == u"*" ? normal : stored(n);
        paint(), pick(), fill(n);
    });
    QObject::connect(keep, &QPushButton::clicked, d, [=]() mutable {
        const QString n = QInputDialog::getText(d, tr("Save Scheme As"), tr("Save this sound scheme as:"), QLineEdit::Normal, drop->isEnabled() ? scheme->currentData().toString() : tr("Heptane Default (modified)")).trimmed();
        if (n.isEmpty() || n == u"*" || n == u"-") return;
        saved.writeEntry(n, pack(*now)), saved.sync(), fill(n);
    });
    QObject::connect(drop, &QPushButton::clicked, d, [=]() mutable {
        const QString n = scheme->currentData().toString();
        if (QMessageBox::question(d, tr("Change Scheme"), tr("Are you sure you want to remove the sound scheme \"%1\"?").arg(n)) != QMessageBox::Yes) return;
        saved.deleteEntry(n), saved.sync(), *now = normal, paint(), pick(), fill(QStringLiteral("*"));
    });
    d->apply = [=]() mutable {
        for (auto i = now->begin(); i != now->end(); ++i)
            if (i.value() == normal[i.key()]) g.deleteEntry(i.key()); else g.writeEntry(i.key(), i.value().isEmpty() ? QStringLiteral("none") : i.value());
        g.writeEntry("Startup", play->isChecked()), g.writeEntry("Scheme", scheme->currentData().toString()), g.sync();
    };
}

static QIcon chosen(const QIcon &from, bool on) {
    if (!on) return from;
    QIcon r;
    for (const int k : {1, 2}) {
        QPixmap m = from.pixmap({48, 48}, k);
        QPainter p(&m);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF c(1, 29, 18, 18);
        QRadialGradient g(c.center() - QPointF(2, 4), 12);
        g.setColorAt(0, QColor(0x8fe36a)), g.setColorAt(1, QColor(0x1f8a1c));
        p.setPen(QPen(Qt::white, 1.4)), p.setBrush(g), p.drawEllipse(c);
        p.setPen(QPen(Qt::white, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(QPolygonF{{5.6, 38.4}, {8.8, 41.8}, {14.4, 34.6}});
        p.end();
        r.addPixmap(m);
    }
    return r;
}

static QDialog *sound() {
    auto *d = new Property(tr("Sound"), {420, 506});
    for (auto [name, kind, icon, say] : {std::tuple{"Playback", "sink", "audio-card", "Select a playback device below to modify its settings:"}, {"Recording", "source", "audio-input-microphone", "Select a recording device below to modify its settings:"}}) {
        auto *t = d->tab(tr(name));
        t->addWidget(new QLabel(tr(say)));
        auto *l = new QListWidget;
        l->setIconSize({48, 48});
        t->addWidget(l);
        auto fill = [=, k = QString::fromLatin1(kind), i = QString::fromLatin1(icon)] {
            l->clear();
            const QString best = output(QStringLiteral("pactl"), {QStringLiteral("get-default-") + k}).trimmed();
            for (const auto &v : QJsonDocument::fromJson(output(QStringLiteral("pactl"), {QStringLiteral("-f"), QStringLiteral("json"), QStringLiteral("list"), k + u's'}).toUtf8()).array()) {
                const auto o = v.toObject();
                const QString id = o["name"].toString();
                if (id.endsWith(QLatin1String(".monitor"))) continue;
                auto *x = new QListWidgetItem(chosen(look::icon(i), id == best), o["description"].toString() + u'\n' + (id == best ? tr("Default Device") : tr("Ready")), l);
                x->setData(Qt::UserRole, id);
            }
        };
        fill();
        auto *b = new QPushButton(tr("Set Default"));
        QObject::connect(b, &QPushButton::clicked, d, [=, k = QString::fromLatin1(kind)] {
            if (!l->currentItem()) return;
            output(QStringLiteral("pactl"), {QStringLiteral("set-default-") + k, l->currentItem()->data(Qt::UserRole).toString()});
            fill();
        });
        t->addWidget(b, 0, Qt::AlignRight);
    }
    schemes(d);
    return d;
}

static QList<QString> pointers() {
    auto m = QDBusMessage::createMethodCall("org.kde.KWin", "/org/kde/KWin/InputDevice", "org.freedesktop.DBus.Properties", "Get");
    m << QStringLiteral("org.kde.KWin.InputDeviceManager") << QStringLiteral("devicesSysNames");
    const QDBusReply<QDBusVariant> r = QDBusConnection::sessionBus().call(m);
    QList<QString> l;
    for (const auto &s : r.value().variant().toStringList()) {
        QDBusInterface i("org.kde.KWin", "/org/kde/KWin/InputDevice/" + s, "org.kde.KWin.InputDevice");
        if (i.property("pointer").toBool()) l << s;
    }
    return l;
}

static QDialog *mouse() {
    auto *d = new Property(tr("Mouse Properties"), {400, 440});
    const auto devices = pointers();
    auto get = [&](const char *k) { return devices.isEmpty() ? QVariant() : QDBusInterface("org.kde.KWin", "/org/kde/KWin/InputDevice/" + devices.first(), "org.kde.KWin.InputDevice").property(k); };
    auto *a = d->tab(tr("Buttons"));
    auto *swap = check(box(a, tr("Button configuration")), tr("Switch primary and secondary buttons"), get("leftHanded").toBool());
    auto *dc = box(a, tr("Double-click speed"));
    auto slider = [](int lo, int hi, int v) {
        auto *s = new QSlider(Qt::Horizontal);
        s->setRange(lo, hi), s->setValue(v), s->setTickPosition(QSlider::TicksBelow);
        return s;
    };
    auto *twice = slider(0, 10, 10 - (KSharedConfig::openConfig(QStringLiteral("kdeglobals"))->group(QStringLiteral("KDE")).readEntry("DoubleClickInterval", 400) - 200) / 70);
    dc->addWidget(twice);
    a->addStretch();
    auto *p = d->tab(tr("Pointer Options"));
    auto *speed = slider(-10, 10, int(std::lround(get("pointerAcceleration").toDouble() * 10)));
    auto *b = box(p, tr("Motion"));
    b->addWidget(new QLabel(tr("Select a pointer speed:"))), b->addWidget(speed);
    auto *exact = check(b, tr("Enhance pointer precision"), get("pointerAccelerationProfileAdaptive").toBool());
    p->addStretch();
    auto *w = d->tab(tr("Wheel"));
    auto *wheel = slider(1, 20, int(std::lround(get("scrollFactor").toDouble() * 3)));
    auto *v = box(w, tr("Vertical Scrolling"));
    v->addWidget(new QLabel(tr("Roll the wheel one notch to scroll the following distance:"))), v->addWidget(wheel);
    auto *natural = check(v, tr("Reverse the scrolling direction"), get("naturalScroll").toBool());
    w->addStretch();
    d->apply = [=] {
        for (const auto &s : devices) {
            QDBusInterface i("org.kde.KWin", "/org/kde/KWin/InputDevice/" + s, "org.kde.KWin.InputDevice");
            i.setProperty("leftHanded", swap->isChecked()), i.setProperty("pointerAcceleration", speed->value() / 10.0), i.setProperty("naturalScroll", natural->isChecked()), i.setProperty("scrollFactor", wheel->value() / 3.0);
            i.setProperty(exact->isChecked() ? "pointerAccelerationProfileAdaptive" : "pointerAccelerationProfileFlat", true);
        }
        auto g = KSharedConfig::openConfig(QStringLiteral("kdeglobals"))->group(QStringLiteral("KDE"));
        g.writeEntry("DoubleClickInterval", 200 + (10 - twice->value()) * 70);
        g.sync();
        QApplication::setDoubleClickInterval(200 + (10 - twice->value()) * 70);
    };
    return d;
}

static QDialog *keyboard() {
    auto *d = new Property(tr("Keyboard Properties"), {400, 380});
    auto g = KSharedConfig::openConfig(QStringLiteral("kcminputrc"))->group(QStringLiteral("Keyboard"));
    auto *t = d->tab(tr("Speed"));
    auto *b = box(t, tr("Character repeat"));
    auto *delay = new QSlider(Qt::Horizontal), *rate = new QSlider(Qt::Horizontal);
    delay->setRange(1, 4), delay->setValue(g.readEntry("RepeatDelay", 500) / 250), delay->setInvertedAppearance(true);
    rate->setRange(2, 40), rate->setValue(int(g.readEntry("RepeatRate", 30.0)));
    b->addWidget(new QLabel(tr("Repeat delay:"))), b->addWidget(delay), b->addWidget(new QLabel(tr("Repeat rate:"))), b->addWidget(rate);
    b->addWidget(new QLabel(tr("Click here and hold down a key to test repeat rate:"))), b->addWidget(new QLineEdit);
    t->addStretch();
    d->apply = [=]() mutable { g.writeEntry("RepeatDelay", delay->value() * 250, KConfig::Notify), g.writeEntry("RepeatRate", double(rate->value()), KConfig::Notify), g.sync(), kwinReload(); };
    return d;
}

static QDBusMessage timedate(const QString &method, const QVariantList &args) {
    auto m = QDBusMessage::createMethodCall("org.freedesktop.timedate1", "/org/freedesktop/timedate1", "org.freedesktop.timedate1", method);
    m.setArguments(args);
    m.setInteractiveAuthorizationAllowed(true);
    return QDBusConnection::systemBus().call(m, QDBus::BlockWithGui, 120000);
}

static QDialog *date() {
    auto *d = new Property(tr("Date and Time"), {420, 440});
    auto *t = d->tab(tr("Date and Time"));
    QDBusInterface i("org.freedesktop.timedate1", "/org/freedesktop/timedate1", "org.freedesktop.timedate1", QDBusConnection::systemBus());
    const bool ntp = i.property("NTP").toBool();
    auto *when = new QDateTimeEdit(QDateTime::currentDateTime());
    when->setDisplayFormat(QStringLiteral("dddd, MMMM d, yyyy  h:mm:ss AP"));
    when->setCalendarPopup(true);
    when->setEnabled(!ntp);
    bool *touched = new bool(false);
    QObject::connect(d, &QObject::destroyed, [touched] { delete touched; });
    QObject::connect(when, &QDateTimeEdit::dateTimeChanged, d, [=] { if (when->hasFocus()) *touched = true; });
    auto *tick = new QTimer(d);
    QObject::connect(tick, &QTimer::timeout, d, [=] { if (!*touched) when->setDateTime(QDateTime::currentDateTime()); });
    tick->start(1000);
    t->addWidget(new QLabel(tr("Date and time:"))), t->addWidget(when);
    t->addSpacing(8);
    t->addWidget(section(tr("Time zone")));
    auto *zone = new QComboBox;
    for (const auto &[name, id] : world::zones()) zone->addItem(name, id);
    const QString old = i.isValid() ? i.property("Timezone").toString() : QString::fromLatin1(QTimeZone::systemTimeZoneId());
    if (zone->findData(old) < 0) zone->insertItem(0, QStringLiteral("(UTC) Coordinated Universal Time"), old);
    zone->setCurrentIndex(zone->findData(old));
    t->addWidget(zone);
    t->addStretch();
    auto *n = d->tab(tr("Internet Time"));
    auto *sync = check(n, tr("Synchronize with an Internet time server"), ntp);
    QObject::connect(sync, &QCheckBox::toggled, when, &QWidget::setDisabled);
    n->addStretch();
    d->apply = [=] {
        if (zone->currentData().toString() != old && zone->currentIndex() >= 0) timedate(QStringLiteral("SetTimezone"), {zone->currentData(), true});
        if (sync->isChecked() != ntp) timedate(QStringLiteral("SetNTP"), {sync->isChecked(), true});
        if (*touched && !sync->isChecked()) timedate(QStringLiteral("SetTime"), {qlonglong(when->dateTime().toMSecsSinceEpoch() * 1000), false, true}), *touched = false;
    };
    return d;
}

static void adopt(const QString &to) {
    const QStringList parts = QStringLiteral("LC_TIME LC_NUMERIC LC_MONETARY LC_PAPER LC_MEASUREMENT LC_NAME LC_ADDRESS LC_TELEPHONE LC_IDENTIFICATION").split(u' ');
    const bool english = to.startsWith(u"en_");
    QStringList all{QStringLiteral("LANG=") + (english ? to : QStringLiteral("en_US.UTF-8"))};
    for (const auto &k : parts) english ? void(qunsetenv(k.toLatin1())) : void(all << k + u'=' + to);
    for (const auto &v : std::as_const(all)) qputenv(v.section(u'=', 0, 0).toLatin1(), v.section(u'=', 1).toLatin1());
    auto m = QDBusMessage::createMethodCall("org.freedesktop.systemd1", "/org/freedesktop/systemd1", "org.freedesktop.systemd1.Manager", "UnsetAndSetEnvironment");
    QDBusConnection::sessionBus().send(m << (english ? parts : QStringList()) << all);
    QLocale::setDefault(QLocale(to.section(u'.', 0, 0)));
}

static QDialog *region() {
    auto *d = new Property(tr("Region and Language"), {420, 470});
    auto *f = d->tab(tr("Formats"));
    auto *fmt = new QComboBox;
    for (const auto &[name, id] : world::formats()) fmt->addItem(name, id);
    fmt->setCurrentIndex(fmt->findText(world::title(QLocale())));
    auto *sample = new QFormLayout;
    auto *a = new QLabel, *b = new QLabel, *c = new QLabel, *e = new QLabel;
    sample->addRow(tr("Short date:"), a), sample->addRow(tr("Long date:"), b), sample->addRow(tr("Short time:"), c), sample->addRow(tr("Long time:"), e);
    auto show = [=] {
        const QLocale k(fmt->currentData().toString().section(u'.', 0, 0));
        const auto n = QDateTime::currentDateTime();
        a->setText(k.toString(n.date(), QLocale::ShortFormat)), b->setText(k.toString(n.date(), QLocale::LongFormat)), c->setText(k.toString(n.time(), QLocale::ShortFormat)), e->setText(k.toString(n.time(), QStringLiteral("h:mm:ss")));
    };
    QObject::connect(fmt, &QComboBox::currentIndexChanged, d, show);
    show();
    f->addWidget(new QLabel(tr("Format:"))), f->addWidget(fmt), f->addLayout(sample), f->addStretch();
    auto *k = d->tab(tr("Keyboards and Languages"));
    auto *list = new QListWidget;
    auto g = KSharedConfig::openConfig(QStringLiteral("kxkbrc"))->group(QStringLiteral("Layout"));
    const auto all = world::keyboards();
    const auto had = g.readEntry("LayoutList", QStringLiteral("us")).split(u','), kinds = g.readEntry("VariantList", QString()).split(u',');
    for (int i = 0; i < had.size(); ++i) {
        const QString id = kinds.value(i).isEmpty() ? had[i] : had[i] + u':' + kinds[i];
        const auto n = std::ranges::find(all, id, &world::List::value_type::second);
        (new QListWidgetItem(n == all.end() ? id : n->first, list))->setData(Qt::UserRole, id);
    }
    auto *add = new QPushButton(tr("Add...")), *del = new QPushButton(tr("Remove"));
    QObject::connect(add, &QPushButton::clicked, d, [=] {
        QStringList l;
        for (const auto &k : all) l << k.first;
        bool ok;
        const QString n = QInputDialog::getItem(d, tr("Add Input Language"), tr("Select the language to add:"), l, 0, false, &ok);
        if (ok) (new QListWidgetItem(n, list))->setData(Qt::UserRole, all[l.indexOf(n)].second);
    });
    QObject::connect(del, &QPushButton::clicked, d, [=] { if (list->count() > 1) delete list->currentItem(); });
    auto *row = new QHBoxLayout;
    row->addStretch(), row->addWidget(add), row->addWidget(del);
    k->addWidget(new QLabel(tr("Installed services:"))), k->addWidget(list), k->addLayout(row);
    QString old = fmt->currentData().toString();
    d->apply = [=]() mutable {
        QStringList l, v;
        for (int i = 0; i < list->count(); ++i) {
            const QString id = list->item(i)->data(Qt::UserRole).toString();
            l << id.section(u':', 0, 0), v << id.section(u':', 1);
        }
        g.writeEntry("LayoutList", l.join(u',')), g.writeEntry("VariantList", v.join(u',')), g.writeEntry("Use", true), g.writeEntry("Options", QStringLiteral("grp:alt_shift_toggle"));
        g.sync();
        QDBusConnection::sessionBus().send(QDBusMessage::createSignal("/Layouts", "org.kde.keyboard", "reloadConfig"));
        if (const QString to = fmt->currentData().toString(); !to.isEmpty() && to != old) {
            admin({QStringLiteral("locale"), to}, nullptr, [to](int code, const QString &) { if (!code) adopt(to); });
            old = to;
        }
    };
    return d;
}

static QDialog *startup() {
    auto *d = new Property(tr("System Configuration"), {560, 430});
    auto *t = new QTreeWidget, *s = new QTreeWidget;
    d->tab(tr("Startup"))->addWidget(t);
    d->tab(tr("Services"))->addWidget(s);
    t->setHeaderLabels({tr("Startup Item"), tr("Command")}), s->setHeaderLabels({tr("Service"), tr("Status")});
    const QString own = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/autostart/";
    QMap<QString, QString> found;
    for (const QString &dir : {QStringLiteral("/etc/xdg/autostart/"), own}) for (const auto &f : QDir(dir).entryList({QStringLiteral("*.desktop")})) found[f] = dir + f;
    for (auto it = found.begin(); it != found.end(); ++it) {
        const KDesktopFile f(it.value());
        auto *i = new QTreeWidgetItem(t, {f.readName(), f.desktopGroup().readEntry("Exec")});
        i->setCheckState(0, f.desktopGroup().readEntry("Hidden", false) ? Qt::Unchecked : Qt::Checked);
        i->setData(0, Qt::UserRole, it.value());
    }
    for (const auto &l : output(QStringLiteral("systemctl"), {QStringLiteral("list-unit-files"), QStringLiteral("--type=service"), QStringLiteral("--state=enabled,disabled"), QStringLiteral("--no-legend"), QStringLiteral("--no-pager")}).split(u'\n', Qt::SkipEmptyParts)) {
        const auto c = l.simplified().split(u' ');
        if (c[0].contains(u'@')) continue;
        auto *i = new QTreeWidgetItem(s, {c[0].section(u'.', 0, 0), c.value(1)});
        i->setCheckState(0, c.value(1) == u"enabled" ? Qt::Checked : Qt::Unchecked);
        i->setData(0, Qt::UserRole, i->checkState(0));
    }
    for (auto *w : {t, s}) w->setRootIsDecorated(false), w->resizeColumnToContents(0);
    d->apply = [=] {
        for (int n = 0; n < t->topLevelItemCount(); ++n) {
            auto *i = t->topLevelItem(n);
            const QString from = i->data(0, Qt::UserRole).toString(), to = own + QFileInfo(from).fileName();
            const bool on = i->checkState(0) == Qt::Checked;
            if (KDesktopFile(from).desktopGroup().readEntry("Hidden", false) != on) continue;
            QDir().mkpath(own);
            if (from != to) QFile::copy(from, to);
            KDesktopFile f(to);
            f.desktopGroup().writeEntry("Hidden", !on);
            f.sync();
        }
        QStringList yes, no;
        for (int n = 0; n < s->topLevelItemCount(); ++n) {
            auto *i = s->topLevelItem(n);
            if (i->checkState(0) == i->data(0, Qt::UserRole).toInt()) continue;
            (i->checkState(0) ? yes : no) << i->text(0);
            i->setData(0, Qt::UserRole, i->checkState(0));
        }
        if (!yes.isEmpty()) admin(QStringList{QStringLiteral("service"), QStringLiteral("enable")} + yes, nullptr);
        if (!no.isEmpty()) admin(QStringList{QStringLiteral("service"), QStringLiteral("disable")} + no, nullptr);
    };
    return d;
}

bool controlDialog(const QString &id) {
    if (id == u"saver") {
        for (auto *w : std::as_const(Windows::self()->all)) if (w->appId() == u"heptane-saver") return w->requestActivate(), true;
        return QProcess::startDetached(QStringLiteral("heptane-saver"), {});
    }
    static const QHash<QString, QDialog *(*)()> all{{"taskbar", taskbar}, {"folders", folders}, {"icons", icons}, {"bin", bin}, {"sound", sound}, {"mouse", mouse}, {"keyboard", keyboard}, {"date", date}, {"region", region}, {"startup", startup}, {"mobility", mobility}};
    const auto f = all.value(id.section(u':', 0, 0));
    if (!f) return false;
    static QHash<QString, QPointer<QDialog>> open;
    auto &d = open[id.section(u':', 0, 0)];
    if (!d) {
        static const QHash<QString, QString> pics{{"taskbar", "preferences-system"}, {"folders", "folder"}, {"icons", "user-desktop"}, {"bin", "user-trash"}, {"sound", "audio-volume-high"}, {"mouse", "input-mouse"}, {"keyboard", "input-keyboard"}, {"date", "preferences-system-time"}, {"region", "preferences-desktop-locale"}, {"startup", "preferences-system"}, {"mobility", "computer-laptop"}};
        d = f();
        d->setWindowIcon(look::icon(pics[id.section(u':', 0, 0)]));
    }
    if (id.contains(u':')) if (auto *t = d->findChild<QTabWidget *>()) t->setCurrentIndex(id.section(u':', 1).toInt());
    present(d, qPrintable(QStringLiteral("heptane-") + id.section(u':', 0, 0)));
    return true;
}
