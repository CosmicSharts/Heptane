// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QTimer>
#include <effect/animationeffect.h>
#include <opengl/gltexture.h>
#include <unordered_map>

namespace KWin {

class PeekEffect : public AnimationEffect {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWin.HighlightWindow")
public:
    PeekEffect();
    ~PeekEffect() override;
    int requestedEffectChainPosition() const override { return 70; }
    bool provides(Feature f) override { return f == HighlightWindows; }
    bool perform(Feature f, const QVariantList &a) override;
    void paintWindow(const RenderTarget &target, const RenderViewport &view, EffectWindow *w, int mask, const Region &region, WindowPaintData &data) override;
    Q_SCRIPTABLE void highlightWindows(const QStringList &ids);

protected:
    void animationEnded(EffectWindow *w, Attribute, uint) override;

private:
    struct Sheet {
        quint64 fade = 0;
        std::unique_ptr<GLTexture> glass;
    };
    void peek(const QList<EffectWindow *> &l);
    void fade(EffectWindow *w, float to);
    void restore(EffectWindow *w);
    void end();

    bool on = false;
    QList<EffectWindow *> kept, next;
    std::unordered_map<EffectWindow *, Sheet> sheets;
    QTimer hold;
};

}
