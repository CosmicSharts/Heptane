#include "apps.h"
#include "../lib/print.h"

class Notepad : public QMainWindow {
    Q_OBJECT
public:
    explicit Notepad(const QString &path) {
        setAttribute(Qt::WA_DeleteOnClose);
        look::remember(this, QStringLiteral("notepad"), {780, 560});
        edit = new QPlainTextEdit;
        edit->setFrameShape(QFrame::NoFrame);
        edit->setFont(conf.value("font", QFont(QStringLiteral("Lucida Console"), 10)).value<QFont>());
        edit->setTabStopDistance(8 * edit->fontMetrics().horizontalAdvance(u' '));
        setCentralWidget(edit);
        wrap(conf.value("wrap", false).toBool());

        auto *f = menuBar()->addMenu(tr("&File"));
        f->addAction(tr("&New"), QKeySequence::New, this, [this] { if (settle()) name.clear(), edit->clear(), mark(); });
        f->addAction(tr("&Open..."), QKeySequence::Open, this, [this] {
            if (!settle()) return;
            const QString p = QFileDialog::getOpenFileName(this, tr("Open"), folder(), tr("Text Documents (*.txt);;All Files (*)"));
            if (!p.isEmpty()) load(p);
        });
        f->addAction(tr("&Save"), QKeySequence::Save, this, [this] { save(name); });
        f->addAction(tr("Save &As..."), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S), this, [this] { save({}); });
        f->addSeparator();
        f->addAction(tr("Page Set&up..."), this, [this] { if (prints::setup(printer(), this, {&head, &foot})) conf.setValue("header", head), conf.setValue("footer", foot); });
        f->addAction(tr("&Print..."), QKeySequence::Print, this, [this] { if (prints::ask(printer(), this, 0, edit->textCursor().hasSelection())) lay(printer()); });
        f->addSeparator();
        f->addAction(tr("E&xit"), this, &QWidget::close);

        auto *e = menuBar()->addMenu(tr("&Edit"));
        auto *undo = e->addAction(tr("&Undo"), QKeySequence::Undo, edit, &QPlainTextEdit::undo);
        e->addSeparator();
        auto *cut = e->addAction(tr("Cu&t"), QKeySequence::Cut, edit, &QPlainTextEdit::cut), *copy = e->addAction(tr("&Copy"), QKeySequence::Copy, edit, &QPlainTextEdit::copy);
        e->addAction(tr("&Paste"), QKeySequence::Paste, edit, &QPlainTextEdit::paste);
        auto *del = e->addAction(tr("De&lete"), this, [this] { edit->textCursor().removeSelectedText(); });
        del->setShortcut(QKeySequence::Delete), del->setShortcutContext(Qt::WidgetShortcut);
        e->addSeparator();
        e->addAction(tr("&Find..."), QKeySequence::Find, this, [this] { find(false); });
        e->addAction(tr("Find &Next"), QKeySequence(Qt::Key_F3), this, [this] { what.isEmpty() ? find(false) : void(next()); });
        e->addAction(tr("&Replace..."), QKeySequence(Qt::CTRL | Qt::Key_H), this, [this] { find(true); });
        e->addAction(tr("&Go To..."), QKeySequence(Qt::CTRL | Qt::Key_G), this, [this] {
            bool ok;
            const int n = QInputDialog::getInt(this, tr("Go To Line"), tr("Line number:"), edit->textCursor().blockNumber() + 1, 1, edit->blockCount(), 1, &ok);
            if (ok) edit->setTextCursor(QTextCursor(edit->document()->findBlockByNumber(n - 1)));
        });
        e->addSeparator();
        e->addAction(tr("Select &All"), QKeySequence::SelectAll, edit, &QPlainTextEdit::selectAll);
        e->addAction(tr("Time/&Date"), QKeySequence(Qt::Key_F5), this, [this] { edit->insertPlainText(QLocale().toString(QTime::currentTime(), QLocale::ShortFormat) + u' ' + QLocale().toString(QDate::currentDate(), QLocale::ShortFormat)); });
        for (auto *a : {cut, copy, del}) a->setEnabled(false), connect(edit, &QPlainTextEdit::copyAvailable, a, &QAction::setEnabled);
        undo->setEnabled(false), connect(edit, &QPlainTextEdit::undoAvailable, undo, &QAction::setEnabled);

        auto *o = menuBar()->addMenu(tr("F&ormat"));
        auto *w = o->addAction(tr("&Word Wrap"));
        w->setCheckable(true), w->setChecked(conf.value("wrap", false).toBool());
        connect(w, &QAction::toggled, this, [this](bool on) { conf.setValue("wrap", on), wrap(on); });
        o->addAction(tr("&Font..."), this, [this] {
            bool ok;
            const QFont x = QFontDialog::getFont(&ok, edit->font(), this, tr("Font"));
            if (ok) edit->setFont(x), conf.setValue("font", x);
        });
        auto *v = menuBar()->addMenu(tr("&View"));
        auto *s = v->addAction(tr("&Status Bar"));
        s->setCheckable(true), s->setChecked(conf.value("status", false).toBool());
        connect(s, &QAction::toggled, this, [this](bool on) { conf.setValue("status", on), statusBar()->setVisible(on); });
        where = new QLabel;
        where->setMinimumWidth(150);
        statusBar()->addPermanentWidget(where), statusBar()->setVisible(s->isChecked());
        menuBar()->addMenu(tr("&Help"))->addAction(tr("&About Notepad"), this, [] { QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall("org.heptane.Shell", "/Shell", "org.heptane.Shell", "About")); });

        connect(edit, &QPlainTextEdit::cursorPositionChanged, this, [this] { where->setText(tr("Ln %1, Col %2").arg(edit->textCursor().blockNumber() + 1).arg(edit->textCursor().positionInBlock() + 1)); });
        connect(edit, &QPlainTextEdit::modificationChanged, this, &QWidget::setWindowModified);
        setAcceptDrops(true), edit->setAcceptDrops(false);
        path.isEmpty() ? mark() : load(path);
    }

protected:
    void closeEvent(QCloseEvent *e) override { settle() ? e->accept() : e->ignore(); }
    void dragEnterEvent(QDragEnterEvent *e) override { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }
    void dropEvent(QDropEvent *e) override { if (const auto u = e->mimeData()->urls().value(0); u.isLocalFile() && settle()) load(u.toLocalFile()); }

private:
    QString folder() const { return name.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) : QFileInfo(name).path(); }
    QPrinter *printer() {
        if (!out) out = std::make_unique<QPrinter>(QPrinter::HighResolution), out->setPageMargins({.75, 1, .75, 1}, QPageLayout::Inch);
        out->setDocName(name.isEmpty() ? tr("Untitled") : QFileInfo(name).fileName());
        return out.get();
    }
    void lay(QPrinter *p) {
        QTextDocument d(p->printRange() == QPrinter::Selection ? edit->textCursor().selection().toPlainText() : edit->toPlainText());
        d.setDefaultFont(edit->font()), d.setDocumentMargin(0);
        QPainter q(p);
        const qreal k = p->resolution() / 96.;
        QSizeF s = p->pageRect(QPrinter::DevicePixel).size() / k;
        const qreal line = QFontMetricsF(edit->font()).lineSpacing() * 2;
        const QSizeF in(s.width(), s.height() - line * 2);
        d.setPageSize(in);
        const int all = d.pageCount(), a = p->fromPage() ? p->fromPage() : 1, b = p->toPage() ? std::min(all, p->toPage()) : all;
        q.scale(k, k);
        for (int i = a; i <= b; ++i) {
            if (i > a) p->newPage();
            QFont x = edit->font();
            x.setPixelSize(QFontInfo(edit->font()).pixelSize()), q.setFont(x), q.setPen(Qt::black);
            Qt::Alignment side;
            const QString t = prints::edge(head, out->docName(), i, &side);
            q.drawText(QRectF(0, 0, s.width(), line), side | Qt::AlignTop, t);
            const QString f = prints::edge(foot, out->docName(), i, &side);
            q.drawText(QRectF(0, s.height() - line, s.width(), line), side | Qt::AlignBottom, f);
            q.save(), q.translate(0, line - (i - 1) * in.height());
            d.drawContents(&q, QRectF(0, (i - 1) * in.height(), in.width(), in.height()));
            q.restore();
        }
    }
    void wrap(bool on) {
        edit->setLineWrapMode(on ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
        edit->setHorizontalScrollBarPolicy(on ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAlwaysOn);
        edit->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    }
    void mark() {
        edit->document()->setModified(false);
        setWindowTitle(tr("%1 - Notepad").arg(name.isEmpty() ? tr("Untitled") : QFileInfo(name).fileName()));
    }
    void load(const QString &p) {
        QFile f(p);
        if (!f.exists()) {
            if (look::ask(this, tr("Notepad"), tr("Cannot find the %1 file. Do you want to create a new file?").arg(QFileInfo(p).fileName()), {{tr("Yes"), QMessageBox::Yes}, {tr("No"), QMessageBox::No}}) == QMessageBox::Yes) name = p;
            return mark();
        }
        if (!f.open(QIODevice::ReadOnly)) return mark(), void(QMessageBox::warning(this, tr("Notepad"), look::path(p) + u'\n' + (!QFileInfo(p).isReadable() ? tr("You don't have permission to open this file.\nContact the owner of the file or an administrator to obtain permission.") : f.errorString())));
        const auto b = f.readAll();
        QStringDecoder d(QStringConverter::encodingForData(b).value_or(QStringConverter::Utf8));
        QString t = d(b);
        if (d.hasError()) t = QString::fromLatin1(b);
        crlf = t.contains(u"\r\n");
        edit->setPlainText(t);
        name = p;
        mark();
    }
    bool save(QString p) {
        if (p.isEmpty()) p = QFileDialog::getSaveFileName(this, tr("Save As"), folder() + (name.isEmpty() ? QStringLiteral("/Untitled.txt") : u'/' + QFileInfo(name).fileName()), tr("Text Documents (*.txt);;All Files (*)"));
        if (p.isEmpty()) return false;
        QSaveFile f(p);
        f.setDirectWriteFallback(true);
        QString t = edit->toPlainText();
        if (crlf) t.replace(u'\n', QStringLiteral("\r\n"));
        if (!f.open(QIODevice::WriteOnly) || f.write(t.toUtf8()) < 0 || !f.commit()) {
            if (QFileInfo(p).exists() ? QFileInfo(p).isWritable() : QFileInfo(QFileInfo(p).path()).isWritable()) return QMessageBox::critical(this, tr("Notepad"), f.errorString()), false;
            const QString safe = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
            if (QMessageBox::warning(this, tr("Notepad"), look::path(p) + u'\n' + tr("You don't have permission to save in this location.\nContact the administrator to obtain permission.\n\nWould you like to save in the Documents folder instead?"), QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) return false;
            p = QFileDialog::getSaveFileName(this, tr("Save As"), safe + u'/' + QFileInfo(p).fileName(), tr("Text Documents (*.txt);;All Files (*)"));
            return !p.isEmpty() && save(p);
        }
        name = p;
        mark();
        return true;
    }
    bool settle() {
        if (!edit->document()->isModified() || (name.isEmpty() && edit->document()->isEmpty())) return true;
        const auto r = look::ask(this, tr("Notepad"), tr("Do you want to save changes to %1?").arg(name.isEmpty() ? tr("Untitled") : look::path(name)), {{tr("&Save"), QMessageBox::Save}, {tr("Do&n't Save"), QMessageBox::Discard}, {tr("Cancel"), QMessageBox::Cancel}});
        return r == QMessageBox::Discard || (r == QMessageBox::Save && save(name));
    }
    bool next() {
        auto f = sense ? QTextDocument::FindCaseSensitively : QTextDocument::FindFlags();
        if (up) f |= QTextDocument::FindBackward;
        if (edit->find(what, f)) return true;
        QMessageBox::information(box ? static_cast<QWidget *>(box) : this, tr("Notepad"), tr("Cannot find \"%1\"").arg(what));
        return false;
    }
    void find(bool swap) {
        delete box;
        box = new QDialog(this);
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->setWindowTitle(swap ? tr("Replace") : tr("Find"));
        auto *g = new QGridLayout(box);
        auto *a = new QLineEdit(edit->textCursor().hasSelection() ? edit->textCursor().selectedText() : what), *b = new QLineEdit;
        a->setMinimumWidth(190), a->selectAll();
        auto *go = new QPushButton(tr("&Find Next")), *stop = new QPushButton(tr("Cancel"));
        auto *match = new QCheckBox(tr("Match &case"));
        match->setChecked(sense);
        auto *find = new QLabel(tr("Fi&nd what:"));
        find->setBuddy(a);
        g->addWidget(find, 0, 0), g->addWidget(a, 0, 1, 1, 2), g->addWidget(go, 0, 3);
        auto take = [=, this] { what = a->text(), sense = match->isChecked(); };
        connect(go, &QPushButton::clicked, box, [=, this] { take(), next(); });
        connect(stop, &QPushButton::clicked, box, &QWidget::close);
        connect(a, &QLineEdit::textChanged, go, [go](const QString &t) { go->setEnabled(!t.isEmpty()); });
        go->setEnabled(!a->text().isEmpty()), go->setDefault(true);
        if (swap) {
            up = false;
            auto *one = new QPushButton(tr("&Replace")), *all = new QPushButton(tr("Replace &All"));
            auto *with = new QLabel(tr("Re&place with:"));
            with->setBuddy(b);
            g->addWidget(with, 1, 0), g->addWidget(b, 1, 1, 1, 2);
            g->addWidget(one, 1, 3), g->addWidget(all, 2, 3), g->addWidget(stop, 3, 3), g->addWidget(match, 3, 0, 1, 2);
            connect(one, &QPushButton::clicked, box, [=, this] {
                take();
                if (edit->textCursor().selectedText().compare(what, sense ? Qt::CaseSensitive : Qt::CaseInsensitive) == 0) edit->insertPlainText(b->text());
                next();
            });
            connect(all, &QPushButton::clicked, box, [=, this] {
                take();
                QTextCursor c(edit->document());
                c.beginEditBlock();
                for (auto m = edit->document()->find(what, 0, sense ? QTextDocument::FindCaseSensitively : QTextDocument::FindFlags()); !m.isNull(); m = edit->document()->find(what, m, sense ? QTextDocument::FindCaseSensitively : QTextDocument::FindFlags())) m.insertText(b->text());
                c.endEditBlock();
            });
        } else {
            auto *dir = new QGroupBox(tr("Direction"));
            auto *h = new QHBoxLayout(dir);
            auto *u = new QRadioButton(tr("&Up")), *d = new QRadioButton(tr("&Down"));
            (up ? u : d)->setChecked(true);
            connect(u, &QRadioButton::toggled, this, [this](bool on) { up = on; });
            h->addWidget(u), h->addWidget(d);
            g->addWidget(match, 1, 0, 1, 2, Qt::AlignBottom), g->addWidget(dir, 1, 2), g->addWidget(stop, 1, 3, Qt::AlignTop);
        }
        box->layout()->setSizeConstraint(QLayout::SetFixedSize);
        box->show();
    }

    QSettings conf{QStringLiteral("heptane"), QStringLiteral("notepad")};
    QString head = conf.value("header", "&f").toString(), foot = conf.value("footer", tr("Page &p")).toString();
    QPlainTextEdit *edit;
    QLabel *where;
    QPointer<QDialog> box;
    std::unique_ptr<QPrinter> out;
    QString name, what;
    bool sense = false, up = false, crlf = false;
};

QWidget *notepad() {
    const QString p = qApp->arguments().value(1);
    return new Notepad(p.startsWith(u"file:") ? QUrl(p).toLocalFile() : p);
}

#include "notepad.moc"
