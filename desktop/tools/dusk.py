#!/usr/bin/env python3
"""dusk.py: makes the dark style sheets for GTK programs and Firefox from the light ones, with the colors of look::dusk"""
import re, math, pathlib
root = pathlib.Path(__file__).resolve().parents[2] / 'system/usr/share'
curve = [(0, .93), (.35, .82), (.55, .7), (.7, .5), (.8, .375), (.9, .265), (.955, .21), (1, .165)]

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
    return m[1] + ('#060708' if l < .6 else '#2c2f33') if c < .05 else m[1] + (flat([m[2]]) if l > .7 else m[2])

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

def glassy(line):
    """a line drawn over glass: weaker shine, white text"""
    if 'text-shadow' in line: line = re.sub(r'rgba\(255, 255, 255, ([.0-9]+)\)', r'rgba(0, 0, 0, \1)', line)
    def weak(m): return m[0] if min(map(int, (m[1], m[2], m[3]))) < 190 else f'rgba({m[1]}, {m[2]}, {m[3]}, {float(m[4]) * .28:.3f})'
    line = re.sub(r'rgba\((\d+), (\d+), (\d+), ([.0-9]+)\)', weak, line).replace('rgba(20, 40, 70,', 'rgba(0, 0, 0,')
    return re.sub(r'(?<![-\w])color: #0{3,6}\b', 'color: #f0f2f5', line).replace('toolbox-text-color: #000', 'toolbox-text-color: #f0f2f5').replace('text-color-inactive: #000', 'text-color-inactive: #9a9fa7')

gtk = root / 'themes/Heptane/gtk-3.0/gtk.css'
dark = []
for l in gtk.read_text().splitlines():
    if 'button.close' in l or l.startswith(('progressbar progress', '@import')): dark.append(l.replace('Adwaita/gtk-contained.css', 'Adwaita/gtk-contained-dark.css')); continue
    if 'titlebutton' in l: dark.append(glassy(l)); continue
    if l.startswith('headerbar'): l = l.replace('#d9e9f9, #c3d9ef 40%, #b4cfea', '#eaf1f8, #dbe7f3 40%, #d3e1ef')
    dark.append(turn(l).replace(flat(['#3399ff']), '#2a6cb0').replace('selected_fg_color ' + flat(['#ffffff']), 'selected_fg_color #ffffff'))
dark.append('.view:selected, treeview.view:selected, textview text selection, entry selection, label selection { color: #ffffff; }')
to = root / 'themes/Heptane-Dark/gtk-3.0'
to.mkdir(parents=True, exist_ok=True)
(to / 'gtk.css').write_text('\n'.join(dark) + '\n')
(to.parent / 'index.theme').write_text((gtk.parent.parent / 'index.theme').read_text().replace('Heptane', 'Heptane-Dark'))

fox = root / 'heptane/firefox/chrome.css'
glass = ('#TabsToolbar', '#tabs-newtab', '.tab-label {', '#back-button', '#forward-button', '.tab-close-button', '.tabbrowser-tab:not', '--line', '@', '  margin: 1px 0 1px', '  box-shadow: inset 0 1px rgba', '  background: linear-gradient(rgba', '  border: 1px solid rgba', '  color: #000 !important; background: none')
out = [glassy(l) if l.lstrip().startswith(':root') and any(g in l for g in glass) and 'nav-bar, #Personal' not in l or l.startswith(tuple(g for g in glass if g[0] in ' @')) or 'toolbox-text-color' in l or '#a9c8ea' in l else turn(l).replace('rgba(255, 255, 255, .86)', 'rgba(12, 13, 16, .9)') for l in fox.read_text().splitlines()]
text = '\n'.join(out) + '''
@-moz-document url("chrome://browser/content/browser.xhtml") {
:root:not([lwtheme]) .tab-close-button:not(:hover) { filter: invert(1); }
:root:not([lwtheme]) :is(#tabs-newtab-button, #TabsToolbar-customization-target > #new-tab-button) > .toolbarbutton-icon { filter: brightness(1.6); }
:root:not([lwtheme]) .tabbrowser-tab[selected] .tab-label { color: #eeeff1 !important; }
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
