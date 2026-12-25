#include "apps.h"
#include <cmath>

using Real = long double;

class Engine {
public:
    enum Mode { Standard, Scientific, Programmer };
    Mode mode = Standard;
    int base = 10, bits = 64;
    enum Angle { Degrees, Radians, Grads } angle = Degrees;
    QString entry = QStringLiteral("0"), trail, error;
    Real memory = 0;
    bool grouped = false;

    Real value() const { return shown; }
    void clear() { entry = QStringLiteral("0"), shown = 0, typing = false, error.clear(), trail.clear(), stack.clear(), depth = 0, pending = false, repeat = {}; }
    void clearEntry() { error.isEmpty() ? void() : clear(); entry = QStringLiteral("0"), shown = 0, typing = true; }

    void digit(QChar c) {
        if (!error.isEmpty()) return;
        if (!typing) entry.clear(), typing = true;
        if (pending) pending = false;
        const int v = c.digitValue() >= 0 ? c.digitValue() : c.toUpper().unicode() - 'A' + 10;
        if (v >= base) return;
        if (entry.count(QRegularExpression(QStringLiteral("[0-9A-F]"))) >= (mode == Programmer ? 64 : mode == Standard ? 16 : 18)) return;
        if (entry == u"0") entry.clear();
        entry += c.toUpper();
        sync();
    }
    void point() {
        if (!error.isEmpty() || mode == Programmer) return;
        if (!typing) entry = QStringLiteral("0"), typing = true, pending = false;
        if (!entry.contains(u'.') && !entry.contains(u'e')) entry += u'.';
    }
    void exponent() {
        if (typing && !entry.contains(u'e')) entry += QStringLiteral("e+0");
    }
    void back() {
        if (!typing) return;
        entry.chop(1);
        if (entry.isEmpty() || entry == u"-") entry = QStringLiteral("0");
        sync();
    }
    void negate() {
        if (typing) {
            const int e = entry.indexOf(u'e');
            if (e >= 0) entry[e + 1] = entry[e + 1] == u'-' ? u'+' : u'-';
            else if (mode != Programmer && entry != u"0") entry = entry.startsWith(u'-') ? entry.mid(1) : u'-' + entry;
            else return set(-shown);
            sync();
        } else set(-shown);
    }
    void op(const QString &o) {
        if (!error.isEmpty()) return;
        if (pending && !stack.isEmpty()) stack.last().op = o, trail.chop(trail.size() - trail.trimmed().lastIndexOf(u' ') - 1), trail += o + u' ';
        else {
            note();
            fold(rank(o));
            stack << Frame{shown, o, depth}, trail += o + u' ';
        }
        pending = true, typing = false, repeat = {};
    }
    void equals() {
        if (!error.isEmpty()) return clear();
        if (stack.isEmpty() && repeat) shown = apply(shown, repeat->op, repeat->value);
        else {
            if (!stack.isEmpty()) repeat = Frame{shown, stack.last().op, 0};
            depth = 0;
            for (auto &f : stack) f.depth = 0;
            fold(-1);
        }
        trail.clear(), pending = false, typing = false;
        show();
    }
    void open() { trail += u'(', ++depth, pending = false, typing = false; }
    void close() {
        if (!depth) return;
        note(), trail = trail.trimmed() + QStringLiteral(") ");
        fold(-1), --depth, closed = true;
        show();
    }
    void percent() { set(stack.isEmpty() ? 0 : stack.last().value * shown / 100); }
    void unary(const QString &f) {
        if (!error.isEmpty()) return;
        const Real pi = std::numbers::pi_v<Real>, x = shown, in = angle == Degrees ? x * pi / 180 : angle == Grads ? x * pi / 200 : x;
        const auto out = [&](Real a) { return angle == Degrees ? a * 180 / pi : angle == Grads ? a * 200 / pi : a; };
        const auto tidy = [](Real v) { return std::fabs(v) < 1e-18L ? 0 : v; };
        const auto wrong = [this](const char *t) { error = QCoreApplication::translate("Calculator", t), typing = false; };
        if (f == u"sqrt") { if (x < 0) return wrong("Invalid input"); set(std::sqrt(x)); }
        else if (f == u"inv") { if (x == 0) return wrong("Cannot divide by zero"); set(1 / x); }
        else if (f == u"sqr") set(x * x);
        else if (f == u"cube") set(x * x * x);
        else if (f == u"cbrt") set(std::cbrt(x));
        else if (f == u"fact") { if (x < 0 || x > 1754) return wrong("Invalid input"); set(x == std::floor(x) ? std::round(std::tgamma(x + 1)) : std::tgamma(x + 1)); }
        else if (f == u"ln" || f == u"log") { if (x <= 0) return wrong("Invalid input"); set(f == u"ln" ? std::log(x) : std::log10(x)); }
        else if (f == u"exp") set(std::exp(x));
        else if (f == u"ten") set(std::pow(Real(10), x));
        else if (f == u"sin") set(tidy(std::sin(in)));
        else if (f == u"cos") set(tidy(std::cos(in)));
        else if (f == u"tan") { if (tidy(std::cos(in)) == 0) return wrong("Invalid input"); set(tidy(std::tan(in))); }
        else if (f == u"asin" || f == u"acos") { if (std::fabs(x) > 1) return wrong("Invalid input"); set(out(f == u"asin" ? std::asin(x) : std::acos(x))); }
        else if (f == u"atan") set(out(std::atan(x)));
        else if (f == u"sinh") set(std::sinh(x));
        else if (f == u"cosh") set(std::cosh(x));
        else if (f == u"tanh") set(std::tanh(x));
        else if (f == u"asinh") set(std::asinh(x));
        else if (f == u"acosh") { if (x < 1) return wrong("Invalid input"); set(std::acosh(x)); }
        else if (f == u"atanh") { if (std::fabs(x) >= 1) return wrong("Invalid input"); set(std::atanh(x)); }
        else if (f == u"int") set(std::trunc(x));
        else if (f == u"frac") set(x - std::trunc(x));
        else if (f == u"dms") { const Real m = std::fabs(x - std::trunc(x)) * 60, s = (m - std::floor(m)) * 60; set(std::trunc(x) + std::copysign(std::floor(m) / 100 + s / 10000, x)); }
        else if (f == u"deg") { const Real h = std::fabs(x) - std::floor(std::fabs(x)), m = std::floor(h * 100 + 1e-12L), s = (h * 100 - m) * 100; set(std::copysign(std::floor(std::fabs(x)) + m / 60 + s / 3600, x)); }
        else if (f == u"pi") set(pi);
        else if (f == u"e") set(std::numbers::e_v<Real>);
        else if (f == u"not") set(cut(~qint64(x)));
        else if (f == u"rol" || f == u"ror") {
            const quint64 mask = bits == 64 ? ~0ull : (1ull << bits) - 1, v = quint64(qint64(x)) & mask;
            set(cut(qint64(f == u"rol" ? (v << 1 | v >> (bits - 1)) & mask : (v >> 1 | v << (bits - 1)) & mask)));
        }
    }
    void set(Real v) {
        if (std::isnan(v) || std::isinf(v)) return void(error = QCoreApplication::translate("Calculator", "Overflow"));
        shown = mode == Programmer ? Real(cut(qint64(v))) : v;
        typing = false, pending = false;
        show();
    }
    void setBase(int b) { base = b, typing = false, show(); }
    void setBits(int b) { bits = b, set(shown); }
    void toggle(int bit) { set(Real(cut(qint64(quint64(qint64(shown)) ^ (1ull << bit))))); }
    quint64 raw() const { return bits == 64 ? quint64(qint64(shown)) : quint64(qint64(shown)) & ((1ull << bits) - 1); }
    int nesting() const { return depth; }

    QString text() const {
        if (!error.isEmpty()) return error;
        QString t = entry;
        if (mode == Programmer) {
            if (!grouped) return t;
            const int n = base == 10 ? 3 : base == 8 ? 3 : 4;
            for (int i = t.size() - n; i > (t.startsWith(u'-') ? 1 : 0); i -= n) t.insert(i, base == 10 ? u',' : u' ');
            return t;
        }
        if (grouped && !t.contains(u'e')) {
            const int dot = t.indexOf(u'.');
            for (int i = (dot < 0 ? t.size() : dot) - 3; i > (t.startsWith(u'-') ? 1 : 0); i -= 3) t.insert(i, u',');
        }
        return t;
    }

private:
    struct Frame { Real value; QString op; int depth; };
    static int rank(const QString &o) { return o == u"|" || o == u"xor" ? 0 : o == u"&" ? 1 : o == u"+" || o == u"-" ? 3 : o == u"<<" || o == u">>" ? 2 : o == u"^" || o == u"yroot" ? 5 : 4; }
    qint64 cut(qint64 v) const { return bits == 64 ? v : bits == 32 ? qint64(qint32(v)) : bits == 16 ? qint64(qint16(v)) : qint64(qint8(v)); }
    Real apply(Real a, const QString &o, Real b) {
        if ((o == u"/" || o == u"mod") && b == 0) return error = QCoreApplication::translate("Calculator", a == 0 ? "Result is undefined" : "Cannot divide by zero"), 0;
        if (mode == Programmer) {
            const qint64 x = qint64(a), y = qint64(b);
            return Real(cut(o == u"+" ? qint64(quint64(x) + quint64(y)) : o == u"-" ? qint64(quint64(x) - quint64(y)) : o == u"*" ? qint64(quint64(x) * quint64(y)) : o == u"/" ? x / y : o == u"mod" ? x % y : o == u"&" ? x & y : o == u"|" ? x | y : o == u"xor" ? x ^ y : o == u"<<" ? qint64(quint64(x) << (y & 63)) : x >> (y & 63)));
        }
        const Real r = o == u"+" ? a + b : o == u"-" ? a - b : o == u"*" ? a * b : o == u"/" ? a / b : o == u"mod" ? std::fmod(a, b) : o == u"^" ? std::pow(a, b) : std::pow(a, 1 / b);
        if (std::isnan(r) || std::isinf(r)) error = QCoreApplication::translate("Calculator", std::isnan(r) ? "Invalid input" : "Overflow");
        return (o == u"+" || o == u"-") && std::fabs(r) < std::max(std::fabs(a), std::fabs(b)) * 1e-18L ? 0 : r;
    }
    void fold(int r) {
        while (!stack.isEmpty() && stack.last().depth == depth && (mode == Standard || rank(stack.last().op) >= r)) {
            const auto f = stack.takeLast();
            shown = apply(f.value, f.op, shown);
        }
        show();
    }
    void note() {
        if (!std::exchange(closed, false)) trail += entry + u' ';
    }
    void sync() {
        if (mode == Programmer) shown = Real(cut(base == 10 ? entry.toLongLong() : qint64(entry.toULongLong(nullptr, base))));
        else shown = strtold(entry.toLatin1().constData(), nullptr);
    }
    void show() {
        if (mode == Programmer) {
            entry = base == 10 ? QString::number(qint64(shown)) : QString::number(raw(), base).toUpper();
            return;
        }
        char b[64];
        snprintf(b, sizeof b, mode == Standard ? "%.16Lg" : "%.18Lg", shown);
        if (mode == Scientific) { char c[64]; snprintf(c, sizeof c, "%.17Lg", shown); if (strlen(c) + 1 < strlen(b)) strcpy(b, c); }
        entry = QString::fromLatin1(b);
    }
    Real shown = 0;
    bool typing = false, pending = false, closed = false;
    int depth = 0;
    QList<Frame> stack;
    std::optional<Frame> repeat;
};

class Key : public QAbstractButton {
public:
    bool digit;
    Key(const QString &t, bool digit, QWidget *p) : QAbstractButton(p), digit(digit) { setText(t), setFocusPolicy(Qt::NoFocus), setAttribute(Qt::WA_Hover); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        const qreal f = look::Fade::value(this, 0, underMouse() && isEnabled(), this, 160);
        const bool eq = text() == u"=";
        if (isDown()) look::panel(&p, rect(), 3, look::vertical(rect(), {{0, eq ? 0xffe8a848 : 0xffc3d3e5}, {1, eq ? 0xfff6cf86 : 0xffdbe7f4}}), 0xff6d8096);
        else {
            look::panel(&p, rect(), 3, look::vertical(rect(), {{0, digit ? 0xfffdfeff : 0xfff2f7fd}, {.5, digit ? 0xfff1f6fc : 0xffe1ebf7}, {1, digit ? 0xffe0eaf5 : 0xffd0deee}}), isEnabled() ? 0xff8ba0b7 : 0xffb9c5d3, 0xc0ffffff);
            if (f > 0) p.setOpacity(f), look::panel(&p, rect(), 3, look::vertical(rect(), eq ? look::Stops{{0, 0xfffff0c8}, {.5, 0xffffd98a}, {1, 0xfffbb84b}} : look::Stops{{0, 0xfffffbe6}, {.5, 0xffffe9a6}, {1, 0xfffdd35c}}), 0xffb0903a, 0xc0ffffff), p.setOpacity(1);
        }
        p.setPen(isEnabled() ? look::tone(0x1e395b) : look::weak(0x9fb0c4));
        p.setFont(look::font(digit || text().size() == 1 ? 11 : 9));
        p.drawText(rect(), Qt::AlignCenter, text());
    }
};

class Calculator : public QMainWindow {
    Q_OBJECT
    Engine e;
    QSettings conf{QStringLiteral("heptane"), QStringLiteral("calc")};
    QWidget *pad = nullptr;
    QHash<QString, Key *> keys;
    QList<QAction *> modes;
    bool inverse = false;
    static constexpr int W = 34, H = 27, G = 5;

    class Display : public QWidget {
    public:
        const Engine *e;
        explicit Display(const Engine *e) : e(e) {}

    protected:
        void paintEvent(QPaintEvent *) override {
            QPainter p(this);
            look::panel(&p, rect(), 3, look::vertical(rect(), {{0, 0xfff7fbff}, {.4, 0xffe4eefb}, {1, 0xffeef5fd}}), 0xff8e9cad, 0xffffffff);
            p.setPen(look::tone(0x5a6b80)), p.setFont(look::font(8));
            p.drawText(rect().adjusted(8, 4, -8, 0), Qt::AlignRight | Qt::AlignTop, p.fontMetrics().elidedText(e->trail.trimmed(), Qt::ElideLeft, width() - 16));
            p.setPen(look::tone(0));
            qreal s = 16;
            for (; s > 7; s -= .5) { p.setFont(look::font(s)); if (p.fontMetrics().horizontalAdvance(e->text()) < width() - 26) break; }
            p.drawText(rect().adjusted(8, 0, -8, -4), Qt::AlignRight | Qt::AlignBottom, e->text());
            if (e->memory != 0) p.setFont(look::font(8)), p.drawText(rect().adjusted(6, 0, 0, -5), Qt::AlignLeft | Qt::AlignBottom, QStringLiteral("M"));
        }
    };
    class Bits : public QWidget {
    public:
        Engine *e;
        std::function<void()> done;
        Bits(Engine *e, QWidget *p) : QWidget(p), e(e) {}

    protected:
        QRect cell(int b) const { return {(15 - b / 4) % 8 * 48 + 2 + (3 - b % 4) * 9, b < 32 ? 30 : 2, 9, 14}; }
        void paintEvent(QPaintEvent *) override {
            QPainter p(this);
            look::panel(&p, rect(), 3, look::tone(0xf4f8fd), 0xff9fb0c4);
            p.setFont(look::font(8));
            for (int b = 0; b < 64; ++b) {
                p.setPen(b < e->bits ? look::tone(0) : look::weak(0xa8b4c2));
                p.drawText(cell(b), Qt::AlignCenter, e->raw() >> b & 1 && b < e->bits ? QStringLiteral("1") : QStringLiteral("0"));
                if (b % 32 == 0 || b % 32 == 15 || b % 32 == 31) p.setPen(look::tone(0x6d8096)), p.drawText(cell(b).translated(0, 13).adjusted(-3, 0, 3, 0), Qt::AlignCenter, QString::number(b));
            }
        }
        void mousePressEvent(QMouseEvent *m) override { for (int b = 0; b < e->bits; ++b) if (cell(b).contains(m->position().toPoint())) e->toggle(b), done(); }
    };
    Display *display;

    void refresh() {
        for (auto [k, a, b] : {std::tuple{"sin", "sin", "sin⁻¹"}, {"cos", "cos", "cos⁻¹"}, {"tan", "tan", "tan⁻¹"}, {"sinh", "sinh", "sinh⁻¹"}, {"cosh", "cosh", "cosh⁻¹"}, {"tanh", "tanh", "tanh⁻¹"}, {"ln", "ln", "eˣ"}, {"int", "Int", "Frac"}, {"dms", "dms", "deg"}, {"pi", "π", "2π"}})
            if (auto *x = keys.value(QLatin1String(k))) x->setText(QString::fromUtf8(inverse ? b : a));
        for (const QChar c : QStringLiteral("23456789ABCDEF")) if (auto *k = keys.value(c)) k->setEnabled((c.isDigit() ? c.digitValue() : c.unicode() - 'A' + 10) < e.base);
        if (pad) pad->update();
        display->update();
    }

    void press(const QString &k) {
        if (k.size() == 1 && (k[0].isDigit() || (k[0] >= u'A' && k[0] <= u'F'))) e.digit(k[0]);
        else if (k == u".") e.point();
        else if (k == u"=") e.equals();
        else if (k == u"C") e.clear();
        else if (k == u"clr") e.clear();
        else if (k == u"CE") e.clearEntry();
        else if (k == u"back") e.back();
        else if (k == u"neg") e.negate();
        else if (k == u"%") e.percent();
        else if (k == u"(") e.open();
        else if (k == u")") e.close();
        else if (k == u"exp10") e.exponent();
        else if (k == u"MC") e.memory = 0;
        else if (k == u"MR") e.set(e.memory);
        else if (k == u"MS") e.memory = e.value();
        else if (k == u"M+") e.memory += e.value();
        else if (k == u"M-") e.memory -= e.value();
        else if (k == u"Inv") inverse = !inverse;
        else if (QStringList{"+", "-", "*", "/", "mod", "^", "yroot", "&", "|", "xor", "<<", ">>"}.contains(k)) e.op(k);
        else {
            static const QHash<QString, QString> other{{"sin", "asin"}, {"cos", "acos"}, {"tan", "atan"}, {"sinh", "asinh"}, {"cosh", "acosh"}, {"tanh", "atanh"}, {"ln", "exp"}, {"int", "frac"}, {"dms", "deg"}};
            if (inverse && k == u"pi") e.set(2 * std::numbers::pi_v<Real>);
            else e.unary(inverse ? other.value(k, k) : k);
            inverse = false;
        }
        refresh();
    }

    void put(const QString &id, const QString &t, int c, int r, bool digit = false, int w = 1, int h = 1) {
        auto *k = new Key(t, digit, pad);
        k->setGeometry(c * (W + G), r * (H + G), w * W + (w - 1) * G, h * H + (h - 1) * G);
        connect(k, &Key::clicked, this, [this, id] { press(id); });
        keys[id] = k;
    }

    QWidget *radios(const QStringList &t, int on, bool tall, std::function<void(int)> go) {
        auto *w = new QWidget(pad);
        w->setObjectName(QStringLiteral("radios")), look::css(w, QStringLiteral("#radios{border:1px solid #b3c3d6;border-radius:3px}"));
        QBoxLayout *l = tall ? static_cast<QBoxLayout *>(new QVBoxLayout(w)) : new QHBoxLayout(w);
        l->setContentsMargins(6, 3, 2, 3), l->setSpacing(2);
        for (int i = 0; i < t.size(); ++i) {
            auto *r = new QRadioButton(t[i]);
            r->setFocusPolicy(Qt::NoFocus), r->setChecked(i == on);
            connect(r, &QRadioButton::toggled, this, [this, i, go](bool x) { if (x) go(i), refresh(); });
            l->addWidget(r);
        }
        return w;
    }

    void build(Engine::Mode m) {
        delete pad;
        keys.clear();
        conf.setValue("mode", int(m));
        e.clear(), e.mode = m, e.base = 10, inverse = false;
        pad = new QWidget(centralWidget());
        const int x = m == Engine::Standard ? 0 : m == Engine::Scientific ? 5 : 2, y = m == Engine::Programmer ? 2 : 0;
        const int left = m == Engine::Programmer ? 3 : 0, cols = x + left + 5, wide = cols * (W + G) - G;
        const int off = x + left;
        for (int i = 0; auto t : {"MC", "MR", "MS", "M+", "M-"}) put(QLatin1String(t), QString::fromUtf8(i == 4 ? "M−" : t), off + i, y), ++i;
        for (int i = 0; auto [k, t] : {std::pair{"back", "←"}, {"CE", "CE"}, {"clr", "C"}, {"neg", "±"}, {"sqrt", "√"}}) put(QLatin1String(k), QString::fromUtf8(t), off + i, y + 1), ++i;
        for (int d = 1; d < 10; ++d) put(QString::number(d), QString::number(d), off + (d - 1) % 3, y + 4 - (d - 1) / 3, true);
        put("0", "0", off, y + 5, true, 2), put(".", QLocale().decimalPoint(), off + 2, y + 5, true);
        put("/", "/", off + 3, y + 2), put("*", "*", off + 3, y + 3), put("-", QString::fromUtf8("−"), off + 3, y + 4), put("+", "+", off + 3, y + 5);
        put("%", "%", off + 4, y + 2), put("inv", "1/x", off + 4, y + 3), put("=", "=", off + 4, y + 4, false, 1, 2);
        if (m == Engine::Scientific) {
            radios({tr("Degrees"), tr("Radians"), tr("Grads")}, e.angle, false, [this](int i) { e.angle = Engine::Angle(i); })->setGeometry(0, 0, 5 * (W + G) - G, H);
            const QList<QList<QPair<const char *, const char *>>> k{{{"", ""}, {"Inv", "Inv"}, {"ln", "ln"}, {"(", "("}, {")", ")"}}, {{"int", "Int"}, {"sinh", "sinh"}, {"sin", "sin"}, {"sqr", "x²"}, {"fact", "n!"}}, {{"dms", "dms"}, {"cosh", "cosh"}, {"cos", "cos"}, {"^", "xʸ"}, {"yroot", "ʸ√x"}}, {{"pi", "π"}, {"tanh", "tanh"}, {"tan", "tan"}, {"cube", "x³"}, {"cbrt", "³√x"}}, {{"e", "e"}, {"exp10", "Exp"}, {"mod", "Mod"}, {"log", "log"}, {"ten", "10ˣ"}}};
            for (int r = 0; r < k.size(); ++r) for (int c = 0; c < 5; ++c) if (*k[r][c].first) put(QLatin1String(k[r][c].first), QString::fromUtf8(k[r][c].second), c, r + 1);
        }
        if (m == Engine::Programmer) {
            auto *b = new Bits(&e, pad);
            b->setGeometry(0, 0, wide, 2 * (H + G) - G), b->done = [this] { refresh(); };
            const QList<int> bases{16, 10, 8, 2}, sizes{64, 32, 16, 8};
            radios({tr("Hex"), tr("Dec"), tr("Oct"), tr("Bin")}, 1, true, [this, bases](int i) { e.setBase(bases[i]); })->setGeometry(0, 2 * (H + G), 2 * (W + G) - G, 3 * (H + G) - G);
            radios({tr("Qword"), tr("Dword"), tr("Word"), tr("Byte")}, sizes.indexOf(e.bits), true, [this, sizes](int i) { e.setBits(sizes[i]); })->setGeometry(0, 5 * (H + G), 2 * (W + G) - G, 3 * (H + G) - G);
            const QList<QList<QPair<const char *, const char *>>> k{{{"mod", "Mod"}, {"not", "Not"}, {"&", "And"}}, {{"(", "("}, {")", ")"}, {"|", "Or"}}, {{"rol", "RoL"}, {"ror", "RoR"}, {"xor", "Xor"}}, {{"<<", "Lsh"}, {">>", "Rsh"}, {"D", "D"}}, {{"A", "A"}, {"B", "B"}, {"E", "E"}}, {{"C", "C"}, {"", ""}, {"F", "F"}}};
            for (int r = 0; r < k.size(); ++r) for (int c = 0; c < 3; ++c) if (*k[r][c].first) put(QLatin1String(k[r][c].first), QLatin1String(k[r][c].second), 2 + c, r + 2);
            for (auto *t : {"sqrt", "%", "inv", "."}) keys[QLatin1String(t)]->setEnabled(false);
        }
        const int tall = (y + 6) * (H + G) - G;
        display->setGeometry(12, 11, wide, 50), pad->setGeometry(12, 70, wide, tall), pad->show();
        centralWidget()->setFixedSize(wide + 24, tall + 82);
        layout()->setSizeConstraint(QLayout::SetFixedSize);
        for (int i = 0; i < modes.size(); ++i) modes[i]->setChecked(i == m);
        refresh();
    }

public:
    Calculator() {
        setWindowTitle(tr("Calculator"));
        class Face : public QWidget {
        protected:
            void paintEvent(QPaintEvent *) override { QPainter(this).fillRect(rect(), look::tone(0xd9e4f1)); }
        };
        auto *w = new Face;
        setCentralWidget(w);
        display = new Display(&e), display->setParent(w);
        e.grouped = conf.value("group", false).toBool();
        auto *v = menuBar()->addMenu(tr("&View"));
        auto *g = new QActionGroup(this);
        for (int i = 0; const auto &t : {tr("S&tandard"), tr("&Scientific"), tr("&Programmer")}) {
            auto *a = v->addAction(t, QKeySequence(Qt::ALT | Qt::Key(Qt::Key_1 + i)), this, [this, i] { build(Engine::Mode(i)); });
            a->setCheckable(true), g->addAction(a), modes << a, ++i;
        }
        v->addSeparator();
        auto *d = v->addAction(tr("D&igit grouping"));
        d->setCheckable(true), d->setChecked(e.grouped);
        connect(d, &QAction::toggled, this, [this](bool on) { conf.setValue("group", e.grouped = on), refresh(); });
        auto *x = menuBar()->addMenu(tr("&Edit"));
        x->addAction(tr("&Copy"), QKeySequence::Copy, this, [this] { QGuiApplication::clipboard()->setText(e.text().remove(u',')); });
        x->addAction(tr("&Paste"), QKeySequence::Paste, this, [this] { for (const QChar c : QGuiApplication::clipboard()->text().trimmed().left(64)) type(c); });
        menuBar()->addMenu(tr("&Help"))->addAction(tr("&About Calculator"), this, [] { QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall("org.heptane.Shell", "/Shell", "org.heptane.Shell", "About")); });
        build(Engine::Mode(std::clamp(conf.value("mode", 0).toInt(), 0, 2)));
        setFocusPolicy(Qt::StrongFocus);
    }

protected:
    bool type(QChar c) {
        c = c.toUpper();
        if (c.isDigit() || (e.base == 16 && c >= u'A' && c <= u'F')) return press(c), true;
        static const QHash<QChar, QString> k{{u'.', "."}, {u',', "."}, {u'+', "+"}, {u'-', "-"}, {u'*', "*"}, {u'/', "/"}, {u'%', "%"}, {u'=', "="}, {u'(', "("}, {u')', ")"}, {u'@', "sqrt"}, {u'R', "inv"}, {u'^', "^"}, {u'!', "fact"}, {u'Q', "sqr"}, {u'S', "sin"}, {u'O', "cos"}, {u'T', "tan"}, {u'L', "log"}, {u'N', "ln"}, {u'P', "pi"}, {u'&', "&"}, {u'|', "|"}, {u'~', "not"}, {u'<', "<<"}, {u'>', ">>"}};
        const QString id = e.mode == Engine::Programmer && c == u'%' ? QStringLiteral("mod") : k.value(c);
        if (id.isEmpty() || !keys.contains(id) || !keys[id]->isEnabled()) return false;
        return press(id), true;
    }
    void keyPressEvent(QKeyEvent *k) override {
        if (k->modifiers() & Qt::ControlModifier) {
            static const QHash<int, QString> m{{Qt::Key_L, "MC"}, {Qt::Key_R, "MR"}, {Qt::Key_M, "MS"}, {Qt::Key_P, "M+"}, {Qt::Key_Q, "M-"}};
            if (m.contains(k->key())) press(m[k->key()]);
            return;
        }
        switch (k->key()) {
        case Qt::Key_Return: case Qt::Key_Enter: return press(QStringLiteral("="));
        case Qt::Key_Escape: return press(QStringLiteral("clr"));
        case Qt::Key_Delete: return press(QStringLiteral("CE"));
        case Qt::Key_Backspace: return press(QStringLiteral("back"));
        case Qt::Key_F9: return press(QStringLiteral("neg"));
        }
        if (!k->text().isEmpty()) type(k->text()[0]);
    }
};

QWidget *calculator() { return new Calculator; }

#include "calc.moc"
