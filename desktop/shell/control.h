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
void applyGlass(const look::Glass &g);
void idleRules();
QDialog *mobility();
void setWallpaper(const QString &file, const QString &how = {});
Flyout *networkFlyout();
