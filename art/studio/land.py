import sys, os, subprocess
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from kit import *

SCENES = {}
rng = np.random.default_rng


def scene(f):
    SCENES[f.__name__] = f
    return f


def smooth(a, b, t):
    t = np.clip((t - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


class Noise:
    def __init__(self, seed, n=512):
        self.g, self.n = rng(seed).random((n, n)).astype(np.float32) * 2 - 1, n

    def one(self, x, y):
        i, j = np.floor(x).astype(np.int64), np.floor(y).astype(np.int64)
        u, v = (x - i).astype(np.float32), (y - j).astype(np.float32)
        u, v = u * u * u * (u * (u * 6 - 15) + 10), v * v * v * (v * (v * 6 - 15) + 10)
        n, g = self.n, self.g
        a, b, c, d = g[j % n, i % n], g[j % n, (i + 1) % n], g[(j + 1) % n, i % n], g[(j + 1) % n, (i + 1) % n]
        return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v

    def fbm(self, x, y, k=6, gain=.5, lac=2.03, ridge=False):
        out, amp, tot = 0, 1., 0
        for q in range(k):
            n = self.one(x + 17.3 * q, y - 9.1 * q)
            if ridge:
                n = 1 - np.abs(n) * 2
            out, tot = out + n * amp, tot + amp
            x, y, amp = (x * .8 - y * .6) * lac, (x * .6 + y * .8) * lac, amp * gain
        return out / tot


def tool(name, out):
    src = os.path.join(os.path.dirname(os.path.abspath(__file__)), name + '.cpp')
    exe = os.path.join(out, name)
    if not os.path.exists(exe) or os.path.getmtime(exe) < os.path.getmtime(src):
        subprocess.run(['g++', '-O3', '-march=native', '-ffast-math', '-std=c++20', '-pthread', src, '-o', exe], check=True)
    return exe


def twice(a):
    b = np.empty((a.shape[0] * 2, a.shape[1] * 2), np.float32)
    p = np.pad(a, 1, mode='edge')
    c = p[1:-1, 1:-1]
    for i, u in ((0, -1), (1, 1)):
        for j, v in ((0, -1), (1, 1)):
            b[i::2, j::2] = .5625 * c + .1875 * np.roll(p, -u, 0)[1:-1, 1:-1] + .1875 * np.roll(p, -v, 1)[1:-1, 1:-1] + .0625 * np.roll(np.roll(p, -u, 0), -v, 1)[1:-1, 1:-1]
    return b


def carve(name, out, side, up, seed, passes=((512, 150, .05), (1024, 36, .03), (2048, 14, .02)), slope=(1.0, 2.2), creep=5.5e3):
    keep = f'{out}/{name}-{seed}.npy'
    if os.path.exists(keep):
        return np.load(keep)
    exe, g, h = tool('erode', out), Noise(seed), None
    for n, steps, dt in passes:
        q = (np.arange(n) + .5) / n * side
        x, y = np.meshgrid(q, q)
        h = 40 + 30 * g.fbm(x / 2200, y / 2200, 6) if h is None else twice(h) + 6 * g.fbm(x / 300, y / 300, 4)
        lift = up(x, y)
        h = np.where(lift < 0, 0, h)
        hard = np.exp(1.1 * g.fbm(x / 2600 + 9, y / 2600, 5))
        lean = slope[0] + (slope[1] - slope[0]) * smooth(-.32, .34, g.fbm(x / 1500 + 31, y / 1500, 7, .6))
        with open(f'{out}/{name}.in', 'wb') as f:
            for a in (h, lift, hard, lean):
                f.write(a.astype(np.float32).tobytes())
        subprocess.run([exe, f'{out}/{name}.in', f'{out}/{name}.out', str(n), str(side / n), str(steps), str(dt), str(creep)], check=True)
        a = np.fromfile(f'{out}/{name}.out', np.float32).reshape(2, n, n)
        h = a[0]
    np.save(keep, a)
    return a


def sample(a, side, x, y):
    n = a.shape[0]
    u, v = np.clip(x / side * n - .5, 1, n - 3.001), np.clip(y / side * n - .5, 1, n - 3.001)
    i, j = u.astype(np.int64), v.astype(np.int64)
    s, t = (u - i).astype(np.float32), (v - j).astype(np.float32)
    k = lambda f: (((-f + 3) * f - 3) * f + 1, (3 * f - 6) * f * f + 4, ((-3 * f + 3) * f + 3) * f + 1, f ** 3)
    out = 0
    for q, b in enumerate(k(t)):
        out = out + b * sum(c * a[j + q - 1, i + p - 1] for p, c in enumerate(k(s)))
    return out / 36


def half(p):
    p = p.astype(np.float32)
    return (p[::2, ::2] + p[1::2, ::2] + p[::2, 1::2] + p[1::2, 1::2]) / 4


def tone(p, deep=.55, white=.38, dim=.10):
    p = p.astype(np.float32)
    grey = p.mean(-1, keepdims=True)
    blue = smooth(.10, .55, (p[..., 2:] - p[..., :1]) / np.maximum(p[..., 2:], 1e-4))
    return np.maximum(grey + (p - grey) * (1 + deep * blue), 0) * (1 + white * (1 - blue) * smooth(.25, 1.1, grey) - dim * blue)


def sample2(a, u, v):
    h, w = a.shape
    u, v = np.clip(u - .5, 1, w - 3.001), np.clip(v - .5, 1, h - 3.001)
    i, j = u.astype(np.int64), v.astype(np.int64)
    s, t = (u - i).astype(np.float32), (v - j).astype(np.float32)
    k = lambda f: (((-f + 2) * f - 1) * f / 2, ((3 * f - 5) * f * f + 2) / 2, ((-3 * f + 4) * f + 1) * f / 2, (f - 1) * f * f / 2)
    return sum(b * sum(c * a[j + q - 1, i + p - 1] for p, c in enumerate(k(s))) for q, b in enumerate(k(t)))


def lie(x, y, z, m, name='land'):
    h, w = x.shape
    v = np.stack([x, y, z], -1).reshape(-1, 3).astype(np.float32)
    i = np.arange((h - 1) * w).reshape(h - 1, w)[:, :-1]
    f = np.stack([i, i + 1, i + w + 1, i + w], -1).reshape(-1, 4).astype(np.int32)
    d = bpy.data.meshes.new(name)
    d.vertices.add(len(v)), d.vertices.foreach_set('co', v.ravel())
    d.loops.add(f.size), d.loops.foreach_set('vertex_index', f.ravel())
    d.polygons.add(len(f)), d.polygons.foreach_set('loop_start', np.arange(0, f.size, 4, dtype=np.int32))
    d.update(calc_edges=True)
    d.shade_smooth()
    if m:
        d.materials.append(m)
    return link(bpy.data.objects.new(name, d))


def fan(near, far, rows, cols, half=.86):
    r = near * (far / near) ** np.linspace(0, 1, rows)[:, None]
    a = np.tan(np.linspace(-half, half, cols))[None]
    return (r * a).astype(np.float64), np.broadcast_to(r, (rows, cols)).astype(np.float64)


class Shade:
    def __init__(self, m):
        self.t, self.m = m.node_tree, m
        self.b = next(n for n in self.t.nodes if n.type == 'BSDF_PRINCIPLED')
        self.o = next(n for n in self.t.nodes if n.type == 'OUTPUT_MATERIAL')

    def n(self, kind, **k):
        q = self.t.nodes.new('ShaderNode' + kind)
        for a, v in k.items():
            setattr(q, a, v)
        return q

    def l(self, a, b):
        self.t.links.new(a, b)
        return b

    def at(self, scale=(1, 1, 1), space='Object'):
        c, p = self.n('TexCoord'), self.n('Mapping')
        p.inputs['Scale'].default_value = scale if isinstance(scale, tuple) else (scale,) * 3
        self.l(c.outputs[space], p.inputs[0])
        return p.outputs[0]

    def noise(self, scale, detail=6, rough=.55, stretch=(1, 1, 1), warp=0, where=None):
        q = self.n('TexNoise')
        q.inputs['Scale'].default_value, q.inputs['Detail'].default_value, q.inputs['Roughness'].default_value, q.inputs['Distortion'].default_value = scale, detail, rough, warp
        self.l(where or self.at(stretch), q.inputs['Vector'])
        return q.outputs[0]

    def ramp(self, a, *stops, ease='LINEAR'):
        q = self.n('ValToRGB')
        e = q.color_ramp.elements
        q.color_ramp.interpolation = ease
        while len(e) > 1:
            e.remove(e[0])
        col = lambda c: rgb(c) if isinstance(c, int) else (c, c, c, 1)
        e[0].position, e[0].color = stops[0][0], col(stops[0][1])
        for p, c in stops[1:]:
            e.new(p).color = col(c)
        self.l(a, q.inputs[0])
        return q.outputs[0]

    def math(self, op, a, b=None, c=None):
        q = self.n('Math', operation=op)
        for i, v in enumerate((a, b, c)):
            if v is None:
                continue
            if isinstance(v, (int, float)):
                q.inputs[i].default_value = v
            else:
                self.l(v, q.inputs[i])
        return q.outputs[0]

    def mix(self, k, a, b, how='MIX'):
        q = self.n('Mix', data_type='RGBA', blend_type=how)
        for i, v in ((0, k), (6, a), (7, b)):
            if isinstance(v, int) and i:
                q.inputs[i].default_value = rgb(v)
            elif isinstance(v, (int, float)):
                q.inputs[i].default_value = v if i == 0 else (v, v, v, 1)
            else:
                self.l(v, q.inputs[i])
        return q.outputs[2]

    def bump(self, h, dist, strength=1., normal=None):
        q = self.n('Bump')
        q.inputs['Distance'].default_value, q.inputs['Strength'].default_value = dist, strength
        self.l(h, q.inputs['Height'])
        if normal:
            self.l(normal, q.inputs['Normal'])
        return q.outputs[0]

    def out(self, a, socket):
        self.l(a, self.b.inputs[socket])
        return self

    def far(self):
        p = self.n('LightPath')
        return self.math('MULTIPLY', p.outputs['Ray Length'], p.outputs['Is Camera Ray'])

    def slope(self):
        g, s = self.n('NewGeometry'), self.n('SeparateXYZ')
        self.l(g.outputs['Normal'], s.inputs[0])
        return s.outputs[2]

    def haze(self, density, tint=None, sky=None, low=None):
        e, x = self.n('Emission'), self.n('MixShader')
        k = self.math('MULTIPLY', self.far(), -density)
        if low:
            g, s = self.n('NewGeometry'), self.n('SeparateXYZ')
            self.l(g.outputs['Position'], s.inputs[0])
            top, amount = low
            f = self.math('ADD', 1, self.math('MULTIPLY', self.math('EXPONENT', self.math('MULTIPLY', s.outputs[2], -1 / top)), amount))
            k = self.math('MULTIPLY', k, f)
        self.l(self.math('SUBTRACT', 1, self.math('EXPONENT', k)), x.inputs[0])
        if sky:
            g, s, c = self.n('NewGeometry'), self.n('SeparateXYZ'), self.n('CombineXYZ')
            self.l(g.outputs['Incoming'], s.inputs[0])
            for i in (0, 1):
                self.l(self.math('MULTIPLY', s.outputs[i], -1), c.inputs[i])
            c.inputs[2].default_value = sky.get('lift', .03)
            q = self.n('TexSky')
            for a, v in sky['set'].items():
                setattr(q, a, v)
            q.sun_disc = False
            self.l(c.outputs[0], q.inputs[0])
            self.l(q.outputs[0], e.inputs[0])
            e.inputs[1].default_value = sky['power']
        else:
            e.inputs[0].default_value, e.inputs[1].default_value = rgb(tint[0]), tint[1]
        s = self.b.outputs[0]
        self.l(s, x.inputs[1]), self.l(e.outputs[0], x.inputs[2]), self.l(x.outputs[0], self.o.inputs[0])
        return self


def mist(self, eye_z, layers, sky, lift=.05, cool=.45):
    g, p, x, tot = self.n('NewGeometry'), self.n('SeparateXYZ'), self.n('MixShader'), None
    self.l(g.outputs['Position'], p.inputs[0])
    rise = self.math('ADD', p.outputs[2], .013 - eye_z)
    wave = self.math('MULTIPLY', self.math('SUBTRACT', self.noise(.0011, 5, .55), .5), 150)
    part = []
    for i, (rho, top) in enumerate(layers):
        q = self.math('SUBTRACT', p.outputs[2], wave) if i else p.outputs[2]
        k = self.math('SUBTRACT', math.exp(-eye_z / top), self.math('EXPONENT', self.math('MULTIPLY', q, -1 / top)))
        part.append(self.math('MAXIMUM', self.math('MULTIPLY', self.math('DIVIDE', k, rise), rho * top), 0))
    tot = self.math('ADD', *part)
    self.l(self.math('SUBTRACT', 1, self.math('EXPONENT', self.math('MULTIPLY', self.math('MULTIPLY', self.far(), tot), -1))), x.inputs[0])
    s, tones = self.n('SeparateXYZ'), []
    self.l(g.outputs['Incoming'], s.inputs[0])
    for up_ in (lift, cool):
        c, q = self.n('CombineXYZ'), self.n('TexSky')
        for i in (0, 1):
            self.l(self.math('MULTIPLY', s.outputs[i], -1), c.inputs[i])
        c.inputs[2].default_value = up_
        for a, v in sky['set'].items():
            setattr(q, a, v)
        q.sun_disc = False
        self.l(c.outputs[0], q.inputs[0])
        tones.append(q.outputs[0])
    e = self.n('Emission')
    self.l(self.mix(self.math('MULTIPLY', self.math('DIVIDE', part[1], self.math('ADD', tot, 1e-9)), .55), *tones), e.inputs[0])
    e.inputs[1].default_value = sky['power']
    self.l(self.b.outputs[0], x.inputs[1]), self.l(e.outputs[0], x.inputs[2]), self.l(x.outputs[0], self.o.inputs[0])
    return self


Shade.mist = mist


def heavens(high, side, power, size=.545, sun=1., plate=None, **k):
    t = bpy.context.scene.world.node_tree
    t.nodes.clear()
    o, b, q = (t.nodes.new(f'ShaderNode{n}') for n in ('OutputWorld', 'Background', 'TexSky'))
    s = dict(sun_elevation=math.radians(high), sun_rotation=math.radians(side), sun_size=math.radians(size), sun_intensity=sun, **k)
    for a, v in s.items():
        setattr(q, a, v)
    b.inputs[1].default_value = power
    t.links.new(q.outputs[0], b.inputs[0]), t.links.new(b.outputs[0], o.inputs[0])
    return {'set': s, 'power': power}


def frame(samples, look='AgX - Medium High Contrast', exposure=0., view='AgX', clear=False, limit=.012):
    s = start(W, H, samples, view, look, clear, limit)
    s.view_settings.exposure = exposure
    s.render.use_persistent_data = False
    return s


EXPOSE = float(os.environ.get('EXPOSE', .1))
SPOT = [float(v) for v in os.environ['SPOT'].split(',')] if os.environ.get('SPOT') else None


@scene
def dunes():
    frame(SAMPLES, exposure=-.15)
    ox, oy, yaw, up_, tilt, sun = SPOT or (150, 60, 60, 16, -5, 310)
    air = heavens(13, sun, .11)
    near, far, rows, cols = 6, 5200, 2700, 2500
    x, y = fan(near, far, rows, cols)
    c0, s0 = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    a, b = Noise(3), Noise(8)

    def height(x, y):
        w = a.fbm(x / 260, y / 260, 3) * 150 + a.fbm(x / 70, y / 70, 2) * 14
        u = (x * .50 + y * .866 + w) / 170
        p = u - np.floor(u)
        c = .74
        rise = np.sin(np.clip(p / c, 0, 1) * np.pi / 2) ** 1.55
        fall = 1 - np.clip((p - c) / (1 - c), 0, 1)
        q = np.where(p < c, rise, fall ** 1.06)
        big = .45 + .75 * smooth(-.35, .5, b.fbm(x / 420 + 5, y / 420, 2))
        z = q * 27 * big
        u2 = (x * .20 + y * .98 + a.fbm(x / 60 + 40, y / 60, 2) * 34) / 42
        p2 = u2 - np.floor(u2)
        z += np.where(p2 < .7, np.sin(p2 / .7 * np.pi / 2) ** 1.6, 1 - (p2 - .7) / .3) * 2.6 * smooth(.92, .25, p) * big
        return z + b.fbm(x / 900, y / 900, 2) * 16
    step, z = (far / near) ** (1 / (rows - 1)), 0
    for q in np.linspace(-1.05, 1.05, 7):
        k = step ** q
        z = z + (1 - abs(q) / 1.4) * height(x * k * c0 - y * k * s0 + ox, x * k * s0 + y * k * c0 + oy)
    z = z / sum(1 - abs(q) / 1.4 for q in np.linspace(-1.05, 1.05, 7))
    base = height(np.array([[ox]]), np.array([[oy]]))[0, 0]
    m = solid(0xcf8f52, .82, name='sand')
    s = Shade(m)
    tone = s.ramp(s.noise(.02, 5, .6), (.35, 0xb9763c), (.62, 0xd69a5c))
    fine = s.ramp(s.noise(420, 2, .7), (.3, .86), (.7, 1.08))
    s.out(s.mix(1, tone, fine, 'MULTIPLY'), 'Base Color')
    wv = s.n('TexWave', wave_profile='SIN', bands_direction='Y')
    wv.inputs['Scale'].default_value, wv.inputs['Distortion'].default_value, wv.inputs['Detail'].default_value, wv.inputs['Detail Scale'].default_value = 2.0, 13, 4, .32
    s.l(s.at((.55, 1.0, .1)), wv.inputs[0])
    keep = s.math('MULTIPLY', s.math('EXPONENT', s.math('MULTIPLY', s.far(), -.012)), s.ramp(s.noise(.09, 4, .62), (.34, .12), (.60, 1.)))
    flat_ = s.ramp(s.slope(), (.80, 0.), (.90, 1.))
    q = s.n('Bump')
    s.l(wv.outputs[0], q.inputs['Height'])
    s.l(s.math('MULTIPLY', keep, flat_), q.inputs['Strength'])
    q.inputs['Distance'].default_value = .045
    s.out(s.bump(s.noise(160, 4, .7), .004, .7, q.outputs[0]), 'Normal')
    s.b.inputs['Sheen Weight'].default_value = .12
    s.haze(.00012, sky={**air, 'lift': .02})
    lie(x, y, z, m)
    eye((0, 0, base + up_), (0, 100, base + up_ + tilt), 31)


SMOKY = 36000


def smoky(x, y):
    g = Noise(23)
    x = x - SMOKY / 2
    q = y + 700 * g.fbm(x / 6000, y / 6000, 4) + 160 * g.fbm(x / 1300, y / 1300 + 4, 4)
    river = np.min([np.abs(q - c - k * x) for c, k in ((-500, .30), (2300, .42), (4500, .30), (7300, .44), (11300, .32), (17000, .40), (24500, .34), (34500, .3))], 0)
    return np.where(river < 45, -1, 66 * (1 + 1.1 * g.fbm(x / 2600 + 8, y / 2600, 5)) * (1 + y / 26000) * (1 + 3.0 * smooth(2100, 800, q)))


def grove(kids, r, n, size, lean, tall, name):
    v, f, k, o = [], [], [], 0
    for _ in range(n):
        d = kids[r.integers(len(kids))].data
        p, q, m = np.empty(len(d.vertices) * 3, np.float32), np.empty(len(d.loops), np.int32), np.empty(len(d.polygons), np.int32)
        d.vertices.foreach_get('co', p), d.loops.foreach_get('vertex_index', q), d.polygons.foreach_get('material_index', m)
        a, s, (x, y) = r.uniform(0, 6.283), r.uniform(*tall), r.uniform(-size, size, 2)
        p = p.reshape(-1, 3) * s
        v.append(np.stack([p[:, 0] * math.cos(a) - p[:, 1] * math.sin(a) + x, p[:, 0] * math.sin(a) + p[:, 1] * math.cos(a) + y, p[:, 2] - lean * x - .5], -1))
        f.append(q + o), k.append(m)
        o += len(p)
    v, f = np.concatenate(v), np.concatenate(f)
    d = bpy.data.meshes.new(name)
    d.vertices.add(len(v)), d.vertices.foreach_set('co', v.ravel())
    d.loops.add(len(f)), d.loops.foreach_set('vertex_index', f)
    d.polygons.add(len(f) // 4), d.polygons.foreach_set('loop_start', np.arange(0, len(f), 4, dtype=np.int32))
    for m in kids[0].data.materials:
        d.materials.append(m)
    d.polygons.foreach_set('material_index', np.concatenate(k))
    d.update(calc_edges=True)
    return link(bpy.data.objects.new(name, d))


def fir(r, i, leaf, bark, full=1., count=330):
    p, k = [], []
    gaps = Noise(500 + i)

    def strip(a, b, wa, wb, m=0):
        p.append(np.stack([a - wa, a + wa, b + wb, b - wb], 1)), k.append(np.full(len(a), m, np.int32))
    for j in range(count):
        t0 = (j + r.random()) / count
        h = .02 + .965 * t0 ** .80
        if h < .9 and r.random() > full:
            continue
        a = j * 2.399963 + r.normal(0, .4)
        out = np.array([math.cos(a), math.sin(a), 0])
        side = np.array([-out[1], out[0], 0])
        bulk = .74 + .75 * float(gaps.fbm(np.array([math.cos(a) * 1.2 + 4]), np.array([math.sin(a) * 1.2 + h * 9]), 4)[0])
        l = (.150 * (1 - h) ** .74 + .006) * np.clip(bulk, .22, 1.3) * r.uniform(.7, 1.2)
        sag, rise, tip = (.25 + .75 * (1 - h)) * r.uniform(.6, 1.3), r.uniform(.05, .35), r.uniform(.1, .45)
        n = max(5, int(26 * (l / .15) ** .6))
        t = np.linspace(0, 1, n + 1)[:, None]
        q = out * l * t + np.array([0, 0, h]) + np.array([0, 0, l]) * (rise * t - sag * t * t + tip * t ** 4) + side * l * .05 * np.sin(t * r.uniform(3, 7) + r.uniform(0, 6))
        w = side * (.0011 * (1.25 - t) + .0003)
        strip(q[:-1], q[1:], w[:-1], w[1:])
        w = np.array([0, 0, 1]) * (.0011 * (1.25 - t) + .0003)
        strip(q[:-1], q[1:], w[:-1], w[1:])
        u = np.repeat(np.linspace(.10, 1, n * 2), 2)
        g = np.tile([-1., 1.], n * 2)[:, None]
        at = np.stack([np.interp(u, t[:, 0], q[:, c]) for c in range(3)], -1)
        m = len(u)
        d = side * g * r.uniform(.55, 1., (m, 1)) + out * r.uniform(.35, .95, (m, 1)) + np.array([0, 0, -1]) * r.uniform(.05, .75, (m, 1))
        long = l * .34 * (1.12 - .80 * u[:, None]) * r.uniform(.45, 1.35, (m, 1)) + .0015
        b, c = at + d * long * .55, at + d * long + np.array([0, 0, -1]) * long * r.uniform(.0, .55, (m, 1))
        e = np.cross(d, np.array([0, 0, 1.]))
        e /= np.linalg.norm(e, axis=1)[:, None] + 1e-9
        z = e * .6 + np.array([0, 0, .8])
        strip(at, b, z * .0009, z * .0010), strip(b, c, z * .0010, z * .0002)
        for _ in range(3):
            v = r.random((m, 1))
            s = at + (c - at) * v
            f = d * r.uniform(-.1, .5, (m, 1)) + out * r.uniform(.0, .5, (m, 1)) + r.normal(0, .35, (m, 3)) + np.array([0, 0, -1]) * r.uniform(.2, .9, (m, 1))
            strip(s, s + f * long * .40, z * .0010, z * .0002)
    ring = np.array([[math.cos(x * 1.0472), math.sin(x * 1.0472), 0] for x in range(7)])
    for h in np.linspace(0, .975, 14):
        g = lambda z: ring * (.0085 * (1 - z) ** .9 + .0006) + np.array([0, 0, z])
        a, b = g(h), g(h + .075)
        p.append(np.stack([a[:-1], a[1:], b[1:], b[:-1]], 1)), k.append(np.ones(6, np.int32))
    v = np.concatenate(p).reshape(-1, 3)
    d = bpy.data.meshes.new(f'fir{i}')
    d.vertices.add(len(v)), d.vertices.foreach_set('co', v.astype(np.float32).ravel())
    d.loops.add(len(v)), d.loops.foreach_set('vertex_index', np.arange(len(v), dtype=np.int32))
    d.polygons.add(len(v) // 4), d.polygons.foreach_set('loop_start', np.arange(0, len(v), 4, dtype=np.int32))
    d.materials.append(leaf), d.materials.append(bark)
    d.polygons.foreach_set('material_index', np.concatenate(k))
    d.update(calc_edges=True)
    return link(bpy.data.objects.new(f'fir{i}', d))


def cirrus(at, look, lens, sun, over=2):
    f = np.array(look, float) - np.array(at, float)
    f /= np.linalg.norm(f)
    s = np.cross(f, (0, 0, 1))
    s /= np.linalg.norm(s)
    u = np.cross(s, f)
    w, h = W, H * over
    x, y = np.meshgrid(((np.arange(w) + .5) / w - .5) * 36 / lens, (.5 - (np.arange(h) + .5) / h) * 36 / lens * H / W)
    d = f + x[..., None] * s + y[..., None] * u
    d /= np.linalg.norm(d, axis=-1, keepdims=True)
    up_ = np.maximum(d[..., 2], .004)
    far = np.sqrt((6371 * up_) ** 2 + 2 * 6371 * 9 + 81) - 6371 * up_
    px, py = far * d[..., 0], far * d[..., 1]
    c, e = math.cos(.42), math.sin(.42)
    a, b, n, k = px * c + py * e, py * c - px * e, Noise(77), Noise(78)
    b = b + 7 * n.fbm(a / 46, b / 46, 3) + 1.3 * k.fbm(a / 9, b / 9, 3)
    a = a + 9 * k.fbm(a / 40 + 5, b / 40, 3)
    big = n.fbm(a / 64 + 2.4, b / 23 + 1.1, 4)
    fib = k.fbm(a / 17, b / 2.3, 8, .60)
    fine = n.fbm(a / 5, b / .5, 6, .62)
    q = smooth(-.12, .80, big * 1.35 + fib * .75 + .06) * (.72 + .55 * fib + .30 * fine)
    q = np.clip(q, 0, 1.4) * np.exp(-far / 190)
    q = q.reshape(H, over, w).mean(1)
    near = np.clip((d @ np.array(sun)).reshape(H, over, w).mean(1), -1, 1)
    hot = np.exp(-(1 - near) / .035)[..., None]
    lit = np.array([1.05, .30, .18]) * (1 - hot) + np.array([1.5, .80, .42]) * hot
    m = 1 + q[..., None] * lit * 1.25
    return np.dstack([m, np.ones((H, w))]).astype(np.float32)


def pane(plate, at, look, lens, wide=100, low=-3, high=47):
    a = plate.astype(np.float32)[::-1]
    f = np.array(look, float) - np.array(at, float)
    f /= np.linalg.norm(f)
    s = np.cross(f, (0, 0, 1))
    s /= np.linalg.norm(s)
    u = np.cross(s, f)
    x, y = np.meshgrid(((np.arange(W) + .5) / W - .5) * 36 / lens, (.5 - (np.arange(H) + .5) / H) * 36 / lens * H / W)
    d = f + x[..., None] * s + y[..., None] * u
    d /= np.linalg.norm(d, axis=-1, keepdims=True)
    lat, lon = np.degrees(np.arcsin(d[..., 2])), np.degrees(np.arctan2(d[..., 0], d[..., 1]))
    h, w = a.shape[:2]
    k = np.stack([sample2(a[..., c], (lon + wide / 2) / wide * w, (np.maximum(lat, .15) - low) / (high - low) * h) for c in range(3)], -1)
    t = bpy.context.scene.world.node_tree
    b = next(n for n in t.nodes if n.type == 'BACKGROUND')
    q, i, c, p = (t.nodes.new(f'ShaderNode{n}') for n in ('Mix', 'TexImage', 'TexCoord', 'LightPath'))
    q.data_type = 'RGBA'
    i.image, i.extension, i.interpolation = load(np.maximum(k, 0), 'pane'), 'EXTEND', 'Cubic'
    t.links.new(b.inputs[0].links[0].from_socket, q.inputs[6]), t.links.new(i.outputs[0], q.inputs[7]), t.links.new(p.outputs['Is Camera Ray'], q.inputs[0])
    t.links.new(c.outputs['Window'], i.inputs[0]), t.links.new(q.outputs[2], b.inputs[0])


def overlay(m):
    t = bpy.context.scene.world.node_tree
    b = next(n for n in t.nodes if n.type == 'BACKGROUND')
    q, i, c, p = (t.nodes.new(f'ShaderNode{n}') for n in ('Mix', 'TexImage', 'TexCoord', 'LightPath'))
    q.data_type, q.blend_type = 'RGBA', 'MULTIPLY'
    i.image, i.extension, i.interpolation = load(m, 'high'), 'EXTEND', 'Cubic'
    t.links.new(b.inputs[0].links[0].from_socket, q.inputs[6]), t.links.new(i.outputs[0], q.inputs[7]), t.links.new(p.outputs['Is Camera Ray'], q.inputs[0])
    t.links.new(c.outputs['Window'], i.inputs[0]), t.links.new(q.outputs[2], b.inputs[0])


@scene
def dawn():
    frame(SAMPLES, exposure=EXPOSE, look='AgX - High Contrast')
    air = heavens(1.6, 12, .42, size=.6, sun=.25, air_density=1.5, aerosol_density=.9, ozone_density=3.2)
    a, r = carve('smoky', WORK, SMOKY, smoky, 4, slope=(.50, 1.15), creep=8e3)[0], rng(6)
    ground = lambda x, y: sample(a, SMOKY, x + SMOKY / 2, y)
    gx, gy = np.meshgrid(np.linspace(-1600, 1600, 161), np.linspace(700, 1500, 41))
    gz = ground(gx, gy)
    i = np.unravel_index(np.argmax(gz - np.abs(gx) * .03), gz.shape)
    ex, ey = float(gx[i]), float(gy[i]) + 40
    ez = float(ground(np.array([ex]), np.array([ey]))[0]) + 15
    print('EYE', ex, ey, ez, 'top', a.max())
    n = Noise(31)
    x, y = fan(14, 34000, 2100, 2300, .62)
    z = ground(x + ex, y + ey)
    z = z + smooth(40, 500, z) * (9 * n.fbm(x / 160, y / 160, 5))
    rise = (z - ez) / np.hypot(x, y)
    crest = np.maximum.accumulate(rise, 0)
    seen = rise + 24 / np.hypot(x, y) >= crest
    dz = np.gradient(z, axis=0) / np.gradient(y, axis=0)
    dx = np.gradient(z, axis=1) / np.gradient(x, axis=1)
    dy = dz - dx * x / y

    def fog(m):
        return Shade(m).mist(ez, ((1 / 19000., 1300.), (1 / 170., 70.)), air)
    m = solid(0x1c2417, .95, name='floor')
    fog(m)
    lie(x + ex, y + ey, z, m)
    leaf, bark = solid(0x1a2a17, .75, name='needles'), solid(0x2a211b, .9, name='bark')
    s = Shade(leaf)
    q = s.n('ObjectInfo')
    s.out(s.ramp(q.outputs['Random'], (.0, 0x14240f), (.6, 0x24381a), (1, 0x3a4a20)), 'Base Color')
    fog(leaf), fog(bark)
    near = [spruce(r, i, leaf, bark, bark, 0) for i in range(5)]
    slim = [spruce(r, 20 + i, leaf, bark, bark, 0, 150, 4) for i in range(6)]
    tiny = [spruce(r, 40 + i, leaf, bark, bark, 0, 46, 2) for i in range(6)]
    leans = (0, .25, .5, .75)
    mid = [[grove(slim, r, 14, 22, g, (13, 27), f'mid{j}') for _ in range(3)] for j, g in enumerate(leans)]
    far = [[grove(tiny, r, 26, 27, g, (15, 28), f'far{j}') for _ in range(3)] for j, g in enumerate(leans)]
    for o in slim + tiny:
        bpy.data.objects.remove(o)

    def spread(count, lo, hi):
        d = np.sqrt(r.uniform(lo * lo, hi * hi, count))
        i = np.clip(np.searchsorted(y[:, 0], d) - 1, 0, len(y) - 2)
        j = r.integers(1, x.shape[1] - 1, count)
        u = (d - y[i, 0]) / (y[i + 1, 0] - y[i, 0])
        k = seen[i, j] & (z[i, j] > 8)
        px = d * (x[i, j] / y[i, 0]) + (r.random(count) - .5) * d * 5.7e-4
        return np.stack([px + ex, d + ey, z[i, j] * (1 - u) + z[i + 1, j] * u], -1)[k], dx[i, j][k], dy[i, j][k]
    area = lambda lo, hi: math.tan(.62) * (hi * hi - lo * lo)
    p, _, _ = spread(int(area(30, 620) / 42), 30, 620)
    p = p[np.hypot(p[:, 0] - ex, p[:, 1] - ey) > 34]
    p[:, 2] -= .6
    side, away, tall = (p[:, 0] - ex) / (p[:, 1] - ey), p[:, 1] - ey, r.uniform(8, 31, len(p)) * r.uniform(.6, 1, len(p))
    edge = lambda s: -.40 + (.36 - .10 * (s > 0)) * smooth(.12, .55, np.abs(s + .06))
    cap = edge(side) - r.uniform(0, .1, len(p))
    tall = np.minimum(tall, ez + cap * away - p[:, 2])
    k = tall > 5
    sow(near, p[k], tall[k], r, 'near')
    tops = [fir(r, i, leaf, bark, (1, .92, 1, .8, .30)[i]) for i in range(5)]
    side = np.concatenate([r.uniform(-.60, -.14, 26), r.uniform(.16, .60, 20), r.uniform(-.2, .2, 9)])
    top = edge(side) - np.abs(r.normal(0, .075, len(side)))
    tall = r.uniform(19, 31, len(side))
    away = tall / (top + .47)
    away = np.minimum(away, 120)
    sow(tops, np.stack([ex + side * away, ey + away, ez + top * away - tall], -1), tall, r, 'top')
    for name, kids, lo, hi, cell in (('mid', mid, 560, 6200, 30.), ('far', far, 6000, 26000, 50.)):
        p, gx, gy = spread(int(area(lo, hi) / cell ** 2), lo, hi)
        g = np.clip(np.round(np.hypot(gx, gy) / .25), 0, 3).astype(int)
        turn = np.arctan2(-gy, -gx) - math.pi / 4
        print(name, len(p))
        for j in range(4):
            k = g == j
            sow(kids[j], p[k], r.uniform(.85, 1.2, k.sum()), r, f'{name}{j}', turn[k])
    at, look = (ex, ey, ez), (ex + 30, ey + 1000, ez - 92)
    e, q = air['set']['sun_elevation'], air['set']['sun_rotation']
    overlay(cirrus(at, look, 35, (math.sin(q) * math.cos(e), math.cos(q) * math.cos(e), math.sin(e))))
    eye(at, look, 35)


def spruce(r, i, leaf, bark, snow, white=.75, count=520, steps=7):
    v, f, k = [], [], []

    def quad(a, b, c, d, m):
        o = len(v)
        v.extend((a, b, c, d)), f.append((o, o + 1, o + 2, o + 3)), k.append(m)
    lean = r.uniform(.85, 1.2)
    gaps = Noise(300 + i)
    for j in range(count):
        t0 = (j + r.random()) / count
        h = .045 + .945 * t0 ** .82
        a = j * 2.399963 + r.normal(0, .35)
        full = .72 + .62 * float(gaps.fbm(np.array([math.cos(a) * 1.3 + 4]), np.array([math.sin(a) * 1.3 + h * 7]), 3)[0])
        l = ((.180 * (1 - h) ** .78 + .008) * lean) * np.clip(full, .35, 1.25) * r.uniform(.75, 1.15)
        sag, rise, out = (.34 + .60 * (1 - h)) * r.uniform(.6, 1.35), r.uniform(.05, .30), np.array([math.cos(a), math.sin(a), 0])
        side = np.array([-out[1], out[0], 0])
        at = lambda t: out * l * t + np.array([0, 0, h + l * (rise * t - sag * t * t)])
        load = r.random() < white and h < .97
        thick = (520 / count) ** .5
        for t in np.linspace(.18 if steps > 2 else .5, 1, steps):
            p, q = at(t - .82 / max(1, steps - 1)), at(t)
            thin = (.010 * (1.15 - t) + .0025) * thick
            quad(p - side * thin, p + side * thin, q + side * thin * .7, q - side * thin * .7, 0)
            for g in (-1, 1):
                d = side * g * r.uniform(.6, .95) + out * r.uniform(.4, .8) + np.array([0, 0, -r.uniform(.15, .75)])
                e = q + d * l * .36 * (1.15 - .75 * t) * r.uniform(.6, 1.3)
                n = (out * .0052 + np.array([0, 0, .003])) * thick
                quad(q - n, q + n, e + n * .3, e - n * .3, 0)
                if load and r.random() < .55:
                    up = np.array([0, 0, .0035])
                    quad(q - n * 1.2 + up, q + n * 1.2 + up, e + n * .5 + up, e - n * .5 + up, 2)
            if load and r.random() < .85:
                b, up = thin * r.uniform(1.4, 2.6) + .002, np.array([0, 0, .005])
                quad(p - side * b + up * .4, p + side * b + up * .4, q + side * b * .7 + up, q - side * b * .7 + up, 2)
    for j in range(6):
        a, b = j * 1.0472, (j + 1) * 1.0472
        quad(*(np.array([math.cos(x) * w, math.sin(x) * w, z]) for x, w, z in ((a, .012, -.03), (b, .012, -.03), (b, .001, .97), (a, .001, .97))), 1)
    o = mesh(f'spruce{i}', v, f, None, False)
    for m in (leaf, bark, snow):
        o.data.materials.append(m)
    o.data.polygons.foreach_set('material_index', np.array(k, np.int32))
    return o


FJORD = 40000


def fjord(x, y):
    g = Noise(12)
    x = x - FJORD / 2
    d = lambda cx, cy, r: np.exp(-((x - cx) ** 2 + ((y - cy) * 1.15) ** 2) / (r * r))
    shore = 5200 + 1500 * g.fbm(x / 4200, y * 0 + 3, 4) + np.abs(x + 1200) * .10
    m = 26 + 205 * d(4200, 11500, 3300) + 185 * d(-6200, 13500, 3800) + 120 * d(11500, 12500, 4200) + 150 * d(-13500, 12500, 4000) + 90 * smooth(14000, 24000, y)
    return np.where(y < shore, -1, 1.25 * m * (1 + .55 * g.fbm(x / 3500, y / 3500, 4)))


@scene
def aurora():
    frame(SAMPLES, exposure=.35, look='AgX - Medium High Contrast')
    t = bpy.context.scene.world.node_tree
    t.nodes.clear()
    o, b, q = (t.nodes.new(f'ShaderNode{n}') for n in ('OutputWorld', 'Background', 'TexEnvironment'))
    q.image, q.interpolation = load(np.load(f'{WORK}/aurora.npy').astype(np.float32), 'night'), 'Cubic'
    t.links.new(q.outputs[0], b.inputs[0]), t.links.new(b.outputs[0], o.inputs[0])
    bpy.context.scene.world.cycles.sampling_method, bpy.context.scene.world.cycles.sample_map_resolution = 'MANUAL', 1024
    ray, up = t.nodes.new('ShaderNodeLightPath'), t.nodes.new('ShaderNodeMath')
    up.operation, up.inputs[1].default_value, up.inputs[2].default_value = 'MULTIPLY_ADD', .7, 1.
    t.links.new(ray.outputs['Is Diffuse Ray'], up.inputs[0]), t.links.new(up.outputs[0], b.inputs[1])
    d = bpy.data.lights.new('moon', 'SUN')
    d.energy, d.angle, d.color = .60, math.radians(.55), (.80, .90, 1.)
    link(bpy.data.objects.new('moon', d)).rotation_euler = Vector((-.74, -.52, .33)).to_track_quat('Z', 'Y').to_euler()
    n, k, r = Noise(31), Noise(12), rng(8)
    a = carve('fjord', WORK, FJORD, fjord, 3)
    x, y = fan(3600, 32000, 1200, 1800, .80)
    z = sample(a[0], FJORD, x + FJORD / 2, y)
    wash = np.log(np.maximum(sample(a[1], FJORD, x + FJORD / 2, y), 100.))
    rough = smooth(40, 500, z)
    z = z * .72 + rough * (34 * n.fbm(x / 330, y / 330, 6, .55, 2.07, True) + 9 * n.fbm(x / 60, y / 60, 4)) - 3
    m = solid(0xdfe8f2, .65, name='snow')
    s = Shade(m)
    gully = s.n('Attribute', attribute_name='wash')
    k_ = s.math('ADD', s.slope(), s.math('ADD', s.math('MULTIPLY', s.math('SUBTRACT', s.noise(.009, 9, .74), .5), .50), s.math('MULTIPLY', gully.outputs[2], .10)))
    rock = s.ramp(k_, (.66, 0.), (.76, 1.))
    wood = s.n('Attribute', attribute_name='wood')
    s.out(s.mix(s.math('MULTIPLY', wood.outputs[2], s.ramp(s.noise(.02, 5, .7), (.35, 1.), (.62, .35))), s.mix(rock, 0x14171d, 0xdfe8f4), 0x1c2620), 'Base Color')
    s.out(s.bump(s.noise(.022, 8, .78), 20, .9), 'Normal')
    s.haze(.000014, tint=(0x0f3034, .06))
    e = lie(x, y, z, m)
    tree = smooth(430, 180, z + 160 * k.fbm(x / 900, y / 900, 4)) * smooth(.0, .22, k.fbm(x / 1300 + 5, y / 1300, 5) + .16)
    for name, q_ in (('wash', np.clip((wash - 9) / 6, -1, 1.5)), ('wood', tree)):
        c = e.data.attributes.new(name, 'FLOAT', 'POINT')
        c.data.foreach_set('value', q_.astype(np.float32).ravel())
    w = solid(0x02060a, .03, name='lake')
    w.node_tree.nodes['Principled BSDF'].inputs['IOR'].default_value = 1.33
    s = Shade(w)
    s.out(s.bump(s.noise(.016, 5, .6, (1, 2.6, 1)), .50, .32, s.bump(s.noise(.9, 4, .6, (1, 2.2, 1)), .012, .5)), 'Normal')
    mesh('lake', [(-40000, -100, 0), (40000, -100, 0), (40000, 40000, 0), (-40000, 40000, 0)], [(0, 1, 2, 3)], w, False)
    side = lambda x: smooth(13, 40, np.abs(x + 3))

    def bank(x, y):
        s = side(x)
        land = smooth(30 + 66 * s, 8 + 50 * s, y + 10 * n.fbm(x / 11, y / 11, 4) + 3 * n.fbm(x / 2.2, y / 2.2, 3))
        drift = .45 * n.fbm(x / 7, y / 4, 5) + .75 * smooth(.22, .62, k.fbm(x / 6 + 3, y / 6, 3)) + .10 * np.abs(n.fbm(x / 1.9, y / .8, 4))
        return -.9 + land * (1.35 + 1.9 * s + drift)
    rx, ry = fan(9, 170, 700, 1100, .85)
    g = solid(0xe4edf6, .6, name='bank')
    s = Shade(g)
    s.out(s.bump(s.noise(60, 3, .7), .004, .5, s.bump(s.noise(3, 6, .6), .10, .6)), 'Normal')
    lie(rx, ry, bank(rx, ry), g)
    ix, iy = np.meshgrid(np.linspace(-2300, -330, 700), np.linspace(1250, 1720, 220))
    iz = 17 * smooth(1, .2, np.hypot((ix + 1500) / 1150, (iy - 1490) / 190) + .34 * n.fbm(ix / 260, iy / 90, 4)) - 2.2 + 1.2 * k.fbm(ix / 30, iy / 30, 3)
    lie(ix, iy, iz, g, 'spit')
    leaf, bark, snow = solid(0x1d3024, .7, name='needles'), solid(0x2a211b, .9, name='bark'), solid(0xe8f0f8, .6, name='load')
    kids = [spruce(r, i, leaf, bark, snow, (.75, .45, .60, .30)[i]) for i in range(4)]
    near = np.array([(26.5, 41), (31.5, 47), (36, 44), (39, 55), (45, 58), (33, 60), (51, 66), (-37, 50), (-43, 57), (-50, 61), (-46, 70)])
    sow(kids, np.stack([near[:, 0], near[:, 1], bank(near[:, 0], near[:, 1]) - .2], -1), r.uniform(9, 16, len(near)), r, 'near')
    q = np.stack([r.uniform(-2250, -340, 5200), r.uniform(1290, 1690, 5200)], -1)
    h = 17 * smooth(1, .2, np.hypot((q[:, 0] + 1500) / 1150, (q[:, 1] - 1490) / 190) + .34 * n.fbm(q[:, 0] / 260, q[:, 1] / 90, 4)) - 2.2
    ok = (h > 1.2) & (k.fbm(q[:, 0] / 60, q[:, 1] / 60, 2) > -.22)
    sow(kids, np.concatenate([q, h[:, None]], 1)[ok], r.uniform(7, 17, ok.sum()), r, 'spit')
    i, j = r.integers(0, 438, 90000), r.integers(0, x.shape[1], 90000)
    ok = r.random(90000) < tree[i, j] * (z[i, j] > 1)
    p = np.stack([x[i, j] + r.normal(0, 4, 90000), y[i, j] + r.normal(0, 4, 90000), z[i, j] - .5], -1)[ok]
    sow(kids, p, r.uniform(8, 17, len(p)), r, 'far')
    eye((0, 0, 5.2), (0, 1000, 190), 22)


@scene
def lagoon():
    frame(SAMPLES, exposure=-.36, look='AgX - High Contrast')
    p = tone(half(np.load(f'{WORK}/clouds.npy')), .8, .5, .22)
    t = bpy.context.scene.world.node_tree
    t.nodes.clear()
    o, b, q = (t.nodes.new(f'ShaderNode{n}') for n in ('OutputWorld', 'Background', 'TexEnvironment'))
    q.image, q.interpolation = load(p, 'sky'), 'Cubic'
    t.links.new(q.outputs[0], b.inputs[0]), t.links.new(b.outputs[0], o.inputs[0])
    d = bpy.data.lights.new('sun', 'SUN')
    d.energy, d.angle, d.color = 5.4, math.radians(.6), rgb(0xffeccd)[:3]
    sun = link(bpy.data.objects.new('sun', d))
    sun.rotation_euler = Vector((.62, -.42, .80)).to_track_quat('Z', 'Y').to_euler()
    n, k = Noise(41), Noise(17)
    x, y = fan(1.2, 9000, 1500, 1900, .9)
    shore = 7.5 + 1.6 * n.fbm(x / 14, y / 30, 3) + .10 * x
    depth = np.clip((y - shore) / 1, -30, 1e9)
    bar = n.fbm(x / 90, y / 240, 4)
    deep = np.where(depth < 0, depth * .065, .026 * depth + 1.25 * smooth(3, 46, depth) + 3.6 * smooth(50, 260, depth) + 22 * smooth(420, 1500, depth) + bar * 1.4 * smooth(10, 80, depth))
    deep = np.where(depth > 0, np.maximum(deep, .012 * np.minimum(depth, 40)), deep)
    wave = .030 * np.sin((y - shore) * 1.05 + 1.6 * n.fbm(x / 6, y / 6, 2) + .3) * smooth(0, 4, depth) + .05 * n.fbm(x / 1.4, y / .8, 4) * smooth(0, 3, depth) + .11 * n.fbm(x / 9, y / 3.4, 3) * smooth(4, 30, depth) + .20 * n.fbm(x / 60, y / 16, 3) * smooth(60, 300, depth)
    m = solid(0xf0dcb8, .85, name='beach')
    s = Shade(m)
    xyz = s.n('SeparateXYZ')
    s.l(s.at(), xyz.inputs[0])
    wet = s.ramp(s.math('MULTIPLY', xyz.outputs[2], 3.2), (.02, 1.), (.30, 0.))
    dry = s.mix(1, s.ramp(s.noise(2.2, 6, .65), (.3, 0xdfbd86), (.7, 0xf3dcb0)), s.ramp(s.noise(260, 2, .7), (.3, .82), (.7, 1.08)), 'MULTIPLY')
    s.out(s.mix(wet, dry, 0xa98659), 'Base Color')
    s.out(s.math('SUBTRACT', .85, s.math('MULTIPLY', wet, .62)), 'Roughness')
    s.out(s.bump(s.noise(9, 6, .7), .035, .8, s.bump(s.noise(1.1, 3, .5), .10, .6)), 'Normal')
    sand = lie(x[:760], y[:760], (-deep + .012 * n.fbm(x / .5, y / .5, 3))[:760], m, 'beach')
    w, t2, b2, o2 = nodes('water')
    s = Shade(w)
    at = s.n('Attribute', attribute_name='deep')
    col = s.ramp(s.math('MULTIPLY', at.outputs[2], 1 / 24.), (0, 0xf3e6c2), (.008, 0xcdebc6), (.022, 0x86e2cb), (.048, 0x35cfc6), (.10, 0x0fb0c0), (.22, 0x0888b4), (.48, 0x065a98), (1, 0x053468))
    vor = s.n('TexVoronoi', feature='SMOOTH_F1')
    warp = s.n('VectorMath', operation='ADD')
    ns = s.n('TexNoise')
    ns.inputs['Scale'].default_value = .9
    sep = s.at((1, .62, 1))
    s.l(sep, ns.inputs['Vector']), s.l(sep, warp.inputs[0]), s.l(ns.outputs[1], warp.inputs[1]), s.l(warp.outputs[0], vor.inputs['Vector'])
    vor.inputs['Scale'].default_value = 1.15
    net = s.ramp(vor.outputs['Distance'], (.30, 0.), (.62, .25), (.86, 1.), ease='EASE')
    fadek = s.math('MULTIPLY', s.math('EXPONENT', s.math('MULTIPLY', at.outputs[2], -.55)), s.ramp(s.math('MULTIPLY', at.outputs[2], .5), (.02, 0.), (.18, 1.)))
    col = s.mix(s.math('MULTIPLY', s.math('MULTIPLY', net, fadek), .75), col, 0xffffff)
    dark = s.ramp(s.noise(.16, 5, .62, (1, .5, 1)), (.56, 1.), (.66, .42))
    reef = s.math('MULTIPLY', s.ramp(s.math('MULTIPLY', at.outputs[2], 1 / 24.), (.05, 0.), (.12, 1.), (.4, .6), (.7, 0.)), .75)
    col = s.mix(reef, col, s.mix(1, col, dark, 'MULTIPLY'))
    foam = s.math('MULTIPLY', s.ramp(s.math('MULTIPLY', at.outputs[2], 1), (.0, 1.), (.022, .9), (.055, 0.)), s.ramp(s.noise(3.2, 8, .75, (1, 1.6, 1)), (.38, 0.), (.55, 1.)))
    col = s.mix(foam, col, 0xffffff)
    s.out(col, 'Base Color')
    put(b2, Roughness=.05, IOR=1.33)
    s.out(s.math('ADD', .04, s.math('MULTIPLY', foam, .6)), 'Roughness')
    near_ = s.math('EXPONENT', s.math('MULTIPLY', s.far(), -.010))
    b1 = s.bump(s.noise(2.4, 5, .6, (1, 1.9, 1)), .055, .8)
    s.out(s.bump(s.noise(.20, 7, .66, (1, 2.8, 1)), .40, .55, b1), 'Normal')
    s.l(s.ramp(at.outputs[2], (.0, 0.), (.02, 1.)), b2.inputs['Alpha'])
    s.haze(.000035, tint=(0xa9d2ec, .70))
    sea = lie(x, y, np.where(depth > -1.2, np.maximum(wave, -deep + .004), -9), w, 'sea')
    a = sea.data.attributes.new('deep', 'FLOAT', 'POINT')
    a.data.foreach_set('value', deep.astype(np.float32).ravel())
    g, r, jungle = solid(0x2c5a24, .9, name='isle'), rng(4), leafy(.000085, (0xb4d4ea, .80), (0x15380f, 0x3f7d22, 0x86ad46))
    s = Shade(g)
    s.out(s.ramp(s.noise(.05, 7, .7), (.35, 0x143812), (.55, 0x3a7228), (.75, 0x6f9c44)), 'Base Color')
    s.out(s.bump(s.noise(.16, 6, .8), 5, 1.), 'Normal')
    s.haze(.000085, tint=(0xb4d4ea, .80))
    for cx, cy, rad, hgt, sd in ((820, 2300, 430, 120, 1), (1350, 2700, 520, 190, 5), (-1900, 5200, 900, 150, 9)):
        u = np.linspace(-1, 1, 340)
        ix, iy = np.meshgrid(u, u)
        q = Noise(60 + sd)
        e = np.hypot(ix, iy * 1.3) + .30 * q.fbm(ix * 2, iy * 2, 5)
        iz = hgt * smooth(1, .12, e) * (.62 + .6 * q.fbm(ix * 3, iy * 3, 7, .55, 2.07, True)) + 7 * q.fbm(ix * 34, iy * 34, 3) * smooth(1, .8, e) - 3
        lie(ix * rad + cx, iy * rad * .6 + cy, iz, g, 'isle')
        k_ = r.random((int(26000 * (rad / 900) ** 1.2), 2))
        k_ = (k_ * 339).astype(int)
        gx, gy, gz = (ix * rad + cx)[k_[:, 0], k_[:, 1]], (iy * rad * .6 + cy)[k_[:, 0], k_[:, 1]], iz[k_[:, 0], k_[:, 1]]
        ok = gz > 2.5
        sow([oak(r, jungle, solid(0x4a3a2a, .95, name='bark'), 70 + 10 * sd + i, 120, 46, .062) for i in range(4)], np.stack([gx + r.normal(0, 2, len(gx)), gy + r.normal(0, 2, len(gx)), gz - 2.5], -1)[ok], r.uniform(9, 19, ok.sum()), r, f'wild{sd}')
    pane(tone(np.load(f'{WORK}/clouds-plate.npy'), .8, .5, .22), (0, -1.2, 3.1), (0, 60, -6.2), 24)
    eye((0, -1.2, 3.1), (0, 60, -6.2), 24)
    palm((-3.7, 3.6, 4.35), .1)


def palm(at, turn):
    r = rng(12)
    g = solid(0x3f7d1c, .38, coat=.25, name='frond')
    b = g.node_tree.nodes['Principled BSDF']
    b.inputs['Transmission Weight'].default_value = 0
    put(b, Subsurface_Weight=.25, Subsurface_Scale=.02)
    b.inputs['Subsurface Radius'].default_value = (.5, 1, .2)
    s = Shade(g)
    s.out(s.ramp(s.noise(3, 4, .6), (.35, 0x2c6a12), (.7, 0x86b43a)), 'Base Color')
    stem = solid(0x9aa850, .45, name='stem')
    for a, l, droop in ((-.02, 4.4, 1.35), (-.52, 4.0, 1.7), (.42, 3.6, 1.0), (-1.05, 3.5, 2.0), (.95, 3.1, .9)):
        pts = []
        for i in range(61):
            t = i / 60
            pts.append(Vector((l * t * math.cos(a), l * t * math.sin(a) * .8, 1.0 * t - droop * t * t * 1.35)))
        tube([Vector(at) + p for p in pts], .022, stem)
        v, f = [], []
        for i in range(3, 60):
            t = i / 60
            d = (pts[min(60, i + 1)] - pts[i - 1]).normalized()
            side = d.cross(Vector((0, 0, 1))).normalized()
            ln = 1.05 * math.sin(math.pi * min(1, .14 + t * .90)) ** .8 + .10
            for sgn in (-1, 1):
                dirn = (side * sgn * .92 + d * .55 + Vector((0, 0, -.30 - .3 * r.random()))).normalized()
                o = len(v)
                w = .030 + .008 * r.random()
                for j in range(8):
                    u = j / 7
                    c = pts[i] + dirn * ln * u + Vector((0, 0, -.34 * ln * u * u))
                    h = d * w * math.sin(math.pi * min(1, .12 + u * .88)) ** .7
                    v += [c - h, c + h + Vector((0, 0, .012))]
                f += [(o + 2 * j, o + 2 * j + 1, o + 2 * j + 3, o + 2 * j + 2) for j in range(7)]
        m = mesh('frond', [Vector(at) + q for q in v], f, g)


def blade(r, h, w, lean, m):
    v, f, a = [], [], r.uniform(0, 6.283)
    dx, dy = math.cos(a), math.sin(a)
    for i in range(6):
        t = i / 5
        q = w * (1 - t ** 1.6)
        b = lean * t * t
        v += [(dx * b - dy * q, dy * b + dx * q, h * t * (1 - .18 * lean * t)), (dx * b + dy * q, dy * b - dx * q, h * t * (1 - .18 * lean * t))]
        if i:
            o = len(v)
            f.append((o - 4, o - 3, o - 1, o - 2))
    return v, f


def clump(r, k, spread, h, w, m, name):
    v, f = [], []
    for _ in range(k):
        a, b = blade(r, h * r.uniform(.55, 1.2), w * r.uniform(.7, 1.2), r.uniform(.05, .55) * h, m)
        x, y, o = r.normal(0, spread), r.normal(0, spread), len(v)
        v += [(p[0] + x, p[1] + y, p[2]) for p in a]
        f += [tuple(i + o for i in q) for q in b]
    return mesh(name, v, f, m)


def sow(kids, pts, sizes, r, name, turn=None):
    for i, kid in enumerate(kids):
        k = r.integers(0, len(kids), len(pts)) == i
        q, z = pts[k], sizes[k]
        a = r.uniform(0, 6.283, len(q)) if turn is None else turn[k]
        v, f = np.empty((len(q) * 4, 3)), np.arange(len(q) * 4).reshape(-1, 4)
        for j in range(4):
            v[j::4, 0] = q[:, 0] + z * .5 * np.cos(a + j * math.pi / 2)
            v[j::4, 1] = q[:, 1] + z * .5 * np.sin(a + j * math.pi / 2)
            v[j::4, 2] = q[:, 2]
        o = mesh(f'{name}{i}', v.tolist(), f.tolist(), None, False)
        o.instance_type, o.use_instance_faces_scale, o.instance_faces_scale = 'FACES', True, 1.414
        o.show_instancer_for_render = False
        (link(kid.copy()) if kid.parent else kid).parent = o


@scene
def meadow():
    q = frame(SAMPLES, exposure=.16).cycles
    q.max_bounces, q.diffuse_bounces, q.transmission_bounces, q.glossy_bounces = 6, 3, 4, 2
    p = tone(half(np.load(f'{WORK}/clouds2.npy')))
    t = bpy.context.scene.world.node_tree
    t.nodes.clear()
    o, b, q = (t.nodes.new(f'ShaderNode{n}') for n in ('OutputWorld', 'Background', 'TexEnvironment'))
    q.image, q.interpolation = load(p, 'sky'), 'Cubic'
    t.links.new(q.outputs[0], b.inputs[0]), t.links.new(b.outputs[0], o.inputs[0])
    d = bpy.data.lights.new('sun', 'SUN')
    d.energy, d.angle, d.color = 4.8, math.radians(.6), rgb(0xfff0d2)[:3]
    link(bpy.data.objects.new('sun', d)).rotation_euler = Vector((-.55, -.53, .643)).to_track_quat('Z', 'Y').to_euler()
    n, k, r = Noise(51), Noise(9), rng(5)
    x, y = fan(.9, 9000, 1500, 1700, .9)

    def height(x, y):
        far = n.fbm(x / 420 + 2, y / 420, 4) * 62 * smooth(240, 1100, y) + n.fbm(x / 1900, y / 1900 + 4, 5) * 330 * smooth(900, 5000, y) + 130 * smooth(1500, 7000, y)
        rise = 15 * np.exp(-((x - 52) / 62) ** 2 - ((y - 150) / 62) ** 2) + 12 * np.exp(-((x + 88) / 74) ** 2 - ((y - 215) / 80) ** 2) + 9 * np.exp(-((x + 8) / 120) ** 2 - ((y - 330) / 90) ** 2)
        return far + rise + .55 * n.fbm(x / 16, y / 16, 3) - .030 * np.minimum(y, 60) + .0002 * np.minimum(y, 60) ** 2
    z = height(x, y)
    m = solid(0x3f7d1c, .9, name='turf')
    s = Shade(m)
    g1 = s.ramp(s.noise(.035, 7, .62), (.32, 0x35701a), (.52, 0x5a9a24), (.72, 0x8fbb40))
    woods = s.ramp(s.noise(.006, 8, .7), (.55, 0.), (.60, 1.))
    away = s.math('MULTIPLY', s.far(), 1 / 3000)
    ground = s.mix(s.math('MULTIPLY', woods, s.ramp(away, (.12, 0.), (.26, 1.))), g1, 0x1b4314)
    s.out(s.mix(s.ramp(away, (.03, 0.), (.12, .85)), ground, s.ramp(s.noise(.0028, 3, .5), (.44, .50), (.54, 1.)), 'MULTIPLY'), 'Base Color')
    s.out(s.bump(s.noise(.5, 6, .75), .5, .8), 'Normal')
    s.haze(.00010, tint=(0xb9d3e8, .78))
    lie(x, y, z, m)
    greens = []
    for lo, hi in ((0x2f6a10, 0x8cc43a), (0x3a7a14, 0xa6d04a), (0x28600e, 0x74b02c)):
        g = solid(hi, .42, coat=.15, name='grass')
        fade(g, lo, hi, 'Z', 0, .21)
        thin(g, .42)
        greens.append(g)
    kids = [clump(r, 40, .09, .20, .0036, greens[i % 3], f'tuft{i}') for i in range(6)]

    def spread(count, near, far, half, power=1.):
        d = (near ** (1 - power) + r.random(count) * (far ** (1 - power) - near ** (1 - power))) ** (1 / (1 - power))
        a = np.tan(r.uniform(-half, half, count))
        return np.stack([d * a, d, height(d * a, d) - .01], -1)
    pts = np.concatenate([spread(30000, 1.8, 8, .78, .2), spread(110000, 6, 40, .74, .1), spread(130000, 32, 210, .70, .2)])
    size = np.where(pts[:, 1] > 32, 2.6, np.where(pts[:, 1] > 8, 1.4, 1.0)) * r.uniform(.75, 1.25, len(pts))
    sow(kids, pts, size, r, 'field')

    def petal(length, width, cup, crinkle, seed, cells=(7, 5), tip=.6):
        g, (a, b) = Noise(seed), cells
        u, t = np.meshgrid(np.linspace(0, 1, a), np.linspace(-1, 1, b), indexing='ij')
        w = width * np.sin(math.pi * np.minimum(1, .10 + .82 * u)) ** tip
        x, y = length * (.12 + .88 * u) * (1 - .10 * t * t * u), w * t
        z = cup * length * (u ** 1.6 * .9 + .35 * t * t * u) + crinkle * length * u * g.fbm(u * 3.1 + seed, t * 2.6, 3)
        i = np.arange((a - 1) * b).reshape(a - 1, b)[:, :-1].ravel()
        return np.stack([x, y, z], -1).reshape(-1, 3), np.stack([i, i + 1, i + b + 1, i + b], -1)

    flowers = []
    kinds = (('daisy', 0xfbfbf8, 0xf2b90f, 21, .021, .0032, .10, .10, .25, 8), ('buttercup', 0xffd60a, 0xe0a80c, 5, .0125, .0085, .75, .05, .29, 5), ('poppy', 0xe2280f, 0x161210, 5, .036, .032, .62, .22, .34, 1))
    for name, c, core, count, length, width, cup, crinkle, tall, share in kinds:
        pm, cm, sm = solid(c, .55 if name != 'buttercup' else .28, name=name), solid(core, .8, name='eye'), solid(0x6d9c35, .55, name='stalk')
        thin(pm, .5)
        for turn in range(3):
            v, f, m = [], [], []
            lean = (Matrix.Rotation(math.radians((8, 26, 47)[turn]), 3, 'X') @ Matrix.Rotation(r.uniform(0, 6.283), 3, 'Z'))
            lean, h = np.array(lean), tall * r.uniform(.85, 1.15)

            def put_(p, q, mat):
                o = len(v)
                v.extend(map(tuple, p)), f.extend(tuple(int(i) + o for i in z) for z in q), m.extend([mat] * len(q))
            for i in range(count):
                a = 2 * math.pi * i / count + r.normal(0, .06)
                p, q = petal(length * r.uniform(.9, 1.08), width, cup * r.uniform(.8, 1.2) - (.25 if name == 'daisy' and turn == 2 else 0), crinkle, int(r.integers(1, 900)), (9, 9) if name == 'poppy' else (6, 4), .45 if name != 'daisy' else .35)
                ca, sa = math.cos(a), math.sin(a)
                p = np.stack([p[:, 0] * ca - p[:, 1] * sa, p[:, 0] * sa + p[:, 1] * ca, p[:, 2] + (i % 2) * length * .03], -1)
                put_(p @ lean.T + (0, 0, h), q, 0)
            s_ = r.normal(0, 1, (90, 3))
            s_ = s_ / np.linalg.norm(s_, axis=1)[:, None] * (1, 1, .55) * length * (.30 if name == 'daisy' else .26)
            s_[:, 2] = np.abs(s_[:, 2]) + length * .03
            e = length * .045
            for z in s_:
                p = z + np.array([(-e, -e, 0), (e, -e, 0), (e, e, e * .5), (-e, e, e * .5)])
                put_(p @ lean.T + (0, 0, h), [(0, 1, 2, 3)], 1)
            bend = r.uniform(-.05, .05, 2)
            at = lambda t: np.array([bend[0] * math.sin(math.pi * t), bend[1] * math.sin(math.pi * t), h * t])
            for t in np.linspace(0, .875, 8):
                for n_ in (np.array([.0012, 0, 0]), np.array([0, .0012, 0])):
                    put_([at(t) - n_, at(t) + n_, at(t + .125) + n_, at(t + .125) - n_], [(0, 1, 2, 3)], 2)
            o = mesh(f'{name}{turn}', v, f, None, name == 'poppy')
            for x_ in (pm, cm, sm):
                o.data.materials.append(x_)
            o.data.polygons.foreach_set('material_index', np.array(m, np.int32))
            flowers.append((name, share, o))
    for name, share, near in (('daisy', 1., 2.2), ('buttercup', .9, 2.2), ('poppy', .16, 3.0)):
        q = np.concatenate([spread(int(3600 * share), near, 9, .78, .1), spread(int(13000 * share), 7, 40, .74, .1), spread(int(26000 * share), 32, 200, .70, .1)])
        patch = Noise(60 + len(name)).fbm(q[:, 0] / 7 + len(name), q[:, 1] / 11, 3)
        q = q[patch > (.0 if name != 'poppy' else -.10)]
        sow([o for k_, _, o in flowers if k_ == name], q, r.uniform(.8, 1.25, len(q)) * np.where(q[:, 1] > 32, 1.6, 1.), r, name)

    leaf, bark = leafy(.00010, (0xb9d3e8, .78), (0x35601c, 0x5c8f30, 0x9cc452)), solid(0x4a3a2a, .95, name='bark')
    hero = oak(r, leaf, bark, 9, 420, 170, .030)
    hero.location, hero.scale = (47, 146, height(np.array([47.]), np.array([146.]))[0] - .2), (8.2,) * 3
    kids = [oak(r, leaf, bark, i, 190, 70, .046) for i in range(5)]
    d = 300 * (2600 / 300) ** r.random(620)
    a = np.tan(r.uniform(-.70, .70, 620))
    x, y = d * a, d
    k = Noise(77).fbm(x / 210, y / 210, 3) > .02
    p = np.stack([x, y, height(x, y)], -1)[k]
    sow(kids, p, r.uniform(5, 11, len(p)), r, 'wood')
    at = height(np.array([0.]), np.array([.9]))[0] + 1.0
    pane(tone(np.load(f'{WORK}/clouds2-plate.npy')), (0, 0, at), (0, 14, at + .72), 24)
    eye((0, 0, at), (0, 14, at + .72), 24, 4.6, 6.3)


def thin(m, much):
    t = m.node_tree
    b, o = t.nodes['Principled BSDF'], next(n for n in t.nodes if n.type == 'OUTPUT_MATERIAL')
    back, mix = t.nodes.new('ShaderNodeBsdfTranslucent'), t.nodes.new('ShaderNodeMixShader')
    c = b.inputs['Base Color']
    back.inputs[0].default_value = c.default_value
    if c.links:
        t.links.new(c.links[0].from_socket, back.inputs[0])
    mix.inputs[0].default_value = much
    last = o.inputs[0].links[0].from_socket
    t.links.new(last, mix.inputs[1]), t.links.new(back.outputs[0], mix.inputs[2]), t.links.new(mix.outputs[0], o.inputs[0])


def leafy(density, tint, tones):
    m = solid(tones[1], .75, name='leaves')
    s = Shade(m)
    g = s.n('NewGeometry')
    s.out(s.ramp(g.outputs['Random Per Island'], (.0, tones[0]), (.55, tones[1]), (1, tones[2])), 'Base Color')
    thin(m, .42)
    s.haze(density, tint=tint)
    return m


def oak(r, leaf, bark, i, clusters, leaves, size):
    v, f, k = [], [], []

    def add(p, q, m):
        o = len(v)
        v.extend(map(tuple, p)), f.extend(tuple(int(j) + o for j in z) for z in q), k.extend([m] * len(q))

    def limb(a, b, w0, w1):
        a, b = np.array(a, float), np.array(b, float)
        d = b - a
        u = np.cross(d, (.3, .8, .1))
        u /= np.linalg.norm(u)
        w = np.cross(d, u) / np.linalg.norm(d)
        ring = lambda c, s: [c + (u * math.cos(t * .7854) + w * math.sin(t * .7854)) * s for t in range(8)]
        add(ring(a, w0) + ring(b, w1), [(t, (t + 1) % 8, 8 + (t + 1) % 8, 8 + t) for t in range(8)], 1)
    limb((0, 0, -.04), (.01, .02, .50), .075, .050)
    lobes = [(np.array([.02, .0, 1.34]), .40)]
    for b in range(11):
        h = (b + .5) / 11
        a, reach = b * 2.399963 + r.normal(0, .35), .72 * math.sin(math.pi * (.24 + .60 * h)) * r.uniform(.72, 1.14)
        lobes.append((np.array([math.cos(a) * reach, math.sin(a) * reach, .62 + .88 * h + r.normal(0, .05)]), r.uniform(.24, .38)))
    for c, _ in lobes:
        m = np.array([.01, .02, .50]) * .45 + c * .55 + r.normal(0, .03, 3)
        limb((.01, .02, .46), m, .030, .017), limb(m, c, .017, .006)
    for j in range(clusters):
        c, rad = lobes[r.integers(len(lobes))]
        d = r.normal(0, 1, 3)
        d /= np.linalg.norm(d)
        c = c + d * rad * (r.uniform(.35, 1.10), r.uniform(.35, 1.10), r.uniform(.35, .85))
        n = int(leaves * r.uniform(.5, 1.5))
        p = c + r.normal(0, 1, (n, 3)) * (.078, .078, .046)
        a, up = r.normal(0, 1, (n, 3)), r.normal(0, .55, (n, 3)) + (0, 0, 1) + d * .7
        u = np.cross(a, up)
        u /= np.linalg.norm(u, axis=1)[:, None]
        w = np.cross(up, u)
        w /= np.linalg.norm(w, axis=1)[:, None]
        z = size * r.uniform(.6, 1.25, (n, 1))
        o = np.arange(n)[:, None] * 6
        add(np.stack([p - u * z, p - u * z * .4 + w * z * .42, p + u * z * .4 + w * z * .38, p + u * z, p + u * z * .4 - w * z * .42, p - u * z * .4 - w * z * .38], 1).reshape(-1, 3), o + np.arange(6), 0)
    m = mesh(f'oak{i}', v, f, None, False)
    m.data.materials.append(leaf), m.data.materials.append(bark)
    m.data.polygons.foreach_set('material_index', np.array(k, np.int32))
    return m


if __name__ == '__main__':
    WORK, W, H, SAMPLES = ARGS[0], int(ARGS[1]), int(ARGS[2]), int(ARGS[3])
    for n in ARGS[4:]:
        try:
            SCENES[n]()
            shoot(f'{WORK}/{n}.png', '16')
            print('MADE', n)
        except Exception:
            import traceback
            traceback.print_exc()
