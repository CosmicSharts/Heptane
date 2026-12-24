#pragma once
#include "../tags/fields.h"
#include <KFileItem>
#include <QObject>

namespace tags {
using Tags = QHash<int, QString>;
using Facts = QList<QPair<QString, QString>>;

class News : public QObject {
    Q_OBJECT
Q_SIGNALS:
    void read();
};
News *news();

bool any(const KFileItem &f);
Tags of(const KFileItem &f, int wait = 0);
QString text(const Tags &t, int field);
QString heading(int field);
Facts facts(const KFileItem &f, int wait = 0);
int compare(const KFileItem &a, const KFileItem &b, int field);
QDateTime taken(const KFileItem &f);
std::pair<qint64, QString> key(const KFileItem &f, int field);
}
