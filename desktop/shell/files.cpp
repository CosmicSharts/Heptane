#include <KDirNotify>
#include "explorer.h"
#include <QDrag>
#include <QInputDialog>
#include <QTemporaryDir>
#include "tags.h"
#include <QStyledItemDelegate>
#include "seek.h"
#include "../lib/paths.h"
#include <KApplicationTrader>
#include <KDesktopFile>
#include <KIO/CopyJob>
#include <KIO/DeleteJob>
#include <KIO/DeleteOrTrashJob>
#include <KIO/DirectorySizeJob>
#include <KIO/EmptyTrashJob>
#include <KIO/FileUndoManager>
#include <KIO/MkdirJob>
#include <KIO/PasteJob>
#include <KIO/RestoreJob>
#include <KIO/SimpleJob>
#include <KIO/StatJob>
#include <KShell>
#include <QtEndian>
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

QString Drive::title() const {
    const QString name = !label.isEmpty() ? label : kind == Optical ? tr("DVD Drive") : kind == Removable ? tr("Removable Disk") : tr("Local Disk");
    return files::option("Letters", true) ? QStringLiteral("%1 (%2:)").arg(name).arg(letter) : name;
}

QString Drive::icon() const {
    return kind == Optical ? QStringLiteral("media-optical") : kind == Removable ? QStringLiteral("drive-removable-media") : letter == u'C' ? QStringLiteral("drive-harddisk-system") : QStringLiteral("drive-harddisk");
}

namespace files {

bool option(const char *key, bool normal) { return settings("Explorer").readEntry(key, normal); }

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
        for (const auto &d : Solid::Device::listFromType(Solid::DeviceInterface::OpticalDrive)) {
            if (std::ranges::any_of(scanned, [&](const Drive &x) { return x.kind == Drive::Optical && x.udi.startsWith(d.udi()); })) continue;
            using O = Solid::OpticalDrive;
            const auto m = d.as<O>()->supportedMedia();
            scanned << Drive{Drive::Optical, QChar(next++), m & O::Bd ? tr("BD-ROM Drive") : m & (O::Dvdr | O::Dvdrw | O::Dvdplusr | O::Dvdplusrw) ? tr("DVD RW Drive") : m & O::Dvd ? tr("DVD Drive") : tr("CD Drive"), {}, d.udi()};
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
    if (!a) return void(look::ask(nullptr, tr("Insert disc"), tr("Please insert a disc into %1.").arg(d.title()), {{tr("Cancel"), QMessageBox::Cancel}}, {}));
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
    if (files::shortcut(i)) return tr("Shortcut");
    QString s = i.mimeComment();
    if (i.mimetype() == u"application/octet-stream" || s.isEmpty()) {
        const QString ext = QFileInfo(i.name()).suffix().toUpper();
        return ext.isEmpty() ? tr("File") : tr("%1 File").arg(ext);
    }
    static const QHash<QString, const char *> known{
        {"text/plain", "Text Document"}, {"text/x-log", "Text Document"}, {"application/x-bat", "Batch File"}, {"application/zip", "Compressed (zipped) Folder"}, {"application/rtf", "Rich Text Document"},
        {"image/bmp", "Bitmap image"}, {"image/x-ms-bmp", "Bitmap image"}, {"image/x-icon", "Icon"}, {"image/vnd.microsoft.icon", "Icon"}, {"text/html", "HTML Document"}, {"application/xml", "XML Document"}, {"text/xml", "XML Document"},
        {"text/css", "Cascading Style Sheet Document"}, {"application/javascript", "JavaScript File"}, {"text/javascript", "JavaScript File"}, {"audio/mpeg", "MP3 Format Sound"}, {"audio/x-wav", "Wave Sound"}, {"audio/vnd.wave", "Wave Sound"},
        {"video/mp4", "MP4 Video"}, {"video/x-msvideo", "Video Clip"}, {"application/x-executable", "Application"}, {"application/x-sharedlib", "Application Extension"}, {"application/x-ms-dos-executable", "Application"},
        {"application/vnd.microsoft.portable-executable", "Application"}, {"application/x-cd-image", "Disc Image File"}, {"application/vnd.efi.iso", "Disc Image File"}, {"font/ttf", "TrueType font file"}, {"font/otf", "OpenType font file"},
        {"application/vnd.openxmlformats-officedocument.wordprocessingml.document", "Microsoft Word Document"}, {"application/msword", "Microsoft Word 97 - 2003 Document"},
        {"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet", "Microsoft Excel Worksheet"}, {"application/vnd.ms-excel", "Microsoft Excel 97-2003 Worksheet"},
        {"application/vnd.openxmlformats-officedocument.presentationml.presentation", "Microsoft PowerPoint Presentation"}, {"application/vnd.ms-powerpoint", "Microsoft PowerPoint 97-2003 Presentation"}, {"application/pdf", "PDF Document"}, {"application/x-desktop", "Shortcut"}};
    if (const auto *k = known.value(i.mimetype())) return tr(k);
    s[0] = s[0].toUpper();
    return s;
}

static QString alias(const QString &p) {
    if (p.size() < 4 || p.size() > 5 || p.lastIndexOf(u'/')) return {};
    const QString s = QString::fromStdString(paths::shown(p.toStdString()));
    return s == p ? QString() : tr(qPrintable(s.mid(1)));
}

bool guarded(const KFileItem &i) {
    static const QSet<QString> l{"lost+found", "$RECYCLE.BIN", "System Volume Information", "pagefile.sys", "hiberfil.sys", "swapfile.sys", "desktop.ini", "Thumbs.db"};
    if (!i.isLocalFile()) return false;
    const QString p = i.localPath();
    return l.contains(i.name()) || (!p.lastIndexOf(u'/') && paths::quiet(p.toStdString()));
}

QString tip(const KFileItem &i) {
    if (i.isDir()) {
        QString s = tr("Date created: %1").arg(brief(i.time(i.time(KFileItem::CreationTime).isValid() ? KFileItem::CreationTime : KFileItem::ModificationTime)));
        if (!i.isLocalFile() || !option("TipSize", true)) return s;
        QStringList dirs, names;
        qint64 n = 0;
        bool all = true;
        QElapsedTimer clock;
        clock.start();
        for (const auto &f : QDir(i.localPath()).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase)) (f.isDir() ? dirs : names) << f.fileName();
        for (QDirIterator it(i.localPath(), QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories); it.hasNext();) {
            it.next(), n += it.fileInfo().size();
            if (clock.elapsed() > 90) { all = false; break; }
        }
        const auto few = [](const QStringList &l) {
            QString s;
            for (const auto &x : l) { if (s.size() + x.size() > 60) return s + (s.isEmpty() ? x.left(60) : QString()) + QStringLiteral(", ..."); s += (s.isEmpty() ? QString() : QStringLiteral(", ")) + x; }
            return s;
        };
        if (dirs.isEmpty() && names.isEmpty()) return s + u'\n' + tr("Folder is empty");
        s += u'\n' + (all ? tr("Size: %1") : tr("Size: Larger than %1")).arg(bytes(n));
        if (!dirs.isEmpty()) s += u'\n' + tr("Folders: %1").arg(few(dirs));
        if (!names.isEmpty()) s += u'\n' + tr("Files: %1").arg(few(names));
        return s;
    }
    if (files::shortcut(i) && i.isLocalFile()) {
        const KDesktopFile f(i.localPath());
        if (!f.readComment().isEmpty()) return f.readComment();
        const QString to = f.readType() == u"Link" ? shown(QUrl(f.readUrl())) : shown(QUrl::fromLocalFile(QStandardPaths::findExecutable(f.desktopGroup().readEntry("Exec").section(u' ', 0, 0))));
        return tr("Location: %1").arg(to);
    }
    QStringList l{tr("Item type: %1").arg(type(i))};
    if (const auto facts = tags::facts(i, 150).mid(0, 4); !facts.isEmpty()) for (const auto &[k, v] : facts) l << k + u' ' + v.left(80);
    else l << tr("Date modified: %1").arg(brief(i.time(KFileItem::ModificationTime)));
    if (option("TipSize", true)) l << tr("Size: %1").arg(bytes(qint64(i.size())));
    return l.join(u'\n');
}

QString suffix(const QString &name) {
    if (name.endsWith(QLatin1String(".desktop"))) return name.size() > 8 ? QStringLiteral(".desktop") : QString();
    if (!settings("Explorer").readEntry("HideExtensions", true)) return {};
    static const QMimeDatabase db;
    const QString s = db.suffixForFileName(name);
    return s.isEmpty() || s.size() + 1 >= name.size() ? QString() : name.right(s.size() + 1);
}

QString title(const KFileItem &i) {
    if (i.isDir()) {
        const QString a = i.isLocalFile() ? alias(i.localPath()) : QString();
        return a.isEmpty() ? i.text() : a;
    }
    if (files::shortcut(i) && i.isLocalFile()) {
        static QHash<QString, QPair<QDateTime, QString>> known;
        auto &k = known[i.localPath()];
        const auto t = i.time(KFileItem::ModificationTime);
        if (k.second.isEmpty() || k.first != t) k = {t, KDesktopFile(i.localPath()).readName()};
        if (!k.second.isEmpty()) return k.second;
    }
    return i.text().chopped(suffix(i.text()).size());
}

QString origin(const KFileItem &i) { return shown(QUrl::fromLocalFile(QFileInfo(i.entry().stringValue(KIO::UDSEntry::UDS_EXTRA)).path())); }
QDateTime buried(const KFileItem &i) { return QDateTime::fromString(i.entry().stringValue(KIO::UDSEntry::UDS_EXTRA + 1), Qt::ISODate); }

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
    static const QHash<QString, const char *> h{{"computer", "Computer"}, {"libraries", "Libraries"}, {"games", "Games"}, {"trash", "Recycle Bin"}, {"network", "Network"}, {"smb", "Network"}, {"control", "Control Panel"}, {"search", "Search Results"}};
    return h;
}

QString shown(const QUrl &u) {
    if (zipped(u)) return shown(QUrl::fromLocalFile(u.path()));
    if (!u.isLocalFile()) {
        if (u.scheme() == u"search") return label(u);
        if (const auto *n = places().value(u.scheme()); n && u.path().size() < 2) return tr(n);
        if (u.scheme() == u"smb") return QStringLiteral("\\\\") + u.host() + u.path().replace(u'/', u'\\');
        return u.toDisplayString(QUrl::PreferLocalFile);
    }
    QString p = QDir::cleanPath(u.toLocalFile());
    for (const auto &d : drives())
        if (d.letter != u'C' && d.mounted && (p == d.path || p.startsWith(d.path + u'/'))) return QString(d.letter) + QStringLiteral(":\\") + p.mid(d.path.size() + 1).replace(u'/', u'\\');
    return QStringLiteral("C:") + QString::fromStdString(paths::shown(p.toStdString())).replace(u'/', u'\\');
}

bool zip(const KFileItem &i) { return i.isLocalFile() && !i.isDir() && i.mimetype() == u"application/zip"; }
bool zipped(const QUrl &u) { return u.scheme() == u"zip"; }
bool takes(const QUrl &u) { return u.isLocalFile() || zipped(u); }

QString holder(const QUrl &u) {
    QString p = QDir::cleanPath(u.path());
    while (p.size() > 1 && !QFileInfo(p).isFile()) p = QFileInfo(p).path();
    return p;
}

QUrl zipped(const QString &path) {
    QUrl u;
    u.setScheme(QStringLiteral("zip")), u.setPath(path);
    return u;
}

static QUrl within(const QString &path) {
    const QUrl u = QUrl::fromLocalFile(path);
    if (QFileInfo::exists(path)) return u;
    const QString p = holder(u);
    return p.size() > 1 && zip(KFileItem(QUrl::fromLocalFile(p))) ? zipped(path) : u;
}

static QString exact(const QString &path) {
    if (QFileInfo::exists(path)) return path;
    QString at = QStringLiteral("/");
    for (const auto &part : path.split(u'/', Qt::SkipEmptyParts)) {
        if (QFileInfo::exists(at + part)) {
            at += part + u'/';
            continue;
        }
        const auto names = QDir(at).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        const auto it = std::ranges::find_if(names, [&](const QString &n) { return !n.compare(part, Qt::CaseInsensitive); });
        at += (it == names.end() ? part : *it) + u'/';
    }
    at.chop(1);
    return at;
}

QUrl parse(const QString &text, const QUrl &base) {
    QString s = text.trimmed();
    if (s.size() > 1 && s.startsWith(u'"') && s.endsWith(u'"')) s = s.mid(1, s.size() - 2);
    for (auto it = places().begin(); it != places().end(); ++it) if (s.compare(tr(it.value()), Qt::CaseInsensitive) == 0) return QUrl(it.key() + QStringLiteral(":/"));
    if (s.startsWith(QLatin1String("shell:"), Qt::CaseInsensitive)) {
        using P = QStandardPaths;
        static const QHash<QString, P::StandardLocation> l{{"desktop", P::DesktopLocation}, {"personal", P::DocumentsLocation}, {"downloads", P::DownloadLocation}, {"my pictures", P::PicturesLocation}, {"my music", P::MusicLocation}, {"my video", P::MoviesLocation}, {"profile", P::HomeLocation}};
        static const QHash<QString, const char *> v{{"mycomputerfolder", "computer:/"}, {"recyclebinfolder", "trash:/"}, {"controlpanelfolder", "control:/"}, {"networkplacesfolder", "network:/"}, {"libraries", "libraries:/"}, {"games", "games:/"}};
        const QString k = s.mid(6).toLower();
        if (k == u"startup") { const QString d = P::writableLocation(P::ConfigLocation) + "/autostart"; return QDir().mkpath(d), QUrl::fromLocalFile(d); }
        if (v.contains(k)) return QUrl(QLatin1String(v[k]));
        if (l.contains(k)) return QUrl::fromLocalFile(P::writableLocation(l[k]));
    }
    static const QRegularExpression var(QStringLiteral("%([A-Za-z]+(?:\\(x86\\))?)%"));
    for (auto m = var.match(s); m.hasMatch(); m = var.match(s)) {
        const QString v = m.captured(1).toUpper();
        s.replace(m.capturedStart(), m.capturedLength(), v == u"USERPROFILE" ? QDir::homePath() : v == u"APPDATA" ? QDir::homePath() + "/.config" : v == u"TEMP" ? QDir::tempPath() : v == u"WINDIR" || v == u"SYSTEMROOT" ? QStringLiteral("/usr") : v.startsWith(u"PROGRAMFILES") ? QStringLiteral("/opt") : v == u"PUBLIC" ? QStringLiteral("/home") : v == u"SYSTEMDRIVE" ? QStringLiteral("C:") : v == u"USERNAME" ? qEnvironmentVariable("USER") : QString());
    }
    if (s.startsWith(QLatin1String("\\\\"))) return QUrl(QStringLiteral("smb:") + s.replace(u'\\', u'/'));
    if (s.size() > 1 && s[1] == u':' && s[0].isLetter() && (s.size() == 2 || s[2] == u'\\' || s[2] == u'/')) {
        QString rest = s.mid(2).replace(u'\\', u'/');
        const QChar l = s[0].toUpper();
        if (l == u'C') {
            rest = QString::fromStdString(paths::real(rest.toStdString()));
            return within(rest.isEmpty() ? QStringLiteral("/") : exact(rest));
        }
        for (const auto &d : drives()) if (d.letter == l && d.mounted) return within(exact(d.path + rest));
        return {};
    }
    s.replace(QStringLiteral("\\"), QStringLiteral("/"));
    if (s == u"~" || s.startsWith(u"~/")) s = QDir::homePath() + s.mid(1);
    const QUrl u = QUrl::fromUserInput(s, base.isLocalFile() ? base.toLocalFile() : QDir::homePath(), QUrl::AssumeLocalFile);
    return u.isLocalFile() ? within(exact(u.toLocalFile())) : u;
}

QString label(const QUrl &u) {
    if (zipped(u) && QFileInfo(u.path()).isFile()) return title(KFileItem(QUrl::fromLocalFile(u.path())));
    if (!u.isLocalFile()) {
        if (u.scheme() == u"search") if (const QUrl in = seek::where(u); in.isValid()) return tr("Search Results in %1").arg(label(in));
        if (const auto *n = places().value(u.scheme()); n && u.path().size() < 2 && u.host().isEmpty()) return tr(n);
        if (u.scheme() == u"control") return controlTitle(u.fileName());
        return u.fileName().isEmpty() ? u.host() : u.fileName();
    }
    const QString p = QDir::cleanPath(u.toLocalFile());
    for (const auto &d : drives()) if (d.mounted && p == d.path) return d.title();
    if (p == QDir::homePath()) return userName();
    if (const QString a = alias(p); !a.isEmpty()) return a;
    if (QFile::exists(p + "/.directory"))
        if (const QString n = KDesktopFile(p + "/.directory").readName(); !n.isEmpty()) return n;
    const QFileInfo f(p);
    return f.isDir() ? f.fileName() : title(KFileItem(u));
}

QIcon iconFor(const QUrl &u) {
    if (zipped(u) && QFileInfo(u.path()).isFile()) return look::icon(QStringLiteral("application-zip"));
    if (!u.isLocalFile()) {
        static const QHash<QString, QString> h{{"computer", "computer"}, {"libraries", "library"}, {"games", "applications-games"}, {"trash", "user-trash"}, {"network", "network-workgroup"}, {"smb", "network-server"}, {"control", "preferences-system"}, {"search", "edit-find"}};
        return look::icon(u.scheme() == u"trash" && u.path().size() > 1 ? QStringLiteral("folder") : h.value(u.scheme(), QStringLiteral("folder")));
    }
    const QString p = QDir::cleanPath(u.toLocalFile());
    for (const auto &d : drives()) if (d.mounted && p == d.path) return look::icon(d.icon());
    if (p == QDir::homePath()) return look::icon(QStringLiteral("user-home"));
    if (p == QDir::homePath() + "/Searches" || p.endsWith(QLatin1String(".search-ms"))) return look::icon(QStringLiteral("folder-saved-search"), QStringLiteral("edit-find"));
    static const QHash<QStandardPaths::StandardLocation, QString> s{{QStandardPaths::DesktopLocation, "user-desktop"}, {QStandardPaths::DocumentsLocation, "folder-documents"}, {QStandardPaths::MusicLocation, "folder-music"},
                                                                    {QStandardPaths::PicturesLocation, "folder-pictures"}, {QStandardPaths::MoviesLocation, "folder-videos"}, {QStandardPaths::DownloadLocation, "folder-downloads"}};
    for (auto it = s.begin(); it != s.end(); ++it) if (QStandardPaths::writableLocation(it.key()) == p) return look::icon(it.value());
    return look::icon(QStringLiteral("folder"));
}

QList<QUrl> crumbs(const QUrl &u) {
    QList<QUrl> l;
    if (u.scheme() == u"search") return {u};
    if (zipped(u)) {
        QString at = holder(u);
        l = crumbs(QUrl::fromLocalFile(QFileInfo(at).path())) << zipped(at);
        for (const auto &s : u.path().mid(at.size()).split(u'/', Qt::SkipEmptyParts)) l << zipped(at += u'/' + s);
        return l;
    }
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

static QLabel *card(const KFileItem &i, const QString &extra = {}) {
    auto *l = new QLabel(QStringLiteral("<b>%1</b><br>%2%3%4").arg(title(i).toHtmlEscaped(), type(i).toHtmlEscaped(), i.isDir() ? QString() : tr("<br>Size: %1").arg(bytes(qint64(i.size()))), tr("<br>Date modified: %1").arg(brief(i.time(KFileItem::ModificationTime)))) + extra);
    return l;
}

void setup() {
    setupJobs();
    if (auto g = KSharedConfig::openConfig(QStringLiteral("ktrashrc"), KConfig::SimpleConfig)->group(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Trash")); !g.hasKey("LimitReachedAction")) g.writeEntry("LimitReachedAction", 1), g.sync();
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

static bool locked(const QUrl &folder) { return folder.isLocalFile() && QFileInfo(folder.toLocalFile()).isDir() && !QFileInfo(folder.toLocalFile()).isWritable(); }
static QUrl up(const QUrl &u) { return u.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash); }
static bool local(const QList<QUrl> &urls) { return std::ranges::all_of(urls, &QUrl::isLocalFile); }
static QStringList paths(const QList<QUrl> &urls) {
    QStringList l;
    for (const auto &u : urls) l << u.toLocalFile();
    return l;
}

static void busy(const QString &title, const QString &program, const QStringList &args, const QString &folder, QWidget *w, std::function<void()> then, std::function<bool(QString)> odd = {});

static QString inner(const QUrl &u) { return u.path().mid(holder(u).size() + 1); }

static void expel(const QList<QUrl> &urls, QWidget *w) {
    QStringList args{QStringLiteral("d"), QStringLiteral("-tzip"), QStringLiteral("-spd"), holder(urls.first()), QStringLiteral("--")};
    for (const auto &u : urls) args << inner(u);
    busy(tr("Deleting..."), QStringLiteral("7z"), args, QStringLiteral("/"), w, [urls] { org::kde::KDirNotify::emitFilesRemoved(urls); });
}

static void enclose(const QList<QUrl> &urls, const QUrl &into, Qt::DropAction how, QWidget *w, Placed done) {
    if (!local(urls) || how == Qt::LinkAction) return;
    const auto tmp = std::make_shared<QTemporaryDir>();
    const QString in = inner(into);
    QDir(tmp->path()).mkpath(in.isEmpty() ? QStringLiteral(".") : in);
    QStringList args{QStringLiteral("-qr"), holder(into), QStringLiteral("--")};
    QList<QUrl> placed;
    for (const auto &u : urls) {
        const QString n = (in.isEmpty() ? QString() : in + u'/') + u.fileName();
        QFile::link(u.toLocalFile(), tmp->path() + u'/' + n);
        args << n, placed << zipped(holder(into) + u'/' + n);
    }
    busy(tr("Compressing..."), QStringLiteral("zip"), args, tmp->path(), w, [=] {
        (void)tmp;
        org::kde::KDirNotify::emitFilesAdded(into);
        if (how == Qt::MoveAction) KIO::del(urls, KIO::HideProgressInfo);
        if (done) QTimer::singleShot(300, w, [=] { done(placed); });
    });
}

void transfer(const QList<QUrl> &urls, const QUrl &into, Qt::DropAction how, QWidget *w, Placed done) {
    if (urls.isEmpty()) return;
    if (zipped(into)) return enclose(urls, into, how, w, done);
    const bool out = how == Qt::MoveAction && zipped(urls.first());
    if (out) how = Qt::CopyAction;
    if (into.scheme() == u"trash") return trash(urls, w);
    if (zipped(urls.first()))
        if (const auto dir = std::make_shared<QTemporaryDir>(); unlock(urls, dir->path(), w, [=] {
            QList<QUrl> l;
            for (const auto &u : urls) l << QUrl::fromLocalFile(dir->filePath(u.fileName()));
            transfer(l, into, Qt::MoveAction, w, [=](const QList<QUrl> &made) {
                if (dir->isValid() && out) expel(urls, w);
                if (done) done(made);
            });
        })) return;
    auto inside = [&](const QUrl &u) { return u == into || u.isParentOf(into); };
    if (how != Qt::LinkAction && std::ranges::any_of(urls, inside)) {
        QList<QUrl> rest = urls;
        rest.removeIf(inside);
        QList<QPair<QString, QMessageBox::StandardButton>> answers{{tr("Cancel"), QMessageBox::Cancel}};
        if (!rest.isEmpty()) answers.prepend({tr("Skip"), QMessageBox::Ignore});
        if (look::ask(w, tr("Interrupted Action"), tr("The destination folder is a subfolder of the source folder."), answers, {}) == QMessageBox::Ignore) transfer(rest, into, how, w, done);
        return;
    }
    if (how == Qt::MoveAction && refuse(urls, w)) return;
    const bool from = how == Qt::MoveAction && locked(up(urls.first()));
    if (local(urls) && how != Qt::LinkAction && (from || locked(into))) {
        QList<QUrl> placed;
        for (const auto &u : urls) placed << QUrl::fromLocalFile(into.toLocalFile() + u'/' + u.fileName());
        for (const auto &u : std::as_const(placed))
            if (QFileInfo::exists(u.toLocalFile()) && !confirm(w, tr("Copy File"), tr("There is already a file with the same name in this location.\n\nDo you want to replace it?"), {KFileItem(u)})) return;
        const QString text = from ? tr("You'll need to provide administrator permission to move this file") : how == Qt::MoveAction ? tr("You'll need to provide administrator permission to move to this folder") : tr("You'll need to provide administrator permission to copy to this folder");
        return elevate(w, from ? tr("File Access Denied") : tr("Destination Folder Access Denied"), text, from ? urls.first() : into, QStringList{how == Qt::MoveAction ? QStringLiteral("move") : QStringLiteral("copy"), into.toLocalFile()} + paths(urls), [=] { if (done) done(placed); });
    }
    KIO::CopyJob *job = how == Qt::MoveAction ? KIO::move(urls, into) : how == Qt::LinkAction ? KIO::link(urls, into) : KIO::copy(urls, into);
    watch(job, w);
    if (out) QObject::connect(job, &KJob::result, w, [=](KJob *j) { if (!j->error()) expel(urls, w); });
    KIO::FileUndoManager::self()->recordCopyJob(job);
    if (!done) return;
    const auto made = std::make_shared<QList<QUrl>>();
    auto keep = [made, into](const QUrl &to) { if (up(to) == into.adjusted(QUrl::StripTrailingSlash) && !made->contains(to)) *made << to; };
    QObject::connect(job, &KIO::CopyJob::copyingDone, job, [keep](KIO::Job *, const QUrl &, const QUrl &to) { keep(to); });
    QObject::connect(job, &KIO::CopyJob::copyingLinkDone, job, [keep](KIO::Job *, const QUrl &, const QString &, const QUrl &to) { keep(to); });
    QObject::connect(job, &KJob::result, w, [=] { if (!made->isEmpty()) done(*made); });
}

void paste(const QUrl &into, QWidget *w, bool links, Placed done) {
    const auto *m = QApplication::clipboard()->mimeData();
    if (!m) return;
    if (m->hasUrls()) {
        const bool cut = m->data(QStringLiteral("application/x-kde-cutselection")) == "1" || m->data(QStringLiteral("x-special/gnome-copied-files")).startsWith("cut");
        const auto urls = m->urls();
        if (links) return void(shortcut(urls, into, w));
        transfer(urls, into, cut ? Qt::MoveAction : Qt::CopyAction, w, done);
        if (cut) QApplication::clipboard()->clear();
    } else if (m->hasImage()) {
        QString p;
        int n = 1;
        do p = into.toLocalFile() + (n == 1 ? tr("/Picture.png") : tr("/Picture (%1).png").arg(n)), ++n;
        while (QFile::exists(p));
        if (!into.isLocalFile()) return;
        if (qvariant_cast<QImage>(m->imageData()).save(p) && done) done({QUrl::fromLocalFile(p)});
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

void pull(QWidget *from, QMimeData *data, const QPixmap &pic) {
    data->setData(QLatin1String(RightDrag), "1");
    auto *drag = new QDrag(from);
    drag->setMimeData(data), drag->setPixmap(pic);
    drag->setHotSpot(QRectF(QPointF(), pic.deviceIndependentSize()).center().toPoint());
    drag->exec(Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, Qt::MoveAction);
}

void dropMenu(const QList<QUrl> &urls, const QUrl &into, QWidget *w, QPoint at, Placed done, std::function<void()> move) {
    if (urls.isEmpty()) return;
    QTimer::singleShot(60, w, [=] {
        auto *m = new QMenu(w);
        const bool real = into.isLocalFile(), moves = guess(urls, into, {}) == Qt::MoveAction || move;
        auto *copy = m->addAction(tr("Copy here"), w, [=] { transfer(urls, into, Qt::CopyAction, w, done); });
        copy->setVisible(into.scheme() != u"trash");
        auto *shift = m->addAction(tr("Move here"), w, [=] { move ? move() : transfer(urls, into, Qt::MoveAction, w, done); });
        if (real) m->addAction(tr("Create shortcuts here"), w, [=] { if (const auto l = shortcut(urls, into, w); done && !l.isEmpty()) done(l); });
        m->setDefaultAction(moves ? shift : copy);
        m->addSeparator();
        m->addAction(tr("Cancel"));
        showMenu(m, w, at);
    });
}

static void discard(const QList<QUrl> &urls, KIO::AskUserActionInterface::DeletionType how, QWidget *w) {
    using Q = KIO::AskUserActionInterface;
    if ((urls.isEmpty() && how != Q::EmptyTrash) || refuse(urls, w)) return;
    if (!urls.isEmpty() && zipped(urls.first())) {
        const bool one = urls.size() == 1;
        auto *job = KIO::stat(urls.first(), KIO::HideProgressInfo);
        const KFileItem i = job->exec() ? KFileItem(job->statResult(), urls.first()) : KFileItem(urls.first());
        if (confirm(w, one ? tr("Delete File") : tr("Delete Multiple Items"), one ? tr("Are you sure you want to permanently delete this file?") : tr("Are you sure you want to permanently delete these %1 items?").arg(urls.size()), KFileItemList{i}.mid(0, one), QStringLiteral("edit-delete"))) expel(urls, w);
        return;
    }
    if (!urls.isEmpty() && local(urls) && locked(up(urls.first()))) {
        const KFileItem i(urls.first());
        const bool one = urls.size() == 1;
        if (!confirm(w, one ? i.isDir() ? tr("Delete Folder") : tr("Delete File") : tr("Delete Multiple Items"), one ? i.isDir() ? tr("Are you sure you want to permanently delete this folder?") : tr("Are you sure you want to permanently delete this file?") : tr("Are you sure you want to permanently delete these %1 items?").arg(urls.size()), KFileItemList{i}.mid(0, one), QStringLiteral("edit-delete"))) return;
        return elevate(w, i.isDir() ? tr("Folder Access Denied") : tr("File Access Denied"), i.isDir() ? tr("You'll need to provide administrator permission to delete this folder") : tr("You'll need to provide administrator permission to delete this file"), urls.first(), QStringList{QStringLiteral("delete")} + paths(urls));
    }
    auto *job = new KIO::DeleteOrTrashJob(urls, how, how == Q::Trash && !look::asksFirst() ? Q::DefaultConfirmation : Q::ForceConfirmation, w);
    watch(job, w);
    if (how == Q::EmptyTrash) QObject::connect(job, &KJob::result, [](KJob *j) { if (!j->error()) sound(QStringLiteral("trash-empty")); });
    job->start();
}

static bool kept(const QUrl &u) {
    if (!u.isLocalFile()) return false;
    const QString p = u.toLocalFile();
    const Drive *best = nullptr;
    const auto l = drives();
    for (const auto &d : l) if (d.mounted && (d.path == u"/" || p.startsWith(d.path + u'/')) && (!best || d.path.size() > best->path.size())) best = &d;
    return !best || (best->kind == Drive::Fixed && !settings("Trash").readEntry("Skip", QStringList()).contains(best->path));
}

void trash(const QList<QUrl> &urls, QWidget *w) {
    if (!urls.isEmpty() && !kept(urls.first())) return erase(urls, w);
    discard(urls, KIO::AskUserActionInterface::Trash, w);
}
void erase(const QList<QUrl> &urls, QWidget *w) { discard(urls, KIO::AskUserActionInterface::Delete, w); }
void emptyTrash(QWidget *w) { discard({}, KIO::AskUserActionInterface::EmptyTrash, w); }
void restore(const QList<QUrl> &urls, QWidget *w) { watch(KIO::restoreFromTrash(urls), w); }

void rename(const QUrl &u, const QString &name, QWidget *w, Placed done) {
    if (name.isEmpty() || name == u.fileName() || refuse({u}, w)) return;
    if (name.contains(u'/')) return void(QMessageBox::critical(w, tr("Rename"), tr("A file name can't contain any of the following characters: /")));
    QUrl to = u.adjusted(QUrl::RemoveFilename);
    to.setPath(to.path() + name);
    const QString a = QFileInfo(u.fileName()).suffix(), b = QFileInfo(name).suffix();
    if (a != b && !a.isEmpty() && !QFileInfo(u.toLocalFile()).isDir() &&
        QMessageBox::warning(w, tr("Rename"), tr("If you change a file name extension, the file might become unusable.\n\nAre you sure you want to change it?"), QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) return;
    if (zipped(u)) return busy(tr("Rename"), QStringLiteral("7z"), {QStringLiteral("rn"), QStringLiteral("-tzip"), QStringLiteral("-spd"), holder(u), QStringLiteral("--"), inner(u), inner(to)}, QStringLiteral("/"), w, [=] {
        org::kde::KDirNotify::emitFilesRemoved({u}), org::kde::KDirNotify::emitFilesAdded(up(u));
        if (done) QTimer::singleShot(300, w, [=] { done({to}); });
    });
    if (u.isLocalFile() && locked(up(u))) {
        const bool dir = QFileInfo(u.toLocalFile()).isDir();
        return elevate(w, dir ? tr("Folder Access Denied") : tr("File Access Denied"), dir ? tr("You'll need to provide administrator permission to rename this folder") : tr("You'll need to provide administrator permission to rename this file"), u, {QStringLiteral("rename"), u.toLocalFile(), to.toLocalFile()}, [=] { if (done) done({to}); });
    }
    auto *job = KIO::moveAs(u, to, KIO::HideProgressInfo);
    watch(job, w);
    KIO::FileUndoManager::self()->recordJob(KIO::FileUndoManager::Rename, {u}, to, job);
}

static bool elsewhere(QUrl &into, const QString &title, const QString &text, QWidget *w) {
    if (!into.isLocalFile() || QFileInfo(into.toLocalFile()).isWritable()) return true;
    into = QUrl::fromLocalFile(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
    return QMessageBox::warning(w, title, text, QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes;
}

QList<QUrl> shortcut(const QList<QUrl> &urls, const QUrl &at, QWidget *w) {
    QUrl into = at;
    QList<QUrl> made;
    if (!elsewhere(into, tr("Shortcut"), tr("Heptane can't create a shortcut here.\nDo you want the shortcut to be placed on the desktop instead?"), w)) return made;
    for (const auto &u : urls) {
        const KFileItem i(u);
        const QString stem = label(u) + tr(" - Shortcut");
        QString p;
        int n = 1;
        do p = into.toLocalFile() + u'/' + stem + (n == 1 ? QString() : QStringLiteral(" (%1)").arg(n)) + QStringLiteral(".desktop"), ++n;
        while (QFile::exists(p));
        made << QUrl::fromLocalFile(p);
        KDesktopFile d(p);
        auto g = d.desktopGroup();
        if (files::shortcut(i) && u.isLocalFile()) {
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
    return made;
}

void undo(QWidget *) { if (KIO::FileUndoManager::self()->isUndoAvailable()) KIO::FileUndoManager::self()->undo(); }

static void busy(const QString &title, const QString &program, const QStringList &args, const QString &folder, QWidget *w, std::function<void()> then, std::function<bool(QString)> odd) {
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
        if (code && odd && odd(why)) return;
        if (code) QMessageBox::critical(w, title, why);
        else if (then) then();
    });
    p->start(program, args);
}

static bool sealed(const QString &file) {
    QFile f(file);
    if (!f.open(QFile::ReadOnly)) return false;
    f.seek(std::max<qint64>(0, f.size() - 65557));
    const QByteArray tail = f.readAll();
    const auto end = tail.lastIndexOf("PK\5\6");
    if (end < 0 || end + 22 > tail.size()) return false;
    f.seek(qFromLittleEndian<quint32>(tail.constData() + end + 16));
    const QByteArray list = f.read(qFromLittleEndian<quint32>(tail.constData() + end + 12));
    auto word = [&](qsizetype at) { return qFromLittleEndian<quint16>(list.constData() + at); };
    for (qsizetype at = 0; at + 46 <= list.size() && list.mid(at, 4) == "PK\1\2"; at += 46 + word(at + 28) + word(at + 30) + word(at + 32)) if (word(at + 8) & 1) return true;
    return false;
}

static void unpack(const QString &from, const QString &to, const QStringList &some, QWidget *w, std::function<void()> then, const QString &word = {}, bool made = false) {
    made |= !QFileInfo::exists(to);
    QDir().mkpath(to);
    QStringList args{QStringLiteral("-xf"), from, QStringLiteral("-C"), to, QStringLiteral("--passphrase"), word.isEmpty() ? QStringLiteral(" ") : word};
    if (!some.isEmpty()) args << QStringLiteral("--strip-components") << QString::number(some.first().count(u'/'));
    for (QString s : some) args << s.replace(QRegularExpression(QStringLiteral("([\\\\*?\\[\\]])")), QStringLiteral("\\\\1"));
    busy(tr("Extracting..."), QStringLiteral("bsdtar"), args, to, w, then, [=](const QString &why) {
        if (!why.contains(QLatin1String("passphrase"), Qt::CaseInsensitive)) return false;
        bool ok = false;
        const QString s = QInputDialog::getText(w, tr("Password needed"), tr("%1 is password protected. Please enter the password in the box below.").arg(QFileInfo(from).fileName()), QLineEdit::Password, {}, &ok);
        if (ok) unpack(from, to, some, w, then, s, made);
        else if (made) QDir(to).removeRecursively();
        return true;
    });
}

bool unlock(const QList<QUrl> &l, const QString &to, QWidget *w, std::function<void()> then) {
    const QString from = holder(l.first());
    if (!sealed(from)) return false;
    QStringList some;
    for (const auto &u : l) some << u.path().mid(from.size() + 1);
    unpack(from, to, some, w, then);
    return true;
}

void extract(const QUrl &u, QWidget *w) {
    const QFileInfo i(u.toLocalFile());
    const QString stem = i.path() + u'/' + i.fileName().remove(QRegularExpression(QStringLiteral("\\.(tar\\.)?[A-Za-z0-9]+$")));
    auto *d = new look::Dialog(tr("Extract Compressed (Zipped) Folders"), 520, w);
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->head(tr("Select a Destination and Extract Files"));
    d->body->addSpacing(12);
    d->body->addWidget(new QLabel(tr("Files will be extracted to this folder:")));
    auto *row = new QHBoxLayout;
    auto *path = new QLineEdit(shown(QUrl::fromLocalFile(stem)));
    auto *look = new QPushButton(tr("Browse..."));
    row->addWidget(path, 1), row->addWidget(look), d->body->addLayout(row);
    d->body->addSpacing(10);
    auto *show = new QCheckBox(tr("Show extracted files when complete"));
    show->setChecked(true);
    d->body->addWidget(show);
    d->body->addSpacing(60);
    look->setAutoDefault(false);
    QObject::connect(look, &QPushButton::clicked, d, [=] {
        choose(Choice{.kind = Choice::Folder, .title = tr("Select a destination"), .done = [path = QPointer(path)](const QList<QUrl> &l, int) { if (path && !l.isEmpty()) path->setText(shown(l.first())); }}, i.path());
    });
    d->foot->addStretch(1);
    auto *go = d->button(tr("Extract"), [=] {
        const QUrl to = parse(path->text(), {});
        if (!to.isLocalFile()) return;
        d->close(), unpack(i.filePath(), to.toLocalFile(), {}, w, [to, on = show->isChecked()] { if (on) explore(to); });
    });
    go->setDefault(true);
    d->button(tr("Cancel"), [d] { d->close(); });
    d->show(), path->setFocus();
}

void compress(const QList<QUrl> &urls, QWidget *w) {
    if (urls.isEmpty()) return;
    const QFileInfo first(urls.first().toLocalFile());
    QUrl into = QUrl::fromLocalFile(first.path());
    if (!elsewhere(into, tr("Compressed (zipped) Folders"), tr("Heptane can't create the Compressed (zipped) Folder here.\nDo you want it to be placed on the desktop instead?"), w)) return;
    const QString stem = into.toLocalFile() + u'/' + (first.isDir() ? first.fileName() : first.completeBaseName());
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
        if (locked(into)) return elevate(w, tr("Destination Folder Access Denied"), tr("You'll need to provide administrator permission to continue"), into, {QStringLiteral("folder"), u.toLocalFile()}, [=] { if (made) made(u); });
        auto *job = KIO::mkdir(u);
        watch(job, w);
        KIO::FileUndoManager::self()->recordJob(KIO::FileUndoManager::Mkdir, {}, u, job);
        QObject::connect(job, &KJob::result, w, [=] { if (!job->error() && made) made(u); });
    });
    m->addAction(look::icon(QStringLiteral("emblem-symbolic-link")), tr("Shortcut"), [=] {
        choose(Choice{.title = tr("Create Shortcut"), .done = [=](const QList<QUrl> &l, int) { if (!l.isEmpty()) shortcut(l, into, nullptr); }}, QDir::homePath());
    });
    m->addSeparator();
    for (const auto &t : QDir(QStringLiteral("/usr/share/heptane/new")).entryInfoList(QDir::Files, QDir::Name)) {
        const auto mime = QMimeDatabase().mimeTypeForFile(t, QMimeDatabase::MatchExtension);
        m->addAction(look::icon(mime.iconName(), mime.genericIconName()), t.completeBaseName(), [=] {
            const QUrl u = fresh(tr("New %1").arg(t.completeBaseName()), u'.' + t.suffix());
            if (locked(into)) return elevate(w, tr("Destination Folder Access Denied"), tr("You'll need to provide administrator permission to continue"), into, {QStringLiteral("file"), t.filePath(), u.toLocalFile()}, [=] { if (made) made(u); });
            QFile::copy(t.filePath(), u.toLocalFile());
            QFile::setPermissions(u.toLocalFile(), QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
            if (made) made(u);
        });
    }
}

void prompt(const QUrl &at) { QProcess::startDetached(QStringLiteral("heptane-cmd"), {QStringLiteral("--workdir"), at.toLocalFile()}); }

static QString target(const KFileItem &i) {
    if (!i.isLocalFile()) return {};
    const KDesktopFile f(i.localPath());
    const QString to = f.readType() == u"Link" ? QUrl(f.readUrl()).toLocalFile() : QStandardPaths::findExecutable(KShell::splitArgs(f.desktopGroup().readEntry("Exec")).value(0));
    return QFileInfo::exists(to) ? to : QString();
}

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
    m->setDefaultAction(m->addAction(one && files::shortcut(i) ? look::icon(i.iconName()) : QIcon(), tr("Open"), open));
    if (dir && one) m->addAction(tr("Open in new window"), [=] { explore(urls.first()); });
    const bool more = QGuiApplication::keyboardModifiers() & Qt::ShiftModifier;
    if (zipped(urls.first())) {
        m->addSeparator();
        m->addAction(tr("Cut"), [=] { clip(urls, true); });
        m->addAction(tr("Copy"), [=] { clip(urls, false); });
        m->addSeparator();
        m->addAction(tr("Delete"), [=] { erase(urls, w); });
        m->addAction(tr("Rename"), rename);
        m->addSeparator();
        m->addAction(tr("Properties"), [=] { properties(urls, w); });
        return;
    }
    if (more && dir && one && local) m->addAction(tr("Open command window here"), [=] { prompt(urls.first()); });
    if (one && files::shortcut(i)) {
        const auto s = KService::serviceByStorageId(i.name());
        if (s && s->isApplication()) {
            const bool on = Bar::self()->isPinned(s->storageId());
            m->addAction(on ? tr("Unpin from Taskbar") : tr("Pin to Taskbar"), [=] { Bar::self()->pin(s->storageId(), !on); });
        }
        if (const QString to = target(i); !to.isEmpty()) m->addAction(tr("Open file location"), [=] { const QUrl u = QUrl::fromLocalFile(to); explore(u.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash), {u}); });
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

static QString when(const QDateTime &t) { return t.isValid() ? QLocale().toString(t, QStringLiteral("dddd, MMMM d, yyyy, h:mm:ss AP")) : QString(); }
static QString exactly(qint64 n) { return QStringLiteral("%1 (%2 bytes)").arg(bytes(n), QLocale().toString(n)); }

class Lined : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &o, const QModelIndex &x) const override { return {QStyledItemDelegate::sizeHint(o, x).width(), 19}; }
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &x) const override {
        if (!x.data(Qt::UserRole).toBool()) return QStyledItemDelegate::paint(p, o, x);
        const QString t = x.data().toString();
        p->setPen(look::tone(0x1e3287));
        p->drawText(o.rect.adjusted(3, 0, 0, 0), Qt::AlignVCenter, t);
        const int a = x.column() ? o.rect.left() : o.rect.left() + 9 + p->fontMetrics().horizontalAdvance(t);
        p->fillRect(QRect(QPoint(a, o.rect.center().y() + 1), QPoint(o.rect.right() - (x.column() ? 4 : 0), o.rect.center().y() + 1)), look::tone(0xdadada));
    }
};

static QWidget *particulars(const KFileItem &i) {
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(11, 11, 11, 11);
    auto *t = new QTreeWidget;
    v->addWidget(t);
    t->setRootIsDecorated(false), t->setUniformRowHeights(true);
    t->setHeaderLabels({tr("Property"), tr("Value")});
    t->setItemDelegate(new Lined(t));
    const auto k = tags::of(i, 400);
    const auto when = [](const QDateTime &d) { return d.isValid() ? brief(d) : QString(); };
    auto part = [&](const QString &head, const tags::Facts &l) {
        if (std::ranges::none_of(l, [](const auto &x) { return !x.second.isEmpty(); })) return;
        auto *h = new QTreeWidgetItem(t, {head});
        h->setData(0, Qt::UserRole, true), h->setData(1, Qt::UserRole, true), h->setFlags(Qt::ItemIsEnabled);
        for (const auto &[a, b] : l) if (!b.isEmpty()) (new QTreeWidgetItem(t, {a, b}))->setToolTip(1, b);
    };
    auto of = [&](std::initializer_list<int> l) {
        tags::Facts r;
        for (int f : l) r << qMakePair(tags::heading(f), tags::text(k, f));
        return r;
    };
    const QString size = k.value(tags::Dimensions);
    const bool film = i.mimetype().startsWith(u"video/");
    part(tr("Description"), of({tags::Title, tags::Words}));
    part(tr("Origin"), of({tags::Authors, tags::Taken}));
    if (film) part(tr("Video"), of({tags::Length}) + tags::Facts{{tr("Frame width"), size.section(u' ', 0, 0)}, {tr("Frame height"), size.section(u' ', 2, 2)}} + of({tags::Frames}));
    else part(tr("Image"), of({tags::Dimensions}) + (size.isEmpty() ? tags::Facts() : tags::Facts{{tr("Width"), tr("%1 pixels").arg(size.section(u' ', 0, 0))}, {tr("Height"), tr("%1 pixels").arg(size.section(u' ', 2, 2))}}));
    part(tr("Camera"), of({tags::Camera, tags::Stop, tags::Exposure, tags::Iso, tags::Focal}));
    part(tr("Media"), of({tags::Artist, tags::AlbumArtist, tags::Album, tags::Year, tags::Track, tags::Genre}) + (film ? tags::Facts() : of({tags::Length})));
    part(tr("Audio"), of({tags::Rate}));
    part(tr("File"), {{tr("Name"), i.name()}, {tr("Type"), type(i)}, {tr("Folder path"), shown(i.url().adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash))}, {tr("Size"), bytes(qint64(i.size()))}, {tr("Date created"), when(i.time(KFileItem::CreationTime))}, {tr("Date modified"), when(i.time(KFileItem::ModificationTime))}, {tr("Owner"), i.user()}, {tr("Computer"), QSysInfo::machineHostName().toUpper() + tr(" (this computer)")}});
    t->setColumnWidth(0, 125);
    return w;
}

void properties(const QList<QUrl> &urls, QWidget *w) {
    if (urls.isEmpty()) return;
    const bool bin = urls.first().scheme() == u"trash";
    if (bin && urls.first().path().size() < 2) return control(QStringLiteral("bin"));
    if (urls.size() == 1 && driveSheet(urls.first())) return;
    KFileItemList items;
    if (bin || zipped(urls.first())) {
        auto *job = KIO::stat(urls.first(), KIO::HideProgressInfo);
        if (!job->exec()) return;
        items << KFileItem(job->statResult(), urls.first());
    } else
    for (const auto &u : urls) items << KFileItem(u);
    const KFileItem i = items.first();
    const bool one = items.size() == 1, app = one && files::shortcut(i) && i.isLocalFile();
    auto *d = new QDialog;
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setWindowTitle(one ? tr("%1 Properties").arg(i.isDir() && !bin ? label(i.url()) : title(i)) : tr("%1, ... Properties").arg(title(i)));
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
        look::css(f, QStringLiteral("color:#d0d0d0"));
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
    pic->setPixmap(look::pixmap(one && !bin && i.isDir() ? iconFor(i.url()) : look::icon(i.iconName()), 32, d));
    g->addWidget(pic, row, 0);
    auto *name = new QLineEdit(one ? title(i) : tr("%1 Files").arg(items.size()));
    name->setReadOnly(!one || bin);
    g->addWidget(name, row++, 1);
    line();
    const QString ext = i.isDir() ? QString() : QFileInfo(i.text()).suffix();
    add(one && i.isDir() ? tr("Type:") : tr("Type of file:"), !one ? tr("Multiple Types") : ext.isEmpty() || app ? type(i) : QStringLiteral("%1 (.%2)").arg(type(i), ext));
    if (one && !i.isDir() && !app && !bin) {
        const auto s = KApplicationTrader::preferredService(i.mimetype());
        auto *b = new QPushButton(tr("Change..."));
        QObject::connect(b, &QPushButton::clicked, d, [=] { openWith(urls, d); });
        auto *h = new QHBoxLayout;
        h->addWidget(new QLabel(s ? s->name() : tr("Unknown application")), 1), h->addWidget(b);
        g->addWidget(new QLabel(tr("Opens with:")), row, 0);
        g->addLayout(h, row++, 1);
    }
    if (!bin) line();
    add(bin ? tr("Origin:") : tr("Location:"), bin ? origin(i) : shown(i.url().adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash)));
    auto *size = add(tr("Size:"), tr("Calculating..."));
    auto *disk = bin ? size : add(tr("Size on disk:"), {});
    QLabel *holds = one && !i.isDir() ? nullptr : add(tr("Contains:"), {});
    if (one && !i.isDir()) {
        struct stat s;
        size->setText(exactly(qint64(i.size())));
        if (i.isLocalFile() && !stat(QFile::encodeName(i.localPath()), &s)) disk->setText(exactly(qint64(s.st_blocks) * 512));
    } else {
        auto *job = KIO::directorySize(items);
        QObject::connect(job, &KJob::result, d, [=] {
            size->setText(exactly(qint64(job->totalSize())));
            disk->setText(exactly(qint64(job->totalSize())));
            holds->setText(tr("%1 Files, %2 Folders").arg(QLocale().toString(job->totalFiles()), QLocale().toString(job->totalSubdirs())));
        });
        QObject::connect(d, &QObject::destroyed, job, [job] { job->kill(); });
    }
    line();
    QCheckBox *readonly = nullptr, *hidden = nullptr;
    if (one) {
        if (bin) add(tr("Deleted:"), when(buried(i)));
        add(tr("Created:"), when(i.time(KFileItem::CreationTime).isValid() ? i.time(KFileItem::CreationTime) : i.time(KFileItem::ModificationTime)));
        if (!bin) add(tr("Modified:"), when(i.time(KFileItem::ModificationTime)));
        if (!i.isDir() && !bin) add(tr("Accessed:"), when(i.time(KFileItem::AccessTime)));
        line();
    }
    readonly = new QCheckBox(tr("Read-only"));
    hidden = new QCheckBox(tr("Hidden"));
    readonly->setChecked(!bin && !i.isWritable());
    readonly->setEnabled(!bin), hidden->setEnabled(!bin);
    hidden->setChecked(i.isHidden());
    auto *attrs = new QHBoxLayout;
    attrs->addWidget(readonly), attrs->addWidget(hidden), attrs->addStretch();
    g->addWidget(new QLabel(tr("Attributes:")), row, 0);
    g->addLayout(attrs, row++, 1);
    QCheckBox *program = nullptr;
    if (one && !i.isDir() && !app && !bin) {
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
        QWidget *sheet = nullptr;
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
        if (!i.isDir() && !app) sheet = particulars(i);
        l->addWidget(new QLabel(tr("Object name:  %1").arg(shown(i.url()))));
        l->addWidget(t);
        tabs->addTab(w, tr("Security"));
        if (sheet) tabs->addTab(sheet, tr("Details"));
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
        if (bin) return;
        QString n = name->text() == title(i) ? i.name() : app ? name->text() + QStringLiteral(".desktop") : name->text() + (i.isDir() ? QString() : suffix(i.name()));
        if (one && hidden->isChecked() != i.isHidden()) n = hidden->isChecked() ? u'.' + n : n.mid(n.startsWith(u'.'));
        if (one) rename(i.url(), n, d);
    };
    QObject::connect(b->button(QDialogButtonBox::Apply), &QPushButton::clicked, d, apply);
    QObject::connect(b, &QDialogButtonBox::accepted, d, [=] { apply(); d->accept(); });
    QObject::connect(b, &QDialogButtonBox::rejected, d, &QDialog::reject);
    d->show();
}

}

bool confirm(QWidget *w, const QString &title, const QString &question, const KFileItemList &items, const QString &icon, bool *never) {
    QDialog d(w);
    d.setWindowTitle(title + QChar(0x2061));
    auto *g = new QGridLayout(&d);
    g->setSizeConstraint(QLayout::SetFixedSize);
    g->setContentsMargins(20, 16, 14, 12);
    g->setHorizontalSpacing(16);
    g->setColumnStretch(1, 1);
    auto *pic = new QLabel;
    pic->setPixmap(look::pixmap(look::icon(icon.isEmpty() ? QStringLiteral("dialog-warning") : icon), 32, &d));
    g->addWidget(pic, 0, 0, Qt::AlignTop);
    auto *q = new QLabel(question);
    q->setWordWrap(true), q->setFixedWidth(398);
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
    if (never) {
        auto *c = new QCheckBox(QCoreApplication::translate("QObject", "Don't ask me again"));
        QObject::connect(c, &QCheckBox::toggled, &d, [never](bool on) { *never = on; });
        g->addWidget(c, 2, 1), g->setRowMinimumHeight(2, 30);
    }
    g->addWidget(b, 3, 0, 1, 2);
    return d.exec() == QDialog::Accepted;
}
