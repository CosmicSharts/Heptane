#include "print.h"
#include "ribbon.h"
#include <QPageSize>
#include <QPrintPreviewWidget>
#include <QPrinterInfo>

namespace prints {
static QString tr(const char *t) { return QCoreApplication::translate("Print", t); }
static bool inches() { return QLocale().measurementSystem() != QLocale::MetricSystem; }

class Copies : public QWidget {
public:
    explicit Copies(QWidget *parent = nullptr) : QWidget(parent) { setFixedSize(132, 46); }
    bool collate = false;

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setFont(look::font(8));
        const int order[2][6]{{1, 1, 2, 2, 3, 3}, {1, 2, 3, 1, 2, 3}};
        for (int i = 5; i >= 0; --i) {
            const int per = collate ? 3 : 2, set = i / per, k = i % per;
            const QRect r(6 + set * (collate ? 62 : 42) + k * 12, 14 - k * 5, 20, 26);
            p.setOpacity(isEnabled() ? 1 : .5);
            const look::Day day;
            p.setPen(QColor(0x7a8798)), p.setBrush(look::vertical(r, {{0, 0xffffffff}, {1, 0xffe9eef5}})), p.drawRect(r);
            p.setPen(Qt::black), p.drawText(r.adjusted(0, 0, -2, -1), Qt::AlignRight | Qt::AlignBottom, QString::number(order[collate][i]));
        }
    }
};

class Sheet : public QWidget {
public:
    explicit Sheet(QWidget *parent = nullptr) : QWidget(parent) { setFixedHeight(150); }
    QPageLayout page;

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QSizeF s = page.fullRect(QPageLayout::Point).size();
        const qreal k = 134 / std::max(s.width(), s.height());
        const QRectF r(QPointF((width() - s.width() * k) / 2, (height() - s.height() * k) / 2), s * k);
        for (int i = 4; i; --i) p.fillRect(r.translated(i, i).adjusted(0, 0, -i / 2., -i / 2.), QColor(0, 0, 0, 16));
        p.fillRect(r, Qt::white), p.setPen(QColor(0x6d7a8a)), p.setBrush(Qt::NoBrush), p.drawRect(r);
        const auto m = page.margins(QPageLayout::Point);
        const QRectF in = r.adjusted(m.left() * k, m.top() * k, -m.right() * k, -m.bottom() * k);
        p.setPen(QPen(QColor(0x9aa7b6), 1, Qt::DashLine)), p.drawRect(in);
        p.setPen(QPen(QColor(0xa9b4c2), 1));
        for (qreal y = in.top() + 4, i = 0; y < in.bottom() - 2; y += 4, ++i) p.drawLine(QPointF(in.left() + 2, y), QPointF(in.left() + 2 + (in.width() - 4) * (int(i) % 6 == 5 ? .55 : .94 + .05 * std::sin(i * 2.3)), y));
    }
};

static QString label(const QPageSize &s) { return s.name().section(QStringLiteral(" ("), 0, 0).section(QStringLiteral(" / "), 0, 0); }

static void sizes(QComboBox *box, const QPrinterInfo &i, const QPageSize &now) {
    box->clear();
    auto l = i.isNull() ? QList<QPageSize>() : i.supportedPageSizes();
    if (l.isEmpty()) for (auto k : {QPageSize::Letter, QPageSize::Legal, QPageSize::Executive, QPageSize::A3, QPageSize::A4, QPageSize::A5, QPageSize::B4, QPageSize::B5, QPageSize::Tabloid, QPageSize::EnvelopeDL, QPageSize::EnvelopeC5}) l << QPageSize(k);
    int at = -1;
    for (const auto &s : std::as_const(l)) {
        if (s.isEquivalentTo(now)) at = box->count();
        box->addItem(label(s), QVariant::fromValue(s));
    }
    if (at < 0) box->insertItem(0, label(now), QVariant::fromValue(now)), at = 0;
    box->setCurrentIndex(at);
}

static void prefer(QPrinter *p, const QPrinterInfo &info, QWidget *w) {
    QDialog d(w);
    d.setWindowTitle(QCoreApplication::translate("Print", "%1 Printing Preferences").arg(info.isNull() ? tr("PDF Document Writer") : info.description().isEmpty() ? info.printerName() : info.description()));
    auto *v = new QVBoxLayout(&d);
    auto *tabs = new QTabWidget;
    auto *a = new QWidget, *b = new QWidget;
    auto *ag = new QGridLayout(a), *bg = new QGridLayout(b);
    ag->setContentsMargins(14, 14, 14, 14), bg->setContentsMargins(14, 14, 14, 14);
    auto field = [](QGridLayout *g, const QString &t, int row) {
        auto *c = new QComboBox;
        auto *l = new QLabel(t);
        l->setBuddy(c), c->setMinimumWidth(170), g->addWidget(l, row, 0), g->addWidget(c, row, 1);
        return c;
    };
    auto *turn = field(ag, tr("&Orientation:"), 0), *both = field(ag, tr("Print on &both sides:"), 1);
    turn->addItems({tr("Portrait"), tr("Landscape")}), turn->setCurrentIndex(p->pageLayout().orientation());
    both->addItems({tr("None"), tr("Flip on Long Edge"), tr("Flip on Short Edge")});
    both->setCurrentIndex(p->duplex() == QPrinter::DuplexLongSide ? 1 : p->duplex() == QPrinter::DuplexShortSide ? 2 : 0);
    both->setEnabled(info.supportedDuplexModes().contains(QPrinter::DuplexLongSide));
    auto *size = field(bg, tr("Paper &size:"), 0), *ink = field(bg, tr("&Color:"), 1);
    sizes(size, info, p->pageLayout().pageSize());
    ink->addItems({tr("Black & White"), tr("Color")}), ink->setCurrentIndex(p->colorMode());
    ink->setEnabled(info.isNull() || info.supportedColorModes().contains(QPrinter::Color));
    ag->setRowStretch(3, 1), bg->setRowStretch(3, 1);
    auto *look = new Sheet;
    look->setFixedWidth(150), ag->addWidget(look, 0, 2, 4, 1);
    auto show = [&] { look->page = QPageLayout(size->currentData().value<QPageSize>(), QPageLayout::Orientation(turn->currentIndex()), p->pageLayout().margins(), p->pageLayout().units()), look->update(); };
    show();
    QObject::connect(turn, &QComboBox::currentIndexChanged, &d, show), QObject::connect(size, &QComboBox::currentIndexChanged, &d, show);
    tabs->addTab(a, tr("Layout")), tabs->addTab(b, tr("Paper/Quality"));
    auto *foot = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    QObject::connect(foot, &QDialogButtonBox::accepted, &d, &QDialog::accept), QObject::connect(foot, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    v->addWidget(tabs), v->addWidget(foot), v->setSizeConstraint(QLayout::SetFixedSize);
    if (d.exec() != QDialog::Accepted) return;
    const auto m = p->pageLayout().margins(QPageLayout::Point);
    p->setPageLayout(QPageLayout(size->currentData().value<QPageSize>(), QPageLayout::Orientation(turn->currentIndex()), m, QPageLayout::Point));
    p->setColorMode(QPrinter::ColorMode(ink->currentIndex()));
    if (both->isEnabled()) p->setDuplex(both->currentIndex() == 1 ? QPrinter::DuplexLongSide : both->currentIndex() == 2 ? QPrinter::DuplexShortSide : QPrinter::DuplexNone);
}

class Printers : public QListWidget {
public:
    Printers() {
        setViewMode(ListMode), setFlow(TopToBottom), setWrapping(true), setResizeMode(Adjust), setIconSize({32, 32}), setGridSize({236, 40}), setFixedSize(496, 92), setHorizontalScrollMode(ScrollPerPixel), setMovement(Static), setUniformItemSizes(true);
        auto *add = new QListWidgetItem(look::icon(QStringLiteral("printer")), tr("Add Printer"), this);
        add->setData(Qt::UserRole, QStringLiteral("+"));
        const auto l = QPrinterInfo::availablePrinters();
        const QString best = QPrinterInfo::defaultPrinterName();
        for (const auto &i : l) {
            auto *x = new QListWidgetItem(badge(i.printerName() == best), i.description().isEmpty() ? i.printerName() : i.description(), this);
            x->setData(Qt::UserRole, i.printerName());
            if (i.printerName() == best) setCurrentItem(x);
        }
        auto *x = new QListWidgetItem(badge(best.isEmpty()), tr("PDF Document Writer"), this);
        x->setData(Qt::UserRole, QString());
        if (!currentItem() || currentItem()->data(Qt::UserRole) == QStringLiteral("+")) setCurrentItem(x);
    }
    QString name() const { return currentItem()->data(Qt::UserRole).toString(); }

private:
    static QIcon badge(bool best) {
        const QIcon i = look::icon(QStringLiteral("printer"));
        if (!best) return i;
        QPixmap m = i.pixmap(32, 32);
        QPainter p(&m);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r(.5, 16.5, 15, 15);
        p.setPen(QColor(0x1d6b1a)), p.setBrush(look::halves(r, 0xff9be28a, 0xff56bb42, 0xff2f9a20, 0xff63c94f)), p.drawEllipse(r);
        p.setPen(QPen(Qt::white, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)), p.drawPolyline(QPolygonF{{4.5, 24.5}, {7, 27}, {11.5, 21}});
        return m;
    }
};

bool ask(QPrinter *p, QWidget *w, int pages, bool picked) {
    QDialog d(w);
    d.setWindowTitle(tr("Print"));
    auto *v = new QVBoxLayout(&d);
    auto *tabs = new QTabWidget;
    auto *page = new QWidget;
    auto *g = new QGridLayout(page);
    g->setContentsMargins(10, 10, 10, 10), g->setSpacing(10);

    auto *top = new QGroupBox(tr("Select Printer"));
    auto *t = new QGridLayout(top);
    auto *list = new Printers;
    auto *status = new QLabel, *place = new QLabel, *note = new QLabel;
    auto *file = new QCheckBox(tr("Print to &file"));
    auto *pref = new QPushButton(tr("P&references")), *find = new QPushButton(tr("Fin&d Printer..."));
    t->addWidget(list, 0, 0, 1, 4);
    int row = 1;
    for (auto [n, l] : {std::pair{tr("Status:"), status}, {tr("Location:"), place}, {tr("Comment:"), note}}) t->addWidget(new QLabel(n), row, 0), t->addWidget(l, row++, 1);
    t->addWidget(file, 1, 2), t->addWidget(pref, 1, 3), t->addWidget(find, 3, 3), t->setColumnStretch(1, 1);

    auto *range = new QGroupBox(tr("Page Range"));
    auto *r = new QGridLayout(range);
    auto *all = new QRadioButton(tr("A&ll")), *sel = new QRadioButton(tr("Selec&tion")), *cur = new QRadioButton(tr("C&urrent Page")), *some = new QRadioButton(tr("Pa&ges:"));
    auto *from = new QLineEdit(QStringLiteral("1"));
    from->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[0-9]+(-[0-9]*)?")), from));
    all->setChecked(true), sel->setEnabled(picked), cur->setEnabled(false), some->setEnabled(pages != 1);
    from->setEnabled(false), from->setFixedWidth(100);
    if (pages > 1) from->setText(QStringLiteral("1-%1").arg(pages));
    auto *hint = new QLabel(tr("Enter either a single page number or a single\npage range. For example, 5-12"));
    hint->setEnabled(pages != 1);
    r->addWidget(all, 0, 0, 1, 2), r->addWidget(sel, 1, 0), r->addWidget(cur, 1, 1), r->addWidget(some, 2, 0), r->addWidget(from, 2, 1), r->addWidget(hint, 3, 0, 1, 2);
    QObject::connect(some, &QRadioButton::toggled, from, [=](bool on) { from->setEnabled(on); if (on) from->setFocus(), from->selectAll(); });

    auto *much = new QGroupBox;
    auto *m = new QGridLayout(much);
    auto *n = new QSpinBox;
    n->setRange(1, 999), n->setFixedWidth(56);
    auto *cl = new QLabel(tr("Number of &copies:"));
    cl->setBuddy(n);
    auto *order = new QCheckBox(tr("C&ollate"));
    auto *art = new Copies;
    order->setEnabled(false), art->setEnabled(false);
    m->addWidget(cl, 0, 0), m->addWidget(n, 0, 1, Qt::AlignRight), m->addWidget(order, 1, 0), m->addWidget(art, 1, 1, Qt::AlignRight), m->setRowStretch(2, 1);
    QObject::connect(n, &QSpinBox::valueChanged, &d, [=](int k) { order->setEnabled(k > 1), art->setEnabled(k > 1); if (k > 1 && !order->property("set").toBool()) order->setProperty("set", true), order->setChecked(true); });
    QObject::connect(order, &QCheckBox::toggled, art, [art](bool on) { art->collate = on, art->update(); });
    g->addWidget(top, 0, 0, 1, 2), g->addWidget(range, 1, 0), g->addWidget(much, 1, 1);
    tabs->addTab(page, tr("General"));

    auto *foot = new QHBoxLayout;
    auto *go = new QPushButton(tr("&Print")), *no = new QPushButton(tr("Cancel")), *apply = new QPushButton(tr("&Apply"));
    go->setDefault(true), apply->setEnabled(false);
    foot->addStretch(), foot->addWidget(go), foot->addWidget(no), foot->addWidget(apply);
    v->addWidget(tabs), v->addLayout(foot), v->setSizeConstraint(QLayout::SetFixedSize);

    QPrinterInfo info;
    auto pick = [&, list, file, status, place, note, go, pref] {
        const QString k = list->name();
        const bool add = k == u"+";
        info = add || k.isEmpty() ? QPrinterInfo() : QPrinterInfo::printerInfo(k);
        go->setEnabled(!add), pref->setEnabled(!add);
        status->setText(add ? QString() : info.isNull() || info.state() == QPrinter::Idle ? tr("Ready") : info.state() == QPrinter::Active ? tr("Printing") : tr("Paused"));
        place->setText(info.location()), note->setText(info.isNull() ? QString() : info.makeAndModel());
        file->setEnabled(!add && !k.isEmpty()), file->setChecked(!add && k.isEmpty());
        if (!add && !info.isNull()) p->setPrinterName(k);
    };
    QObject::connect(list, &QListWidget::currentItemChanged, &d, pick);
    auto more = [w] { QProcess::startDetached(QStringLiteral("system-config-printer"), {}); };
    QObject::connect(list, &QListWidget::itemActivated, &d, [&, list](QListWidgetItem *) { list->name() == u"+" ? more() : d.accept(); });
    QObject::connect(find, &QPushButton::clicked, &d, more), QObject::connect(pref, &QPushButton::clicked, &d, [&] { prefer(p, info, &d); });
    QObject::connect(go, &QPushButton::clicked, &d, &QDialog::accept), QObject::connect(no, &QPushButton::clicked, &d, &QDialog::reject);
    pick(), list->setFocus(), list->scrollToItem(list->currentItem());
    if (d.exec() != QDialog::Accepted || list->name() == u"+") return false;

    if (file->isChecked()) {
        const QString name = QFileInfo(p->docName().isEmpty() ? tr("Document") : p->docName()).completeBaseName();
        const QString to = QFileDialog::getSaveFileName(w, tr("Save the file as"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + u'/' + name + QStringLiteral(".pdf"), tr("PDF Document (*.pdf)"));
        if (to.isEmpty()) return false;
        p->setOutputFormat(QPrinter::PdfFormat), p->setOutputFileName(to);
    } else p->setOutputFormat(QPrinter::NativeFormat), p->setOutputFileName({}), p->setPrinterName(list->name());
    p->setCopyCount(n->value()), p->setCollateCopies(order->isChecked());
    if (some->isChecked()) {
        const int a = std::max(1, from->text().section(u'-', 0, 0).toInt()), b = from->text().contains(u'-') ? from->text().section(u'-', 1).toInt() : a;
        p->setPrintRange(QPrinter::PageRange), p->setFromTo(a, std::max(a, b));
    } else p->setPrintRange(sel->isChecked() ? QPrinter::Selection : QPrinter::AllPages), p->setFromTo(0, 0);
    return true;
}

bool setup(QPrinter *p, QWidget *w, Edges e) {
    QDialog d(w);
    d.setWindowTitle(tr("Page Setup"));
    auto *v = new QVBoxLayout(&d);
    auto *sheet = new Sheet;
    sheet->page = p->pageLayout();
    auto *paper = new QGroupBox(tr("Paper"));
    auto *g = new QGridLayout(paper);
    auto *size = new QComboBox, *tray = new QComboBox;
    const auto info = QPrinterInfo::defaultPrinter();
    sizes(size, info, p->pageLayout().pageSize());
    tray->addItem(tr("Automatically Select"));
    size->setMinimumWidth(230), tray->setEnabled(!info.isNull());
    auto *sl = new QLabel(tr("Si&ze:")), *tl = new QLabel(tr("&Source:"));
    sl->setBuddy(size), tl->setBuddy(tray), g->addWidget(sl, 0, 0), g->addWidget(size, 0, 1), g->addWidget(tl, 1, 0), g->addWidget(tray, 1, 1), g->setColumnStretch(1, 1);

    auto *way = new QGroupBox(tr("Orientation"));
    auto *o = new QVBoxLayout(way);
    auto *up = new QRadioButton(tr("P&ortrait")), *side = new QRadioButton(tr("L&andscape"));
    (p->pageLayout().orientation() == QPageLayout::Landscape ? side : up)->setChecked(true);
    o->addWidget(up), o->addWidget(side), o->addStretch();

    const bool in = inches();
    const auto unit = in ? QPageLayout::Inch : QPageLayout::Millimeter;
    auto *edge = new QGroupBox(in ? tr("Margins (inches)") : tr("Margins (millimeters)"));
    auto *m = new QGridLayout(edge);
    const auto now = p->pageLayout().margins(unit);
    QLineEdit *box[4];
    const std::tuple<QString, qreal, int, int> sides[]{{tr("&Left:"), now.left(), 0, 0}, {tr("&Right:"), now.right(), 0, 2}, {tr("&Top:"), now.top(), 1, 0}, {tr("&Bottom:"), now.bottom(), 1, 2}};
    auto show = [&, sheet] {
        auto n = [](QLineEdit *e) { return std::max(0., QLocale().toDouble(e->text())); };
        sheet->page = QPageLayout(size->currentData().value<QPageSize>(), side->isChecked() ? QPageLayout::Landscape : QPageLayout::Portrait, {n(box[0]), n(box[2]), n(box[1]), n(box[3])}, unit), sheet->update();
    };
    for (int i = 0; i < 4; ++i) {
        const auto &[t, x, row, col] = sides[i];
        box[i] = new QLineEdit(QLocale().toString(in ? qRound(x * 100) / 100. : qreal(qRound(x)), 'g', 6));
        auto *l = new QLabel(t);
        l->setBuddy(box[i]), box[i]->setFixedWidth(56), m->addWidget(l, row, col), m->addWidget(box[i], row, col + 1);
    }
    for (auto *b : box) QObject::connect(b, &QLineEdit::textChanged, &d, show);
    QObject::connect(side, &QRadioButton::toggled, &d, show), QObject::connect(size, &QComboBox::currentIndexChanged, &d, show);

    auto *mid = new QHBoxLayout;
    mid->addWidget(way), mid->addWidget(edge, 1);
    v->addWidget(sheet), v->addWidget(paper), v->addLayout(mid);
    QLineEdit *head = nullptr, *tail = nullptr;
    if (e.head) {
        auto *f = new QGridLayout;
        head = new QLineEdit(*e.head), tail = new QLineEdit(*e.foot);
        auto *hl = new QLabel(tr("&Header:")), *fl = new QLabel(tr("&Footer:"));
        hl->setBuddy(head), fl->setBuddy(tail);
        f->addWidget(hl, 0, 0), f->addWidget(head, 0, 1), f->addWidget(fl, 1, 0), f->addWidget(tail, 1, 1), v->addLayout(f);
    }
    auto *foot = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    QObject::connect(foot, &QDialogButtonBox::accepted, &d, &QDialog::accept), QObject::connect(foot, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    v->addWidget(foot), v->setSizeConstraint(QLayout::SetFixedSize);
    if (d.exec() != QDialog::Accepted) return false;
    show(), p->setPageLayout(sheet->page);
    if (e.head) *e.head = head->text(), *e.foot = tail->text();
    return true;
}

QString edge(const QString &t, const QString &file, int page, Qt::Alignment *side) {
    QString s;
    *side = Qt::AlignHCenter;
    for (int i = 0; i < t.size(); ++i) {
        if (t[i] != u'&' || i + 1 == t.size()) { s += t[i]; continue; }
        switch (t[++i].toLower().unicode()) {
        case 'f': s += file; break;
        case 'p': s += QString::number(page); break;
        case 'd': s += QLocale().toString(QDate::currentDate(), QLocale::ShortFormat); break;
        case 't': s += QLocale().toString(QTime::currentTime(), QLocale::ShortFormat); break;
        case 'l': *side = Qt::AlignLeft; break;
        case 'c': *side = Qt::AlignHCenter; break;
        case 'r': *side = Qt::AlignRight; break;
        case '&': s += u'&'; break;
        }
    }
    return s;
}

class Preview : public QWidget {
public:
    Preview(QPrinter *p, QWidget *w, Paint paint) : QWidget(w) {
        setAttribute(Qt::WA_DeleteOnClose);
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0), v->setSpacing(0);
        auto *bar = new Ribbon(this);
        auto *view = new QPrintPreviewWidget(p);
        auto *foot = new QWidget;
        foot->setFixedHeight(25), foot->setAutoFillBackground(true);
        QPalette q = foot->palette();
        q.setBrush(QPalette::Window, look::vertical(QRect(0, 0, 10, 25), {{0, 0xfff5f9fd}, {1, 0xffe3ebf6}})), foot->setPalette(q);
        auto *h = new QHBoxLayout(foot);
        auto *say = new QLabel;
        auto *zoom = new ZoomBar({.1, .25, .5, .75, 1, 1.25, 1.5, 2, 3, 4, 5});
        h->setContentsMargins(8, 0, 6, 0), h->addWidget(say), h->addStretch(), h->addWidget(zoom);
        v->addWidget(bar), v->addWidget(view, 1), v->addWidget(foot);
        if (auto *g = view->findChild<QGraphicsView *>()) g->setFrameShape(QFrame::NoFrame), g->setBackgroundBrush(look::tone(0xc3d1e5));
        connect(view, &QPrintPreviewWidget::paintRequested, this, paint);
        connect(zoom, &ZoomBar::changed, view, [view](qreal z) { view->setZoomFactor(z); });
        connect(zoom, &ZoomBar::changed, zoom, &ZoomBar::setValue);
        auto make = [this](const QString &icon, const QString &t, std::function<void()> f) {
            auto *a = new QAction(look::icon(icon), t, this);
            connect(a, &QAction::triggered, this, f);
            return a;
        };
        const int tab = bar->tab(prints::tr("Print preview"));
        auto *g = bar->group(tab, prints::tr("Print"), QStringLiteral("document-print"));
        g->addWidget(new RibbonButton(make(QStringLiteral("document-print"), prints::tr("Print"), [=, this] { if (ask(p, this, view->pageCount())) paint(p), close(); })));
        g->addWidget(new RibbonButton(make(QStringLiteral("document-properties"), prints::tr("Page\nsetup"), [=, this] { if (setup(p, this)) view->updatePreview(); })));
        g = bar->group(tab, prints::tr("Zoom"), QStringLiteral("zoom-in"));
        g->addWidget(new RibbonButton(make(QStringLiteral("zoom-original"), prints::tr("100\n%"), [=] { view->setZoomFactor(1); })));
        g->addWidget(leaves(make({}, prints::tr("One\npage"), [=] { view->setSinglePageViewMode(), view->fitInView(); }), 1));
        auto *two = make({}, prints::tr("Two\npages"), [=] { view->setFacingPagesViewMode(), view->fitInView(); });
        g->addWidget(leaves(two, 2));
        g = bar->group(tab, prints::tr("Preview"), QStringLiteral("go-next"));
        auto *next = make(QStringLiteral("go-next"), prints::tr("Next page"), [=] { view->setCurrentPage(view->currentPage() + 1); }), *back = make(QStringLiteral("go-previous"), prints::tr("Previous page"), [=] { view->setCurrentPage(view->currentPage() - 1); });
        g->addWidget(Ribbon::stack({new RibbonButton(next, RibbonButton::Small), new RibbonButton(back, RibbonButton::Small)}));
        g = bar->group(tab, prints::tr("Close"), QStringLiteral("dialog-close"));
        g->addWidget(new RibbonButton(make(QStringLiteral("dialog-close"), prints::tr("Close print\npreview"), [this] { close(); })));
        bar->go(0);
        auto news = [=] {
            const int k = view->currentPage(), n = view->pageCount();
            say->setText(prints::tr("Page %1 of %2").arg(k).arg(n)), next->setEnabled(k < n), back->setEnabled(k > 1), two->setEnabled(n > 1);
            zoom->setValue(view->zoomFactor());
        };
        connect(view, &QPrintPreviewWidget::previewChanged, this, news);
        connect(new QShortcut(Qt::Key_Escape, this), &QShortcut::activated, this, &QWidget::close);
        for (auto *c : w->findChildren<QWidget *>(Qt::FindDirectChildrenOnly)) if (c != this && !c->isWindow() && c->isVisible()) hidden << c;
        for (const auto &c : std::as_const(hidden)) c->hide();
        for (auto *a : w->actions()) if (a->isEnabled()) held << a, a->setEnabled(false);
        w->layout()->addWidget(this);
        show(), view->setFocus(), QTimer::singleShot(0, view, [=] { view->fitInView(), news(); });
    }

protected:
    void closeEvent(QCloseEvent *e) override {
        for (const auto &c : std::as_const(hidden)) if (c) c->show();
        for (const auto &a : std::as_const(held)) if (a) a->setEnabled(true);
        QWidget::closeEvent(e);
    }

private:
    static RibbonButton *leaves(QAction *a, int n) {
        auto *b = new RibbonButton(a);
        b->art = [n](QPainter *p, const QRect &r) {
            const look::Day day;
            p->setRenderHint(QPainter::Antialiasing);
            for (int i = 0; i < n; ++i) {
                const QRectF q(r.x() + (n == 1 ? 6.5 : .5 + i * 16), r.y() + (n == 1 ? 2.5 : 6.5), n == 1 ? 19 : 15, n == 1 ? 26 : 20);
                p->fillRect(q.translated(1.5, 1.5), QColor(0, 0, 0, 40));
                p->setPen(QColor(0x7387a3)), p->setBrush(look::vertical(q, {{0, 0xffffffff}, {1, 0xffe6edf6}})), p->drawRect(q);
                p->fillRect(QRectF(q.x() + 3, q.y() + 3, q.width() * .55, 2), QColor(0x3f7fc4));
                for (qreal y = q.y() + 8; y < q.bottom() - 3; y += 3) p->fillRect(QRectF(q.x() + 3, y, q.width() - 6, 1), QColor(0xa3b4ca));
            }
        };
        return b;
    }
    QList<QPointer<QWidget>> hidden;
    QList<QPointer<QAction>> held;
};

void preview(QPrinter *p, QWidget *w, Paint paint) { new Preview(p, w, std::move(paint)); }
}
