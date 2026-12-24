#pragma once
#include "../lib/look.h"

namespace scores {
void add(const QString &key, bool won, int score = 0, int seconds = 0);
bool won(QWidget *w, const QString &key, const QString &title, int score, int seconds, bool timed = false);
void show(QWidget *w, const QString &id, const QString &title, const QStringList &levels, int level, bool timed = false);
}
