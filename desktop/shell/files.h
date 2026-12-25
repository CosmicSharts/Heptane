#pragma once
#include "shell.h"
#include <KFileItem>

class KJob;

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
using Placed = std::function<void(const QList<QUrl> &)>;

void setup();
void setupJobs();
void watch(KJob *job, QWidget *w);
void elevate(QWidget *w, const QString &title, const QString &text, const QUrl &about, const QStringList &args, std::function<void()> then = {});
QList<Drive> drives();
void openDrive(const Drive &d, Then then);
void eject(const Drive &d);

QString type(const KFileItem &i);
QString bytes(qint64 n);
QString kilobytes(qint64 n);
QString shown(const QUrl &u);
QUrl parse(const QString &text, const QUrl &base = {});
QString label(const QUrl &u);
QString suffix(const QString &name);
QString title(const KFileItem &i);
bool guarded(const KFileItem &i);
inline bool shortcut(const KFileItem &i) { return i.mimetype() == u"application/x-desktop"; }
QString tip(const KFileItem &i);
bool option(const char *key, bool normal = false);
bool refuse(const QList<QUrl> &urls, QWidget *w);
QString origin(const KFileItem &i);
QDateTime buried(const KFileItem &i);
void prompt(const QUrl &at);
QIcon iconFor(const QUrl &u);
QList<QUrl> crumbs(const QUrl &u);
bool archive(const KFileItem &i);
bool zip(const KFileItem &i);
bool zipped(const QUrl &u);
QUrl zipped(const QString &path);
QString holder(const QUrl &u);
bool takes(const QUrl &u);

void clip(const QList<QUrl> &urls, bool cut);
bool canPaste();
void paste(const QUrl &into, QWidget *w, bool links = false, Placed done = {});
void transfer(const QList<QUrl> &urls, const QUrl &into, Qt::DropAction how, QWidget *w, Placed done = {});
inline constexpr auto RightDrag = "application/x-heptane-right";
void pull(QWidget *from, QMimeData *data, const QPixmap &pic);
void dropMenu(const QList<QUrl> &urls, const QUrl &into, QWidget *w, QPoint at, Placed done = {}, std::function<void()> move = {});
Qt::DropAction guess(const QList<QUrl> &urls, const QUrl &into, Qt::KeyboardModifiers keys);
void trash(const QList<QUrl> &urls, QWidget *w);
void erase(const QList<QUrl> &urls, QWidget *w);
void emptyTrash(QWidget *w);
void restore(const QList<QUrl> &urls, QWidget *w);
void rename(const QUrl &u, const QString &name, QWidget *w, Placed done = {});
QList<QUrl> shortcut(const QList<QUrl> &urls, const QUrl &into, QWidget *w);
void undo(QWidget *w);
void properties(const QList<QUrl> &urls, QWidget *w);
void openWith(const QList<QUrl> &urls, QWidget *w);
void extract(const QUrl &u, QWidget *w);
bool unlock(const QList<QUrl> &l, const QString &to, QWidget *w, std::function<void()> then);
void compress(const QList<QUrl> &urls, QWidget *w);

void newMenu(QMenu *m, const QUrl &into, QWidget *w, Then made);
void itemMenu(QMenu *m, const KFileItemList &items, QWidget *w, std::function<void()> open, std::function<void()> rename);
}

bool confirm(QWidget *w, const QString &title, const QString &question, const KFileItemList &items = {}, const QString &icon = {}, bool *never = nullptr);
bool driveSheet(const QUrl &url);
