#include "files.h"
#include <KApplicationTrader>
#include <KDesktopFile>
#include <KIO/CopyJob>
#include <KIO/DeleteOrTrashJob>
#include <KIO/DirectorySizeJob>
#include <KIO/EmptyTrashJob>
#include <KIO/FileUndoManager>
#include <KIO/JobTracker>
#include <KIO/JobUiDelegate>
#include <KIO/JobUiDelegateFactory>
#include <KIO/MkdirJob>
#include <KIO/OpenWithHandlerInterface>
#include <KIO/PasteJob>
#include <KIO/RestoreJob>
#include <KIO/SimpleJob>
#include <KIO/WidgetsAskUserActionHandler>
#include <KJobTrackerInterface>
#include <KUrlMimeData>
#include <Solid/Block>
#include <Solid/Device>
#include <Solid/DeviceNotifier>
#include <Solid/OpticalDrive>
#include <Solid/StorageAccess>
#include <Solid/StorageDrive>
#include <Solid/StorageVolume>
#include <grp.h>
#include <pwd.h>
#include <sys/stat.h>

static QString tr(const char *s) { return QCoreApplication::translate("Files", s); }

static QLabel *heading(const QString &text, qreal pt = 12) {
    auto *l = new QLabel(text);
    l->setFont(look::font(pt));
    l->setWordWrap(true);
    l->setStyleSheet(QStringLiteral("color:#003399"));
    return l;
}

QPushButton *commandLink(const QString &title, const QString &text, const QIcon &icon) {
    auto *b = new QCommandLinkButton(title, text);
    b->setIcon(icon.isNull() ? look::icon(QStringLiteral("go-next")) : icon);
    return b;
}

QString Drive::title() const {
    const QString name = !label.isEmpty() ? label : kind == Optical ? tr("DVD Drive") : kind == Removable ? tr("Removable Disk") : tr("Local Disk");
    return QStringLiteral("%1 (%2:)").arg(name).arg(letter);
}

QString Drive::icon() const {
    return kind == Optical ? QStringLiteral("media-optical") : kind == Removable ? QStringLiteral("drive-removable-media") : letter == u'C' ? QStringLiteral("drive-harddisk-system") : QStringLiteral("drive-harddisk");
}

namespace files {

static QList<Drive> scanned;
static bool stale = true;

QList<Drive> drives() {
    if (stale) {
        stale = false;
        scanned.clear();
        const QStorageInfo root = QStorageInfo::root();
        scanned << Drive{Drive::Fixed, u'C', {}, QStringLiteral("/"), {}, 0, 0, true};
        char16_t next = u'D';
        for (const auto &d : Solid::Device::listFromType(Solid::DeviceInterface::StorageVolume)) {
            const auto *v = d.as<Solid::StorageVolume>();
            const auto *a = d.as<Solid::StorageAccess>();
            const auto *b = d.as<Solid::Block>();
            if (!v || !a || v->isIgnored() || v->usage() != Solid::StorageVolume::FileSystem) continue;
            if (b && (b->device().startsWith(QLatin1String("/dev/loop")) || b->device().toUtf8() == root.device())) continue;
            const QString at = a->filePath();
            if (at == u"/" || at.startsWith(u"/boot") || at == u"/cdrom") continue;
            Solid::Device up = d;
            while (up.isValid() && !up.is<Solid::StorageDrive>()) up = up.parent();
            const auto *s = up.as<Solid::StorageDrive>();
            const auto kind = up.is<Solid::OpticalDrive>() ? Drive::Optical : s && (s->isRemovable() || s->isHotpluggable()) ? Drive::Removable : Drive::Fixed;
            scanned << Drive{kind, QChar(next++), v->label(), at, d.udi(), qint64(v->size()), 0, a->isAccessible()};
        }
    }
    for (auto &d : scanned)
        if (d.mounted) {
            const QStorageInfo i(d.path);
            d.size = i.bytesTotal(), d.free = i.bytesAvailable();
        }
    return scanned;
}

void openDrive(const Drive &d, Then then) {
    if (d.mounted) return then(QUrl::fromLocalFile(d.path));
    const Solid::Device dev(d.udi);
    auto *a = const_cast<Solid::StorageAccess *>(dev.as<Solid::StorageAccess>());
    if (!a) return;
    auto *once = new QObject(qApp);
    QObject::connect(a, &Solid::StorageAccess::setupDone, once, [=](Solid::ErrorType e, const QVariant &why) {
        once->deleteLater();
        stale = true;
        if (e == Solid::NoError) then(QUrl::fromLocalFile(a->filePath()));
        else QMessageBox::critical(nullptr, d.title(), why.toString());
    });
    a->setup();
}

void eject(const Drive &d) {
    const Solid::Device dev(d.udi);
    if (auto *a = const_cast<Solid::StorageAccess *>(dev.as<Solid::StorageAccess>()); a && a->isAccessible()) {
        auto *once = new QObject(qApp);
        QObject::connect(a, &Solid::StorageAccess::teardownDone, once, [=](Solid::ErrorType e, const QVariant &why) {
            once->deleteLater();
            stale = true;
            if (e == Solid::NoError) Notes::self()->Notify({}, 0, QStringLiteral("media-eject"), tr("Safe To Remove Hardware"), tr("The '%1' device can now be safely removed from the computer.").arg(d.title()), {}, {}, 0);
            else QMessageBox::critical(nullptr, tr("Problem Ejecting Device"), why.toString());
        });
        a->teardown();
    } else if (dev.parent().is<Solid::OpticalDrive>()) const_cast<Solid::OpticalDrive *>(dev.parent().as<Solid::OpticalDrive>())->eject();
}

QString type(const KFileItem &i) {
    if (i.isDir()) return tr("File folder");
    if (i.isDesktopFile()) return tr("Shortcut");
    QString s = i.mimeComment();
    if (i.mimetype() == u"application/octet-stream" || s.isEmpty()) {
        const QString ext = QFileInfo(i.name()).suffix().toUpper();
        return ext.isEmpty() ? tr("File") : tr("%1 File").arg(ext);
    }
    if (i.mimetype() == u"text/plain") return tr("Text Document");
    s[0] = s[0].toUpper();
    return s;
}

QString bytes(qint64 n) {
    if (n < 1024) return tr("%1 bytes").arg(n);
    qreal v = n;
    int u = 0;
    while (v >= 1000 && u < 5) v /= 1024, ++u;
    static const char *names[] = {"bytes", "KB", "MB", "GB", "TB", "PB"};
    return QStringLiteral("%1 %2").arg(QLocale().toString(v, 'f', v < 10 ? 2 : v < 100 ? 1 : 0), QLatin1String(names[u]));
}

QString kilobytes(qint64 n) { return tr("%1 KB").arg(QLocale().toString((n + 1023) / 1024)); }

static const QHash<QString, const char *> &places() {
    static const QHash<QString, const char *> h{{"computer", "Computer"}, {"libraries", "Libraries"}, {"games", "Games"}, {"trash", "Recycle Bin"}, {"network", "Network"}, {"smb", "Network"}, {"control", "Control Panel"}};
    return h;
}

QString shown(const QUrl &u) {
    if (!u.isLocalFile()) {
        if (const auto *n = places().value(u.scheme()); n && u.path().size() < 2) return tr(n);
        if (u.scheme() == u"smb") return QStringLiteral("\\\\") + u.host() + u.path().replace(u'/', u'\\');
        return u.toDisplayString(QUrl::PreferLocalFile);
    }
    QString p = QDir::cleanPath(u.toLocalFile());
    for (const auto &d : drives())
        if (d.letter != u'C' && d.mounted && (p == d.path || p.startsWith(d.path + u'/'))) return QString(d.letter) + QStringLiteral(":\\") + p.mid(d.path.size() + 1).replace(u'/', u'\\');
    if (p == u"/home" || p.startsWith(QLatin1String("/home/"))) p = QStringLiteral("/Users") + p.mid(5);
    return QStringLiteral("C:") + p.replace(u'/', u'\\');
}

QUrl parse(const QString &text, const QUrl &base) {
    QString s = text.trimmed();
    if (s.size() > 1 && s.startsWith(u'"') && s.endsWith(u'"')) s = s.mid(1, s.size() - 2);
    for (auto it = places().begin(); it != places().end(); ++it) if (s.compare(tr(it.value()), Qt::CaseInsensitive) == 0) return QUrl(it.key() + QStringLiteral(":/"));
    static const QRegularExpression var(QStringLiteral("%([A-Za-z]+)%"));
    for (auto m = var.match(s); m.hasMatch(); m = var.match(s)) {
        const QString v = m.captured(1).toUpper();
        s.replace(m.capturedStart(), m.capturedLength(), v == u"USERPROFILE" ? QDir::homePath() : v == u"APPDATA" ? QDir::homePath() + "/.config" : v == u"TEMP" ? QDir::tempPath() : v == u"WINDIR" ? QStringLiteral("/usr") : QString());
    }
    if (s.startsWith(QLatin1String("\\\\"))) return QUrl(QStringLiteral("smb:") + s.replace(u'\\', u'/'));
    if (s.size() > 1 && s[1] == u':' && s[0].isLetter() && (s.size() == 2 || s[2] == u'\\' || s[2] == u'/')) {
        QString rest = s.mid(2).replace(u'\\', u'/');
        const QChar l = s[0].toUpper();
        if (l == u'C') {
            if (rest.startsWith(QLatin1String("/users"), Qt::CaseInsensitive)) rest = QStringLiteral("/home") + rest.mid(6);
            return QUrl::fromLocalFile(rest.isEmpty() ? QStringLiteral("/") : rest);
        }
        for (const auto &d : drives()) if (d.letter == l && d.mounted) return QUrl::fromLocalFile(d.path + rest);
        return {};
    }
    s.replace(QStringLiteral("\\"), QStringLiteral("/"));
    if (s == u"~" || s.startsWith(u"~/")) s = QDir::homePath() + s.mid(1);
    return QUrl::fromUserInput(s, base.isLocalFile() ? base.toLocalFile() : QDir::homePath(), QUrl::AssumeLocalFile);
}

QString label(const QUrl &u) {
    if (!u.isLocalFile()) {
        if (const auto *n = places().value(u.scheme()); n && u.path().size() < 2 && u.host().isEmpty()) return tr(n);
        if (u.scheme() == u"control") return controlTitle(u.fileName());
        return u.fileName().isEmpty() ? u.host() : u.fileName();
    }
    const QString p = QDir::cleanPath(u.toLocalFile());
    for (const auto &d : drives()) if (d.mounted && p == d.path) return d.title();
    if (p == QDir::homePath()) return userName();
    if (p == u"/home") return tr("Users");
    if (QFile::exists(p + "/.directory"))
        if (const QString n = KDesktopFile(p + "/.directory").readName(); !n.isEmpty()) return n;
    return QFileInfo(p).fileName();
}

QIcon iconFor(const QUrl &u) {
    if (!u.isLocalFile()) {
        static const QHash<QString, QString> h{{"computer", "computer"}, {"libraries", "library"}, {"games", "applications-games"}, {"trash", "user-trash"}, {"network", "network-workgroup"}, {"smb", "network-server"}, {"control", "preferences-system"}};
        return look::icon(h.value(u.scheme(), QStringLiteral("folder")));
    }
    const QString p = QDir::cleanPath(u.toLocalFile());
    for (const auto &d : drives()) if (d.mounted && p == d.path) return look::icon(d.icon());
    if (p == QDir::homePath()) return look::icon(QStringLiteral("user-home"));
    static const QHash<QStandardPaths::StandardLocation, QString> s{{QStandardPaths::DesktopLocation, "user-desktop"}, {QStandardPaths::DocumentsLocation, "folder-documents"}, {QStandardPaths::MusicLocation, "folder-music"},
                                                                    {QStandardPaths::PicturesLocation, "folder-pictures"}, {QStandardPaths::MoviesLocation, "folder-videos"}, {QStandardPaths::DownloadLocation, "folder-downloads"}};
    for (auto it = s.begin(); it != s.end(); ++it) if (QStandardPaths::writableLocation(it.key()) == p) return look::icon(it.value());
    return look::icon(QStringLiteral("folder"));
}

QList<QUrl> crumbs(const QUrl &u) {
    QList<QUrl> l;
    if (!u.isLocalFile()) {
        l << QUrl(u.scheme() + QStringLiteral(":/"));
        if (u.scheme() == u"control") {
            if (const QString p = controlParent(u.fileName()); !p.isEmpty()) l << QUrl(QStringLiteral("control:/") + p);
            if (u.path().size() > 1) l << u;
            return l;
        }
        QString at;
        if (!u.host().isEmpty()) l << QUrl(QStringLiteral("%1://%2").arg(u.scheme(), u.host()));
        for (const auto &s : u.path().split(u'/', Qt::SkipEmptyParts)) {
            at += u'/' + s;
            QUrl x = u;
            x.setPath(at);
            l << x;
        }
        return l;
    }
    const QString p = QDir::cleanPath(u.toLocalFile());
    QString stop = QStringLiteral("/");
    for (const auto &d : drives()) if (d.mounted && d.letter != u'C' && (p == d.path || p.startsWith(d.path + u'/'))) stop = d.path;
    if (stop == u"/" && (p == QDir::homePath() || p.startsWith(QDir::homePath() + u'/'))) stop = QDir::homePath();
    QString at = p;
    while (at != stop && at != u"/") l.prepend(QUrl::fromLocalFile(at)), at = QFileInfo(at).path();
    l.prepend(QUrl::fromLocalFile(stop));
    if (stop != QDir::homePath()) l.prepend(QUrl(QStringLiteral("computer:/")));
    return l;
}

bool archive(const KFileItem &i) {
    static const QStringList l{"application/zip", "application/x-7z-compressed", "application/x-rar", "application/vnd.rar", "application/x-tar", "application/x-compressed-tar", "application/x-xz-compressed-tar",
                               "application/x-bzip-compressed-tar", "application/x-zstd-compressed-tar", "application/x-cd-image", "application/vnd.efi.iso"};
    return l.contains(i.mimetype());
}

class Progress : public QDialog {
public:
    explicit Progress(KJob *j) : job(j) {
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowTitle(tr("Preparing..."));
        setWindowIcon(look::icon(QStringLiteral("edit-copy")));
        setFixedWidth(450);
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        auto *top = new QWidget;
        top->setAutoFillBackground(true);
        auto pal = top->palette();
        pal.setColor(QPalette::Window, Qt::white);
        top->setPalette(pal);
        auto *t = new QVBoxLayout(top);
        t->setContentsMargins(22, 14, 22, 16);
        head = heading(tr("Preparing..."));
        where = new QLabel;
        details = new QLabel;
        left = new QLabel(tr("Calculating time remaining..."));
        bar = new QProgressBar;
        bar->setTextVisible(false);
        bar->setRange(0, 0);
        bar->setFixedHeight(16);
        for (QWidget *w : std::initializer_list<QWidget *>{head, where, details, left, bar}) t->addWidget(w), t->setSpacing(6);
        details->hide();
        v->addWidget(top);
        auto *foot = new QHBoxLayout;
        foot->setContentsMargins(14, 9, 14, 9);
        auto *more = new QToolButton;
        more->setAutoRaise(true);
        more->setText(tr("More details"));
        connect(more, &QToolButton::clicked, this, [=, this] { details->setVisible(!details->isVisible()); more->setText(details->isVisible() ? tr("Fewer details") : tr("More details")); adjustSize(); });
        auto *stop = new QPushButton(tr("Cancel"));
        connect(stop, &QPushButton::clicked, this, [this] { if (job) job->kill(KJob::EmitResult); });
        foot->addWidget(more), foot->addStretch(), foot->addWidget(stop);
        v->addLayout(foot);

        connect(job, &KJob::description, this, [this](KJob *, const QString &title, const QPair<QString, QString> &a, const QPair<QString, QString> &b) { verb = title, from = QUrl(a.second), to = QUrl(b.second); refresh(); });
        connect(job, &KJob::totalAmountChanged, this, [this] { refresh(); });
        connect(job, &KJob::processedAmountChanged, this, [this] { refresh(); });
        connect(job, &KJob::percentChanged, this, [this](KJob *, unsigned long p) { bar->setRange(0, 100); bar->setValue(int(p)); setWindowTitle(tr("%1% complete").arg(p)); });
        connect(job, &KJob::speed, this, [this](KJob *, unsigned long s) { speed = s; refresh(); });
        connect(job, &KJob::finished, this, &QWidget::close);
        QTimer::singleShot(700, this, [this] { if (job && !job->isSuspended()) show(); });
    }

protected:
    void closeEvent(QCloseEvent *e) override {
        if (job) job->kill(KJob::EmitResult);
        QDialog::closeEvent(e);
    }

private:
    void refresh() {
        if (!isVisible() && clock.isValid() && clock.elapsed() < 100) return;
        clock.start();
        const qint64 size = job->totalAmount(KJob::Bytes), done = job->processedAmount(KJob::Bytes);
        const qint64 n = std::max<qint64>(job->totalAmount(KJob::Files), 1) + job->totalAmount(KJob::Directories);
        const QString what = verb.contains(QLatin1String("elet")) ? tr("Deleting") : verb.contains(QLatin1String("ov")) ? tr("Moving") : tr("Copying");
        head->setText(n == 1 ? tr("%1 1 item (%2)").arg(what, bytes(size)) : tr("%1 %2 items (%3)").arg(what).arg(n).arg(bytes(size)));
        const auto name = [](const QUrl &u) { return QStringLiteral("<b>%1</b>").arg(label(u.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash)).toHtmlEscaped()); };
        if (!from.isEmpty()) where->setText(to.isEmpty() ? tr("from %1").arg(name(from)) : tr("from %1 to %2").arg(name(from), name(to)));
        details->setText(tr("Name: %1\nItems remaining: %2 (%3)\nSpeed: %4/second").arg(from.fileName()).arg(n - job->processedAmount(KJob::Files) - job->processedAmount(KJob::Directories)).arg(bytes(size - done), bytes(speed)));
        if (speed > 0 && size > 0) {
            const qint64 s = (size - done) / speed;
            left->setText(s < 5 ? tr("About 5 seconds remaining") : s < 60 ? tr("About %1 seconds remaining").arg((s + 4) / 5 * 5) : s < 120 ? tr("About 1 minute remaining") : s < 7200 ? tr("About %1 minutes remaining").arg(s / 60) : tr("About %1 hours remaining").arg(s / 3600));
        }
    }
    QPointer<KJob> job;
    QLabel *head, *where, *details, *left;
    QProgressBar *bar;
    QString verb;
    QUrl from, to;
    qint64 speed = 0;
    QElapsedTimer clock;
};

class Tracker : public KJobTrackerInterface {
public:
    void registerJob(KJob *job) override { new Progress(job); }
    void unregisterJob(KJob *) override {}
};

static QLabel *card(const KFileItem &i, const QString &extra = {}) {
    auto *l = new QLabel(QStringLiteral("<b>%1</b><br>%2%3%4").arg(i.name().toHtmlEscaped(), type(i).toHtmlEscaped(), i.isDir() ? QString() : tr("<br>Size: %1").arg(bytes(qint64(i.size()))), tr("<br>Date modified: %1").arg(brief(i.time(KFileItem::ModificationTime)))) + extra);
    return l;
}

static QUrl suggested(const QUrl &dest) {
    const QFileInfo i(dest.path());
    QUrl u = dest;
    for (int n = 2; n == 2 || QFileInfo::exists(u.path()); ++n) u.setPath(i.path() + u'/' + i.completeBaseName() + QStringLiteral(" (%1)").arg(n) + (i.suffix().isEmpty() ? QString() : u'.' + i.suffix()));
    return u;
}

class Ask : public KIO::WidgetsAskUserActionHandler {
public:
    using WidgetsAskUserActionHandler::WidgetsAskUserActionHandler;
    void askUserRename(KJob *job, const QString &title, const QUrl &src, const QUrl &dest, KIO::RenameDialog_Options o, KIO::filesize_t, KIO::filesize_t, const QDateTime &, const QDateTime &, const QDateTime &, const QDateTime &) override {
        const bool dir = o & KIO::RenameDialog_DestIsDirectory, move = job && title.contains(QLatin1String("ov"));
        if (src == dest) {
            QUrl u = dest;
            const QString folder = dest.adjusted(QUrl::RemoveFilename).toLocalFile(), stem = dir ? dest.fileName() : QFileInfo(dest.fileName()).completeBaseName(), ext = dir ? QString() : QFileInfo(dest.fileName()).suffix();
            QString name;
            int n = 1;
            do name = stem + (n == 1 ? tr(" - Copy") : tr(" - Copy (%1)").arg(n)) + (ext.isEmpty() ? QString() : u'.' + ext), ++n;
            while (QFile::exists(folder + name));
            u.setPath(folder + name);
            QMetaObject::invokeMethod(this, [=, this] { Q_EMIT askUserRenameResult(KIO::Result_Rename, u, job); }, Qt::QueuedConnection);
            return;
        }
        auto *d = new QDialog(KJobWidgets_window(job));
        d->setAttribute(Qt::WA_DeleteOnClose);
        d->setWindowTitle(dir ? tr("Confirm Folder Replace") : move ? tr("Move File") : tr("Copy File"));
        d->setFixedWidth(500);
        auto *v = new QVBoxLayout(d);
        v->setContentsMargins(18, 14, 18, 14);
        v->addWidget(heading(dir ? tr("This destination already contains a folder named '%1'.").arg(dest.fileName()) : tr("There is already a file with the same name in this location.")));
        v->addWidget(new QLabel(dir ? tr("Do you still want to merge this folder with this one?") : tr("Click the file you want to keep")));
        auto *all = new QCheckBox(tr("Do this for all conflicts"));
        all->setVisible(o & KIO::RenameDialog_MultipleItems);
        auto answer = [=, this](KIO::RenameDialog_Result one, KIO::RenameDialog_Result many) { return [=, this] {
            Q_EMIT askUserRenameResult(all->isChecked() ? many : one, suggested(dest), job);
            d->setProperty("done", true);
            d->close();
        }; };
        const KFileItem a(src), b(dest);
        auto text = [](const KFileItem &i) { return QStringLiteral("%1\n%2\n%3").arg(i.name(), tr("Size: %1").arg(bytes(qint64(i.size()))), tr("Date modified: %1").arg(brief(i.time(KFileItem::ModificationTime)))); };
        auto add = [&](const QString &t, const QString &s, const QIcon &i, auto fn) {
            auto *l = commandLink(t, s, i);
            connect(l, &QPushButton::clicked, d, fn);
            v->addWidget(l);
        };
        add(dir ? tr("Yes") : move ? tr("Move and Replace") : tr("Copy and Replace"), dir ? QString() : tr("Replace the file in the destination folder with the file you are %1:").arg(move ? tr("moving") : tr("copying")) + u'\n' + text(a), look::icon(a.iconName()), answer(KIO::Result_Overwrite, KIO::Result_OverwriteAll));
        add(move ? tr("Don't move") : tr("Don't copy"), dir ? QString() : tr("No files will be changed. Leave this file in the destination folder:") + u'\n' + text(b), look::icon(b.iconName()), answer(KIO::Result_Skip, KIO::Result_AutoSkip));
        if (!dir) add(move ? tr("Move, but keep both files") : tr("Copy, but keep both files"), tr("The file you are %1 will be renamed \"%2\"").arg(move ? tr("moving") : tr("copying"), suggested(dest).fileName()), {}, answer(KIO::Result_Rename, KIO::Result_AutoRename));
        auto *row = new QHBoxLayout;
        auto *cancel = new QPushButton(tr("Cancel"));
        connect(cancel, &QPushButton::clicked, d, &QDialog::close);
        connect(d, &QDialog::finished, this, [=, this] { if (!d->property("done").toBool()) Q_EMIT askUserRenameResult(KIO::Result_Cancel, {}, job); });
        row->addWidget(all), row->addStretch(), row->addWidget(cancel);
        v->addLayout(row);
        d->show();
    }
    void askUserDelete(const QList<QUrl> &urls, DeletionType how, ConfirmationType, QWidget *w) override {
        KFileItemList items;
        for (const auto &u : urls) items << KFileItem(u);
        const bool one = items.size() == 1, dir = one && items.first().isDir();
        QString title = one ? dir ? tr("Delete Folder") : tr("Delete File") : tr("Delete Multiple Items"), q;
        if (how == EmptyTrash) title = tr("Delete Multiple Items"), q = tr("Are you sure you want to permanently delete all of these items?"), items.clear();
        else if (how == Trash) q = one ? dir ? tr("Are you sure you want to move this folder to the Recycle Bin?") : tr("Are you sure you want to move this file to the Recycle Bin?") : tr("Are you sure you want to move these %1 items to the Recycle Bin?").arg(items.size());
        else q = one ? dir ? tr("Are you sure you want to permanently delete this folder?") : tr("Are you sure you want to permanently delete this file?") : tr("Are you sure you want to permanently delete these %1 items?").arg(items.size());
        const bool yes = confirm(w, title, q, items, how == Trash ? QStringLiteral("user-trash-full") : QStringLiteral("edit-delete"));
        QMetaObject::invokeMethod(this, [=, this, w = QPointer<QWidget>(w)] { Q_EMIT askUserDeleteResult(yes, urls, how, w); }, Qt::QueuedConnection);
    }

private:
    static QWidget *KJobWidgets_window(KJob *job) {
        auto *d = job ? qobject_cast<KDialogJobUiDelegate *>(job->uiDelegate()) : nullptr;
        return d ? d->window() : nullptr;
    }
};

class Picker : public KIO::OpenWithHandlerInterface {
public:
    void promptUserForApplication(KJob *, const QList<QUrl> &urls, const QString &mime) override {
        auto *d = new QDialog;
        d->setAttribute(Qt::WA_DeleteOnClose);
        d->setWindowTitle(tr("Open with"));
        d->setFixedSize(480, 420);
        auto *v = new QVBoxLayout(d);
        v->addWidget(heading(tr("Choose the program you want to use to open this file:")));
        if (!urls.isEmpty()) v->addWidget(new QLabel(tr("File: %1").arg(urls.first().fileName())));
        auto *list = new QTreeWidget;
        list->setHeaderHidden(true);
        list->setIconSize({32, 32});
        auto fill = [&](const QString &name, const KService::List &from, bool open) {
            auto *g = new QTreeWidgetItem(list, {name});
            for (const auto &s : from) {
                auto *i = new QTreeWidgetItem(g, {s->name()});
                i->setIcon(0, look::icon(s->icon(), QStringLiteral("application-x-executable")));
                i->setData(0, Qt::UserRole, s->storageId());
            }
            g->setExpanded(open);
            if (open && g->childCount()) list->setCurrentItem(g->child(0));
        };
        const auto best = KApplicationTrader::queryByMimeType(mime);
        KService::List rest;
        for (const auto &s : KService::allServices())
            if (!s->noDisplay() && !s->exec().isEmpty() && (s->exec().contains(QLatin1String("%f"), Qt::CaseInsensitive) || s->exec().contains(QLatin1String("%u"), Qt::CaseInsensitive)) && !std::ranges::any_of(best, [&](const auto &b) { return b->storageId() == s->storageId(); })) rest << s;
        std::ranges::sort(rest, [](const auto &a, const auto &b) { return a->name().localeAwareCompare(b->name()) < 0; });
        fill(tr("Recommended Programs"), best, true);
        fill(tr("Other Programs"), rest, best.isEmpty());
        v->addWidget(list);
        auto *always = new QCheckBox(tr("Always use the selected program to open this kind of file"));
        always->setChecked(true);
        v->addWidget(always);
        auto *b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        v->addWidget(b);
        auto pick = [=, this] {
            const auto s = list->currentItem() ? KService::serviceByStorageId(list->currentItem()->data(0, Qt::UserRole).toString()) : KService::Ptr();
            if (!s) return;
            if (always->isChecked() && !mime.isEmpty()) KApplicationTrader::setPreferredService(mime, s);
            d->setProperty("done", true);
            d->accept();
            Q_EMIT serviceSelected(s);
        };
        connect(b, &QDialogButtonBox::accepted, d, pick);
        connect(list, &QTreeWidget::itemDoubleClicked, d, pick);
        connect(b, &QDialogButtonBox::rejected, d, &QDialog::reject);
        connect(d, &QDialog::finished, this, [=, this] { if (!d->property("done").toBool()) Q_EMIT canceled(); });
        d->show();
    }
};

class Delegate : public KIO::JobUiDelegate {
public:
    Delegate(KJobUiDelegate::Flags f, QWidget *w) : JobUiDelegate(f, w, {new Ask, new Picker}) {}
    void showErrorMessage() override {
        if (job() && job()->error() != KJob::KilledJobError && job()->error() != KIO::ERR_USER_CANCELED) QMessageBox::critical(window(), tr("Error"), job()->errorString());
    }
};

class Factory : public KIO::JobUiDelegateFactory {
public:
    KJobUiDelegate *createDelegate() const override { return new Delegate(KJobUiDelegate::AutoHandlingDisabled, nullptr); }
    KJobUiDelegate *createDelegate(KJobUiDelegate::Flags f, QWidget *w) const override { return new Delegate(f, w); }
};

void setup() {
    KIO::setDefaultJobUiDelegateFactory(new Factory);
    KIO::setJobTracker(new Tracker);
    auto *n = Solid::DeviceNotifier::instance();
    auto refresh = [] { stale = true; };
    QObject::connect(n, &Solid::DeviceNotifier::deviceAdded, qApp, [refresh](const QString &udi) {
        refresh();
        const Solid::Device d(udi);
        if (!d.is<Solid::StorageVolume>()) return;
        QTimer::singleShot(900, qApp, [udi] {
            for (const auto &x : drives())
                if (x.udi == udi && x.kind != Drive::Fixed && !x.mounted) openDrive(x, [](const QUrl &u) { explore(u); });
        });
    });
    QObject::connect(n, &Solid::DeviceNotifier::deviceRemoved, qApp, refresh);
}

static void watch(KJob *job, QWidget *w) { job->setUiDelegate(new Delegate(KJobUiDelegate::AutoErrorHandlingEnabled, w)); }

void clip(const QList<QUrl> &urls, bool cut) {
    if (urls.isEmpty()) return;
    auto *m = new QMimeData;
    m->setUrls(urls);
    m->setData(QStringLiteral("application/x-kde-cutselection"), cut ? "1" : "0");
    m->setData(QStringLiteral("x-special/gnome-copied-files"), (cut ? "cut\n" : "copy\n") + QUrl::toStringList(urls, QUrl::FullyEncoded).join(u'\n').toUtf8());
    QApplication::clipboard()->setMimeData(m);
}

bool canPaste() {
    const auto *m = QApplication::clipboard()->mimeData();
    return m && (m->hasUrls() || m->hasImage());
}

void transfer(const QList<QUrl> &urls, const QUrl &into, Qt::DropAction how, QWidget *w) {
    if (urls.isEmpty()) return;
    if (into.scheme() == u"trash") return trash(urls, w);
    KIO::CopyJob *job = how == Qt::MoveAction ? KIO::move(urls, into) : how == Qt::LinkAction ? KIO::link(urls, into) : KIO::copy(urls, into);
    watch(job, w);
    KIO::FileUndoManager::self()->recordCopyJob(job);
}

void paste(const QUrl &into, QWidget *w, bool links) {
    const auto *m = QApplication::clipboard()->mimeData();
    if (!m) return;
    if (m->hasUrls()) {
        const bool cut = m->data(QStringLiteral("application/x-kde-cutselection")) == "1" || m->data(QStringLiteral("x-special/gnome-copied-files")).startsWith("cut");
        const auto urls = m->urls();
        if (links) return shortcut(urls, into, w);
        transfer(urls, into, cut ? Qt::MoveAction : Qt::CopyAction, w);
        if (cut) QApplication::clipboard()->clear();
    } else if (m->hasImage()) {
        QString p;
        int n = 1;
        do p = into.toLocalFile() + (n == 1 ? tr("/Picture.png") : tr("/Picture (%1).png").arg(n)), ++n;
        while (QFile::exists(p));
        qvariant_cast<QImage>(m->imageData()).save(p);
    }
}

Qt::DropAction guess(const QList<QUrl> &urls, const QUrl &into, Qt::KeyboardModifiers keys) {
    if (keys & Qt::ControlModifier && keys & Qt::ShiftModifier) return Qt::LinkAction;
    if (keys & Qt::ControlModifier) return Qt::CopyAction;
    if (keys & Qt::ShiftModifier || into.scheme() == u"trash") return Qt::MoveAction;
    struct stat a, b;
    if (urls.isEmpty() || !urls.first().isLocalFile() || !into.isLocalFile() || stat(QFile::encodeName(urls.first().toLocalFile()), &a) || stat(QFile::encodeName(into.toLocalFile()), &b)) return Qt::CopyAction;
    return a.st_dev == b.st_dev ? Qt::MoveAction : Qt::CopyAction;
}

void dropMenu(const QList<QUrl> &urls, const QUrl &into, QWidget *w, QPoint at) {
    auto *m = new QMenu(w);
    m->addAction(tr("Copy here"), [=] { transfer(urls, into, Qt::CopyAction, w); });
    m->setDefaultAction(m->addAction(tr("Move here"), [=] { transfer(urls, into, Qt::MoveAction, w); }));
    m->addAction(tr("Create shortcuts here"), [=] { shortcut(urls, into, w); });
    m->addSeparator();
    m->addAction(tr("Cancel"));
    showMenu(m, w, at);
}

static void discard(const QList<QUrl> &urls, KIO::AskUserActionInterface::DeletionType how, QWidget *w) {
    using Q = KIO::AskUserActionInterface;
    if (urls.isEmpty() && how != Q::EmptyTrash) return;
    auto *job = new KIO::DeleteOrTrashJob(urls, how, Q::ForceConfirmation, w);
    watch(job, w);
    job->start();
}

void trash(const QList<QUrl> &urls, QWidget *w) {
    if (!urls.isEmpty() && urls.first().scheme() == u"trash") return erase(urls, w);
    discard(urls, KIO::AskUserActionInterface::Trash, w);
}
void erase(const QList<QUrl> &urls, QWidget *w) { discard(urls, KIO::AskUserActionInterface::Delete, w); }
void emptyTrash(QWidget *w) { discard({}, KIO::AskUserActionInterface::EmptyTrash, w); }
void restore(const QList<QUrl> &urls, QWidget *w) { watch(KIO::restoreFromTrash(urls), w); }

void rename(const QUrl &u, const QString &name, QWidget *w) {
    if (name.isEmpty() || name == u.fileName()) return;
    if (name.contains(u'/')) return void(QMessageBox::critical(w, tr("Rename"), tr("A file name can't contain any of the following characters: /")));
    QUrl to = u.adjusted(QUrl::RemoveFilename);
    to.setPath(to.path() + name);
    const QString a = QFileInfo(u.fileName()).suffix(), b = QFileInfo(name).suffix();
    if (a != b && !a.isEmpty() && !QFileInfo(u.toLocalFile()).isDir() &&
        QMessageBox::warning(w, tr("Rename"), tr("If you change a file name extension, the file might become unusable.\n\nAre you sure you want to change it?"), QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) return;
    auto *job = KIO::moveAs(u, to, KIO::HideProgressInfo);
    watch(job, w);
    KIO::FileUndoManager::self()->recordJob(KIO::FileUndoManager::Rename, {u}, to, job);
}

void shortcut(const QList<QUrl> &urls, const QUrl &into, QWidget *) {
    for (const auto &u : urls) {
        const KFileItem i(u);
        const QString stem = label(u) + tr(" - Shortcut");
        QString p;
        int n = 1;
        do p = into.toLocalFile() + u'/' + stem + (n == 1 ? QString() : QStringLiteral(" (%1)").arg(n)) + QStringLiteral(".desktop"), ++n;
        while (QFile::exists(p));
        KDesktopFile d(p);
        auto g = d.desktopGroup();
        if (i.isDesktopFile() && u.isLocalFile()) {
            QFile::copy(u.toLocalFile(), p);
            QFile::setPermissions(p, QFile::permissions(p) | QFile::ExeOwner | QFile::WriteOwner);
            continue;
        }
        g.writeEntry("Type", "Link");
        g.writeEntry("Name", stem);
        g.writeEntry("Icon", u.isLocalFile() && i.isDir() ? iconFor(u).name() : i.iconName());
        g.writeEntry("URL", u.toString());
        d.sync();
        QFile::setPermissions(p, QFile::permissions(p) | QFile::ExeOwner);
    }
}

void undo(QWidget *) { if (KIO::FileUndoManager::self()->isUndoAvailable()) KIO::FileUndoManager::self()->undo(); }

void openWith(const QList<QUrl> &urls, QWidget *) {
    if (urls.isEmpty()) return;
    auto *p = new Picker;
    QObject::connect(p, &Picker::serviceSelected, p, [=](const KService::Ptr &s) { ::launch(s, urls); p->deleteLater(); });
    QObject::connect(p, &Picker::canceled, p, &QObject::deleteLater);
    p->promptUserForApplication(nullptr, urls, KFileItem(urls.first()).mimetype());
}

static void busy(const QString &title, const QString &program, const QStringList &args, const QString &folder, QWidget *w, std::function<void()> then) {
    auto *d = new QProgressDialog(title, tr("Cancel"), 0, 0, w);
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setWindowTitle(title);
    d->setMinimumDuration(500);
    auto *p = new QProcess(d);
    p->setWorkingDirectory(folder);
    QObject::connect(d, &QProgressDialog::canceled, p, &QProcess::kill);
    QObject::connect(p, &QProcess::finished, d, [=](int code) {
        const QString why = QString::fromLocal8Bit(p->readAllStandardError()).trimmed();
        d->reset();
        d->close();
        if (code) QMessageBox::critical(w, title, why);
        else if (then) then();
    });
    p->start(program, args);
}

void extract(const QUrl &u, QWidget *w) {
    const QFileInfo i(u.toLocalFile());
    QString stem = i.fileName().remove(QRegularExpression(QStringLiteral("\\.(tar\\.)?[A-Za-z0-9]+$")));
    QString to = i.path() + u'/' + stem;
    for (int n = 2; QFile::exists(to); ++n) to = i.path() + u'/' + stem + QStringLiteral(" (%1)").arg(n);
    QDir().mkpath(to);
    busy(tr("Extracting..."), QStringLiteral("bsdtar"), {QStringLiteral("-xf"), i.filePath(), QStringLiteral("-C"), to}, to, w, [to] { explore(QUrl::fromLocalFile(to)); });
}

void compress(const QList<QUrl> &urls, QWidget *w) {
    if (urls.isEmpty()) return;
    const QFileInfo first(urls.first().toLocalFile());
    const QString stem = first.path() + u'/' + (first.isDir() ? first.fileName() : first.completeBaseName());
    QString out = stem + ".zip";
    for (int n = 2; QFile::exists(out); ++n) out = stem + QStringLiteral(" (%1).zip").arg(n);
    QStringList args{QStringLiteral("-a"), QStringLiteral("-cf"), out, QStringLiteral("--")};
    for (const auto &u : urls) args << u.fileName();
    busy(tr("Compressing..."), QStringLiteral("bsdtar"), args, first.path(), w, {});
}

void newMenu(QMenu *m, const QUrl &into, QWidget *w, Then made) {
    auto fresh = [into](const QString &stem, const QString &ext) {
        QString p;
        int n = 1;
        do p = into.toLocalFile() + u'/' + stem + (n == 1 ? QString() : QStringLiteral(" (%1)").arg(n)) + ext, ++n;
        while (QFileInfo::exists(p));
        return QUrl::fromLocalFile(p);
    };
    m->addAction(look::icon(QStringLiteral("folder")), tr("Folder"), [=] {
        const QUrl u = fresh(tr("New folder"), {});
        auto *job = KIO::mkdir(u);
        watch(job, w);
        KIO::FileUndoManager::self()->recordJob(KIO::FileUndoManager::Mkdir, {}, u, job);
        QObject::connect(job, &KJob::result, w, [=] { if (!job->error() && made) made(u); });
    });
    m->addAction(look::icon(QStringLiteral("emblem-symbolic-link")), tr("Shortcut"), [=] {
        const QString f = QFileDialog::getOpenFileName(w, tr("Create Shortcut"), QDir::homePath());
        if (!f.isEmpty()) shortcut({QUrl::fromLocalFile(f)}, into, w);
    });
    m->addSeparator();
    for (const auto &t : QDir(QStringLiteral("/usr/share/heptane/new")).entryInfoList(QDir::Files, QDir::Name)) {
        const auto mime = QMimeDatabase().mimeTypeForFile(t, QMimeDatabase::MatchExtension);
        m->addAction(look::icon(mime.iconName(), mime.genericIconName()), t.completeBaseName(), [=] {
            const QUrl u = fresh(tr("New %1").arg(t.completeBaseName()), u'.' + t.suffix());
            QFile::copy(t.filePath(), u.toLocalFile());
            QFile::setPermissions(u.toLocalFile(), QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
            if (made) made(u);
        });
    }
}

void prompt(const QUrl &at) { QProcess::startDetached(QStringLiteral("heptane-cmd"), {QStringLiteral("--workdir"), at.toLocalFile()}); }

void itemMenu(QMenu *m, const KFileItemList &items, QWidget *w, std::function<void()> open, std::function<void()> rename) {
    if (items.isEmpty()) return;
    const QList<QUrl> urls = items.urlList();
    const KFileItem i = items.first();
    const bool one = items.size() == 1, dir = i.isDir(), local = i.isLocalFile();
    if (i.url().scheme() == u"trash") {
        m->setDefaultAction(m->addAction(tr("Restore"), [=] { restore(urls, w); }));
        m->addSeparator();
        m->addAction(tr("Cut"), [=] { clip(urls, true); });
        m->addSeparator();
        m->addAction(tr("Delete"), [=] { erase(urls, w); });
        m->addSeparator();
        m->addAction(tr("Properties"), [=] { properties(urls, w); });
        return;
    }
    m->setDefaultAction(m->addAction(one && i.isDesktopFile() ? look::icon(i.iconName()) : QIcon(), tr("Open"), open));
    if (dir && one) m->addAction(tr("Open in new window"), [=] { explore(urls.first()); });
    const bool more = QGuiApplication::keyboardModifiers() & Qt::ShiftModifier;
    if (more && dir && one && local) m->addAction(tr("Open command window here"), [=] { prompt(urls.first()); });
    if (one && i.isDesktopFile()) {
        const auto s = KService::serviceByStorageId(i.name());
        if (s && s->isApplication()) {
            const bool on = Bar::self()->isPinned(s->storageId());
            m->addAction(on ? tr("Unpin from Taskbar") : tr("Pin to Taskbar"), [=] { Bar::self()->pin(s->storageId(), !on); });
        }
    }
    if (i.mimetype().startsWith(u"image/")) {
        if (one) m->addAction(tr("Set as desktop background"), [=] {
            auto g = settings("Desktop");
            g.writeEntry("Wallpaper", i.localPath());
            g.sync();
            Desktop::reload();
        });
        m->addAction(tr("Edit"), [=] { ::launch(KService::serviceByDesktopName(QStringLiteral("heptane-paint")), urls); });
    }
    if (one && i.mimetype() == u"application/x-bat") m->addAction(tr("Edit"), [=] { ::launch(KService::serviceByDesktopName(QStringLiteral("heptane-notepad")), urls); });
    if (one && archive(i)) m->addAction(tr("Extract All..."), [=] { extract(i.url(), w); });
    if (!dir) {
        m->addSeparator();
        const auto apps = KApplicationTrader::queryByMimeType(i.mimetype());
        if (apps.size() > 1) {
            auto *sub = m->addMenu(tr("Open with"));
            for (const auto &a : apps.mid(0, 8)) sub->addAction(look::icon(a->icon()), a->name(), [=] { ::launch(a, urls); });
            sub->addSeparator();
            sub->addAction(tr("Choose default program..."), [=] { openWith(urls, w); });
        } else m->addAction(tr("Open with..."), [=] { openWith(urls, w); });
    }
    m->addSeparator();
    if (more) {
        m->addAction(tr("Copy as path"), [=] {
            QStringList l;
            for (const auto &u : urls) l << u'"' + shown(u) + u'"';
            QGuiApplication::clipboard()->setText(l.join(u'\n'));
        });
        m->addSeparator();
    }
    if (local) {
        auto *to = m->addMenu(tr("Send to"));
        to->addAction(look::icon(QStringLiteral("application-zip")), tr("Compressed (zipped) folder"), [=] { compress(urls, w); });
        to->addAction(look::icon(QStringLiteral("user-desktop")), tr("Desktop (create shortcut)"), [=] { shortcut(urls, QUrl::fromLocalFile(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)), w); });
        to->addAction(look::icon(QStringLiteral("folder-documents")), tr("Documents"), [=] { transfer(urls, QUrl::fromLocalFile(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)), Qt::CopyAction, w); });
        to->addAction(look::icon(QStringLiteral("mail-message-new")), tr("Mail recipient"), [=] { command(QStringLiteral("xdg-email --attach \"%1\"").arg(i.localPath())); });
        for (const auto &d : drives())
            if (d.kind == Drive::Removable) to->addAction(look::icon(d.icon()), d.title(), [=] { openDrive(d, [=](const QUrl &u) { transfer(urls, u, Qt::CopyAction, w); }); });
        m->addSeparator();
    }
    m->addAction(tr("Cut"), [=] { clip(urls, true); });
    m->addAction(tr("Copy"), [=] { clip(urls, false); });
    if (dir && one) m->addAction(tr("Paste"), [=] { paste(urls.first(), w); })->setEnabled(canPaste());
    m->addSeparator();
    m->addAction(tr("Create shortcut"), [=] { shortcut(urls, i.url().adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash), w); });
    m->addAction(tr("Delete"), [=] { QApplication::keyboardModifiers() & Qt::ShiftModifier ? erase(urls, w) : trash(urls, w); });
    m->addAction(tr("Rename"), rename);
    m->addSeparator();
    m->addAction(tr("Properties"), [=] { properties(urls, w); });
}

void properties(const QList<QUrl> &urls, QWidget *) {
    if (urls.isEmpty()) return;
    KFileItemList items;
    for (const auto &u : urls) items << KFileItem(u);
    const KFileItem i = items.first();
    const bool one = items.size() == 1, app = one && i.isDesktopFile() && i.isLocalFile();
    auto *d = new QDialog;
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setWindowTitle(one ? tr("%1 Properties").arg(label(i.url())) : tr("%1, ... Properties").arg(i.name()));
    d->setWindowIcon(look::icon(i.iconName()));
    d->setFixedSize(368, 470);
    auto *v = new QVBoxLayout(d);
    v->setContentsMargins(7, 7, 7, 8);
    auto *tabs = new QTabWidget;
    v->addWidget(tabs);

    auto *general = new QWidget;
    auto *g = new QGridLayout(general);
    g->setContentsMargins(11, 11, 11, 11);
    g->setVerticalSpacing(8);
    g->setColumnMinimumWidth(0, 78);
    g->setColumnStretch(1, 1);
    int row = 0;
    auto line = [&] {
        auto *f = new QFrame;
        f->setFrameShape(QFrame::HLine);
        f->setStyleSheet(QStringLiteral("color:#d0d0d0"));
        g->addWidget(f, row++, 0, 1, 2);
    };
    auto add = [&](const QString &k, const QString &x) {
        auto *l = new QLabel(x);
        l->setTextInteractionFlags(Qt::TextSelectableByMouse);
        l->setToolTip(x);
        l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        g->addWidget(new QLabel(k), row, 0);
        g->addWidget(l, row++, 1);
        return l;
    };
    auto *pic = new QLabel;
    pic->setPixmap(look::pixmap(one && i.isDir() ? iconFor(i.url()) : look::icon(i.iconName()), 32, d));
    g->addWidget(pic, row, 0);
    auto *name = new QLineEdit(one ? i.name() : tr("%1 Files").arg(items.size()));
    name->setReadOnly(!one);
    g->addWidget(name, row++, 1);
    line();
    add(tr("Type of file:"), one ? type(i) : tr("Multiple Types"));
    if (one && !i.isDir() && !app) {
        const auto s = KApplicationTrader::preferredService(i.mimetype());
        auto *b = new QPushButton(tr("Change..."));
        QObject::connect(b, &QPushButton::clicked, d, [=] { openWith(urls, d); });
        auto *h = new QHBoxLayout;
        h->addWidget(new QLabel(s ? s->name() : tr("Unknown application")), 1), h->addWidget(b);
        g->addWidget(new QLabel(tr("Opens with:")), row, 0);
        g->addLayout(h, row++, 1);
    }
    line();
    add(tr("Location:"), shown(i.url().adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash)));
    auto *size = add(tr("Size:"), tr("Calculating..."));
    auto exact = [](qint64 n) { return QStringLiteral("%1 (%2 bytes)").arg(bytes(n), QLocale().toString(n)); };
    auto *disk = add(tr("Size on disk:"), {});
    QLabel *holds = one && !i.isDir() ? nullptr : add(tr("Contains:"), {});
    if (one && !i.isDir()) {
        struct stat s;
        size->setText(exact(qint64(i.size())));
        if (i.isLocalFile() && !stat(QFile::encodeName(i.localPath()), &s)) disk->setText(exact(qint64(s.st_blocks) * 512));
    } else {
        auto *job = KIO::directorySize(items);
        QObject::connect(job, &KJob::result, d, [=] {
            size->setText(exact(qint64(job->totalSize())));
            disk->setText(exact(qint64(job->totalSize())));
            holds->setText(tr("%1 Files, %2 Folders").arg(QLocale().toString(job->totalFiles()), QLocale().toString(job->totalSubdirs())));
        });
        QObject::connect(d, &QObject::destroyed, job, [job] { job->kill(); });
    }
    line();
    QCheckBox *readonly = nullptr, *hidden = nullptr;
    if (one) {
        auto when = [](const QDateTime &t) { return t.isValid() ? QLocale().toString(t, QStringLiteral("dddd, MMMM d, yyyy, h:mm:ss AP")) : QString(); };
        add(tr("Created:"), when(i.time(KFileItem::CreationTime).isValid() ? i.time(KFileItem::CreationTime) : i.time(KFileItem::ModificationTime)));
        add(tr("Modified:"), when(i.time(KFileItem::ModificationTime)));
        if (!i.isDir()) add(tr("Accessed:"), when(i.time(KFileItem::AccessTime)));
        line();
    }
    readonly = new QCheckBox(tr("Read-only"));
    hidden = new QCheckBox(tr("Hidden"));
    readonly->setChecked(!i.isWritable());
    hidden->setChecked(i.isHidden());
    auto *attrs = new QHBoxLayout;
    attrs->addWidget(readonly), attrs->addWidget(hidden), attrs->addStretch();
    g->addWidget(new QLabel(tr("Attributes:")), row, 0);
    g->addLayout(attrs, row++, 1);
    QCheckBox *program = nullptr;
    if (one && !i.isDir() && !app) {
        program = new QCheckBox(tr("Allow this file to run as a program"));
        program->setChecked(QFileInfo(i.localPath()).isExecutable());
        g->addWidget(program, row++, 1);
    }
    g->setRowStretch(row, 1);
    tabs->addTab(general, tr("General"));

    QLineEdit *target = nullptr, *start = nullptr, *comment = nullptr;
    if (app) {
        const KDesktopFile f(i.localPath());
        auto *w = new QWidget;
        auto *l = new QFormLayout(w);
        l->setContentsMargins(11, 11, 11, 11);
        const bool link = f.readType() == u"Link";
        target = new QLineEdit(link ? f.readUrl() : f.desktopGroup().readEntry("Exec"));
        start = new QLineEdit(f.readPath());
        comment = new QLineEdit(f.readComment());
        l->addRow(tr("Target:"), target);
        l->addRow(tr("Start in:"), start);
        l->addRow(tr("Comment:"), comment);
        tabs->addTab(w, tr("Shortcut"));
    }

    if (one && i.isLocalFile()) {
        auto *w = new QWidget;
        auto *l = new QVBoxLayout(w);
        l->setContentsMargins(11, 11, 11, 11);
        auto *t = new QTreeWidget;
        t->setRootIsDecorated(false);
        t->setHeaderLabels({tr("Name"), tr("Read"), tr("Write"), tr("Run")});
        struct stat s;
        if (!stat(QFile::encodeName(i.localPath()), &s)) {
            const auto *u = getpwuid(s.st_uid);
            const auto *gr = getgrgid(s.st_gid);
            const QString who[3] = {tr("%1 (owner)").arg(QString::fromLocal8Bit(u ? u->pw_name : "?")), tr("%1 (group)").arg(QString::fromLocal8Bit(gr ? gr->gr_name : "?")), tr("Everyone")};
            for (int k = 0; k < 3; ++k) {
                auto *it = new QTreeWidgetItem(t, {who[k]});
                for (int c = 0; c < 3; ++c) it->setCheckState(c + 1, s.st_mode >> (8 - k * 3 - c) & 1 ? Qt::Checked : Qt::Unchecked);
            }
            t->setEnabled(s.st_uid == getuid());
            QObject::connect(t, &QTreeWidget::itemChanged, d, [=, path = i.localPath()] {
                mode_t m = s.st_mode & ~0777;
                for (int k = 0; k < 3; ++k) for (int c = 0; c < 3; ++c) if (t->topLevelItem(k)->checkState(c + 1) == Qt::Checked) m |= 1 << (8 - k * 3 - c);
                chmod(QFile::encodeName(path), m);
            });
        }
        t->resizeColumnToContents(0);
        l->addWidget(new QLabel(tr("Object name:  %1").arg(shown(i.url()))));
        l->addWidget(t);
        tabs->addTab(w, tr("Security"));
    }

    auto *b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply);
    v->addWidget(b);
    auto apply = [=] {
        for (const auto &x : items) {
            if (!x.isLocalFile()) continue;
            const QByteArray p = QFile::encodeName(x.localPath());
            struct stat s;
            if (stat(p, &s)) continue;
            mode_t m = s.st_mode;
            if (readonly->isChecked() == bool(m & S_IWUSR)) m = readonly->isChecked() ? m & ~0222 : m | S_IWUSR;
            if (program) m = program->isChecked() ? m | S_IXUSR | (m & (S_IRGRP | S_IROTH)) >> 2 : m & ~0111;
            if (m != s.st_mode) chmod(p, m);
        }
        if (target) {
            KDesktopFile f(i.localPath());
            auto gr = f.desktopGroup();
            gr.writeEntry(f.readType() == u"Link" ? "URL" : "Exec", target->text());
            gr.writeEntry("Path", start->text());
            gr.writeEntry("Comment", comment->text());
            f.sync();
        }
        QString n = name->text();
        if (one && hidden->isChecked() != i.isHidden()) n = hidden->isChecked() ? u'.' + n : n.mid(n.startsWith(u'.'));
        if (one) rename(i.url(), n, d);
    };
    QObject::connect(b->button(QDialogButtonBox::Apply), &QPushButton::clicked, d, apply);
    QObject::connect(b, &QDialogButtonBox::accepted, d, [=] { apply(); d->accept(); });
    QObject::connect(b, &QDialogButtonBox::rejected, d, &QDialog::reject);
    d->show();
}

}

bool confirm(QWidget *w, const QString &title, const QString &question, const KFileItemList &items, const QString &icon) {
    QDialog d(w);
    d.setWindowTitle(title);
    d.setFixedWidth(480);
    auto *g = new QGridLayout(&d);
    g->setContentsMargins(20, 16, 14, 12);
    g->setHorizontalSpacing(16);
    g->setColumnStretch(1, 1);
    auto *pic = new QLabel;
    pic->setPixmap(look::pixmap(look::icon(icon.isEmpty() ? QStringLiteral("dialog-warning") : icon), 32, &d));
    g->addWidget(pic, 0, 0, Qt::AlignTop);
    auto *q = new QLabel(question);
    q->setWordWrap(true);
    g->addWidget(q, 0, 1);
    if (items.size() == 1) {
        auto *h = new QHBoxLayout;
        auto *p = new QLabel;
        p->setPixmap(look::pixmap(look::icon(items.first().iconName()), 48, &d));
        h->addWidget(p), h->addWidget(files::card(items.first()), 1);
        h->setSpacing(14);
        h->setContentsMargins(0, 10, 0, 6);
        g->addLayout(h, 1, 1);
    }
    auto *b = new QDialogButtonBox(QDialogButtonBox::Yes | QDialogButtonBox::No);
    b->button(QDialogButtonBox::Yes)->setDefault(true);
    QObject::connect(b, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    QObject::connect(b, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    g->addWidget(b, 2, 0, 1, 2);
    return d.exec() == QDialog::Accepted;
}
