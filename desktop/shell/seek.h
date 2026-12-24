#pragma once
#include "files.h"
#include <QFuture>
#include <atomic>

namespace seek {
struct Hit {
    QString path, line;
    bool folder;
};
struct Mark { int from, size; };
struct Query {
    QStringList words;
    QList<Mark> marks;
    bool ready = false;
};

QUrl url(const QUrl &in, const QString &text, bool deep = false);
QUrl where(const QUrl &u);
QString what(const QUrl &u);
bool deep(const QUrl &u);
QUrl saved(const QString &file);
void save(const QString &file, const QUrl &u);

Query read(const QString &text);
QFuture<QList<Hit>> run(const QUrl &u, std::shared_ptr<std::atomic_bool> stop);
void forget();
}

class Hints;

struct Calendar {
    QPoint at;
    QDate month = QDate(QDate::currentDate().year(), QDate::currentDate().month(), 1), first, last;
    static constexpr QSize Size{161, 28 + 7 * 15};
    void paint(QPainter *p, QPoint mouse) const;
    void press(QPoint q);
    bool drag(QPoint q);
    bool picked(QDate *a, QDate *b);

private:
    QDate begin() const { return month.addDays(-((month.dayOfWeek() - QLocale().firstDayOfWeek() + 7) % 7)); }
    QRect cell(int i) const { return {at.x() + i % 7 * 23, at.y() + 43 + i / 7 * 15, 23, 15}; }
    QDate day(QPoint q) const;
};

class SearchBox : public QLineEdit {
public:
    explicit SearchBox(QWidget *parent);
    void put(const QString &text);
    void keep();
    void begin();
    QStringList filters;
    std::function<QStringList()> types;

protected:
    void paintEvent(QPaintEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void enterEvent(QEnterEvent *) override { update(); }
    void leaveEvent(QEvent *) override { over = false, update(); }
    void focusOutEvent(QFocusEvent *e) override;
    void hideEvent(QHideEvent *e) override;

private:
    friend class Hints;
    struct Edit { QString key, part; int from = 0; };
    Edit editing() const;
    QRect cross() const { return {width() - 21, 1, 20, height() - 2}; }
    void dress();
    Hints *hints;
    bool over = false;
};
