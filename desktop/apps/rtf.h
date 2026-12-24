#pragma once
#include <QTextCursor>
#include <QTextDocument>

namespace rtf {
struct Page { int wide = 12240, high = 15840, left = 1800, top = 1440, right = 1800, bottom = 1440; };
bool is(const QByteArray &d);
void read(const QByteArray &d, QTextCursor to, Page *page = nullptr);
QByteArray write(const QTextDocument *d, const Page &page = {}, const QTextDocument *art = nullptr);
QImage picture(const QTextDocument *d, const QTextImageFormat &f);
QString keep(QTextDocument *d, const QImage &i);
}
