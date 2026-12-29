#pragma once
#include "explorer.h"

struct Control { static QString tr(const char *s) { return QCoreApplication::translate("Control", s); } };

class Sheet : public QWidget {
public:
    Sheet(Explorer *w, const QString &head, const QString &intro, const QList<QPair<QString, QString>> &tasks);
    QPushButton *button(const QString &t, std::function<void()> go);
    QVBoxLayout *body;
    QWidget *foot;
};

QLabel *title(const QString &t);
QLabel *section(const QString &t);
QLabel *link(const QString &t, std::function<void()> go, const char *color = "#0066cc");
void admin(const QStringList &args, QWidget *w, std::function<void(int, QString)> then = {});
QDBusMessage permitted(QDBusMessage m);
void applyGlass(const look::Glass &g);
void idleRules();
QDialog *mobility();
const QList<QPair<const char *, int>> &pointerSizes();
int pointerSize();
void setPointerSize(int n);
QWidget *easePage(const QString &id, Explorer *w);
QWidget *welcomePage(Explorer *w);
QDialog *cleanup();
QDialog *defrag();
QDialog *optional();


struct Property : QDialog {
    QTabWidget *tabs = new QTabWidget;
    std::function<void()> apply;
    Property(const QString &t, QSize size) {
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowTitle(t);
        setFixedSize(size);
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(7, 7, 7, 8);
        v->addWidget(tabs);
        auto *b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply);
        v->addWidget(b);
        connect(b, &QDialogButtonBox::accepted, this, [this] { if (apply) apply(); accept(); });
        connect(b, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(b->button(QDialogButtonBox::Apply), &QPushButton::clicked, this, [this] { if (apply) apply(); });
    }
    QVBoxLayout *tab(const QString &t) {
        auto *w = new QWidget;
        auto *l = new QVBoxLayout(w);
        l->setContentsMargins(12, 12, 12, 12);
        l->setSpacing(10);
        tabs->addTab(w, t);
        return l;
    }
};
void setWallpaper(const QString &file, const QString &how = {});
Flyout *networkFlyout();
