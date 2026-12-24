#pragma once
#include "shell.h"
#include <KFileItem>

struct Drive {
    enum Kind { Fixed, Removable, Optical, Net } kind = Fixed;
    QChar letter;
    QString label, path, udi;
    qint64 size = 0, free = 0;
    bool mounted = false;
    QString title() const;
    QString icon() const;
};

namespace files {
using Then = std::function<void(const QUrl &)>;

void setup();
QList<Drive> drives();
void openDrive(const Drive &d, Then then);
void eject(const Drive &d);

QString type(const KFileItem &i);
QString bytes(qint64 n);
QString kilobytes(qint64 n);
QString shown(const QUrl &u);
QUrl parse(const QString &text, const QUrl &base = {});
QString label(const QUrl &u);
void prompt(const QUrl &at);
QIcon iconFor(const QUrl &u);
QList<QUrl> crumbs(const QUrl &u);
bool archive(const KFileItem &i);

void clip(const QList<QUrl> &urls, bool cut);
bool canPaste();
void paste(const QUrl &into, QWidget *w, bool links = false);
void transfer(const QList<QUrl> &urls, const QUrl &into, Qt::DropAction how, QWidget *w);
void dropMenu(const QList<QUrl> &urls, const QUrl &into, QWidget *w, QPoint at);
Qt::DropAction guess(const QList<QUrl> &urls, const QUrl &into, Qt::KeyboardModifiers keys);
void trash(const QList<QUrl> &urls, QWidget *w);
void erase(const QList<QUrl> &urls, QWidget *w);
void emptyTrash(QWidget *w);
void restore(const QList<QUrl> &urls, QWidget *w);
void rename(const QUrl &u, const QString &name, QWidget *w);
void shortcut(const QList<QUrl> &urls, const QUrl &into, QWidget *w);
void undo(QWidget *w);
void properties(const QList<QUrl> &urls, QWidget *w);
void openWith(const QList<QUrl> &urls, QWidget *w);
void extract(const QUrl &u, QWidget *w);
void compress(const QList<QUrl> &urls, QWidget *w);

void newMenu(QMenu *m, const QUrl &into, QWidget *w, Then made);
void itemMenu(QMenu *m, const KFileItemList &items, QWidget *w, std::function<void()> open, std::function<void()> rename);
}

QPushButton *commandLink(const QString &title, const QString &text, const QIcon &icon = {});
bool confirm(QWidget *w, const QString &title, const QString &question, const KFileItemList &items = {}, const QString &icon = {});
