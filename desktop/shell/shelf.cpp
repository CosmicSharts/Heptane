#include "shelf.h"
#include "explorer.h"
#include "tags.h"
#include <KDirModel>

static KFileItem file(const QModelIndex &x) { return x.data(KDirModel::FileItemRole).value<KFileItem>(); }

void Shelf::over(QAbstractItemModel *m) {
    if (source == m) return;
    using M = QAbstractItemModel;
    beginResetModel();
    if (source) source->disconnect(this);
    source = m;
    connect(m, &M::rowsAboutToBeInserted, this, [this](const QModelIndex &p, int a, int b) { if (!p.isValid() && plain()) beginInsertRows({}, a, b); });
    connect(m, &M::rowsInserted, this, [this](const QModelIndex &p) { if (!p.isValid()) plain() ? endInsertRows() : reset(); });
    connect(m, &M::rowsAboutToBeRemoved, this, [this](const QModelIndex &p, int a, int b) { if (!p.isValid() && plain()) beginRemoveRows({}, a, b); });
    connect(m, &M::rowsRemoved, this, [this](const QModelIndex &p) { if (!p.isValid()) plain() ? endRemoveRows() : reset(); });
    connect(m, &M::modelAboutToBeReset, this, [this] { beginResetModel(); });
    connect(m, &M::modelReset, this, [this] { build(), endResetModel(); });
    connect(m, &M::dataChanged, this, [this](const QModelIndex &a, const QModelIndex &b) {
        if (a.parent().isValid() || !rowCount()) return;
        plain() ? Q_EMIT dataChanged(index(a.row(), 0), index(b.row(), columnCount() - 1)) : Q_EMIT dataChanged(index(0, 0), index(rowCount() - 1, columnCount() - 1));
    });
    connect(m, &M::layoutAboutToBeChanged, this, [this] {
        if (!plain()) return;
        Q_EMIT layoutAboutToBeChanged();
        held = persistentIndexList();
        for (const auto &i : std::as_const(held)) kept << source->index(i.row(), 0);
    });
    connect(m, &M::layoutChanged, this, [this] {
        if (!plain()) return reset();
        for (int i = 0; i < held.size(); ++i) changePersistentIndex(held[i], kept[i].isValid() ? index(kept[i].row(), held[i].column()) : QModelIndex());
        held.clear(), kept.clear();
        Q_EMIT layoutChanged();
    });
    build();
    endResetModel();
}

void Shelf::group(int b, Qt::SortOrder w) {
    if (b == by && w == way) return;
    beginResetModel();
    if (b != by) shut.clear();
    by = b, way = w;
    build();
    endResetModel();
}

void Shelf::filter(int column, const Sieve &s) {
    beginResetModel();
    if (s.titles.isEmpty() && !s.from.isValid()) only.remove(column);
    else only[column] = s;
    build();
    endResetModel();
}

void Shelf::fold(int g) {
    const QString t = groups[g].title;
    beginResetModel();
    if (!shut.remove(t)) shut.insert(t);
    build();
    endResetModel();
}

void Shelf::again() {
    const auto media = [](int c) { return c >= tags::Track && c != Flat; };
    if (media(by) || std::ranges::any_of(only.keys(), media)) reset();
}

void Shelf::foldAll(bool on) {
    beginResetModel();
    shut.clear();
    if (on) for (const auto &g : std::as_const(groups)) shut.insert(g.title);
    build();
    endResetModel();
}

void Shelf::build() {
    groups.clear(), lines.clear(), places.clear(), total = 0;
    if (plain() || !source) return;
    const int n = source->rowCount();
    places.fill(-1, n);
    QHash<QString, int> at;
    QList<int> tail;
    for (int r = 0; r < n; ++r) {
        const auto x = source->index(r, 0);
        if (x.data(Hits::Tail).isValid()) { tail << r; continue; }
        const auto f = file(x);
        bool in = true;
        for (auto i = only.cbegin(); in && i != only.cend(); ++i) {
            in = i->titles.contains(key(f, i.key(), kind).second);
            if (const QDate d = i->from.isValid() ? when(f, i.key(), kind).date() : QDate(); d.isValid()) in |= d >= i->from && d <= i->to;
        }
        if (!in) continue;
        ++total;
        if (!grouped()) { places[r] = int(lines.size()), lines << Line{-1, r}; continue; }
        const auto [order, title] = key(f, by, kind);
        auto g = at.constFind(title);
        if (g == at.cend()) g = at.insert(title, int(groups.size())), groups << Group{order, title, {}};
        groups[*g].rows << r;
    }
    std::ranges::stable_sort(groups, [this](const Group &a, const Group &b) {
        const int d = a.order < b.order ? -1 : a.order > b.order ? 1 : a.title.localeAwareCompare(b.title);
        return way == Qt::AscendingOrder ? d < 0 : d > 0;
    });
    for (int g = 0; g < groups.size(); ++g) {
        lines << Line{g, -1};
        if (!folded(g)) for (int r : std::as_const(groups[g].rows)) places[r] = int(lines.size()), lines << Line{g, r};
    }
    for (int r : tail) places[r] = int(lines.size()), lines << Line{-1, r};
}

int Shelf::count() const {
    if (!plain()) return total;
    const auto *h = qobject_cast<const Hits *>(source);
    return h ? int(h->rows.size()) : source->rowCount();
}

QItemSelection Shelf::items(int g) const {
    for (int i = 0; i < lines.size(); ++i)
        if (lines[i].group == g && lines[i].row < 0) return folded(g) ? QItemSelection() : QItemSelection(index(i + 1, 0), index(i + int(groups[g].rows.size()), columnCount() - 1));
    return {};
}

QModelIndex Shelf::to(const QModelIndex &i) const {
    if (!i.isValid() || !source) return {};
    const int c = i.column() < KDirModel::ColumnCount ? i.column() : 0;
    return plain() ? source->index(i.row(), c) : lines[i.row()].row < 0 ? QModelIndex() : source->index(lines[i.row()].row, c);
}

QModelIndex Shelf::from(const QModelIndex &i) const {
    if (!i.isValid()) return {};
    const int r = plain() ? i.row() : places.value(i.row(), -1);
    return r < 0 ? QModelIndex() : index(r, i.column());
}

int Shelf::columnCount(const QModelIndex &) const { return tags::End; }

Qt::ItemFlags Shelf::flags(const QModelIndex &i) const {
    if (!i.isValid()) return Qt::ItemIsDropEnabled;
    const auto s = to(i.siblingAtColumn(0));
    return s.isValid() ? source->flags(s) : Qt::NoItemFlags;
}

QVariant Shelf::data(const QModelIndex &i, int role) const {
    if (!i.isValid()) return {};
    if (!plain() && lines[i.row()].row < 0) return role == Head ? QVariant(lines[i.row()].group + 1) : role == Qt::DisplayRole && !i.column() ? QVariant(groups[lines[i.row()].group].title) : QVariant();
    if (i.column() >= KDirModel::ColumnCount && role != KDirModel::FileItemRole) return role == Qt::DisplayRole ? QVariant(Sorted::field(file(to(i)), i.column(), kind)) : QVariant();
    return role == Head ? QVariant() : to(i).data(role);
}

QVariant Shelf::headerData(int s, Qt::Orientation o, int role) const { return o == Qt::Horizontal && role == Qt::DisplayRole ? QVariant(Sorted::heading(s, kind)) : QVariant(); }

QMimeData *Shelf::mimeData(const QModelIndexList &l) const {
    QModelIndexList s;
    for (const auto &i : l) if (!i.column()) s << to(i);
    return source->mimeData(s);
}

bool Shelf::dated(int by, int kind) {
    using K = KDirModel;
    return by == K::ModifiedTime || by == K::Group || (by == K::Permissions && kind == Sorted::Plain) || (by == K::Owner && kind == Sorted::Bin) || by == tags::Taken || by == Month || by == Day || by == Year;
}

QDateTime Shelf::when(const KFileItem &f, int by, int kind) {
    using K = KDirModel;
    if (by == tags::Taken) return tags::taken(f);
    if (by == Month || by == Day || by == Year) if (const auto t = tags::taken(f); t.isValid()) return t;
    return by == K::Owner && kind == Sorted::Bin ? files::buried(f) : f.time(by == K::Group ? KFileItem::CreationTime : by == K::Permissions ? KFileItem::AccessTime : KFileItem::ModificationTime);
}

QList<std::pair<Shelf::Key, KFileItem>> Shelf::keys(int column) const {
    QMap<Key, KFileItem> m;
    for (int r = 0; r < source->rowCount(); ++r)
        if (const auto f = file(source->index(r, 0)); !f.isNull()) if (const Key k = key(f, column, kind); !m.contains(k)) m[k] = f;
    QList<std::pair<Key, KFileItem>> l;
    for (auto i = m.cbegin(); i != m.cend(); ++i) l.emplaceBack(i.key(), i.value());
    std::ranges::stable_sort(l, [](const auto &a, const auto &b) { return a.first.first != b.first.first ? a.first.first < b.first.first : a.first.second.localeAwareCompare(b.first.second) < 0; });
    return l;
}

Shelf::Key Shelf::key(const KFileItem &f, int by, int kind) {
    const auto none = [] { return Key{-1, tr("Unspecified")}; };
    const auto span = [&](const QDateTime &t) -> Key {
        if (!t.isValid()) return none();
        const QDate d = t.date(), now = QDate::currentDate(), week = now.addDays(-((now.dayOfWeek() - QLocale().firstDayOfWeek() + 7) % 7)), last = now.addMonths(-1);
        if (d > now) return {9, tr("Later")};
        if (d == now) return {8, tr("Today")};
        if (d == now.addDays(-1)) return {7, tr("Yesterday")};
        if (d >= week) return {6, tr("Earlier this week")};
        if (d >= week.addDays(-7)) return {5, tr("Last week")};
        if (d.year() == now.year() && d.month() == now.month()) return {4, tr("Earlier this month")};
        if (d.year() == last.year() && d.month() == last.month()) return {3, tr("Last month")};
        if (d.year() == now.year()) return {2, tr("Earlier this year")};
        return {1, tr("A long time ago")};
    };
    using K = KDirModel;
    if (by == Month || by == Day || by == Year) {
        const QDate d = when(f, by, kind).date();
        if (!d.isValid()) return none();
        return by == Year ? Key{d.year(), QString::number(d.year())} : by == Month ? Key{d.year() * 12 + d.month(), QLocale().toString(d, QStringLiteral("MMMM yyyy"))} : Key{d.toJulianDay(), QLocale().toString(d, QLocale::LongFormat)};
    }
    if (dated(by, kind)) return span(when(f, by, kind));
    if (by == K::Name) {
        const QString s = files::title(f).normalized(QString::NormalizationForm_D);
        const QChar c = s.isEmpty() ? QChar() : s[0].toUpper();
        if (c.isDigit()) return {0, tr("0 - 9")};
        return c < u'A' || c > u'Z' ? Key{4, tr("Other")} : c <= u'H' ? Key{1, tr("A - H")} : c <= u'P' ? Key{2, tr("I - P")} : Key{3, tr("Q - Z")};
    }
    if (by == K::Size) {
        if (f.isDir()) return none();
        static const std::pair<quint64, QString> steps[] = {{1, tr("Empty (0 KB)")}, {10 << 10, tr("Tiny (0 - 10 KB)")}, {100 << 10, tr("Small (10 - 100 KB)")}, {1 << 20, tr("Medium (100 KB - 1 MB)")}, {16 << 20, tr("Large (1 - 16 MB)")}, {128 << 20, tr("Huge (16 - 128 MB)")}};
        for (int i = 0; i < 6; ++i) if (f.size() < steps[i].first) return {i, steps[i].second};
        return {6, tr("Gigantic (> 128 MB)")};
    }
    if (by >= tags::Track) return tags::key(f, by);
    const QString t = Sorted::field(f, by, kind);
    return t.isEmpty() ? none() : Key{0, t};
}
