#include "apps.h"
#include <unicode/uchar.h>

static QString named(char32_t c) {
    char b[200];
    UErrorCode e = U_ZERO_ERROR;
    if (!u_charName(UChar32(c), U_EXTENDED_CHAR_NAME, b, sizeof b, &e) || U_FAILURE(e)) return {};
    QString s = QString::fromLatin1(b).toLower();
    bool up = true;
    for (auto &x : s) {
        if (up) x = x.toUpper();
        up = x == u' ' || x == u'-';
    }
    return s;
}
static QString hex(char32_t c) { return QStringLiteral("U+") + QString::number(c, 16).toUpper().rightJustified(4, u'0'); }
static QString text(char32_t c) { return QString::fromUcs4(&c, 1); }

class Grid : public QAbstractScrollArea {
public:
    static constexpr int Cols = 20, Rows = 10, W = 23, H = 24;
    std::function<void(char32_t)> chosen, moved;
    QList<char32_t> all;
    QFont font;
    int now = 0;
    Grid() {
        setFixedSize(Cols * W + 1 + 2 + 17, Rows * H + 1 + 2);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn), setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff), setFocusPolicy(Qt::StrongFocus);
        big = new Big(this);
        big->hide();
    }
    void set(const QList<char32_t> &l) {
        all = l, now = 0, big->hide();
        verticalScrollBar()->setRange(0, std::max(0, int((all.size() + Cols - 1) / Cols) - Rows)), verticalScrollBar()->setPageStep(Rows), verticalScrollBar()->setValue(0);
        viewport()->update(), tell();
    }
    void pick(int i, bool show) {
        if (i < 0 || i >= all.size()) return;
        now = i;
        const int row = i / Cols, top = verticalScrollBar()->value();
        if (row < top) verticalScrollBar()->setValue(row);
        if (row >= top + Rows) verticalScrollBar()->setValue(row - Rows + 1);
        big->setVisible(show), viewport()->update(), place(), tell();
    }

protected:
    struct Big : QWidget {
        Grid *g;
        explicit Big(Grid *g) : QWidget(g->viewport()), g(g) { resize(58, 58), setAttribute(Qt::WA_TransparentForMouseEvents); }
        void paintEvent(QPaintEvent *) override {
            QPainter p(this);
            for (int k = 1; k < 5; ++k) p.fillRect(k + 1, k + 1, 52, 52, QColor(0, 0, 0, 26));
            p.fillRect(0, 0, 52, 52, look::tone(0x3c7fb1)), p.fillRect(1, 1, 50, 50, look::tone(0xffffff));
            QFont f = g->font;
            f.setPixelSize(32), p.setFont(f);
            if (g->now < g->all.size()) p.drawText(QRect(1, 1, 50, 50), Qt::AlignCenter, text(g->all[g->now]));
        }
    };
    void tell() { if (now < all.size() && moved) moved(all[now]); }
    QRect cell(int i) const { return {i % Cols * W, (i / Cols - verticalScrollBar()->value()) * H, W, H}; }
    void place() {
        const QRect c = cell(now);
        big->move(std::clamp(c.center().x() - 25, 0, viewport()->width() - 58), std::clamp(c.center().y() - 25, 0, viewport()->height() - 58)), big->update();
        if (!viewport()->rect().contains(c.center())) big->hide();
    }
    void scrollContentsBy(int, int) override { place(), viewport()->update(); }
    int at(QPoint p) const { return p.x() < Cols * W && p.y() < Rows * H ? (p.y() / H + verticalScrollBar()->value()) * Cols + p.x() / W : -1; }
    void paintEvent(QPaintEvent *) override {
        QPainter p(viewport());
        p.setFont(font);
        const int from = verticalScrollBar()->value() * Cols;
        for (int i = from; i < std::min(int(all.size()), from + Rows * Cols); ++i) {
            const QRect c = cell(i);
            if (i == now) p.fillRect(c, hasFocus() ? look::tone(0x3399ff) : look::tone(0xd8d8d8));
            p.setPen(i == now && hasFocus() ? QColor(Qt::white) : look::tone(0)), p.drawText(c.adjusted(1, 0, 0, 0), Qt::AlignCenter, text(all[i]));
        }
        p.setPen(look::tone(0xc8ccd2));
        for (int x = 0; x <= Cols; ++x) p.drawLine(x * W, 0, x * W, Rows * H);
        for (int y = 0; y <= Rows; ++y) p.drawLine(0, y * H, Cols * W, y * H);
    }
    void mousePressEvent(QMouseEvent *e) override { if (e->button() == Qt::LeftButton) pick(at(e->pos()), true); }
    void mouseMoveEvent(QMouseEvent *e) override { if (const int i = at(e->pos()); i != now && viewport()->rect().contains(e->pos())) pick(i, true); }
    void mouseDoubleClickEvent(QMouseEvent *e) override { if (at(e->pos()) == now && now < all.size()) chosen(all[now]); }
    void focusOutEvent(QFocusEvent *e) override { big->hide(), QAbstractScrollArea::focusOutEvent(e), viewport()->update(); }
    void focusInEvent(QFocusEvent *e) override { QAbstractScrollArea::focusInEvent(e), viewport()->update(); }
    void keyPressEvent(QKeyEvent *e) override {
        const int k = e->key(), d = k == Qt::Key_Left ? -1 : k == Qt::Key_Right ? 1 : k == Qt::Key_Up ? -Cols : k == Qt::Key_Down ? Cols : k == Qt::Key_PageUp ? -Cols * Rows : k == Qt::Key_PageDown ? Cols * Rows : 0;
        if (d) return pick(std::clamp(now + d, 0, std::max(0, int(all.size()) - 1)), big->isVisible());
        if (k == Qt::Key_Home || k == Qt::Key_End) return pick(k == Qt::Key_Home ? 0 : int(all.size()) - 1, big->isVisible());
        if (k == Qt::Key_Space) return pick(now, !big->isVisible());
        if ((k == Qt::Key_Return || k == Qt::Key_Enter) && now < all.size()) return chosen(all[now]);
        QAbstractScrollArea::keyPressEvent(e);
    }
    Big *big;
};

class CharMap : public QWidget {
public:
    CharMap() : conf(QStringLiteral("heptane"), QStringLiteral("charmap")) {
        setAttribute(Qt::WA_DeleteOnClose), setWindowTitle(QObject::tr("Character Map"));
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(10, 9, 10, 0), v->setSpacing(7), v->setSizeConstraint(QLayout::SetFixedSize);
        auto label = [](const QString &t, QWidget *b) { auto *l = new QLabel(t); l->setBuddy(b); return l; };
        auto *a = new QHBoxLayout;
        fonts->addItems(look::fonts());
        fonts->setFixedWidth(270), fonts->setMaxVisibleItems(20);
        auto *help = new QPushButton(QObject::tr("&Help"));
        a->addWidget(label(QObject::tr("&Font :"), fonts)), a->addWidget(fonts), a->addStretch(), a->addWidget(help), v->addLayout(a);
        v->addWidget(grid);
        auto *b = new QHBoxLayout;
        auto *select = new QPushButton(QObject::tr("&Select")), *copy = new QPushButton(QObject::tr("&Copy"));
        b->addWidget(label(QObject::tr("Ch&aracters to copy :"), line)), b->addWidget(line, 1), b->addWidget(select), b->addWidget(copy), v->addLayout(b);
        copy->setEnabled(false), select->setDefault(true);
        auto *more = new QCheckBox(QObject::tr("Ad&vanced view"));
        v->addWidget(more);
        extra = new QWidget;
        auto *g = new QGridLayout(extra);
        g->setContentsMargins(0, 0, 0, 0), g->setHorizontalSpacing(8), g->setVerticalSpacing(7);
        go->setFixedWidth(70), go->setMaxLength(6), by->addItem(QObject::tr("All"));
        for (const auto &[name, from, to] : blocks()) by->addItem(name);
        by->setMinimumWidth(230);
        auto *look = new QPushButton(QObject::tr("S&earch"));
        g->addWidget(label(QObject::tr("&Group by :"), by), 0, 0), g->addWidget(by, 0, 1), g->addWidget(label(QObject::tr("Go to &Unicode :"), go), 0, 2), g->addWidget(go, 0, 3);
        g->addWidget(label(QObject::tr("Sea&rch for :"), find), 1, 0), g->addWidget(find, 1, 1), g->addWidget(look, 1, 2, Qt::AlignLeft), g->setColumnStretch(4, 1);
        v->addWidget(extra);
        auto *foot = new QFrame;
        auto *h = new QHBoxLayout(foot);
        h->setContentsMargins(2, 3, 2, 5), h->addWidget(state), v->addWidget(foot);
        state->setMinimumHeight(16);
        grid->moved = [this](char32_t c) { state->setText(hex(c) + QStringLiteral(": ") + named(c)); };
        grid->chosen = [this](char32_t c) { line->insert(text(c)); };
        connect(select, &QPushButton::clicked, this, [this] { if (grid->now < grid->all.size()) grid->chosen(grid->all[grid->now]); });
        connect(copy, &QPushButton::clicked, this, [this] { QGuiApplication::clipboard()->setText(line->hasSelectedText() ? line->selectedText() : line->text()); });
        connect(line, &QLineEdit::textChanged, copy, [copy](const QString &t) { copy->setEnabled(!t.isEmpty()); });
        connect(fonts, &QComboBox::currentTextChanged, this, [this] { fill(); });
        connect(by, &QComboBox::currentIndexChanged, this, [this] { find->clear(), fill(); });
        auto search = [=, this] {
            if (look->text() == QObject::tr("R&eset")) find->clear(); else if (find->text().trimmed().isEmpty()) return;
            fill(), look->setText(find->text().isEmpty() ? QObject::tr("S&earch") : QObject::tr("R&eset"));
        };
        connect(look, &QPushButton::clicked, this, search);
        connect(find, &QLineEdit::textEdited, this, [look] { look->setText(QObject::tr("S&earch")); });
        connect(find, &QLineEdit::returnPressed, this, search);
        connect(go, &QLineEdit::textEdited, this, [this](const QString &t) {
            bool ok;
            const uint c = t.toUInt(&ok, 16);
            if (const int i = int(std::ranges::lower_bound(grid->all, char32_t(c)) - grid->all.begin()); ok && t.size() > 1 && i < grid->all.size()) grid->pick(i, true);
        });
        connect(more, &QCheckBox::toggled, this, [this](bool on) { extra->setVisible(on), conf.setValue("more", on); });
        connect(help, &QPushButton::clicked, this, [] { QDesktopServices::openUrl(QUrl(QStringLiteral("https://help.ubuntu.com"))); });
        more->setChecked(conf.value("more", false).toBool()), extra->setVisible(more->isChecked());
        const int at = fonts->findText(conf.value("font", QStringLiteral("Selawik")).toString());
        fonts->setCurrentIndex(std::max(0, at)), fill(), grid->setFocus();
    }
    ~CharMap() override { conf.setValue("font", fonts->currentText()); }

private:
    static const QList<std::tuple<QString, char32_t, char32_t>> &blocks() {
        static const QList<std::tuple<QString, char32_t, char32_t>> l{
            {QObject::tr("Latin"), 0x21, 0x24f}, {QObject::tr("Greek"), 0x370, 0x3ff}, {QObject::tr("Cyrillic"), 0x400, 0x52f}, {QObject::tr("Hebrew"), 0x590, 0x5ff}, {QObject::tr("Arabic"), 0x600, 0x6ff},
            {QObject::tr("General Punctuation"), 0x2010, 0x206f}, {QObject::tr("Superscripts and Subscripts"), 0x2070, 0x209f}, {QObject::tr("Currency"), 0x20a0, 0x20cf}, {QObject::tr("Letterlike Symbols"), 0x2100, 0x214f},
            {QObject::tr("Number Forms"), 0x2150, 0x218f}, {QObject::tr("Arrows"), 0x2190, 0x21ff}, {QObject::tr("Mathematical Operators"), 0x2200, 0x22ff}, {QObject::tr("Box and Blocks"), 0x2500, 0x259f},
            {QObject::tr("Geometric Shapes"), 0x25a0, 0x25ff}, {QObject::tr("Symbols"), 0x2600, 0x27bf}, {QObject::tr("Private Use Characters"), 0xe000, 0xf8ff}, {QObject::tr("Pictures"), 0x1f300, 0x1faff}};
        return l;
    }
    void fill() {
        const QFont f(fonts->currentText());
        const QFontMetrics m(f);
        const auto raw = QRawFont::fromFont(f);
        const QStringList words = find->text().trimmed().toUpper().split(u' ', Qt::SkipEmptyParts);
        char32_t from = 0x21, to = 0x1faff;
        if (by->currentIndex() > 0) std::tie(std::ignore, from, to) = blocks()[by->currentIndex() - 1];
        QList<char32_t> l;
        for (char32_t c = from; c <= to; ++c) {
            if ((c >= 0xd800 && c < 0xe000) || !raw.supportsCharacter(c) || QChar::category(c) == QChar::Other_Control) continue;
            if (!words.isEmpty() && !std::ranges::all_of(words, [n = named(c).toUpper()](const QString &w) { return n.contains(w); })) continue;
            l << c;
        }
        grid->font = f, grid->font.setPixelSize(15), grid->font.setStyleStrategy(QFont::PreferQuality), grid->set(l);
    }
    QSettings conf;
    QComboBox *fonts = new QComboBox, *by = new QComboBox;
    Grid *grid = new Grid;
    QLineEdit *line = new QLineEdit, *go = new QLineEdit, *find = new QLineEdit;
    QLabel *state = new QLabel;
    QWidget *extra;
};

QWidget *charMap() { return new CharMap; }
