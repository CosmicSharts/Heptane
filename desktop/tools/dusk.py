#!/usr/bin/env python3
"""dusk.py: makes the dark style sheets for GTK programs and Firefox from the light ones, with the colors of look::dusk"""
import re, math, pathlib
root = pathlib.Path(__file__).resolve().parents[2] / 'system/usr/share'
curve = [(0, .95), (.35, .84), (.55, .72), (.7, .54), (.8, .44), (.9, .345), (.955, .29), (1, .24)]

def lab(c):
    r, g, b = [x / 12.92 if x <= .04045 else ((x + .055) / 1.055) ** 2.4 for x in (v / 255 for v in c)]
    l, m, s = [x ** (1 / 3) for x in (.4122214708 * r + .5363325363 * g + .0514459929 * b, .2119034982 * r + .6806995451 * g + .1073969566 * b, .0883024619 * r + .2817188376 * g + .6299787005 * b)]
    return .2104542553 * l + .793617785 * m - .0040720468 * s, 1.9779984951 * l - 2.428592205 * m + .4505937099 * s, .0259040371 * l + .7827717662 * m - .808675766 * s

def dusk(c):
    l, a, b = lab(c)
    was = l
    for (x0, y0), (x1, y1) in zip(curve, curve[1:]):
        if was <= x1 + 1e-3: l = y0 + (y1 - y0) * min(max((was - x0) / (x1 - x0), 0), 1); break
    k = 1.7 if was > .85 else .62 if was < .5 else 1
    a, b = a * k, b * k
    if l < .6: a, b = a - .0008, b - .0045
    L, M, S = (l + .3963377774 * a + .2158037573 * b) ** 3, (l - .1055613458 * a - .0638541728 * b) ** 3, (l - .0894841775 * a - 1.291485548 * b) ** 3
    out = 4.0767416621 * L - 3.3077115913 * M + .2309699292 * S, -1.2684380046 * L + 2.6097574011 * M - .3413193965 * S, -.0041960863 * L - .7034186147 * M + 1.707614701 * S
    return tuple(round(255 * (12.92 * x if x <= .0031308 else 1.055 * x ** (1 / 2.4) - .055)) for x in (min(max(v, 0), 1) for v in out))

HEX = re.compile(r'#([0-9a-fA-F]{6}|[0-9a-fA-F]{3})\b')
def parse(h): h = h.lstrip('#'); h = ''.join(x * 2 for x in h) if len(h) == 3 else h; return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))
def flat(m): return '#%02x%02x%02x' % dusk(parse(m[0]))
def light(h): l, a, b = lab(parse(h)); return l > .7 and math.hypot(a, b) < .15

def gradient(m):
    colors = [x[0] for x in HEX.finditer(m[0])]
    if not colors or not all(map(light, colors)): return m[0]
    new = ['#%02x%02x%02x' % dusk(parse(c)) for c in colors]
    if 'to right, #f' not in m[0] or len(set(colors)) == len(colors): new.reverse()
    new = iter(new)
    return HEX.sub(lambda _: next(new), m[0])

def border(m):
    l, a, b = lab(parse(m[2]))
    c = math.hypot(a, b)
    return m[1] + ('#0c0d0f' if l < .6 else '#3a3d42') if c < .05 else m[1] + (flat([m[2]]) if l > .7 else m[2])

def turn(line):
    held = []
    def hold(t): held.append(t); return f'@{len(held) - 1}@'
    line = re.sub(r'linear-gradient\((?:[^()]|\([^()]*\))*\)', lambda m: hold(gradient(m)), line)
    line = re.sub(r'(border(?:-[a-z]+)*: (?:[0-9a-z ]*? )?)(#[0-9a-fA-F]{3,6})\b', lambda m: hold(border(m)), line)
    line = re.sub(r'inset ([^,;]*?)(#[0-9a-fA-F]{3,6}|rgba\(255, 255, 255, [.0-9]+\))', lambda m: hold('inset ' + m[1] + ('rgba(255, 255, 255, .07)' if m[2][0] != '#' or light(m[2]) and math.hypot(*lab(parse(m[2]))[1:]) < .06 else m[2])), line)
    line = re.sub(r'(?<![-\w])color: (#fff(?:fff)?)\b', lambda m: 'color: ' + hold(m[1]), line)
    line = HEX.sub(flat, line)
    while re.search(r'@\d+@', line): line = re.sub(r'@(\d+)@', lambda m: held[int(m[1])], line)
    return line

gtk = root / 'themes/Heptane/gtk-3.0/gtk.css'
dark = []
for l in gtk.read_text().splitlines():
    if 'button.close' in l or 'titlebutton' in l or l.startswith(('headerbar', 'progressbar progress', '@import')): dark.append(l.replace('Adwaita/gtk-contained.css', 'Adwaita/gtk-contained-dark.css')); continue
    dark.append(turn(l).replace(flat(['#3399ff']), '#2a6cb0').replace('selected_fg_color ' + flat(['#ffffff']), 'selected_fg_color #ffffff'))
dark.append('.view:selected, treeview.view:selected, textview text selection, entry selection, label selection { color: #ffffff; }')
to = root / 'themes/Heptane-Dark/gtk-3.0'
to.mkdir(parents=True, exist_ok=True)
(to / 'gtk.css').write_text('\n'.join(dark) + '\n')
(to.parent / 'index.theme').write_text((gtk.parent.parent / 'index.theme').read_text().replace('Heptane', 'Heptane-Dark'))

fox = root / 'heptane/firefox/chrome.css'
glass = ('#TabsToolbar', '#tabs-newtab', '.tab-label {', '#back-button', '#forward-button', '.tab-close-button', '.tabbrowser-tab:not', '--line', '@', '  margin: 1px 0 1px', '  box-shadow: inset 0 1px rgba', '  background: linear-gradient(rgba', '  border: 1px solid rgba', '  color: #000 !important; background: none')
out = [l if l.lstrip().startswith(':root') and any(g in l for g in glass) and 'nav-bar, #Personal' not in l or l.startswith(tuple(g for g in glass if g[0] in ' @')) or 'toolbox-text-color' in l or '#a9c8ea' in l else turn(l).replace('rgba(255, 255, 255, .86)', 'rgba(26, 28, 32, .9)') for l in fox.read_text().splitlines()]
text = '\n'.join(out) + '''
@-moz-document url("chrome://browser/content/browser.xhtml") {
:root:not([lwtheme]) .tabbrowser-tab[selected] .tab-label { color: #eeeff1 !important; }
:root:not([lwtheme]) .tabbrowser-tab[selected] .tab-close-button:not(:hover) { filter: invert(1); }
:root:not([lwtheme]) #nav-bar :is(#back-button, #forward-button)[disabled] > .toolbarbutton-icon { opacity: .35 !important; background: linear-gradient(#5b6b7c, #3d4a58 50%, #2c3743 51%, #3f4e5d) !important; box-shadow: inset 0 0 0 1px rgba(255, 255, 255, .25) !important; }
:root:not([lwtheme]) #main-menubar > menu:is([_moz-menuactive], [open]) { background: linear-gradient(rgba(255, 255, 255, .16), rgba(195, 215, 240, .10)) !important; }
:root:not([lwtheme]) panelview .subviewbutton-nav::after { filter: invert(1) !important; }
}
xul|menupopup > xul|menu::after { filter: invert(1) !important; }
xul|checkbox[checked] > .checkbox-check { filter: brightness(1.6) !important; }
xul|menupopup > xul|menuitem[checked="true"]:is([type="checkbox"], [type="radio"]) > .menu-icon { filter: brightness(2) !important; }
'''
(fox.parent / 'chrome-dark.css').write_text(text)
(fox.parent / 'scroll-dark.css').write_text(turn((fox.parent / 'scroll.css').read_text()))
