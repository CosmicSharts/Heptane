#include "fields.h"
#include <KZip>
#include <QFile>
#include <QMap>
#include <QXmlStreamReader>
#include <exiv2/exiv2.hpp>
#include <iostream>
#include <poll.h>
#include <unistd.h>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

using Tags = QMap<int, QString>;

static void media(const QByteArray &path, Tags &t) {
    AVFormatContext *c = nullptr;
    AVDictionary *o = nullptr;
    av_dict_set(&o, "protocol_whitelist", "file", 0);
    const int r = avformat_open_input(&c, ("file:" + path).constData(), nullptr, &o);
    av_dict_free(&o);
    if (r < 0) return;
    auto ready = [&] {
        for (unsigned i = 0; i < c->nb_streams; ++i) if (const auto *p = c->streams[i]->codecpar; p->codec_type == AVMEDIA_TYPE_VIDEO && !p->width) return false;
        return c->nb_streams && c->duration > 0;
    };
    if (!ready()) c->max_analyze_duration = AV_TIME_BASE, avformat_find_stream_info(c, nullptr);
    auto take = [&](AVDictionary *d) {
        static const std::pair<const char *, int> names[] = {{"title", tags::Title}, {"artist", tags::Artist}, {"album", tags::Album}, {"album_artist", tags::AlbumArtist}, {"genre", tags::Genre}, {"track", tags::Track}, {"date", tags::Year}};
        for (auto [n, f] : names) if (const auto *e = av_dict_get(d, n, nullptr, 0); e && !t.contains(f)) t[f] = QString::fromUtf8(e->value).trimmed();
    };
    take(c->metadata);
    if (c->duration > 0) t[tags::Length] = QString::number((c->duration + AV_TIME_BASE / 2) / AV_TIME_BASE);
    qint64 rate = c->bit_rate;
    for (unsigned i = 0; i < c->nb_streams; ++i) {
        const auto *s = c->streams[i];
        if (s->disposition & AV_DISPOSITION_ATTACHED_PIC) continue;
        if (s->codecpar->codec_type == AVMEDIA_TYPE_VIDEO && !t.contains(tags::Dimensions)) {
            t[tags::Dimensions] = QStringLiteral("%1 x %2").arg(s->codecpar->width).arg(s->codecpar->height);
            if (s->avg_frame_rate.num && s->avg_frame_rate.den) t[tags::Frames] = QString::number(qRound(av_q2d(s->avg_frame_rate)));
        } else if (s->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) {
            take(s->metadata);
            if (s->codecpar->bit_rate) rate = s->codecpar->bit_rate;
        }
    }
    if (rate > 0 && !t.contains(tags::Dimensions)) t[tags::Rate] = QString::number((rate + 500) / 1000);
    if (t.contains(tags::Track)) t[tags::Track] = t[tags::Track].section(u'/', 0, 0);
    if (t.contains(tags::Year)) t[tags::Year] = t[tags::Year].left(4);
    avformat_close_input(&c);
}

static void photo(const QByteArray &path, Tags &t) {
    const auto i = Exiv2::ImageFactory::open(path.toStdString());
    i->readMetadata();
    if (i->pixelWidth()) t[tags::Dimensions] = QStringLiteral("%1 x %2").arg(i->pixelWidth()).arg(i->pixelHeight());
    const auto &e = i->exifData();
    auto exif = [&](const char *k) -> const Exiv2::Exifdatum * { const auto x = e.findKey(Exiv2::ExifKey(k)); return x == e.end() || !x->count() ? nullptr : &*x; };
    auto text = [&](const char *k) { const auto *x = exif(k); return x ? QString::fromStdString(x->toString()).trimmed() : QString(); };
    QString d = text("Exif.Photo.DateTimeOriginal");
    if (d.size() >= 19) d[4] = d[7] = u'-', d[10] = u'T', t[tags::Taken] = d.left(19);
    const QString maker = text("Exif.Image.Make"), kind = text("Exif.Image.Model");
    t[tags::Camera] = kind.startsWith(maker.section(u' ', 0, 0), Qt::CaseInsensitive) ? kind : (maker + u' ' + kind).trimmed();
    if (const auto *x = exif("Exif.Photo.FNumber"); x && x->toFloat() > 0) t[tags::Stop] = QStringLiteral("f/%1").arg(double(x->toFloat()), 0, 'g', 3);
    if (const auto *x = exif("Exif.Photo.ExposureTime"); x && x->toFloat() > 0) t[tags::Exposure] = x->toFloat() < 1 ? QStringLiteral("1/%1").arg(qRound(1 / x->toFloat())) : QString::number(double(x->toFloat()), 'g', 3);
    if (const auto *x = exif("Exif.Photo.ISOSpeedRatings")) t[tags::Iso] = QString::number(x->toInt64());
    if (const auto *x = exif("Exif.Photo.FocalLength"); x && x->toFloat() > 0) t[tags::Focal] = QString::number(qRound(x->toFloat()));
    t[tags::Authors] = text("Exif.Image.Artist");
    QStringList words;
    for (const auto &x : i->xmpData()) {
        const std::string k = x.key();
        if (k == "Xmp.dc.subject") for (size_t n = 0; n < x.count(); ++n) words << QString::fromStdString(x.toString(n));
        else if (k == "Xmp.dc.title" && x.count()) t[tags::Title] = QString::fromStdString(x.toString(0)).remove(QStringLiteral("lang=\"x-default\" "));
    }
    if (words.isEmpty()) for (const auto &x : i->iptcData()) if (x.key() == "Iptc.Application2.Keywords") words << QString::fromStdString(x.toString());
    t[tags::Words] = words.join(QStringLiteral("; "));
}

static void paper(const QByteArray &path, Tags &t) {
    KZip z(QFile::decodeName(path));
    if (!z.open(QIODevice::ReadOnly)) return;
    const auto *f = z.directory()->file(QStringLiteral("docProps/core.xml"));
    if (!f) f = z.directory()->file(QStringLiteral("meta.xml"));
    if (!f || f->size() > 1 << 20) return;
    QXmlStreamReader x(f->data());
    QStringList words;
    while (!x.atEnd()) {
        if (!x.readNextStartElement() && x.tokenType() != QXmlStreamReader::StartElement) continue;
        const auto n = x.name();
        const int k = n == u"title" ? tags::Title : n == u"creator" || n == u"initial-creator" ? tags::Authors : 0;
        if (k) t[k] = x.readElementText(QXmlStreamReader::SkipChildElements);
        else if (n == u"keywords" || n == u"keyword") words << x.readElementText(QXmlStreamReader::SkipChildElements);
    }
    words.removeAll(QString());
    t[tags::Words] = words.join(QStringLiteral("; "));
}

int main() {
    av_log_set_level(AV_LOG_QUIET);
    Exiv2::LogMsg::setLevel(Exiv2::LogMsg::mute);
    std::ios::sync_with_stdio(false);
    std::string l;
    for (pollfd p{0, POLLIN, 0};;) {
        if (std::cin.rdbuf()->in_avail() <= 0 && poll(&p, 1, 60000) <= 0) return 0;
        if (!std::getline(std::cin, l)) return 0;
        const char kind = l.empty() ? 0 : l[0];
        const QByteArray path = QByteArray::fromStdString(l.substr(l.empty() ? 0 : 1));
        Tags t;
        try {
            if (kind == 'm') media(path, t);
            else if (kind == 'p') photo(path, t);
            else if (kind == 'd') paper(path, t);
        } catch (...) {}
        QByteArray out;
        for (auto i = t.cbegin(); i != t.cend(); ++i) if (!i->isEmpty()) out += QByteArray::number(i.key()) + '=' + i->simplified().left(400).toUtf8() + '\t';
        std::cout << out.constData() << std::endl;
    }
}
