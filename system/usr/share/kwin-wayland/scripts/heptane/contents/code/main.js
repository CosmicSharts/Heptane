"use strict";

const shell = ["org.heptane.Shell", "/Shell", "org.heptane.Shell"];
const places = {};
let away = [];

const area = w => workspace.clientArea(KWin.PlacementArea, w);
const real = w => w && w.normalWindow && !w.skipTaskbar && w.minimizable;
const tile = w => !w.tile || w.tile.relativeGeometry.width > .99 ? "" : w.tile.relativeGeometry.x < .01 ? "left" : "right";

function move(w, x, y) {
    const g = w.frameGeometry;
    w.frameGeometry = {x: Math.round(x), y: Math.round(y), width: g.width, height: g.height};
}

function place(w) {
    if (!w.managed || !w.moveable || w.transient || w.fullScreen || w.maximizeMode || (!w.normalWindow && !w.dialog)) return;
    const a = area(w), key = String(w.resourceClass);
    if (w.resizeable && w.maximizable && (w.frameGeometry.width > a.width || w.frameGeometry.height > a.height)) w.frameGeometry = {x: a.x, y: a.y, width: Math.min(w.frameGeometry.width, a.width), height: Math.min(w.frameGeometry.height, a.height)};
    const g = w.frameGeometry;
    if (key === "heptane-run") return move(w, a.x + 8, a.y + a.height - g.height - 8);
    if (!w.maximizable) return;
    let {x, y} = places[key] || {x: a.x + (a.width - g.width) / 2, y: a.y + (a.height - g.height) / 2};
    const taken = () => workspace.stackingOrder.some(o => o !== w && real(o) && !o.minimized && Math.abs(o.frameGeometry.x - x) < 8 && Math.abs(o.frameGeometry.y - y) < 8);
    for (let i = 0; i < 40 && taken(); ++i) x += 26, y += 26;
    if (x + g.width > a.x + a.width || y + g.height > a.y + a.height) {
        x = Math.max(a.x, Math.min(x, a.x + a.width - g.width)), y = Math.max(a.y, Math.min(y, a.y + a.height - g.height));
        if (taken()) x = a.x, y = a.y;
        for (let i = 0; i < 40 && taken(); ++i) x += 26, y += 26;
    }
    if (Math.abs(x - g.x) > 1 || Math.abs(y - g.y) > 1) move(w, x, y);
}

function shake(w) {
    const others = workspace.stackingOrder.filter(o => o !== w && real(o) && !o.minimized);
    if (others.length) away = others, others.forEach(o => o.minimized = true);
    else away.forEach(o => { try { o.minimized = false; } catch (e) {} }), away = [], workspace.activeWindow = w;
}

function watch(w) {
    let edge = 0, dir = 0, turns = [];
    w.interactiveMoveResizeStarted.connect(() => { edge = workspace.cursorPos.x, dir = 0, turns = []; });
    w.interactiveMoveResizeStepped.connect(() => {
        if (!w.move) return;
        const x = workspace.cursorPos.x, d = x - edge;
        if (dir && Math.sign(d) === dir) return void(edge = x);
        if (Math.abs(d) < 30) return;
        const now = Date.now();
        dir = Math.sign(d), edge = x, turns = turns.filter(t => now - t < 1000), turns.push(now);
        if (turns.length > 4) turns = [], shake(w);
    });
}

function snap(side, other) {
    const w = workspace.activeWindow;
    if (!real(w) || !w.resizeable) return;
    const at = tile(w), go = s => s === "left" ? workspace.slotWindowQuickTileLeft() : workspace.slotWindowQuickTileRight();
    if (at === other) return void(w.tile = null);
    if (at !== side) return go(side);
    if (workspace.screens.length > 1) side === "left" ? workspace.slotWindowToPrevScreen() : workspace.slotWindowToNextScreen();
    go(other);
}

function added(w) {
    if (w.dock && !added.asked) added.asked = true, callDBus(...shell, "Places", s => { const all = JSON.parse(s || "{}"); for (const k in all) places[k] = {x: all[k][0], y: all[k][1]}; });
    if (!w.managed) return;
    place(w), watch(w);
    if (!w.maximizeMode) return;
    const back = () => {
        if (w.maximizeMode || w.tile || w.frameGeometry.width > area(w).width - 20) return;
        w.frameGeometryChanged.disconnect(back), w.maximizedChanged.disconnect(back);
        if (!w.move) place(w);
    };
    w.frameGeometryChanged.connect(back), w.maximizedChanged.connect(back);
}

workspace.windowAdded.connect(added);
workspace.windowRemoved.connect(w => {
    if (!real(w) || w.minimized || w.maximizeMode || w.tile || w.fullScreen || !w.resourceClass) return;
    const at = {x: w.frameGeometry.x, y: w.frameGeometry.y};
    places[w.resourceClass] = at;
    callDBus(...shell, "Placed", String(w.resourceClass), `${Math.round(at.x)},${Math.round(at.y)}`);
});
workspace.stackingOrder.forEach(w => w.managed && watch(w));

const on = (id, name, keys, go) => registerShortcut("heptane " + id, name, keys, go);
const active = go => () => { const w = workspace.activeWindow; if (real(w)) go(w); };
on("up", "Maximize", "Meta+Up", active(w => w.maximizable && w.setMaximize(true, true)));
on("down", "Restore or minimize", "Meta+Down", active(w => { if (w.maximizeMode) w.setMaximize(false, false); else w.minimized = true; }));
on("tall", "Stretch vertically", "Meta+Shift+Up", active(w => w.maximizable && w.setMaximize(true, false)));
on("left", "Snap left", "Meta+Left", () => snap("left", "right"));
on("right", "Snap right", "Meta+Right", () => snap("right", "left"));
on("home", "Minimize other windows", "Meta+Home", active(shake));

let before = [];
function tidy(lay) {
    const screen = workspace.activeScreen, l = workspace.stackingOrder.filter(w => real(w) && !w.minimized && !w.fullScreen && w.output === screen);
    if (!l.length) return;
    before = l.map(w => ({w, max: w.maximizeMode, g: Object.assign({}, {x: w.frameGeometry.x, y: w.frameGeometry.y, width: w.frameGeometry.width, height: w.frameGeometry.height})}));
    const a = workspace.clientArea(KWin.PlacementArea, l[0]);
    l.forEach((w, i) => {
        if (w.tile) w.tile = null;
        if (w.maximizeMode) w.setMaximize(false, false);
        const r = lay(a, i, l.length), g = w.frameGeometry;
        w.frameGeometry = {x: Math.round(r.x), y: Math.round(r.y), width: Math.round(w.resizeable ? r.width : g.width), height: Math.round(w.resizeable ? r.height : g.height)};
    });
}
function cells(i, n, a, rows) {
    const lines = Math.max(1, Math.floor(Math.sqrt(n))), each = Math.floor(n / lines), extra = n % lines;
    let line = 0, k = i;
    for (;; ++line) {
        const here = each + (line >= lines - extra ? 1 : 0);
        if (k >= here) { k -= here; continue; }
        return rows ? {x: a.x + a.width * line / lines, y: a.y + a.height * k / here, width: a.width / lines, height: a.height / here}
                    : {x: a.x + a.width * k / here, y: a.y + a.height * line / lines, width: a.width / here, height: a.height / lines};
    }
}
on("cascade", "Cascade windows", "", () => tidy((a, i) => {
    const w = a.width * .66, h = a.height * .7, turn = Math.max(1, Math.floor((a.height - h) / 26));
    return {x: a.x + i % turn * 26 + Math.floor(i / turn) * 52, y: a.y + i % turn * 26, width: w, height: h};
}));
on("stacked", "Show windows stacked", "", () => tidy((a, i, n) => cells(n - 1 - i, n, a, true)));
on("beside", "Show windows side by side", "", () => tidy((a, i, n) => cells(n - 1 - i, n, a, false)));
on("undo", "Undo arrange", "", () => {
    before.forEach(b => { try { b.w.frameGeometry = b.g; if (b.max) b.w.setMaximize(!!(b.max & 1), !!(b.max & 2)); } catch (e) {} });
    before = [];
});
