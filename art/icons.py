import math, os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

OUT = sys.argv[1]
SIZES = (16, 20, 24, 32, 40, 48, 64, 96, 128, 256)
n = 0
defs = []


def uid():
    global n
    n += 1
    return f'g{n}'


def stops(s):
    return ''.join(f'<stop offset="{o}" stop-color="{c[:7]}" stop-opacity="{int(c[7:9], 16) / 255 if len(c) > 7 else 1:.3f}"/>' for o, c in s)


def lin(x1, y1, x2, y2, *s):
    i = uid()
    defs.append(f'<linearGradient id="{i}" gradientUnits="userSpaceOnUse" x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}">{stops(s)}</linearGradient>')
    return f'url(#{i})'


def rad(cx, cy, r, *s, fx=None, fy=None, sy=1):
    i = uid()
    f = f' fx="{fx}" fy="{fy}"' if fx is not None else ''
    t = f' gradientTransform="translate(0 {cy * (1 - sy)}) scale(1 {sy})"' if sy != 1 else ''
    defs.append(f'<radialGradient id="{i}" gradientUnits="userSpaceOnUse" cx="{cx}" cy="{cy}" r="{r}"{f}{t}>{stops(s)}</radialGradient>')
    return f'url(#{i})'


def soft(r):
    i = uid()
    defs.append(f'<filter id="{i}" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="{r}"/></filter>')
    return f'url(#{i})'


def clip(d):
    i = uid()
    defs.append(f'<clipPath id="{i}"><path d="{d}"/></clipPath>')
    return f'url(#{i})'


def path(d, fill='none', line=None, w=2, **k):
    e = ''.join(f' {a.replace("_", "-")}="{b}"' for a, b in k.items())
    s = f' stroke="{line}" stroke-width="{w}" stroke-linejoin="round"' if line else ''
    return f'<path d="{d}" fill="{fill}"{s}{e}/>'


def poly(pts, fill, line=None, w=2, **k):
    return path('M' + ' L'.join(f'{x},{y}' for x, y in pts) + ' Z', fill, line, w, **k)


def oval(cx, cy, rx, ry, fill, line=None, w=2, **k):
    return path(f'M{cx - rx},{cy} a{rx},{ry} 0 1 0 {2 * rx},0 a{rx},{ry} 0 1 0 {-2 * rx},0 Z', fill, line, w, **k)


def rr(x, y, w, h, r):
    return f'M{x + r},{y} h{w - 2 * r} a{r},{r} 0 0 1 {r},{r} v{h - 2 * r} a{r},{r} 0 0 1 {-r},{r} h{-(w - 2 * r)} a{r},{r} 0 0 1 {-r},{-r} v{-(h - 2 * r)} a{r},{r} 0 0 1 {r},{-r} Z'


def box(x, y, w, h, r, fill, line=None, lw=2, **k):
    return path(rr(x, y, w, h, r), fill, line, lw, **k)


def shade(cx, cy, rx, ry, a=.45):
    return oval(cx, cy, rx, ry, rad(cx, cy, rx, (0, '#000000%02x' % int(a * 255)), (1, '#00000000'), sy=ry / rx))


def g(body, t='', **k):
    e = ''.join(f' {a.replace("_", "-")}="{b}"' for a, b in k.items())
    return f'<g transform="{t}"{e}>{body}</g>'


def at(body, x, y, s):
    return g(body, f'translate({x} {y}) scale({s})')


def diamond(cx, cy, s, hi, lo, edge):
    r = f'rotate(45 {cx} {cy})'
    b = rr(cx - s, cy - s, 2 * s, 2 * s, s * .34)
    c = clip(b)
    o = path(b, lin(cx - s, cy - s, cx + s, cy + s, (0, hi), (1, lo)), edge, s * .10, transform=r)
    return o + g(g(oval(cx, cy - s * 1.05, s * 1.7, s * 1.1, lin(0, cy - s * 2, 0, cy + s * .1, (0, '#ffffffb0'), (1, '#ffffff28'))), ''), '', clip_path='none') if False else o + path(f'M{cx - s * 1.1},{cy + s * .02} Q{cx},{cy - s * .42} {cx + s * 1.1},{cy + s * .02} L{cx},{cy - s * 1.12} Z', lin(0, cy - s * 1.2, 0, cy, (0, '#ffffffa8'), (1, '#ffffff22')))


def mark(cx, cy, r):
    d, s = r * .52, r * .325
    return (diamond(cx, cy - d, s, '#ffa471', '#e23c18', '#ffcfae') + diamond(cx + d, cy, s, '#c8ef80', '#54a214', '#e2fbbd')
            + diamond(cx, cy + d, s, '#ffe788', '#f0a206', '#fff3ba') + diamond(cx - d, cy, s, '#86cdfa', '#1a70c4', '#c8e9ff'))


# --- folder family

def folder(front='', paper=True, tint=None, back=''):
    a, b, c, e = tint or ('#fff6cd', '#fbe190', '#eab94c', '#a87920')
    s = shade(140, 236, 104, 15, .42)
    s += path('M58,44 L58,212 Q58,220 66,220 L200,226 Q208,226 208,218 L208,50 Q208,43 201,42 L160,36 L150,24 Q148,21 144,21 L104,24 Q100,24 98,28 L92,36 L66,37 Q58,37 58,44 Z', lin(60, 20, 206, 226, (0, '#f7dc92'), (.5, '#e2b654'), (1, '#c08a2c')), '#94691b', 2.4)
    if paper:
        s += poly([(72, 46), (197, 54), (197, 214), (72, 210)], lin(72, 0, 197, 0, (0, '#d8dde2'), (.3, '#ffffff'), (1, '#e9edf0')), '#9aa3ab', 1.6)
        s += poly([(66, 52), (190, 63), (190, 220), (66, 212)], lin(66, 0, 190, 0, (0, '#dfe4e8'), (.4, '#ffffff'), (1, '#f2f5f7')), '#a7b0b7', 1.6)
    s += back
    f = 'M48,62 Q48,54 56,55 L170,76 Q178,78 178,86 L178,236 Q178,245 169,243 L56,224 Q48,222 48,214 Z'
    s += path(f, lin(50, 56, 176, 244, (0, a), (.42, b), (1, c)), e, 2.6)
    s += path('M52,64 Q52,59 57,60 L168,80 Q174,81 174,88 L174,234 Q174,240 168,239 L57,220 Q52,219 52,213 Z', 'none', '#ffffffb8', 2.4)
    s += path('M53,62 L173,84 L173,120 Q110,128 53,176 Z', lin(0, 60, 0, 176, (0, '#ffffff8c'), (1, '#ffffff10')))
    return s + front


def sheet(x, y, w, h, body='', fold=22, r=2):
    d = f'M{x},{y} L{x + w - fold},{y} L{x + w},{y + fold} L{x + w},{y + h} L{x},{y + h} Z'
    s = path(d, '#00000055', None, transform='translate(3 4)', filter=soft(3))
    s += path(d, lin(x, y, x + w, y + h, (0, '#ffffff'), (.6, '#fbfcfd'), (1, '#dfe6ec')), '#8d99a5', 2)
    s += path(f'M{x + w - fold},{y} L{x + w - fold},{y + fold} L{x + w},{y + fold} Z', lin(x + w - fold, y + fold, x + w - fold / 2, y + fold / 2, (0, '#c9d3db'), (1, '#f7fafc')), '#8d99a5', 1.6)
    return s + body


def lines(x, y, w, k, gap, c='#7b9cc0', h=4):
    return ''.join(box(x, y + i * gap, w * (.62 if i == k - 1 else 1), h, h / 2, c) for i in range(k))


def note(c1='#7fd0ff', c2='#0f62b8'):
    return path('M150,214 a24,18 -18 1 1 -6,-22 V112 L222,94 V194 a24,18 -18 1 1 -14,-20 V126 L158,138 V206 Z', lin(120, 90, 226, 226, (0, c1), (1, c2)), '#0a417e', 3) + path('M148,114 L218,98 V112 L148,128 Z', '#ffffff70')


def photo(x=104, y=120, w=130, h=100):
    s = box(x + 3, y + 5, w, h, 3, '#00000066', filter=soft(4)) + box(x, y, w, h, 2, '#ffffff', '#8a97a3', 2)
    i, j, k, m = x + 8, y + 8, w - 16, h - 16
    s += box(i, j, k, m, 0, lin(0, j, 0, j + m, (0, '#3f94dc'), (.62, '#cdeaf8'), (.63, '#7cb95a'), (1, '#3d7f2a')))
    s += oval(i + k * .76, j + m * .24, m * .13, m * .13, '#fff6bc')
    return s + path(f'M{i},{j + m * .72} L{i + k * .3},{j + m * .32} L{i + k * .5},{j + m * .58} L{i + k * .66},{j + m * .42} L{i + k},{j + m * .74} L{i + k},{j + m} L{i},{j + m} Z', lin(0, j + m * .3, 0, j + m, (0, '#5d8f6a'), (1, '#2f6a2c')))


def film():
    s = box(103, 113, 132, 116, 6, '#00000066', filter=soft(4)) + box(100, 108, 132, 116, 6, lin(0, 108, 0, 224, (0, '#5a6470'), (.5, '#2a3038'), (1, '#14181d')), '#0c0f13', 2)
    for y in range(116, 216, 18):
        s += box(106, y, 11, 10, 2, '#e8eef4') + box(215, y, 11, 10, 2, '#e8eef4')
    s += box(123, 116, 86, 46, 2, lin(0, 116, 0, 162, (0, '#58a8e8'), (1, '#c8e8f8'))) + box(123, 169, 86, 46, 2, lin(0, 169, 0, 215, (0, '#f0a040'), (1, '#fbe0a0')))
    return s + path('M123,150 L150,130 L172,148 L188,138 L209,152 V162 H123 Z', '#3f7f38') + path('M123,206 L148,186 L170,204 L190,192 L209,206 V215 H123 Z', '#8a4a18')


def arrow_down(c1='#8fdcff', c2='#1470c8', line='#0b4a8c'):
    d = 'M150,112 H194 V164 H222 L172,222 L122,164 H150 Z'
    return path(d, '#00000060', transform='translate(3 5)', filter=soft(4)) + path(d, lin(0, 112, 0, 222, (0, c1), (1, c2)), line, 3) + path('M154,116 H190 V160 H182 Q160,150 154,160 Z', '#ffffff66')


def star(cx=172, cy=166, r=62, c1='#fff3a0', c2='#f2a516', line='#b06c08'):
    p = []
    for i in range(10):
        a, q = -math.pi / 2 + i * math.pi / 5, r if i % 2 == 0 else r * .44
        p.append((round(cx + q * math.cos(a), 1), round(cy + q * math.sin(a), 1)))
    return poly(p, '#00000060', transform='translate(3 5)', filter=soft(4)) + poly(p, lin(0, cy - r, 0, cy + r, (0, c1), (1, c2)), line, 3.4)


def person(cx=172, cy=170, s=1.0, c1='#9ad7ff', c2='#1c66b4'):
    b = path('M118,232 Q118,176 172,174 Q226,176 226,232 Q172,246 118,232 Z', lin(0, 174, 0, 236, (0, c1), (1, c2)), '#12406f', 3)
    b += oval(172, 142, 32, 36, rad(162, 128, 56, (0, '#fff0dc'), (.6, '#f2c090'), (1, '#c98748')), '#8a5524', 2.6)
    b += path('M140,140 Q138,100 172,100 Q206,100 204,140 Q198,120 178,122 Q152,126 140,140 Z', lin(0, 100, 0, 140, (0, '#9a6634'), (1, '#5b3514')))
    return at(b, cx - 172 * s, cy - 170 * s, s)


def monitor(screen=None, x=26, y=36, w=204, h=142, foot=True):
    s = ''
    if foot:
        s += shade(128, 226, 84, 13, .5)
        s += path(f'M112,{y + h - 4} L144,{y + h - 4} L150,218 L106,218 Z', lin(106, 0, 150, 0, (0, '#6f7984'), (.45, '#e6ebf0'), (1, '#69737e')), '#444d57', 2)
        s += path('M70,222 Q70,212 86,211 L170,211 Q186,212 186,222 Q186,228 176,228 L80,228 Q70,228 70,222 Z', lin(0, 210, 0, 229, (0, '#fafcfd'), (.5, '#c3ccd4'), (1, '#87929d')), '#4d5762', 2)
    s += box(x, y, w, h, 9, lin(0, y, 0, y + h, (0, '#5d6772'), (.08, '#2b323a'), (.9, '#12161b'), (1, '#3b444e')), '#0b0e12', 2.4)
    s += path(rr(x + 2.4, y + 2.4, w - 4.8, h - 4.8, 7), 'none', '#ffffff50', 1.6)
    i, j, k, m = x + 11, y + 11, w - 22, h - 24
    s += box(i, j, k, m, 2, screen or lin(i, j, i + k, j + m, (0, '#0f4f9c'), (.45, '#2b8fd8'), (.75, '#7fd3f4'), (1, '#2a86c8')), '#06080a', 1.6)
    if not screen:
        c = clip(rr(i, j, k, m, 2))
        s += g(path(f'M{i},{j + m * .82} Q{i + k * .4},{j + m * .30} {i + k},{j + m * .52} V{j + m * .62} Q{i + k * .4},{j + m * .46} {i},{j + m} Z', '#ffffff55')
               + path(f'M{i},{j + m * .60} Q{i + k * .45},{j + m * .98} {i + k},{j + m * .72} V{j + m} H{i} Z', '#0a3f8450'), '', clip_path=c)
    s += path(f'M{i},{j} H{i + k} V{j + m * .16} Q{i + k * .5},{j + m * .42} {i},{j + m * .62} Z', lin(0, j, 0, j + m * .6, (0, '#ffffff70'), (1, '#ffffff0c')))
    return s + oval(x + w - 16, y + h - 7, 2.6, 2.6, '#7dff9a')


def globe(cx, cy, r):
    s = oval(cx + 3, cy + 5, r, r, '#00000066', filter=soft(4))
    s += oval(cx, cy, r, r, rad(cx - r * .3, cy - r * .4, r * 1.5, (0, '#d6f3ff'), (.35, '#5cb8f0'), (.8, '#1560b0'), (1, '#0b3f82')), '#0a3566', 2.4)
    k = clip(f'M{cx - r},{cy} a{r},{r} 0 1 0 {2 * r},0 a{r},{r} 0 1 0 {-2 * r},0 Z')
    land = f'M{cx - r * .9},{cy - r * .3} q{r * .3},{-r * .6} {r * .8},{-r * .55} q{r * .1},{r * .3} {-r * .15},{r * .5} q{-r * .1},{r * .3} {-r * .35},{r * .35} q{-r * .1},{r * .3} {-r * .25},{0} Z M{cx + r * .1},{cy - r * .1} q{r * .5},{-r * .35} {r * .85},{0} q{r * .1},{r * .6} {-r * .4},{r * .85} q{-r * .2},{-r * .1} {-r * .15},{-r * .4} q{-r * .35},{-r * .1} {-r * .3},{-r * .45} Z M{cx - r * .55},{cy + r * .35} q{r * .4},{-r * .1} {r * .45},{r * .15} q{-r * .05},{r * .35} {-r * .25},{r * .45} q{-r * .25},{-r * .25} {-r * .2},{-r * .6} Z'
    s += g(path(land, lin(0, cy - r, 0, cy + r, (0, '#b6ea7c'), (1, '#4a9a2c')), '#2c6e1c', 1.4), '', clip_path=k)
    return s + oval(cx, cy - r * .42, r * .78, r * .48, lin(0, cy - r, 0, cy, (0, '#ffffffc0'), (1, '#ffffff08')))


def bin_(full):
    s = shade(128, 232, 70, 13, .5)
    if full:
        for x, y, r, k in [(104, 58, 28, -14), (150, 52, 32, 10), (128, 40, 28, 26), (92, 46, 18, 8), (170, 62, 20, -20)]:
            q = [(x - r, y - r * .2), (x - r * .55, y - r * .8), (x - r * .05, y - r * .62), (x + r * .5, y - r), (x + r, y - r * .1), (x + r * .7, y + r * .7), (x - r * .1, y + r), (x - r * .8, y + r * .7)]
            s += poly(q, lin(x - r, y - r, x + r, y + r, (0, '#ffffff'), (.6, '#e9eef2'), (1, '#b7c2cb')), '#8b98a4', 1.8, transform=f'rotate({k} {x} {y})')
            s += path(f'M{x - r * .5},{y - r * .7} L{x},{y + r * .1} L{x + r * .5},{y - r * .8} M{x},{y + r * .1} L{x - r * .3},{y + r * .8} M{x},{y + r * .1} L{x + r * .8},{y + r * .4}', 'none', '#a4b0bb', 1.6)
    body = 'M56,64 L74,214 Q76,232 128,232 Q180,232 182,214 L200,64 Q190,84 128,84 Q66,84 56,64 Z'
    s += oval(128, 64, 72, 20, lin(0, 44, 0, 84, (0, '#5b6e80b0'), (1, '#c8d8e460')) if not full else '#8fa3b440', None)
    s += path(body, lin(56, 0, 200, 0, (0, '#a8bccce0'), (.16, '#f4fafee6'), (.34, '#b9cbd8c0'), (.66, '#d6e4eec4'), (.86, '#ffffffe0'), (1, '#8ea3b4e0')), '#5f7283', 2.6)
    s += path('M80,92 L94,218 M110,97 L116,224 M146,97 L140,224 M176,92 L162,218', 'none', '#ffffff66', 3)
    tri = ''
    for a in (0, 120, 240):
        tri += g(path('M108,128 L120,107 Q128,95 136,107 L149,129 L160,122 L151,154 L120,146 L131,140 L128,133 L120,146 Z' if False else 'M106,133 L119,110 Q128,97 137,110 L147,127 L158,121 L148,150 L118,143 L130,137 L128,131 L121,143 Z', lin(0, 98, 0, 152, (0, '#7ad0f8'), (1, '#1567b4')), '#0d4a86', 1.8), f'rotate({a} 128 158)')
    s += g(tri, 'translate(12.8 15.8) scale(.9)')
    s += path('M56,64 a72,20 0 0 1 144,0 a72,20 0 0 1 -144,0 Z M64,64 a64,14 0 0 0 128,0 a64,14 0 0 0 -128,0 Z', lin(56, 0, 200, 0, (0, '#8fa2b2'), (.25, '#ffffff'), (.6, '#b8c8d4'), (1, '#7a8d9e')), '#5a6c7c', 1.8, fill_rule='evenodd')
    return s


def drive(front='', top='', led='#6dff62'):
    s = shade(128, 206, 112, 18, .5)
    s += poly([(24, 122), (52, 66), (204, 66), (232, 122)], lin(0, 66, 0, 122, (0, '#fbfcfd'), (1, '#c4ccd4')), '#6a747e', 2.2)
    s += top
    s += path('M24,122 H232 V186 Q232,196 222,196 H34 Q24,196 24,186 Z', lin(0, 122, 0, 196, (0, '#e4e9ed'), (.12, '#b4bdc6'), (.8, '#838e99'), (1, '#6a7580')), '#48515a', 2.2)
    s += box(27, 124.5, 202, 3, 1, '#ffffffc8')
    s += oval(204, 172, 7, 7, rad(202, 169, 9, (0, '#ffffff'), (.4, led), (1, '#1d8a1c')), '#2c5a2c', 1.6)
    return s + front


def shield(quads, badge=''):
    d = 'M128,18 Q174,46 222,46 Q226,170 128,240 Q30,170 34,46 Q82,46 128,18 Z'
    k = clip(d)
    a, b = quads
    s = path(d, '#00000070', transform='translate(3 6)', filter=soft(5))
    s += g(box(0, 0, 128, 128, 0, lin(30, 18, 128, 128, (0, a[0]), (1, a[1]))) + box(128, 0, 128, 128, 0, lin(128, 18, 226, 128, (0, b[0]), (1, b[1])))
           + box(0, 128, 128, 128, 0, lin(30, 128, 128, 240, (0, b[0]), (1, b[1]))) + box(128, 128, 128, 128, 0, lin(128, 128, 226, 240, (0, a[0]), (1, a[1])))
           + path('M20,20 H240 V96 Q128,120 20,176 Z', lin(0, 20, 0, 170, (0, '#ffffff90'), (1, '#ffffff10'))), '', clip_path=k)
    s += path(d, 'none', '#ffffff', 9) + path('M128,12 Q176,40 228,40 Q232,174 128,247 Q24,174 28,40 Q80,40 128,12 Z', 'none', '#5b6670', 3.4)
    return s + badge


def disc(c1, c2, c3, line, body):
    s = oval(131, 135, 104, 104, '#00000066', filter=soft(6))
    s += oval(128, 128, 106, 106, lin(0, 22, 0, 234, (0, '#ffffff'), (1, '#c9d1d8')), '#7a858f', 3)
    s += oval(128, 128, 94, 94, rad(128, 190, 150, (0, c1), (.6, c2), (1, c3)), line, 2)
    return s + body + path('M40,118 a88,84 0 0 1 176,0 Q128,150 40,118 Z', lin(0, 34, 0, 134, (0, '#ffffffb8'), (1, '#ffffff18')))


def text(t, x, y, size, fill, weight=700, anchor='middle', font='Selawik'):
    return f'<text x="{x}" y="{y}" font-family="{font}" font-size="{size}" font-weight="{weight}" text-anchor="{anchor}" fill="{fill}">{t}</text>'


def window(x, y, w, h, body='', bar=('#a9d4f5', '#4c94d4')):
    s = box(x + 3, y + 6, w, h, 8, '#00000066', filter=soft(5))
    s += box(x, y, w, h, 8, lin(0, y, 0, y + h, (0, bar[0]), (.12, bar[1]), (1, '#7fb4e0')), '#1f4f7c', 2.6)
    s += path(rr(x + 2.6, y + 2.6, w - 5.2, h - 5.2, 6), 'none', '#ffffff90', 1.8)
    s += box(x + 10, y + 30, w - 20, h - 40, 1, '#ffffff', '#2c5c88', 1.8)
    return s + box(x + w - 40, y + 6, 30, 14, 3, lin(0, y + 6, 0, y + 20, (0, '#f0a08c'), (1, '#c02c10')), '#5e1608', 1.4) + body


def book(x, h, c1, c2, line):
    s = path(f'M{x},{214 - h} L{x + 34},{206 - h} L{x + 34},206 L{x},214 Z', lin(x, 0, x + 34, 0, (0, c1), (1, c2)), line, 2.2)
    return s + path(f'M{x + 6},{226 - h} l22,-5 v30 l-22,5 Z', '#ffffffd8') + path(f'M{x + 3},{217 - h} l12,-3 V{206} l-12,3 Z', '#ffffff40')


def play(cx, cy, r, c='#ffffff'):
    return path(f'M{cx - r * .42},{cy - r * .62} Q{cx - r * .42},{cy - r * .8} {cx - r * .25},{cy - r * .7} L{cx + r * .72},{cy - r * .1} Q{cx + r * .84},{cy} {cx + r * .72},{cy + r * .1} L{cx - r * .25},{cy + r * .7} Q{cx - r * .42},{cy + r * .8} {cx - r * .42},{cy + r * .62} Z', c, '#00000030', 2)


def gear(cx, cy, r, c1='#f4f7f9', c2='#8b98a5', line='#4a5561', teeth=10):
    p = []
    for i in range(teeth * 4):
        a = 2 * math.pi * (i + .5) / (teeth * 4)
        q = r if i % 4 in (0, 1) else r * .78
        p.append((round(cx + q * math.cos(a), 1), round(cy + q * math.sin(a), 1)))
    return poly(p, lin(cx - r, cy - r, cx + r, cy + r, (0, c1), (1, c2)), line, 2.4) + oval(cx, cy, r * .34, r * .34, '#5d6a77', line, 2.4) + oval(cx, cy, r * .28, r * .28, lin(0, cy - r * .3, 0, cy + r * .3, (0, '#3b4752'), (1, '#8d9aa6')))


def icons():
    d = {}
    F = folder
    d['places/folder'] = F()
    d['places/folder-open'] = F()
    d['places/folder-documents'] = F(sheet(112, 104, 104, 128, lines(126, 134, 74, 6, 15)))
    d['places/folder-text'] = d['places/folder-documents']
    d['places/folder-music'] = F(note())
    d['places/folder-sound'] = d['places/folder-music']
    d['places/folder-pictures'] = F(photo())
    d['places/folder-image'] = d['places/folder-pictures']
    d['places/folder-videos'] = F(film())
    d['places/folder-video'] = d['places/folder-videos']
    d['places/folder-downloads'] = F(arrow_down())
    d['places/folder-download'] = d['places/folder-downloads']
    d['places/folder-favorites'] = F(star())
    d['places/user-bookmarks'] = d['places/folder-favorites']
    d['places/user-home'] = F(person(168, 168, .95))
    d['places/folder-home'] = d['places/user-home']
    d['places/folder-publicshare'] = F(at(person(172, 170, 1), 70, 60, .66) + at(person(172, 170, 1, '#b8f09c', '#3c8c20'), 20, 76, .66))
    d['places/folder-templates'] = F(sheet(112, 104, 104, 128, box(126, 136, 74, 26, 2, '#d8e8f8', '#7b9cc0', 2) + lines(126, 174, 74, 3, 15)))
    d['places/folder-network'] = F(globe(170, 172, 52))
    d['places/folder-remote'] = d['places/folder-network']
    d['places/folder-games'] = F(at(box(20, 80, 216, 110, 50, lin(0, 80, 0, 190, (0, '#f6f8fa'), (1, '#9aa6b2')), '#4c5864', 5) + box(66, 104, 18, 58, 4, '#3b4752') + box(46, 124, 58, 18, 4, '#3b4752') + oval(178, 116, 12, 12, '#e8482c') + oval(200, 140, 12, 12, '#3f94e0'), 100, 112, .56))
    d['places/user-desktop'] = at(monitor(), 0, 0, 1)
    d['places/desktop'] = d['places/user-desktop']
    d['mimetypes/inode-directory'] = d['places/folder']
    zipper = box(104, 66, 20, 172, 2, '#7a828a', '#4b535b', 2, transform='skewY(10) translate(0 -19)')
    zipper += ''.join(poly([(106, 70 + i * 13), (122, 73 + i * 13), (122, 79 + i * 13), (106, 76 + i * 13)], '#e6ebef' if i % 2 else '#b0b9c1') for i in range(11)) + box(103, 212, 22, 26, 5, lin(0, 212, 0, 238, (0, '#ffffff'), (1, '#8f9aa4')), '#4b535b', 2)
    for m in ('application-zip', 'application-x-compressed-tar', 'application-x-tar', 'application-x-7z-compressed', 'application-x-rar', 'application-vnd.rar', 'package-x-archive'):
        d['mimetypes/' + m] = F(zipper)
    for m in ('ark', 'archive-extract'):
        d['apps/' + m] = d['mimetypes/application-zip']

    shelf = shade(128, 228, 104, 14, .45) + book(52, 150, '#8fd4ff', '#2474c4', '#11457c') + book(88, 166, '#ffe08a', '#e0a020', '#8a5a0c') + book(124, 156, '#c4ee8c', '#57a41c', '#2f6210') + book(160, 164, '#ffb088', '#d84c1c', '#7c260a')
    shelf += path('M28,178 L46,170 V196 H210 V170 L228,178 V214 Q228,224 218,224 H38 Q28,224 28,214 Z', lin(0, 168, 0, 224, (0, '#dff3ffc8'), (.3, '#9cd0f4d8'), (1, '#3c84c4f0')), '#1c5488', 2.4) + box(32, 199, 192, 2.4, 1, '#ffffffb0')
    d['places/library'] = shelf

    d['devices/computer'] = monitor()
    d['places/computer'] = d['devices/computer']
    d['devices/video-display'] = monitor()
    d['places/network-workgroup'] = monitor(x=20, y=28, w=184, h=130) .replace('218', '204') + globe(182, 174, 56)
    d['places/network'] = d['places/network-workgroup']
    d['devices/network-workgroup'] = d['places/network-workgroup']
    d['places/user-trash'] = bin_(False)
    d['places/user-trash-full'] = bin_(True)
    d['status/user-trash-full'] = d['places/user-trash-full']
    d['devices/drive-harddisk'] = drive()
    d['devices/drive-harddisk-system'] = drive(top=g(mark(128, 128, 44), 'translate(0 32) scale(1 .48)'))
    eject = path('M56,150 L74,150 L65,138 Z M56,156 H74 V161 H56 Z', '#2f3943')
    d['devices/drive-removable-media'] = drive(front=box(46, 158, 120, 10, 3, '#2b333b', '#161b20', 1.6), led='#ffc04a')
    d['devices/drive-removable-media-usb'] = shade(128, 214, 90, 14, .45) + g(box(56, 84, 118, 92, 14, lin(0, 84, 0, 176, (0, '#7ec4f6'), (.5, '#2a78c4'), (1, '#144e8c')), '#0d355f', 2.6) + box(174, 100, 50, 60, 3, lin(0, 100, 0, 160, (0, '#ffffff'), (.5, '#c4ccd4'), (1, '#8a949e')), '#4a545e', 2.4) + box(194, 112, 14, 12, 1, '#39434d') + box(194, 136, 14, 12, 1, '#39434d') + box(62, 90, 106, 34, 9, '#ffffff66'), 'rotate(-24 128 128)')
    cd = oval(128, 128, 100, 100, lin(40, 40, 216, 216, (0, '#ffffff'), (.25, '#c4ccd8'), (.42, '#f4e8ff'), (.55, '#c8f0ff'), (.7, '#e8ffd8'), (1, '#a4aebb')), '#5f6a75', 2.6) + path('M128,128 L58,56 A100,100 0 0 1 112,29 Z M128,128 L198,200 A100,100 0 0 1 144,227 Z', '#ffffffa0') + oval(128, 128, 34, 34, '#e9eef3c0', '#7c8792', 2) + oval(128, 128, 14, 14, '#3e4852', '#5f6a75', 2)
    d['devices/media-optical'] = shade(128, 230, 84, 12, .4) + cd
    d['devices/drive-optical'] = drive(front=box(46, 146, 140, 12, 3, '#dfe5ea', '#5b6670', 1.8)) + at(cd, 70, 10, .5)
    d['devices/drive-network'] = drive() + globe(176, 84, 44)
    d['devices/network-server'] = monitor(x=20, y=28, w=184, h=130) + at(drive(), 96, 116, .62)

    panel = box(22, 40, 212, 170, 14, '#00000066', filter=soft(6), transform='translate(3 6)') + box(22, 40, 212, 170, 14, lin(0, 40, 0, 210, (0, '#bfe4fb'), (.08, '#5aa8e0'), (.5, '#2a74bc'), (1, '#123f78')), '#0b2d56', 3) + path(rr(26, 44, 204, 162, 11), 'none', '#ffffff80', 2)
    panel += box(38, 56, 180, 138, 5, lin(0, 56, 0, 194, (0, '#ffffff'), (1, '#dbe8f3')), '#0f3a68', 2)
    panel += path('M92,104 L92,68 A36,36 0 1 1 58,116 Z', lin(0, 68, 0, 140, (0, '#7cc8f6'), (1, '#1f6fb8')), '#154f88', 2) + path('M86,98 L50,108 A36,36 0 0 1 86,62 Z', lin(0, 62, 0, 108, (0, '#ffd070'), (1, '#ea8c14')), '#a45c08', 2)
    for i, (k, c) in enumerate([(.3, '#5aa82c'), (.7, '#e04a20'), (.5, '#2a7cc8')]):
        y = 76 + i * 24
        panel += box(144, y, 60, 6, 3, '#aebccb') + box(144 + 60 * k - 6, y - 7, 12, 20, 3, lin(0, y - 7, 0, y + 13, (0, '#ffffff'), (1, c)), '#4a5a6a', 1.8)
    for i, (h, c) in enumerate([(14, '#7cc8f6'), (26, '#5aa82c'), (20, '#ffd070'), (32, '#e8643c'), (24, '#2a7cc8'), (30, '#8a6cd0')]):
        panel += box(56 + i * 25, 186 - h, 17, h, 1, c, '#33475a60', 1.2)
    d['categories/preferences-system'] = panel
    d['apps/preferences-system'] = panel
    d['apps/systemsettings'] = panel

    clipb = path('M28,142 Q28,130 40,130 H216 Q228,130 228,142 V214 Q228,232 210,232 H46 Q28,232 28,214 Z', lin(0, 130, 0, 232, (0, '#d4eefff0'), (.12, '#8ccaf2ee'), (.5, '#3f8fd2f2'), (1, '#1c5ea4')), '#103e70', 2.8)
    clipb += path('M33,142 Q33,135 41,135 H215 Q223,135 223,142 V166 Q128,188 33,178 Z', '#ffffff5c')
    d['apps/heptane-explorer'] = shade(128, 234, 106, 12, .45) + at(folder(tint=('#fff6cd', '#fbe190', '#eab94c', '#a87920')), 34, -8, .92) + clipb
    d['apps/system-file-manager'] = d['apps/heptane-explorer']

    ring = oval(131, 135, 106, 106, '#00000066', filter=soft(6)) + oval(128, 128, 108, 108, lin(0, 20, 0, 236, (0, '#d8f0ff'), (.3, '#6cb8ee'), (1, '#134f92')), '#0c3560', 3) + oval(128, 128, 88, 88, rad(128, 190, 150, (0, '#ffd25e'), (.5, '#f58a1c'), (1, '#c84a06')), '#8c3204', 3)
    ring += play(134, 128, 60) + path('M46,118 a82,80 0 0 1 164,0 Q128,152 46,118 Z', lin(0, 40, 0, 134, (0, '#ffffffb0'), (1, '#ffffff10')))
    d['apps/heptane-player'] = ring
    calc = box(52, 24, 156, 212, 14, '#00000066', filter=soft(6), transform='translate(3 5)') + box(52, 24, 156, 212, 14, lin(0, 24, 0, 236, (0, '#f4f8fb'), (.5, '#c3d0dc'), (1, '#8698a9')), '#46586a', 3) + path(rr(56, 28, 148, 204, 11), 'none', '#ffffffc0', 2) + box(68, 42, 124, 40, 4, lin(0, 42, 0, 82, (0, '#bcd6b4'), (1, '#e9f6df')), '#53684e', 2) + text('128', 184, 74, 34, '#24331f', 400, 'end')
    for r in range(4):
        for c in range(4):
            red = r == 0 and c == 0
            hue = ('#ffb09a', '#d8482a', '#7c2410') if red else ('#a8d6f8', '#3c86c8', '#1c4c7c') if c == 3 else ('#ffffff', '#c8d2dc', '#6a7a8a')
            calc += box(68 + c * 32, 96 + r * 32, 27, 25, 4, lin(0, 96 + r * 32, 0, 121 + r * 32, (0, hue[0]), (1, hue[1])), hue[2], 1.8)
    d['apps/heptane-calc'] = calc
    d['apps/accessories-calculator'] = calc
    pad = shade(128, 238, 80, 10, .4) + box(50, 38, 156, 198, 6, lin(0, 38, 0, 236, (0, '#bfe2f8'), (1, '#4c94cc')), '#1f5a90', 2.6) + box(58, 46, 140, 186, 2, lin(0, 46, 0, 232, (0, '#ffffff'), (1, '#e4edf4')), '#7f94a8', 1.8) + lines(72, 84, 112, 8, 17, '#6f9cc8', 4.5)
    pad += ''.join(path(f'M{66 + i * 15.5},58 V32 q0,-8 6,-8 q6,0 6,8 V42', 'none', '#5a6874', 4.4) + path(f'M{66 + i * 15.5},56 V32 q0,-8 6,-8', 'none', '#e8eef3', 1.8) for i in range(8))
    d['apps/heptane-notepad'] = pad
    d['apps/accessories-text-editor'] = pad
    d['apps/heptane-notes'] = shade(132, 232, 92, 12, .42) + path('M40,34 H218 V182 L172,226 H40 Z', lin(40, 34, 200, 226, (0, '#fffbc4'), (.6, '#fbe974'), (1, '#e8c83c')), '#b0902c', 2.4) + path('M218,182 L172,226 Q180,200 172,184 Q196,190 218,182 Z', lin(172, 184, 200, 212, (0, '#fffde0'), (1, '#d8b830')), '#b0902c', 2) + box(40, 34, 178, 26, 0, '#f0d850') + lines(62, 84, 128, 5, 22, '#9a8030', 5)
    blade = path('M70,40 L140,150 L126,160 L62,56 Z', lin(62, 40, 140, 160, (0, '#ffffff'), (.5, '#cdd6de'), (1, '#8b97a3')), '#4c5864', 2.4) + path('M186,40 L116,150 L130,160 L194,56 Z', lin(194, 40, 116, 160, (0, '#ffffff'), (.5, '#cdd6de'), (1, '#8b97a3')), '#4c5864', 2.4)
    blade += oval(92, 192, 30, 32, 'none', '#7a1408', 20) + oval(92, 192, 30, 32, 'none', '#e84c30', 14) + oval(164, 192, 30, 32, 'none', '#7a1408', 20) + oval(164, 192, 30, 32, 'none', '#e84c30', 14) + oval(128, 146, 6, 6, '#e6ebf0', '#3b4752', 2)
    d['apps/heptane-snip'] = path(rr(30, 30, 196, 130, 6), '#ffffffb0', '#c03020', 5, stroke_dasharray='14 9') + blade
    d['apps/accessories-screenshot'] = d['apps/heptane-snip']
    grid = ''.join(path(f'M36,{86 + i * 22} H220', 'none', '#0f6a28', 1.8) for i in range(6)) + ''.join(path(f'M{52 + i * 28},66 V206', 'none', '#0f6a28', 1.8) for i in range(6))
    d['apps/heptane-taskmgr'] = window(22, 28, 212, 190, box(34, 60, 188, 146, 1, lin(0, 60, 0, 206, (0, '#032c0c'), (1, '#0a4a18'))) + grid + path('M36,176 L64,168 L84,180 L106,120 L126,148 L146,92 L166,136 L186,112 L220,150', 'none', '#7dff6a', 6))
    d['apps/utilities-system-monitor'] = d['apps/heptane-taskmgr']
    term = window(18, 34, 220, 186, box(30, 66, 196, 142, 1, lin(0, 66, 0, 208, (0, '#33383e'), (.3, '#0a0c0e'), (1, '#000000'))) + text('C:\\&gt;_', 44, 116, 40, '#f0f0f0', 400, 'start', 'DejaVu Sans Mono'))
    d['apps/utilities-terminal'] = term
    d['apps/heptane-cmd'] = term
    d['apps/heptane-terminal'] = window(18, 34, 220, 186, box(30, 66, 196, 142, 1, lin(0, 66, 0, 208, (0, '#3f7fce'), (1, '#0d3f86'))) + text('&gt;_', 48, 168, 92, '#ffffff', 700, 'start', 'DejaVu Sans Mono'))
    pal = shade(120, 226, 96, 12, .4) + path('M120,58 C40,58 14,112 20,152 C26,204 82,226 126,220 C150,216 140,196 148,182 C158,166 204,186 214,146 C222,100 188,58 120,58 Z', lin(40, 58, 180, 220, (0, '#fdf0d2'), (.5, '#e8c890'), (1, '#b98a4a')), '#7a5420', 2.6) + ''.join(oval(x, y, 15, 12, rad(x - 4, y - 5, 18, (0, '#ffffff'), (.3, a), (1, b)), b, 1.6) for x, y, a, b in [(62, 118, '#ff7050', '#c42808'), (100, 90, '#ffd84c', '#d89a08'), (148, 92, '#7cd850', '#308810'), (52, 160, '#6cb8f8', '#1458a8'), (86, 192, '#b088e8', '#5c2ca0')])
    pal += g(box(118, 20, 14, 116, 6, lin(118, 0, 132, 0, (0, '#ffd27a'), (.5, '#f0a030'), (1, '#a86008')), '#6e3e04', 2) + box(115, 132, 20, 26, 2, lin(115, 0, 135, 0, (0, '#ffffff'), (.5, '#c8d0d8'), (1, '#78828c')), '#4a545e', 2) + path('M115,158 H135 Q138,184 125,200 Q112,184 115,158 Z', lin(0, 158, 0, 200, (0, '#8a5a30'), (1, '#2a78d0')), '#3a2410', 2), 'rotate(38 125 110) translate(38 -34)')
    d['apps/org.kde.kolourpaint'] = pal
    d['apps/kolourpaint'] = pal
    d['apps/heptane-photos'] = g(photo(44, 60, 150, 116), 'rotate(-9 120 120)') + g(photo(64, 84, 150, 116), 'rotate(6 140 140)')

    blue, gold = ('#8cc8f8', '#1c62b4'), ('#ffe68a', '#eaa80c')
    d['status/security-high'] = shield((blue, gold))
    d['apps/preferences-security'] = d['status/security-high']
    d['status/security-medium'] = shield((('#fff2a0', '#f0b010'), ('#ffe880', '#e8a000')), box(118, 74, 20, 82, 6, '#ffffff', '#6a4a00', 2) + oval(128, 182, 12, 12, '#ffffff', '#6a4a00', 2))
    d['status/security-low'] = shield((('#ff9c88', '#c82010'), ('#ff8c78', '#b81404')), path('M92,90 L164,166 M164,90 L92,166', 'none', '#ffffff', 22, stroke_linecap='round'))
    d['status/dialog-information'] = disc('#7ad4ff', '#2a86d8', '#0c4a98', '#0a3a78', text('i', 128, 186, 170, '#ffffff', 700, font='DejaVu Serif'))
    d['status/dialog-question'] = disc('#7ad4ff', '#2a86d8', '#0c4a98', '#0a3a78', text('?', 128, 186, 164, '#ffffff', 700))
    d['apps/help-browser'] = d['status/dialog-question']
    d['actions/help-contents'] = d['status/dialog-question']
    d['status/dialog-error'] = disc('#ff9a80', '#dc2c14', '#8c0c00', '#6a0800', path('M92,92 L164,164 M164,92 L92,164', 'none', '#ffffff', 26, stroke_linecap='round'))
    tri = 'M128,24 Q136,24 141,33 L238,206 Q246,224 228,226 H28 Q10,224 18,206 L115,33 Q120,24 128,24 Z'
    d['status/dialog-warning'] = path(tri, '#00000066', transform='translate(3 6)', filter=soft(5)) + path(tri, lin(0, 24, 0, 226, (0, '#fff6a8'), (.5, '#ffdc30'), (1, '#f0a804')), '#a06c04', 4) + path('M128,34 L70,140 Q128,150 186,140 Z', '#ffffff70') + path('M112,84 Q112,74 128,74 Q144,74 144,84 L137,160 Q136,168 128,168 Q120,168 119,160 Z', '#2c2408') + oval(128, 192, 13, 13, '#2c2408')
    d['actions/edit-find'] = g(path('M156,156 L224,224', 'none', '#33506e', 34, stroke_linecap='round') + path('M156,156 L222,222', 'none', lin(156, 156, 222, 222, (0, '#e8eff6'), (1, '#8ea6be')), 22, stroke_linecap='round') if False else path('M160,160 L220,220', 'none', '#33506e', 36, stroke_linecap='round') + path('M160,160 L220,220', 'none', '#b4c8dc', 22, stroke_linecap='round') + oval(104, 104, 72, 72, rad(92, 84, 90, (0, '#ffffffe0'), (.6, '#d4ebfbd0'), (1, '#8cc4eec0')), '#33506e', 20) + oval(104, 104, 72, 72, 'none', '#a4bcd4', 9) + path('M60,96 Q66,58 104,54', 'none', '#ffffff', 11, stroke_linecap='round'))
    arc = path('M54,120 A76,76 0 0 1 184,72 L206,50 V122 H134 L158,98 A44,44 0 0 0 88,120 Z', lin(54, 40, 206, 122, (0, '#a8e48c'), (1, '#2f8c1c')), '#1c5c10', 9)
    d['actions/view-refresh'] = arc + g(arc.replace('#1c5c10', '#0f4a86').replace('#a8e48c', '#8cd0f8'), 'rotate(180 128 128)')
    d['actions/go-next'] = path('M34,100 H128 V52 L226,128 L128,204 V156 H34 Z', lin(0, 52, 0, 204, (0, '#b4ec8c'), (.5, '#4cac24'), (1, '#2c7c10')), '#1c5408', 9) + path('M42,108 H136 V68 L210,124 H42 Z', '#ffffff50')
    tile = lambda x, y, w, h: box(x, y, w, h, 6, lin(0, y, 0, y + h, (0, '#e4f4ff'), (1, '#5ca4dc')), '#1f5a90', 9)
    bars = lambda x, y, w: box(x, y, w, 14, 4, '#5a7ea4')
    d['actions/view-list-icons'] = ''.join(tile(30 + i * 104, 30 + j * 104, 92, 92) for i in range(2) for j in range(2))
    d['actions/view-list-details'] = ''.join(tile(26, 34 + j * 68, 46, 46) + bars(88, 50 + j * 68, 60) + bars(162, 50 + j * 68, 70) for j in range(3))
    d['actions/view-list-text'] = ''.join(tile(26 + i * 108, 34 + j * 68, 38, 38) + bars(74 + i * 108, 46 + j * 68, 48) for i in range(2) for j in range(3))
    d['actions/view-list-tree'] = ''.join(tile(26 + (j > 0) * 44, 34 + j * 68, 46, 46) + bars(88 + (j > 0) * 44, 50 + j * 68, 100) for j in range(3))
    d['actions/view-right-close'] = box(22, 40, 212, 176, 10, '#ffffff', '#1f5a90', 12) + box(136, 48, 90, 160, 3, lin(0, 48, 0, 208, (0, '#c4e4fa'), (1, '#4c98d8')))
    d['actions/view-split-left-right'] = box(22, 40, 212, 176, 10, '#ffffff', '#1f5a90', 12) + box(30, 48, 66, 160, 3, lin(0, 48, 0, 208, (0, '#c4e4fa'), (1, '#4c98d8')))
    d['status/flag'] = path('M70,28 V236', 'none', '#3f4a55', 14, stroke_linecap='round') + path('M70,28 V236', 'none', '#e8eef4', 7, stroke_linecap='round') + path('M78,40 Q116,22 146,44 Q176,64 214,44 V140 Q176,162 146,142 Q116,122 78,142 Z', lin(0, 30, 0, 150, (0, '#ffffff'), (1, '#c4d0dc')), '#4a5866', 3)
    d['places/favorites'] = star(128, 134, 104)
    d['places/bookmarks'] = d['places/favorites']
    d['actions/window-pin'] = g(box(104, 40, 48, 26, 5, lin(0, 40, 0, 66, (0, '#ffffff'), (1, '#a8b4c0')), '#4a5866', 4) + path('M112,66 H144 V120 L168,146 H88 L112,120 Z', lin(88, 0, 168, 0, (0, '#ffffff'), (1, '#8c9aa8')), '#4a5866', 4) + path('M128,146 V224', 'none', '#4a5866', 9, stroke_linecap='round'), 'rotate(40 128 128)')
    d['actions/window-unpin'] = d['actions/window-pin'] + path('M156,156 L228,228 M228,156 L156,228', 'none', '#7a1408', 30, stroke_linecap='round') + path('M156,156 L228,228 M228,156 L156,228', 'none', '#e8402a', 20, stroke_linecap='round')
    app = window(26, 40, 204, 176, box(52, 88, 64, 52, 2, lin(0, 88, 0, 140, (0, '#8cc8f8'), (1, '#1c62b4')), '#144a88', 2) + lines(130, 92, 70, 4, 14, '#8ca4bc', 5) + lines(52, 156, 148, 3, 14, '#8ca4bc', 5))
    d['mimetypes/application-x-executable'] = app
    d['mimetypes/application-x-desktop'] = app
    d['mimetypes/application-x-ms-dos-executable'] = app
    d['mimetypes/application-vnd.microsoft.portable-executable'] = app
    d['mimetypes/text-x-generic'] = shade(128, 236, 80, 10, .35) + sheet(54, 22, 148, 210, lines(74, 70, 108, 8, 19, '#6f9cc8', 5), 38)
    d['mimetypes/text-plain'] = d['mimetypes/text-x-generic']
    d['mimetypes/unknown'] = shade(128, 236, 80, 10, .35) + sheet(54, 22, 148, 210, '', 38)
    d['mimetypes/application-octet-stream'] = d['mimetypes/unknown']
    carton = shade(128, 230, 100, 14, .45) + poly([(28, 92), (128, 122), (128, 234), (28, 198)], lin(28, 92, 128, 234, (0, '#e8bc7c'), (1, '#b07c38')), '#6e4a18', 2.6) + poly([(228, 92), (128, 122), (128, 234), (228, 198)], lin(128, 122, 228, 200, (0, '#cf9a54'), (1, '#8e5e24')), '#6e4a18', 2.6) + poly([(28, 92), (128, 60), (228, 92), (128, 122)], lin(28, 60, 228, 122, (0, '#fbe0b0'), (1, '#d8a860')), '#6e4a18', 2.6)
    d['mimetypes/package-x-generic'] = carton + poly([(66, 80), (86, 73), (186, 104), (166, 111)], '#ffffff70') + at(cd, 104, -6, .56)
    for m in ('application-vnd.debian.binary-package', 'application-x-deb'):
        d['mimetypes/' + m] = d['mimetypes/package-x-generic']
    d['apps/heptane-setup'] = d['mimetypes/package-x-generic']
    d['apps/system-software-update'] = shield((blue, gold)).replace('scale', 'scale') + at(oval(128, 128, 104, 104, lin(0, 24, 0, 232, (0, '#c8f09c'), (1, '#3c8c18')), '#245c0c', 6) + path('M128,60 L190,128 H152 V196 H104 V128 H66 Z', '#ffffff', '#2c6a10', 5), 120, 120, .52)
    d['apps/preferences-desktop-theme'] = monitor() + g(''.join(box(140 + i * 9, 150 - i * 3, 34, 84, 3, c, '#ffffff', 2.4, transform=f'rotate({-16 + i * 17} 157 226)') for i, c in enumerate(['#e8502c', '#f0b01c', '#68b428', '#2c80cc'])))
    d['apps/preferences-desktop-wallpaper'] = at(monitor(lin(0, 47, 0, 165, (0, '#3f94dc'), (.6, '#cdeaf8'), (.61, '#7cb95a'), (1, '#3d7f2a'))), 0, 0, 1)
    d['actions/system-run'] = window(44, 48, 190, 158, lines(66, 100, 140, 4, 22, '#8ca4bc', 7)) + path('M8,96 H40 M0,128 H36 M10,160 H40', 'none', '#3c86c8', 9, stroke_linecap='round')
    d['categories/applications-games'] = at(d['places/folder-games'], 0, 0, 1)
    d['apps/preferences-system-time'] = shade(128, 236, 80, 10, .4) + oval(128, 126, 104, 104, lin(0, 22, 0, 230, (0, '#ffffff'), (1, '#8a98a6')), '#4a5866', 3) + oval(128, 126, 88, 88, rad(118, 100, 130, (0, '#ffffff'), (.7, '#eef4f9'), (1, '#b8c8d8')), '#6a7a8a', 2) + ''.join(path('M128,46 V58', 'none', '#33475a', 5, transform=f'rotate({i * 30} 128 126)') for i in range(12)) + path('M128,126 L128,66', 'none', '#22364a', 8, stroke_linecap='round') + path('M128,126 L170,146', 'none', '#22364a', 10, stroke_linecap='round') + oval(128, 126, 8, 8, '#d83c1c')
    d['apps/heptane'] = mark(128, 128, 122)
    d['places/start-here'] = d['apps/heptane']
    d['places/start-here-kde'] = d['apps/heptane']
    return d


def orb(state):
    lift = {'normal': 0, 'hot': 1, 'down': 2}[state]
    deep, mid, low = [('#24607e', '#1a98c0', '#9af4ff'), ('#2f82a8', '#38c0e6', '#effeff'), ('#184a64', '#127a9e', '#5cd0e6')][lift]
    s = oval(27, 28.1, 18.9, 18.9, '#00101c', filter=soft(1.3), opacity=.5)
    if lift == 1:
        s += oval(27, 27, 20.6, 20.6, '#a8ecff', filter=soft(2.3), opacity=.9)
    s += oval(27, 27, 18.8, 18.8, lin(0, 8, 0, 46, (0, '#dfeaf0'), (.45, '#8aa9b8'), (1, '#d2f8ff')), '#0c2c3c', .5)
    s += oval(27, 27, 17.8, 17.8, rad(27, 45, 33, (0, low), (.34, mid), (.78, deep), (1, '#54788a')))
    s += g(oval(16, 21, 8, 7, '#ff8a5a', filter=soft(4), opacity=.5) + oval(39, 25, 7, 8, '#a6ec5c', filter=soft(4), opacity=.55), clip_path=clip('M9.2,27 a17.8,17.8 0 1 0 35.6,0 a17.8,17.8 0 1 0 -35.6,0 Z'))
    s += oval(27, 27.2, 10.5, 10.5, '#ffffff', filter=soft(3.6), opacity=.95 if lift == 1 else .6)
    s += mark(27, 27.3, 15.4)
    s += path('M9.6,25.6 A17.5,17.5 0 0 1 44.4,25.6 Q36,28.6 27,28.6 Q18,28.6 9.6,25.6 Z', lin(0, 9.4, 0, 28.6, (0, '#ffffffc8'), (.35, '#ffffff66'), (1, '#ffffff14')))
    return s


def svg(body, view=256):
    global defs
    out = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {view} {view}" width="{view}" height="{view}"><defs>{"".join(defs)}</defs>{body}</svg>'
    return out


def render(src, size, out):
    os.makedirs(os.path.dirname(out), exist_ok=True)
    r = subprocess.run(['rsvg-convert', '-w', str(size), '-h', str(size), '-o', out], input=src.encode(), capture_output=True)
    if r.returncode or r.stderr:
        print(out, r.stderr.decode()[:200])


def main():
    share = OUT + '/usr/share'
    theme = share + '/icons/Heptane'
    all_defs = ''
    pics = icons()
    head = ''.join(defs)
    jobs, seen = [], {}
    import re
    for name, body in pics.items():
        used = set(re.findall(r'#(g\d+)\)', body))
        d = ''.join(x for x in defs if re.search(r'id="(g\d+)"', x).group(1) in used)
        src = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256"><defs>{d}</defs>{body}</svg>'
        for s in SIZES:
            out = f'{theme}/{s}/{name}.png'
            if src in seen:
                jobs.append(('link', f'{seen[src]}', s, out))
            else:
                jobs.append(('draw', src, s, out))
        seen.setdefault(src, name)
    with ThreadPoolExecutor(12) as ex:
        list(ex.map(lambda j: render(j[1], j[2], j[3]), [j for j in jobs if j[0] == 'draw']))
    for _, first, s, out in [j for j in jobs if j[0] == 'link']:
        os.makedirs(os.path.dirname(out), exist_ok=True)
        if os.path.lexists(out):
            os.remove(out)
        os.symlink(os.path.relpath(f'{theme}/{s}/{first}.png', os.path.dirname(out)), out)
    contexts = sorted({n.split('/')[0] for n in pics})
    dirs = [f'{s}/{c}' for s in SIZES for c in contexts]
    kinds = {'places': 'Places', 'devices': 'Devices', 'mimetypes': 'MimeTypes', 'apps': 'Applications', 'categories': 'Categories', 'status': 'Status', 'actions': 'Actions'}
    with open(theme + '/index.theme', 'w') as f:
        f.write('[Icon Theme]\nName=Heptane\nInherits=oxygen,Adwaita,hicolor\nDisplayDepth=32\nExample=folder\nDesktopDefault=48\nDesktopSizes=16,32,48,64,96,128,256\nToolbarDefault=16\nToolbarSizes=16,24,32\nMainToolbarDefault=16\nMainToolbarSizes=16,24,32\nSmallDefault=16\nSmallSizes=16,24,32\nPanelDefault=32\nPanelSizes=16,32,48,64\nDialogDefault=32\nDialogSizes=16,32,48,64,128,256\n')
        f.write('Directories=' + ','.join(dirs) + '\n')
        for s in SIZES:
            for c in contexts:
                rng = 'Threshold\nThreshold=1' if s < 256 else 'Scalable\nMinSize=129\nMaxSize=512'
                f.write(f'\n[{s}/{c}]\nSize={s}\nContext={kinds[c]}\nType={rng}\n')
    defs.clear()
    for st in ('normal', 'hot', 'down'):
        body = orb(st)
        src = svg(body, 54)
        render(src, 54, f'{share}/heptane/orb-{st}.png')
        render(src, 108, f'{share}/heptane/orb-{st}@2x.png')
        defs.clear()
    print(len(pics), 'icons')


main()
