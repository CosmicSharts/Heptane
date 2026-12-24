#pragma once
#include "look.h"

class RibbonButton : public QAbstractButton {
    Q_OBJECT
public:
    enum Size { Large, Small, Tiny };
    explicit RibbonButton(QAction *a, Size size = Large, bool split = false);
    QSize sizeHint() const override;
    std::function<void(QPainter *, const QRect &)> art;
    std::function<void()> drop;

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *) override;

private:
    void sync();
    bool opens() const { return drop || act->menu(); }
    QRect arrowPart() const;
    QAction *act;
    Size kind;
    bool split, low = false;
};

class Gallery : public QWidget {
    Q_OBJECT
public:
    using Draw = std::function<void(QPainter *, const QRect &, int)>;
    Gallery(int columns, QSize cell, const QStringList &names, Draw draw, QWidget *parent = nullptr);
    void setCurrent(int i) { current = i, update(); }
    QSize sizeHint() const override { return {columns * cell.width(), (int(names.size()) + columns - 1) / columns * cell.height()}; }
    static QMenu *menu(Gallery *g, QWidget *parent, const QString &title = {});
    const int columns;
    const QSize cell;
    const QStringList names;
    const Draw draw;

signals:
    void picked(int i);

protected:
    bool event(QEvent *e) override;
    void paintEvent(QPaintEvent *e) override;

private:
    int at(QPointF p) const;
    int current = -1, hot = -1;
};

class GalleryBox : public QWidget {
    Q_OBJECT
public:
    GalleryBox(Gallery *g, int rows);
    void setCurrent(int i);

signals:
    void picked(int i);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *) override { hot = -1, update(); }
    void wheelEvent(QWheelEvent *e) override { roll(e->angleDelta().y() > 0 ? -1 : 1); }

private:
    void roll(int by);
    int part(QPointF p) const { return p.x() < width() - 16 ? -1 : std::clamp(int(p.y() * 3 / height()), 0, 2); }
    QWidget *view;
    Gallery *inner, *whole;
    QMenu *more;
    int rows, top = 0, hot = -1;
};

struct AppItem {
    QAction *act;
    QString head;
    QList<QAction *> more;
    bool line = false;
};

class AppMenu : public QWidget {
    Q_OBJECT
public:
    AppMenu(const QList<AppItem> &items, const QString &title, QWidget *parent);
    std::function<QStringList()> recent;
    std::function<void(const QString &)> open;

protected:
    void showEvent(QShowEvent *) override;
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    QRect row(int i) const;
    QRect side(int i) const;
    void run(QAction *a);
    QList<AppItem> items;
    QString title;
    QStringList files;
    int hot = -1, over = -1, open_ = -1;
};

class Ribbon : public QWidget {
    Q_OBJECT
public:
    explicit Ribbon(QWidget *window);
    int tab(const QString &name);
    QHBoxLayout *group(int tab, const QString &name, const QString &icon = {}, int rank = 99);
    void go(int i);
    void reveal(int i, bool on);
    void setFile(AppMenu *m) { file = m; }
    void setQuick(const QList<QAction *> &list);
    void setTitle(const QString &t);
    void fold(bool on);
    bool folded() const { return tight; }
    int current() const { return now; }
    static QWidget *stack(const QList<QWidget *> &list, int gap = 0);
    std::function<void()> help;

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *) override { hot = -1, update(); }
    void wheelEvent(QWheelEvent *e) override;
    void resizeEvent(QResizeEvent *) override;

private slots:
    void press(int i);

private:
    struct Tab { QString name; QWidget *page; bool on = true; };
    QRect rect(int i) const;
    int at(QPointF p) const;
    QList<Tab> tabs;
    QList<QAction *> quick;
    QString name;
    AppMenu *file = nullptr;
    int now = 0, hot = -1;
    bool tight = false;
};

class ZoomBar : public QWidget {
    Q_OBJECT
public:
    ZoomBar(const QList<qreal> &steps, QWidget *parent = nullptr);
    void setValue(qreal v) { value = v, update(); }

signals:
    void changed(qreal v);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;

private:
    int index() const;
    int spot(int i) const { return 70 + i * 90 / int(steps.size() - 1); }
    QList<qreal> steps;
    qreal value = 1;
};
