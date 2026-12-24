#pragma once
#include "seek.h"
#include <KDirSortFilterProxyModel>

class KDirModel;
class KDirLister;
class KFilePreviewGenerator;
class Nav;
class Strip;
class Shelf;
class BarButton;

class Tiles : public QAbstractScrollArea {
    Q_OBJECT
public:
    struct Tile {
        QString title, note, extra;
        QIcon icon;
        qreal used = -1;
        QVariant data;
        std::function<void()> open;
        std::function<void(QMenu *)> menu;
    };
    struct Group { QString title; QList<Tile> tiles; };
    explicit Tiles(QWidget *parent = nullptr, QSize cell = {240, 62}, int icon = 48);
    void set(QList<Group> g);
    const Tile *current() const;
    bool singleClick = false, captions = false;
    QColor back = Qt::white;
Q_SIGNALS:
    void selectionChanged();

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void leaveEvent(QEvent *) override;
    void keyPressEvent(QKeyEvent *) override;

private:
    void layoutTiles();
    int at(QPoint p) const;
    QList<Group> groups;
    QList<QPair<QRect, Tile>> flat;
    struct Top { QRect r; QString title; int count; };
    int topAt(QPoint p) const;
    QList<Top> heads;
    QSet<QString> shut;
    int hotTop = -1;
    QSize cell;
    int icon, hot = -1, now = -1, tall = 0;
};

class CommandBar : public QWidget {
public:
    explicit CommandBar(QWidget *parent = nullptr);
    void clear();
    QToolButton *add(const QString &text, std::function<void()> go, const QIcon &icon = {}, bool right = false);
    QToolButton *addMenu(const QString &text, std::function<void(QMenu *)> fill, const QIcon &icon = {}, bool right = false);

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QHBoxLayout *left, *right;
};

class Sorted : public KDirSortFilterProxyModel {
    Q_OBJECT
public:
    using KDirSortFilterProxyModel::KDirSortFilterProxyModel;
    Qt::ItemFlags flags(const QModelIndex &i) const override { return KDirSortFilterProxyModel::flags(i) | Qt::ItemIsEditable; }
    QVariant headerData(int s, Qt::Orientation o, int role) const override;
    QVariant data(const QModelIndex &i, int role) const override;
    enum Kind { Plain, Bin, Found };
    void setKind(int k) { kind = k, invalidate(), Q_EMIT headerDataChanged(Qt::Horizontal, 0, columnCount() - 1); }
    static QString field(const KFileItem &f, int column, int kind);
    static QString heading(int column, int kind);
    void sort(int column, Qt::SortOrder order) override;
    static int compare(const KFileItem &a, const KFileItem &b, int column, int kind);
    int kind = Plain, by = 0;

protected:
    bool subSortLessThan(const QModelIndex &a, const QModelIndex &b) const override;
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override;
};

class Hits : public QAbstractTableModel {
    Q_OBJECT
public:
    explicit Hits(QObject *parent);
    enum { Where = Qt::UserRole + 40, Line, Tail };
    struct Row { KFileItem item; QString where, line; };
    struct Again { QRect r; QString text, icon; int id; };
    QList<Row> rows;
    QUrl in;
    bool deep = false;
    int hot = 0;

    void clear();
    void add(const QList<seek::Hit> &l);
    void end(int gap, int links);
    void picture(const QUrl &u, const QPixmap &p);
    KFileItemList blank(int size);
    QList<Again> again(const QRect &row, int part, const QFontMetrics &fm) const;

    int rowCount(const QModelIndex &p = {}) const override { return p.isValid() ? 0 : int(rows.size()) + gap + links; }
    int columnCount(const QModelIndex & = {}) const override;
    Qt::ItemFlags flags(const QModelIndex &i) const override;
    QVariant data(const QModelIndex &i, int role) const override;
    QVariant headerData(int s, Qt::Orientation o, int role) const override;
    QMimeData *mimeData(const QModelIndexList &l) const override;
    QStringList mimeTypes() const override { return {QStringLiteral("text/uri-list")}; }
    Qt::DropActions supportedDragActions() const override { return Qt::CopyAction | Qt::MoveAction | Qt::LinkAction; }
    void sort(int column, Qt::SortOrder order) override;

private:
    mutable QHash<QUrl, QIcon> icons;
    QSet<QUrl> asked;
    int gap = 0, links = 0, size = 0;
};

struct Choice {
    enum Kind { Open, Save, Folder } kind = Open;
    struct Filter { QString name; QStringList globs, mimes; };
    QString title, name;
    bool multiple = false;
    QList<Filter> filters;
    int filter = 0;
    std::function<void(const QList<QUrl> &, int)> done;
    bool anywhere = false;
};

void choose(const Choice &c, const QString &at);

class Explorer : public QWidget {
    Q_OBJECT
    Q_PROPERTY(QUrl url MEMBER url)
public:
    enum Mode { Huge, Large, Medium, Small, List, Details, Tile, Content };
    explicit Explorer(const QUrl &start);
    ~Explorer() override;
    void go(const QUrl &u, bool remember = true);
    void reload();
    void choose(const Choice &c);
    void choose(QList<QUrl> l);
    QUrl url;
    static constexpr int StripHeight = 33;
    void options();
    void everywhere(bool on);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void showEvent(QShowEvent *) override;
    bool event(QEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;
    void mousePressEvent(QMouseEvent *) override;

private:
    friend class Strip;
    void place(const QUrl &u, bool focus = true);
    void build();
    void setMode(Mode m, bool remember = true);
    QAbstractItemView *view() const;
    KFileItemList selected() const;
    KFileItem item(const QModelIndex &i) const;
    void openItems(const KFileItemList &l, bool fresh = false);
    void contextMenu(QPoint global);
    void commands();
    void details();
    void preview();
    void search(const QString &text, bool deep = false);
    void saveSearch();
    void again(int id);
    void portraits();
    void busy(bool on);
    void finish();
    void level();
    QModelIndex find(const QUrl &u) const;
    void rename();
    void made(const QUrl &u);
    void organize(QMenu *m);
    void viewMenu(QMenu *m);
    void sortMenu(QMenu *m);
    void groupMenu(QMenu *m);
    void arrangeMenu(QMenu *m);
    void arrange(int by);
    void gather();
    void fetch(const QUrl &u, std::function<void()> done);
    void press(QMouseEvent *e, int group);
    QString spot(const char *k) const;
    bool flat() const;
    void columns(int set);
    int music() const;
    void keepColumns();
    void columnMenu(QPoint global);
    void showTiles();
    void menus();
    void fold();
    void columnChoice();
    void send(Qt::DropAction how);
    bool files() const;
    void accept();
    void narrow(int filter);
    void closeEvent(QCloseEvent *) override;

    Strip *strip;
    QMenuBar *menu;
    QTimer hover;
    QPersistentModelIndex under;
    bool alone = false;
    CommandBar *bar;
    Nav *nav;
    QSplitter *split;
    QStackedWidget *stack;
    QWidget *listPage, *library;
    QLabel *libraryName, *libraryNote, *empty;
    BarButton *arrangeButton;
    QListView *list;
    QTreeView *tree;
    Tiles *tiles;
    QWidget *control = nullptr;
    QWidget *foot, *side;
    QLabel *sidePicture;
    QPlainTextEdit *sideText;
    KDirModel *model;
    KDirLister *lister;
    Sorted *sorted;
    Hits *results;
    Shelf *shelf;
    int arranged = -1;
    QList<QUrl> held;
    int scrolled = 0;
    bool moving = false, listed = false;
    QPersistentModelIndex hotHead;
    QUrl hunting;
    QTimer spin;
    KFilePreviewGenerator *thumbs;
    Mode mode = Details;
    QList<QUrl> back;
    int at = -1, headed = -1;
    bool searching = false;
    QUrl pending;
    QList<QUrl> fresh;
    std::shared_ptr<std::atomic_bool> hunt;
    QTimer typing, footer;
    QFileSystemWatcher rootWatch;
    std::unique_ptr<Choice> choice;
    QComboBox *kinds = nullptr;
    QLineEdit *name = nullptr;
};

QWidget *controlPage(const QString &id, Explorer *w);
bool controlDialog(const QString &id);
void securityScreen();
