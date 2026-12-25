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


def brand():
    logo = Image.open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'render/logo.png')).convert('RGBA')
    defs.clear()
    t = lambda x, y, s, c, w, txt: f'<text x="{x}" y="{y}" font-family="Selawik {w}" font-size="{s}" fill="{c}">{txt}</text>'
    glow = soft(1.4)

    def put(name, scale, x, y, r):
        a = Image.open(name).convert('RGBA')
        k = round(r * 2.12 * scale)
        l = logo.resize((k, k), Image.LANCZOS)
        b = Image.new('RGBA', a.size)
        b.paste(l, (round(x * scale - k / 2), round(y * scale - k / 2)))
        Image.alpha_composite(a, b).save(name, optimize=True)
    for scale, tag in ((1, ''), (2, '@2x')):
        draw(f'<g filter="{glow}" opacity=".55">{t(54, 35, 31, "#00203c", "Semilight", "Heptane")}{t(175, 35, 21, "#00203c", "Light", "Professional")}</g>' + t(54, 34, 31, '#ffffff', 'Semilight', 'Heptane') + t(175, 34, 21, '#d6ecfb', 'Light', 'Professional'), 50, 298 * scale, 50 * scale, f'{share}/heptane/brand{tag}.png', 298)
        put(f'{share}/heptane/brand{tag}.png', scale, 26, 25, 23)
        for night, ink, soft_ink in (('', '#4a5866', '#7a8896'), ('-night', '#e8eef4', '#b4c0cc')):
            draw(t(76, 48, 40, ink, 'Semilight', 'Heptane') + t(231, 48, 25, soft_ink, 'Light', 'Professional'), 70, 382 * scale, 70 * scale, f'{share}/heptane/banner{night}{tag}.png', 382)
            put(f'{share}/heptane/banner{night}{tag}.png', scale, 34, 35, 31)
    for n in (512, 256, 128, 64, 48, 32, 24, 16):
        logo.resize((n, n), Image.LANCZOS).save(f'{share}/heptane/logo-{n}.png', optimize=True)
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


brand(), cursors(), themes()
