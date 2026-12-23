// SPDX-License-Identifier: GPL-2.0-or-later
#include "peek.h"
#include <QDBusConnection>
#include <QPainter>
#include <QPainterPath>
#include <core/rendertarget.h>
#include <core/renderviewport.h>
#include <effect/effecthandler.h>
#include <epoxy/gl.h>
#include <opengl/glshader.h>
#include <opengl/glshadermanager.h>

namespace KWin {

static int span() { return Effect::animationTime(std::chrono::milliseconds(200)); }
static bool shut(EffectWindow *w) { return w->isMinimized() || !w->isOnCurrentDesktop(); }
static bool framed(EffectWindow *w) { return !w->isDeleted() && (w->isNormalWindow() || w->isDialog()) && !w->isSkipSwitcher(); }

static std::unique_ptr<GLTexture> sheet(const QSizeF &size, qreal scale) {
    QImage img((size * scale).toSize(), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(scale, scale);
    const QRectF r(QPointF(), size);
    QLinearGradient g(0, 0, size.width(), size.height());
    for (auto [at, a] : {std::pair{0., 60}, {.2, 26}, {.3, 48}, {.38, 16}, {.75, 12}, {1., 34}}) g.setColorAt(at, QColor(225, 240, 255, a));
    QPainterPath out, in;
    out.addRoundedRect(r.adjusted(.5, .5, -.5, -.5), 7, 7), in.addRoundedRect(r.adjusted(1.5, 1.5, -1.5, -1.5), 6, 6);
    p.fillPath(out, g);
    p.setPen(QColor(10, 20, 34, 130)), p.drawPath(out);
    p.setPen(QColor(255, 255, 255, 170)), p.drawPath(in);
    p.end();
    return GLTexture::upload(img);
}

PeekEffect::PeekEffect() {
    hold.setSingleShot(true), hold.setInterval(700);
    connect(&hold, &QTimer::timeout, this, [this] { peek(next); });
    connect(effects, &EffectsHandler::windowAdded, this, [this](EffectWindow *w) { if (on && framed(w)) fade(w, 0), complete(sheets[w].fade); });
    connect(effects, &EffectsHandler::windowDeleted, this, [this](EffectWindow *w) {
        kept.removeOne(w), next.removeOne(w);
        if (!sheets.contains(w)) return;
        effects->makeOpenGLContextCurrent();
        sheets.erase(w);
    });
    auto bus = QDBusConnection::sessionBus();
    bus.registerObject(QStringLiteral("/org/kde/KWin/HighlightWindow"), this, QDBusConnection::ExportScriptableContents);
    bus.registerService(QStringLiteral("org.kde.KWin.HighlightWindow"));
}

PeekEffect::~PeekEffect() {
    QDBusConnection::sessionBus().unregisterService(QStringLiteral("org.kde.KWin.HighlightWindow"));
    effects->makeOpenGLContextCurrent();
    sheets.clear();
}

void PeekEffect::highlightWindows(const QStringList &ids) {
    hold.stop();
    if (ids.isEmpty()) return end();
    QList<EffectWindow *> l;
    for (const auto &s : ids) if (auto *w = effects->findWindow(QUuid(s))) l << w;
    peek(l);
}

bool PeekEffect::perform(Feature f, const QVariantList &a) {
    if (f != HighlightWindows || a.size() != 1) return false;
    next = a.first().value<QList<EffectWindow *>>();
    if (next.isEmpty()) hold.stop(), end();
    else if (on) peek(next);
    else hold.start();
    return true;
}

void PeekEffect::peek(const QList<EffectWindow *> &l) {
    on = true;
    kept = l;
    const auto all = effects->stackingOrder();
    for (auto *w : all) {
        if (!framed(w)) continue;
        if (kept.contains(w)) fade(w, 1);
        else if (w->isVisible()) fade(w, 0);
        else restore(w);
    }
}

void PeekEffect::end() {
    if (!std::exchange(on, false)) return;
    const auto all = effects->stackingOrder();
    for (auto *w : all) if (framed(w)) restore(w);
    kept.clear();
}

void PeekEffect::fade(EffectWindow *w, float to) {
    auto &s = sheets[w];
    if (s.fade) retarget(s.fade, FPx2(to, to), span());
    else {
        const float from = shut(w) ? 0 : 1;
        s.fade = set(w, Opacity, 0, span(), FPx2(to, to), QEasingCurve::Linear, 0, FPx2(from, from), false, false);
    }
    if (to == 0 && !s.glass && effects->isOpenGLCompositing()) {
        effects->makeOpenGLContextCurrent();
        s.glass = sheet(w->frameGeometry().size(), w->screen() ? w->screen()->scale() : 1);
    }
}

void PeekEffect::restore(EffectWindow *w) {
    const auto i = sheets.find(w);
    if (i == sheets.end() || !i->second.fade) return;
    const quint64 id = std::exchange(i->second.fade, 0);
    const float from = kept.contains(w) ? 1 : 0, to = shut(w) ? 0 : 1;
    animate(w, Opacity, 1, span(), FPx2(to, to), QEasingCurve::Linear, 0, FPx2(from, from), false, false);
    cancel(id);
}

void PeekEffect::animationEnded(EffectWindow *w, Attribute, uint) {
    if (const auto i = sheets.find(w); i != sheets.end() && !i->second.fade) sheets.erase(i);
}

void PeekEffect::paintWindow(const RenderTarget &target, const RenderViewport &view, EffectWindow *w, int mask, const Region &region, WindowPaintData &data) {
    AnimationEffect::paintWindow(target, view, w, mask, region, data);
    const auto i = sheets.find(w);
    const float a = 1 - data.opacity();
    if (i == sheets.end() || !i->second.glass || a <= 0) return;
    const auto at = w->frameGeometry().topLeft() * view.scale();
    QMatrix4x4 m = view.projectionMatrix();
    m.translate(std::round(at.x()), std::round(at.y()));
    ShaderBinder b(ShaderTrait::MapTexture | ShaderTrait::Modulate | ShaderTrait::TransformColorspace);
    b.shader()->setUniform(GLShader::Mat4Uniform::ModelViewProjectionMatrix, m);
    b.shader()->setUniform(GLShader::Vec4Uniform::ModulationConstant, QVector4D(a, a, a, a));
    b.shader()->setColorspaceUniforms(ColorDescription::sRGB, target.colorDescription(), RenderingIntent::Perceptual);
    glEnable(GL_BLEND), glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA), glEnable(GL_SCISSOR_TEST);
    i->second.glass->render(view.transform().map(region & target.transformedRect(), target.transformedSize()), i->second.glass->size(), true);
    glDisable(GL_SCISSOR_TEST), glDisable(GL_BLEND);
}

KWIN_EFFECT_FACTORY(PeekEffect, "peek.json")

}

#include "peek.moc"
