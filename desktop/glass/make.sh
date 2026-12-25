#!/bin/bash
set -euo pipefail
rm -rf "$2"; cp -r "$1" "$2"; cd "$2"
python3 - <<'PY'
import json, re
def edit(path, *subs):
    s = open(path).read()
    for a, b in subs:
        assert a in s, (path, a)
        s = s.replace(a, b)
    open(path, 'w').write(s)

edit('blur.kcfg', ('"Effect-blur"', '"Effect-glass"'), ('<default>150</default>\n        </entry>', '''<default>100</default>
        </entry>
        <entry name="Color" type="Color"><default>116,184,252</default></entry>
        <entry name="Dark" type="Bool"><default>false</default></entry>
        <entry name="Intensity" type="Double"><default>0.42</default></entry>'''))
edit('blur.cpp',
     ('#include "blur.h"\n', '#include "blur.h"\n#include <QMetaMethod>\n#include <QMetaProperty>\n#include <QPainterPath>\n'),
     ('BlurEffect::BlurEffect()\n', '''static QMatrix4x4 aero(QColor c, qreal k, bool dark)
{
    const qreal t = k <= .42 ? k / .42 : (k - .42) / .43;
    const qreal tint = dark ? k <= .42 ? .1 * t : .1 + .2 * t : k <= .42 ? .08 * t : .08 + .64 * t;
    const qreal glow = (k <= .42 ? .43 * t : .43 * (1 - t)) * (dark ? .28 : 1);
    const qreal keep = dark ? .24 : 1 - tint - glow;
    const float w[3] = {.2126f, .7152f, .0722f}, v[3] = {c.redF(), c.greenF(), c.blueF()};
    QMatrix4x4 m;
    for (int in = 0; in < 3; ++in)
        for (int out = 0; out < 3; ++out) m(in, out) = float(glow) * v[out] * w[in] + (in == out ? float(keep) : 0);
    for (int out = 0; out < 3; ++out) m(3, out) = float(tint) * v[out];
    return m;
}

BlurEffect::BlurEffect()
'''),
     ('content = property.value<Region>();\n        }', '''content = property.value<Region>();
        }
        if (const auto sheet = internal->property("glass"); sheet.isValid()) {
            QPainterPath path;
            path.addRoundedRect(sheet.toRectF(), 7, 7);
            content = Region(QRegion(path.toFillPolygon().toPolygon()));
        }'''),
     ('    if (auto internal = w->internalWindow()) {\n        const auto property', '''    if (!content && w->caption().endsWith(QChar(0x200c))) content = Region(Rect(0, 0, int(std::ceil(w->contentsRect().width())), 33));

    if (auto internal = w->internalWindow()) {
        const auto property'''),
     ('    setupDecorationConnections(w);\n    connect(w, &EffectWindow::windowDecorationChanged', '''    if (w->isWaylandClient()) connect(w->window(), &Window::captionChanged, w, [this, w] { updateBlurRegion(w); });
    setupDecorationConnections(w);
    connect(w, &EffectWindow::windowDecorationChanged'''),
     ('internal->installEventFilter(this);', '''internal->installEventFilter(this);
        if (const int i = internal->metaObject()->indexOfProperty("glass"); i >= 0)
            connect(internal, internal->metaObject()->property(i).notifySignal(), this, metaObject()->method(metaObject()->indexOfSlot("sheetMoved()")));'''),
     ('bool BlurEffect::eventFilter(', '''void BlurEffect::sheetMoved()
{
    if (auto w = effects->findWindow(qobject_cast<QWindow *>(sender()))) updateBlurRegion(w);
}

bool BlurEffect::eventFilter('''),
     ('colorTransformMatrix(BlurConfig::saturation() / 100.0, 1.0)', 'aero(BlurConfig::color(), BlurConfig::intensity(), BlurConfig::dark())'),
     ('const QMatrix4x4 &colorMatrix = blurInfo.colorMatrix ? *blurInfo.colorMatrix : m_colorMatrix;', 'QMatrix4x4 colorMatrix = blurInfo.colorMatrix ? *blurInfo.colorMatrix : m_colorMatrix;\n    colorMatrix(0, 3) = w && w->isDock();\n    colorMatrix(1, 3) = BlurConfig::dark();'))
edit('blur.h', ('public Q_SLOTS:\n', 'public Q_SLOTS:\n    void sheetMoved();\n'))
for f in ('shaders/onscreen_core.frag', 'shaders/onscreen_rounded_core.frag'):
    edit(f, ('out vec4 fragColor;\n', '''out vec4 fragColor;

vec3 calm(vec3 c)
{
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    return c * (1.0 - colorMatrix[3][0] * 0.66 * max(l - 0.44, 0.0) / max(l, 0.001));
}

float streak(float d, float at, float width)
{
    return smoothstep(at - width, at - width * 0.82, d) * (1.0 - smoothstep(at + width * 0.2, at + width, d));
}

float glare()
{
    float d = gl_FragCoord.x + gl_FragCoord.y * 0.62;
    d = mod(d, 1900.0);
    return 0.10 * streak(d, 330.0, 150.0) + 0.06 * streak(d, 560.0, 60.0) + 0.09 * streak(d, 1080.0, 210.0) + 0.05 * streak(d, 1500.0, 90.0);
}
'''), ('(sum / 12.0) * colorMatrix', 'vec4(calm(((sum / 12.0) * colorMatrix).rgb) + glare() * (1.0 - 0.72 * colorMatrix[3][1]), 1.0)'))
json.dump({"KPlugin": {"Name": "Glass", "Category": "Appearance", "EnabledByDefault": True, "License": "GPL"},
           "org.kde.kwin.effect": {"enabledByDefaultMethod": True}}, open('metadata.json.stripped', 'w'))
PY
mv blur.qrc glass.qrc
sed -i 's#effects/blur#effects/glass#g; s/Q_INIT_RESOURCE(blur)/Q_INIT_RESOURCE(glass)/; s/BlurEffect/GlassEffect/g; s/BlurConfig/GlassConfig/g; s/KWIN_BLUR/KWIN_GLASS/g; s/kwin_effect_blur/kwin_effect_glass/' *.cpp *.h *.qrc *.kcfgc
