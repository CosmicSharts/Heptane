#include <KConfigGui>
#include "look.h"
#include "paths.h"
#include <KConfigGroup>
#include <QtDBus>
#include <KSharedConfig>
#include <QStyleHints>

namespace look {

const Tint tints[16] = {
    {"Sky", 0x6b74b8fc}, {"Twilight", 0xa80046ad}, {"Sea", 0x8032cdcd}, {"Leaf", 0x6614a600},
    {"Lime", 0x6697d937}, {"Sun", 0x54fadc0e}, {"Pumpkin", 0x80ff9c00}, {"Ruby", 0xa8ce0f0f},
    {"Fuchsia", 0x66ff0099}, {"Blush", 0x70fcc7f8}, {"Violet", 0x856e3ba1}, {"Lavender", 0x528d5a94},
    {"Taupe", 0x6698844c}, {"Chocolate", 0xa84f1b1b}, {"Slate", 0x80555555}, {"Frost", 0x54fcfcfc},
};

static KConfigGroup glassGroup() {
    auto c = KSharedConfig::openConfig(QStringLiteral("heptanerc"));
    c->reparseConfiguration();
    return c->group(QStringLiteral("Glass"));
}

[[gnu::used]] static const auto gui = &KConfigGui::sessionConfig;

Glass Glass::load() {
    auto g = glassGroup();
    Glass s;
    s.color = g.readEntry("Color", s.color);
    s.intensity = g.readEntry("Intensity", s.intensity);
    s.transparent = g.readEntry("Transparent", true) && !qEnvironmentVariableIsSet("HEPTANE_BASIC");
    s.dark = wantsDark();
    return s;
}

void Glass::save() const {
    auto g = glassGroup();
    g.writeEntry("Color", color);
    g.writeEntry("Intensity", intensity);
    g.writeEntry("Transparent", transparent);
    g.sync();
}

QColor Glass::flat(qreal lift) const {
    const qreal k = 0.25 + intensity * 0.75;
    auto mix = [&](qreal c, qreal base) { return std::clamp(c * k + base * (1 - k) + lift, 0.0, 1.0); };
    if (dark) return QColor::fromRgbF(.03 + mix(color.redF(), 0.86) * .11, .035 + mix(color.greenF(), 0.89) * .11, .045 + mix(color.blueF(), 0.93) * .11);
    return QColor::fromRgbF(mix(color.redF(), 0.86), mix(color.greenF(), 0.89), mix(color.blueF(), 0.93));
}

static KConfigGroup trash() {
    auto c = KSharedConfig::openConfig(QStringLiteral("heptanerc"));
    c->reparseConfiguration();
    return c->group(QStringLiteral("Trash"));
}
bool asksFirst() { return trash().readEntry("Confirm", true); }
void askNoMore() {
    auto g = trash();
    g.writeEntry("Confirm", false);
    g.sync();
}
bool wantsDark() { return KSharedConfig::openConfig(QStringLiteral("heptanerc"))->group(QStringLiteral("Look")).readEntry("Dark", false); }
bool dark() { return !Day::on && QGuiApplication::palette().color(QPalette::Active, QPalette::Window).lightness() < 128; }

struct Lab { double l, a, b; double chroma() const { return std::hypot(a, b); } };

static Lab lab(QRgb c) {
    auto in = [](int v) { const double x = v / 255.0; return x <= .04045 ? x / 12.92 : std::pow((x + .055) / 1.055, 2.4); };
    const double r = in(qRed(c)), g = in(qGreen(c)), b = in(qBlue(c));
    const double l = std::cbrt(.4122214708 * r + .5363325363 * g + .0514459929 * b), m = std::cbrt(.2119034982 * r + .6806995451 * g + .1073969566 * b), s = std::cbrt(.0883024619 * r + .2817188376 * g + .6299787005 * b);
    return {.2104542553 * l + .793617785 * m - .0040720468 * s, 1.9779984951 * l - 2.428592205 * m + .4505937099 * s, .0259040371 * l + .7827717662 * m - .808675766 * s};
}

static QRgb rgb(Lab k, int alpha) {
    const double l = std::pow(k.l + .3963377774 * k.a + .2158037573 * k.b, 3), m = std::pow(k.l - .1055613458 * k.a - .0638541728 * k.b, 3), s = std::pow(k.l - .0894841775 * k.a - 1.291485548 * k.b, 3);
    auto out = [](double x) { x = std::clamp(x, 0.0, 1.0); return int(std::lround(255 * (x <= .0031308 ? 12.92 * x : 1.055 * std::pow(x, 1 / 2.4) - .055))); };
    return qRgba(out(4.0767416621 * l - 3.3077115913 * m + .2309699292 * s), out(-1.2684380046 * l + 2.6097574011 * m - .3413193965 * s), out(-.0041960863 * l - .7034186147 * m + 1.707614701 * s), alpha);
}

QRgb dusk(QRgb c) {
    thread_local QHash<QRgb, QRgb> known;
    if (const auto i = known.constFind(c); i != known.cend()) return *i;
    static constexpr std::pair<double, double> curve[]{{0, .93}, {.35, .82}, {.55, .7}, {.7, .5}, {.8, .375}, {.9, .265}, {.955, .21}, {1, .165}};
    Lab k = lab(c);
    const double was = k.l;
    for (size_t i = 1; i < std::size(curve); ++i)
        if (const auto [x0, y0] = curve[i - 1]; was <= curve[i].first + 1e-3 || i + 1 == std::size(curve)) {
            k.l = y0 + (curve[i].second - y0) * std::clamp((was - x0) / (curve[i].first - x0), 0.0, 1.0);
            break;
        }
    const double grow = was > .85 ? 1.7 : was < .5 ? .62 : 1;
    k.a *= grow, k.b *= grow;
    if (k.l < .6) k.a -= .0008, k.b -= .0045;
    return *known.insert(c, rgb(k, qAlpha(c)));
}

QColor tone(QRgb c) {
    c |= 0xff000000;
    return QColor::fromRgb(dark() ? dusk(c) : c);
}

QColor weak(QRgb c) { return QColor::fromRgb(dark() ? 0xff7b8694 : c | 0xff000000); }

QString night(const QString &picture) {
    if (!wantsDark() || !picture.startsWith(QLatin1String("/usr/share/heptane/"))) return picture;
    const QFileInfo f(picture);
    const QString wall = f.path() + QStringLiteral("/night/") + f.fileName(), other = f.path() + u'/' + f.completeBaseName() + QStringLiteral("-night.") + f.suffix();
    return QFile::exists(wall) ? wall : QFile::exists(other) ? other : picture;
}

static bool gleams(QRgb c) { return qAlpha(c) < 255 && qAlpha(c) && lab(c).l > .9; }
static QRgb dim(QRgb c) { return qRgba(qRed(c), qGreen(c), qBlue(c), qAlpha(c) * 2 / 5); }

QColor etch(int alpha) { return QColor(255, 255, 255, dark() ? alpha / 12 : alpha); }

QString dusk(QString sheet) {
    static const QRegularExpression hex(QStringLiteral("#([0-9a-fA-F]{6}|[0-9a-fA-F]{3})\\b|\\b(white|black)\\b"));
    QString out;
    qsizetype at = 0;
    if (!dark()) return sheet;
    for (const auto &m : hex.globalMatch(sheet)) {
        out += QStringView(sheet).mid(at, m.capturedStart() - at) + QColor::fromRgb(dusk(QColor(m.captured()).rgb())).name();
        at = m.capturedEnd();
    }
    return out + QStringView(sheet).mid(at);
}

static void wear(QWidget *w) {
    static const QRegularExpression hex(QStringLiteral("color:#[0-9a-f]{6}"));
    const QString sheet = w->property("day").toString(), text = w->property("dayText").toString();
    if (const QString now = dusk(sheet); !sheet.isEmpty() && w->styleSheet() != now) w->setStyleSheet(now);
    if (const auto m = hex.match(text); m.hasMatch()) static_cast<QLabel *>(w)->setText(QString(text).replace(m.captured(), dusk(m.captured())));
}

static void keep(QWidget *w, const char *name, const QString &value) {
    if (!w->property("day").isValid() && !w->property("dayText").isValid()) QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, w, [w] { wear(w); }, Qt::QueuedConnection);
    w->setProperty(name, value);
    wear(w);
}

void css(QWidget *w, const QString &sheet) { keep(w, "day", sheet); }
void rich(QLabel *l, const QString &text) { keep(l, "dayText", text); }

QPalette palette(bool dark) {
    QPalette p;
    auto shade = [&](QRgb c) { return QColor::fromRgb(dark ? dusk(c | 0xff000000) : c); };
    auto all = [&](QPalette::ColorRole r, QRgb c) { p.setColor(r, shade(c)); };
    all(QPalette::Window, 0xf0f0f0), all(QPalette::WindowText, 0), all(QPalette::Base, 0xffffff);
    all(QPalette::AlternateBase, 0xf5f8fc), all(QPalette::Text, 0), all(QPalette::Button, 0xf0f0f0);
    all(QPalette::ButtonText, 0), p.setColor(QPalette::BrightText, Qt::white), p.setColor(QPalette::Highlight, QColor(dark ? 0x2a6cb0 : 0x3399ff));
    p.setColor(QPalette::HighlightedText, Qt::white), all(QPalette::Link, 0x0066cc), all(QPalette::LinkVisited, 0x0066cc);
    all(QPalette::ToolTipBase, 0xffffff), all(QPalette::ToolTipText, 0x575757), all(QPalette::PlaceholderText, 0x6d6d6d);
    if (dark) p.setColor(QPalette::Light, QColor(0x42464b)), p.setColor(QPalette::Midlight, QColor(0x34373b)), p.setColor(QPalette::Mid, QColor(0x1a1b1d)), p.setColor(QPalette::Dark, QColor(0x0d0e0f)), p.setColor(QPalette::Shadow, Qt::black);
    else all(QPalette::Light, 0xffffff), all(QPalette::Midlight, 0xe3e3e3), all(QPalette::Mid, 0xc8c8c8), all(QPalette::Dark, 0xa0a0a0), all(QPalette::Shadow, 0x696969);
    for (auto r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, r, dark ? QColor(0x82868c) : QColor(0x6d6d6d));
    p.setColor(QPalette::Disabled, QPalette::Highlight, shade(0xd9d9d9));
    p.setColor(QPalette::Disabled, QPalette::Base, shade(0xf0f0f0));
    return p;
}

QStringList fonts() {
    QStringList l;
    for (const auto &f : QFontDatabase::families()) {
        const QString n = f.section(QStringLiteral(" ["), 0, 0);
        if (!QFontDatabase::isPrivateFamily(f) && !l.contains(n)) l << n;
    }
    return l;
}

QFont font(qreal pt, QFont::Weight weight) {
    QFont f(QStringLiteral("Segoe UI"));
    f.setPointSizeF(pt);
    f.setWeight(weight);
    return f;
}

QLinearGradient vertical(const QRectF &r, Stops stops) {
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    const bool turn = dark() && std::ranges::all_of(stops, [](auto s) { const Lab k = lab(s.second); return qAlpha(s.second) == 255 && k.l > .7 && k.chroma() < .15; });
    for (auto [at, c] : stops) g.setColorAt(turn ? 1 - at : at, QColor::fromRgba(turn ? dusk(c) : dark() && gleams(c) ? dim(c) : c));
    return g;
}

QLinearGradient halves(const QRectF &r, QRgb a, QRgb b, QRgb c, QRgb d) {
    return vertical(r, {{0, a}, {0.499, b}, {0.5, c}, {1, d}});
}

void panel(QPainter *p, const QRectF &r, qreal radius, const QBrush &fill, QRgb border, QRgb inner) {
    if (dark() && (!border || qAlpha(border) == 255)) {
        const Lab edge = lab(border);
        if (edge.chroma() < .05) border = border ? rgb({edge.l < .6 ? .1 : .43 - .08 * edge.l, -.0008, -.0045}, 255) : 0;
        else if (edge.l > .7) border = dusk(border);
        if (inner) inner = lab(inner).chroma() < .06 ? qRgba(255, 255, 255, qAlpha(inner) / 13) : (inner & 0xffffff) | 0x50000000;
    }
    else if (dark() && gleams(inner)) inner = dim(inner);
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    const QRectF b = r.adjusted(.5, .5, -.5, -.5);
    p->setPen(Qt::NoPen);
    p->setBrush(fill);
    p->drawRoundedRect(b, radius, radius);
    p->setBrush(Qt::NoBrush);
    if (inner) {
        p->setPen(QColor::fromRgba(inner));
        p->drawRoundedRect(b.adjusted(1, 1, -1, -1), std::max(radius - 1, 0.5), std::max(radius - 1, 0.5));
    }
    if (border) {
        p->setPen(QColor::fromRgba(border));
        p->drawRoundedRect(b, radius, radius);
    }
    p->restore();
}

void button(QPainter *p, const QRect &r, State s) {
    switch (s) {
    case Disabled: panel(p, r, 2.5, tone(0xf4f4f4), 0xffadb2b5, 0xfffcfcfc); break;
    case Hot: panel(p, r, 2.5, halves(r, 0xffeaf6fd, 0xffd9f0fc, 0xffbee6fd, 0xffa7d9f5), 0xff3c7fb1, 0xfffafdfe); break;
    case Pressed:
        panel(p, r, 2.5, halves(r, 0xffe5f4fc, 0xffc4e5f6, 0xff98d1ef, 0xff68b3db), 0xff2c628b, 0x609eb0ba);
        break;
    case Focused: panel(p, r, 2.5, halves(r, 0xfff2f2f2, 0xffebebeb, 0xffdddddd, 0xffcfcfcf), 0xff3c7fb1, 0xff48d1f3); break;
    default: panel(p, r, 2.5, halves(r, 0xfff2f2f2, 0xffebebeb, 0xffdddddd, 0xffcfcfcf), 0xff707070, 0xfffcfcfc);
    }
}

void item(QPainter *p, const QRect &r, bool selected, bool hot, bool active) {
    if (selected && !active) panel(p, r, 2.5, vertical(r, {{0, 0xfff8f8f8}, {1, 0xffe5e5e5}}), 0xffd9d9d9, 0xfffafafb);
    else if (selected && hot) panel(p, r, 2.5, vertical(r, {{0, 0xffdcebfd}, {1, 0xffc2dcfd}}), 0xff7da2ce, 0xffebf4fd);
    else if (selected) panel(p, r, 2.5, vertical(r, {{0, 0xffebf4fe}, {1, 0xffcfe4fe}}), 0xff84acdd, 0xfff2f8fe);
    else if (hot) panel(p, r, 2.5, vertical(r, {{0, 0xfffafbfd}, {1, 0xffebf3fd}}), 0xffb8d6fb, 0xfffcfdfe);
}

void menuItem(QPainter *p, const QRect &r, bool enabled) {
    if (enabled) panel(p, r, 2.5, vertical(r, {{0, 0x20a8d8f8}, {1, 0x5090c8f6}}), 0xffaecff7, 0xa0ffffff);
    else panel(p, r, 2.5, vertical(r, {{0, 0x10000000}, {1, 0x18000000}}), 0x40000000, 0x80ffffff);
}

void commandBar(QPainter *p, const QRect &r) {
    p->fillRect(r, halves(r, 0xfffafcff, 0xffe6f0fa, 0xffdce6f4, 0xffdde9f7));
    p->fillRect(r.left(), r.bottom() - 2, r.width(), 1, tone(0xe4effb));
    p->fillRect(r.left(), r.bottom() - 1, r.width(), 1, tone(0xcddaea));
    p->fillRect(r.left(), r.bottom(), r.width(), 1, tone(0xa0afc3));
}

void barButton(QPainter *p, const QRect &r, State s) {
    if (s == Hot) panel(p, r, 2.5, halves(r, 0xfff8fbfe, 0xffedf2fa, 0xffd7e4f4, 0xffc1d2e8), 0xffbbcadb, 0xccffffff);
    if (s == Pressed) panel(p, r, 2.5, halves(r, 0xffc9d4e4, 0xffb7c9e0, 0xffafc3dd, 0xffcee0f5), 0xffbbcadb, 0x40597092);
}

void plate(QPainter *p, const QRect &r, qreal fill, qreal sheen, qreal edge) {
    if (dark()) fill *= .4, sheen *= .4, edge *= .42;
    const QRectF in = QRectF(r).adjusted(1, 1, -1, -1);
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setPen(Qt::NoPen);
    p->setBrush(QColor::fromRgbF(1, 1, 1, fill));
    p->drawRoundedRect(in, 2, 2);
    QRadialGradient g(in.topLeft() + QPointF(in.width() * .18, 0), std::max(in.width() * .8, in.height() * 1.25));
    g.setColorAt(0, QColor::fromRgbF(1, 1, 1, sheen)), g.setColorAt(.45, QColor::fromRgbF(1, 1, 1, sheen * .42)), g.setColorAt(1, QColor(255, 255, 255, 0));
    p->setBrush(g);
    p->drawRoundedRect(in, 2, 2);
    p->setBrush(Qt::NoBrush);
    p->setPen(QColor::fromRgbF(1, 1, 1, edge));
    p->drawRoundedRect(QRectF(r).adjusted(1.5, 1.5, -1.5, -1.5), 2, 2);
    p->setPen(QColor(0, 0, 0, 125));
    p->drawRoundedRect(QRectF(r).adjusted(.5, .5, -.5, -.5), 2.5, 2.5);
    p->restore();
}

void glassButton(QPainter *p, const QRect &r, State s) {
    if (s == Pressed) return panel(p, r, 2.5, vertical(r, {{0, 0x48000000}, {1, 0x18000000}}), 0x90000000, 0x50ffffff);
    panel(p, r, 2.5, vertical(r, {{0, s == Hot ? 0x60ffffff : 0x38ffffff}, {1, s == Hot ? 0x20ffffff : 0x0cffffff}}), 0x80000000, s == Hot ? 0xa0ffffff : 0x60ffffff);
    if (s != Hot) return;
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    QRadialGradient g(r.center().x() + .5, r.bottom() + 2, std::max(r.width(), r.height()) * .6);
    g.setColorAt(0, QColor(220, 246, 255, 190)), g.setColorAt(1, QColor(200, 236, 255, 0));
    p->setPen(Qt::NoPen);
    p->setBrush(g);
    p->drawRoundedRect(QRectF(r).adjusted(1, 1, -1, -1), 2, 2);
    p->restore();
}

void arrow(QPainter *p, QPointF c, qreal w, Qt::ArrowType dir, const QColor &ink) {
    const qreal h = w / 2;
    QPolygonF t;
    switch (dir) {
    case Qt::DownArrow: t << QPointF(-h, -h / 2) << QPointF(h, -h / 2) << QPointF(0, h / 2); break;
    case Qt::UpArrow: t << QPointF(-h, h / 2) << QPointF(h, h / 2) << QPointF(0, -h / 2); break;
    case Qt::LeftArrow: t << QPointF(h / 2, -h) << QPointF(h / 2, h) << QPointF(-h / 2, 0); break;
    default: t << QPointF(-h / 2, -h) << QPointF(-h / 2, h) << QPointF(h / 2, 0);
    }
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setPen(Qt::NoPen);
    p->setBrush(ink);
    p->drawPolygon(t.translated(c));
    p->restore();
}

QImage blurred(QImage img, int radius) {
    if (radius < 1 || img.isNull()) return img;
    img = std::move(img).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const int n = radius | 1, half = n / 2;
    auto pass = [&](int lines, int length, auto at) {
        std::vector<QRgb> src(length);
        for (int l = 0; l < lines; ++l) {
            for (int i = 0; i < length; ++i) src[i] = at(l, i);
            int s[4] = {};
            auto add = [&](int i, int sign) {
                if (i < 0 || i >= length) return;
                for (int k = 0; k < 4; ++k) s[k] += sign * int(src[i] >> (k * 8) & 255);
            };
            for (int i = -half; i <= half; ++i) add(i, 1);
            for (int i = 0; i < length; ++i) {
                at(l, i) = QRgb(s[0] / n | s[1] / n << 8 | s[2] / n << 16 | uint(s[3] / n) << 24);
                add(i - half, -1);
                add(i + half + 1, 1);
            }
        }
    };
    auto *bits = reinterpret_cast<QRgb *>(img.bits());
    const int stride = img.bytesPerLine() / 4;
    for (int k = 0; k < 3; ++k) {
        pass(img.height(), img.width(), [&](int y, int x) -> QRgb & { return bits[y * stride + x]; });
        pass(img.width(), img.height(), [&](int x, int y) -> QRgb & { return bits[y * stride + x]; });
    }
    return img;
}

QImage shadow(int size, int radius, qreal strength) {
    const int side = size * 2 + radius * 2 + 9;
    QImage img(side, side, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor::fromRgbF(0, 0, 0, strength));
    p.drawRoundedRect(QRectF(size, size, side - 2 * size, side - 2 * size), radius, radius);
    p.end();
    return blurred(img, size * 2 / 3);
}

void halo(QPainter *p, const QRect &r, int flags, const QString &text, const QFont &f, const QColor &ink, const QColor &glow, int radius) {
    struct Key {
        QString text, font;
        QSize size;
        int flags, radius;
        QRgb glow;
        qreal dpr;
        bool operator==(const Key &) const = default;
    };
    struct Hash {
        size_t operator()(const Key &k) const { return qHashMulti(0, k.text, k.font, k.size, k.flags, k.radius, k.glow, k.dpr); }
    };
    static std::unordered_map<Key, QImage, Hash> cache;
    const qreal dpr = p->device()->devicePixelRatio();
    const QRect box = r.adjusted(-radius * 2, -radius, radius * 2, radius);
    const Key key{text, f.key(), box.size(), flags, radius, glow.rgba(), dpr};
    auto it = cache.find(key);
    if (it == cache.end()) {
        QImage img(box.size() * dpr, QImage::Format_ARGB32_Premultiplied);
        img.setDevicePixelRatio(dpr);
        img.fill(Qt::transparent);
        QPainter q(&img);
        QRect used;
        const QRect inside(radius * 2, radius, r.width(), r.height());
        q.setFont(f);
        q.drawText(inside, flags | Qt::TextDontPrint, text, &used);
        q.setPen(Qt::NoPen);
        q.setBrush(glow);
        q.setRenderHint(QPainter::Antialiasing);
        const QRect pad = used.adjusted(-radius / 2, 1, radius / 2, -1);
        q.drawRoundedRect(pad, pad.height() / 2.0, pad.height() / 2.0);
        q.end();
        img = blurred(img, int(radius * dpr));
        img.setDevicePixelRatio(dpr);
        if (cache.size() > 64) cache.clear();
        it = cache.emplace(key, img).first;
    }
    if (!text.isEmpty()) p->drawImage(box.topLeft(), it->second);
    p->setFont(f);
    p->setPen(ink);
    p->drawText(r, flags, text);
}

QColor dominant(const QPixmap &icon) {
    const QImage img = icon.toImage().scaled(24, 24, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32);
    qreal r = 0, g = 0, b = 0, w = 0;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x) {
            const QColor c = img.pixelColor(x, y);
            const qreal k = c.alphaF() * (0.04 + c.saturationF() * c.valueF());
            r += c.redF() * k, g += c.greenF() * k, b += c.blueF() * k, w += k;
        }
    if (w < 0.01) return QColor(180, 210, 240);
    QColor c = QColor::fromRgbF(std::min(r / w, 1.0), std::min(g / w, 1.0), std::min(b / w, 1.0));
    return QColor::fromHsvF(std::max(c.hueF(), 0.f), std::min(c.saturationF() * 1.1f, 1.f), 1);
}

QPixmap pixmap(const QIcon &icon, int size, const QWidget *on) {
    return icon.pixmap(QSize(size, size), on ? on->devicePixelRatioF() : qApp->devicePixelRatio());
}

QIcon icon(const QString &name, const QString &fallback) {
    if (name.startsWith(u'/')) return QIcon(name);
    return QIcon::fromTheme(name, fallback.isEmpty() ? QIcon() : QIcon::fromTheme(fallback));
}

qreal Fade::value(const QObject *key, int part, bool on, QWidget *widget, int ms) {
    struct Track { qreal from; bool on; QElapsedTimer clock; };
    static QHash<std::pair<const QObject *, int>, Track> tracks;
    static QSet<const QObject *> watched;
    auto now = [&](const Track &t) {
        const qreal k = std::min(1.0, t.clock.elapsed() / qreal(ms));
        return t.from + ((t.on ? 1 : 0) - t.from) * k;
    };
    auto it = tracks.find({key, part});
    if (it == tracks.end()) {
        if (!on) return 0;
        if (!watched.contains(key)) {
            watched.insert(key);
            QObject::connect(key, &QObject::destroyed, [key] {
                watched.remove(key);
                tracks.removeIf([&](auto t) { return t.key().first == key; });
            });
        }
        it = tracks.insert({key, part}, Track{0, false, {}});
        it->clock.start();
    }
    if (it->on != on) {
        it->from = now(*it);
        it->on = on;
        it->clock.restart();
    }
    const qreal v = now(*it);
    if (it->clock.elapsed() < ms) QTimer::singleShot(16, widget, [widget] { widget->update(); });
    else if (!on) tracks.erase(it);
    return v;
}

QPixmap picture(const QString &file, QSize fill, qreal dpr) {
    QImageReader r(file);
    r.setScaledSize(r.size().scaled(fill * dpr, Qt::KeepAspectRatioByExpanding));
    r.setScaledClipRect(QRect(QPoint((r.scaledSize().width() - int(fill.width() * dpr)) / 2, (r.scaledSize().height() - int(fill.height() * dpr)) / 2), fill * dpr));
    QPixmap p = QPixmap::fromImageReader(&r);
    p.setDevicePixelRatio(dpr);
    return p;
}

void ring(QPainter *p, const QRectF &r, int step) {
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    QConicalGradient g(r.center(), -step * 20);
    g.setColorAt(0, QColor(255, 255, 255, 250)), g.setColorAt(.25, QColor(150, 215, 255, 210)), g.setColorAt(.75, QColor(90, 170, 240, 60)), g.setColorAt(1, QColor(255, 255, 255, 20));
    p->setPen(QPen(g, r.width() * .17));
    p->drawEllipse(r.adjusted(r.width() * .1, r.width() * .1, -r.width() * .1, -r.width() * .1));
    p->restore();
}

void month(QPainter *p, QPoint at, QDate month, QDate today, QPoint hover) {
    const QLocale loc;
    const int first = loc.firstDayOfWeek();
    auto cell = [&](int c, int r) { return QRect(at.x() + c * 23, at.y() + 28 + r * 15, 23, 15); };
    p->setPen(tone(0));
    p->drawText(QRect(at, QSize(161, 18)), Qt::AlignCenter, loc.toString(month, QStringLiteral("MMMM, yyyy")));
    arrow(p, at + QPointF(7, 9.5), 7, Qt::LeftArrow, tone(0)), arrow(p, at + QPointF(154, 9.5), 7, Qt::RightArrow, tone(0));
    for (int c = 0; c < 7; ++c) p->drawText(cell(c, 0), Qt::AlignCenter, loc.dayName((first + c - 1) % 7 + 1, QLocale::ShortFormat).left(2));
    QDate d(month.year(), month.month(), 1);
    d = d.addDays(-((d.dayOfWeek() - first + 7) % 7));
    for (int i = 0; i < 42; ++i, d = d.addDays(1)) {
        const QRect g = cell(i % 7, 1 + i / 7);
        if (d == today) panel(p, g.adjusted(1, 0, -1, 1), 1, tone(0xeaf3fd), 0xff0066cc);
        else if (g.contains(hover)) item(p, g, false, true);
        p->setPen(d.month() != month.month() ? tone(0x9a9a9a) : d == today ? tone(0x0066cc) : tone(0));
        p->drawText(g, Qt::AlignCenter, QString::number(d.day()));
    }
}

void clock(QPainter *p, QPointF c, qreal r, QTime t) {
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->translate(c);
    QLinearGradient rim(0, -r - 4, 0, r + 4);
    rim.setColorAt(0, QColor(0xb7c3cc)), rim.setColorAt(.5, QColor(0x7e8b95)), rim.setColorAt(1, QColor(0xd6dee4));
    p->setPen(Qt::NoPen);
    p->setBrush(rim);
    p->drawEllipse(QPointF(0, 0), r + 3, r + 3);
    p->setBrush(QColor(0xf4f8fa));
    p->drawEllipse(QPointF(0, 0), r + 1, r + 1);
    QLinearGradient glass(-r * .6, -r, r * .5, r);
    glass.setColorAt(0, QColor(0xe9f0f4)), glass.setColorAt(.5, QColor(0xd4e0e6)), glass.setColorAt(1, QColor(0xf7fafb));
    p->setBrush(glass);
    p->drawEllipse(QPointF(0, 0), r, r);
    QPainterPath shine;
    shine.addEllipse(QPointF(0, 0), r - 1, r - 1);
    QPainterPath cut;
    cut.addEllipse(QPointF(r * .55, r * .95), r * 1.35, r * 1.15);
    p->setBrush(QColor(255, 255, 255, 110));
    p->drawPath(shine.subtracted(cut));
    for (int i = 0; i < 60; ++i) {
        p->save();
        p->rotate(i * 6);
        p->setPen(QPen(QColor(i % 5 ? 0x9fb0ba : 0x4c6673), i % 5 ? .8 : 1.6));
        p->drawLine(QPointF(0, -r + 4), QPointF(0, -r + (i % 5 ? 6 : 9)));
        p->restore();
    }
    auto hand = [&](qreal angle, qreal length, qreal width, QColor ink) {
        p->save();
        p->rotate(angle);
        p->setPen(QPen(ink, width, Qt::SolidLine, Qt::RoundCap));
        p->drawLine(QPointF(0, r * .1), QPointF(0, -length));
        p->restore();
    };
    hand((t.hour() % 12 + t.minute() / 60.0) * 30, r * .5, 3, QColor(0x2b434e));
    hand((t.minute() + t.second() / 60.0) * 6, r * .78, 2, QColor(0x2b434e));
    hand(t.second() * 6, r * .84, .9, QColor(0x5b7886));
    p->setPen(Qt::NoPen);
    p->setBrush(QColor(0x2b434e));
    p->drawEllipse(QPointF(0, 0), 2.6, 2.6);
    p->restore();
}

QPushButton *glassy(const QString &text, QWidget *parent) {
    class Glassy : public QPushButton {
    public:
        using QPushButton::QPushButton;

    protected:
        void paintEvent(QPaintEvent *) override {
            QPainter p(this);
            const bool on = underMouse() || hasFocus();
            panel(&p, rect(), 4, halves(rect(), on ? 0x90ffffff : 0x60ffffff, on ? 0x50ffffff : 0x28ffffff, isDown() ? 0x40000000 : 0x0cffffff, on ? 0x60a0e8ff : 0x30ffffff), 0xc0082838, 0x90ffffff);
            p.setPen(Qt::white);
            p.setFont(look::font(10));
            p.drawText(rect(), Qt::AlignCenter, this->text());
        }
        void enterEvent(QEnterEvent *) override { update(); }
        void leaveEvent(QEvent *) override { update(); }
    };
    auto *b = new Glassy(text, parent);
    b->setFixedSize(93, 28);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

void sound(const char *event) {
    auto m = QDBusMessage::createMethodCall(QStringLiteral("org.heptane.Shell"), QStringLiteral("/Shell"), QStringLiteral("org.heptane.Shell"), QStringLiteral("Sound"));
    m.setAutoStartService(false);
    QDBusConnection::sessionBus().send(m << QString::fromLatin1(event));
}

class Memory : public QObject {
public:
    Memory(QWidget *w, const QString &name, QSize normal, bool zoom) : QObject(w), name(name), normal(normal), zoom(zoom) { w->installEventFilter(this), w->resize(normal); }

protected:
    bool eventFilter(QObject *o, QEvent *e) override {
        auto *w = static_cast<QWidget *>(o);
        auto g = KSharedConfig::openConfig(QStringLiteral("heptane-places"), KConfig::SimpleConfig)->group(QStringLiteral("Sizes"));
        const bool plain = !(w->windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen | Qt::WindowMinimized));
        if (e->type() == QEvent::Show && !e->spontaneous() && !shown) {
            shown = true;
            w->resize(g.readEntry(name, normal));
            if (zoom && g.readEntry(name + QStringLiteral(" max"), false)) w->setWindowState(w->windowState() | Qt::WindowMaximized);
        } else if (e->type() == QEvent::Resize && shown && plain && w->height() < w->screen()->size().height() * .88) size = w->size();
        else if (e->type() == QEvent::Close && shown) {
            if (size.isValid()) g.writeEntry(name, size);
            if (zoom) g.writeEntry(name + QStringLiteral(" max"), w->isMaximized());
            g.sync();
        }
        return false;
    }

private:
    QString name;
    QSize normal, size;
    bool zoom, shown = false;
};

void remember(QWidget *w, const QString &name, QSize normal, bool zoom) { new Memory(w, name, normal, zoom); }

QString path(const QString &file) { return QStringLiteral("C:") + QString::fromStdString(paths::shown(file.toStdString())).replace(u'/', u'\\'); }

Dialog::Dialog(const QString &title, int width, QWidget *parent) : QDialog(parent) {
    setWindowTitle(title + QChar(0x2061));
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0), v->setSpacing(0);
    body = new QVBoxLayout;
    body->setContentsMargins(20, 14, 20, 16), body->setSpacing(7);
    base = new QWidget;
    base->setFixedWidth(width);
    foot = new QHBoxLayout(base);
    foot->setContentsMargins(12, 10, 12, 10), foot->setSpacing(7);
    v->addLayout(body), v->addWidget(base);
    v->setSizeConstraint(QLayout::SetFixedSize);
}

QLabel *Dialog::head(const QString &text) {
    auto *l = say(text);
    l->setFont(look::font(12));
    css(l, QStringLiteral("color:#003399"));
    return l;
}

QLabel *Dialog::say(const QString &text) {
    auto *l = new QLabel(text);
    l->setWordWrap(true);
    l->setFixedWidth(base->width() - 40);
    body->addWidget(l);
    return l;
}

QPushButton *Dialog::button(const QString &text, std::function<void()> go) {
    auto *b = new QPushButton(text);
    if (go) connect(b, &QPushButton::clicked, this, go);
    foot->addWidget(b);
    return b;
}

void Dialog::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.fillRect(0, 0, width(), base->y(), tone(0xffffff));
    p.fillRect(0, base->y(), width(), base->height(), tone(0xf0f0f0));
    p.fillRect(0, base->y(), width(), 1, tone(0xdfdfdf));
}

Link::Link(const QString &title, const QString &note, const QIcon &icon, QWidget *parent) : QPushButton(title, parent), note(note) {
    setIcon(icon.isNull() ? look::icon(QStringLiteral("go-next")) : icon);
    QSizePolicy s(QSizePolicy::Preferred, QSizePolicy::Preferred);
    s.setHeightForWidth(true);
    setSizePolicy(s);
    setAttribute(Qt::WA_Hover);
}

void Link::setNote(const QString &text) { note = text, updateGeometry(), update(); }
void Link::setCard(const QPixmap &p, const QStringList &l) { face = p, lines = l, updateGeometry(); }

int Link::heightForWidth(int w) const {
    const QFontMetrics big(look::font(12)), small(look::font());
    const QRect room(0, 0, w - 46, 9999);
    int h = 9 + big.boundingRect(room, Qt::TextWordWrap, text()).height();
    if (!note.isEmpty()) h += 3 + small.boundingRect(room, Qt::TextWordWrap, note).height();
    if (!lines.isEmpty()) h += 9 + std::max(int(face.deviceIndependentSize().height()), int(lines.size()) * small.height());
    return h + 10;
}

void Link::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool over = isEnabled() && underMouse(), press = isDown() && over;
    if (const qreal f = Fade::value(this, 0, over, this, 180); f > 0) {
        p.setOpacity(f);
        if (press) panel(&p, rect(), 3, vertical(rect(), {{0, 0xfff0f0f0}, {1, 0xfff6f6f6}}), 0xffc6c6c6);
        else panel(&p, rect(), 3, vertical(rect(), {{0, 0xffffffff}, {1, 0xfff2f2f2}}), 0xffc6c6c6, 0xffffffff);
        p.setOpacity(1);
    }
    if (!over && (isDefault() || hasFocus())) panel(&p, rect(), 3, Qt::NoBrush, 0xffa8dcf4, 0x80d6f1fb);
    const QFont big = look::font(12), small = look::font();
    const QColor ink = !isEnabled() ? tone(0x838383) : press ? tone(0x002266) : over ? tone(0x0a5ad0) : tone(0x003399);
    p.drawPixmap(10, 10, pixmap(icon(), 20, this));
    p.setPen(ink);
    p.setFont(big);
    QRect at(36, 8, width() - 46, height()), used;
    p.drawText(at, Qt::TextWordWrap, text(), &used);
    p.setFont(small);
    p.setPen(isEnabled() ? tone(0x151c55) : tone(0x838383));
    at.moveTop(used.bottom() + 3);
    if (!note.isEmpty()) p.drawText(at, Qt::TextWordWrap, note, &used);
    if (lines.isEmpty()) return;
    const int y = used.bottom() + 10, line = p.fontMetrics().height(), wide = int(face.deviceIndependentSize().width());
    p.drawPixmap(at.left(), y, face);
    for (int i = 0; i < lines.size(); ++i) p.drawText(QRect(at.left() + wide + 10, y + i * line, width() - at.left() - wide - 20, line), Qt::AlignVCenter, p.fontMetrics().elidedText(lines[i], Qt::ElideMiddle, width() - at.left() - wide - 20));
}

QMessageBox::StandardButton ask(QWidget *on, const QString &title, const QString &head, const QList<QPair<QString, QMessageBox::StandardButton>> &buttons, const QString &note, QWidget *extra) {
    Dialog d(title, 366, on);
    d.head(head);
    if (!note.isEmpty()) d.say(note);
    if (extra) d.body->addSpacing(6), d.body->addWidget(extra);
    d.foot->addStretch();
    auto said = QMessageBox::Cancel;
    for (const auto &[text, code] : buttons) d.button(text, [&d, &said, code] { said = code, d.accept(); });
    d.exec();
    return said;
}

}
