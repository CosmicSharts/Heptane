#include "rtf.h"
#include <QBuffer>
#include <QStringDecoder>
#include <QTextBlock>
#include <QTextList>
#include <QTextTable>
#include <QUrl>
#include <QtEndian>

namespace rtf {
static constexpr qreal Dot = 15;

bool is(const QByteArray &d) { return d.startsWith("{\\rtf"); }

QImage picture(const QTextDocument *d, const QTextImageFormat &f) {
    const QVariant v = d->resource(QTextDocument::ImageResource, QUrl(f.name()));
    return v.canConvert<QImage>() ? v.value<QImage>() : QImage::fromData(v.toByteArray());
}

QString keep(QTextDocument *d, const QImage &i) {
    static int n = 0;
    const QString name = QStringLiteral("picture:%1").arg(++n);
    d->addResource(QTextDocument::ImageResource, QUrl(name), i);
    return name;
}

class Reader {
public:
    Reader(const QByteArray &d, QTextCursor to, Page *page) : d(d), to(to), page(page) {
        plain.setFontFamilies({QStringLiteral("Calibri")}), plain.setFontPointSize(12);
        s.c = plain;
    }

    void run() {
        to.beginEditBlock();
        first = to.blockFormat();
        while (at < d.size()) {
            const char c = d[at++];
            if (c == '{') flush(), deep.append(s), star = false;
            else if (c == '}') {
                flush(), close();
                if (deep.isEmpty()) break;
                const Into was = s.into;
                s = deep.takeLast();
                if (was == Url && s.into != Url) link = QString(inst).section(u'"', 1, 1);
                if (deep.isEmpty()) break;
            } else if (c == '\\') word();
            else if (c != '\r' && c != '\n') letter(c);
        }
        flush();
        if (ended && !to.currentTable()) to.deletePreviousChar();
        else shape();
        to.endEditBlock();
    }

private:
    enum Into { Text, Skip, Fonts, Tints, Pict, Url, Lists, Overs, Pn };
    struct State {
        QTextCharFormat c;
        QTextBlockFormat b;
        Into into = Text;
        int uc = 1, face = 0, list = 0, left = 0, first = 0;
        bool grid = false, mult = false;
    } s;

    void letter(char c) {
        if (hush > 0) return void(--hush);
        if (s.into == Skip) return;
        if (s.into == Pict) return void(isxdigit(uchar(c)) ? void(raw += c) : void());
        if (s.into == Tints) {
            if (c == ';') tints << (tinted ? QColor(red, green, blue) : QColor()), red = green = blue = 0, tinted = false;
            return;
        }
        if (s.into == Lists || s.into == Overs || s.into == Pn) return;
        raw += c;
        if (s.into == Fonts && c == ';') flush();
    }

    void flush() {
        if (!raw.isEmpty() && s.into != Pict) {
            const int set = sets.value(s.face);
            static const QHash<int, int> pages{{128, 932}, {129, 949}, {134, 936}, {136, 950}, {161, 1253}, {162, 1254}, {177, 1255}, {178, 1256}, {186, 1257}, {204, 1251}, {222, 874}, {238, 1250}};
            QStringDecoder code(QStringLiteral("windows-%1").arg(pages.value(set, base)).toLatin1().constData());
            text += code.isValid() ? QString(code(raw)) : QString::fromLatin1(raw);
            raw.clear();
        }
        if (text.isEmpty()) return;
        if (s.into == Fonts) {
            if (text.contains(u';')) names[s.face] = text.section(u';', 0, 0).trimmed(), text.clear();
            else return;
        } else if (s.into == Url) inst += text;
        else if (s.into == Text) place(), to.insertText(text, s.c), ended = false;
        text.clear();
    }

    void place() {
        if (s.grid) {
            if (!table) {
                QTextTableFormat f;
                f.setBorder(1), f.setBorderStyle(QTextFrameFormat::BorderStyle_Solid), f.setBorderCollapse(true), f.setCellPadding(5), f.setCellSpacing(0);
                f.setBorderBrush(QColor(0x808080));
                table = to.insertTable(1, std::max<int>(1, int(edges.size())), f);
                row = col = 0;
                to = table->cellAt(0, 0).firstCursorPosition();
            }
        } else if (table) {
            to = table->lastCursorPosition();
            to.movePosition(QTextCursor::NextBlock);
            table = nullptr;
        }
    }

    void shape() {
        QTextBlockFormat b = s.b;
        const int style = pn ? pn : s.list;
        if (!style) {
            b.setLeftMargin(s.left / Dot), b.setTextIndent(s.first / Dot);
            if (to.currentList()) to.currentList()->remove(to.block());
        }
        to.setBlockFormat(b);
        if (!style) return void(list = nullptr);
        const int step = std::max(1, qRound(s.left / 720.));
        if (list && list->format().style() == style && list->format().indent() == step && to.block().previous().textList() == list) return list->add(to.block());
        QTextListFormat f;
        f.setStyle(QTextListFormat::Style(style)), f.setIndent(step);
        list = to.createList(f);
    }

    void par() {
        flush(), place(), shape();
        to.insertBlock(QTextBlockFormat(), s.c);
        if (to.currentList()) to.currentList()->remove(to.block());
        ended = true;
    }

    void cell() {
        flush(), s.grid = true, place(), shape();
        list = nullptr;
        if (++col >= table->columns()) return;
        to = table->cellAt(row, col).firstCursorPosition();
        ended = false;
    }

    void line() {
        flush();
        if (!table) return;
        QList<QTextLength> wide;
        int from = 0;
        for (int e : std::as_const(edges)) wide << QTextLength(QTextLength::FixedLength, (e - from) / Dot - (e == edges.last())), from = e;
        if (wide.size() == table->columns()) { auto f = table->format(); f.setColumnWidthConstraints(wide), table->setFormat(f); }
        pending = true, col = 0;
    }

    void close() {
        if (s.into != Pict || deep.isEmpty() || deep.last().into == Pict) return;
        QByteArray b = bin.isEmpty() ? QByteArray::fromHex(raw) : bin;
        raw.clear(), bin.clear();
        if (kind == 3 && b.size() > 40) {
            const int bits = qFromLittleEndian<quint16>(b.constData() + 14), used = qFromLittleEndian<qint32>(b.constData() + 32);
            QByteArray h(14, 0);
            h[0] = 'B', h[1] = 'M';
            qToLittleEndian<quint32>(b.size() + 14, h.data() + 2), qToLittleEndian<quint32>(54 + 4 * (used ? used : bits <= 8 ? 1 << bits : 0), h.data() + 10);
            b.prepend(h);
        }
        QImage i = kind ? QImage::fromData(b) : QImage();
        if (i.isNull()) return;
        i.setDevicePixelRatio(1);
        QTextImageFormat f;
        f.setName(keep(to.document(), i));
        f.setWidth((goalw ? goalw / Dot : i.width()) * scalex / 100.), f.setHeight((goalh ? goalh / Dot : i.height()) * scaley / 100.);
        s.into = Text, place(), to.insertImage(f), ended = false;
    }

    void word() {
        if (at >= d.size()) return;
        const char c = d[at];
        if (!isalpha(uchar(c))) {
            ++at;
            switch (c) {
            case '\'': {
                const char b = char(d.mid(at, 2).toInt(nullptr, 16));
                at += 2;
                if (hush > 0) return void(--hush);
                if (s.into == Text || s.into == Fonts || s.into == Url) raw += b;
                return;
            }
            case '*': star = true; return;
            case '~': return add(QChar::Nbsp);
            case '_': return add(QChar(0x2011));
            case '-': return add(QChar(0xad));
            case '\r': case '\n': return s.into == Text ? par() : void();
            case '\\': case '{': case '}': return letter(c);
            }
            return;
        }
        const auto from = at;
        while (at < d.size() && isalpha(uchar(d[at]))) ++at;
        const QByteArray w = d.mid(from, at - from);
        const auto num = at;
        if (at < d.size() && d[at] == '-') ++at;
        while (at < d.size() && isdigit(uchar(d[at]))) ++at;
        const bool has = at > num;
        const int n = has ? d.mid(num, at - num).toInt() : 1;
        if (at < d.size() && d[at] == ' ') ++at;
        if (w == "bin") return bin = d.mid(at, std::max(0, n)), void(at += std::max(0, n));
        if (hush > 0 && w != "u") return void(--hush);
        const bool starred = std::exchange(star, false);
        act(w, n, has, starred);
    }

    void add(QChar c) {
        if (hush > 0) return void(--hush);
        if (s.into != Text && s.into != Fonts && s.into != Url) return;
        if (!raw.isEmpty()) { const Into k = s.into; const QString old = text; flush(); if (k == Fonts) text = old + text; }
        text += c;
    }

    void act(const QByteArray &w, int n, bool has, bool starred) {
        if (w == "u") {
            hush = 0;
            add(QChar(ushort(n)));
            hush = s.uc;
            return;
        }
        if (w == "uc") return void(s.uc = n);
        if (s.into == Skip) return;
        static const QHash<QByteArray, Into> into{{"fonttbl", Fonts}, {"colortbl", Tints}, {"pict", Pict}, {"fldinst", Url}, {"listtable", Lists}, {"listoverridetable", Overs}, {"pn", Pn}, {"stylesheet", Skip}, {"info", Skip}, {"header", Skip}, {"headerl", Skip}, {"headerr", Skip}, {"headerf", Skip}, {"footer", Skip}, {"footerl", Skip}, {"footerr", Skip}, {"footerf", Skip},
                                                  {"footnote", Skip}, {"pntext", Skip}, {"listtext", Skip}, {"nonshppict", Skip}, {"objdata", Skip}, {"generator", Skip}, {"bkmkstart", Skip}, {"bkmkend", Skip}, {"xe", Skip}, {"tc", Skip}};
        if (const auto i = into.constFind(w); i != into.constEnd()) {
            flush(), s.into = *i;
            if (*i == Pict) kind = goalw = goalh = 0, scalex = scaley = 100, raw.clear(), bin.clear();
            if (*i == Url) inst.clear();
            if (*i == Pn) pn = 0;
            return;
        }
        if (starred && w != "shppict") return void(s.into = Skip);

        if (s.into == Fonts) {
            if (w == "f") flush(), s.face = n;
            else if (w == "fcharset") sets[s.face] = n;
            return;
        }
        if (s.into == Tints) {
            if (w == "red") red = n, tinted = true;
            else if (w == "green") green = n, tinted = true;
            else if (w == "blue") blue = n, tinted = true;
            return;
        }
        if (s.into == Pict) {
            if (w == "pngblip" || w == "jpegblip") kind = 1;
            else if (w == "dibitmap") kind = 3;
            else if (w == "picwgoal") goalw = n;
            else if (w == "pichgoal") goalh = n;
            else if (w == "picscalex") scalex = n;
            else if (w == "picscaley") scaley = n;
            return;
        }
        if (s.into == Lists) {
            if (w == "list") kinds.clear();
            else if (w == "levelnfc") kinds << style(n);
            else if (w == "listid") lists[n] = kinds;
            return;
        }
        if (s.into == Overs) {
            if (w == "listid") id = n;
            else if (w == "ls") overs[n] = lists.value(id);
            return;
        }
        if (s.into == Pn) {
            static const QHash<QByteArray, int> k{{"pnlvlblt", QTextListFormat::ListDisc}, {"pndec", QTextListFormat::ListDecimal}, {"pnlcltr", QTextListFormat::ListLowerAlpha}, {"pnucltr", QTextListFormat::ListUpperAlpha}, {"pnlcrm", QTextListFormat::ListLowerRoman}, {"pnucrm", QTextListFormat::ListUpperRoman}};
            if (k.contains(w)) pn = k[w];
            return;
        }
        if (s.into != Text) return;

        if (w == "par") return par();
        if (w == "cell") return cell();
        if (w == "row") return line();
        if (w == "tab") return add(u'\t');
        if (w == "line") return add(QChar::LineSeparator);
        if (w == "page") { flush(), s.b.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore); return; }
        if (w == "emdash") return add(QChar(0x2014));
        if (w == "endash") return add(QChar(0x2013));
        if (w == "lquote") return add(QChar(0x2018));
        if (w == "rquote") return add(QChar(0x2019));
        if (w == "ldblquote") return add(QChar(0x201c));
        if (w == "rdblquote") return add(QChar(0x201d));
        if (w == "bullet") return add(QChar(0x2022));

        flush();
        if (w == "trowd") {
            edges.clear();
            if (pending && table) table->appendRows(1), ++row, to = table->cellAt(row, 0).firstCursorPosition();
            pending = false;
        } else if (w == "cellx") {
            edges << n;
            if (table && edges.size() > table->columns()) table->appendColumns(1);
        } else if (w == "intbl") {
            s.grid = true;
            if (pending && table) table->appendRows(1), ++row, to = table->cellAt(row, 0).firstCursorPosition(), pending = false;
        } else if (w == "pard") s.b = {}, s.left = s.first = 0, s.list = 0, pn = 0, tabs.clear(), s.grid = false;
        else if (w == "plain") s.c = plain, s.face = 0;
        else if (w == "f") { s.face = n; if (names.contains(n)) s.c.setFontFamilies({names[n]}); }
        else if (w == "fs") s.c.setFontPointSize(std::max(1, n) / 2.);
        else if (w == "b") s.c.setFontWeight(n ? QFont::Bold : QFont::Normal);
        else if (w == "i") s.c.setFontItalic(n);
        else if (w == "ul") s.c.setFontUnderline(n);
        else if (w == "ulnone") s.c.setFontUnderline(false);
        else if (w == "strike") s.c.setFontStrikeOut(n);
        else if (w == "sub") s.c.setVerticalAlignment(QTextCharFormat::AlignSubScript);
        else if (w == "super") s.c.setVerticalAlignment(QTextCharFormat::AlignSuperScript);
        else if (w == "nosupersub") s.c.setVerticalAlignment(QTextCharFormat::AlignNormal);
        else if (w == "cf") tints.value(n).isValid() ? s.c.setForeground(tints[n]) : s.c.clearForeground();
        else if (w == "highlight" || w == "cb" || w == "chcbpat") tints.value(n).isValid() ? s.c.setBackground(tints[n]) : s.c.clearBackground();
        else if (w == "ql") s.b.setAlignment(Qt::AlignLeft);
        else if (w == "qc") s.b.setAlignment(Qt::AlignHCenter);
        else if (w == "qr") s.b.setAlignment(Qt::AlignRight);
        else if (w == "qj") s.b.setAlignment(Qt::AlignJustify);
        else if (w == "li") s.left = n;
        else if (w == "fi") s.first = n;
        else if (w == "ri") s.b.setRightMargin(n / Dot);
        else if (w == "sb") s.b.setTopMargin(n / Dot);
        else if (w == "sa") s.b.setBottomMargin(n / Dot);
        else if (w == "sl") n < 0 ? s.b.setLineHeight(-n / Dot, QTextBlockFormat::FixedHeight) : n > 0 && has ? s.b.setLineHeight(n / 2.4, QTextBlockFormat::ProportionalHeight) : void();
        else if (w == "slmult") { if (!n && s.b.lineHeightType() == QTextBlockFormat::ProportionalHeight) s.b.setLineHeight(s.b.lineHeight() * 2.4 / Dot, QTextBlockFormat::MinimumHeight); }
        else if (w == "tx") tabs << QTextOption::Tab(n / Dot, QTextOption::LeftTab), s.b.setTabPositions(tabs);
        else if (w == "ls") s.list = overs.value(n).value(0);
        else if (w == "ilvl") { }
        else if (w == "fldrslt") { if (!link.isEmpty()) s.c.setAnchor(true), s.c.setAnchorHref(link); link.clear(); }
        else if (w == "ansicpg") base = n;
        else if (w == "deff") { plain.setFontPointSize(12); face = n; }
        else if (!page) return;
        else if (w == "paperw") page->wide = n;
        else if (w == "paperh") page->high = n;
        else if (w == "margl") page->left = n;
        else if (w == "margr") page->right = n;
        else if (w == "margt") page->top = n;
        else if (w == "margb") page->bottom = n;
    }

    static int style(int n) {
        switch (n) {
        case 0: return QTextListFormat::ListDecimal;
        case 1: return QTextListFormat::ListUpperRoman;
        case 2: return QTextListFormat::ListLowerRoman;
        case 3: return QTextListFormat::ListUpperAlpha;
        case 4: return QTextListFormat::ListLowerAlpha;
        case 255: return 0;
        }
        return QTextListFormat::ListDisc;
    }

    const QByteArray d;
    QTextCursor to;
    Page *page;
    QTextCharFormat plain;
    QTextBlockFormat first;
    QList<State> deep;
    QByteArray raw, bin;
    QString text, inst, link;
    QHash<int, QString> names;
    QHash<int, int> sets;
    QList<QColor> tints;
    QList<int> edges, kinds;
    QHash<int, QList<int>> lists, overs;
    QList<QTextOption::Tab> tabs;
    QTextTable *table = nullptr;
    QTextList *list = nullptr;
    qsizetype at = 0;
    int base = 1252, hush = 0, red = 0, green = 0, blue = 0, row = 0, col = 0, kind = 0, goalw = 0, goalh = 0, scalex = 100, scaley = 100, pn = 0, id = 0, face = 0;
    bool star = false, tinted = false, ended = false, pending = false;
};

void read(const QByteArray &d, QTextCursor to, Page *page) { Reader(d, to, page).run(); }

class Writer {
public:
    Writer(const QTextDocument *d, const Page &page, const QTextDocument *art) : d(d), art(art ? art : d) {
        frame(d->rootFrame(), false);
        QByteArray top = "{\\rtf1\\ansi\\ansicpg1252\\deff0{\\fonttbl";
        for (int i = 0; i < names.size(); ++i) top += "{\\f" + QByteArray::number(i) + "\\fnil\\fcharset0 " + plain(names[i]) + ";}";
        top += "}\r\n";
        if (!tints.isEmpty()) {
            top += "{\\colortbl ;";
            for (const auto &c : std::as_const(tints)) top += "\\red" + QByteArray::number(c.red()) + "\\green" + QByteArray::number(c.green()) + "\\blue" + QByteArray::number(c.blue()) + ";";
            top += "}\r\n";
        }
        const Page n;
        auto put = [&](const char *k, int v, int was) { if (v != was) top += k + QByteArray::number(v); };
        put("\\paperw", page.wide, n.wide), put("\\paperh", page.high, n.high), put("\\margl", page.left, n.left), put("\\margr", page.right, n.right), put("\\margt", page.top, n.top), put("\\margb", page.bottom, n.bottom);
        out = top + "\\viewkind4\\uc1 " + out + "}\r\n";
    }
    QByteArray out;

private:
    static QByteArray num(const char *k, qreal v) { return k + QByteArray::number(qRound(v)); }
    static QByteArray plain(const QString &t) {
        QByteArray o;
        for (const QChar c : t) {
            const ushort u = c.unicode();
            if (u == '\\' || u == '{' || u == '}') o += '\\', o += char(u);
            else if (u == '\t') o += "\\tab ";
            else if (u == 0x2028 || u == '\n') o += "\\line ";
            else if (u == 0xa0) o += "\\~";
            else if (u < 128) o += char(u);
            else o += "\\u" + QByteArray::number(short(u)) + '?';
        }
        return o;
    }
    int tint(const QColor &c) {
        const QColor k(c.rgb());
        if (!tints.contains(k)) tints << k;
        return int(tints.indexOf(k)) + 1;
    }

    void chars(const QTextCharFormat &f) {
        const QString n = f.fontFamilies().toStringList().value(0, d->defaultFont().family());
        if (!names.contains(n)) names << n;
        const qreal size = f.fontPointSize() > 0 ? f.fontPointSize() : d->defaultFont().pointSizeF();
        out += num("\\plain\\f", names.indexOf(n)) + num("\\fs", size * 2);
        if (f.fontWeight() > QFont::Medium) out += "\\b";
        if (f.fontItalic()) out += "\\i";
        if (f.fontUnderline()) out += "\\ul";
        if (f.fontStrikeOut()) out += "\\strike";
        if (f.verticalAlignment() == QTextCharFormat::AlignSubScript) out += "\\sub";
        if (f.verticalAlignment() == QTextCharFormat::AlignSuperScript) out += "\\super";
        if (f.foreground().style() != Qt::NoBrush) out += num("\\cf", tint(f.foreground().color()));
        if (f.background().style() != Qt::NoBrush) out += num("\\highlight", tint(f.background().color()));
        out += ' ';
    }

    void block(const QTextBlock &b, bool grid, const char *end) {
        const auto f = b.blockFormat();
        out += "\\pard";
        if (grid) out += "\\intbl";
        if (const auto *l = b.textList()) {
            const int st = l->format().style(), step = std::max(1, l->format().indent());
            const char *k = st == QTextListFormat::ListDecimal ? "\\pndec" : st == QTextListFormat::ListLowerAlpha ? "\\pnlcltr" : st == QTextListFormat::ListUpperAlpha ? "\\pnucltr" : st == QTextListFormat::ListLowerRoman ? "\\pnlcrm" : st == QTextListFormat::ListUpperRoman ? "\\pnucrm" : nullptr;
            if (!k) out += "{\\pntext\\'B7\\tab}{\\*\\pn\\pnlvlblt\\pnf0\\pnindent0{\\pntxtb\\'B7}}";
            else out += "{\\pntext " + l->itemText(b).toLatin1() + "\\tab}{\\*\\pn\\pnlvlbody\\pnf0\\pnindent0\\pnstart1" + k + "{\\pntxta.}}";
            out += "\\fi-360" + num("\\li", step * 720);
        } else {
            if (f.textIndent()) out += num("\\fi", f.textIndent() * Dot);
            if (const qreal l = f.leftMargin() + f.indent() * d->indentWidth(); l) out += num("\\li", l * Dot);
        }
        if (f.rightMargin()) out += num("\\ri", f.rightMargin() * Dot);
        if (f.topMargin()) out += num("\\sb", f.topMargin() * Dot);
        if (f.bottomMargin()) out += num("\\sa", f.bottomMargin() * Dot);
        if (f.lineHeightType() == QTextBlockFormat::ProportionalHeight && !qFuzzyCompare(f.lineHeight(), 100)) out += num("\\sl", f.lineHeight() * 2.4) + "\\slmult1";
        if (f.lineHeightType() == QTextBlockFormat::FixedHeight) out += num("\\sl-", f.lineHeight() * Dot) + "\\slmult0";
        if (f.lineHeightType() == QTextBlockFormat::MinimumHeight) out += num("\\sl", f.lineHeight() * Dot) + "\\slmult0";
        if (f.alignment() & Qt::AlignHCenter) out += "\\qc";
        else if (f.alignment() & Qt::AlignRight) out += "\\qr";
        else if (f.alignment() & Qt::AlignJustify) out += "\\qj";
        for (const auto &t : f.tabPositions()) out += num("\\tx", t.position * Dot);
        if (b.begin().atEnd()) chars(b.charFormat());
        for (auto i = b.begin(); !i.atEnd(); ++i) {
            const auto r = i.fragment();
            const auto c = r.charFormat();
            if (c.isImageFormat()) { for (int n = 0; n < r.length(); ++n) image(c.toImageFormat()); continue; }
            const bool link = c.isAnchor() && !c.anchorHref().isEmpty();
            if (link) out += "{\\field{\\*\\fldinst{HYPERLINK \"" + plain(c.anchorHref()) + "\"}}{\\fldrslt{";
            chars(c), out += plain(r.text());
            if (link) out += "}}}";
        }
        out += end;
    }

    void image(const QTextImageFormat &f) {
        const QImage i = picture(art, f);
        if (i.isNull()) return;
        QByteArray b;
        QBuffer w(&b);
        w.open(QIODevice::WriteOnly), i.save(&w, "PNG");
        const qreal wide = f.width() > 0 ? f.width() : i.width(), high = f.height() > 0 ? f.height() : i.height();
        out += "{\\pict\\pngblip" + num("\\picw", i.width()) + num("\\pich", i.height()) + num("\\picwgoal", wide * Dot) + num("\\pichgoal", high * Dot) + ' ' + b.toHex() + "}";
    }

    void frame(QTextFrame *f, bool grid) {
        for (auto i = f->begin(); !i.atEnd(); ++i) {
            if (auto *t = qobject_cast<QTextTable *>(i.currentFrame())) table(t);
            else if (i.currentFrame()) frame(i.currentFrame(), grid);
            else if (i.currentBlock().isValid()) block(i.currentBlock(), grid, "\\par\r\n");
        }
    }

    void table(QTextTable *t) {
        const auto w = t->format().columnWidthConstraints();
        for (int r = 0; r < t->rows(); ++r) {
            out += "\\trowd\\trgaph108";
            qreal x = 0;
            for (int c = 0; c < t->columns(); ++c) {
                if (c == t->columns() - 1 && w.value(c).type() == QTextLength::FixedLength) x += Dot;
                x += w.value(c).type() == QTextLength::FixedLength && w[c].rawValue() > 0 ? w[c].rawValue() * Dot : 8640. / t->columns();
                out += "\\clbrdrt\\brdrs\\brdrw10\\clbrdrl\\brdrs\\brdrw10\\clbrdrb\\brdrs\\brdrw10\\clbrdrr\\brdrs\\brdrw10" + num("\\cellx", x);
            }
            for (int c = 0; c < t->columns(); ++c) {
                const auto e = t->cellAt(r, c);
                const auto last = e.lastCursorPosition().block();
                for (auto b = e.firstCursorPosition().block(); b.isValid(); b = b.next()) {
                    block(b, true, b == last ? "\\cell\r\n" : "\\par\r\n");
                    if (b == last) break;
                }
            }
            out += "\\row\r\n";
        }
    }

    const QTextDocument *d, *art;
    QStringList names;
    QList<QColor> tints;
};

QByteArray write(const QTextDocument *d, const Page &page, const QTextDocument *art) { return Writer(d, page, art).out; }
}
