#include "explorer.h"
#include "control.h"
#include <KIO/EmptyTrashJob>
#include <QtConcurrent>
#include <filesystem>
#include <sys/stat.h>
#include <unistd.h>

static QString tr(const char *s) { return Control::tr(s); }
namespace fs = std::filesystem;

class Pie : public QWidget {
public:
    explicit Pie(qreal used, const QString &name) : used(used), name(name) { setFixedHeight(104), grow.setDuration(420), grow.setStartValue(0.), grow.setEndValue(1.), grow.setEasingCurve(QEasingCurve::OutCubic), connect(&grow, &QVariantAnimation::valueChanged, this, [this] { update(); }), grow.start(); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal thick = 13;
        const QRectF top(width() / 2. - 66, 4, 132, 62);
        const QRgb blue[]{0xff5b8df0, 0xff1b3fd0, 0xff0b1f86}, pink[]{0xfff585f5, 0xffd62bd6, 0xff861186};
        const qreal span = 360 * used * grow.currentValue().toDouble();
        const QPointF c = top.center();
        p.setPen(Qt::NoPen), p.setBrush(QColor(0, 0, 0, 26));
        for (int i = 0; i < 6; ++i) p.drawEllipse(top.translated(2, thick + 5).adjusted(-i, -i, i, i));
        auto side = [&](qreal a, qreal b, const QRgb *k) {
            if (b <= a) return;
            QPainterPath s;
            s.arcMoveTo(top, a), s.arcTo(top, a, b - a);
            const QPointF e = s.currentPosition();
            s.lineTo(e + QPointF(0, thick)), s.arcTo(top.translated(0, thick), b, a - b), s.closeSubpath();
            QLinearGradient g(top.left(), 0, top.right(), 0);
            g.setColorAt(0, QColor(k[1])), g.setColorAt(.35, QColor(k[1]).lighter(118)), g.setColorAt(1, QColor(k[2]));
            p.setPen(Qt::NoPen), p.setBrush(g), p.drawPath(s);
        };
        const qreal cut = 180 + span;
        side(180, std::min(cut, 360.), blue), side(std::min(cut, 360.), 360, pink);
        auto face = [&](qreal a, qreal n, const QRgb *k) {
            QLinearGradient g(top.topLeft(), top.bottomRight());
            g.setColorAt(0, QColor(k[0])), g.setColorAt(1, QColor(k[1]));
            p.setBrush(g), p.setPen(QPen(QColor(255, 255, 255, 120), .8));
            if (n >= 359.9) return p.drawEllipse(top);
            QPainterPath s(c);
            s.arcTo(top, a, n), s.closeSubpath(), p.drawPath(s);
        };
        if (span < 359.9) face(cut, 360 - span, pink);
        if (span > .1) face(180, span, blue);
        QPainterPath clip;
        clip.addEllipse(top.adjusted(1, 1, -1, -1)), p.setClipPath(clip);
        p.fillRect(QRectF(top.left(), top.top(), top.width(), top.height() * .5), look::vertical(QRectF(top.left(), top.top(), top.width(), top.height() * .5), {{0, 0x88ffffff}, {1, 0x10ffffff}}));
        p.setClipping(false), p.setPen(palette().color(QPalette::Text)), p.setFont(look::font()), p.drawText(QRect(0, 86, width(), 18), Qt::AlignCenter, name);
    }

private:
    qreal used;
    QString name;
    QVariantAnimation grow;
};

class Swatch : public QWidget {
public:
    Swatch(QRgb a, QRgb b) : a(a), b(b) { setFixedSize(12, 12); }

protected:
    void paintEvent(QPaintEvent *) override { QPainter p(this); p.fillRect(rect(), QColor(0x404040)), p.fillRect(rect().adjusted(1, 1, -1, -1), look::vertical(rect(), {{0, a}, {1, b}})); }
    QRgb a, b;
};

static QString devices(const QString &path) { return QString::fromUtf8(QStorageInfo(path).device()); }

static void checkDisk(const Drive &v, QWidget *w) {
    look::Dialog d(tr("Check Disk %1").arg(v.title()), 380, w);
    d.head(tr("Heptane can't check the disk while it's in use")), d.say(tr("Do you want to check for hard disk errors the next time you start your computer?"));
    d.foot->addStretch(1);
    d.button(tr("Schedule disk check"), [&] { d.accept(); })->setDefault(true), d.button(tr("Cancel"), [&] { d.reject(); });
    if (d.exec() == QDialog::Accepted) admin({QStringLiteral("disk"), QStringLiteral("check"), devices(v.path)}, w, [=](int c, const QString &why) { if (c && c != 126) QMessageBox::critical(w, tr("Check Disk"), why); });
}

bool driveSheet(const QUrl &url) {
    Drive v;
    for (const auto &d : files::drives()) if (d.mounted && url.isLocalFile() && url.adjusted(QUrl::StripTrailingSlash).path() == (d.path == u"/" ? QStringLiteral("/") : QDir::cleanPath(d.path))) v = d;
    if (v.path.isEmpty() || v.size <= 0) return false;
    auto *d = new Property(tr("%1 Properties").arg(v.title()), {368, 470});
    d->setWindowIcon(look::icon(v.icon()));
    auto *t = d->tab(tr("General"));
    auto line = [&] { auto *f = new QFrame; f->setFrameShape(QFrame::HLine), f->setStyleSheet(QStringLiteral("color:#d0d0d0")), t->addWidget(f); };
    auto *h = new QHBoxLayout;
    auto *pic = new QLabel;
    pic->setPixmap(look::pixmap(look::icon(v.icon()), 32, d)), pic->setFixedWidth(70);
    const bool own = v.path == u"/";
    auto *name = new QLineEdit(own ? QString() : v.label);
    name->setPlaceholderText(own ? tr("Local Disk") : QString()), name->setReadOnly(true);
    h->addWidget(pic), h->addWidget(name), t->addLayout(h), line();
    auto *g = new QGridLayout;
    g->setColumnMinimumWidth(0, 22), g->setColumnMinimumWidth(1, 78), g->setColumnStretch(2, 1), g->setVerticalSpacing(7);
    const QString kind = v.kind == Drive::Removable ? tr("Removable Disk") : v.kind == Drive::Optical ? tr("CD Drive") : v.kind == Drive::Net ? tr("Network Drive") : tr("Local Disk");
    QString type = QString::fromUtf8(QStorageInfo(v.path).fileSystemType());
    static const QHash<QString, QString> names{{"vfat", "FAT32"}, {"ntfs3", "NTFS"}, {"ntfs", "NTFS"}, {"fuseblk", "NTFS"}, {"exfat", "exFAT"}, {"iso9660", "CDFS"}, {"udf", "UDF"}};
    type = names.value(type, type == u"ext4" ? QStringLiteral("Ext4") : type);
    g->addWidget(new QLabel(tr("Type:")), 0, 0, 1, 2), g->addWidget(new QLabel(kind), 0, 2, 1, 2), g->addWidget(new QLabel(tr("File system:")), 1, 0, 1, 2), g->addWidget(new QLabel(type), 1, 2, 1, 2);
    t->addLayout(g), line();
    auto *n = new QGridLayout;
    n->setColumnMinimumWidth(0, 22), n->setColumnMinimumWidth(1, 78), n->setColumnStretch(2, 1), n->setColumnMinimumWidth(3, 76), n->setVerticalSpacing(7);
    auto row = [&](int r, QWidget *s, const QString &k, qint64 b) {
        auto *a = new QLabel(tr("%1 bytes").arg(QLocale().toString(b))), *c = new QLabel(files::bytes(b));
        a->setAlignment(Qt::AlignRight), c->setAlignment(Qt::AlignRight);
        if (s) n->addWidget(s, r, 0, Qt::AlignCenter);
        n->addWidget(new QLabel(k), r, s ? 1 : 0, 1, s ? 1 : 2), n->addWidget(a, r, 2), n->addWidget(c, r, 3);
    };
    row(0, new Swatch(0xff6f9cf5, 0xff1b3fd0), tr("Used space:"), v.size - v.free), row(1, new Swatch(0xfff58af5, 0xffd62bd6), tr("Free space:"), v.free);
    t->addLayout(n), line();
    auto *m = new QGridLayout;
    m->setColumnMinimumWidth(0, 22), m->setColumnMinimumWidth(1, 78), m->setColumnStretch(2, 1), m->setColumnMinimumWidth(3, 76);
    n = m, row(0, nullptr, tr("Capacity:"), v.size), t->addLayout(m);
    t->addWidget(new Pie(qreal(v.size - v.free) / v.size, tr("Drive %1:").arg(v.letter)));
    if (own) {
        auto *b = new QPushButton(tr("&Disk Cleanup"));
        QObject::connect(b, &QPushButton::clicked, d, [] { control(QStringLiteral("cleanup")); });
        auto *r = new QHBoxLayout;
        r->addStretch(), r->addWidget(b), t->addLayout(r);
    }
    t->addStretch();

    if (v.kind != Drive::Optical && v.kind != Drive::Net) {
        auto *k = d->tab(tr("Tools"));
        auto tool = [&](const QString &head, const char *icon, const QString &text, const QString &press, std::function<void()> go) {
            auto *b = new QGroupBox(head);
            auto *q = new QGridLayout(b);
            auto *i = new QLabel, *s = new QLabel(text);
            i->setPixmap(look::pixmap(look::icon(QLatin1String(icon)), 32, d)), s->setWordWrap(true);
            auto *a = new QPushButton(press);
            QObject::connect(a, &QPushButton::clicked, d, go);
            q->addWidget(i, 0, 0, Qt::AlignTop), q->addWidget(s, 0, 1), q->addWidget(a, 1, 1, Qt::AlignRight), q->setColumnStretch(1, 1), q->setColumnMinimumWidth(0, 44);
            k->addWidget(b);
        };
        tool(tr("Error-checking"), "drive-harddisk", tr("This option will check the drive for errors."), tr("&Check now..."), [=] { checkDisk(v, d); });
        tool(tr("Defragmentation"), "heptane-cleanup", tr("This option will defragment files on the drive."), tr("&Defragment now..."), [] { control(QStringLiteral("defrag")); });
        k->addStretch();
    }
    d->show();
    return true;
}

struct Junk { QString id, name, text; QStringList at; bool on = false, system = false; qint64 size = 0; int days = 0; };

static qint64 weigh(const Junk &j, std::atomic_bool *stop, bool wipe = false) {
    qint64 all = 0;
    const auto now = fs::file_time_type::clock::now();
    const uid_t me = getuid();
    for (const auto &root : j.at) {
        std::error_code e;
        std::vector<fs::path> dirs;
        for (fs::recursive_directory_iterator i(QFile::encodeName(root).toStdString(), fs::directory_options::skip_permission_denied, e), end; !e && i != end && !*stop; i.increment(e)) {
            struct stat s;
            if (lstat(i->path().c_str(), &s)) continue;
            if (!j.system && s.st_uid != me) { if (S_ISDIR(s.st_mode)) i.disable_recursion_pending(); continue; }
            if (S_ISDIR(s.st_mode)) { dirs.push_back(i->path()); continue; }
            if (!S_ISREG(s.st_mode)) continue;
            std::error_code x;
            if (j.days && now - fs::last_write_time(i->path(), x) < std::chrono::hours(24 * j.days)) continue;
            if (!wipe || !unlink(i->path().c_str())) all += qint64(s.st_blocks) * 512;
        }
        if (wipe) for (auto i = dirs.rbegin(); i != dirs.rend(); ++i) rmdir(i->c_str());
    }
    return all;
}

static QList<Junk> junk(bool system) {
    const QString home = QDir::homePath(), cache = home + QStringLiteral("/.cache");
    QList<Junk> l{{"net", tr("Temporary Internet Files"), tr("The Temporary Internet Files folder contains webpages stored on your hard disk for quick viewing. Your personalized settings for webpages will be left intact."), {cache + "/mozilla", cache + "/thunderbird"}, true},
                  {"bin", tr("Recycle Bin"), tr("The Recycle Bin contains files you have deleted from your computer. These files are not permanently removed until you empty the Recycle Bin."), {home + "/.local/share/Trash/files"}},
                  {"temp", tr("Temporary files"), tr("Programs sometimes store temporary information in a TEMP folder. Before a program closes, it usually deletes this information. You can safely delete temporary files that have not been modified in over a week."), {"/tmp", "/var/tmp"}, false, false, 0, 7},
                  {"thumbs", tr("Thumbnails"), tr("Heptane keeps a copy of all of your picture, video, and document thumbnails so they can be displayed quickly when you open a folder. If you delete these thumbnails, they will be automatically recreated as needed."), {cache + "/thumbnails"}, true}};
    if (system) l << Junk{"updates", tr("Heptane Update Cleanup"), tr("Heptane keeps copies of all installed updates. Copies that are no longer needed can be deleted."), {"/var/cache/apt/archives"}, true, true}
                  << Junk{"reports", tr("System error memory dump files"), tr("Remove system error memory dump files."), {"/var/crash", "/var/lib/systemd/coredump"}, true, true}
                  << Junk{"logs", tr("Old log files"), tr("Files created by Heptane that keep a record of past activity."), {"/var/log/journal"}, false, true};
    return l;
}

static bool measure(QList<Junk> *l, QWidget *w) {
    look::Dialog d(tr("Disk Cleanup"), 380, w);
    d.say(tr("Disk Cleanup is calculating how much space you will be able to free on (C:). This may take a few minutes to complete."))->setWordWrap(true);
    auto *bar = new QProgressBar;
    bar->setRange(0, int(l->size())), bar->setTextVisible(false), d.body->addWidget(bar);
    auto *now = d.say(tr("Scanning:"));
    d.foot->addStretch(1), d.button(tr("Cancel"), [&d] { d.reject(); });
    auto stop = std::make_shared<std::atomic_bool>(false);
    int at = 0;
    std::function<void()> next = [&] {
        if (at == l->size()) return d.accept();
        now->setText(tr("Scanning:  %1").arg((*l)[at].name));
        QtConcurrent::run([j = (*l)[at], stop] { return weigh(j, stop.get()); }).then(&d, [&](qint64 n) { (*l)[at++].size = n, bar->setValue(at), next(); });
    };
    QTimer::singleShot(120, &d, [&] { next(); });
    const bool ok = d.exec() == QDialog::Accepted;
    *stop = !ok;
    return ok;
}

QDialog *cleanup() {
    auto *d = new Property(tr("Disk Cleanup for (C:)"), {368, 470});
    auto all = std::make_shared<QList<Junk>>(junk(false));
    auto *t = d->tab(tr("Disk Cleanup"));
    auto *h = new QHBoxLayout;
    auto *pic = new QLabel, *say = new QLabel, *sum = new QLabel, *text = new QLabel;
    pic->setPixmap(look::pixmap(look::icon(QStringLiteral("heptane-cleanup")), 32, d)), say->setWordWrap(true);
    h->addWidget(pic, 0, Qt::AlignTop), h->addSpacing(8), h->addWidget(say, 1), t->addLayout(h);
    auto *list = new QTreeWidget;
    auto *cap = new QLabel(tr("&Files to delete:"));
    cap->setBuddy(list), t->addWidget(cap);
    list->setHeaderHidden(true), list->setRootIsDecorated(false), list->setColumnCount(2), list->setFixedHeight(112), list->setIndentation(0);
    list->header()->setStretchLastSection(false), list->header()->setSectionResizeMode(0, QHeaderView::Stretch), list->header()->setSectionResizeMode(1, QHeaderView::Fixed), list->setColumnWidth(1, 78);
    t->addWidget(list);
    auto *s = new QHBoxLayout;
    s->addWidget(new QLabel(tr("Total amount of disk space you gain:"))), s->addStretch(), s->addWidget(sum), t->addLayout(s);
    auto *b = new QGroupBox(tr("Description"));
    auto *q = new QVBoxLayout(b);
    text->setWordWrap(true), text->setAlignment(Qt::AlignTop | Qt::AlignLeft), q->addWidget(text, 1), t->addWidget(b, 1);
    auto *f = new QHBoxLayout;
    auto *sys = new QPushButton(look::icon(QStringLiteral("security-high")), tr("Clean up &system files")), *view = new QPushButton(tr("&View Files"));
    f->addWidget(sys), f->addStretch(), f->addWidget(view), q->addLayout(f);
    d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Apply)->hide();
    auto count = [=] { qint64 n = 0; for (int i = 0; i < list->topLevelItemCount(); ++i) if (list->topLevelItem(i)->checkState(0) == Qt::Checked) n += (*all)[i].size; sum->setText(files::bytes(n)); };
    auto fill = [=] {
        const QSignalBlocker hush(list);
        list->clear();
        qint64 most = 0;
        for (const auto &j : *all) {
            auto *i = new QTreeWidgetItem(list, {j.name, files::bytes(j.size)});
            i->setCheckState(0, j.on ? Qt::Checked : Qt::Unchecked), i->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter), i->setIcon(0, look::icon(j.id == u"bin" ? QStringLiteral("user-trash") : j.system ? QStringLiteral("system-software-update") : QStringLiteral("text-x-generic")));
            most += j.size;
        }
        say->setText(tr("You can use Disk Cleanup to free up to %1 of disk space on (C:).").arg(files::bytes(most)));
        list->setCurrentItem(list->topLevelItem(0)), text->setText((*all)[0].text), count();
    };
    QObject::connect(list, &QTreeWidget::currentItemChanged, d, [=](QTreeWidgetItem *i) { if (!i) return; const auto &j = (*all)[list->indexOfTopLevelItem(i)]; text->setText(j.text), view->setVisible(j.id != u"thumbs" && !j.system); });
    QObject::connect(list, &QTreeWidget::itemChanged, d, [=](QTreeWidgetItem *i) { (*all)[list->indexOfTopLevelItem(i)].on = i->checkState(0) == Qt::Checked, count(); });
    QObject::connect(view, &QPushButton::clicked, d, [=] { const auto &j = (*all)[std::max(0, list->indexOfTopLevelItem(list->currentItem()))]; explore(j.id == u"bin" ? QUrl(QStringLiteral("trash:/")) : QUrl::fromLocalFile(j.at[0])); });
    QObject::connect(sys, &QPushButton::clicked, d, [=] { auto l = junk(true); if (!measure(&l, d)) return; *all = l, sys->hide(), fill(); });
    d->apply = [=] {
        QStringList system;
        QList<Junk> own;
        bool bin = false;
        for (const auto &j : std::as_const(*all)) if (j.on && j.size > 0) j.system ? void(system << j.id) : j.id == u"bin" ? void(bin = true) : void(own << j);
        if (system.isEmpty() && own.isEmpty() && !bin) return;
        if (look::ask(d, tr("Disk Cleanup"), tr("Are you sure you want to permanently delete these files?"), {{tr("Delete Files"), QMessageBox::Yes}, {tr("Cancel"), QMessageBox::Cancel}}) != QMessageBox::Yes) return;
        if (bin) KIO::emptyTrash();
        if (!system.isEmpty()) admin(QStringList{QStringLiteral("disk"), QStringLiteral("clean")} + system, nullptr);
        if (own.isEmpty()) return;
        auto *w = new look::Dialog(tr("Disk Cleanup"), 380);
        w->setAttribute(Qt::WA_DeleteOnClose);
        w->say(tr("The Disk Cleanup utility is cleaning up unnecessary files on your machine."))->setWordWrap(true);
        auto *bar = new QProgressBar;
        bar->setRange(0, 0), bar->setTextVisible(false), w->body->addWidget(bar);
        auto stop = std::make_shared<std::atomic_bool>(false);
        w->foot->addStretch(1), w->button(tr("Cancel"), [=] { *stop = true; });
        w->show();
        QtConcurrent::run([own, stop] { for (const auto &j : own) weigh(j, stop.get(), true); }).then(w, [w] { QTimer::singleShot(700, w, &QWidget::close); });
    };
    if (!measure(all.get(), nullptr)) QTimer::singleShot(0, d, &QDialog::reject);
    fill();
    return d;
}

QDialog *defrag() {
    auto *d = new look::Dialog(tr("Disk Defragmenter"), 560);
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->head(tr("Disk Defragmenter consolidates fragmented files on your computer's hard disk to improve system performance."))->setWordWrap(true);
    d->body->addSpacing(4), d->body->addWidget(section(tr("Schedule:")));
    auto *on = new QLabel;
    d->body->addWidget(on);
    auto state = [=] {
        QProcess p;
        p.start(QStringLiteral("systemctl"), {QStringLiteral("is-enabled"), QStringLiteral("fstrim.timer")}), p.waitForFinished(2000);
        const bool yes = p.readAllStandardOutput().trimmed() == "enabled";
        on->setText(yes ? tr("Scheduled defragmentation is turned on\nRun at 12:00 AM every Monday") : tr("Scheduled defragmentation is turned off"));
        return yes;
    };
    d->body->addWidget(section(tr("Current status:")));
    auto *list = new QTreeWidget;
    list->setHeaderLabels({tr("Disk"), tr("Last Run"), tr("Progress")}), list->setRootIsDecorated(false), list->setFixedSize(520, 110);
    list->setColumnWidth(0, 170), list->setColumnWidth(1, 190);
    auto g = settings("Defrag");
    QList<Drive> all;
    for (const auto &v : files::drives()) if (v.mounted && v.kind == Drive::Fixed) all << v;
    for (const auto &v : std::as_const(all)) (new QTreeWidgetItem(list, {v.title(), g.readEntry(v.path, tr("Never run")), QString()}))->setIcon(0, look::icon(v.icon()));
    list->setCurrentItem(list->topLevelItem(0)), d->body->addWidget(list);
    d->foot->addStretch(1);
    auto *set = d->button(tr("Turn &schedule off"));
    auto *go = d->button(tr("&Defragment disk"));
    d->button(tr("&Close"), [d] { d->accept(); });
    go->setDefault(true);
    go->setIcon(look::icon(QStringLiteral("security-high"))), set->setIcon(look::icon(QStringLiteral("security-high")));
    auto shown = [=] { set->setText(state() ? tr("Turn &schedule off") : tr("Turn &schedule on")); };
    shown();
    QObject::connect(set, &QPushButton::clicked, d, [=] { admin({QStringLiteral("disk"), QStringLiteral("schedule"), state() ? QStringLiteral("off") : QStringLiteral("on")}, d, [=](int, const QString &) { shown(); }); });
    QObject::connect(go, &QPushButton::clicked, d, [=]() mutable {
        auto *i = list->currentItem();
        const Drive v = all[std::max(0, list->indexOfTopLevelItem(i))];
        if (auto *p = d->findChild<QProcess *>()) return void(p->write("stop\n"));
        auto *p = new QProcess(d);
        go->setText(tr("&Stop operation")), i->setText(2, tr("Analyzing..."));
        QObject::connect(p, &QProcess::readyReadStandardOutput, d, [=] {
            static const QRegularExpression at(QStringLiteral("(\\d+)/(\\d+)"));
            const auto l = p->readAllStandardOutput().trimmed().split('\n');
            if (const auto m = at.match(QString::fromLatin1(l.last())); m.hasMatch()) i->setText(2, tr("%1% defragmented").arg(int(100 * m.captured(1).toLongLong() / std::max(1ll, m.captured(2).toLongLong()))));
        });
        p->start(QStringLiteral("pkexec"), {QStringLiteral("/usr/lib/heptane/admin"), QStringLiteral("disk"), QStringLiteral("optimize"), devices(v.path), v.path});
        QObject::connect(p, &QProcess::finished, d, [=](int c) mutable {
            const QString why = QString::fromUtf8(p->readAllStandardError());
            p->setParent(nullptr), p->deleteLater();
            go->setText(tr("&Defragment disk")), i->setText(2, {});
            if (c == 3) return;
            if (c) return void(c == 126 ? void() : void(QMessageBox::critical(d, tr("Disk Defragmenter"), why)));
            const QString t = QLocale().toString(QDateTime::currentDateTime(), QLocale::ShortFormat);
            i->setText(1, t), i->setText(2, tr("OK")), g.writeEntry(v.path, t), g.sync();
        });
    });
    return d;
}
