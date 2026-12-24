import glob, gzip, os, struct, sys
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen

SRC, OUT = sys.argv[1:3]
P = 64


def glyphs(name):
    out = {}
    for f in sorted(glob.glob(f'{SRC}/*-{name}.psf.gz'), key=lambda f: ('Uni2' not in f, f)):
        d = gzip.open(f).read()
        if d[:2] != b'\x36\x04':
            continue
        n, size = 512 if d[2] & 1 else 256, d[3]
        table, at = struct.unpack(f'<{(len(d) - 4 - n * size) // 2}H', d[4 + n * size:]), 0
        for g in range(n):
            rows = d[4 + g * size:4 + (g + 1) * size]
            while table[at] != 0xffff:
                if table[at] == 0xfffe:
                    while table[at + 1] != 0xffff:
                        at += 1
                else:
                    out.setdefault(table[at], rows)
                at += 1
            at += 1
    return out


def squeeze(r, tall):
    if len(r) == tall:
        return r
    r = r[1:]
    if r[-1]:
        i = next((i for i in range(len(r) - 2, 0, -1) if r[i] == r[i - 1]), 0)
        return r[:i] + r[i + 1:]
    return r[:-1]


def trace(rows, top):
    edges = {}
    on = lambda x, y: 0 <= y < len(rows) and 0 <= x < 8 and rows[y] >> (7 - x) & 1
    for y in range(len(rows)):
        for x in range(8):
            if on(x, y):
                for a, b, o in (((x, y), (x + 1, y), (x, y - 1)), ((x + 1, y), (x + 1, y + 1), (x + 1, y)), ((x + 1, y + 1), (x, y + 1), (x, y + 1)), ((x, y + 1), (x, y), (x - 1, y))):
                    if not on(*o):
                        edges.setdefault(a, []).append(b)
    pen = TTGlyphPen(None)
    while edges:
        a = min(edges)
        loop, way = [a], None
        while True:
            outs = edges[loop[-1]]
            here = loop[-1]
            pick = next((b for b in outs if way and (b[0] - here[0], b[1] - here[1]) == (-way[1], way[0])), outs[0]) if len(outs) > 1 else outs[0]
            outs.remove(pick)
            if not outs:
                del edges[here]
            way = (pick[0] - here[0], pick[1] - here[1])
            if pick == a:
                break
            loop.append(pick)
        pts = [p for i, p in enumerate(loop) if (loop[i - 1][0] - p[0]) * (loop[(i + 1) % len(loop)][1] - p[1]) != (loop[i - 1][1] - p[1]) * (loop[(i + 1) % len(loop)][0] - p[0])]
        q = [(x * P, (top - y) * P) for x, y in pts]
        pen.moveTo(q[0])
        for p in q[1:]:
            pen.lineTo(p)
        pen.closePath()
    return pen.glyph()


for name, tall, top in (('VGA8', 8, 7), ('VGA14', 12, 10), ('VGA16', 16, 12)):
    g = {c: squeeze(r, tall) for c, r in glyphs(name).items() if c >= 32}
    order = ['.notdef'] + [f'u{c:04X}' for c in sorted(g)]
    f = FontBuilder(tall * P)
    f.setupGlyphOrder(order)
    f.setupCharacterMap({c: f'u{c:04X}' for c in g})
    f.setupGlyf({'.notdef': trace(bytes(tall), top)} | {f'u{c:04X}': trace(r, top) for c, r in g.items()})
    f.setupHorizontalMetrics({n: (8 * P, 0) for n in order})
    f.setupHorizontalHeader(ascent=top * P, descent=(top - tall) * P)
    family = f'Heptane Raster 8x{tall}'
    f.setupNameTable({'familyName': family, 'styleName': 'Regular', 'uniqueFontIdentifier': family, 'fullName': family, 'psName': family.replace(' ', ''), 'version': 'Version 1.0'})
    f.setupOS2(sTypoAscender=top * P, sTypoDescender=(top - tall) * P, sTypoLineGap=0, usWinAscent=top * P, usWinDescent=(tall - top) * P, xAvgCharWidth=8 * P, usWeightClass=400, panose=__import__('fontTools.ttLib.tables.O_S_2f_2', fromlist=['Panose']).Panose(bFamilyType=2, bSerifStyle=11, bWeight=6, bProportion=9, bContrast=0, bStrokeVariation=0, bArmStyle=0, bLetterForm=0, bMidline=0, bXHeight=0))
    f.setupPost(isFixedPitch=1)
    f.font['head'].created = f.font['head'].modified = 3800000000
    f.save(f'{OUT}/HeptaneRaster-8x{tall}.ttf')
    print(family, len(g), os.path.getsize(f'{OUT}/HeptaneRaster-8x{tall}.ttf'))
