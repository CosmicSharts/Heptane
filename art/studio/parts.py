import json
from kit import *

ASSETS = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'assets')
FONT = {k: f'{ASSETS}/{v}.ttf' for k, v in dict(regular='selawk', semi='selawksb', bold='selawkb', light='selawkl').items()}


def photo_file(n):
    return f'{ASSETS}/{n}.jpg'


def manila(c=(0xf9dc84, 0xe9b94a), rough=.42):
    m = solid(c[0], rough, coat=.35, name='manila')
    fade(m, c[1], c[0], 'Y', -.1, 1.7)
    b = m.node_tree.nodes['Principled BSDF']
    b.inputs['Coat Roughness'].default_value = .18
    b.inputs['Subsurface Weight'].default_value, b.inputs['Subsurface Scale'].default_value = .12, .06
    b.inputs['Subsurface Radius'].default_value = (1, .6, .25)
    return m


def paper(tone=0xfdfdfb):
    m = solid(tone, .7, name='paper')
    b = m.node_tree.nodes['Principled BSDF']
    b.inputs['Subsurface Weight'].default_value, b.inputs['Subsurface Scale'].default_value = .1, .04
    return m


def gloss(c, coat=1, rough=.28, metal=0):
    m = solid(c, rough, metal, coat, 'gloss')
    m.node_tree.nodes['Principled BSDF'].inputs['Coat Roughness'].default_value = .02
    return m


def chrome(c=0xdfe5ea, rough=.12):
    return solid(c, rough, 1, name='chrome')


def steel(c=0xc4ccd4, rough=.32):
    m = solid(c, rough, 1, name='steel')
    m.node_tree.nodes['Principled BSDF'].inputs['Anisotropic'].default_value = .5
    return m


def rect(x0, y0, x1, y1, r=0):
    p = [(x0, y0, r), (x1, y0, r), (x1, y1, r), (x0, y1, r)]
    return rounded(p) if r else [q[:2] for q in p]


def disc(cx, cy, rx, ry=None, n=48, turn=0):
    ry = ry or rx
    c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn))
    return [(cx + rx * math.cos(a) * c - ry * math.sin(a) * s, cy + rx * math.cos(a) * s + ry * math.sin(a) * c) for a in (2 * math.pi * i / n for i in range(n))]


def stand(objs, at=(0, 0, 0), spin=0, lean=0, size=1):
    e = group(objs)
    e.rotation_mode = 'QUATERNION'
    e.rotation_quaternion = (Matrix.Rotation(math.radians(spin), 4, 'Z') @ Matrix.Rotation(math.radians(90 - lean), 4, 'X')).to_quaternion()
    e.location, e.scale = at, (size,) * 3
    return e


def rules(x, y, w, n, gap, thick, tone=0x9db4cc, z=.006, last=.6):
    k = solid(tone, .8)
    out = []
    for i in range(n):
        o = flat(rect(x, y - i * gap - thick, x + w * (last if i % 5 == 4 else 1), y - i * gap), .004, 0, k)
        o.location.z = z
        out.append(o)
    return out


def leaf(w, h, cut=0, body=(), tone=0xfdfdfb, thick=.012):
    pts = [(0, 0, .012), (w, 0, .012), (w, h - cut, 0), (w - cut, h, 0), (0, h, .012)] if cut else [(0, 0, .012), (w, 0, .012), (w, h, .012), (0, h, .012)]
    face = paper(tone)
    fade(face, 0xdfe7ef, 0xffffff, 'Y', -.1 * h, .75 * h)
    out = [flat(rounded(pts), thick, .003, face)]
    k = .014
    edge = flat(rounded([(x + (k if x > w / 2 else -k), y + (k if y > h / 2 else -k), *r) for x, y, *r in pts]), thick * .5, .002, solid(0x8b9cae, .7))
    edge.location.z = -thick * .3
    out.append(edge)
    if cut:
        v = [(w - cut, h, thick / 2), (w, h - cut, thick / 2)]
        n, r = 8, cut * .72
        verts, faces = [], []
        for i in range(n + 1):
            a = i / n * math.pi * .86
            d, z = r * math.sin(a) / math.pi * 1.15, r * (1 - math.cos(a)) / math.pi
            k = 1 - i / n
            for t in (0, 1):
                bx, by = v[t][0], v[t][1]
                mx, my = (v[0][0] + v[1][0]) / 2, (v[0][1] + v[1][1]) / 2
                px, py = mx + (bx - mx) * k, my + (by - my) * k
                verts.append((px - d, py - d, thick / 2 + z + .002))
            if i:
                b = (i - 1) * 2
                faces.append((b, b + 1, b + 3, b + 2))
        o = mesh('fold', verts, faces, paper(0xeef2f5))
        o.modifiers.new('s', 'SOLIDIFY').thickness = .006
        out.append(o)
    return out + list(body)


def document(w=.80, h=1.04, heading=0x3f7fc4, pic=True):
    b = [flat(rect(.10, h - .20, w * .60, h - .13), .004, 0, solid(heading, .7))]
    b[0].location.z = .008
    b += rules(.10, h - .29, w - .20, 7 if pic else 10, .068, .022)
    if pic:
        p = picture(photo_file('lagoon'), .30, .20, .5)
        p.location = (w - .27, .20, .010)
        b.append(p)
        b[-2].hide_render = b[-3].hide_render = False
    return leaf(w, h, .16, b)


def note(c=0x1f84e0):
    k = gloss(c)
    fade(k, 0x0b4fae, 0x5cb8ff, 'Y', 0, 1.1)
    s = [flat(disc(.17, .15, .185, .135, turn=20), .16, .06, k), flat(disc(.74, .25, .185, .135, turn=20), .16, .06, k)]
    s += [flat(rounded([(.275, .17), (.345, .17), (.345, .96), (.275, .94)]), .10, .03, k), flat(rounded([(.845, .27), (.915, .27), (.915, 1.06), (.845, 1.05)]), .10, .03, k)]
    s.append(flat(rounded([(.275, .74, .02), (.915, .87, .02), (.915, 1.10, .03), (.275, .97, .03)]), .12, .035, k))
    return s


def print_(name, w=.92, h=.70, rim=.05):
    p = picture(photo_file(name), w - rim * 2, h - rim * 2, .3, .8)
    p.location = (w / 2, h / 2, .012)
    return [flat(rect(0, 0, w, h, .015), .016, .004, paper()), p]


def film(frames=('dawn', 'lagoon', 'meadow')):
    w, h = 300, 900
    a = np.zeros((h, w, 4), np.float32)
    a[..., :3], a[..., 3] = (.018, .016, .022), 1
    y, x = np.mgrid[0:h, 0:w]
    for i in range(18):
        cy = 25 + i * 50
        for cx in (28, w - 28):
            q = np.maximum(np.abs(x - cx) - 8, 0) ** 2 + np.maximum(np.abs(y - cy) - 5, 0) ** 2
            a[q < 25, 3] = 0
    for i, f in enumerate(frames):
        im = bpy.data.images.load(photo_file(f))
        q = np.empty(len(im.pixels), np.float32)
        im.pixels.foreach_get(q)
        q = q.reshape(im.size[1], im.size[0], 4)[::-1, :, :3]
        q = np.where(q <= .04045, q / 12.92, ((q + .055) / 1.055) ** 2.4)
        fw, fh, y0 = w - 104, 262, 19 + i * 300
        yy, xx = np.linspace(0, q.shape[0] - 1, fh).astype(int), np.linspace(q.shape[1] * .12, q.shape[1] * .82, fw).astype(int)
        a[y0:y0 + fh, 52:52 + fw, :3] = q[yy][:, xx]
    m, t, b, o = nodes('film')
    g = t.nodes.new('ShaderNodeTexImage')
    g.image = load(a)
    t.links.new(g.outputs[0], b.inputs['Base Color']), t.links.new(g.outputs[1], b.inputs['Alpha'])
    put(b, Roughness=.2)
    b.inputs['Coat Weight'].default_value = .8
    t.links.new(g.outputs[0], b.inputs['Emission Color'])
    b.inputs['Emission Strength'].default_value = .25
    W, L, n = .58, 1.62, 60
    v, f, uv = [], [], []
    for j in range(n + 1):
        s = j / n
        for i in (0, 1):
            v.append((i * W, s * L * .72, .20 * math.sin(s * 2 * math.pi * 1.0 + .5)))
            uv.append((i, s))
    f = [(j * 2, j * 2 + 1, j * 2 + 3, j * 2 + 2) for j in range(n)]
    s = mesh('film', v, f, m)
    s.data.uv_layers.new(name='uv')
    for l, vi in zip(s.data.uv_layers[0].data, [q for p in f for q in p]):
        l.uv = uv[vi]
    return [s]


def arrow(c=(0x8ede5a, 0x2f9a14)):
    k = gloss(c[1])
    fade(k, c[1], c[0], 'Y', 0, 1)
    return [flat(rounded([(.28, 1.0, .05), (.72, 1.0, .05), (.72, .52, .02), (1.0, .52, .07), (.5, 0, .07), (0, .52, .07), (.28, .52, .02)][::-1]), .22, .055, k)]


def star(r=.62, c=(0xffd21e, 0xf08c00)):
    k = gloss(c[0], rough=.22)
    fade(k, c[1], c[0], 'Y', -r, r * .8)
    p = [((r if i % 2 == 0 else r * .47) * math.cos(math.pi / 2 + i * math.pi / 5), (r if i % 2 == 0 else r * .47) * math.sin(math.pi / 2 + i * math.pi / 5), .035 if i % 2 == 0 else .02) for i in range(10)]
    return [prism(rounded(p, 6), .16, .05, 8, .11, mat=k, rings=24)]


def curve(prof, n=6):
    p = [prof[0], *prof, prof[-1]]
    out = []
    for i in range(1, len(p) - 2):
        for k in range(n):
            t = k / n
            out.append(tuple(.5 * (2 * p[i][j] + (p[i + 1][j] - p[i - 1][j]) * t + (2 * p[i - 1][j] - 5 * p[i][j] + 4 * p[i + 1][j] - p[i + 2][j]) * t * t + (3 * p[i][j] - 3 * p[i + 1][j] + p[i + 2][j] - p[i - 1][j]) * t ** 3) for j in (0, 1)))
    return [(max(0, r), z) for r, z in out] + [prof[-1]]


def bust(shirt=(0x4aa8f0, 0x1259a8), hair=0x5a3516, skin=0xf2c79c):
    k, s, h = gloss(shirt[0], .6), solid(skin, .45, coat=.25), solid(hair, .5, coat=.3)
    fade(k, shirt[1], shirt[0], 'Z', 0, .7)
    s.node_tree.nodes['Principled BSDF'].inputs['Subsurface Weight'].default_value = .25
    s.node_tree.nodes['Principled BSDF'].inputs['Subsurface Scale'].default_value = .08
    b = lathe([(0, 0)] + curve([(.50, 0), (.545, .03), (.56, .10), (.55, .24), (.50, .38), (.40, .49), (.27, .56), (.17, .60), (0, .61)]), k, 160)
    b.scale = (1, .62, 1)
    n = lathe([(0, .5), (.125, .5), (.115, .62), (.13, .74), (0, .74)], s)
    f = ball(.265, (0, -.01, .93), s)
    f.scale = (.90, .95, 1.12)
    c = ball(.292, (0, .035, .985), h)
    c.scale = (.93, .97, 1.02)
    q = c.data
    m = bmesh.new()
    m.from_mesh(q)
    bmesh.ops.delete(m, geom=[v for v in m.verts if v.co.y * .9 + v.co.z * .62 < -.035 or v.co.z < -.12], context='VERTS')
    m.to_mesh(q)
    m.free()
    c.modifiers.new('s', 'SOLIDIFY').thickness = .02
    return group([b, n, f, c])


def earth(r=.6, sea=0x0f5fb8):
    w, h = 2048, 1024
    a = np.zeros((h, w), np.float32)
    for ring in json.load(open(f'{ASSETS}/land.json')):
        p = np.array(ring)
        px, py = (p[:, 0] + 180) / 360 * w, (90 - p[:, 1]) / 180 * h
        for y in range(max(0, int(py.min())), min(h, int(py.max()) + 1)):
            y0, y1 = py, np.roll(py, -1)
            x0, x1 = px, np.roll(px, -1)
            k = (y0 <= y + .5) != (y1 <= y + .5)
            xs = np.sort(x0[k] + (y + .5 - y0[k]) / (y1[k] - y0[k]) * (x1[k] - x0[k]))
            for s, e in zip(xs[::2], xs[1::2]):
                a[y, max(0, int(s)):int(e) + 1] = 1
    lat = np.abs(np.linspace(90, -90, h))[:, None]
    rng = np.random.default_rng(3)
    n = sum(np.kron(rng.random((8 * 2 ** i, 16 * 2 ** i)), np.ones((h // (8 * 2 ** i), w // (16 * 2 ** i)))) / 2 ** i for i in range(6)) / 2
    green, sand, ice = np.array(rgb(0x4f9a2e)[:3]), np.array(rgb(0xcdb35c)[:3]), np.array([.9, .95, 1])
    dry = np.clip(np.exp(-((lat - 24) / 11) ** 2) * 1.5 * n, 0, 1)[..., None]
    land = green * (1 - dry) + sand * dry
    cold = np.clip((lat - 62) / 8, 0, 1)[..., None]
    land = (land * (1 - cold) + ice * cold) * (.75 + .5 * n[..., None])
    deep = np.array(rgb(sea)[:3])
    c = np.where(a[..., None] > 0, land, deep * (.85 + .3 * np.clip(1 - lat / 90, 0, 1))[..., None])
    m, t, b, o = nodes('earth')
    g, g2 = t.nodes.new('ShaderNodeTexImage'), t.nodes.new('ShaderNodeTexImage')
    g.image, g2.image = load(c.astype(np.float32)), load(np.repeat(a[..., None], 3, 2) * .35 + .12)
    t.links.new(g.outputs[0], b.inputs['Base Color']), t.links.new(g2.outputs[0], b.inputs['Roughness'])
    b.inputs['Coat Weight'].default_value = 1
    f, x = t.nodes.new('ShaderNodeLayerWeight'), t.nodes.new('ShaderNodeMath')
    f.inputs[0].default_value = .35
    x.operation, x.inputs[1].default_value = 'POWER', 2.4
    t.links.new(f.outputs['Facing'], x.inputs[0]), t.links.new(x.outputs[0], b.inputs['Emission Strength'])
    b.inputs['Emission Color'].default_value = rgb(0x7fd0ff)
    n1, n2 = 96, 48
    v = [(r * math.cos(math.pi * (j / n2 - .5)) * math.cos(2 * math.pi * i / n1), r * math.cos(math.pi * (j / n2 - .5)) * math.sin(2 * math.pi * i / n1), r * math.sin(math.pi * (j / n2 - .5))) for j in range(n2 + 1) for i in range(n1 + 1)]
    q = [(j * (n1 + 1) + i, j * (n1 + 1) + i + 1, (j + 1) * (n1 + 1) + i + 1, (j + 1) * (n1 + 1) + i) for j in range(n2) for i in range(n1)]
    s = mesh('earth', v, q, m)
    s.data.uv_layers.new(name='uv')
    for l, vi in zip(s.data.uv_layers[0].data, [z for p in q for z in p]):
        l.uv = ((vi % (n1 + 1)) / n1, (vi // (n1 + 1)) / n2)
    s.rotation_euler = (math.radians(16), 0, math.radians(-68))
    return s


def piece(kind='pawn', c=0xf4ead6, h=1):
    k = solid(c, .3, coat=.8)
    base = [(0, 0), (.30, 0), (.315, .03), (.30, .09), (.25, .12), (.255, .16), (.21, .20)]
    if kind == 'pawn':
        prof = base + [(.13, .34), (.105, .52), (.115, .56), (.19, .585), (.185, .62), (.11, .64)]
        return group([lathe(prof + [(0, .64)], k), ball(.165, (0, 0, .76), k)], size=h)
    prof = base + [(.14, .40), (.115, .72), (.13, .78), (.215, .81), (.21, .85), (.13, .87), (.12, .91), (.185, 1.12), (.175, 1.15), (.09, 1.20), (0, 1.22)]
    x = [box((.055, .05, .22), (0, 0, 1.31), mat=k, bevel=.015), box((.17, .05, .055), (0, 0, 1.33), mat=k, bevel=.015)]
    return group([lathe(prof, k), *x], size=h)


def cover(tint=None, W=1.86, H=1.72):
    return flat(rounded([(0, 0, .05), (W, 0, .10), (W, H - .10, .10), (0, H - .10, .05)]), .034, .013, manila(tint or (0xfbe08c, 0xeebf52)))


def folder(tint=None, inner=None, papers=True, gap=27, size=1, at=(0, 0, 0)):
    W, H = 1.86, 1.72
    back = flat(rounded([(0, 0, .05), (W, 0, .08), (W, H - .02, .09), (1.02, H - .02, .05), (.90, H + .15, .09), (.16, H + .15, .10), (.05, H - .02, .04), (0, H - .02, .04)]), .034, .012, manila(inner or (0xf4d274, 0xdca93c)))
    out = [up(back, (-.93, .30, .02), 7)]
    if papers:
        for i, (spin, dx, w, h) in enumerate(((1, .10, 1.70, 1.67), (-5, .08, 1.66, 1.63))):
            p = flat(rounded([(0, 0), (w, 0, .01), (w, h, .01), (0, h)]), .010, .002, paper())
            out.append(up(p, (-.93 + dx, .27 - i * .035, .04), spin))
    front = up(cover(tint), (-.95, .20, .02), -gap)
    spine = tube([(-.94, .25, .05), (-.94, .25, H - .06)], .058, manila(tint or (0xfbe08c, 0xeebf52)))
    return group(out + [front, spine], at, 0, size)


def monitor(show=None, w=2.0, h=1.28, foot=True, glowing=1.0, bezel=0x15181c, z=.62):
    k = gloss(bezel, rough=.25)
    b = up(slab(w, h, .13, .075, .035, 8, 0, mat=k), (0, 0, z + h / 2))
    back = up(slab(w * .86, h * .8, .16, .16, .07, 8, 0, mat=solid(0x2a2f35, .4)), (0, .12, z + h / 2))
    s = picture(screen() if show is None else show, w - .15, h - .17, .08, 1, glowing)
    up(s, (0, -.067, z + h / 2 + .012))
    led = ball(.012, (w / 2 - .10, -.066, z + .045), glow(0x7dff9a, 3), 2)
    out = [b, back, s, led]
    if foot:
        m = solid(0xd6dce1, .22, 1)
        out += [box((.30, .09, z + .10), (0, .12, z / 2 + .06), mat=m, bevel=.03)]
        f = lathe([(0, .0), (.62, 0), (.64, .015), (.635, .035), (.56, .055), (.20, .085), (0, .09)], m)
        f.scale, f.location = (1, .62, 1), (0, .10, 0)
        out.append(f)
    return group(out)


def screen(w=640, h=400, kind='aero'):
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    u, v = x / w, y / h
    d = np.hypot((u - .42) * 1.5, v - .55)
    c = [np.array(rgb(k)[:3]) for k in (0x7fe0fb, 0x2b9be2, 0x0f5cb0, 0x08366f)]
    a = np.stack([np.interp(d, (0, .30, .70, 1.15), [q[i] for q in c]) for i in range(3)], -1)
    for y0, amp, p, k, t in ((.70, .12, .4, .50, .10), (.60, .10, 2.1, .32, .16), (.82, .07, 3.6, .30, .08)):
        e = v - (y0 + amp * np.sin(u * 5.2 + p))
        a += (np.where(e < 0, np.exp(-(e / .012) ** 2), np.exp(-e / t)) * k * .42)[..., None] * np.array([.6, .92, 1])
    return np.clip(a, 0, 1).astype(np.float32)


def gem_mark(size=1, thick=.10, flat_=False):
    out = []
    for (x, y), c in (((0, .235), (0xff8a4c, 0xe2360e)), ((.235, 0), (0xb4ec58, 0x4c9c08)), ((0, -.235), (0xffe066, 0xf09a00)), ((-.235, 0), (0x6cc4ff, 0x0f62c4))):
        k = gloss(c[1], rough=.18)
        fade(k, c[1], c[0], 'Y', -.10, .12)
        s = slab(.296 * size, .296 * size, thick * size, .055 * size, .026 * size, 8, .02 * size, (x * size, y * size, 0), (0, 0, math.pi / 4), k)
        out.append(s)
    return out


def cd(r=1.0, hole=.075):
    m, t, b, o = nodes('cd')
    put(b, Base_Color=(.92, .93, .95, 1), Metallic=1, Roughness=.13)
    b.inputs['Coat Weight'].default_value = 1
    c, x, s, k, g = (t.nodes.new(f'ShaderNode{n}') for n in ('TexCoord', 'SeparateXYZ', 'Math', 'ValToRGB', 'Mix'))
    s.operation, g.data_type = 'ARCTAN2', 'RGBA'
    w = t.nodes.new('ShaderNodeMath')
    w.operation, w.inputs[1].default_value = 'MULTIPLY', 2 / math.pi
    fr = t.nodes.new('ShaderNodeMath')
    fr.operation = 'FRACT'
    l = t.links.new
    l(c.outputs['Object'], x.inputs[0]), l(x.outputs[1], s.inputs[0]), l(x.outputs[0], s.inputs[1]), l(s.outputs[0], w.inputs[0]), l(w.outputs[0], fr.inputs[0]), l(fr.outputs[0], k.inputs[0])
    e = k.color_ramp.elements
    e[0].position, e[0].color, e[1].position, e[1].color = 0, rgb(0xe9edf2), 1, rgb(0xe9edf2)
    for p, h in ((.18, 0xdfe6ee), (.30, 0xffb0c8), (.38, 0xffe6a0), (.46, 0xb8ffc0), (.54, 0xa0ecff), (.63, 0xc4b4ff), (.74, 0xf2f4f8)):
        e.new(p).color = rgb(h)
    l(k.outputs[0], b.inputs['Base Color'])
    clear = glass(0xf2f8ff, .02, 1.45)
    plate = flat(disc(0, 0, r, n=128), .035, .012, m, holes=(disc(0, 0, r * .19, n=64)[::-1],))
    hub = flat(disc(0, 0, r * .19, n=64), .03, .01, clear, holes=(disc(0, 0, r * hole, n=48)[::-1],))
    ring = flat(disc(0, 0, r * .235, n=64), .037, .004, chrome(0xc8d0d8, .25), holes=(disc(0, 0, r * .215, n=64)[::-1],))
    return [plate, hub, ring]


def solidify(o):
    d = bpy.context.evaluated_depsgraph_get()
    m = bpy.data.meshes.new_from_object(o.evaluated_get(d))
    q = link(bpy.data.objects.new(o.name + '-m', m))
    q.matrix_world = o.matrix_world
    bpy.data.objects.remove(o)
    return q


def bend(o, fn, cuts=3):
    o = solidify(o)
    b = bmesh.new()
    b.from_mesh(o.data)
    bmesh.ops.triangulate(b, faces=b.faces)
    for _ in range(cuts):
        long = [e for e in b.edges if e.calc_length() > .05]
        bmesh.ops.subdivide_edges(b, edges=long, cuts=1, use_grid_fill=True)
        bmesh.ops.triangulate(b, faces=b.faces)
    for v in b.verts:
        v.co = fn(v.co)
    b.to_mesh(o.data)
    b.free()
    return o


def cycle_arrows(size=1, thick=.03, mat=None, w=.30, h=.14):
    out = []
    for k in range(3):
        d1, d2 = Vector((-.5, -.866)), Vector((.5, -.866))
        n1, n2 = Vector((.866, -.5)), Vector((-.866, -.5))
        p = Vector((0, 1))
        a, b = p + d1 * .48, p + d2 * .58
        pts = [(*a, 0), (*(a + n1 * w), 0), (0, 1 - 2 * w, .04), (*(b + n2 * w), 0), (*(b + n2 * (w + h)), .02), (*(b + d2 * .46 + n2 * w / 2), .02), (*(b - n2 * h), .02), (*b, 0), (*p, .20)]
        t = math.radians(120 * k)
        r = [((x * math.cos(t) - y * math.sin(t)) * size, (x * math.sin(t) + y * math.cos(t)) * size, c * size) for x, y, c in pts]
        out.append(flat(rounded(r, 6), thick, thick * .3, mat or gloss(0x1f7fd4)))
    return out


def crumple(r, at, seed, tone=0xf6f8fa):
    o = ball(r, at, paper(tone), 5, 'crumple')
    for v in o.data.vertices:
        d = v.co.normalized()
        a = sum(abs(noise.noise(d * f + Vector((seed, f, 0)))) * k for f, k in ((1.7, .55), (3.6, .30), (7.5, .13)))
        v.co = d * r * (1.12 - a * .72)
    o.data.shade_flat()
    return o


def bin_(full=False):
    g = glass(0xffffff, .16, 1.42, name='bin')
    b = g.node_tree.nodes['Principled BSDF']
    put(b, Base_Color=rgb(0xe9f3fa))
    b.inputs['Transmission Weight'].default_value = .72
    b.inputs['Emission Color'].default_value, b.inputs['Emission Strength'].default_value = rgb(0xd2e8fa), .30
    b.inputs['Coat Weight'].default_value, b.inputs['Coat Roughness'].default_value = 1, .03
    r0, r1, H = .60, .82, 1.62
    lathe([(0, .03), (r0 - .03, .03), (r0, .07), (r1, H), (r1 - .045, H), (r0 - .045, .10), (0, .10)], g, 128)
    rim = lathe([(r1 + .035 * math.cos(a), H + .035 * math.sin(a)) for a in (2 * math.pi * i / 16 for i in range(17))], gloss(0xe9eff4, .8, .3), 128)
    lathe([(r0 - .02, .0), (r0 + .035, .0), (r0 + .045, .04), (r0 + .035, .085), (r0 - .02, .085)], gloss(0xcfd9e2, .8, .35), 128)
    k = gloss(0x1b7fe0, 1, .25)
    fade(k, 0x0f56b4, 0x46a8f6, 'Z', .45, 1.25)

    def wrap(c):
        z = c.y + .84
        r = r0 + (r1 - r0) * (z - .07) / (H - .07) + .012 + c.z
        a = c.x / r - math.pi / 2
        return Vector((r * math.cos(a), r * math.sin(a), z))
    for o in cycle_arrows(.44, .03, k):
        bend(o, wrap)
    if full:
        rng = np.random.default_rng(5)
        for i in range(17):
            z = .30 + .085 * i
            a, q = rng.uniform(0, 6.28), rng.uniform(.10, .42)
            crumple(rng.uniform(.22, .31), (q * math.cos(a), q * math.sin(a), min(z, 1.45)), i * 3.7)
        for i, (x, y, z, r) in enumerate(((-.36, -.10, 1.68, .30), (.30, -.22, 1.70, .33), (.06, .22, 1.80, .32), (-.02, -.34, 1.78, .24), (.46, .20, 1.66, .24), (-.46, .24, 1.66, .24))):
            crumple(r, (x, y, z), 40 + i * 2.3, 0xffffff if i % 3 else 0xeaf2fa)


def drive(led=0x4dff5a, top=None, front=()):
    a, d = solid(0xd9dee3, .28, .75, .4), solid(0x2b3036, .3, 0, .9)
    fade(a, 0xb4bcc4, 0xf2f5f7, 'Z', -.2, .24)
    box((2.06, 1.46, .44), (0, 0, .27), mat=a, bevel=.07, seg=8)
    slab(1.72, 1.12, .03, .12, .012, 5, 0, (0, .04, .492), mat=steel(0xe4e9ed, .24))
    flat_ = flat(rounded([(-.93, -.13, .05), (.93, -.13, .05), (.93, .13, .05), (-.93, .13, .05)]), .03, .008, d)
    up(flat_, (0, -.735, .27))
    ball(.036, (.78, -.752, .27), glow(led, 5), 3).scale = (1, .5, 1)
    lamp((.78, -1.05, .30), (.78, -.7, .2), .12, 1.1, led)
    for x in (-.8, .8):
        for y in (-.5, .5):
            box((.26, .26, .06), (x, y, .03), mat=solid(0x1b1d20, .7), bevel=.02)
    for o in front:
        o.location.y -= .752
    if top:
        e = group(top, (0, .04, .52), 0, 1)
        return e


def panel_(w, h, show, frame=0x2f7fc8, thick=.09, rim=.09, bar=.16, z=0, lean=10, spin=0, glowing=.9, buttons=True):
    k = gloss(frame, 1, .2)
    fade(k, 0x1c5fa8, 0x8fcbf5, 'Y', -h / 2, h / 2)
    p = [slab(w, h, thick, .07, .03, 8, 0, mat=k)]
    q = picture(show, w - rim * 2, h - rim - bar, .3, .5, glowing)
    q.location = (0, (rim - bar) / 2, thick / 2 + .004)
    p.append(q)
    if buttons:
        for i, (c, s) in enumerate(((0xd8432a, .20), (0x7fb4dc, .13), (0x7fb4dc, .13))):
            x = w / 2 - .12 - (0, .19, .335)[i] - s / 2 + .04
            p.append(slab(s, .085, .02, .02, .006, 4, 0, (x, h / 2 - bar / 2, thick / 2 + .006), mat=gloss(c)))
    e = stand(p, (0, 0, z + h / 2 * math.cos(math.radians(lean))), spin, lean)
    return e


def page_art(w=600, h=420, kind='doc'):
    a = np.ones((h, w, 3), np.float32) * np.array([.98, .985, .99], np.float32)
    c = lambda x: np.array(rgb(x)[:3], np.float32)
    if kind == 'term':
        a[:] = .004
        a += np.linspace(.05, 0, h)[:, None, None]
    elif kind == 'shell':
        a[:] = c(0x0d3f86)
        a += np.linspace(.10, 0, h)[:, None, None] * np.array([.6, .9, 1.3], np.float32)
    elif kind == 'graph':
        a[:] = c(0x02280c)
        for i in range(0, w, 50):
            a[:, i:i + 3] = c(0x0f6a28)
        for j in range(0, h, 42):
            a[j:j + 3] = c(0x0f6a28)
        rng = np.random.default_rng(4)
        y = np.interp(np.arange(w), np.linspace(0, w, 15), np.array([.75, .70, .78, .42, .55, .30, .62, .48, .66, .25, .38, .58, .44, .60, .52])) * h
        for x in range(w):
            y1, y2 = sorted((y[x], y[max(0, x - 1)]))
            a[int(y1) - 5:int(y2) + 6, x] = c(0x6dff55)
            a[int(y[x]) + 6:, x] = a[int(y[x]) + 6:, x] * .55 + c(0x1f9a34) * .45
    elif kind == 'app':
        a[40:h - 40, 40:240] = np.linspace(0, 1, h - 80)[:, None, None] * (c(0x1c62b4) - c(0x8cc8f8)) + c(0x8cc8f8)
        for i in range(8):
            a[60 + i * 40:78 + i * 40, 280:280 + (260 if i % 4 != 3 else 150)] = c(0xa4b8cc)
    return a


def shield_(q, rim=True):
    n = 40
    e = lambda t: (.86 * (1 - .06 * t) if t < .25 else .86 * math.sqrt(max(0, 1 - ((t - .25) / .75) ** 2.05)) ** 1.05 * .985)
    top = lambda s: .92 - .17 * math.sin(math.pi / 2 * abs(s)) ** .8 if 0 else .95 - .14 * abs(s) ** .6 + .02 * math.sin(abs(s) * math.pi)
    pts = [(e(i / n), .81 - 1.78 * i / n) for i in range(n + 1)]
    pts += [(-x, y) for x, y in pts[-2::-1]]
    pts += [(-.86 + 1.72 * i / 24, top(-1 + 2 * i / 24)) for i in range(1, 24)]
    pts = pts[::-1]
    soft = []
    for i, (x, y) in enumerate(pts):
        u, v = Vector((x, y)) - Vector(pts[i - 1]), Vector(pts[(i + 1) % len(pts)]) - Vector((x, y))
        soft.append((x, y, .07) if u.length > 0 and v.length > 0 and abs(u.angle_signed(v)) > .4 else (x, y))
    pts = rounded(soft, 10)
    out = []
    if rim:
        out.append(prism([(x * 1.105, y * 1.10 - .003) for x, y in pts], .16, .06, 8, .02, mat=chrome(0xf4f7f9, .16)))
    m, t, b, o = nodes('shield')
    put(b, Roughness=.22)
    b.inputs['Coat Weight'].default_value, b.inputs['Coat Roughness'].default_value = 1, .02
    c, s = t.nodes.new('ShaderNodeTexCoord'), t.nodes.new('ShaderNodeSeparateXYZ')
    l = t.links.new
    l(c.outputs['Object'], s.inputs[0])

    def math_(op, a, k=None):
        z = t.nodes.new('ShaderNodeMath')
        z.operation = op
        for i, v in enumerate((a, k)):
            if v is None:
                continue
            if isinstance(v, (int, float)):
                z.inputs[i].default_value = v
            else:
                l(v, z.inputs[i])
        return z.outputs[0]

    def mix(f, a, k):
        z = t.nodes.new('ShaderNodeMix')
        z.data_type = 'RGBA'
        l(f, z.inputs[0])
        for i, v in ((6, a), (7, k)):
            if isinstance(v, tuple):
                z.inputs[i].default_value = v
            else:
                l(v, z.inputs[i])
        return z.outputs[2]
    x, y = s.outputs[0], s.outputs[1]
    r = t.nodes.new('ShaderNodeMapRange')
    r.inputs['From Min'].default_value, r.inputs['From Max'].default_value = -1, .9
    l(y, r.inputs[0])
    odd = math_('LESS_THAN', math_('MULTIPLY', x, math_('SUBTRACT', y, .02)), 0)
    a = mix(r.outputs[0], rgb(q[0][1]), rgb(q[0][0]))
    k = mix(r.outputs[0], rgb(q[1][1]), rgb(q[1][0]))
    col = mix(odd, k, a)
    line = math_('LESS_THAN', math_('MINIMUM', math_('ABSOLUTE', x), math_('ABSOLUTE', math_('SUBTRACT', y, .02))), .012)
    l(mix(line, col, rgb(0xffffff)), b.inputs['Base Color'])
    f = prism(pts, .24, .05, 8, 0, mat=m, rings=30)
    for v in f.data.vertices:
        if v.co.z > 0:
            v.co.z += .17 * max(0, 1 - (v.co.x / .92) ** 2) * max(0, 1 - ((v.co.y - .1) / 1.1) ** 2)
    f.data.update()
    f.location.z = .05
    out.append(f)
    return out


def glyph(t, size, c=0xffffff, font='bold', deep=.03, at=(0, 0, .3), power=.55):
    m = gloss(c, 1, .3)
    b = m.node_tree.nodes['Principled BSDF']
    b.inputs['Emission Color'].default_value, b.inputs['Emission Strength'].default_value = rgb(c), power
    o = words(t, size, m, FONT[font], deep, .008)
    o.location = at
    return o


def bars_(rects, c=0xffffff, deep=.06, at=.3, turn=0, power=.55):
    m = gloss(c, 1, .3)
    b = m.node_tree.nodes['Principled BSDF']
    b.inputs['Emission Color'].default_value, b.inputs['Emission Strength'].default_value = rgb(c), power
    out = []
    for w, h, x, y, a in rects:
        o = slab(w, h, deep, min(w, h) * .32, .018, 5, 0, (x, y, at), (0, 0, math.radians(a)), m)
        out.append(o)
    return out


def button(c, r=.96, dome=.30):
    m = gloss(c[1], 1, .18)
    b = m.node_tree.nodes['Principled BSDF']
    b.inputs['Coat Roughness'].default_value = .015
    fade(m, c[0], c[1], 'Y', -.8, .55)
    n = 28
    ring = lathe([(r * .86, 0), (r * .98, .0), (r * 1.03, .05), (r * 1.03, .11), (r * .985, .16), (r * .92, .17), (r * .885, .14), (r * .86, .10)], chrome(0xf2f5f8, .14), 160)
    dome_ = lathe([(0, .02), (r * .90, .02)] + [(r * .90 * math.cos(math.pi / 2 * i / n), .10 + dome * math.sin(math.pi / 2 * i / n) ** .9) for i in range(n + 1)], m, 160)
    return [ring, dome_]


def clock(r=.95, hands=(10, 9)):
    out = [lathe([(r * .88, .06), (r * .90, .14), (r * .96, .18), (r * 1.03, .15), (r * 1.06, .06), (r * 1.04, -.02), (0, -.02)], chrome(0xe6ebf0, .12), 160)]
    f = solid(0xffffff, .35, coat=.6)
    out.append(lathe([(0, .05), (r * .9, .05)], f, 128))
    k = solid(0x2c3a48, .4)
    for i in range(60):
        a = math.radians(i * 6)
        big = i % 5 == 0
        l, w = (.13, .030) if big else (.05, .010)
        q = r * .80 - l / 2
        o = box((w, l, .012), (q * math.sin(a), q * math.cos(a), .056), (0, 0, -a), k, 0)
        out.append(o)
    h, m = hands
    for ang, l, w, z, c in (((h % 12 + m / 60) * 30, .46, .055, .075, 0x1c2a38), (m * 6, .70, .038, .09, 0x1c2a38), (210, .74, .014, .10, 0xd23a1e)):
        a = math.radians(ang)
        out.append(box((w, l * r, .012), (l * r * .40 * math.sin(a), l * r * .40 * math.cos(a), z), (0, 0, -a), solid(c, .35, coat=.6), .004, 2))
    out.append(lathe([(0, .12), (.05, .12), (.055, .10), (.055, .06), (0, .06)], gloss(0xd23a1e), 32))
    return out


def domed(o, r=.96, dome=.30, lift=.012):
    def f(c):
        q = min(math.hypot(c.x, c.y) / (r * .90), .999)
        return Vector((c.x, c.y, .10 + dome * math.sin(math.acos(q)) ** .9 + lift + c.z))
    return bend(o, f, 2)


def white(c=0xffffff, power=.5, rough=.3):
    m = gloss(c, 1, rough)
    b = m.node_tree.nodes['Principled BSDF']
    b.inputs['Emission Color'].default_value, b.inputs['Emission Strength'].default_value = rgb(c), power
    return m


def info_sign(m):
    return [flat(rounded([(-.25, -.56, .03), (.25, -.56, .03), (.25, -.45, .03), (.135, -.42, .03), (.135, .20, .03), (-.22, .20, .03), (-.22, .10, .03), (-.115, .07, .03), (-.115, -.42, .03), (-.25, -.45, .03)]), .04, .015, m), flat(disc(.0, .46, .155), .04, .015, m)]


def cross_sign(m, r=.46, w=.20):
    out = []
    for a in (45, -45):
        p = [(x * math.cos(math.radians(a)) - y * math.sin(math.radians(a)), x * math.sin(math.radians(a)) + y * math.cos(math.radians(a)), .05) for x, y in ((-w / 2, -r * 1.28), (w / 2, -r * 1.28), (w / 2, r * 1.28), (-w / 2, r * 1.28))]
        out.append(flat(rounded(p), .04, .015, m))
    return out


def tick(m, s=1, deep=.08):
    return flat(rounded([(-.52 * s, .02 * s, .06 * s), (-.34 * s, .20 * s, .05 * s), (-.12 * s, -.04 * s, .02), (.38 * s, .56 * s, .06 * s), (.56 * s, .40 * s, .06 * s), (-.12 * s, -.42 * s, .10 * s)]), deep, deep * .3, m)


def gear(r=.6, teeth=10, thick=.2, hole=.42, c=0xcfd6dd, rough=.22):
    p = []
    for i in range(teeth):
        a0 = 2 * math.pi * i / teeth
        for da, q in ((-.30, .78), (-.19, 1), (.19, 1), (.30, .78)):
            a = a0 + da * 2 * math.pi / teeth
            p.append((r * q * math.cos(a), r * q * math.sin(a), r * .05))
    m = solid(c, rough, 1)
    return [flat(rounded(p, 4), thick, thick * .16, m, holes=(disc(0, 0, r * hole, n=64)[::-1],)), flat(disc(0, 0, r * .62, n=64), thick * 1.18, thick * .1, m, holes=(disc(0, 0, r * hole, n=64)[::-1],))]


def lens_(r=.52, handle=.78, tilt=-45, c=0x6fc3f7):
    m = chrome(0xe4eaf0, .12)
    ring = flat(disc(0, 0, r, n=96), .13, .055, m, holes=(disc(0, 0, r - .10, n=96)[::-1],))
    g = prism(disc(0, 0, r - .08, n=64), .03, .01, 4, .055, mat=tinted((.86, .95, 1), .1, 1.4), rings=20)
    k = gloss(0x2b3138, 1, .25)
    a = math.radians(tilt)
    v = Vector((math.cos(a), math.sin(a), 0))
    p0, p1, p2 = v * (r - .02), v * (r + .16), v * (r + handle)
    return [ring, g, tube([p0, p1], .055, m), tube([p1, p1 + (p2 - p1) * .1, p1 + (p2 - p1) * .3, p2], .095, k), ball(.095, p2, k, 4), ball(.095, p1, k, 4)]


def printer(paper_=True):
    a, d = solid(0xe9edf0, .3, coat=.5), solid(0x3a4149, .32, coat=.6)
    fade(a, 0xc3ccd4, 0xfafbfc, 'Z', -.3, .35)
    box((1.86, 1.16, .50), (0, 0, .33), mat=a, bevel=.09, seg=8)
    box((1.70, .92, .16), (0, .06, .62), mat=d, bevel=.06, seg=8)
    box((1.40, .10, .20), (0, -.56, .30), mat=solid(0x15191d, .5), bevel=.02)
    box((1.36, .62, .035), (0, -.80, .185), mat=d, bevel=.012)
    if paper_:
        p = flat(rect(-.56, 0, .56, 1.0, .01), .012, .003, paper())
        up(p, (0, .40, .66), 0, -14)
        q = [flat(rect(-.58, 0, .58, .74, .01), .012, .003, paper())]
        r = picture(photo_file('lagoon'), .96, .52, .4, .4)
        r.location = (0, .36, .012)
        e = group(q + [r])
        e.location, e.rotation_euler = (0, -1.14, .215), (math.radians(3), 0, 0)
    for i, c in enumerate((0x59d95c, 0x9fb2c4, 0x9fb2c4)):
        b = lathe([(0, .03), (.04, .03), (.05, .015), (.05, 0)], glow(c, 1.6) if not i else gloss(c), 32)
        b.location = (.56 + i * .13, -.34, .70)
    slab(.34, .16, .02, .03, .006, 4, 0, (-.52, -.32, .705), mat=solid(0x7fc4ea, .12, coat=1))


def speaker(waves=True, w=1.02, h=1.62):
    a, k = solid(0x2b3036, .3, coat=.8), solid(0x14171a, .45)
    fade(a, 0x15181b, 0x59616a, 'Y', -.8, .9)
    cab = [slab(w, h, .92, .13, .06, 8, 0, mat=a)]

    def cone(y, r):
        rim = chrome(0xdfe5ea, .15)
        o = [lathe([(r * .94, .0), (r, .02), (r * 1.09, .035), (r * 1.12, .02), (r * 1.12, -.02)], rim, 96),
             lathe([(r * .95, .0), (r * .90, .035), (r * .83, .03), (r * .78, -.0), (r * .30, -.15), (r * .30, -.15)], k, 96),
             lathe([(r * .31, -.15), (r * .28, -.09), (r * .16, -.045), (0, -.03)], chrome(0xb9c3cc, .18), 64)]
        for q in o:
            q.location = (0, y, .485)
        return o
    s = cab + cone(-.28, .37) + cone(.46, .20)
    s[0].location.z = 0
    return s


def carton(open_=True):
    m, t, b, o = nodes('card')
    n, r = t.nodes.new('ShaderNodeTexNoise'), t.nodes.new('ShaderNodeValToRGB')
    n.inputs['Scale'].default_value, n.inputs['Detail'].default_value = 38, 6
    r.color_ramp.elements[0].color, r.color_ramp.elements[1].color = rgb(0xb98548), rgb(0xdcae70)
    r.color_ramp.elements[0].position, r.color_ramp.elements[1].position = .2, .8
    t.links.new(n.outputs[0], r.inputs[0]), t.links.new(r.outputs[0], b.inputs['Base Color'])
    put(b, Roughness=.75)
    d = solid(0x9a6a34, .85)
    W, H, T = 1.36, 1.02, .035
    for x in (-1, 1):
        box((T, W, H), (x * W / 2, 0, H / 2), mat=m, bevel=.008)
        box((W, T, H), (0, x * W / 2, H / 2), mat=m, bevel=.008)
    box((W, W, T), (0, 0, T / 2), mat=d, bevel=.005)
    if open_:
        for x in (-1, 1):
            f = box((W * .47, W, T), (0, 0, 0), mat=m, bevel=.008)
            f.location, f.rotation_euler = (x * (W / 2 + W * .20), 0, H + .10), (0, math.radians(-x * 24), 0)
            f = box((W, W * .47, T), (0, 0, 0), mat=m, bevel=.008)
            f.location, f.rotation_euler = (0, x * (W / 2 + W * .19), H + (.12 if x > 0 else -.14)), (math.radians(x * (28 if x > 0 else -34)), 0, 0)
    else:
        for x in (-1, 1):
            box((W, W * .496, T), (0, x * W * .25, H), mat=m, bevel=.008)
        box((W * 1.005, .20, .012), (0, 0, H + .022), mat=solid(0xe9cf9a, .25, coat=.8), bevel=.004)
    return m


def padlock(c=(0xfff0b4, 0xf2b63a)):
    k = solid(c[0], .24, .8, .6)
    fade(k, c[1], c[0], 'Y', -.4, .4)
    b = slab(1.0, .82, .36, .12, .05, 8, .02, mat=k)
    s = tube([(-.31, .30, 0), (-.31, .62, 0)] + [(-.31 * math.cos(a), .62 + .31 * math.sin(a), 0) for a in (math.pi * i / 24 for i in range(25))] + [(.31, .30, 0)], .085, chrome(0xe6ebf0, .1), seg=12)
    h = [flat(disc(0, .05, .10), .02, .004, solid(0x2a1c04, .5)), flat([(-.045, 0), (.045, 0), (.075, -.22), (-.075, -.22)], .02, .004, solid(0x2a1c04, .5))]
    for q in h:
        q.location.z = .205
    return [b, s, *h]


def key_(c=(0xfff0b4, 0xf2b63a), size=1):
    k = solid(c[0], .22, .8, .6)
    fade(k, c[1], c[0], 'Y', -.6, .6)
    bow = flat(disc(0, .52, .36, n=72), .11, .045, k, holes=(disc(0, .62, .13, n=48)[::-1],))
    stem = flat(rounded([(-.075, .22), (.075, .22), (.075, -.90, .03), (-.02, -.98, .02), (-.075, -.92, .02)][::-1]), .10, .03, k)
    bits = [flat(rounded([(.05, y), (.05, y - h), (w, y - h, .015), (w, y, .015)]), .09, .02, k) for y, h, w in ((-.44, .10, .22), (-.60, .13, .28), (-.80, .09, .20))]
    return stand([bow, stem, *bits], (0, 0, 0), 0, 0, size)


def pages(*items):
    return items


def tower(c=(0x59626c, 0x14181c)):
    k = solid(c[0], .3, coat=.9)
    fade(k, c[1], c[0], 'Z', -.8, .9)
    box((.78, 1.50, 1.72), (0, 0, .90), mat=k, bevel=.07, seg=8)
    p = slab(.62, 1.50, .02, .06, .008, 6, 0, mat=solid(0x0c0e11, .12, coat=1))
    up(p, (0, -.758, .92))
    for i in range(2):
        up(slab(.52, .13, .02, .02, .006, 4, 0, mat=steel(0x8e99a4, .3)), (0, -.772, 1.50 - i * .18))
    r = lathe([(.075, 0), (.085, .012), (.10, .012), (.105, 0)], chrome(), 48)
    up(r, (0, -.768, .98))
    up(lathe([(0, .004), (.07, .004)], glow(0x63c8ff, 3), 32), (0, -.768, .98))
    lamp((0, -1.0, .98), (0, -.7, .98), .16, 1.6, 0x63c8ff).visible_glossy = False
    for i in range(7):
        up(slab(.42, .018, .012, .006, .002, 3, 0, mat=solid(0x3b444d, .4)), (0, -.768, .36 + i * .045))


def usb(c=(0x55b4ff, 0x0f56b8)):
    k = gloss(c[0], 1, .22)
    fade(k, c[1], c[0], 'Y', -.35, .35)
    body = [slab(1.20, .56, .24, .12, .055, 8, .02, mat=k)]
    cap = slab(.12, .50, .20, .03, .02, 6, 0, (.63, 0, 0), mat=solid(0x20252a, .4))
    m = chrome(0xe6ebef, .14)
    plug = [slab(.50, .42, .15, .02, .012, 5, 0, (.90, 0, 0), mat=m)]
    for y in (-.10, .10):
        plug.append(slab(.09, .09, .152, .01, .004, 3, 0, (.98, y, .002), mat=solid(0x1a1d20, .6)))
    led = slab(.05, .05, .03, .02, .008, 4, 0, (-.44, 0, .135), mat=glow(0x8dffb0, 4))
    lab = slab(.56, .30, .012, .05, .004, 4, 0, (.06, 0, .146), mat=solid(0xe8f2fb, .35, coat=.6))
    return [*body, cap, *plug, led, lab]


def cable(points, r=.05, c=0x2f8f4a):
    n, out = 14, []
    p = [Vector(q) for q in points]
    p = [p[0] * 2 - p[1]] + p + [p[-1] * 2 - p[-2]]
    for i in range(1, len(p) - 2):
        for k in range(n):
            t = k / n
            out.append(.5 * (2 * p[i] + (p[i + 1] - p[i - 1]) * t + (2 * p[i - 1] - 5 * p[i] + 4 * p[i + 1] - p[i + 2]) * t * t + (3 * p[i] - 3 * p[i + 1] + p[i + 2] - p[i - 1]) * t ** 3))
    out.append(p[-2])
    return tube(out, r, gloss(c, .9, .3), seg=10)


def mouse():
    k = solid(0xe8edf1, .22, coat=.9)
    fade(k, 0xaab6c2, 0xffffff, 'Z', -.1, .5)
    b = ball(1, (0, 0, 0), k, 6)
    for v in b.data.vertices:
        x, y, z = v.co
        v.co = (x * .56 * (1 - .10 * y), y * .92, max(z, -.12) * .50 * (1 - .18 * y - .10 * y * y))
    b.location = (0, 0, .06)
    s = solid(0x5c6874, .5)
    for q in ([(0, -.90 + i * .045, 0) for i in range(17)],):
        o = tube(q, .012, s)
        o.data = o.data
        c = []
        for x, y, _ in q:
            yy = y / .92
            z = math.sqrt(max(0, 1 - yy * yy)) * .50 * (1 - .18 * yy - .10 * yy * yy)
            c.append((x, y, z + .062))
        bpy.data.objects.remove(o)
        tube(c, .012, s)
    w = lathe([(0, -.05), (.10, -.05), (.13, -.03), (.13, .03), (.10, .05), (0, .05)], solid(0x2f3840, .5, coat=.5), 48)
    w.rotation_euler, w.location = (0, math.radians(90), 0), (0, -.52, .43)
    up_ = cable([(0, .86, .12), (-.02, 1.08, .07), (.08, 1.30, .05), (.32, 1.38, .05), (.54, 1.24, .05), (.64, .98, .05)], .035, 0xa9b4bf)
    return b


def keyboard(w=2.2, d=.86):
    a = solid(0x2b3138, .3, coat=.7)
    b = [slab(w, d, .12, .08, .035, 8, 0, mat=a)]
    k = solid(0x4a535d, .35, coat=.5)
    fade(k, 0x343b43, 0x78838f, 'Y', -.4, .4)
    for r, n in enumerate((14, 14, 13, 12)):
        for i in range(n):
            s = (w - .14) / n
            b.append(slab(s * .86, .125, .06, .02, .014, 4, 0, (-w / 2 + .07 + s * (i + .5), d / 2 - .15 - r * .155, .08), mat=k, sides=8, cuts=5))
    x = -w / 2 + .07
    for wd in (.22, .16, .16, .96, .16, .16, .24):
        b.append(slab(wd * .93, .125, .06, .02, .014, 4, 0, (x + wd / 2, -d / 2 + .13, .08), mat=k, sides=8, cuts=5))
        x += wd * (w - .14) / 2.06
    return b


def scissors():
    s = solid(0xe4e9ee, .16, 1)
    r = gloss(0xe2371c, 1, .22)
    out = []
    for q in (1, -1):
        bl = flat(rounded([(q * -.02, -.06), (q * .13, .02), (q * .20, .62), (q * .06, 1.18, .01), (q * -.05, .55)] if q > 0 else [(.02, -.06), (.05, .55), (-.06, 1.18, .01), (-.20, .62), (-.13, .02)]), .05, .012, s)
        bl.location.z = .03 * q
        arm = tube([(q * -.03, -.05, .03 * q), (q * -.14, -.22, .03 * q), (q * -.20, -.32, .03 * q)], .062, r)
        ring = [(q * (-.30 + .19 * math.cos(a)) + q * .04 * math.sin(a), -.56 + .27 * math.sin(a), .03 * q) for a in (2 * math.pi * i / 40 for i in range(40))]
        rg = tube(ring, .072, r, closed=True)
        t = group([bl, arm, rg])
        t.rotation_euler.z = math.radians(-14 * q)
        out.append(t)
    out.append(lathe([(0, .10), (.05, .10), (.065, .085), (.065, -.09), (0, -.09)], chrome(0xc4ccd4, .2), 40))
    return out


def palette():
    m, t, b, o = nodes('wood')
    c, w, r, mp = (t.nodes.new(f'ShaderNode{n}') for n in ('TexCoord', 'TexNoise', 'ValToRGB', 'Mapping'))
    mp.inputs['Scale'].default_value = (1.2, 9, 1)
    w.inputs['Scale'].default_value, w.inputs['Detail'].default_value, w.inputs['Distortion'].default_value = 3, 8, .6
    r.color_ramp.elements[0].color, r.color_ramp.elements[1].color = rgb(0xa9682c), rgb(0xe8b778)
    r.color_ramp.elements[0].position, r.color_ramp.elements[1].position = .30, .70
    l = t.links.new
    l(c.outputs['Object'], mp.inputs[0]), l(mp.outputs[0], w.inputs[0]), l(w.outputs[0], r.inputs[0]), l(r.outputs[0], b.inputs['Base Color'])
    put(b, Roughness=.35)
    b.inputs['Coat Weight'].default_value = .8
    n, pts = 90, []
    for i in range(n):
        a = 2 * math.pi * i / n
        q = 1 - .34 * math.exp(-((a - 5.62) / .33) ** 2) + .05 * math.sin(2 * a + .6)
        pts.append((1.02 * q * math.cos(a), .80 * q * math.sin(a)))
    out = [flat(pts, .085, .03, m, holes=(disc(.42, -.18, .13, .10)[::-1],))]
    for i, (x, y, h) in enumerate(((-.62, .22, 0xe32c1c), (-.30, .50, 0xffb400), (.12, .56, 0xffe92e), (.52, .40, 0x3fae22), (-.70, -.16, 0x8c3fc4), (-.42, -.48, 0x1c74dc), (.02, -.54, 0x16b4c8))):
        q = ball(.155, (x, y, .05), gloss(h, 1, .12), 4)
        for v in q.data.vertices:
            v.co *= 1 + .16 * noise.noise(v.co * 7 + Vector((i * 3, 0, 0)))
        q.scale = (1.05, .92, .42)
        out.append(q)
    return out


def brush(c=0xe08a1c, tip=0x1c74dc):
    w, m = gloss(c, 1, .2), chrome(0xe8edf1, .14)
    h = [lathe([(0, 0), (.040, .02), (.062, .20), (.075, .62), (.062, .98), (.052, 1.10)], w, 40), lathe([(.053, 1.10), (.075, 1.12), (.078, 1.16), (.072, 1.20), (.080, 1.24), (.086, 1.38)], m, 40)]
    b = solid(0x3a2414, .7)
    fade(b, 0x5a3a20, tip, 'Z', 1.50, 1.62)
    h.append(lathe([(.084, 1.37), (.105, 1.46), (.098, 1.58), (.060, 1.72), (.020, 1.82), (0, 1.85)], b, 40))
    return group(h)


def calculator():
    k = solid(0xdfe6ec, .28, coat=.8)
    fade(k, 0x9fb0c0, 0xf8fafc, 'Y', -.9, .9)
    out = [slab(1.30, 1.80, .26, .14, .055, 8, .01, mat=k)]
    out.append(slab(1.10, .42, .03, .05, .01, 5, 0, (0, .60, .145), mat=solid(0x26323c, .2, coat=1)))
    lcd = solid(0xc6dcc0, .35, coat=.8)
    b = lcd.node_tree.nodes['Principled BSDF']
    b.inputs['Emission Color'].default_value, b.inputs['Emission Strength'].default_value = rgb(0xb8d4ae), .25
    out.append(slab(1.02, .34, .02, .03, .006, 4, 0, (0, .60, .158), mat=lcd))
    o = words('128.7', .30, solid(0x16241a, .6), FONT['semi'], .003, 0, 'RIGHT')
    o.location = (.45, .60, .172)
    out.append(o)
    for r in range(4):
        for c in range(4):
            h = (0xff8a5c, 0xd63a12) if (r, c) == (0, 0) else (0x86c8f6, 0x2070c0) if c == 3 else (0xffffff, 0xc4ced8)
            g = gloss(h[0], 1, .25)
            fade(g, h[1], h[0], 'Y', -.10, .10)
            out.append(slab(.225, .195, .10, .05, .03, 6, .012, (-.405 + c * .27, .20 - r * .25, .165), mat=g, sides=12, cuts=8))
    return out


def notepad():
    b, p = gloss(0x3f94d8, .9, .3), paper()
    fade(b, 0x1e64a8, 0x86c6f2, 'Y', 0, 1.7)
    out = [flat(rounded([(0, 0, .05), (1.34, 0, .05), (1.34, 1.66, .05), (0, 1.66, .05)]), .05, .018, b)]
    for i in range(5):
        q = flat(rounded([(.04, .04), (1.30, .04, .02), (1.30, 1.62), (.04, 1.62)]), .016, .003, p)
        q.location.z = .035 + i * .018
        q.rotation_euler.z = math.radians((i % 3 - 1) * .3)
        out.append(q)
    for o in rules(.14, 1.32, 1.04, 9, .125, .018, 0x86a9cc, .122, .7):
        out.append(o)
    w = chrome(0xeef2f5, .1)
    for i in range(11):
        x = .13 + i * .108
        out.append(tube([(x, 1.57 + .10 * math.cos(a), .06 + .12 * math.sin(a)) for a in (math.radians(-150 + 300 * k / 20) for k in range(21))], .017, w, seg=6))
        out[-1].rotation_euler = (0, 0, 0)
        h = flat(disc(x, 1.49, .022), .004, 0, solid(0x3a4a58, .8))
        h.location.z = .121
        out.append(h)
    return out


def pencil(c=0xffc21c):
    n = 6
    k, w, g = gloss(c, 1, .25), solid(0xe9c48c, .6), solid(0x23272b, .4)
    out = [lathe([(.075, .24), (.078, .25), (.078, 1.40)], k, 6), lathe([(.012, .055), (.030, .10), (.076, .245)], w, 24), lathe([(0, 0), (.012, .056), (.030, .10)], g, 24)]
    out.append(lathe([(.080, 1.40), (.082, 1.41), (.079, 1.44), (.083, 1.47), (.079, 1.50), (.080, 1.53)], solid(0xd7dde2, .2, 1), 32))
    out.append(lathe([(.075, 1.53), (.076, 1.63), (.060, 1.68), (0, 1.69)], solid(0xe88a8a, .6), 32))
    return group(out)


def battery(level=.8):
    m = chrome(0xdfe5ea, .16)
    c = glass(0xf2f9ff, 0, 1.02)
    c.node_tree.nodes['Principled BSDF'].inputs['Coat Weight'].default_value = 1
    lathe([(.33, .14), (.33, 1.42)], c, 96)
    k = gloss(0x57c62e, 1, .2)
    fade(k, 0x2d8c10, 0xa2ec62, 'X', -.3, .3)
    b = k.node_tree.nodes['Principled BSDF']
    b.inputs['Emission Color'].default_value, b.inputs['Emission Strength'].default_value = rgb(0x6fe03a), .35
    lathe([(0, .15), (.29, .15), (.295, .17), (.295, .15 + 1.25 * level), (.28, .17 + 1.25 * level), (0, .17 + 1.25 * level)], k, 96)
    lathe([(0, 0), (.34, 0), (.36, .02), (.36, .13), (.34, .15), (0, .15)], m, 96)
    lathe([(0, 1.41), (.34, 1.41), (.36, 1.43), (.36, 1.52), (.33, 1.56), (.14, 1.57), (.135, 1.66), (.12, 1.68), (0, 1.68)], m, 96)


def flag(c=0xffffff, pole=1.8):
    m = solid(c, .4, coat=.4)
    fade(m, 0x9fc4ea, 0xffffff, 'Y', -.17, .10)
    f = lambda x, y: (x + .62, .16 * math.sin((x + .55) * 4.6) * (x + .60) / 1.2, y + 1.34 + .06 * math.sin((x + .6) * 4.2))
    s = sheet(1.16, .72, 60, 20, f, m, 'flag')
    s.modifiers.new('s', 'SOLIDIFY').thickness = .02
    lathe([(0, 0), (.035, 0), (.035, pole - .05), (.06, pole - .04), (.06, pole + .02), (.03, pole + .06), (0, pole + .07)], chrome(0xdfe5eb, .15), 40)
    return s


def window_(w=1.9, h=1.45, kind='app', **k):
    return panel_(w, h, page_art(kind=kind), **k)


def wheel(r=.9):
    m, t, b, o = nodes('wheel')
    c, x, s, k = (t.nodes.new(f'ShaderNode{n}') for n in ('TexCoord', 'SeparateXYZ', 'Math', 'CombineColor'))
    k.mode, s.operation = 'HSV', 'ARCTAN2'
    d = t.nodes.new('ShaderNodeMath')
    d.operation, d.inputs[1].default_value = 'DIVIDE', 2 * math.pi
    a = t.nodes.new('ShaderNodeMath')
    a.inputs[1].default_value = .5
    l = t.links.new
    l(c.outputs['Object'], x.inputs[0]), l(x.outputs[1], s.inputs[0]), l(x.outputs[0], s.inputs[1]), l(s.outputs[0], d.inputs[0]), l(d.outputs[0], a.inputs[0]), l(a.outputs[0], k.inputs[0])
    k.inputs[1].default_value, k.inputs[2].default_value = .88, .95
    l(k.outputs[0], b.inputs['Base Color'])
    put(b, Roughness=.2)
    b.inputs['Coat Weight'].default_value = 1
    return [lathe([(0, .10), (r * .8, .09), (r * .95, .05), (r, 0), (r * .96, -.04), (0, -.05)], m, 128)]


def swatches(cs=(0xe5401e, 0xf6a800, 0x62b81e, 0x1c7edb, 0x7e49c8)):
    out = []
    for i, c in enumerate(cs):
        k = gloss(c, 1, .25)
        p = [flat(rounded([(-.17, -.10, .05), (.17, -.10, .05), (.17, 1.10, .05), (-.17, 1.10, .05)]), .022, .006, paper()), flat(rounded([(-.145, .14, .03), (.145, .14, .03), (.145, 1.075, .03), (-.145, 1.075, .03)]), .012, .004, k)]
        p[1].location.z = .014
        g = group(p)
        g.rotation_euler.z, g.location.z = math.radians(38 - i * 19), i * .025
        out.append(g)
    out.append(lathe([(0, .16), (.04, .16), (.055, .15), (.055, 0), (0, 0)], chrome(), 32))
    return out


def calendar(day='24', head=0xd8391c):
    k = gloss(head, 1, .25)
    out = [flat(rounded([(0, 0, .05), (1.3, 0, .05), (1.3, 1.24, .05), (0, 1.24, .05)]), .10, .02, paper()), flat(rounded([(0, .92), (1.3, .92), (1.3, 1.24, .05), (0, 1.24, .05)]), .115, .02, k)]
    for i in range(4):
        for j in range(6):
            q = flat(rect(.12 + j * .185, .70 - i * .185, .24 + j * .185, .80 - i * .185, .01), .006, 0, solid(0xd8391c if j == 5 else 0x9fb4c8, .7))
            q.location.z = .052
            out.append(q)
    for x in (.30, 1.0):
        out.append(tube([(x, 1.20 + .13 * math.cos(a), .13 * math.sin(a)) for a in (2 * math.pi * i / 24 for i in range(24))], .024, chrome(), closed=True))
    return out


def rj45(c=0xd8e6f0):
    g = glass(0xf0f7fc, .05, 1.42)
    out = [slab(.50, .56, .34, .03, .02, 5, 0, (0, .28, 0), mat=g), slab(.18, .40, .05, .02, .015, 4, 0, (0, .10, .22), (math.radians(8), 0, 0), g)]
    for i in range(8):
        out.append(box((.032, .26, .02), (-.175 + i * .05, .42, .15), mat=solid(0xf0b830, .2, 1), bevel=.004))
    for i, c in enumerate((0xff8a1c, 0x3aa82c, 0x2a74d8, 0x9a5a2c)):
        out.append(tube([(-.15 + i * .10, .30, 0), (-.12 + i * .08, -.02, 0)], .035, gloss(c)))
    return out
