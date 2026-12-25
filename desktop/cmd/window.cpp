#include "../lib/paths.h"
#include "../lib/look.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <QtNetwork/QLocalServer>
#include <QtNetwork/QLocalSocket>
#include <QtWidgets>
#include <qtermwidget6/qtermwidget.h>
#include <QtDBus>
#include <unistd.h>

using namespace Qt::StringLiterals;

class Ear : public QObject {
    Q_OBJECT
public:
    Ear() { QDBusConnection::sessionBus().connect({}, QStringLiteral("/Frame"), QStringLiteral("org.heptane.Frame"), QStringLiteral("Console"), this, SLOT(hear(qlonglong, QString))); }
Q_SIGNALS:
    void said(const QString &verb);
private Q_SLOTS:
    void hear(qlonglong pid, const QString &verb) { if (pid == getpid()) Q_EMIT said(verb); }
};

namespace {

constexpr QRgb table[16] = {0xff000000, 0xff000080, 0xff008000, 0xff008080, 0xff800000, 0xff800080, 0xff808000, 0xffc0c0c0, 0xff808080, 0xff0000ff, 0xff00ff00, 0xff00ffff, 0xffff0000, 0xffff00ff, 0xffffff00, 0xffffffff};

constexpr QRgb light[16] = {0xff0c0c0c, 0xff86b6ff, 0xff7edc6a, 0xff7ce0ea, 0xffff8074, 0xffe39cf0, 0xfff2d366, 0xffeeedf0, 0xff9aa4b4, 0xffa9ccff, 0xffa5f294, 0xffa8f1f7, 0xffffaaa0, 0xfff1bffa, 0xffffe88c, 0xffffffff};

struct Conf {
    const QRgb *ink = table;
    int cursor = 0, cols = 80, rows = 25, buffer = 3000, size = 12;
    QString font = QStringLiteral("Raster Fonts");
    QColor text = table[7], back = table[0], popText = table[5], popBack = table[15];
    bool quick = false;

    static KConfigGroup group(bool bash) { return KSharedConfig::openConfig(QStringLiteral("heptanerc"))->group(bash ? QStringLiteral("Terminal") : QStringLiteral("Console")); }
    static Conf load(bool bash) {
        Conf c;
        if (bash) c.ink = light, c.text = QColor(0xeeedf0), c.back = QColor(0x012456), c.cols = 120, c.rows = 40, c.font = QStringLiteral("Lucida Console"), c.size = 14;
        const auto g = group(bash);
        c.cursor = g.readEntry("Cursor", c.cursor), c.cols = g.readEntry("Columns", c.cols), c.rows = g.readEntry("Rows", c.rows), c.buffer = g.readEntry("Buffer", c.buffer), c.size = g.readEntry("Size", c.size);
        c.font = g.readEntry("Font", c.font), c.quick = g.readEntry("QuickEdit", c.quick);
        c.text = g.readEntry("Text", c.text), c.back = g.readEntry("Background", c.back), c.popText = g.readEntry("PopupText", c.popText), c.popBack = g.readEntry("PopupBackground", c.popBack);
        return c;
    }
    void save(bool bash) const {
        auto g = group(bash);
        g.writeEntry("Cursor", cursor), g.writeEntry("Columns", cols), g.writeEntry("Rows", rows), g.writeEntry("Buffer", buffer), g.writeEntry("Size", size), g.writeEntry("Font", font), g.writeEntry("QuickEdit", quick);
        g.writeEntry("Text", text), g.writeEntry("Background", back), g.writeEntry("PopupText", popText), g.writeEntry("PopupBackground", popBack);
        g.sync();
    }
    bool raster() const { return font == u"Raster Fonts"; }
    QFont face() const {
        QFont f(raster() ? size % 16 == 0 && size != 24 ? size == 16 || size == 32 ? QStringLiteral("Heptane Raster 8x16") : QStringLiteral("Heptane Raster 8x8") : size == 8 ? QStringLiteral("Heptane Raster 8x8") : QStringLiteral("Heptane Raster 8x12") : font);
        f.setPixelSize(size);
        f.setStyleHint(QFont::Monospace);
        if (raster()) f.setStyleStrategy(QFont::NoAntialias);
        return f;
    }
    QSize cell() const { const QFontMetrics m(face()); return {m.horizontalAdvance(u'0'), m.height()}; }
    QString scheme() const {
        const QString at = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + QStringLiteral("/heptane-%1-%2.colorscheme").arg(text.rgb() & 0xffffff, 6, 16, QLatin1Char('0')).arg(back.rgb() & 0xffffff, 6, 16, QLatin1Char('0'));
        QFile f(at);
        if (!f.open(QIODevice::WriteOnly)) return QStringLiteral("Linux");
        const auto row = [&](const QString &n, QColor c) { f.write(QStringLiteral("[%1]\nColor=%2,%3,%4\nBold=false\n").arg(n).arg(c.red()).arg(c.green()).arg(c.blue()).toLatin1()); };
        row(QStringLiteral("Background"), back), row(QStringLiteral("BackgroundIntense"), back), row(QStringLiteral("Foreground"), text), row(QStringLiteral("ForegroundIntense"), text.rgb() == table[7] ? QColor(table[15]) : text);
        static const int order[] = {0, 4, 2, 6, 1, 5, 3, 7};
        for (int i = 0; i < 8; ++i) row(QStringLiteral("Color%1").arg(i), ink[order[i]]), row(QStringLiteral("Color%1Intense").arg(i), ink[order[i] + 8]);
        f.write("[General]\nDescription=Heptane\nOpacity=1\n");
        return at;
    }
};

class Popup : public QWidget {
public:
    Popup(const Conf &conf, const QStringList &l, bool ask, std::function<void(const QByteArray &)> f, QWidget *p) : QWidget(p), c(conf), lines(l), asking(ask), done(std::move(f)), at(int(l.size()) - 1) {
        const QSize z = c.cell();
        const int w = std::min(44, p->width() / z.width() - 4), h = asking ? 1 : int(std::min<qsizetype>(l.size(), 10));
        rows = h;
        resize((w + 2) * z.width(), (h + 2) * z.height());
        move((p->width() - width()) / 2 / z.width() * z.width(), (p->height() - height()) / 2 / z.height() * z.height());
        setFont(c.face()), setFocusPolicy(Qt::StrongFocus), setAttribute(Qt::WA_DeleteOnClose);
        show(), setFocus();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        const QSize z = c.cell();
        p.fillRect(rect(), c.popBack);
        p.setPen(c.popText);
        p.drawRect(QRect(z.width() / 2, z.height() / 2, width() - z.width(), height() - z.height()));
        const int room = width() / z.width() - 2, base = QFontMetrics(font()).ascent();
        if (asking) { p.drawText(z.width(), z.height() + base, QStringLiteral("Enter command number: ") + typed + u'_'); return; }
        const int first = std::clamp(at - rows + 1, 0, int(lines.size()) - rows) + (at < top ? at - std::clamp(at - rows + 1, 0, int(lines.size()) - rows) : 0);
        top = std::clamp(first, 0, int(lines.size()) - rows);
        for (int i = 0; i < rows; ++i) {
            const QRect r(z.width(), (i + 1) * z.height(), room * z.width(), z.height());
            const bool on = top + i == at;
            if (on) p.fillRect(r, c.popText);
            p.setPen(on ? c.popBack : c.popText);
            p.drawText(r.left(), r.top() + base, QStringLiteral("%1: %2").arg(top + i).arg(lines[top + i]).left(room));
        }
    }
    void keyPressEvent(QKeyEvent *e) override {
        const int k = e->key();
        if (k == Qt::Key_Escape) return end({});
        if (asking) {
            if (k == Qt::Key_Return || k == Qt::Key_Enter) return end("=" + typed.toLatin1());
            if (k == Qt::Key_Backspace) typed.chop(1); else if (!e->text().isEmpty() && e->text()[0].isDigit()) typed += e->text();
            return update();
        }
        if (k == Qt::Key_Up) at = std::max(0, at - 1);
        else if (k == Qt::Key_Down) at = std::min(int(lines.size()) - 1, at + 1);
        else if (k == Qt::Key_PageUp) at = std::max(0, at - rows);
        else if (k == Qt::Key_PageDown) at = std::min(int(lines.size()) - 1, at + rows);
        else if (k == Qt::Key_Home) at = 0;
        else if (k == Qt::Key_End) at = int(lines.size()) - 1;
        else if (k == Qt::Key_Return || k == Qt::Key_Enter) return end("!" + QByteArray::number(at));
        else if (k == Qt::Key_Left || k == Qt::Key_Right) return end("=" + QByteArray::number(at));
        update();
    }
    void focusOutEvent(QFocusEvent *) override { end({}); }

private:
    void end(const QByteArray &r) { if (auto f = std::exchange(done, nullptr)) f(r), hide(), close(); }
    Conf c;
    QStringList lines;
    bool asking;
    QString typed;
    std::function<void(const QByteArray &)> done;
    int at, rows = 0, top = 0;
};

class Preview : public QWidget {
public:
    explicit Preview(std::function<void(QPainter &, QRect)> f, QSize s, QWidget *p = nullptr) : QWidget(p), draw(std::move(f)) { setFixedSize(s); }
protected:
    void paintEvent(QPaintEvent *) override { QPainter p(this); draw(p, rect()); }
private:
    std::function<void(QPainter &, QRect)> draw;
};

class Swatches : public QWidget {
public:
    std::function<void(QColor)> picked;
    QColor now;
    Swatches() { setFixedSize(16 * 19 + 1, 20); }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        for (int i = 0; i < 16; ++i) { const QRect r(i * 19, 0, 19, 19); p.setPen(Qt::black), p.setBrush(QColor(table[i])), p.drawRect(r); if (now.rgb() == table[i]) p.setPen(qGray(table[i]) > 128 ? Qt::black : Qt::white), p.drawRect(r.adjusted(2, 2, -2, -2)); }
    }
    void mousePressEvent(QMouseEvent *e) override { now = table[std::clamp(int(e->position().x()) / 19, 0, 15)], update(), picked(now); }
};

class Properties : public QDialog {
public:
    Conf c;
    Properties(const Conf &conf, const QString &name, QWidget *p) : QDialog(p), c(conf) {
        setWindowTitle(name);
        auto *v = new QVBoxLayout(this);
        auto *t = new QTabWidget;
        t->addTab(options(), tr("Options")), t->addTab(fonts(), tr("Font")), t->addTab(sizes(), tr("Layout")), t->addTab(colors(), tr("Colors"));
        auto *b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        connect(b, &QDialogButtonBox::accepted, this, &QDialog::accept), connect(b, &QDialogButtonBox::rejected, this, &QDialog::reject);
        v->setContentsMargins(6, 7, 6, 7);
        v->addWidget(t), v->addWidget(b);
        v->setSizeConstraint(QLayout::SetFixedSize);
    }

private:
    static QVBoxLayout *box(const QString &t, QBoxLayout *to) { auto *g = new QGroupBox(t); auto *v = new QVBoxLayout(g); to->addWidget(g); return v; }
    static QSpinBox *spin(QGridLayout *g, int row, const QString &t, int lo, int hi, int &at, const std::function<void()> &f = {}) {
        auto *s = new QSpinBox;
        s->setRange(lo, hi), s->setValue(at);
        connect(s, &QSpinBox::valueChanged, s, [&at, f](int n) { at = n; if (f) f(); });
        auto *l = new QLabel(t);
        l->setBuddy(s), g->addWidget(l, row, 0), g->addWidget(s, row, 1);
        return s;
    }

    QWidget *options() {
        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        auto *cur = box(tr("Cursor Size"), v), *ed = box(tr("Edit Options"), v);
        const QString n[] = {tr("&Small"), tr("&Medium"), tr("&Large")};
        for (int i = 0; i < 3; ++i) { auto *r = new QRadioButton(n[i]); r->setChecked(c.cursor == i); connect(r, &QRadioButton::toggled, this, [this, i](bool on) { if (on) c.cursor = i; }); cur->addWidget(r); }
        auto *q = new QCheckBox(tr("&QuickEdit Mode"));
        q->setChecked(c.quick);
        connect(q, &QCheckBox::toggled, this, [this](bool on) { c.quick = on; });
        ed->addWidget(q), v->addStretch();
        return w;
    }

    QWidget *fonts() {
        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        auto *top = new QHBoxLayout, *mid = new QHBoxLayout;
        auto *sizes = new QListWidget;
        sizes->setFixedSize(82, 128);
        auto *look = new Preview([this](QPainter &p, QRect r) {
            p.fillRect(r, Qt::black);
            const QSize z = c.cell();
            const qreal k = 1600.0 / (r.width() - 10);
            p.fillRect(QRectF(4, 4, c.cols * z.width() / k, c.rows * z.height() / k), Qt::white), p.fillRect(QRectF(4, 4, c.cols * z.width() / k, 4), QColor(0x3399ff));
        }, {190, 128});
        auto *sample = new Preview([this](QPainter &p, QRect r) { p.fillRect(r, c.back), p.setPen(c.text), p.setFont(c.face()); const int h = QFontMetrics(p.font()).height(), a = QFontMetrics(p.font()).ascent(); int y = 2; for (const char *l : {"C:\\> dir", "SYSTEM       <DIR>    10-01-99   5:00a", "SYSTEM32     <DIR>    10-01-99   5:00a", "README   TXT    26926 10-01-99   5:00a", "WINDOWS  BMP    46080 10-01-99   5:00a"}) p.drawText(3, y + a, QString::fromLatin1(l)), y += h; }, {330, 64});
        auto *one = new QLabel;
        auto *l = new QListWidget;
        l->setFixedHeight(66);
        for (const auto &f : {QStringLiteral("Consolas"), QStringLiteral("Lucida Console"), QStringLiteral("Raster Fonts")}) l->addItem(f);
        const auto say = [=, this] { const QSize z = c.cell(); one->setText(tr("Each character is:\n  %1 screen pixels wide\n  %2 screen pixels high").arg(z.width()).arg(z.height())), look->update(), sample->update(); };
        const auto fill = [=, this] {
            const QSignalBlocker b(sizes);
            sizes->clear();
            for (int n : c.raster() ? QList<int>{8, 12, 16, 24, 32} : QList<int>{8, 10, 12, 14, 16, 18, 20, 24, 28, 36, 72}) { auto *i = new QListWidgetItem(c.raster() ? QStringLiteral("%1 x %2").arg(n < 24 ? 8 : 16, 2).arg(n, 2) : QString::number(n)); i->setData(Qt::UserRole, n), sizes->addItem(i); if (n == c.size) sizes->setCurrentItem(i); }
            if (!sizes->currentItem()) sizes->setCurrentRow(1), c.size = sizes->currentItem()->data(Qt::UserRole).toInt();
        };
        l->setCurrentItem(l->findItems(c.font, Qt::MatchExactly).value(0)), fill(), say();
        connect(l, &QListWidget::currentTextChanged, this, [=, this](const QString &t) { c.font = t, fill(), say(); });
        connect(sizes, &QListWidget::currentItemChanged, this, [=, this](QListWidgetItem *i) { if (i) c.size = i->data(Qt::UserRole).toInt(), say(); });
        auto *a = new QVBoxLayout, *b = new QVBoxLayout;
        a->addWidget(new QLabel(tr("Window Preview"))), a->addWidget(look), b->addWidget(new QLabel(tr("Size"))), b->addWidget(sizes);
        top->addLayout(a), top->addStretch(), top->addLayout(b);
        mid->addWidget(sample);
        v->addLayout(top), v->addWidget(new QLabel(tr("Font"))), v->addWidget(l), v->addWidget(new QLabel(tr("Selected Font: %1").arg(c.font))), v->addLayout(mid), v->addWidget(one);
        connect(l, &QListWidget::currentTextChanged, v->itemAt(3)->widget(), [q = qobject_cast<QLabel *>(v->itemAt(3)->widget())](const QString &t) { q->setText(Properties::tr("Selected Font: %1").arg(t)); });
        return w;
    }

    QWidget *sizes() {
        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        auto *b = new QGridLayout, *s = new QGridLayout;
        box(tr("Screen Buffer Size"), v)->addLayout(b), box(tr("Window Size"), v)->addLayout(s);
        spin(b, 0, tr("&Height:"), 100, 9999, c.buffer), spin(s, 0, tr("W&idth:"), 20, 400, c.cols), spin(s, 1, tr("H&eight:"), 5, 200, c.rows);
        v->addStretch();
        return w;
    }

    QWidget *colors() {
        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        auto *h = new QHBoxLayout;
        auto *l = new QVBoxLayout;
        auto *g = new QGridLayout;
        auto *grid = new Swatches;
        auto *screen = new Preview([this](QPainter &p, QRect r) { p.fillRect(r, c.back), p.setPen(c.text), p.setFont(c.face()); const int hh = QFontMetrics(p.font()).height(); for (int i = 0; i < 3; ++i) p.drawText(3, 2 + i * hh + QFontMetrics(p.font()).ascent(), i ? i == 1 ? QStringLiteral("SYSTEM       <DIR>    10-01-99   5:00a") : QStringLiteral("SYSTEM32     <DIR>    10-01-99   5:00a") : QStringLiteral("C:\\> dir")); }, {330, 44});
        auto *pop = new Preview([this](QPainter &p, QRect r) { p.fillRect(r, c.popBack), p.setPen(c.popText), p.setFont(c.face()); const int hh = QFontMetrics(p.font()).height(); for (int i = 0; i < 3; ++i) p.drawText(3, 2 + i * hh + QFontMetrics(p.font()).ascent(), i ? i == 1 ? QStringLiteral("SYSTEM       <DIR>    10-01-99   5:00a") : QStringLiteral("SYSTEM32     <DIR>    10-01-99   5:00a") : QStringLiteral("C:\\> dir")); }, {330, 44});
        static QColor Conf::*const which[] = {&Conf::text, &Conf::back, &Conf::popText, &Conf::popBack};
        const QString n[] = {tr("Screen &Text"), tr("Screen &Background"), tr("&Popup Text"), tr("Pop&up Background")};
        QSpinBox *rgb[3];
        const QString names[] = {tr("&Red:"), tr("&Green:"), tr("B&lue:")};
        for (int i = 0; i < 3; ++i) { rgb[i] = new QSpinBox, rgb[i]->setRange(0, 255); auto *t = new QLabel(names[i]); t->setBuddy(rgb[i]), g->addWidget(t, i, 0), g->addWidget(rgb[i], i, 1); }
        auto *a = rgb[0], *b = rgb[1], *d = rgb[2];
        const auto show = [=, this] { const QColor q = c.*which[now]; const QSignalBlocker x(a), y(b), z(d); a->setValue(q.red()), b->setValue(q.green()), d->setValue(q.blue()), grid->now = q, grid->update(), screen->update(), pop->update(); };
        for (int i = 0; i < 4; ++i) { auto *r = new QRadioButton(n[i]); r->setChecked(i == now); connect(r, &QRadioButton::toggled, this, [this, i, show](bool on) { if (on) now = i, show(); }); l->addWidget(r); }
        for (auto *q : {a, b, d}) connect(q, &QSpinBox::valueChanged, this, [=, this] { c.*which[now] = QColor(a->value(), b->value(), d->value()), show(); });
        grid->picked = [=, this](QColor q) { c.*which[now] = q, show(); };
        auto *vals = new QGroupBox(tr("Selected Color Values"));
        vals->setLayout(g), h->addLayout(l), h->addStretch(), h->addWidget(vals);
        v->addLayout(h), v->addWidget(grid), v->addWidget(new QLabel(tr("Selected Screen Colors"))), v->addWidget(screen), v->addWidget(new QLabel(tr("Selected Popup Colors"))), v->addWidget(pop), v->addStretch();
        show();
        return w;
    }
    int now = 0;
};

class Console : public QWidget {
public:
    Console(const QStringList &argv, const QString &dir, bool bash) : bash(bash), c(Conf::load(bash)), t(new QTermWidget(0, this)) {
        setWindowIcon(look::icon(bash ? QStringLiteral("heptane-terminal") : QStringLiteral("heptane-cmd"), QStringLiteral("utilities-terminal")));
        setWindowTitle(bash ? QCoreApplication::translate("Console", "Terminal") : QCoreApplication::translate("Console", "Command Prompt"));
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0), v->addWidget(t);
        t->setTerminalSizeHint(false), t->setScrollBarPosition(QTermWidget::ScrollBarRight), t->setMargin(0), t->setConfirmMultilinePaste(false), t->setBidiEnabled(false), t->setBoldIntense(false), t->setDrawLineChars(false);
        t->setBlinkingCursor(true), t->setKeyBindings(QStringLiteral("linux"));
        for (auto *w : t->findChildren<QWidget *>()) if (QByteArrayView(w->metaObject()->className()).contains("TerminalDisplay")) view = w;
        bar = t->findChild<QScrollBar *>();
        apply(true);

        const QString at = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + QStringLiteral("/heptane-console-%1").arg(getpid());
        QLocalServer::removeServer(at);
        server.setSocketOptions(QLocalServer::UserAccessOption), server.listen(at);
        connect(&server, &QLocalServer::newConnection, this, [this] { while (auto *s = server.nextPendingConnection()) connect(s, &QLocalSocket::readyRead, this, [this, s] { serve(s); }), serve(s); });

        QStringList env = QProcess::systemEnvironment();
        env.removeIf([](const QString &e) { return e.startsWith(QLatin1String("TERM=")) || e.startsWith(QLatin1String("COLORTERM=")); });
        env << QStringLiteral("TERM=xterm-256color") << QStringLiteral("HEPTANE_CONSOLE=") + at;
        t->setEnvironment(env);
        t->setWorkingDirectory(dir.isEmpty() ? QDir::homePath() : dir);
        t->setShellProgram(argv.value(0)), t->setArgs(argv.mid(1));
        connect(t, &QTermWidget::finished, this, &QWidget::close);
        connect(t, &QTermWidget::bell, this, [] { look::sound("bell"); });
        if (!bash) connect(t, &QTermWidget::titleChanged, this, [this] { if (!t->title().isEmpty()) name = t->title(), caption(); });
        t->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(t, &QWidget::customContextMenuRequested, this, [this](const QPoint &p) { c.quick ? quick() : menu(t->mapToGlobal(p)); });
        name = windowTitle();
        if (view) view->installEventFilter(this), view->setAcceptDrops(true), setFocusProxy(view);
        connect(&ear, &Ear::said, this, [this](const QString &verb) { act(QLatin1String(verb.toLatin1())); });
        t->startShellProgram();
        t->setFocus();
    }

protected:
    bool eventFilter(QObject *o, QEvent *e) override {
        if (e->type() == QEvent::Drop) {
            for (const auto &u : static_cast<QDropEvent *>(e)->mimeData()->urls()) t->sendText(bash ? u'\'' + u.toLocalFile() + QStringLiteral("' ") : shown(u.toLocalFile()));
            return true;
        }
        if (e->type() != QEvent::KeyPress && e->type() != QEvent::ShortcutOverride) return QWidget::eventFilter(o, e);
        auto *k = static_cast<QKeyEvent *>(e);
        const bool enter = k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter, esc = k->key() == Qt::Key_Escape;
        const bool picked = !t->selectedText().isEmpty();
        if (mode == Idle && !(picked && (enter || esc))) return QWidget::eventFilter(o, e);
        if (e->type() == QEvent::ShortcutOverride) return k->accept(), true;
        if (enter && mode != Scrolling) copy();
        if (enter || esc) { mode = Idle, clear(), caption(); return true; }
        if (mode == Scrolling) {
            const int d = k->key() == Qt::Key_Up ? -1 : k->key() == Qt::Key_Down ? 1 : k->key() == Qt::Key_PageUp ? -c.rows : k->key() == Qt::Key_PageDown ? c.rows : k->key() == Qt::Key_Home ? -99999 : k->key() == Qt::Key_End ? 99999 : 0;
            if (bar) bar->setValue(bar->value() + d);
        } else if (mode == Marking) {
            const int w = t->screenColumnsCount(), h = t->screenLinesCount();
            if (k->key() == Qt::Key_Left) at.rx()--; else if (k->key() == Qt::Key_Right) at.rx()++; else if (k->key() == Qt::Key_Up) at.ry()--; else if (k->key() == Qt::Key_Down) at.ry()++; else if (k->key() == Qt::Key_Home) at.setX(0); else if (k->key() == Qt::Key_End) at.setX(w - 1);
            at = {std::clamp(at.x(), 0, w - 1), std::clamp(at.y(), 0, h - 1)};
            if (!(k->modifiers() & Qt::ShiftModifier)) from = at;
            select();
        }
        return true;
    }
    void closeEvent(QCloseEvent *e) override { e->accept(), QCoreApplication::exit(); }

private:
    enum { Idle, Marking, Scrolling };

    static QString shown(QString p) { p = QStringLiteral("C:") + QString::fromStdString(paths::shown(p.toStdString())).replace(u'/', u'\\'); return p.contains(u' ') ? u'"' + p + u'"' : p; }
    void caption() { setWindowTitle((mode == Marking ? QCoreApplication::translate("Console", "Mark ") : mode == Scrolling ? QCoreApplication::translate("Console", "Scroll ") : QString()) + name); }
    void copy() {
        if (marked.isNull()) return t->copyClipboard();
        QStringList rows;
        for (int y = marked.top(); y <= marked.bottom(); ++y) {
            t->setSelectionStart(y, marked.left()), t->setSelectionEnd(y, marked.right());
            QString s = t->selectedText();
            while (!s.isEmpty() && s.back().isSpace()) s.chop(1);
            rows << s;
        }
        while (rows.size() > 1 && rows.last().isEmpty()) rows.removeLast();
        QGuiApplication::clipboard()->setText(rows.join(u'\n'));
    }
    void clear() { marked = {}, t->setSelectionStart(0, 0), t->setSelectionEnd(0, 0); QMouseEvent p(QEvent::MouseButtonPress, {-1, -1}, {-1, -1}, Qt::LeftButton, Qt::LeftButton, {}); if (view) QCoreApplication::sendEvent(view, &p); QMouseEvent r(QEvent::MouseButtonRelease, {-1, -1}, {-1, -1}, Qt::LeftButton, {}, {}); if (view) QCoreApplication::sendEvent(view, &r), fresh(); }
    void fresh() { if (view) QMetaObject::invokeMethod(view, "scrollBarPositionChanged", Q_ARG(int, 0)); }
    void select() { mark(QRect(from, at).normalized().translated(0, bar ? bar->value() : 0)); }
    void mark(QRect r) { marked = r, t->setSelectionStart(r.top(), r.left()), t->setSelectionEnd(r.bottom(), r.right()), fresh(); }
    void quick() { if (t->selectedText().isEmpty()) t->pasteClipboard(); else copy(), clear(); }

    void apply(bool first) {
        t->setColorScheme(c.scheme()), t->setTerminalFont(c.face()), t->setHistorySize(c.buffer);
        t->setKeyboardCursorShape(c.cursor == 2 ? Konsole::Emulation::KeyboardCursorShape::BlockCursor : Konsole::Emulation::KeyboardCursorShape::UnderlineCursor);
        if (first || c.cols != t->screenColumnsCount() || c.rows != t->screenLinesCount()) fit();
    }
    void fit() { const QSize z = c.cell(); resize(c.cols * z.width() + style()->pixelMetric(QStyle::PM_ScrollBarExtent), c.rows * z.height()); }

    void menu(QPoint p) {
        QMenu m;
        const auto add = [&](const char *s, const char *verb, bool on = true) { m.addAction(QCoreApplication::translate("Console", s), this, [this, verb] { act(QLatin1String(verb)); })->setEnabled(on); };
        add("Mar&k", "mark"), add("Cop&y\tEnter", "copy", !t->selectedText().isEmpty()), add("&Paste", "paste", !QGuiApplication::clipboard()->text().isEmpty());
        add("Select &All", "all"), add("Scro&ll", "scroll"), add("&Find...", "find");
        m.exec(p);
    }

    void act(QLatin1StringView verb) {
        if (verb == "mark"_L1) mode = Marking, at = from = {0, 0}, caption(), select();
        else if (verb == "copy"_L1) copy(), clear();
        else if (verb == "paste"_L1) t->pasteClipboard();
        else if (verb == "all"_L1) mark({0, 0, t->screenColumnsCount(), t->historyLinesCount() + t->screenLinesCount()});
        else if (verb == "scroll"_L1) mode = Scrolling, caption();
        else if (verb == "find"_L1) t->toggleShowSearchBar();
        else properties(verb == "defaults"_L1);
    }

    void properties(bool all) {
        Properties d(c, all ? QCoreApplication::translate("Console", "Console Windows Properties") : u'"' + (bash ? windowTitle() : QCoreApplication::translate("Console", "Command Prompt")) + QStringLiteral("\" ") + QCoreApplication::translate("Console", "Properties"), this);
        if (d.exec() == QDialog::Accepted) c = d.c, c.save(bash), apply(false);
    }

    void serve(QLocalSocket *s) {
        QByteArray b = s->property("data").toByteArray() + s->readAll();
        s->setProperty("data", b);
        const auto n = b.indexOf('\n');
        if (n < 0) return;
        const auto head = b.left(n).split(' ');
        const QByteArray body = b.mid(n + 1);
        if (body.size() < head.value(1).toLongLong()) return;
        const auto end = [s](const QByteArray &r) { s->write(r), s->flush(), s->disconnectFromServer(), s->deleteLater(); };
        s->disconnect(this);
        const QByteArray verb = head[0];
        if (verb == "history" || verb == "number") { new Popup(c, QString::fromUtf8(body).split(u'\n', Qt::SkipEmptyParts), verb == "number", [this, end](const QByteArray &r) { end(r), t->setFocus(); }, this); return; }
        if (verb == "color" && body.size() == 2) c.back = table[body.left(1).toInt(nullptr, 16)], c.text = table[body.right(1).toInt(nullptr, 16)], t->setColorScheme(c.scheme());
        else if (verb == "size") c.cols = std::clamp(body.split(' ').value(0).toInt(), 20, 400), c.rows = std::clamp(body.split(' ').value(1).toInt(), 5, 200), fit();
        else if (verb == "clip") QGuiApplication::clipboard()->setText(QString::fromUtf8(body));
        end({});
    }

    bool bash;
    Conf c;
    QTermWidget *t;
    QWidget *view = nullptr;
    QScrollBar *bar = nullptr;
    QLocalServer server;
    Ear ear;
    QString name;
    int mode = Idle;
    QPoint at, from;
    QRect marked;
};

}

int main(int argc, char **argv) {
    QStringList a, run;
    for (int i = 1; i < argc; ++i) a << QString::fromLocal8Bit(argv[i]);
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("heptane-cmd"));
    QString dir;
    bool bash = false;
    while (!a.isEmpty()) {
        const QString f = a.takeFirst();
        if (f == u"--workdir") dir = a.isEmpty() ? QString() : a.takeFirst();
        else if (f == u"--shell") bash = true;
        else if (f == u"-e" || f == u"-x") { run = a; break; }
        else { run = QStringList{QStringLiteral("/usr/lib/heptane/cmd"), f} + a; break; }
    }
    app.setDesktopFileName(bash ? QStringLiteral("heptane-terminal") : QStringLiteral("heptane-cmd"));
    if (run.size() == 1) run = QProcess::splitCommand(run[0]);
    if (run.isEmpty()) run << (bash ? QStringLiteral("/bin/bash") : QStringLiteral("/usr/lib/heptane/cmd"));
    Console w(run, dir, bash);
    w.show();
    return app.exec();
}

#include "window.moc"
