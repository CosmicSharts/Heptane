#include "seek.h"
#include "../lib/paths.h"
#include <KZip>
#include <QtConcurrent>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>

static QString tr(const char *s) { return QCoreApplication::translate("Search", s); }

namespace seek {

enum Key { Kind, Size, Time, Born, Type, Name, Folder };
enum { Document = 1, Picture = 2, Music = 4, Video = 8, Program = 16, Link = 32, Mail = 64, Contact = 128, Calendar = 256, Playlist = 512, Search = 1024, Directory = 2048 };
struct Span { qint64 from, to; };
static constexpr qint64 Least = std::numeric_limits<qint64>::min(), Most = std::numeric_limits<qint64>::max();
template<typename T> using Names = QList<QPair<QString, T>>;

static const QHash<QString, Key> &keys() {
    static const QHash<QString, Key> h{{"kind", Kind}, {"size", Size}, {"datemodified", Time}, {"modified", Time}, {"date", Time}, {"datecreated", Born}, {"created", Born}, {"type", Type}, {"ext", Type}, {"name", Name}, {"filename", Name}, {"folder", Folder}, {"path", Folder}};
    return h;
}

static const Names<int> &kinds() {
    static const Names<int> l{{"calendar", Calendar}, {"contact", Contact}, {"document", Document}, {"e-mail", Mail}, {"folder", Directory}, {"link", Link}, {"movie", Video}, {"music", Music}, {"picture", Picture}, {"playlist", Playlist}, {"program", Program}, {"saved search", Search}, {"video", Video},
                              {"documents", Document}, {"email", Mail}, {"folders", Directory}, {"movies", Video}, {"pictures", Picture}, {"programs", Program}, {"song", Music}, {"videos", Video}};
    return l;
}

static const Names<Span> &sizes() {
    static constexpr qint64 K = 1024, M = K * K;
    static const Names<Span> l{{"empty", {0, 1}}, {"tiny", {1, 10 * K}}, {"small", {10 * K, 100 * K}}, {"medium", {100 * K, M}}, {"large", {M, 16 * M}}, {"huge", {16 * M, 128 * M}}, {"gigantic", {128 * M, Most}}};
    return l;
}

static Names<Span> days() {
    const QDate d = QDate::currentDate(), week = d.addDays(-((d.dayOfWeek() - QLocale().firstDayOfWeek() + 7) % 7)), month(d.year(), d.month(), 1), year(d.year(), 1, 1);
    const auto at = [](QDate x) { return x.startOfDay().toSecsSinceEpoch(); };
    return {{"a long time ago", {Least, at(year)}}, {"earlier this year", {at(year), at(month)}}, {"earlier this month", {at(month), at(week.addDays(-7))}}, {"last week", {at(week.addDays(-7)), at(week)}},
            {"earlier this week", {at(week), at(d.addDays(-1))}}, {"yesterday", {at(d.addDays(-1)), at(d)}}, {"today", {at(d), at(d.addDays(1))}}, {"this week", {at(week), at(week.addDays(7))}},
            {"this month", {at(month), at(month.addMonths(1))}}, {"last month", {at(month.addMonths(-1)), at(month)}}, {"this year", {at(year), at(year.addYears(1))}}, {"last year", {at(year.addYears(-1)), at(year)}}};
}

static QString ending(const QString &name) {
    const int dot = name.lastIndexOf(u'.');
    return dot > 0 ? name.mid(dot + 1).toLower() : QString();
}

static int kind(const QString &name) {
    thread_local QHash<QString, int> known;
    const QString e = ending(name);
    if (const auto it = known.constFind(e); it != known.constEnd()) return *it;
    static const QMimeDatabase db;
    const auto m = db.mimeTypeForFile(QStringLiteral("a.") + e, QMimeDatabase::MatchExtension);
    const QString n = m.name();
    auto is = [&](std::initializer_list<const char *> l) { return std::ranges::any_of(l, [&](const char *s) { return n.contains(QLatin1String(s)); }); };
    int k = 0;
    if (e.isEmpty()) k = 0;
    else if (e == u"search-ms") k = Search;
    else if (is({"mpegurl", "x-scpls", "vnd.ms-wpl", "xspf"})) k = Playlist;
    else if (n.startsWith(u"image/")) k = Picture;
    else if (n.startsWith(u"audio/")) k = Music;
    else if (n.startsWith(u"video/")) k = Video;
    else if (is({"x-desktop", "x-mswinurl"})) k = Link;
    else if (is({"rfc822", "ms-outlook"})) k = Mail;
    else if (is({"vcard"})) k = Contact;
    else if (is({"calendar"})) k = Calendar;
    else if (is({"executable", "x-bat", "shellscript", "appimage", "debian.binary", "java-archive", "x-msi"})) k = Program;
    else if (n.startsWith(u"text/") || is({"officedocument", "opendocument", "msword", "ms-excel", "ms-powerpoint", "pdf", "rtf", "epub", "postscript"}) || m.inherits(QStringLiteral("text/plain"))) k = Document;
    return known[e] = k;
}

static QString untag(QString s) {
    static const QRegularExpression ends(QStringLiteral("</(?:w:p|a:p|text:p|text:h|si|p|div|li|tr|h\\d|title)>|<br ?/?>")), tags(QStringLiteral("<(?:script|style)\\b.*?</(?:script|style)>|<[^>]*>"), QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption);
    s.replace(ends, QStringLiteral("\n")).remove(tags);
    return s.replace(QLatin1String("&lt;"), QLatin1String("<")).replace(QLatin1String("&gt;"), QLatin1String(">")).replace(QLatin1String("&quot;"), QLatin1String("\"")).replace(QLatin1String("&apos;"), QLatin1String("'")).replace(QLatin1String("&nbsp;"), QLatin1String(" ")).replace(QLatin1String("&amp;"), QLatin1String("&"));
}

static bool boxed(const QString &e) {
    static const QSet<QString> l{"docx", "docm", "dotx", "xlsx", "xlsm", "pptx", "pptm", "odt", "ods", "odp", "odg", "ott", "ots", "otp"};
    return l.contains(e);
}

static QString extract(const QString &path, qint64 size) {
    const QString e = ending(path);
    if (boxed(e)) {
        KZip z(path);
        if (!z.open(QIODevice::ReadOnly)) return {};
        static const QRegularExpression want(QStringLiteral("^(?:word/(?:document|header\\d*|footer\\d*|footnotes)|xl/sharedStrings|ppt/slides/slide\\d+|content)\\.xml$"));
        QString s;
        auto walk = [&](auto &self, const KArchiveDirectory *d, const QString &at) -> void {
            for (const auto &n : d->entries()) {
                const auto *x = d->entry(n);
                if (x->isDirectory()) self(self, static_cast<const KArchiveDirectory *>(x), at + n + u'/');
                else if (want.match(at + n).hasMatch()) s += untag(QString::fromUtf8(static_cast<const KArchiveFile *>(x)->data())) + u'\n';
            }
        };
        walk(walk, z.directory(), {});
        return s;
    }
    if (e == u"pdf") {
        QProcess p;
        p.start(QStringLiteral("pdftotext"), {QStringLiteral("-q"), QStringLiteral("-enc"), QStringLiteral("UTF-8"), path, QStringLiteral("-")});
        if (!p.waitForFinished(8000)) p.kill(), p.waitForFinished();
        return QString::fromUtf8(p.readAllStandardOutput());
    }
    QFile f(path);
    if (size > (16 << 20) || !f.open(QIODevice::ReadOnly)) return {};
    const QByteArray b = f.readAll();
    const auto code = QStringConverter::encodingForData(b);
    if (!code && QByteArrayView(b).first(std::min<qsizetype>(b.size(), 4096)).contains('\0')) return {};
    QStringDecoder in(code.value_or(QStringConverter::Utf8));
    QString s = in(b);
    if (in.hasError()) s = QString::fromLatin1(b);
    if (e == u"rtf") {
        static const QRegularExpression groups(QStringLiteral("\\{\\\\(?:fonttbl|colortbl|stylesheet|info|pict|\\*)[^{}]*(?:\\{[^{}]*\\}[^{}]*)*\\}")), words(QStringLiteral("\\\\[a-z]+-?\\d* ?|\\\\'[0-9a-f]{2}|[{}]"));
        s.remove(groups).replace(QLatin1String("\\par"), QLatin1String("\n\\par")).remove(words);
    } else if (e.startsWith(u"htm") || e == u"xhtml" || e == u"xml" || e == u"svg") s = untag(s);
    return s;
}

static QMutex gate;
static QCache<QString, QString> pages(8 << 20);
void forget() {
    QMutexLocker l(&gate);
    pages.clear();
}

struct Word {
    QString text;
    QRegularExpression rx;
    bool in(const QString &s) const { return rx.pattern().isEmpty() ? s.contains(text, Qt::CaseInsensitive) : rx.match(s).hasMatch(); }
};

class Item {
public:
    Item(QString d, QString n, bool f) : dir(std::move(d)), name(std::move(n)), folder(f) {}
    QString dir, name, line;
    bool folder, deep = false, missed = false;

    QString path() const { return dir.endsWith(u'/') ? dir + name : dir + u'/' + name; }
    const struct statx &facts() {
        if (!known) known = true, statx(AT_FDCWD, QFile::encodeName(path()), AT_SYMLINK_NOFOLLOW, STATX_SIZE | STATX_MTIME | STATX_BTIME, &st);
        return st;
    }
    bool has(const Word &w) {
        if (w.in(name)) return true;
        if (!deep) return missed = true, false;
        const QString t = text();
        const auto at = w.rx.pattern().isEmpty() ? t.indexOf(w.text, 0, Qt::CaseInsensitive) : t.indexOf(w.rx);
        if (at < 0) return false;
        if (line.isEmpty()) line = (at > 40 ? QStringLiteral("... ") : QString()) + t.mid(std::max<qsizetype>(0, at - 40), 260).simplified();
        return true;
    }

private:
    QString text() {
        const QString key = path() + u'|' + QString::number(facts().stx_mtime.tv_sec);
        {
            QMutexLocker l(&gate);
            if (const auto *s = pages.object(key)) return *s;
        }
        const QString s = extract(path(), facts().stx_size);
        QMutexLocker l(&gate);
        pages.insert(key, new QString(s), s.size() + 100);
        return s;
    }
    struct statx st {};
    bool known = false;
};

using Test = std::function<bool(Item &)>;

class Reader {
public:
    explicit Reader(const QString &t) : s(t), part(files::option("Partial", true)) {}
    Test all() {
        QList<Test> l;
        while (skip(), at < s.size()) {
            if (s[at] == u')') ++at;
            else l << either();
        }
        return every(l);
    }
    Query q;

private:
    static Test every(const QList<Test> &l) { return [l](Item &i) { return std::ranges::all_of(l, [&](const Test &t) { return t(i); }); }; }
    void skip() { while (at < s.size() && s[at].isSpace()) ++at; }
    bool bound(int i) const { return i >= s.size() || s[i].isSpace() || s[i] == u')' || s[i] == u'('; }
    bool word(QStringView w, bool take = true) {
        skip();
        if (!QStringView(s).mid(at).startsWith(w) || !bound(at + w.size())) return false;
        if (take) at += w.size();
        return true;
    }
    Test either() {
        QList<Test> l{both()};
        while (word(u"OR")) l << both();
        return l.size() == 1 ? l.first() : Test([l](Item &i) { return std::ranges::any_of(l, [&](const Test &t) { return t(i); }); });
    }
    Test both() {
        QList<Test> l;
        while (skip(), at < s.size() && s[at] != u')' && !word(u"OR", false))
            if (word(u"AND"), skip(), at < s.size()) if (const Test t = one()) l << t;
        return every(l);
    }
    Test one() {
        skip();
        if (at >= s.size()) return {};
        if (word(u"NOT")) {
            const Test t = one();
            return t ? Test([t](Item &i) { return !t(i); }) : t;
        }
        if (s[at] == u'(') {
            ++at;
            const Test t = either();
            if (skip(); at < s.size() && s[at] == u')') ++at;
            return t;
        }
        const int from = at;
        if (s[at] != u'"') {
            int end = at;
            while (!bound(end) && s[end] != u':') ++end;
            if (end < s.size() && s[end] == u':')
                if (const auto k = keys().constFind(s.mid(at, end - at).toLower()); k != keys().constEnd()) {
                    at = end + 1;
                    const Test t = value(*k);
                    q.marks << Mark{from, at - from};
                    q.ready |= bool(t);
                    return t ? t : Test([](Item &) { return true; });
                }
        }
        const Word w = make(text());
        q.ready |= !w.text.isEmpty();
        return w.text.isEmpty() ? Test() : Test([w](Item &i) { return i.has(w); });
    }
    QString text() {
        const int from = at;
        if (at < s.size() && s[at] == u'"') {
            const int end = s.indexOf(u'"', at + 1);
            at = end < 0 ? s.size() : end + 1;
            return s.mid(from + 1, (end < 0 ? s.size() : end) - from - 1);
        }
        while (!bound(at)) ++at;
        return s.mid(from, at - from);
    }
    Word make(const QString &t) {
        if (t.isEmpty()) return {};
        const bool wild = t.contains(u'*') || t.contains(u'?');
        if (!wild) q.words << t;
        const QString e = QRegularExpression::escape(t);
        return {t, wild ? QRegularExpression(QRegularExpression::wildcardToRegularExpression(t), QRegularExpression::CaseInsensitiveOption) : part ? QRegularExpression() : QRegularExpression(QStringLiteral("\\b") + e + QStringLiteral("\\b"), QRegularExpression::CaseInsensitiveOption)};
    }
    template<typename T> bool named(const Names<T> &l, T &out) {
        int i = at;
        while (i < s.size() && (s[i].isSpace() || s[i] == u'=')) ++i;
        qsizetype most = 0;
        for (const auto &[n, v] : l)
            if (n.size() > most && QStringView(s).mid(i).startsWith(n, Qt::CaseInsensitive) && bound(i + n.size())) most = n.size(), out = v;
        if (most) at = i + most;
        return most;
    }
    bool span(const QRegularExpression &rx, const std::function<Span(const QString &)> &read, Span &out) {
        const auto m = rx.match(s, at, QRegularExpression::NormalMatch, QRegularExpression::AnchorAtOffsetMatchOption);
        if (!m.hasMatch()) return false;
        const Span a = read(m.captured(2));
        if (a.from >= a.to) return false;
        const QString how = m.captured(1);
        if (m.hasCaptured(3)) {
            const Span b = read(m.captured(3));
            if (b.from >= b.to) return false;
            out = {std::min(a.from, b.from), std::max(a.to, b.to)};
        } else out = how == u">" ? Span{a.to, Most} : how == u">=" ? Span{a.from, Most} : how == u"<" ? Span{Least, a.from} : how == u"<=" ? Span{Least, a.to} : a;
        at = m.capturedEnd();
        return true;
    }
    static Span amount(const QString &t) {
        static const QRegularExpression rx(QStringLiteral("^([\\d.,]+)\\s*([a-z]*)$"), QRegularExpression::CaseInsensitiveOption);
        const auto m = rx.match(t);
        const QString u = m.captured(2).left(1).toLower();
        const qreal one = u == u"k" ? 1024. : u == u"m" ? 1048576. : u == u"g" ? 1073741824. : u == u"t" ? 1099511627776. : 1.;
        bool ok = false;
        const qreal n = QLocale().toDouble(m.captured(1), &ok);
        return ok ? Span{qint64(n * one), qint64((n + 1) * one)} : Span{0, 0};
    }
    static Span date(const QString &t) {
        const auto over = [](QDate a, QDate b) { return a.isValid() ? Span{a.startOfDay().toSecsSinceEpoch(), b.startOfDay().toSecsSinceEpoch()} : Span{0, 0}; };
        static const QRegularExpression year(QStringLiteral("^(?:19|20)\\d\\d$"));
        if (year.match(t).hasMatch()) return over(QDate(t.toInt(), 1, 1), QDate(t.toInt() + 1, 1, 1));
        const QLocale loc;
        for (int m = 1; m <= 12; ++m)
            if (!t.compare(loc.monthName(m), Qt::CaseInsensitive) || !t.compare(loc.monthName(m, QLocale::ShortFormat), Qt::CaseInsensitive)) return over(QDate(QDate::currentDate().year(), m, 1), QDate(QDate::currentDate().year(), m, 1).addMonths(1));
        QString f = loc.dateFormat(QLocale::ShortFormat);
        if (!f.contains(u"yyyy")) f.replace(QLatin1String("yy"), QLatin1String("yyyy"));
        for (const auto &x : {f, loc.dateFormat(QLocale::ShortFormat), QStringLiteral("yyyy-M-d"), QStringLiteral("M/d/yyyy")})
            if (QDate d = QDate::fromString(t, x); d.isValid()) return d = d.year() < 1970 ? d.addYears(100) : d, over(d, d.addDays(1));
        return {0, 0};
    }
    Test value(Key k) {
        if (k == Kind) {
            int mask = 0;
            if (!named(kinds(), mask)) return {};
            return [mask](Item &i) { return bool((i.folder ? int(Directory) : kind(i.name)) & mask); };
        }
        if (k == Size) {
            static const QRegularExpression rx(QStringLiteral("\\s*(>=|<=|>|<|=)?\\s*(\\d[\\d.,]*?\\s*(?:bytes|[kmgt]?b)?)(?:\\s*\\.\\.\\s*(\\d[\\d.,]*\\s*(?:bytes|[kmgt]?b)?))?(?=[\\s()]|$)"), QRegularExpression::CaseInsensitiveOption);
            Span r{0, 0};
            if (!named(sizes(), r) && !span(rx, amount, r)) return {};
            return [r](Item &i) { return !i.folder && qint64(i.facts().stx_size) >= r.from && qint64(i.facts().stx_size) < r.to; };
        }
        if (k == Time || k == Born) {
            static const QRegularExpression rx(QStringLiteral("\\s*(>=|<=|>|<|=)?\\s*((?:[\\w/\\-]|\\.(?!\\.))+)(?:\\s*\\.\\.\\s*((?:[\\w/\\-]|\\.(?!\\.))+))?"));
            Span r{0, 0};
            if (!named(days(), r) && !span(rx, date, r)) return {};
            const bool born = k == Born;
            return [=](Item &i) {
                const auto &f = i.facts();
                const qint64 t = born && f.stx_btime.tv_sec ? f.stx_btime.tv_sec : f.stx_mtime.tv_sec;
                return t >= r.from && t < r.to;
            };
        }
        while (at < s.size() && s[at] == u'=') ++at;
        if (at < s.size() && s[at].isSpace()) return {};
        const QString t = text();
        if (t.isEmpty()) return {};
        if (k == Type) {
            const QString e = t.startsWith(u'.') ? t.mid(1).toLower() : t.toLower();
            const bool dot = t.startsWith(u'.');
            return [=](Item &i) {
                if (!i.folder && ending(i.name) == e) return true;
                if (dot) return false;
                return i.folder ? files::type(KFileItem(QUrl(), QStringLiteral("inode/directory"), S_IFDIR)).contains(t, Qt::CaseInsensitive) : files::type(KFileItem(QUrl::fromLocalFile(i.path()), KFileItem::SkipMimeTypeFromContent)).contains(t, Qt::CaseInsensitive);
            };
        }
        const Word w = make(t);
        if (k == Folder) return q.words.removeAll(t), [w](Item &i) { return w.in(i.dir) || w.in(QString::fromStdString(paths::shown(i.dir.toStdString())).replace(u'/', u'\\')); };
        return [w](Item &i) { return w.in(i.name); };
    }

    QString s;
    int at = 0;
    bool part;
};

Query read(const QString &text) {
    Reader r(text);
    r.all();
    return r.q;
}

QUrl url(const QUrl &in, const QString &text, bool deep) {
    QUrl u(QStringLiteral("search:/"));
    QUrlQuery q;
    if (in.isValid()) q.addQueryItem(QStringLiteral("in"), QString::fromLatin1(QUrl::toPercentEncoding(in.toString(QUrl::FullyEncoded))));
    q.addQueryItem(QStringLiteral("text"), QString::fromLatin1(QUrl::toPercentEncoding(text)));
    if (deep) q.addQueryItem(QStringLiteral("deep"), QStringLiteral("1"));
    u.setQuery(q);
    return u;
}

static QString part(const QUrl &u, const char *k) { return QUrl::fromPercentEncoding(QUrlQuery(u).queryItemValue(QLatin1String(k), QUrl::FullyEncoded).toLatin1()); }
QUrl where(const QUrl &u) { return QUrl(part(u, "in"), QUrl::StrictMode); }
QString what(const QUrl &u) { return part(u, "text"); }
bool deep(const QUrl &u) { return !part(u, "deep").isEmpty(); }

QUrl saved(const QString &file) {
    const KConfig c(file, KConfig::SimpleConfig);
    const KConfigGroup g = c.group(QStringLiteral("Search"));
    return url(QUrl(g.readEntry("Location")), g.readEntry("Text"), g.readEntry("Contents", false));
}

void save(const QString &file, const QUrl &u) {
    KConfig c(file, KConfig::SimpleConfig);
    KConfigGroup g = c.group(QStringLiteral("Search"));
    g.writeEntry("Text", what(u)), g.writeEntry("Location", where(u).toString()), g.writeEntry("Contents", deep(u));
}

static QStringList roots(const QUrl &in) {
    QStringList l;
    if (in.isLocalFile()) return {in.toLocalFile()};
    if (in.scheme() == u"computer") { for (const auto &d : files::drives()) if (d.mounted) l << d.path; }
    else if (in.scheme() == u"libraries") { for (auto s : {QStandardPaths::DocumentsLocation, QStandardPaths::MusicLocation, QStandardPaths::PicturesLocation, QStandardPaths::MoviesLocation}) l << QStandardPaths::writableLocation(s); }
    else l << QDir::homePath();
    l.removeDuplicates();
    return l;
}

QFuture<QList<Hit>> run(const QUrl &u, std::shared_ptr<std::atomic_bool> stop) {
    const QString text = what(u);
    const QStringList from = roots(where(u));
    const bool every = files::option("SystemDirs"), full = deep(u) || files::option("Contents"), sub = files::option("Subfolders", true), dots = files::option("Hidden");
    return QtConcurrent::run([=](QPromise<QList<Hit>> &out) {
        const Test test = Reader(text).all();
        QList<Hit> batch;
        QElapsedTimer clock;
        clock.start();
        int total = 0;
        auto flush = [&](bool force) {
            if (batch.isEmpty() || (!force && batch.size() < 200 && clock.elapsed() < (total > batch.size() ? 120 : 25))) return;
            out.addResult(std::exchange(batch, {})), clock.restart();
        };
        const QString home = QDir::homePath() + u'/';
        QList<QPair<QString, QString>> later;
        for (const QString &root : from) {
            const bool all = every || paths::quiet(root.toStdString());
            QStringList todo{root};
            for (qsizetype n = 0; n < todo.size() && !*stop && total < 20000; ++n) {
                const QString dir = std::exchange(todo[n], {});
                DIR *d = opendir(QFile::encodeName(dir));
                if (!d) continue;
                const bool top = dir == u"/", mine = full || (dir + u'/').startsWith(home);
                while (const dirent *e = readdir(d)) {
                    if (*stop) break;
                    if (e->d_name[0] == '.' && (!dots || !e->d_name[1] || (e->d_name[1] == '.' && !e->d_name[2]))) continue;
                    if (top && !all && (paths::quiet(std::string("/") + e->d_name) || !strcmp(e->d_name, "usr"))) continue;
                    bool folder = e->d_type == DT_DIR;
                    if (struct stat st; e->d_type == DT_UNKNOWN || e->d_type == DT_LNK) folder = !fstatat(dirfd(d), e->d_name, &st, 0) && S_ISDIR(st.st_mode);
                    Item i(dir, QFile::decodeName(e->d_name), folder);
                    if (folder && sub && e->d_type != DT_LNK) todo << i.path();
                    if (test(i)) batch << Hit{i.path(), {}, folder}, ++total;
                    else if (i.missed && !folder && mine && (full || kind(i.name) & (Document | Mail | Contact | Calendar))) later.emplaceBack(dir, i.name);
                    flush(false);
                }
                closedir(d);
            }
        }
        flush(true);
        QThreadPool pool;
        pool.setMaxThreadCount(std::clamp(QThread::idealThreadCount() - 1, 1, 4));
        pool.setThreadPriority(QThread::LowPriority);
        std::atomic<qsizetype> next = 0;
        QMutex door;
        QList<QFuture<void>> hands;
        for (int k = 0; k < pool.maxThreadCount() && !later.isEmpty(); ++k)
            hands << QtConcurrent::run(&pool, [&] {
                for (qsizetype n; !*stop && (n = next++) < later.size();) {
                    Item i(later[n].first, later[n].second, false);
                    i.deep = true;
                    if (!test(i) || *stop) continue;
                    QMutexLocker l(&door);
                    batch << Hit{i.path(), i.line, false}, ++total;
                    flush(false);
                }
            });
        for (auto &h : hands) h.waitForFinished();
        flush(true);
    });
}

static QStringList offers(const QString &key) {
    const Key k = keys()[key];
    QStringList l;
    if (k == Kind) for (int i = 0; i < 13; ++i) { QString n = kinds()[i].first; n[0] = n[0].toUpper(); l << (n == u"Saved search" ? QStringLiteral("Saved Search") : n); }
    if (k == Size) l = {tr("Empty (0 KB)"), tr("Tiny (0 - 10 KB)"), tr("Small (10 - 100 KB)"), tr("Medium (100 KB - 1 MB)"), tr("Large (1 - 16 MB)"), tr("Huge (16 - 128 MB)"), tr("Gigantic (>128 MB)")};
    if (k == Time || k == Born) l = {tr("A long time ago"), tr("Earlier this year"), tr("Earlier this month"), tr("Last week"), tr("Earlier this week"), tr("Yesterday")};
    return l;
}
}

class Hints : public QWidget {
public:
    explicit Hints(SearchBox *b) : QWidget(b, Qt::ToolTip | Qt::FramelessWindowHint), box(b) {
        setMouseTracking(true);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setProperty("shadow", true);
        month = QDate(QDate::currentDate().year(), QDate::currentDate().month(), 1);
    }
    void fill() {
        rows.clear(), hot = -1;
        const auto e = box->editing();
        const QFontMetrics fm(look::font());
        const int w = std::max(box->width(), 200);
        int y = 5;
        auto add = [&](int kind, const QString &t, const QString &v, int h) { rows << Row{kind, t, v, QRect(1, y, w - 2, h)}, y += h; };
        dated = false;
        if (!e.key.isEmpty()) {
            const QString p = e.part.startsWith(u'=') ? e.part.mid(1) : e.part;
            QStringList l = e.key == u"type" || e.key == u"ext" ? box->types ? box->types() : QStringList() : seek::offers(e.key);
            l.removeIf([&](const QString &s) { return !s.startsWith(p, Qt::CaseInsensitive); });
            if (e.key.contains(u"date") || e.key == u"modified" || e.key == u"created")
                if (p.isEmpty()) dated = true, add(Head, tr("Select a date or date range:"), {}, 20), calendar = {(w - 161) / 2, y + 2}, y += 28 + 7 * 15 + 10;
            for (const auto &s : l.mid(0, 14)) {
                const QString v = s.section(QStringLiteral(" ("), 0, 0).toLower();
                add(Value, s, (e.key == u"kind" ? u"=" : e.key == u"type" || e.key == u"ext" ? u"=" : u"") + v, 20);
            }
            if (rows.isEmpty()) return hide();
        } else {
            const QString t = box->text().trimmed();
            for (const auto &s : settings("Explorer").readEntry("Searches", QStringList())) if (rows.size() < 8 && s != t && s.startsWith(t, Qt::CaseInsensitive)) add(Past, s, s, 20);
            if (box->filters.isEmpty() && rows.isEmpty()) return hide();
            if (!box->filters.isEmpty()) {
                if (!rows.isEmpty()) y += 7;
                add(Head, tr("Add a search filter"), {}, 20);
                static const QHash<QString, const char *> names{{"kind", "Kind:"}, {"datemodified", "Date modified:"}, {"type", "Type:"}, {"name", "Name:"}, {"size", "Size:"}};
                int x = 8;
                for (const auto &f : box->filters) {
                    const QString s = tr(names[f]);
                    const int n = fm.horizontalAdvance(s) + 12;
                    if (x + n > w && x > 8) x = 8, y += 20;
                    rows << Row{Link, s, f + u':', QRect(x, y, n, 20)}, x += n;
                }
                y += 20;
            }
        }
        const QSize s(w, y + 5);
        const QPoint at = box->mapToGlobal(QPoint(box->width() - w, box->height()));
        if (!isVisible()) {
            winId();
            windowHandle()->setTransientParent(box->window()->windowHandle());
            setGeometry(QRect(at, s));
            show();
        } else if (size() != s) resize(s);
        update();
    }
    bool step(int d) {
        if (!isVisible() || rows.isEmpty()) return false;
        for (int n = 0; n < rows.size(); ++n) {
            hot = (hot + d + rows.size() + (hot < 0 && d < 0)) % rows.size();
            if (rows[hot].kind != Head) break;
        }
        return update(), true;
    }
    bool take() { return isVisible() && hot >= 0 && rows[hot].kind != Head && (pick(rows[hot]), true); }
    bool drop() {
        if (!isVisible() || hot < 0 || rows[hot].kind != Past) return false;
        auto g = settings("Explorer");
        auto l = g.readEntry("Searches", QStringList());
        l.removeAll(rows[hot].value);
        g.writeEntry("Searches", l), g.sync();
        return fill(), true;
    }

protected:
    enum { Past, Head, Link, Value };
    struct Row { int kind; QString text, value; QRect r; };

    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), Qt::white);
        p.setPen(QColor(0x979797)), p.drawRect(rect().adjusted(0, 0, -1, -1));
        p.setFont(look::font());
        for (int i = 0; i < rows.size(); ++i) {
            const Row &r = rows[i];
            if (r.kind == Head && i) p.fillRect(8, r.r.top() - 4, width() - 16, 1, QColor(0xd6e5f5));
            if (i == hot && r.kind != Head && r.kind != Link) look::item(&p, r.r.adjusted(2, 0, -2, 0), true, true);
            QFont f = look::font();
            f.setUnderline(r.kind == Link && i == hot), p.setFont(f);
            p.setPen(QColor(r.kind == Head ? 0x6d6d6d : r.kind == Link ? i == hot ? 0x3399ff : 0x0066cc : 0));
            p.drawText(r.kind == Link ? r.r : r.r.adjusted(7, 0, -6, 0), Qt::AlignVCenter, p.fontMetrics().elidedText(r.text, Qt::ElideRight, width() - 16));
        }
        if (!dated) return;
        p.setFont(look::font());
        if (first.isValid()) for (int i = 0; i < 42; ++i) if (const QDate d = begin().addDays(i); d >= std::min(first, last) && d <= std::max(first, last)) p.fillRect(cell(i), QColor(0xcce8ff));
        look::month(&p, calendar, month, QDate::currentDate(), mapFromGlobal(QCursor::pos()));
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        const QPoint q = e->position().toPoint();
        const int was = std::exchange(hot, -1);
        for (int i = 0; i < rows.size(); ++i) if (rows[i].r.contains(q) && rows[i].kind != Head) hot = i;
        setCursor(hot >= 0 && rows[hot].kind == Link ? Qt::PointingHandCursor : Qt::ArrowCursor);
        if (dated && e->buttons() && first.isValid()) if (const QDate d = day(q); d.isValid()) last = d;
        if (hot != was || dated) update();
    }
    void mousePressEvent(QMouseEvent *e) override {
        const QPoint q = e->position().toPoint();
        if (!dated) return;
        if (QRect(calendar, QSize(18, 18)).contains(q)) month = month.addMonths(-1);
        else if (QRect(calendar + QPoint(143, 0), QSize(18, 18)).contains(q)) month = month.addMonths(1);
        else first = last = day(q);
        update();
    }
    void mouseReleaseEvent(QMouseEvent *) override {
        if (dated && first.isValid()) {
            QString f = QLocale().dateFormat(QLocale::ShortFormat);
            if (!f.contains(u"yyyy")) f.replace(QLatin1String("yy"), QLatin1String("yyyy"));
            const QDate a = std::min(first, last), b = std::max(first, last);
            first = last = {};
            return pick({Value, {}, a == b ? a.toString(f) : a.toString(f) + QStringLiteral(" .. ") + b.toString(f), {}});
        }
        if (hot >= 0) pick(Row(rows[hot]));
    }
    void leaveEvent(QEvent *) override { hot = -1, update(); }

private:
    QDate begin() const { return month.addDays(-((month.dayOfWeek() - QLocale().firstDayOfWeek() + 7) % 7)); }
    QRect cell(int i) const { return {calendar.x() + i % 7 * 23, calendar.y() + 43 + i / 7 * 15, 23, 15}; }
    QDate day(QPoint q) const {
        for (int i = 0; i < 42; ++i) if (cell(i).contains(q)) return begin().addDays(i);
        return {};
    }
    void pick(const Row &r) {
        const QString t = box->text();
        box->setFocus();
        if (r.kind == Past) return hide(), box->setText(r.value);
        if (r.kind == Link) return box->setText(t + (t.isEmpty() || t.endsWith(u' ') ? QString() : QStringLiteral(" ")) + r.value), fill();
        const auto e = box->editing();
        hide();
        box->setText(t.left(e.from) + r.value + u' ' + t.mid(box->cursorPosition()).trimmed());
        hide();
    }

    SearchBox *box;
    QList<Row> rows;
    int hot = -1;
    bool dated = false;
    QPoint calendar;
    QDate month, first, last;
};

SearchBox::SearchBox(QWidget *parent) : QLineEdit(parent), hints(new Hints(this)) {
    setFrame(false);
    setTextMargins(3, 0, 21, 1);
    QPalette p = look::palette();
    p.setColor(QPalette::Base, Qt::transparent), p.setColor(QPalette::PlaceholderText, QColor(0x6d6d6d));
    setPalette(p);
    connect(this, &QLineEdit::textChanged, this, [this] {
        dress();
        if (hasFocus()) hints->fill();
    });
    dress();
}

void SearchBox::dress() {
    QFont f = look::font();
    f.setItalic(text().isEmpty());
    if (f != font()) setFont(f);
    QList<QInputMethodEvent::Attribute> l;
    QTextCharFormat blue;
    blue.setForeground(QColor(0x0033aa));
    for (const auto &m : seek::read(text()).marks) l << QInputMethodEvent::Attribute(QInputMethodEvent::TextFormat, m.from - cursorPosition(), m.size, blue);
    QInputMethodEvent e({}, l);
    QCoreApplication::sendEvent(this, &e);
}

void SearchBox::put(const QString &t) {
    {
        const QSignalBlocker b(this);
        setText(t);
    }
    dress();
}

void SearchBox::keep() {
    const QString t = text().trimmed();
    if (t.isEmpty()) return;
    auto g = settings("Explorer");
    auto l = g.readEntry("Searches", QStringList());
    l.removeAll(t), l.prepend(t);
    g.writeEntry("Searches", l.mid(0, 20)), g.sync();
}

void SearchBox::begin() { setFocus(), selectAll(), hints->fill(); }

SearchBox::Edit SearchBox::editing() const {
    static const QRegularExpression rx(QStringLiteral("(?:^|[\\s(])(\\w+):(=?[^\":]*)$"));
    const auto m = rx.match(text().left(cursorPosition()));
    if (!m.hasMatch() || !seek::keys().contains(m.captured(1).toLower()) || m.captured(2).endsWith(u' ')) return {};
    return {m.captured(1).toLower(), m.captured(2), int(m.capturedStart(2))};
}

void SearchBox::paintEvent(QPaintEvent *e) {
    {
        QPainter p(this);
        p.fillRect(rect(), QColor(255, 255, 255, underMouse() || hasFocus() ? 255 : 208));
        p.setPen(QColor(0x5a, 0x6c, 0x80, 200)), p.drawRect(rect().adjusted(0, 0, -1, -1));
        const QRect c = cross();
        if (text().isEmpty()) p.drawPixmap(c.center() - QPoint(7, 7), look::pixmap(look::icon(QStringLiteral("edit-find")), 16, this));
        else {
            if (over) p.fillRect(c.adjusted(0, 1, -1, -1), look::halves(c, 0xffeaf6fd, 0xffd7effc, 0xffbde6fd, 0xffa6d9f4)), p.setPen(QColor(0x3c7fb1)), p.drawRect(c.adjusted(0, 0, -1, -1));
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(QColor(over ? 0x1f4f82 : 0x4a6a8c), 2, Qt::SolidLine, Qt::RoundCap));
            const QPointF m = QRectF(c).center();
            p.drawLine(m - QPointF(3.2, 3.2), m + QPointF(3.2, 3.2)), p.drawLine(m - QPointF(3.2, -3.2), m + QPointF(3.2, -3.2));
        }
    }
    QLineEdit::paintEvent(e);
}

void SearchBox::keyPressEvent(QKeyEvent *e) {
    switch (e->key()) {
    case Qt::Key_Down: if (!hints->isVisible()) hints->fill(); hints->step(1); return;
    case Qt::Key_Up: hints->step(-1); return;
    case Qt::Key_Delete: if (hints->drop()) return; break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (hints->take()) return;
        hints->hide(), keep();
        break;
    case Qt::Key_Escape:
        if (hints->isVisible()) hints->hide();
        else clear();
        return;
    default: break;
    }
    QLineEdit::keyPressEvent(e);
}

void SearchBox::mousePressEvent(QMouseEvent *e) {
    if (cross().contains(e->position().toPoint())) return text().isEmpty() ? begin() : (clear(), setFocus());
    QLineEdit::mousePressEvent(e);
    if (e->button() == Qt::LeftButton) hints->fill();
}

void SearchBox::mouseMoveEvent(QMouseEvent *e) {
    if (const bool now = cross().contains(e->position().toPoint()); now != over) over = now, setCursor(now ? Qt::ArrowCursor : Qt::IBeamCursor), update();
    QLineEdit::mouseMoveEvent(e);
}

void SearchBox::focusOutEvent(QFocusEvent *e) {
    if (e->reason() != Qt::PopupFocusReason) hints->hide();
    QLineEdit::focusOutEvent(e);
}

void SearchBox::hideEvent(QHideEvent *e) { hints->hide(), QLineEdit::hideEvent(e); }
