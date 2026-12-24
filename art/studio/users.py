import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from parts import *

R = np.random.default_rng
SCENES = {}


def scene(f):
    SCENES[f.__name__] = f
    return f


VIVID = dict(view='Khronos PBR Neutral', punch='None')


def stage(at, look, lens=50, stop=2.8, focus=None, view='AgX', punch='AgX - Medium High Contrast', exposure=0.):
    s = start(SIZE, SIZE, SAMPLES, view, punch)
    s.view_settings.exposure = exposure
    e = eye(at, look, lens, None, stop, blades=0)
    if focus:
        e.data.dof.focus_distance = (Vector(focus) - Vector(at)).length
    return s


def daylight(high=35, side=60, power=.12, size=3):
    t = bpy.context.scene.world.node_tree
    t.nodes.clear()
    o, b, k = (t.nodes.new(f'ShaderNode{n}') for n in ('OutputWorld', 'Background', 'TexSky'))
    k.sun_elevation, k.sun_rotation, k.sun_size = math.radians(high), math.radians(side), math.radians(size)
    b.inputs[1].default_value = power
    t.links.new(k.outputs[0], b.inputs[0]), t.links.new(b.outputs[0], o.inputs[0])
    return k


def tex(m, kind, socket, stops, scale=5, detail=6, rough=.55, stretch=(1, 1, 1), space='Object', bump=0, out=0, **k):
    t = m.node_tree
    c, p, n, r = (t.nodes.new(f'ShaderNode{q}') for q in ('TexCoord', 'Mapping', f'Tex{kind}', 'ValToRGB'))
    p.inputs['Scale'].default_value = stretch
    for a, v in (('Scale', scale), ('Detail', detail), ('Roughness', rough), *((a.replace('_', ' '), v) for a, v in k.items())):
        if a in n.inputs:
            n.inputs[a].default_value = v
    e = r.color_ramp.elements
    while len(e) > 1:
        e.remove(e[0])
    e[0].position, e[0].color = stops[0][0], rgb(stops[0][1])
    for q, h in stops[1:]:
        e.new(q).color = rgb(h)
    b = next(x for x in t.nodes if x.type == 'BSDF_PRINCIPLED')
    t.links.new(c.outputs[space], p.inputs[0]), t.links.new(p.outputs[0], n.inputs[0]), t.links.new(n.outputs[out], r.inputs[0])
    if socket:
        t.links.new(r.outputs[0], b.inputs[socket])
    if bump:
        u = t.nodes.new('ShaderNodeBump')
        u.inputs['Strength'].default_value, u.inputs['Distance'].default_value = 1, bump
        t.links.new(r.outputs[0], u.inputs['Height']), t.links.new(u.outputs[0], b.inputs['Normal'])
    return n


def wood(dark=0x5a3216, light=0xb87a42, gap=.7):
    m = solid(light, .42, coat=.35)
    tex(m, 'Noise', 'Base Color', [(.30, dark), (.48, light), (.55, 0xc99058), (.70, dark)], 2.2, 8, .62, (.35, 7, 1), bump=.004)
    p = mesh('table', [(-9, -9, 0), (9, -9, 0), (9, 12, 0), (-9, 12, 0)], [(0, 1, 2, 3)], m, False)
    return p


def ground(w, h, nx, ny, amp, scale, m, seed=0, at=(0, 0)):
    return sheet(w, h, nx, ny, lambda x, y: (x + at[0], y + at[1], amp * noise.fractal((x * scale + seed, y * scale, seed), .9, 2.1, 6)), m, 'ground')


def drops(points, normals=None, clear=None):
    g = clear or glass(0xffffff, 0, 1.33)
    for (x, y, z), r in points:
        b = ball(r, (x, y, z), g, 4)
        b.scale = (1, 1, .72)


@scene
def flower():
    stage((-.60, -1.35, 4.35), (.04, .05, .1), 62, 3.2, (0, -.55, .20), exposure=-1.25, **VIVID)
    sky([(0, 0x2c5a14), (.35, 0x3a7a1a), (.60, 0x6fb43a), (.80, 0xd4ecac), (1, 0xffffff)], .42)
    g = mesh('lawn', [(-9, -9, -3), (9, -9, -3), (9, 9, -3), (-9, 9, -3)], [(0, 1, 2, 3)], solid(0x3f8a1c, .9), False)
    tex(g.data.materials[0], 'Noise', 'Base Color', [(.35, 0x174a08), (.50, 0x3f8c18), (.64, 0xa4d84c)], .8, 3)
    lamp((0, 3, 3), (0, 0, -3), 3, 260, 0xfffbe0).data.spread = .9
    r = R(4)

    def petal(l, w, lift, droop, twist, c0, c1, seed):
        n = 34
        q = R(seed)
        off = q.random() * 9

        def f(x, y):
            t = y / l + .5
            a = x / w * 2
            k = w * .5 * max(.0, math.sin(math.pi * min(1, .10 + .88 * t ** .78)) ** .62) * (1 - .15 * (t > .97))
            ridge = .010 * math.cos(a * 11) * math.sin(math.pi * min(1, t * 1.02)) + .012 * math.sin(a * 4 + t * 5 + off)
            z = lift * t - droop * t * t + .16 * w * a * a * (1 - .4 * t) + ridge
            return (a * k + twist * t * t * .12, .16 + t * l, z)
        m = solid(c1, .46, coat=.12)
        put(m.node_tree.nodes['Principled BSDF'], Subsurface_Weight=.28, Subsurface_Scale=.05)
        m.node_tree.nodes['Principled BSDF'].inputs['Subsurface Radius'].default_value = (1, .45, .1)
        fade(m, c0, c1, 'Y', .16, .16 + l * .75)
        return sheet(w, l, 22, n, f, m, 'petal')
    for ring, (k, l, w, lift, droop, z, c0, c1) in enumerate(((21, 1.36, .40, .26, .30, 0, 0xe04a02, 0xff8c12), (21, 1.26, .37, .42, .30, .035, 0xec5a04, 0xffa41c), (18, .92, .28, .52, .22, .07, 0xf06c0a, 0xffba38), (26, .50, .13, .42, .10, .10, 0xc85004, 0xffae34))):
        for i in range(k):
            o = petal(l * r.uniform(.94, 1.05), w * r.uniform(.92, 1.08), lift * r.uniform(.8, 1.2), droop * r.uniform(.8, 1.25), r.uniform(-1, 1), c0, c1, ring * 100 + i)
            o.location = (0, 0, z)
            o.rotation_euler = (0, 0, 2 * math.pi * (i + .5 * (ring % 2)) / k + r.uniform(-.05, .05))
    tip, dark = solid(0xf2a020, .5), solid(0x3a1604, .6)
    core = ball(.30, (0, 0, .06), dark)
    core.scale = (1, 1, .42)
    for i in range(420):
        a, d = i * 2.39996, .305 * math.sqrt(i / 420)
        z = .06 + .126 * math.sqrt(max(0, 1 - (d / .305) ** 2))
        h = .034 + .05 * (d / .305) ** 3
        o = ball(.0125, (d * math.cos(a), d * math.sin(a), z + h * .5), tip if d > .17 else solid(0x8a4a0c, .55), 2)
        o.scale = (1, 1, h / .0125 * .5)
    for i in range(26):
        a, d = r.uniform(0, 6.283), r.uniform(.5, 1.3)
        drops([((d * math.cos(a), d * math.sin(a), .33 - .06 * d), r.uniform(.012, .034))])
    lamp((-3.4, 2.4, 3.2), (0, 0, 0), 1.3, 330, 0xfff2d8)
    lamp((3.2, -2, 3), (0, 0, 0), 3, 70, 0xdcf0ff)


@scene
def chess():
    stage((-1.9, -5.2, 1.75), (.12, .1, .62), 74, 1.6, (0, 0, .75), exposure=.1)
    sky([(0, 0x120a06), (.5, 0x3a2414), (.7, 0x8a6038), (1, 0xf0d8b0)], .55)
    a, b = solid(0xf0dcb4, .16, coat=.7), solid(0x3a1a0c, .16, coat=.7)
    for i in range(-5, 6):
        for j in range(-4, 9):
            box((.82, .82, .1), (i * .82 + .41, j * .82, -.05), mat=a if (i + j) % 2 else b, bevel=.004, seg=2)
    p = piece('pawn', 0xf6e9cf, 1.35)
    p.location = (0, 0, 0)
    for k, c, h, x, y in (('king', 0x2a120a, 1.5, 1.05, 2.5), ('pawn', 0x2a120a, 1.3, -.9, 2.5), ('pawn', 0xf6e9cf, 1.3, -1.64, .82), ('king', 0xf6e9cf, 1.5, 1.64, .7), ('pawn', 0x2a120a, 1.3, 0.0, 4.2)):
        piece(k, c, h).location = (x, y, 0)
    lamp((-4, -1, 5), (0, 0, .5), 1.6, 520, 0xfff0d4)
    lamp((4.5, 3, 3), (0, 0, .5), 2, 180, 0xffd8a0)


@scene
def ball_():
    stage((.2, -5.2, 1.05), (.05, 0, .96), 58, 5.6, exposure=-1.0, **VIVID)
    daylight(38, 205, .10)
    m = solid(0xd8bc88, .85)
    tex(m, 'Noise', 'Base Color', [(.3, 0xb8965c), (.6, 0xe6cd9c), (.8, 0xf4e2bc)], 90, 8, .8, bump=.02)
    ground(24, 14, 240, 160, .07, .55, m, 3, (0, 2.5))
    w = solid(0x1f8fc0, .04)
    tex(w, 'Noise', None, [(.3, 0x000000), (.7, 0xffffff)], 3, 6, .6, (1, 3, 1), bump=.10)
    mesh('sea', [(-90, 9.0, .02), (90, 9.0, .02), (90, 400, .02), (-90, 400, .02)], [(0, 1, 2, 3)], w, False)
    v, t, b, o = nodes('vinyl')
    put(b, Roughness=.16, Coat_Weight=1, Coat_Roughness=.03)
    c, x, n, r, k = (t.nodes.new(f'ShaderNode{q}') for q in ('TexCoord', 'SeparateXYZ', 'Math', 'MapRange', 'ValToRGB'))
    n.operation = 'ARCTAN2'
    r.inputs['From Min'].default_value, r.inputs['From Max'].default_value = -math.pi, math.pi
    k.color_ramp.interpolation = 'CONSTANT'
    e = k.color_ramp.elements
    cs = (0xe01c06, 0xf6f6f2, 0xffae00, 0xf6f6f2, 0x0c5cc8, 0xf6f6f2)
    e[0].position, e[0].color, e[1].position, e[1].color = 0, rgb(cs[0]), 1 / 6, rgb(cs[1])
    for i in range(2, 6):
        e.new(i / 6).color = rgb(cs[i])
    l = t.links.new
    l(c.outputs['Object'], x.inputs[0]), l(x.outputs[1], n.inputs[0]), l(x.outputs[0], n.inputs[1]), l(n.outputs[0], r.inputs[0]), l(r.outputs[0], k.inputs[0]), l(k.outputs[0], b.inputs[0])
    q = ball(1.0, (0, 0, .98), v, 6)
    q.rotation_euler = (math.radians(58), math.radians(-24), math.radians(20))
    for z in (1, -1):
        d = flat(disc(0, 0, .16), .02, .008, gloss(0xf6f6f2))
        d.parent, d.location = q, (0, 0, z * .992)


@scene
def cup():
    stage((-.7, -4.7, 3.1), (.12, 0, .50), 62, 2.6, (0, -.6, .8), exposure=.05)
    sky([(0, 0x1c120a), (.45, 0x5a4432), (.62, 0xd8c8b0), (1, 0xffffff)], .55)
    wood()
    w = solid(0xfbfaf6, .12, coat=1)
    lathe([(0, .10)] + curve([(.40, .10), (.42, .12), (.62, .30), (.80, .62), (.86, 1.02), (.875, 1.05), (.85, 1.055), (.825, 1.02), (.77, .64), (.60, .36), (.40, .22), (0, .20)], 8), w, 160)
    lathe([(0, .04)] + curve([(.5, .04), (.55, .08), (.9, .12), (1.32, .22), (1.35, .225), (1.33, .245), (.9, .16), (.55, .12), (0, .12)], 8), w, 160)
    tube([(.78 + .40 * math.sin(a), 0, .62 + .30 * math.cos(a)) for a in [math.pi * (.02 + .96 * i / 28) for i in range(29)]], .062, w, seg=12)
    y, x = np.mgrid[-1:1:512j, -1:1:512j].astype(np.float32)
    h = np.minimum(np.hypot(x - .27, y - .20) / .40, np.hypot(x + .27, y - .20) / .40)
    heart = np.clip(((x * 1.25) ** 2 + (y * 1.1 + .06 - .62 * np.sqrt(np.abs(x)) * .8) ** 2 - .26) * -14, 0, 1)
    ring = np.clip((np.hypot(x, y) - .80) * 9, 0, 1)
    n = field(512, 512, 9)
    a = np.array(rgb(0x7a3c10)[:3]) * (.8 + .5 * n[..., None])
    f = np.clip(heart * (.82 + .3 * n) + ring * .25, 0, 1)[..., None]
    k = picture((a * (1 - f) + np.array(rgb(0xf6e4c4)[:3]) * f)[::-1], .01, .01, .22, .6)
    p = mesh('crema', [(0, 0, 0)] + [(x, y, 0) for x, y in disc(0, 0, .815, n=128)], [(0, i + 1, (i + 1) % 128 + 1) for i in range(128)], k.data.materials[0])
    p.data.uv_layers.new(name='uv')
    for l, q in zip(p.data.loops, p.data.uv_layers[0].data):
        c = p.data.vertices[l.vertex_index].co
        q.uv = c.x / 1.66 + .5, c.y / 1.66 + .5
    p.location, p.rotation_euler = (0, 0, .95), (0, 0, .25)
    bpy.data.objects.remove(k)
    lamp((-4.2, 2.6, 4.2), (0, 0, .5), 2.4, 560, 0xfff6e6)
    lamp((3.4, -2.4, 3.6), (0, 0, .5), 2, 70, 0xdfeaff)


def field(w, h, k, seed=2):
    r, out = R(seed), np.zeros((h, w), np.float32)
    for i in range(5):
        n = k * 2 ** i
        g = r.random((n + 2, n + 2)).astype(np.float32)
        yy, xx = np.linspace(0, n, h, endpoint=False), np.linspace(0, n, w, endpoint=False)
        y0, x0 = yy.astype(int), xx.astype(int)
        fy, fx = (yy - y0)[:, None], (xx - x0)[None]
        fy, fx = fy * fy * (3 - 2 * fy), fx * fx * (3 - 2 * fx)
        out += ((g[y0][:, x0] * (1 - fx) + g[y0][:, x0 + 1] * fx) * (1 - fy) + (g[y0 + 1][:, x0] * (1 - fx) + g[y0 + 1][:, x0 + 1] * fx) * fy) / 2 ** i
    return (out - out.min()) / (out.max() - out.min())


@scene
def leaf():
    stage((-.5, -2.1, 3.3), (.03, .06, 0), 66, 3.4, (0, -.15, .1), exposure=-.1)
    sky([(0, 0x0c1c04), (.4, 0x1e4208), (.7, 0x7cb030), (1, 0xf0ffc8)], .55)

    def f(x, y):
        t = y / 2.7 + .5
        k = max(.0, math.sin(math.pi * min(1, t ** .82))) ** .74 * .86 * (1 + .01 * math.sin(t * 90))
        a = x / .5
        side = abs(a)
        vein = .030 * math.exp(-(side * k / .030) ** 2)
        for i in range(11):
            d = (t - .06 - i * .083) * 2.7 - side * k * .72
            vein += .016 * math.exp(-(d / .022) ** 2) * (1 - side * .6)
        puff = .035 * math.sin((t - .02) * 2 * math.pi * 12 * .5 + side * 2.4) * side * (1 - side) * 2
        cell = .006 * noise.noise((a * k * 16, t * 44, 0))
        return (a * k, (t - .5) * 2.7, .20 * side * k - .28 * (t - .5) ** 2 - vein + puff + cell)
    m, t, b, o = nodes('leaf')
    put(b, Base_Color=rgb(0x3f8f14), Roughness=.30, Coat_Weight=.5, Coat_Roughness=.12, Subsurface_Weight=.35, Subsurface_Scale=.06)
    b.inputs['Subsurface Radius'].default_value = (.4, 1, .1)
    tex(m, 'Noise', 'Base Color', [(.3, 0x2c7a0c), (.55, 0x55a81c), (.8, 0x8ccc3c)], 1.6, 6, .6)
    s = sheet(1.0, 2.7, 200, 420, f, m, 'leaf')
    s.rotation_euler = (math.radians(6), math.radians(-14), math.radians(-38))
    bpy.context.view_layer.update()
    r = R(12)
    g = glass(0xffffff, 0, 1.33)
    for i in range(46):
        q = r.random() ** 2.6
        x, y = r.uniform(-.42, .42), r.uniform(-1.05, 1.15)
        p = s.matrix_world @ Vector(f(x, y))
        rad = .018 + .095 * q
        d = ball(rad, p + Vector((0, 0, rad * .30)), g, 5)
        d.scale = (1, 1, .66)
    p = mesh('dark', [(-9, -9, -2.6), (9, -9, -2.6), (9, 9, -2.6), (-9, 9, -2.6)], [(0, 1, 2, 3)], solid(0x2a5a10, .8), False)
    tex(p.data.materials[0], 'Noise', 'Base Color', [(.35, 0x0c2204), (.52, 0x2e6a10), (.66, 0xa8d048)], .9, 3)
    lamp((-2.4, 2.8, 3.6), (0, 0, 0), .8, 230, 0xfffbe4)
    lamp((2, 3, -1.6), (0, 0, 0), 2, 160, 0xf0ffc0)
    lamp((3, -2, 4), (0, 0, 0), 2.6, 60, 0xe4f2ff)


def heaven(low=0xbfe2f6, high=0x1c62b8, cloud=.52, seed=3, axis=(1, 1)):
    n = field(1024, 1024, 4, seed)
    n2 = field(1024, 1024, 4, seed + 1)
    y, x = np.mgrid[0:1024, 0:1024].astype(np.float32) / 1024
    a = np.array(rgb(high)[:3]) * (1 - y[..., None]) + np.array(rgb(low)[:3]) * y[..., None]
    d = np.clip((n - cloud) / .30, 0, 1)
    d = (d * d * (3 - 2 * d))[..., None]
    lit = np.clip(.78 + .5 * (n - np.roll(n, (14, -10), (0, 1))) * 4, .45, 1.05)[..., None]
    a = a * (1 - d) + np.array([.98, .985, 1.0]) * lit * d
    p = picture(a.astype(np.float32), 60, 60, 1, 0, 1)
    b = p.data.materials[0].node_tree.nodes['Principled BSDF']
    t = p.data.materials[0].node_tree
    im = next(q for q in t.nodes if q.type == 'TEX_IMAGE')
    for l in list(b.inputs['Base Color'].links):
        t.links.remove(l)
    b.inputs['Base Color'].default_value, b.inputs['Specular IOR Level'].default_value = (0, 0, 0, 1), 0
    return p


@scene
def kite():
    stage((0, -7.2, -1.5), (.02, 0, .12), 64, 8, exposure=-.25, **VIVID)
    sky([(0, 0x9cc8e4), (.5, 0x9ed0f0), (1, 0x4a94dc)], .9)
    p = heaven()
    p.rotation_euler, p.location = (math.radians(98), 0, 0), (0, 40, 6)
    pts = {'t': (0, 0, 1.45), 'r': (.92, 0, .42), 'b': (0, 0, -1.42), 'l': (-.92, 0, .42), 'c': (0, -.20, .42)}
    e = []
    for a, b, c in (('t', 'r', 0x2f9a2c), ('t', 'l', 0xe2321a), ('b', 'l', 0x1f6fd6), ('b', 'r', 0xffc21a)):
        m = solid(c, .55)
        put(m.node_tree.nodes['Principled BSDF'], Subsurface_Weight=.0, Sheen_Weight=.3)
        m.node_tree.nodes['Principled BSDF'].inputs['Transmission Weight'].default_value = .0
        m.node_tree.nodes['Principled BSDF'].inputs['Emission Color'].default_value = rgb(c)
        m.node_tree.nodes['Principled BSDF'].inputs['Emission Strength'].default_value = .16
        tex(m, 'Noise', None, [(0, 0), (1, 0xffffff)], 160, 2, .5, bump=.0016)
        A, B, C = (Vector(pts[k]) for k in (a, b, 'c'))
        n = 30
        v, f = [], []
        for i in range(n + 1):
            for j in range(n + 1 - i):
                u, w = i / n, j / n
                q = C + (A - C) * u + (B - C) * w
                k = u * w * (1 - u - w) * 27
                v.append(q + Vector((0, -.13 * k + .012 * math.sin(u * 30 + w * 14) * k, 0)))
        idx = lambda i, j: sum(n + 1 - q for q in range(i)) + j
        for i in range(n):
            for j in range(n - i):
                f.append((idx(i, j), idx(i + 1, j), idx(i, j + 1)))
                if j < n - i - 1:
                    f.append((idx(i + 1, j), idx(i + 1, j + 1), idx(i, j + 1)))
        o = mesh('sail', v, f, m)
        o.modifiers.new('t', 'SOLIDIFY').thickness = .006
        e.append(o)
    rod, hem = solid(0x4a3018, .4, coat=.4), solid(0xf4f4f0, .5)
    e += [tube([pts['t'], (0, .03, .42), pts['b']], .022, rod), tube([pts['l'], (0, .05, .42), pts['r']], .020, rod), tube([pts['t'], pts['r'], pts['b'], pts['l']], .014, hem, closed=True)]
    tail = [(.16 * math.sin(i * .30) * (1 + i * .05) - .012 * i, .0, -1.42 - i * .055) for i in range(44)]
    e.append(tube(tail, .010, hem))
    for i, c in zip(range(5, 44, 7), (0xe2321a, 0xffc21a, 0x1f6fd6, 0x2f9a2c, 0xe2321a, 0xffc21a)):
        x, y, z = tail[i]
        for s in (-1, 1):
            q = flat([(0, 0), (s * .20, .10), (s * .20, -.10)], .012, .004, solid(c, .5))
            q.location, q.rotation_euler = (x, y, z), (math.radians(90), math.radians(12 * s), .2)
            e.append(q)
    g = group(e, (.05, 0, .55), 0, 1)
    g.rotation_euler = (math.radians(-12), math.radians(22), math.radians(14))
    tube([(.05, -.2, .8), (-.3, -3, -.6), (-1.2, -7.5, -3.4)], .004, hem)
    lamp((-5, -6, 7), (0, 0, 0), 1.2, 900, 0xfff4dc)


@scene
def sail():
    stage((0, -13, 1.25), (0, 0, 1.75), 62, 11, exposure=-.55, punch='AgX - Medium High Contrast')
    daylight(9, 332, .22, 2)
    w = solid(0x0a3a4c, .05)
    w.node_tree.nodes['Principled BSDF'].inputs['IOR'].default_value = 1.33
    s = sheet(90, 120, 500, 900, lambda x, y: (x, y + 46, .11 * noise.fractal((x * .32, y * .75, 2), 1., 2.1, 7) + .06 * math.sin(y * .9 + x * .2)), w, 'sea')
    hull = []
    n, m = 40, 14
    for i in range(n + 1):
        t = i / n
        half = .46 * math.sin(math.pi * min(1, .10 + t * .92) * .97) ** .7
        for j in range(m + 1):
            a = math.pi * (j / m - .5)
            hull.append((-1.55 + 3.1 * t + .16 * max(0, (t - .8)) * math.cos(a), half * math.sin(a), .34 + .10 * (2 * t - 1) ** 2 - .56 * math.cos(a) * (.45 + .55 * math.sin(math.pi * min(1, t + .12)))))
    f = [(i * (m + 1) + j, (i + 1) * (m + 1) + j, (i + 1) * (m + 1) + j + 1, i * (m + 1) + j + 1) for i in range(n) for j in range(m)]
    wd = solid(0x7a3c18, .22, coat=1)
    e = [mesh('hull', hull, f, wd)]
    e[0].modifiers.new('t', 'SOLIDIFY').thickness = .04
    e.append(box((2.5, .66, .03), (-.05, 0, .30), mat=solid(0xc89050, .4), bevel=.01))
    e.append(tube([(.12, 0, .2), (.12, 0, 4.1)], .034, solid(0xe8dcc4, .3)))
    e.append(tube([(.12, 0, .80), (-1.5, .16, .78)], .026, solid(0xe8dcc4, .3)))
    cloth = solid(0xfdf8ee, .7)
    cloth.node_tree.nodes['Principled BSDF'].inputs['Subsurface Weight'].default_value = .5
    cloth.node_tree.nodes['Principled BSDF'].inputs['Subsurface Scale'].default_value = .3
    red = solid(0xd8341c, .7)
    for luff, clew, head, k, belly in (((.08, .86), (-1.48, .84), (.08, 4.0), cloth, .30), ((1.52, .56), (.24, .86), (.16, 3.7), red, .26)):
        A, B, C = ((p[0], 0, p[1]) for p in (luff, clew, head))
        q = 30
        v = []
        for i in range(q + 1):
            u = i / q
            for j in range(q + 1):
                t = j / q
                x = A[0] + (B[0] - A[0]) * t
                z = A[2] + (B[2] - A[2]) * t
                x, z = x + (C[0] - x) * u, z + (C[2] - z) * u
                leech = .10 * math.sin(math.pi * u) * t
                v.append((x - leech * (1 if k is cloth else 0), belly * math.sin(math.pi * t) * (1 - u) ** .6 + .02, z))
        e.append(mesh('sail', v, [(i * (q + 1) + j, i * (q + 1) + j + 1, (i + 1) * (q + 1) + j + 1, (i + 1) * (q + 1) + j) for i in range(q) for j in range(q)], k))
    g = group(e, (0, 0, .10), 0, 1)
    g.rotation_euler = (math.radians(-7), 0, math.radians(-18))


@scene
def marbles():
    stage((-.6, -4.0, 2.3), (.05, .22, .42), 62, 3.2, (0, -.5, .5), exposure=-.1, **VIVID)
    sky([(0, 0x2a2c30), (.5, 0x8a94a0), (.62, 0xf0f4f8), (1, 0xffffff)], .55)
    p = mesh('t', [(-9, -9, 0), (9, -9, 0), (9, 12, 0), (-9, 12, 0)], [(0, 1, 2, 3)], solid(0xc9cdd2, .30, coat=.5), False)
    r = R(6)
    for x, y, q, c in ((0, -.35, .56, (0xff7a14, 0xffd21a, 0xe02a10)), (-.98, .38, .48, (0x1c74e8, 0x7ee0ff, 0xf4f8ff)), (.98, .36, .50, (0x2f9e22, 0xc8f04a, 0xf4f8ff)), (.18, 1.35, .52, (0xc81c5c, 0xff8ac0, 0xfff0f8)), (-1.55, 1.75, .48, (0x6a2ad8, 0xb49cff, 0xffffff)), (1.75, 1.85, .54, (0xffc814, 0xfff0a0, 0xff8a1a))):
        ball(q, (x, y, q), glass(0xffffff, 0, 1.50), 6)
        e = []
        for i, k in enumerate(c):
            m = solid(k, .3)
            put(m.node_tree.nodes['Principled BSDF'], Emission_Strength=.12)
            m.node_tree.nodes['Principled BSDF'].inputs['Emission Color'].default_value = rgb(k)
            ph = i * 2 * math.pi / 3
            e.append(sheet(1, 1, 24, 60, lambda a, b: ((.02 + .25 * (a + .5)) * q * 2 * math.cos(ph + b * 5.4 + a * .8) * math.cos(b * 2.7) ** .8, (.02 + .25 * (a + .5)) * q * 2 * math.sin(ph + b * 5.4 + a * .8) * math.cos(b * 2.7) ** .8, b * q * 1.50), m))
        g = group(e, (x, y, q))
        g.rotation_euler = tuple(r.uniform(-1, 1, 3))
    lamp((-3.4, 3.2, 4.6), (0, 0, .3), 1.4, 420, 0xfffaf0)
    lamp((3.6, -2, 4), (0, 0, .3), 2, 90, 0xe8f2ff)


@scene
def balloon():
    stage((0, -11.4, -.9), (0, 0, -.02), 62, 11, exposure=-.25, **VIVID)
    sky([(0, 0xbcd8ea), (.5, 0xc4e2f4), (1, 0x3f86d0)], .75)
    p = heaven(0xd4ecf8, 0x2a78cc, .56, 21)
    p.rotation_euler, p.location = (math.radians(90), 0, 0), (0, 50, 4)
    v, t, b, o = nodes('silk')
    put(b, Roughness=.42, Sheen_Weight=.2)
    c, x, n, r, k = (t.nodes.new(f'ShaderNode{q}') for q in ('TexCoord', 'SeparateXYZ', 'Math', 'MapRange', 'ValToRGB'))
    n.operation = 'ARCTAN2'
    r.inputs['From Min'].default_value, r.inputs['From Max'].default_value = -math.pi, math.pi
    k.color_ramp.interpolation = 'CONSTANT'
    l = t.links.new
    m = t.nodes.new('ShaderNodeMath')
    m.operation, m.inputs[1].default_value = 'MULTIPLY', 4
    fr = t.nodes.new('ShaderNodeMath')
    fr.operation = 'FRACT'
    l(c.outputs['Object'], x.inputs[0]), l(x.outputs[1], n.inputs[0]), l(x.outputs[0], n.inputs[1]), l(n.outputs[0], r.inputs[0]), l(r.outputs[0], m.inputs[0]), l(m.outputs[0], fr.inputs[0]), l(fr.outputs[0], k.inputs[0]), l(k.outputs[0], b.inputs[0]), l(k.outputs[0], b.inputs['Emission Color'])
    b.inputs['Emission Strength'].default_value = .10
    e = k.color_ramp.elements
    cs = (0xe2321a, 0xff8a14, 0xffd01c, 0x3a9e2c, 0x1f74d8, 0x6a36c8)
    e[0].position, e[0].color, e[1].position, e[1].color = 0, rgb(cs[0]), 1 / 6, rgb(cs[1])
    for i in range(2, 6):
        e.new(i / 6).color = rgb(cs[i])
    prof = curve([(.02, 2.55), (.6, 2.48), (1.25, 2.16), (1.72, 1.55), (1.86, .85), (1.66, .10), (1.18, -.70), (.70, -1.30), (.42, -1.62)], 10)
    G, N = 24, 192
    vs = []
    for q, z in prof:
        for i in range(N):
            a = 2 * math.pi * i / N
            g = abs(math.sin(a * G / 2)) ** .6
            rr = q * (.955 + .055 * g)
            vs.append((rr * math.cos(a), rr * math.sin(a), z))
    fs = [(j * N + i, j * N + (i + 1) % N, (j + 1) * N + (i + 1) % N, (j + 1) * N + i) for j in range(len(prof) - 1) for i in range(N)]
    a = mesh('envelope', vs, fs, v)
    w = solid(0x8a5a2c, .6)
    tex(w, 'Checker', 'Base Color', [(0, 0x6a3e18), (1, 0xb07a40)], 40)
    bk = box((.52, .52, .42), (0, 0, -2.62), mat=w, bevel=.05)
    rim = [tube([(.27 * sx, .27 * sy, -2.40) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))], .035, solid(0x4a2810, .5), closed=True)]
    ropes = [tube([(.25 * sx, .25 * sy, -2.42), (.30 * sx, .30 * sy, -1.60)], .010, solid(0x2a2018, .6)) for sx in (-1, 1) for sy in (-1, 1)]
    fire = ball(.09, (0, 0, -1.72), glow(0xffb040, 9), 3)
    fire.scale = (.7, .7, 2)
    g = group([a, bk, fire, *rim, *ropes], (0, 0, .08), 20)
    g.scale = (.98,) * 3
    lamp((-9, -9, 9), (0, 0, 0), 2.4, 4200, 0xfff2dc)


@scene
def robot():
    stage((-1.1, -5.6, 1.8), (.02, 0, 1.30), 62, 4, exposure=-.25, **VIVID)
    sky([(0, 0x3a1c10), (.45, 0xa85a30), (.6, 0xf0c090), (1, 0xffffff)], .6)
    p = mesh('floor', [(-9, -9, 0), (9, -9, 0), (9, 12, 0), (-9, 12, 0)], [(0, 1, 2, 3)], solid(0xf0a050, .5), False)
    q = mesh('wall', [(-9, 5, 0), (9, 5, 0), (9, 5, 9), (-9, 5, 9)], [(0, 1, 2, 3)], solid(0xf8b86c, .8), False)
    t, d, r, y, c = gloss(0x3fa8c4, 1, .24, .35), gloss(0x1c6884, 1, .25, .4), gloss(0xe0361c, 1, .2), gloss(0xffc21a, 1, .2), chrome(0xe4e8ec, .16)
    box((1.16, .74, .92), (0, 0, 1.02), mat=t, bevel=.09, seg=10)
    box((.98, .72, .70), (0, 0, 1.92), mat=t, bevel=.12, seg=10)
    for x in (-1, 1):
        e = ball(.155, (x * .22, -.33, 1.98), glass(0xffffff, 0, 1.45), 5)
        lathe([(.15, 0), (.19, 0), (.19, .06), (.15, .06), (.15, 0)], c, at=(x * .22, -.33, 1.98)).rotation_euler = (math.radians(90), 0, 0)
        ball(.10, (x * .22, -.30, 1.98), glow(0xffd860, 5), 4)
        lathe([(0, 0), (.13, 0), (.13, .09), (.07, .11), (0, .11)], r, at=(x * .49, 0, 1.96)).rotation_euler = (0, math.radians(90 * x), 0)
        tube([(x * .60, 0, 1.30), (x * .80, 0, 1.22), (x * .86, -.05, .98), (x * .84, -.22, .80)], .085, c)
        for k in range(6):
            f = k / 5
            o = lathe([(.085 + .022 * math.cos(a), .022 * math.sin(a)) for a in [i / 12 * 2 * math.pi for i in range(13)]], d, 32, at=(x * (.70 + .15 * f), -.02 * f, 1.27 - .30 * f))
            o.rotation_euler = (0, math.radians(90 * x * (1 - f)), 0)
        tube([(x * .84 + .10 * math.sin(a), -.27 - .10 * math.cos(a), .76) for a in [math.pi * (-.75 + 1.5 * i / 16) for i in range(17)]], .045, r)
        box((.36, .56, .20), (x * .30, -.05, .10), mat=r, bevel=.07, seg=8)
        lathe([(0, 0), (.13, 0), (.13, .44), (0, .44)], c, at=(x * .30, 0, .16))
    tube([(0, 0, 2.25), (0, 0, 2.52)], .024, c)
    ball(.075, (0, 0, 2.58), r)
    for i in range(5):
        box((.055, .05, .15), (-.18 + i * .09, -.355, 1.70), mat=d if i % 2 else c, bevel=.012)
    box((.76, .05, .52), (0, -.37, 1.08), mat=c, bevel=.03)
    box((.68, .05, .44), (0, -.385, 1.08), mat=solid(0x12242c, .2, coat=1), bevel=.02)
    lathe([(0, 0), (.15, 0), (.15, .02), (0, .02)], y, at=(-.16, -.405, 1.12)).rotation_euler = (math.radians(90), 0, 0)
    box((.012, .02, .13), (-.13, -.435, 1.16), (0, math.radians(28), 0), mat=r, bevel=.004)
    for i, k in enumerate((0xff4a2c, 0xffc61c, 0x5cd83c)):
        ball(.052, (.10 + i * .12, -.41, 1.20), glow(k, 2.2), 4)
    for i in range(3):
        ball(.034, (.12 + i * .11, -.41, 1.00), c, 4)
    lamp((-4, -3.4, 5), (0, 0, 1), 2, 520, 0xfff4e4)
    lamp((4, 1.6, 3), (0, 0, 1), 2, 200, 0xffd8b0)


@scene
def stones():
    stage((0, -6.2, 1.55), (0, 0, .98), 66, 3.2, (0, -.4, 1), exposure=.05)
    sky([(0, 0x1c3a3a), (.46, 0x4a8a86), (.54, 0xc4e4dc), (.75, 0xf0faf6), (1, 0xffffff)], .7)
    w = solid(0x0c2a2c, .02)
    w.node_tree.nodes['Principled BSDF'].inputs['IOR'].default_value = 1.33
    sheet(40, 40, 400, 400, lambda x, y: (x, y + 8, .010 * math.sin(9 * math.hypot(x, y + 8)) * math.exp(-.30 * math.hypot(x, y + 8)) + .006 * noise.noise((x, y * 2, 0))), w, 'pool')
    r = R(8)
    z = -.06
    for i, (a, h, c) in enumerate(((1.10, .30, 0x3c4246), (.84, .25, 0x7a7468), (.62, .22, 0x2c3236), (.44, .17, 0xa89c8a), (.28, .13, 0x4a5054))):
        m = solid(c, .34, coat=.45)
        lo = c
        tex(m, 'Noise', 'Base Color', [(.25, lo), (.55, lo), (.68, min(0xffffff, lo + 0x1c1a18))], 14, 8, .75, bump=.006)
        b = ball(1, (0, 0, 0), m, 6)
        q = r.uniform(0, 50)
        for p in b.data.vertices:
            n = noise.noise((p.co.x * 1.1 + q, p.co.y * 1.1, p.co.z))
            p.co = p.co * (1 + .10 * n)
        b.scale = (a, a * r.uniform(.80, .95), h)
        z += h * .96
        b.location = (r.uniform(-.05, .05), 0, z)
        b.rotation_euler = (r.uniform(-.04, .04), r.uniform(-.05, .05), r.uniform(0, 3))
        z += h * .90
    k = sheet(1, 1, 30, 60, lambda x, y: (.20 * x * 2 * math.sin(math.pi * (y + .5)) ** .7, .62 * y, .05 * math.cos(x * 5) + .10 * (y * y) * 2 + .012 * math.exp(-(x * 26) ** 2)), solid(0x4fae1c, .35, coat=.6))
    k.location, k.rotation_euler = (.10, -.05, z + .05), (.10, .1, 1.1)
    lamp((-4, 1.5, 5), (0, 0, 1), 2.4, 420, 0xf8fff8)
    lamp((4, -2, 3), (0, 0, 1), 2, 70, 0xe0f4ff)


@scene
def duck():
    stage((-1.6, -5.0, 1.5), (-.06, 0, .72), 64, 3.2, (0, -.4, .9), exposure=-.3, **VIVID)
    sky([(0, 0x1a5a8a), (.45, 0x6ab8dc), (.6, 0xd8f0fa), (1, 0xffffff)], .7)
    w = solid(0x4ab4dc, .03)
    w.node_tree.nodes['Principled BSDF'].inputs['IOR'].default_value = 1.33
    sheet(30, 30, 300, 300, lambda x, y: (x, y + 6, .018 * math.sin(7 * math.hypot(x, y + 6)) * math.exp(-.35 * math.hypot(x, y + 6)) + .025 * noise.noise((x * .8, y * .8, 4))), w, 'bath')
    y = solid(0xffc80c, .22, coat=1)
    put(y.node_tree.nodes['Principled BSDF'], Subsurface_Weight=.25, Subsurface_Scale=.12)
    d = bpy.data.metaballs.new('duck')
    d.resolution = d.render_resolution = .035
    o = link(bpy.data.objects.new('duck', d))
    d.materials.append(y)
    for (x, yy, z), (sx, sy, sz), q in (((0, 0, .30), (1.02, .78, .50), 1), ((-.42, 0, .98), (.50, .47, .47), 1), ((.70, 0, .52), (.36, .34, .28), 1), ((1.02, 0, .74), (.20, .22, .14), 1), ((-.28, 0, .62), (.40, .38, .30), 1)):
        e = d.elements.new(type='ELLIPSOID')
        e.co, e.size_x, e.size_y, e.size_z, e.radius, e.stiffness = (x, yy, z), sx, sy, sz, 1.28, 3
    for s in (-1, 1):
        e = d.elements.new(type='ELLIPSOID')
        e.co, e.size_x, e.size_y, e.size_z, e.radius, e.stiffness = (.22, s * .66, .42), .50, .13, .26, 1.2, 3
    k = solid(0xff6a10, .22, coat=1)
    for z, h, t in ((1.00, .075, 6), (.91, .055, -10)):
        b = ball(1, (-.98, 0, z), k, 5)
        b.scale, b.rotation_euler = (.27, .22, h), (0, math.radians(t), 0)
    for s in (-1, 1):
        ball(.088, (-.72, s * .345, 1.16), solid(0xffffff, .1, coat=1), 4)
        ball(.066, (-.765, s * .372, 1.165), solid(0x080808, .05, coat=1), 4)
    bpy.context.view_layer.update()
    r = R(3)
    g = tinted((.97, .99, 1), .02, 1.02)
    for i in range(46):
        a, q = r.uniform(0, 6.283), r.uniform(1.15, 2.6)
        m = r.uniform(.04, .17)
        f = solid(0xffffff, .0)
        f.node_tree.nodes['Principled BSDF'].inputs['Alpha'].default_value = .10
        f.node_tree.nodes['Principled BSDF'].inputs['Coat Weight'].default_value = 1
        ball(m, (q * math.cos(a), q * math.sin(a) * .8 + .2, m * .35), f, 4)
    lamp((-3.4, -2.6, 4.8), (0, 0, .6), 1.8, 420, 0xfffaf0)
    lamp((3.6, 2, 3), (0, 0, .6), 2, 140, 0xe0f4ff)


NAMES = {'default': 'flower', 'ball': 'ball_'}
if __name__ == '__main__':
    out, SIZE, SAMPLES = ARGS[0], int(ARGS[1]), int(ARGS[2])
    for n in ARGS[3:] or ['default', 'chess', 'ball', 'cup', 'leaf', 'kite', 'sail', 'marbles', 'balloon', 'robot', 'stones', 'duck']:
        try:
            SCENES[NAMES.get(n, n)]()
            shoot(f'{out}/{n}.png')
            print('MADE', n)
        except Exception:
            import traceback
            traceback.print_exc()
