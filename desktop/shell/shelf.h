#pragma once
#include <KFileItem>
#include <QAbstractTableModel>
#include <QItemSelection>
#include <QSet>

class Shelf : public QAbstractTableModel {
    Q_OBJECT
public:
    enum { Head = Qt::UserRole + 60 };
    enum By { None = -1, Flat = 99, Month, Day, Year };
    using Key = std::pair<qint64, QString>;
    struct Group { qint64 order; QString title; QList<int> rows; };
    using QAbstractTableModel::QAbstractTableModel;

    void over(QAbstractItemModel *m);
    void group(int by, Qt::SortOrder way);
    struct Sieve { QSet<QString> titles; QDate from, to; };
    void filter(int column, const Sieve &s);
    void fold(int g);
    void foldAll(bool on);
    void again();
    int count() const;
    bool grouped() const { return by != None && by != Flat; }
    bool folded(int g) const { return shut.contains(groups[g].title); }
    QItemSelection items(int g) const;
    QModelIndex from(const QModelIndex &i) const;
    QModelIndex to(const QModelIndex &i) const;
    QList<std::pair<Key, KFileItem>> keys(int column) const;
    static Key key(const KFileItem &f, int by, int kind);
    static bool dated(int by, int kind = 0);
    static QDateTime when(const KFileItem &f, int by, int kind);

    QAbstractItemModel *source = nullptr;
    QList<Group> groups;
    QHash<int, Sieve> only;
    int by = None, kind = 0;
    Qt::SortOrder way = Qt::AscendingOrder;

    int rowCount(const QModelIndex &p = {}) const override { return p.isValid() || !source ? 0 : plain() ? source->rowCount() : int(lines.size()); }
    int columnCount(const QModelIndex & = {}) const override;
    Qt::ItemFlags flags(const QModelIndex &i) const override;
    QVariant data(const QModelIndex &i, int role) const override;
    QVariant headerData(int s, Qt::Orientation o, int role) const override;
    QMimeData *mimeData(const QModelIndexList &l) const override;
    QStringList mimeTypes() const override { return source ? source->mimeTypes() : QStringList(); }
    Qt::DropActions supportedDragActions() const override { return Qt::CopyAction | Qt::MoveAction | Qt::LinkAction; }
    void sort(int column, Qt::SortOrder order) override { if (source) source->sort(column, order); }

private:
    struct Line { int group, row; };
    bool plain() const { return !grouped() && only.isEmpty(); }
    void build();
    void reset() { beginResetModel(), build(), endResetModel(); }
    QList<Line> lines;
    QList<int> places;
    int total = 0;
    QSet<QString> shut;
    QModelIndexList held;
    QList<QPersistentModelIndex> kept;
};
