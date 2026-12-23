#pragma once
#include "../lib/look.h"

class Saver {
public:
    virtual ~Saver() = default;
    virtual QRegion step(qreal dt) = 0;
    virtual void paint(QPainter *p) = 0;
    virtual bool solid() const { return true; }
    virtual void resize(QSize s) { size = s; }
    QSize size;

    static const QList<std::pair<QString, QString>> &all();
    static std::unique_ptr<Saver> make(const QString &id);
};
