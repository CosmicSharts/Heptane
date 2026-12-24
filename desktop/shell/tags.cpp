#include "tags.h"
#include <QCollator>
#include <QCoreApplication>
#include <QDataStream>
#include <QDateTime>
#include <QElapsedTimer>
#include <QLocale>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <algorithm>

namespace tags {
static QString tr(const char *s) { return QCoreApplication::translate("Explorer", s); }

static char sort(const KFileItem &f) {
    if (f.isDir() || !f.isLocalFile() || f.localPath().contains(u'\n')) return 0;
    const QString m = f.mimetype();
    if (m == u"audio/x-mpegurl" || m == u"audio/x-scpls" || m == u"image/svg+xml" || m == u"image/svg+xml-compressed") return 0;
    if (m.startsWith(u"audio/") || m.startsWith(u"video/")) return 'm';
    if (m.startsWith(u"image/")) return 'p';
    return m.startsWith(u"application/vnd.openxmlformats") || m.startsWith(u"application/vnd.oasis.opendocument") ? 'd' : 0;
}

class Store : public News {
public:
    struct Entry { qint64 time, size; Tags tags; };
    Store() {
        tell.setSingleShot(true), keep.setSingleShot(true);
        connect(&tell, &QTimer::timeout, this, &News::read);
        connect(&keep, &QTimer::timeout, this, &Store::save);
        QFile f(file());
        if (!f.open(QIODevice::ReadOnly)) return;
        QDataStream s(&f);
        for (int n = 0; !s.atEnd() && n < 60000; ++n) {
            QString p;
            Entry e;
            s >> p >> e.time >> e.size >> e.tags;
            if (s.status() == QDataStream::Ok) known[p] = e;
        }
    }

    Tags of(const KFileItem &f, int wait) {
        const char k = sort(f);
        if (!k) return {};
        const QString p = f.localPath();
        const auto i = known.constFind(p);
        if (i != known.cend() && i->time == f.time(KFileItem::ModificationTime).toSecsSinceEpoch() && i->size == qint64(f.size())) return i->tags;
        if (!asked.contains(p)) asked.insert(p), queue << Ask{p, k, f.time(KFileItem::ModificationTime).toSecsSinceEpoch(), qint64(f.size())}, feed();
        QElapsedTimer t;
        for (t.start(); wait && asked.contains(p) && t.elapsed() < wait;) if (!helper || !helper->waitForReadyRead(int(wait - t.elapsed()) + 1)) break;
        return wait || i != known.cend() ? known.value(p).tags : Tags();
    }

private:
    struct Ask { QString path; char kind; qint64 time, size; };
    static QString file() { return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/heptane-tags"); }

    void feed() {
        if (!helper) {
            helper = new QProcess(this);
            helper->setProcessChannelMode(QProcess::ForwardedErrorChannel);
            connect(helper, &QProcess::readyReadStandardOutput, this, &Store::take);
            connect(helper, &QProcess::finished, this, [this] {
                helper->deleteLater(), helper = nullptr;
                if (!out.isEmpty()) put(out.takeFirst(), {});
                for (; !out.isEmpty();) queue << out.takeLast();
                if (!queue.isEmpty()) feed();
            });
            connect(helper, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
                if (e == QProcess::FailedToStart) helper->deleteLater(), helper = nullptr, queue.clear(), out.clear();
            });
            helper->start(QStringLiteral("/usr/lib/heptane/tags"), QStringList());
        }
        while (helper && out.size() < 12 && !queue.isEmpty()) {
            const Ask a = queue.takeLast();
            out << a;
            helper->write(a.kind + QFile::encodeName(a.path) + '\n');
        }
    }

    void take() {
        while (helper && helper->canReadLine() && !out.isEmpty()) {
            Tags t;
            for (const auto &x : helper->readLine().trimmed().split('\t')) if (const auto n = x.indexOf('='); n > 0) t[x.left(n).toInt()] = QString::fromUtf8(x.mid(n + 1));
            put(out.takeFirst(), t);
        }
        feed();
    }

    void put(const Ask &a, const Tags &t) {
        known[a.path] = {a.time, a.size, t}, asked.remove(a.path);
        if (!tell.isActive() || (queue.isEmpty() && out.isEmpty())) tell.start(queue.isEmpty() && out.isEmpty() ? 30 : 500);
        keep.start(8000);
    }

    void save() {
        QSaveFile f(file());
        if (!f.open(QIODevice::WriteOnly)) return;
        QDataStream s(&f);
        for (auto i = known.cbegin(); i != known.cend(); ++i) s << i.key() << i->time << i->size << i->tags;
        f.commit();
    }

    QHash<QString, Entry> known;
    QSet<QString> asked;
    QList<Ask> queue, out;
    QProcess *helper = nullptr;
    QTimer tell, keep;
};

static Store *store() {
    static auto *s = new Store;
    return s;
}
News *news() { return store(); }
bool any(const KFileItem &f) { return sort(f); }
Tags of(const KFileItem &f, int wait) { return store()->of(f, wait); }

QString heading(int f) {
    static const char *names[] = {"#", "Title", "Contributing artists", "Album", "Genre", "Length", "Bit rate", "Year", "Album artist", "Dimensions", "Date taken", "Tags", "Camera model", "Authors", "F-stop", "Exposure time", "ISO speed", "Focal length", "Frame rate"};
    return f < Track || f > Frames ? QString() : tr(names[f - Track]);
}

QString text(const Tags &t, int f) {
    const QString s = t.value(f);
    if (s.isEmpty()) return s;
    switch (f) {
    case Length: { const int n = s.toInt(); return QStringLiteral("%1:%2:%3").arg(n / 3600, 2, 10, QChar(u'0')).arg(n / 60 % 60, 2, 10, QChar(u'0')).arg(n % 60, 2, 10, QChar(u'0')); }
    case Rate: return tr("%1kbps").arg(s);
    case Taken: return brief(QDateTime::fromString(s, Qt::ISODate));
    case Exposure: return tr("%1 sec.").arg(s);
    case Iso: return QStringLiteral("ISO-%1").arg(s);
    case Focal: return tr("%1 mm").arg(s);
    case Frames: return tr("%1 frames/second").arg(s);
    default: return s;
    }
}

Facts facts(const KFileItem &f, int wait) {
    static const QList<int> sound{Artist, Album, Genre, Length, Year, Rate, Title, AlbumArtist}, film{Length, Dimensions, Frames, Title}, photo{Taken, Words, Dimensions, Title, Authors, Camera, Stop, Exposure, Iso, Focal}, paper{Authors, Title, Words};
    const char k = sort(f);
    Facts l;
    if (!k) return l;
    const auto t = of(f, wait);
    for (int x : k == 'd' ? paper : k == 'p' ? photo : f.mimetype().startsWith(u"audio/") ? sound : film) if (const QString s = text(t, x); !s.isEmpty()) l << qMakePair(heading(x) + u':', s);
    return l;
}

QDateTime taken(const KFileItem &f) { return QDateTime::fromString(of(f).value(Taken), Qt::ISODate); }

int compare(const KFileItem &a, const KFileItem &b, int f) {
    static const QCollator by = [] { QCollator c; c.setNumericMode(true), c.setCaseSensitivity(Qt::CaseInsensitive); return c; }();
    const QString x = of(a).value(f), y = of(b).value(f);
    if (x.isEmpty() || y.isEmpty()) return int(!x.isEmpty()) - int(!y.isEmpty());
    return by.compare(x, y);
}

std::pair<qint64, QString> key(const KFileItem &f, int field) {
    const QString s = of(f).value(field);
    if (s.isEmpty()) return {-1, tr("Unspecified")};
    if (field == Length) {
        const int n = s.toInt();
        static const std::pair<int, const char *> steps[] = {{60, "Very short (under 1 min)"}, {300, "Short (1 - 5 mins)"}, {1800, "Medium (5 - 30 mins)"}, {3600, "Long (30 - 60 mins)"}};
        for (int i = 0; i < 4; ++i) if (n < steps[i].first) return {i, tr(steps[i].second)};
        return {4, tr("Very long (over 60 mins)")};
    }
    return {field == Track || field == Year || field == Rate ? s.toLongLong() : 0, text(of(f), field)};
}
}
