#pragma once
#include <QPrinter>
#include <functional>

class QWidget;

namespace prints {
using Paint = std::function<void(QPrinter *)>;
struct Edges { QString *head = nullptr, *foot = nullptr; };
bool ask(QPrinter *p, QWidget *w, int pages = 0, bool picked = false);
bool setup(QPrinter *p, QWidget *w, Edges e = {});
void preview(QPrinter *p, QWidget *w, Paint paint);
QString edge(const QString &t, const QString &file, int page, Qt::Alignment *side);
}
