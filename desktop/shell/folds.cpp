#include "folds.h"
#include "files.h"
#include <KIO/PreviewJob>
#include <QtConcurrent>

static constexpr int Side = 512;

static const QImage &layer(bool front) {
    static const QImage l[]{QImage(QStringLiteral("/usr/share/heptane/folder/back.png")), QImage(QStringLiteral("/usr/share/heptane/folder/front.png"))};
    return l[front];
}

Folds *Folds::self() {
    static auto *f = new Folds;
    return f;
}

QPixmap Folds::get(const KFileItem &f, int size, const QWidget *w) {
    if (size < 48 || !f.isLocalFile() || files::option("NoThumbs")) return {};
    const QString path = f.localPath();
    const QDateTime when = f.time(KFileItem::ModificationTime);
    auto *x = all.object(path);
    if (!x || x->when != when) {
        if (files::iconFor(f.url()).name() != u"folder") return {};
        const QImage old = x ? x->pic : QImage();
        all.insert(path, new Fold{when, old}), queue.removeAll(path), queue.prepend(path), next();
        x = all.object(path);
    }
    if (!x || x->pic.isNull()) return {};
    const qreal d = w->devicePixelRatioF();
    const QString key = QStringLiteral("fold%1:%2:%3:%4").arg(size).arg(d).arg(x->pic.cacheKey()).arg(path);
    QPixmap m;
    if (QPixmapCache::find(key, &m)) return m;
    m = QPixmap::fromImage(x->pic.scaled(QSize(size, size) * d, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    m.setDevicePixelRatio(d), QPixmapCache::insert(key, m);
    return m;
}

void Folds::keep(const QString &path, const QImage &m) {
    if (auto *x = all.object(path)) x->pic = m, x->done = true;
    busy = false, Q_EMIT ready(path), next();
}

void Folds::next() {
    if (busy || queue.isEmpty()) return;
    busy = true;
    const QString path = queue.takeFirst();
    QtConcurrent::run([path] {
        Inside in{true, {}};
        QDirIterator it(path, QDir::AllEntries | QDir::NoDotAndDotDot);
        QStringList names, plain;
        for (int n = 0; n < 500 && it.hasNext(); ++n) {
            const QFileInfo i = it.nextFileInfo();
            in.empty = false;
            if (i.isFile() && i.size() && i.suffix() != u"desktop") names << i.fileName();
        }
        std::ranges::sort(names, [](const QString &a, const QString &b) { return a.compare(b, Qt::CaseInsensitive) < 0; });
        const QMimeDatabase db;
        for (const auto &n : std::as_const(names)) {
            const QString m = db.mimeTypeForFile(n, QMimeDatabase::MatchExtension).name();
            (m.startsWith(u"image/") || m.startsWith(u"video/") ? in.files : plain) << path + u'/' + n;
            if (in.files.size() == 2) break;
        }
        while (in.files.size() < 2 && !plain.isEmpty()) in.files << plain.takeFirst();
        return in;
    }).then(this, [this, path](const Inside &in) {
        if (in.empty) return build(path, {}, {});
        if (in.files.isEmpty()) return keep(path, {});
        KFileItemList l;
        for (const auto &f : in.files) l << KFileItem(QUrl::fromLocalFile(f));
        auto found = std::make_shared<QHash<QString, QPixmap>>();
        auto *job = new KIO::PreviewJob(l, QSize(320, 320));
        job->setScaleType(KIO::PreviewJob::ScaledAndCached);
        connect(job, &KIO::PreviewJob::gotPreview, this, [found](const KFileItem &f, const QPixmap &p) { found->insert(f.localPath(), p); });
        connect(job, &KJob::finished, this, [=, this, files = in.files] { build(path, files, *found); });
    });
}

void Folds::build(const QString &path, const QStringList &files, const QHash<QString, QPixmap> &found) {
    if (layer(false).isNull()) return keep(path, {});
    static const QPolygonF quads[]{QPolygonF({{0.2323, 0.1473}, {0.8582, 0.1693}, {0.8454, 0.7972}, {0.2415, 0.7534}}), QPolygonF({{0.2166, 0.1554}, {0.8089, 0.1975}, {0.7975, 0.8487}, {0.2264, 0.7653}})};
    QImage out = layer(false).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const int n = int(files.size());
    for (int k = 0; k < n; ++k) {
        const QString &f = files[n - 1 - k];
        QPolygonF q = quads[n == 1 ? 1 : k];
        for (auto &c : q) c *= Side;
        QTransform t;
        if (!QTransform::quadToQuad(QPolygonF({{0, 0}, {400, 0}, {400, 400}, {0, 400}}), q, t)) continue;
        const QPixmap m = found.value(f);
        const bool land = m.width() > m.height(), page = !QMimeDatabase().mimeTypeForFile(f, QMimeDatabase::MatchExtension).name().contains(QRegularExpression(QStringLiteral("^(image|video)/")));
        const QSizeF fit = m.isNull() ? QSizeF(310, 400) : land ? QSizeF(400, 330) : QSizeF(m.size()).scaled(400, 400, Qt::KeepAspectRatio);
        const QRectF r(400 - fit.width(), 400 - fit.height(), fit.width(), fit.height()), in = page ? r : r.adjusted(7, 7, -7, -7);
        p.setTransform(t);
        for (int s = 5; s; --s) p.fillRect(r.adjusted(-s, -s, s * 1.6, 0), QColor(30, 20, 0, 14));
        p.fillRect(r, Qt::white);
        if (!m.isNull()) {
            const QSizeF from = in.size().scaled(m.size(), Qt::KeepAspectRatio);
            p.drawPixmap(in, m, QRectF(QPointF(std::clamp(m.width() / 2. - from.width() * .7, 0., m.width() - from.width()), (m.height() - from.height()) / 2), from));
        } else p.drawPixmap(QRectF(r.right() - 190, r.top() + 40, 160, 160), look::icon(KFileItem(QUrl::fromLocalFile(f)).iconName(), QStringLiteral("text-x-generic")).pixmap(128), QRectF(0, 0, 128, 128));
        QLinearGradient g(r.topLeft(), r.topRight());
        g.setColorAt(0, QColor(60, 40, 0, 70)), g.setColorAt(.55, QColor(60, 40, 0, 10)), g.setColorAt(1, Qt::transparent), p.fillRect(r, g);
        p.resetTransform();
    }
    p.drawImage(0, 0, layer(true));
    p.end();
    keep(path, out.scaled(256, 256, Qt::KeepAspectRatio, Qt::SmoothTransformation));
}
