#pragma once
#include "../lib/look.h"

struct Track { QString file, title, artist, album, genre; int seconds = 0, number = 0, year = 0; bool video = false; };

QString clock(int s);

class Covers : public QObject {
public:
    static Covers *self();
    std::function<void()> ready;
    QPixmap get(const Track &t);
    void draw(QPainter *p, const QRectF &r, const Track &t);

private:
    QHash<QString, QPixmap> all;
    QSet<QString> asked;
};

class Songs : public QAbstractScrollArea {
public:
    Songs();
    std::function<void(const QList<int> &, int)> play;
    std::function<void(QPoint, const QList<int> &)> menu;
    QString playing;
    void set(const QList<Track> &tracks, const QList<int> &items);
    const QList<int> &items() const { return order; }
    QList<int> chosen() const;
    int current() const { return now; }

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override { layOut(); }
    void scrollContentsBy(int, int) override { viewport()->update(); }
    void mouseMoveEvent(QMouseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *) override { band = false, viewport()->update(); }
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    void leaveEvent(QEvent *) override { hot = head = -1, viewport()->update(); }
    void keyPressEvent(QKeyEvent *e) override;
    void focusInEvent(QFocusEvent *) override { viewport()->update(); }
    void focusOutEvent(QFocusEvent *) override { viewport()->update(); }

private:
    enum Column { Album, Number, Title, Length, Artist, Genre, Count };
    struct Group { int first, last, y, h; };
    static constexpr int Row = 20, Top = 25;
    void arrange();
    void layOut();
    void move(int to, Qt::KeyboardModifiers m);
    bool grouped() const { return sort == Album; }
    int width(int c) const;
    int left(int c) const;
    int y(int i) const;
    int at(QPoint p, int *group = nullptr) const;
    QList<Track> all;
    QList<int> order;
    QList<Group> groups;
    QSet<int> picked;
    QString typed;
    QElapsedTimer typing;
    int now = -1, anchor = -1, hot = -1, head = -1, sort = Album;
    bool down = false, band = false;
};

class Crumbs : public QWidget {
public:
    Crumbs();
    std::function<void(int)> go;
    std::function<void(const QString &)> open;
    std::function<void()> toggle;
    bool back = false, on = false, pane = true;
    QList<QPair<QString, QString>> trail;

protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *) override { hot = -1, update(); }
    void mousePressEvent(QMouseEvent *e) override;

private:
    QList<QPair<QRect, int>> spots;
    int hot = -1;
};

class Card : public QWidget {
public:
    Card();
    Track track;
    bool any = false;
    QString foot;

protected:
    void paintEvent(QPaintEvent *) override;
};
