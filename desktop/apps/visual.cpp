#include "visual.h"
#include <complex>

Visual::Visual() {
    setAttribute(Qt::WA_OpaquePaintEvent), setMouseTracking(true);
    connect(&ear, &QProcess::readyReadStandardOutput, this, [this] {
        heard += ear.readAllStandardOutput();
        if (const qsizetype keep = Size * 4; heard.size() > keep * 2) heard.remove(0, (heard.size() - keep) & ~3);
    });
}

void Visual::set(const QString &k, bool on) {
    if (k != kind) back = {}, kind = k, update();
    live = on, tune();
}

void Visual::tune() {
    const bool go = isVisible() && live && !kind.isEmpty();
    if (go && ear.state() == QProcess::NotRunning) heard.clear(), ear.start(QStringLiteral("pw-record"), {"--raw", "--format", "s16", "--rate", "44100", "--channels", "2", "--latency", "20ms", "-P", "{ stream.capture.sink = true, node.name = \"Media Player Visualization\", stream.dont-remix = false }", "-"});
    if (go && !timer) timer = startTimer(33, Qt::PreciseTimer), age.start(), still = 0;
    if (!go && ear.state() != QProcess::NotRunning) ear.terminate();
}

void Visual::listen() {
    const bool on = live && heard.size() >= Size * 4;
    if (on) {
        const auto *s = reinterpret_cast<const qint16 *>(heard.constData() + heard.size() - Size * 4);
        for (int i = 0; i < Size; ++i) left[i] = s[i * 2] / 32768.f, right[i] = s[i * 2 + 1] / 32768.f;
    } else for (int i = 0; i < Size; ++i) left[i] *= .8f, right[i] *= .8f;
    static const auto window = [] { std::array<float, Size> w; for (int i = 0; i < Size; ++i) w[i] = .5f - .5f * std::cos(2 * M_PI * i / Size); return w; }();
    std::array<std::complex<float>, Size> x;
    for (int i = 0, j = 0; i < Size; ++i) {
        x[j] = (left[i] + right[i]) * .5f * window[i];
        for (int m = Size / 2; (j ^= m) < m && m; m /= 2) {}
    }
    for (int n = 2; n <= Size; n *= 2) {
        const std::complex<float> step = std::polar(1.f, float(-2 * M_PI / n));
        for (int i = 0; i < Size; i += n) {
            std::complex<float> w = 1;
            for (int k = 0; k < n / 2; ++k, w *= step) {
                const auto a = x[i + k], b = x[i + k + n / 2] * w;
                x[i + k] = a + b, x[i + k + n / 2] = a - b;
            }
        }
    }
    double low = 0;
    for (int b = 0; b < Bands; ++b) {
        const double f0 = 1.2 * std::pow(330., double(b) / Bands), f1 = 1.2 * std::pow(330., double(b + 1) / Bands);
        float m = 0;
        for (int i = std::max(1, int(f0)); i <= std::max(int(f0), int(f1)) && i < Size / 2; ++i) m = std::max(m, std::abs(x[std::max(1, i)]));
        if (int(f1) == int(f0)) { const float t = float(f0 - int(f0)); m = std::abs(x[std::max(1, int(f0))]) * (1 - t) + std::abs(x[int(f0) + 1]) * t; }
        const float v = std::clamp((20 * std::log10(m / 256 + 1e-6f) + 58 + 14.f * b / Bands) / 58, 0.f, 1.f);
        level[b] = v > level[b] ? level[b] + (v - level[b]) * .7f : std::max(v, level[b] - .045f);
        if (level[b] >= peak[b]) peak[b] = level[b], fall[b] = 0;
        else fall[b] += .0016f, peak[b] = std::max(0.f, peak[b] - fall[b]);
        if (b < 10) low += level[b] / 10;
    }
    bass += (low - bass) * .3;
    still = *std::ranges::max_element(peak) < .005 ? still + 1 : 0;
}

void Visual::timerEvent(QTimerEvent *) {
    listen();
    const double dt = std::min(.1, age.restart() / 1000.);
    turn += dt * (.35 + bass * 1.3), hue = std::fmod(hue + dt * .018, 1.);
    if (kind == u"alchemy") alchemy();
    update();
    if (!isVisible() || (!live && still > 60)) killTimer(std::exchange(timer, 0));
}

void Visual::bars(QPainter &p) {
    const double gap = 2, w = std::floor(std::min(width() * .9 / Bands, 18.)), x0 = std::floor((width() - w * Bands) / 2), floor = std::floor(height() * .74), top = height() * .10, h = floor - top;
    QLinearGradient g(0, floor, 0, top), m(0, floor, 0, floor + h * .3);
    for (auto [a, c] : {std::pair{0., 0xff0a3f8c}, {.35, 0xff1e8be0}, {.7, 0xff5fd0ff}, {1., 0xffe6fbff}}) g.setColorAt(a, QColor::fromRgba(c));
    m.setColorAt(0, QColor(30, 139, 224, 110)), m.setColorAt(1, QColor(10, 50, 110, 0));
    for (int b = 0; b < Bands; ++b) {
        const double x = x0 + b * w, y = std::round(h * level[b]);
        const QRectF r(x + gap / 2, floor - y, w - gap, y);
        p.fillRect(r, g);
        if (w > 7) p.fillRect(QRectF(r.left(), r.top(), 1, y), QColor(255, 255, 255, 70)), p.fillRect(QRectF(r.right() - 1, r.top(), 1, y), QColor(0, 0, 30, 90));
        p.fillRect(QRectF(x + gap / 2, floor + 3, w - gap, y * .3), m);
        const double k = std::round(h * peak[b]);
        if (k > 2) p.fillRect(QRectF(x + gap / 2, floor - k - 3, w - gap, 2), QColor(0xcdeeff));
    }
}

void Visual::waves(QPainter &p) {
    p.setRenderHint(QPainter::Antialiasing);
    for (int c = 0; c < 2; ++c) {
        const auto &s = c ? right : left;
        const double mid = height() * (c ? .66 : .34);
        float top = .08f;
        for (float v : s) top = std::max(top, std::fabs(v));
        gain[c] += (std::min(1 / top, 6.f) - gain[c]) * .08f;
        QPolygonF l;
        for (int i = 0; i < Size; i += 4) l << QPointF(double(i) / (Size - 4) * width(), mid - s[i] * gain[c] * std::sin(M_PI * i / Size) * height() * .24);
        const QColor k = c ? QColor(0x58e6a0) : QColor(0x4cb4ff);
        for (auto [w, a] : {std::pair{6., 46}, {1.6, 255}}) p.setPen(QPen(QColor(k.red(), k.green(), k.blue(), a), w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)), p.drawPolyline(l);
    }
}

void Visual::alchemy() {
    const QSize want(std::max(64, width() / 2), std::max(64, height() / 2));
    if (back.size() != want) back = QImage(want, QImage::Format_RGB32), back.fill(Qt::black);
    QImage next(want, QImage::Format_RGB32);
    next.fill(Qt::black);
    QPainter p(&next);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const QPointF c(want.width() / 2., want.height() / 2.);
    p.save(), p.translate(c), p.rotate(.7 + bass * 1.6), p.scale(1.018 + bass * .035, 1.018 + bass * .035), p.translate(-c), p.setOpacity(.93), p.drawImage(0, 0, back), p.restore();
    p.setCompositionMode(QPainter::CompositionMode_Plus);
    const double unit = std::min(want.width(), want.height()) * .5;
    const int arms = 6, n = 240;
    for (int layer = 0; layer < 3; ++layer) {
        QPolygonF l;
        for (int i = 0; i <= n; ++i) {
            const double a = 2 * M_PI * i / n, u = std::fabs(std::remainder(a * arms / (2 * M_PI), 1.)) * 2;
            const int b = std::min(Bands - 1, int(u * 17) + layer * 18);
            const double t = u * 17 - int(u * 17), v = level[b] * (1 - t) + level[std::min(Bands - 1, b + 1)] * t;
            const double r = unit * (.10 + layer * .16 + v * .52 + .02 * left[(i * 4) % Size]);
            l << c + QPointF(std::cos(a + turn * (layer % 2 ? -1 : 1)) * r, std::sin(a + turn * (layer % 2 ? -1 : 1)) * r);
        }
        const double e = level[8 + layer * 16];
        const QColor k = QColor::fromHslF(float(std::fmod(hue + layer * .13, 1.)), .95f, float(.18 + e * .38));
        for (auto [w, a] : {std::pair{7., .16}, {3., .35}, {1.1, .95}}) { QColor q = k; q.setAlphaF(float(a)), p.setPen(QPen(q, w)), p.setBrush(Qt::NoBrush), p.drawPolyline(l); }
    }
    QRadialGradient g(c, unit * (.12 + bass * .4));
    g.setColorAt(0, QColor::fromHslF(float(hue), .9f, .6f, float(std::min(.2, bass * .2)))), g.setColorAt(1, Qt::transparent), p.setPen(Qt::NoPen), p.setBrush(g), p.drawEllipse(c, unit * .6, unit * .6);
    p.end(), back = next;
}

void Visual::paintEvent(QPaintEvent *) {
    QPainter p(this);
    if (kind == u"alchemy" && !back.isNull()) return p.setRenderHint(QPainter::SmoothPixmapTransform), p.drawImage(rect(), back);
    p.fillRect(rect(), Qt::black);
    if (kind == u"bars") bars(p);
    if (kind == u"waves") waves(p);
}
