#pragma once
#include <KFileItem>
#include <QPixmap>
#include <QWidget>

class Folds : public QObject {
    Q_OBJECT
public:
    static Folds *self();
    QPixmap get(const KFileItem &f, int size, const QWidget *w);
Q_SIGNALS:
    void ready(const QString &path);

private:
    struct Fold { QDateTime when; QImage pic; bool done = false; };
    struct Inside { bool empty = false; QStringList files; };
    void next();
    void build(const QString &path, const QStringList &files, const QHash<QString, QPixmap> &found);
    void keep(const QString &path, const QImage &m);
    QCache<QString, Fold> all{160};
    QStringList queue;
    bool busy = false;
};
