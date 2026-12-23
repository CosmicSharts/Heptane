#pragma once
#include <QtCore>

namespace world {

using List = QList<QPair<QString, QString>>;

inline QString title(const QLocale &k) { return QStringLiteral("%1 (%2)").arg(QLocale::languageToString(k.language()), QLocale::territoryToString(k.territory())); }

inline List formats() {
    List all;
    QFile f(QStringLiteral("/usr/share/i18n/SUPPORTED"));
    if (!f.open(QIODevice::ReadOnly)) return all;
    for (const auto &l : QString::fromLatin1(f.readAll()).split(u'\n')) {
        const QString id = l.section(u' ', 0, 0), base = id.section(u'.', 0, 0);
        const QLocale k(base);
        if (l.endsWith(u" UTF-8") && !id.contains(u'@') && k.name() == base) all << qMakePair(title(k), id);
    }
    std::ranges::sort(all);
    return all;
}

inline List keyboards() {
    List all;
    QFile f(QStringLiteral("/usr/share/X11/xkb/rules/evdev.lst"));
    if (!f.open(QIODevice::ReadOnly)) return all;
    QString part;
    for (const auto &raw : QString::fromUtf8(f.readAll()).split(u'\n')) {
        const QString l = raw.trimmed(), id = l.section(u' ', 0, 0), rest = l.section(u' ', 1).trimmed();
        if (l.startsWith(u'!')) part = rest;
        else if (part == u"layout" && id != u"custom" && !rest.isEmpty()) all << qMakePair(rest, id);
        else if (part == u"variant" && !rest.isEmpty()) all << qMakePair(rest.section(QStringLiteral(": "), 1), rest.section(u':', 0, 0) + u':' + id);
    }
    std::ranges::sort(all);
    return all;
}

inline List zones() {
    QList<QPair<int, QByteArray>> all;
    const auto now = QDateTime::currentDateTimeUtc();
    for (const auto &z : QTimeZone::availableTimeZoneIds())
        if (z.contains('/') && !z.startsWith("Etc/") && !z.startsWith("SystemV")) all << qMakePair(QTimeZone(z).offsetFromUtc(now), z);
    std::ranges::sort(all);
    List out{{QStringLiteral("(UTC) Coordinated Universal Time"), QStringLiteral("Etc/UTC")}};
    for (const auto &[off, id] : std::as_const(all))
        out << qMakePair(QStringLiteral("(UTC%1%2:%3) %4").arg(off < 0 ? u'-' : u'+').arg(std::abs(off) / 3600, 2, 10, QChar('0')).arg(std::abs(off) / 60 % 60, 2, 10, QChar('0')).arg(QString::fromLatin1(id).section(u'/', 1).replace(u'_', u' ').replace(u'/', QStringLiteral(", "))), QString::fromLatin1(id));
    return out;
}

inline QString zoneOf(const QString &country) {
    QFile f(QStringLiteral("/usr/share/zoneinfo/zone.tab"));
    if (f.open(QIODevice::ReadOnly))
        for (const auto &l : QString::fromLatin1(f.readAll()).split(u'\n'))
            if (l.startsWith(country + u'\t')) return l.section(u'\t', 2, 2);
    return QStringLiteral("Etc/UTC");
}

}
