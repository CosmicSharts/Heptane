import sys, os, subprocess, math, re
sys.argv = [sys.argv[0], sys.argv[1]]
src = open(os.path.join(os.path.dirname(__file__), 'icons.py')).read().rsplit('\nmain()\n', 1)[0]
exec(src)
from PIL import Image

share = OUT + '/usr/share'


def draw(body, view, w, h, out, vw=None):
    d = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {vw or view} {view}"><defs>{"".join(defs)}</defs>{body}</svg>'
    os.makedirs(os.path.dirname(out), exist_ok=True)
    r = subprocess.run(['rsvg-convert', '-w', str(w), '-h', str(h), '-o', out], input=d.encode(), capture_output=True)
    if r.returncode or r.stderr:
        print(out, r.stderr.decode()[:200])


def users():
    back = lambda a, b, c: box(0, 0, 256, 256, 0, rad(120, 90, 210, (0, a), (.6, b), (1, c)))
    gloss = path('M0,0 H256 V104 Q128,150 0,120 Z', lin(0, 0, 0, 140, (0, '#ffffff5c'), (1, '#ffffff08')))
    petal = ''.join(path('M128,128 Q108,70 128,20 Q148,70 128,128 Z', lin(0, 20, 0, 128, (0, c), (1, e)), '#a83a04', 1, transform=f'rotate({i * 360 / k + o} 128 128) scale({s}) translate({128 / s - 128} {128 / s - 128})')
                    for k, s, o, c, e in [(20, 1.16, 0, '#ffb03c', '#f0701a'), (18, .98, 8, '#ffd05c', '#f4841c'), (14, .72, 4, '#ffe48c', '#f89a28')] for i in range(k))
    p = {
        'default': back('#c4ec84', '#5aa42c', '#1c5a12') + petal + oval(128, 128, 30, 30, rad(120, 118, 40, (0, '#ffe07a'), (.6, '#a85c10'), (1, '#4a2404')), '#4a2404', 1.5) + ''.join(oval(round(128 + 4.3 * math.sqrt(i) * math.cos(i * 2.4), 1), round(128 + 4.3 * math.sqrt(i) * math.sin(i * 2.4), 1), 2, 2, '#ffd070') for i in range(40)),
        'ball': back('#d8f4ff', '#58b4e4', '#1a6cac') + shade(132, 218, 80, 14, .4) + oval(128, 124, 88, 88, '#ffffff', '#5a6a7a', 2) + g(''.join(path(f'M128,124 L{128 + 100 * math.cos(math.radians(a)):.1f},{124 + 100 * math.sin(math.radians(a)):.1f} A100,100 0 0 1 {128 + 100 * math.cos(math.radians(a + 60)):.1f},{124 + 100 * math.sin(math.radians(a + 60)):.1f} Z', c) for a, c in zip(range(-20, 340, 60), ['#e8401c', '#ffffff', '#f8b414', '#ffffff', '#2a80d0', '#ffffff'])), 'translate(-14 -18)', clip_path=clip('M54,142 a88,88 0 1 0 176,0 a88,88 0 1 0 -176,0 Z')) + oval(128, 124, 88, 88, rad(98, 86, 130, (0, '#ffffffa0'), (.4, '#ffffff10'), (1, '#00204870'))),
        'sail': back('#e4f6ff', '#6cc0ec', '#2a7cc0') + box(0, 176, 256, 80, 0, lin(0, 176, 0, 256, (0, '#2c98c4'), (1, '#0c4c84'))) + path('M124,34 V186 H52 Q70,96 124,34 Z', lin(52, 0, 124, 0, (0, '#ffffff'), (1, '#d4dfe8')), '#6a7a8a', 2) + path('M134,54 Q196,110 200,186 H134 Z', lin(134, 0, 200, 0, (0, '#ff7a54'), (1, '#c82c0c')), '#7c1a04', 2) + path('M40,192 H216 L194,222 H64 Z', lin(0, 192, 0, 222, (0, '#a86430'), (1, '#5c2c0c')), '#3c1c04', 2) + path('M0,216 Q32,204 64,216 T128,216 T192,216 T256,216 V256 H0 Z', '#ffffff30'),
        'kite': back('#cdeefc', '#4ca4dc', '#1a5c9c') + g(path('M128,30 L196,108 L128,206 L60,108 Z', '#ffffff', '#4a5866', 2) + path('M128,30 L196,108 H128 Z', '#58a41c') + path('M128,30 L60,108 H128 Z', '#e8481c') + path('M60,108 L128,206 V108 Z', '#2a78cc') + path('M196,108 L128,206 V108 Z', '#f4b018') + path('M128,30 V206 M60,108 H196', 'none', '#3a4654', 2.4), 'rotate(18 128 110)') + path('M98,204 Q70,218 92,232 T72,256', 'none', '#ffffff', 3),
        'leaf': back('#f4fbd8', '#b8d85c', '#5c9018') + path('M44,212 Q40,60 214,40 Q216,196 86,196 Q64,196 44,212 Z', lin(44, 40, 214, 212, (0, '#a4e050'), (.5, '#4ca01c'), (1, '#1c5c08')), '#184c08', 2.4) + path('M44,212 Q96,120 196,58 M84,156 L92,96 M112,126 L124,72 M100,142 L160,152 M130,110 L188,112', 'none', '#e4f8b480', 3.4),
        'chess': back('#e8d8c4', '#a87c50', '#4c2c10') + shade(128, 226, 70, 12, .5) + path('M78,222 Q78,200 98,194 Q118,170 112,122 H100 Q92,114 100,106 H156 Q164,114 156,122 H144 Q138,170 158,194 Q178,200 178,222 Z', lin(78, 0, 178, 0, (0, '#fffaf0'), (.5, '#ecdcc0'), (1, '#a88458')), '#5c3c18', 2.6) + oval(128, 74, 34, 34, rad(116, 60, 54, (0, '#ffffff'), (.5, '#f0e0c4'), (1, '#a88458')), '#5c3c18', 2.6),
        'cup': back('#f8e8d0', '#d8a868', '#80501c') + shade(120, 218, 90, 14, .4) + oval(188, 132, 28, 32, 'none', '#8a97a4', 18) + oval(188, 132, 28, 32, 'none', '#ffffff', 13) + path('M44,92 H188 Q188,208 116,210 Q44,208 44,92 Z', lin(44, 0, 188, 0, (0, '#ffffff'), (.6, '#eef2f5'), (1, '#b4c0cc')), '#7a8896', 2.4) + oval(116, 92, 72, 18, '#ffffff', '#7a8896', 2.4) + oval(116, 94, 62, 13, lin(44, 0, 188, 0, (0, '#7a4418'), (1, '#3c1c04'))) + path('M92,66 Q80,50 94,36 T90,8 M128,64 Q116,46 130,32 T126,4', 'none', '#ffffff90', 6, stroke_linecap='round'),
        'fish': back('#c4f4f8', '#3cb0cc', '#0c5c84') + path('M176,128 L232,84 Q222,128 232,172 Z', lin(176, 0, 232, 0, (0, '#f88c1c'), (1, '#e85c0c')), '#8c3404', 2.4) + path('M28,128 Q80,60 150,76 Q184,90 196,128 Q184,166 150,180 Q80,196 28,128 Z', lin(0, 66, 0, 190, (0, '#ffc85c'), (.5, '#f88c1c'), (1, '#d8500c')), '#8c3404', 2.4) + path('M92,79 Q76,128 92,178 L112,184 Q98,128 112,73 Z M150,76 Q138,128 150,180 L166,172 Q156,128 166,84 Z', '#ffffffe0') + oval(62, 118, 9, 9, '#ffffff', '#2c2c2c', 2) + oval(61, 118, 4.5, 4.5, '#101010') + ''.join(oval(x, y, r, r, '#ffffff40', '#ffffffb0', 1.6) for x, y, r in [(30, 70, 9), (44, 42, 6), (24, 30, 4)]),
    }
    for n, b in p.items():
        draw(b + gloss, 256, 256, 256, f'{share}/heptane/users/{n}.png')


def brand():
    defs.clear()
    t = lambda x, y, s, c, w, txt: f'<text x="{x}" y="{y}" font-family="Selawik {w}" font-size="{s}" fill="{c}">{txt}</text>'
    glow = soft(1.4)
    for scale, tag in ((1, ''), (2, '@2x')):
        draw(f'<g filter="{glow}" opacity=".55">{t(54, 35, 31, "#00203c", "Semilight", "Heptane")}{t(175, 35, 21, "#00203c", "Light", "Professional")}</g>' + mark(26, 25, 24) + t(54, 34, 31, '#ffffff', 'Semilight', 'Heptane') + t(175, 34, 21, '#d6ecfb', 'Light', 'Professional'), 50, 298 * scale, 50 * scale, f'{share}/heptane/brand{tag}.png', 298)
        draw(mark(34, 35, 31) + t(76, 48, 40, '#4a5866', 'Semilight', 'Heptane') + t(231, 48, 25, '#7a8896', 'Light', 'Professional'), 70, 382 * scale, 70 * scale, f'{share}/heptane/banner{tag}.png', 382)
    for s in (48, 96):
        draw(oval(24, 25, 20, 20, '#00000080', filter=soft(1.6)) + oval(24, 24, 20, 20, lin(0, 4, 0, 44, (0, '#8cd4f8'), (.5, '#2478bc'), (.51, '#0f5494'), (1, '#48b0e8')), '#e4f4ff', 2) + path('M12,21 H24 V13 L37,24 L24,35 V27 H12 Z', '#ffffff', '#0a3a68', 1), 48, s, s, f'{share}/heptane/arrow{"@2x" if s == 96 else ""}.png')


WHITE = dict(fill='#ffffff', line='#1a1a1a')
GROUPS = {
    'left_ptr': 'default arrow top_left_arrow dnd-ask right_ptr draft_large draft_small', 'hand2': 'pointer hand hand1 pointing_hand openhand', 'xterm': 'text ibeam', 'watch': 'wait', 'left_ptr_watch': 'progress half-busy',
    'crosshair': 'cross tcross cell plus color-picker cross_reverse diamond_cross', 'help': 'question_arrow whats_this left_ptr_help dnd-ask', 'fleur': 'move size_all all-scroll grabbing closedhand grab dnd-move', 'not-allowed': 'forbidden no-drop dnd-none dnd-no-drop circle crossed_circle pirate',
    'size_ver': 'ns-resize sb_v_double_arrow n-resize s-resize top_side bottom_side row-resize split_v v_double_arrow double_arrow', 'size_hor': 'ew-resize sb_h_double_arrow e-resize w-resize left_side right_side col-resize split_h h_double_arrow',
    'size_fdiag': 'nwse-resize nw-resize se-resize top_left_corner bottom_right_corner bd_double_arrow', 'size_bdiag': 'nesw-resize ne-resize sw-resize top_right_corner bottom_left_corner fd_double_arrow',
    'up_arrow': 'center_ptr sb_up_arrow', 'copy': 'dnd-copy', 'link': 'alias dnd-link', 'context-menu': '', 'vertical-text': '', 'pencil': '', 'zoom-in': '', 'zoom-out': '',
}


def cursor_art():
    def solid(d, w=1.15, fill=None):
        f = fill or lin(0, 0, 12, 20, (0, '#ffffff'), (1, '#e6eaee'))
        return path(d, '#00000070', transform='translate(1.1 1.5)', filter=soft(.9)) + path(d, f, '#101418', w)
    ptr = 'M1,1 V17.4 L5,13.6 L7.9,20.2 L10.7,19 L7.9,12.6 L13.4,12.4 Z'
    arrow = solid(ptr)
    ring = lambda cx, cy, r, k: (oval(cx, cy, r, r, 'none', '#0c3c6c', r * .46, opacity=.35) + ''.join(path(f'M{cx + r * math.cos(a0):.2f},{cy + r * math.sin(a0):.2f} A{r},{r} 0 0 1 {cx + r * math.cos(a1):.2f},{cy + r * math.sin(a1):.2f}', 'none', '#%02x%02x%02x' % tuple(int(u + (v - u) * q) for u, v in zip((24, 92, 160), (190, 240, 255))), r * .40)
                                 for i in range(24) for a0, a1, q in [((i + k * 24) * math.pi / 12, (i + 1.12 + k * 24) * math.pi / 12, (i / 23) ** 1.6)]) + oval(cx, cy, r * 1.21, r * 1.21, 'none', '#ffffff', r * .07, opacity=.8) + oval(cx, cy, r * .79, r * .79, 'none', '#ffffff', r * .07, opacity=.8))
    dbl = 'M11,1 L15.6,6.2 H12.4 V15.8 H15.6 L11,21 L6.4,15.8 H9.6 V6.2 H6.4 Z'
    turn = lambda a: g(path(dbl, '#00000070', filter=soft(.9), transform='translate(.8 1.2)') + path(dbl, '#ffffff', '#101418', 1.1), f'rotate({a} 11 11)')
    cross = 'M11,.8 L14.6,5 H12.2 V9.8 H17 V7.4 L21.2,11 L17,14.6 V12.2 H12.2 V17 H14.6 L11,21.2 L7.4,17 H9.8 V12.2 H5 V14.6 L.8,11 L5,7.4 V9.8 H9.8 V5 H7.4 Z'
    fingers = [(7, 1.2, 3.4, 13, 1.7), (10.2, 7, 3.3, 8, 1.6), (13.3, 7.6, 3.2, 8, 1.6), (16.3, 8.6, 3, 7, 1.5)]
    palm = 'M7,11 V13.6 L4.6,11.8 Q3,10.8 2,12.2 Q1.4,13.4 2.6,14.6 L7.4,20 Q8.6,22.4 11,22.4 H15.4 Q19.3,22.4 19.3,18 V11 Z'
    hand = ''.join(box(x, y, w, h, r, '#101418', '#101418', 2.2) for x, y, w, h, r in fingers) + path(palm, '#101418', '#101418', 2.2)
    hand = g(hand, '', filter=soft(.01)) + ''.join(box(x, y, w, h, r, '#ffffff') for x, y, w, h, r in fingers) + path(palm, lin(0, 10, 0, 22, (0, '#ffffff'), (1, '#e4e9ee'))) + path('M10.3,9 V13.6 M13.4,9.6 V13.6 M16.4,10.4 V13.8', 'none', '#101418', .7)
    beam = 'M5,1.5 H8 Q9.2,1.5 9.5,2.4 Q9.8,1.5 11,1.5 H14 M5,20.5 H8 Q9.2,20.5 9.5,19.6 Q9.8,20.5 11,20.5 H14 M9.5,2 V20'
    text_ = path(beam, 'none', '#ffffff', 3, opacity=.85) + path(beam, 'none', '#000000', 1.25)
    plus = lambda s: box(12, 13, 9, 9, 1.6, lin(0, 13, 0, 22, (0, '#ffffff'), (1, '#dfe6ec')), '#1c5a9c', .9) + s
    lens = lambda s: path('M13.5,13.5 L20,20', 'none', '#101418', 4.4, stroke_linecap='round') + path('M13.5,13.5 L20,20', 'none', '#ffffff', 2.4, stroke_linecap='round') + oval(8.5, 8.5, 6.6, 6.6, '#e4f3ffc0', '#101418', 1.2) + s
    a = {
        'left_ptr': (arrow, 1, 1), 'hand2': (hand, 8.6, 1.4), 'xterm': (text_, 9.5, 11), 'crosshair': (path('M11,1 V21 M1,11 H21', 'none', '#ffffff', 2.8, opacity=.9) + path('M11,1 V21 M1,11 H21', 'none', '#000000', 1.1), 11, 11),
        'help': (arrow + oval(17, 9, 5, 5, lin(0, 4, 0, 14, (0, '#8cd0f8'), (1, '#1460b0')), '#ffffff', 1) + text('?', 17, 12.4, 9.4, '#ffffff'), 1, 1), 'fleur': (path(cross, '#00000070', filter=soft(.9), transform='translate(.8 1.2)') + path(cross, '#ffffff', '#101418', 1), 11, 11),
        'not-allowed': (oval(11.6, 12, 8, 8, 'none', '#00000070', 3.6, filter=soft(.9)) + oval(11, 11, 8, 8, '#ffffff40', '#6a0c04', 4.4) + path('M5.6,5.6 L16.4,16.4', 'none', '#6a0c04', 4.2) + oval(11, 11, 8, 8, 'none', '#e8402a', 2.8) + path('M5.4,5.4 L16.6,16.6', 'none', '#e8402a', 2.6), 11, 11),
        'size_ver': (turn(0), 11, 11), 'size_hor': (turn(90), 11, 11), 'size_fdiag': (turn(-45), 11, 11), 'size_bdiag': (turn(45), 11, 11),
        'up_arrow': (solid('M7,1 L13,8.4 H9 V20 H5 V8.4 H1 Z'), 7, 1), 'copy': (arrow + plus(path('M16.5,14.8 V20.2 M13.8,17.5 H19.2', 'none', '#1c5a9c', 1.6)), 1, 1), 'link': (arrow + plus(path('M14,20 Q14,16 18,16 M16.4,14 L18.8,16 L16.4,18.2', 'none', '#1c5a9c', 1.4)), 1, 1),
        'context-menu': (arrow + box(12, 11, 9.5, 11, 1, '#ffffff', '#4a5866', .9) + path('M14,14 H19.6 M14,16.6 H19.6 M14,19.2 H19.6', 'none', '#4a5866', .9), 1, 1), 'vertical-text': (g(text_, 'rotate(90 11 11) translate(1.5 0)'), 11, 11),
        'pencil': (g(path('M1,1 L3,7.6 L16,20.6 L20.6,16 L7.6,3 Z', '#ffffff', '#101418', 1.1) + path('M1,1 L2.2,4.6 L4.6,2.2 Z', '#101418'), ''), 1, 1), 'zoom-in': (lens(path('M8.5,5.4 V11.6 M5.4,8.5 H11.6', 'none', '#1c5a9c', 1.6)), 8.5, 8.5), 'zoom-out': (lens(path('M5.4,8.5 H11.6', 'none', '#1c5a9c', 1.6)), 8.5, 8.5),
    }
    frames = 18
    a['watch'] = ([ring(11, 11, 7.6, i / frames) for i in range(frames)], 11, 11)
    a['left_ptr_watch'] = ([arrow + ring(17.4, 7, 3.9, i / frames) for i in range(frames)], 1, 1)
    return a


def cursors():
    defs.clear()
    art = cursor_art()
    d0 = {re.search(r'id="(g\d+)"', x).group(1): x for x in defs}
    base = share + '/icons/Heptane-Cursors'
    os.makedirs(base + '/cursors', exist_ok=True)
    tmp = '/tmp/cursors'
    os.makedirs(tmp, exist_ok=True)
    jobs, conf = [], {}
    for n, (body, hx, hy) in art.items():
        frames = body if isinstance(body, list) else [body]
        conf[n] = []
        for s in (24, 32, 36, 48, 64, 96):
            for i, b in enumerate(frames):
                k = s / 32
                f = f'{tmp}/{n}-{s}-{i}.png'
                dd = ''.join(d0[u] for u in sorted(set(re.findall(r'#(g\d+)\)', b))))
                jobs.append((f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 32 32"><defs>{dd}</defs>{b}</svg>', s, f))
                conf[n].append(f'{s} {round(hx * k)} {round(hy * k)} {f}' + (' 45' if len(frames) > 1 else ''))
    with ThreadPoolExecutor(12) as ex:
        list(ex.map(lambda j: render(*j), jobs))
    for n, c in conf.items():
        subprocess.run(['xcursorgen', '-', f'{base}/cursors/{n}'], input='\n'.join(c).encode(), check=True)
        for x in GROUPS[n].split():
            p = f'{base}/cursors/{x}'
            if not os.path.lexists(p):
                os.symlink(n, p)
    open(base + '/index.theme', 'w').write('[Icon Theme]\nName=Heptane\nInherits=hicolor\n')
    os.makedirs(share + '/icons/default', exist_ok=True)
    open(share + '/icons/default/index.theme', 'w').write('[Icon Theme]\nInherits=Heptane-Cursors\n')


def themes():
    os.makedirs(share + '/heptane/themes', exist_ok=True)
    for i, (n, w, c, k) in enumerate([('Heptane', 'default', '116,184,252', .42), ('Dawn', 'dawn', '110,59,161', .46), ('Aurora', 'aurora', '0,70,173', .5), ('Dunes', 'dunes', '255,156,0', .5), ('Lagoon', 'lagoon', '50,205,205', .42), ('Meadow', 'meadow', '20,166,0', .4)]):
        open(f'{share}/heptane/themes/{i}-{w}.theme', 'w').write(f'[Theme]\nName={n}\nWallpaper=/usr/share/heptane/wallpaper/{w}.jpg\nColor={c}\nIntensity={k}\n')


users(), brand(), cursors(), themes()
