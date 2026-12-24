"use strict";

const out = QEasingCurve.OutCubic, into = QEasingCurve.InCubic;

const framed = w => w.hasDecoration || (w.managed && !w.popupWindow && (w.normalWindow || w.dialog) && !w.skipSwitcher);
const panel = w => !w.hasDecoration && w.normalWindow && w.skipSwitcher;
let bare = false;
const busy = () => effects.hasActiveFullScreenEffect;

function run(w, curve, ms, animations) {
    w.setData(Effect.WindowForceBlurRole, true);
    return animate({window: w, curve, duration: animationTime(ms), keepAlive: false, animations});
}

function stop(w, name) {
    if (w[name]) cancel(w[name]);
    delete w[name];
}

function added(w) {
    w.minimizedChanged.connect(() => w.minimized ? shrink(w, "down", "up", into, true) : shrink(w, "up", "down", out, false));
    if (busy() || !w.visible || effect.isGrabbed(w, Effect.WindowAddedGrabRole)) return;
    if (framed(w)) w.show = run(w, out, 200, [{type: Effect.Scale, from: .88}, {type: Effect.Opacity, from: 0}]);
    else if (panel(w)) w.show = run(w, out, 110, [{type: Effect.Opacity, from: 0}]);
}

function closed(w) {
    if (busy() || !w.visible || w.skipsCloseAnimation || effect.isGrabbed(w, Effect.WindowClosedGrabRole)) return;
    stop(w, "show");
    const keep = {window: w, curve: into, animations: [{type: Effect.Opacity, to: 0}]};
    w.setData(Effect.WindowForceBlurRole, true);
    if (framed(w)) keep.duration = animationTime(150), keep.animations.push({type: Effect.Scale, to: .9});
    else if (panel(w)) keep.duration = animationTime(90);
    else return;
    animate(keep);
}

function clear(on) {
    bare = on;
    for (const w of effects.stackingOrder)
        if (w.visible && (framed(w) || w.popupWindow || w.dialog)) run(w, on ? into : out, 200, [{type: Effect.Opacity, from: on ? 1 : 0, to: on ? 0 : 1}]);
}

function shrink(w, name, other, curve, away) {
    const to = w.iconGeometry, g = w.geometry;
    if (bare || busy() || !to.width || !to.height) return;
    if (w[other]) {
        if (redirect(w[other], Effect.Backward)) return;
        stop(w, other);
    }
    stop(w, name);
    const k = Math.max(.12, to.width / g.width);
    const small = {value1: g.width * k, value2: g.height * k}, full = {value1: g.width, value2: g.height};
    const far = {value1: to.x + to.width / 2 - g.x - g.width / 2, value2: to.y + to.height / 2 - g.y - g.height / 2}, home = {value1: 0, value2: 0};
    w[name] = run(w, curve, 220, [
        {type: Effect.Size, from: away ? full : small, to: away ? small : full},
        {type: Effect.Translation, from: away ? home : far, to: away ? far : home},
        {type: Effect.Opacity, from: away ? 1 : 0, to: away ? 0 : 1}
    ]);
}

effect.animationEnded.connect(w => w.setData(Effect.WindowForceBlurRole, null));
effects.showingDesktopChanged.connect(clear);
effects.windowAdded.connect(added);
effects.windowClosed.connect(closed);
