#pragma once
#include <QtWidgets>

namespace look {

enum State { Normal, Hot, Pressed, Disabled, Focused };
using Stops = std::initializer_list<std::pair<qreal, QRgb>>;

struct Glass {
    QColor color{116, 184, 252};
    qreal intensity = 0.42;
    bool transparent = true;
    static Glass load();
    void save() const;
    bool dark = false;
    QColor flat(qreal lift = 0) const;
};

struct Tint { const char *name; QRgb argb; };
extern const Tint tints[16];

bool dark();
bool wantsDark();
QRgb dusk(QRgb c);
QString dusk(QString sheet);
QColor tone(QRgb c);
QColor weak(QRgb c);
QColor etch(int alpha);
QString night(const QString &picture);
void css(QWidget *w, const QString &sheet);
void rich(QLabel *l, const QString &text);
struct Day {
    Day() { ++on; }
    ~Day() { --on; }
    static inline thread_local int on = 0;
};
QPalette palette(bool dark = wantsDark());
QFont font(qreal pt = 9, QFont::Weight weight = QFont::Normal);
QStringList fonts();
QLinearGradient vertical(const QRectF &r, Stops stops);
QLinearGradient halves(const QRectF &r, QRgb a, QRgb b, QRgb c, QRgb d);
void panel(QPainter *p, const QRectF &r, qreal radius, const QBrush &fill, QRgb border, QRgb inner = 0);
void button(QPainter *p, const QRect &r, State s);
void item(QPainter *p, const QRect &r, bool selected, bool hot, bool active = true);
void menuItem(QPainter *p, const QRect &r, bool enabled = true);
void commandBar(QPainter *p, const QRect &r);
void barButton(QPainter *p, const QRect &r, State s);
void plate(QPainter *p, const QRect &r, qreal fill, qreal sheen, qreal edge);
void glassButton(QPainter *p, const QRect &r, State s);
void arrow(QPainter *p, QPointF centre, qreal width, Qt::ArrowType dir, const QColor &ink);
void halo(QPainter *p, const QRect &r, int flags, const QString &text, const QFont &f, const QColor &ink, const QColor &glow, int radius);
QImage blurred(QImage image, int radius);
QImage shadow(int size, int radius, qreal strength);
QColor dominant(const QPixmap &icon);
QPixmap pixmap(const QIcon &icon, int size, const QWidget *on);
QIcon icon(const QString &name, const QString &fallback = {});
QPixmap picture(const QString &file, QSize fill, qreal dpr);
void ring(QPainter *p, const QRectF &r, int step);
void clock(QPainter *p, QPointF centre, qreal radius, QTime time);
QString path(const QString &file);
void sound(const char *event);
void remember(QWidget *w, const QString &name, QSize normal, bool zoom = false);
void month(QPainter *p, QPoint at, QDate month, QDate today, QPoint hover = {-1, -1});
QPushButton *glassy(const QString &text, QWidget *parent = nullptr);
QMessageBox::StandardButton ask(QWidget *on, const QString &title, const QString &head, const QList<QPair<QString, QMessageBox::StandardButton>> &buttons, const QString &note = {}, QWidget *extra = nullptr);
bool asksFirst();
void askNoMore();

class Dialog : public QDialog {
public:
    explicit Dialog(const QString &title, int width, QWidget *parent = nullptr);
    QLabel *head(const QString &text);
    QLabel *say(const QString &text);
    QPushButton *button(const QString &text, std::function<void()> go = {});
    QVBoxLayout *body;
    QHBoxLayout *foot;

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QWidget *base;
};

class Link : public QPushButton {
public:
    explicit Link(const QString &title, const QString &note = {}, const QIcon &icon = {}, QWidget *parent = nullptr);
    void setNote(const QString &text);
    void setCard(const QPixmap &face, const QStringList &lines);
    QSize sizeHint() const override { return {240, heightForWidth(240)}; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override;

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QString note;
    QPixmap face;
    QStringList lines;
};

class Fade : public QObject {
public:
    static qreal value(const QObject *key, int part, bool on, QWidget *widget, int ms = 200);
};

}
