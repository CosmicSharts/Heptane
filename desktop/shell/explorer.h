#pragma once
#include "files.h"
#include <KDirSortFilterProxyModel>
#include <QStandardItemModel>

class KDirModel;
class KDirLister;
class KFilePreviewGenerator;
class Nav;
class Strip;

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
    QList<QPair<QRect, QString>> heads;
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
    void setBin(bool on) { bin = on, invalidate(), Q_EMIT headerDataChanged(Qt::Horizontal, 0, columnCount() - 1); }
    static QString field(const KFileItem &f, int column, bool bin);
    bool bin = false;

protected:
    bool subSortLessThan(const QModelIndex &a, const QModelIndex &b) const override;
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override;
};

struct Choice {
    enum Kind { Open, Save, Folder } kind = Open;
    struct Filter { QString name; QStringList globs, mimes; };
    QString title, name;
    bool multiple = false;
    QList<Filter> filters;
    int filter = 0;
    std::function<void(const QList<QUrl> &, int)> done;
};

class Explorer : public QWidget {
    Q_OBJECT
    Q_PROPERTY(QUrl url MEMBER url)
public:
    enum Mode { Huge, Large, Medium, Small, List, Details, Tile, Content };
    explicit Explorer(const QUrl &start);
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
    void place(const QUrl &u);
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
    void search(const QString &text);
    void rename();
    void made(const QUrl &u);
    void organize(QMenu *m);
    void viewMenu(QMenu *m);
    void sortMenu(QMenu *m);
    void columns(int kind);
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
    QStandardItemModel *results;
    KFilePreviewGenerator *thumbs;
    QItemSelectionModel *picks = nullptr;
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
