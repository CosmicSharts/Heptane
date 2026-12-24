#pragma once
#include "../lib/look.h"
#include <KConfigGroup>
#include <KSharedConfig>

struct Kind {
    const char *id, *name, *text;
    QSize small, large;
    bool options;
};

class Gadget : public QWidget {
    Q_OBJECT
public:
    static constexpr int Strip = 26;
    static const QList<Kind> &kinds();
    static Gadget *make(const QString &kind, const QString &id);
    static QPixmap portrait(const QString &kind, int size, qreal dpr);

    const QString kind, id;
    QPoint at;
    void place();
    void front(bool on);
    KConfigGroup conf() const { return KSharedConfig::openConfig(QStringLiteral("heptane-gadgets"))->group(id); }
    static KConfigGroup list() { return KSharedConfig::openConfig(QStringLiteral("heptane-gadgets"))->group(QStringLiteral("Gadgets")); }

Q_SIGNALS:
    void closed(Gadget *);
    void gallery();

protected:
    Gadget(const QString &kind, const QString &id);
    virtual void draw(QPainter *p, const QRectF &r) = 0;
    virtual void options(QWidget *) {}
    virtual void click(QPoint) {}
    virtual void resized() {}
    virtual QCursor cursorAt(QPoint) const { return Qt::ArrowCursor; }
    QSize body() const;
    void openOptions();
    QPoint pointer = {-1, -1};
    bool large = false, inside = false;

private:
    void paintEvent(QPaintEvent *) override;
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;
    void toggleSize();
    void shut();

    int part(QPoint p) const;
    const Kind *spec;
    bool top = false, moving = false;
    int hot = 0;
    QPoint grab;
};

QWidget *gallery(std::function<void(const QString &)> add);
