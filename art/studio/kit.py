import bpy, bmesh, math, sys, os
import numpy as np
from mathutils import Vector, Matrix, noise

ARGS = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []


def start(w, h, samples=128, view='AgX', look='None', clear=False, noise_limit=.01):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    s.render.engine = 'CYCLES'
    p = bpy.context.preferences.addons['cycles'].preferences
    for kind in ('METAL', 'OPTIX', 'CUDA'):
        try:
            p.compute_device_type = kind
            break
        except TypeError:
            pass
    p.get_devices()
    for d in p.devices:
        d.use = d.type != 'CPU'
    s.cycles.device = 'GPU' if any(d.use for d in p.devices) and not os.environ.get('CPU') else 'CPU'
    s.cycles.samples, s.cycles.use_adaptive_sampling, s.cycles.adaptive_threshold = samples, True, noise_limit
    s.cycles.use_denoising, s.cycles.denoiser = True, 'OPENIMAGEDENOISE'
    s.cycles.max_bounces, s.cycles.transmission_bounces, s.cycles.glossy_bounces = 16, 14, 8
    s.cycles.caustics_refractive = s.cycles.caustics_reflective = True
    s.cycles.blur_glossy = .3
    s.cycles.sample_clamp_indirect = 8
    s.render.resolution_x, s.render.resolution_y, s.render.resolution_percentage = w, h, 100
    s.render.film_transparent = clear
    s.cycles.film_transparent_glass, s.cycles.film_transparent_roughness = clear, .4
    s.view_settings.view_transform, s.view_settings.look = view, look
    s.world = bpy.data.worlds.new('w')
    s.world.use_nodes = True
    return s


def load(a, name='px'):
    h, w = a.shape[:2]
    i = bpy.data.images.new(name, w, h, alpha=True, float_buffer=True)
    i.colorspace_settings.name = 'Linear Rec.709'
    p = np.ones((h, w, 4), np.float32)
    p[..., :a.shape[2]] = a
    i.pixels.foreach_set(p[::-1].ravel())
    i.pack()
    return i


def shoot(path, depth='8'):
    s = bpy.context.scene
    if 'floor' in bpy.data.objects and 'lit' not in bpy.data.collections:
        c = bpy.data.collections.new('lit')
        for o in s.objects:
            if o.type not in ('LIGHT', 'CAMERA', 'EMPTY') and o.name != 'floor':
                c.objects.link(o)
        g = bpy.data.collections.new('ground')
        g.objects.link(bpy.data.objects['floor'])
        for o in s.objects:
            if o.type == 'LIGHT' and (o.get('away') or o.get('floor')):
                o.light_linking.receiver_collection = c if o.get('away') else g
    i = s.render.image_settings
    if path.endswith('.npy'):
        t = path[:-4] + '.exr'
        shoot(t)
        m = bpy.data.images.load(t)
        a = np.empty(len(m.pixels), np.float32)
        m.pixels.foreach_get(a)
        np.save(path, a.reshape(m.size[1], m.size[0], 4)[::-1].astype(np.float16))
        os.remove(t)
        return
    if path.endswith('.exr'):
        i.file_format, i.color_depth, i.color_mode = 'OPEN_EXR', '16', 'RGBA'
    else:
        i.file_format, i.color_depth, i.color_mode = 'PNG', depth, 'RGBA' if s.render.film_transparent else 'RGB'
    s.render.filepath = path
    bpy.ops.render.render(write_still=True)


def rgb(h, a=1):
    f = lambda c: c / 12.92 if c <= .04045 else ((c + .055) / 1.055) ** 2.4
    return tuple(f((h >> k & 255) / 255) for k in (16, 8, 0)) + (a,)


def link(o):
    bpy.context.scene.collection.objects.link(o)
    return o


def nodes(name):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    t = m.node_tree
    b = t.nodes['Principled BSDF']
    return m, t, b, t.nodes['Material Output']


def put(b, **k):
    for n, v in k.items():
        b.inputs[n.replace('_', ' ')].default_value = v
    return b


def solid(color, rough=.4, metal=0, coat=0, name='solid', **k):
    m, t, b, o = nodes(name)
    put(b, Base_Color=rgb(color) if isinstance(color, int) else color, Roughness=rough, Metallic=metal)
    b.inputs['Coat Weight'].default_value, b.inputs['Coat Roughness'].default_value = coat, .03
    return m


def glass(tint=0xffffff, rough=0, ior=1.48, density=0, deep=None, name='glass'):
    m, t, b, o = nodes(name)
    put(b, Base_Color=(1, 1, 1, 1), Roughness=rough, IOR=ior)
    b.inputs['Transmission Weight'].default_value = 1
    if density:
        v = t.nodes.new('ShaderNodeVolumeAbsorption')
        v.inputs['Color'].default_value, v.inputs['Density'].default_value = rgb(tint), density
        t.links.new(v.outputs[0], o.inputs['Volume'])
    else:
        b.inputs['Base Color'].default_value = rgb(tint)
    return m


def tinted(through, thick, ior=1.48, rough=0, name='tinted'):
    d = [-math.log(max(c, .004)) / thick for c in through]
    m = glass(0xffffff, rough, ior, max(d), name=name)
    v = next(n for n in m.node_tree.nodes if n.type == 'VOLUME_ABSORPTION')
    v.inputs['Color'].default_value = tuple(1 - x / max(d) for x in d) + (1,)
    return m


def glow(color, power, name='glow'):
    m, t, b, o = nodes(name)
    t.nodes.remove(b)
    e = t.nodes.new('ShaderNodeEmission')
    e.inputs[0].default_value, e.inputs[1].default_value = rgb(color) if isinstance(color, int) else color, power
    t.links.new(e.outputs[0], o.inputs[0])
    return m


def mesh(name, verts, faces, mat=None, smooth=True):
    d = bpy.data.meshes.new(name)
    d.from_pydata(verts, [], faces)
    d.update()
    o = link(bpy.data.objects.new(name, d))
    if mat:
        d.materials.append(mat)
    if smooth:
        d.shade_smooth()
    return o


def box(size, at=(0, 0, 0), turn=(0, 0, 0), mat=None, bevel=.02, seg=6, name='box'):
    b = bmesh.new()
    bmesh.ops.create_cube(b, size=1)
    bmesh.ops.scale(b, vec=size, verts=b.verts)
    if bevel:
        bmesh.ops.bevel(b, geom=b.edges[:], offset=bevel, segments=seg, profile=.5, affect='EDGES', clamp_overlap=True)
    d = bpy.data.meshes.new(name)
    b.to_mesh(d)
    b.free()
    o = link(bpy.data.objects.new(name, d))
    o.location, o.rotation_euler = at, turn
    if mat:
        d.materials.append(mat)
    d.shade_smooth()
    o.modifiers.new('n', 'WEIGHTED_NORMAL')
    return o


def slab(w, h, deep, radius, bevel=.02, seg=8, dome=0, at=(0, 0, 0), turn=(0, 0, 0), mat=None, name='slab', cuts=16, sides=40):
    pts = []
    for cx, cy, a0 in ((w / 2 - radius, h / 2 - radius, 0), (-w / 2 + radius, h / 2 - radius, 90), (-w / 2 + radius, -h / 2 + radius, 180), (w / 2 - radius, -h / 2 + radius, 270)):
        for i in range(cuts + 1):
            a = math.radians(a0 + 90 * i / cuts)
            pts.append((cx + radius * math.cos(a), cy + radius * math.sin(a)))
    out = []
    for a, b in zip(pts, pts[1:] + pts[:1]):
        k = max(1, round(math.hypot(b[0] - a[0], b[1] - a[1]) / max(w, h) * sides))
        out += [(a[0] + (b[0] - a[0]) * i / k, a[1] + (b[1] - a[1]) * i / k) for i in range(k)]
    return prism(out, deep, bevel, seg, dome, at, turn, mat, name)


def prism(pts, deep, bevel=.02, seg=8, dome=0, at=(0, 0, 0), turn=(0, 0, 0), mat=None, name='prism', rings=40):
    n = len(pts)
    cx, cy = sum(p[0] for p in pts) / n, sum(p[1] for p in pts) / n
    nor = []
    for i in range(n):
        a, b = pts[i - 1], pts[(i + 1) % n]
        dx, dy = b[0] - a[0], b[1] - a[1]
        l = math.hypot(dx, dy) or 1
        nor.append((dy / l, -dx / l))
    v, f = [], []
    prof = [(bevel - bevel * math.sin(k / seg * math.pi / 2), -deep / 2 + bevel - bevel * math.cos(k / seg * math.pi / 2)) for k in range(seg + 1)]
    prof += [(x, -z) for x, z in reversed(prof)]
    for inset, z in prof:
        for (x, y), (nx, ny) in zip(pts, nor):
            v.append((x - nx * inset, y - ny * inset, z))
    m, far = len(prof), max((x - cx) ** 2 + (y - cy) ** 2 for x, y in pts)
    for r in range(m - 1):
        for i in range(n):
            j = (i + 1) % n
            f.append((r * n + i, r * n + j, (r + 1) * n + j, (r + 1) * n + i))
    for side in (0, 1):
        base = (m - 1) * n if side else 0
        edge = list(range(base, base + n))
        z0 = v[base][2]
        prev = edge
        for k in range(1, rings):
            s = 1 - k / rings
            row = []
            for i in edge:
                x, y, _ = v[i]
                row.append(len(v))
                x, y = (x - cx) * s, (y - cy) * s
                v.append((cx + x, cy + y, z0 + dome * (1 - s ** 5) * (1 - .82 * (x * x + y * y) / far) * (1 if side else -1)))
            for i in range(n):
                j = (i + 1) % n
                q = (prev[i], prev[j], row[j], row[i])
                f.append(q if side else q[::-1])
            prev = row
        c = len(v)
        v.append((cx, cy, z0 + dome * (1 if side else -1)))
        for i in range(n):
            q = (prev[i], prev[(i + 1) % n], c)
            f.append(q if side else q[::-1])
    o = mesh(name, v, f, mat)
    o.location, o.rotation_euler = at, turn
    return o


def sheet(w, h, nx, ny, fn, mat=None, name='sheet'):
    v = [fn((i / nx - .5) * w, (j / ny - .5) * h) for j in range(ny + 1) for i in range(nx + 1)]
    f = [(j * (nx + 1) + i, j * (nx + 1) + i + 1, (j + 1) * (nx + 1) + i + 1, (j + 1) * (nx + 1) + i) for j in range(ny) for i in range(nx)]
    return mesh(name, v, f, mat)


def ball(r, at=(0, 0, 0), mat=None, sub=5, name='ball'):
    b = bmesh.new()
    bmesh.ops.create_icosphere(b, subdivisions=sub, radius=r)
    d = bpy.data.meshes.new(name)
    b.to_mesh(d)
    b.free()
    o = link(bpy.data.objects.new(name, d))
    o.location = at
    if mat:
        d.materials.append(mat)
    d.shade_smooth()
    return o


def lamp(at, look, size, power, color=0xffffff, tall=None, name='lamp', spread=math.pi):
    d = bpy.data.lights.new(name, 'AREA')
    d.shape = 'RECTANGLE'
    d.size, d.size_y, d.energy, d.color, d.spread = size, tall or size, power, rgb(color)[:3], spread
    o = link(bpy.data.objects.new(name, d))
    o.location = at
    o.rotation_euler = (Vector(look) - Vector(at)).to_track_quat('-Z', 'Y').to_euler()
    return o


def eye(at, look, lens=50, focus=None, stop=None, shift=(0, 0), ortho=None, blades=0):
    d = bpy.data.cameras.new('eye')
    d.lens, d.shift_x, d.shift_y = lens, *shift
    d.clip_end = 10000
    if ortho:
        d.type, d.ortho_scale = 'ORTHO', ortho
    if stop:
        d.dof.use_dof, d.dof.aperture_fstop, d.dof.aperture_blades = True, stop, blades
        d.dof.focus_distance = focus if focus else (Vector(look) - Vector(at)).length
    o = link(bpy.data.objects.new('eye', d))
    o.location = at
    o.rotation_euler = (Vector(look) - Vector(at)).to_track_quat('-Z', 'Y').to_euler()
    bpy.context.scene.camera = o
    return o


def sky(stops, power=1, axis='Z', world=None):
    t = bpy.context.scene.world.node_tree
    t.nodes.clear()
    o, b = t.nodes.new('ShaderNodeOutputWorld'), t.nodes.new('ShaderNodeBackground')
    c, r, s = t.nodes.new('ShaderNodeTexCoord'), t.nodes.new('ShaderNodeValToRGB'), t.nodes.new('ShaderNodeSeparateXYZ')
    m = t.nodes.new('ShaderNodeMapRange')
    m.inputs['From Min'].default_value = -1
    e = r.color_ramp.elements
    while len(e) > 1:
        e.remove(e[0])
    e[0].position, e[0].color = stops[0][0], rgb(stops[0][1])
    for p, h in stops[1:]:
        e.new(p).color = rgb(h)
    l = t.links.new
    l(c.outputs['Generated'], s.inputs[0]), l(s.outputs[axis], m.inputs[0]), l(m.outputs[0], r.inputs[0]), l(r.outputs[0], b.inputs[0]), l(b.outputs[0], o.inputs[0])
    b.inputs[1].default_value = power
    return t


def studio(size=768, samples=96, at=(0, 0, 1), dist=12, lens=110, high=16, side=0, floor=True, key=1, env=1):
    s = start(size, size, samples, 'Khronos PBR Neutral', clear=True)
    sky([(0, 0x5d6874), (.46, 0xaebac6), (.54, 0xe6edf3), (.8, 0xffffff), (1, 0xffffff)], .62 * env)
    a, b = math.radians(high), math.radians(side)
    eye((at[0] + dist * math.sin(b) * math.cos(a), at[1] - dist * math.cos(b) * math.cos(a), at[2] + dist * math.sin(a)), at, lens)
    lamp((-4.2, -5.2, 6.4), (0, 0, .8), 3.2, 620 * key, 0xfffaf2)['away'] = 1
    lamp((-.9, -1.0, 9), (0, 0, 0), 2.6, 760, 0xffffff)['floor'] = 1
    lamp((5.4, -2.4, 3.4), (0, 0, 1), 1.2, 150 * key, 0xe8f3ff, 4)['away'] = 1
    lamp((1.6, 5.2, 5.2), (0, 0, 1), 3, 260 * key, 0xf2f8ff, 1.2)['away'] = 1
    if floor:
        p = mesh('floor', [(-30, -30, 0), (30, -30, 0), (30, 30, 0), (-30, 30, 0)], [(0, 1, 2, 3)], solid(0xffffff, .9), False)
        p.is_shadow_catcher = True
        p.visible_glossy = p.visible_transmission = False
    return s


def up(o, at=(0, 0, 0), spin=0, lean=0):
    o.rotation_mode = 'QUATERNION'
    q = Matrix.Rotation(math.radians(spin), 4, 'Z') @ Matrix.Rotation(math.radians(90 + lean), 4, 'X')
    o.rotation_quaternion = (q @ o.rotation_euler.to_matrix().to_4x4()).to_quaternion() if o.rotation_euler.x or o.rotation_euler.y or o.rotation_euler.z else q.to_quaternion()
    o.location = at
    return o


def rounded(pts, seg=8):
    out = []
    n = len(pts)
    for i in range(n):
        (x, y, *r), a, b = pts[i], pts[i - 1], pts[(i + 1) % n]
        r = r[0] if r else 0
        if not r:
            out.append((x, y))
            continue
        ax, ay, bx, by = a[0] - x, a[1] - y, b[0] - x, b[1] - y
        la, lb = math.hypot(ax, ay), math.hypot(bx, by)
        ax, ay, bx, by = ax / la, ay / la, bx / lb, by / lb
        half = math.acos(max(-1, min(1, ax * bx + ay * by))) / 2
        d = min(r / math.tan(half), la * .5, lb * .5)
        rr = d * math.tan(half)
        k = rr / math.sin(half)
        mx, my = ax + bx, ay + by
        l = math.hypot(mx, my) or 1
        cx, cy = x + mx / l * k, y + my / l * k
        t0 = math.atan2(y + ay * d - cy, x + ax * d - cx)
        t1 = math.atan2(y + by * d - cy, x + bx * d - cx)
        t = (t1 - t0 + math.pi) % (2 * math.pi) - math.pi
        out += [(cx + rr * math.cos(t0 + t * j / seg), cy + rr * math.sin(t0 + t * j / seg)) for j in range(seg + 1)]
    return out


def flat(pts, thick, bevel=.01, mat=None, name='flat', seg=4, holes=()):
    c = bpy.data.curves.new(name, 'CURVE')
    c.dimensions, c.fill_mode = '2D', 'BOTH'
    c.extrude, c.bevel_depth, c.bevel_resolution = max(0, thick / 2 - bevel), bevel, seg
    c.offset = -bevel
    for ring in (pts, *holes):
        s = c.splines.new('POLY')
        s.points.add(len(ring) - 1)
        for p, (x, y) in zip(s.points, ring):
            p.co = (x, y, 0, 1)
        s.use_cyclic_u = True
    o = link(bpy.data.objects.new(name, c))
    if mat:
        c.materials.append(mat)
    return o


def tube(pts, r, mat=None, name='tube', closed=False, seg=8):
    c = bpy.data.curves.new(name, 'CURVE')
    c.dimensions, c.bevel_depth, c.bevel_resolution, c.use_fill_caps = '3D', r, seg, True
    s = c.splines.new('POLY')
    s.points.add(len(pts) - 1)
    for p, q in zip(s.points, pts):
        p.co = (*q, 1)
    s.use_cyclic_u, s.use_smooth = closed, True
    o = link(bpy.data.objects.new(name, c))
    if mat:
        c.materials.append(mat)
    return o


def lathe(prof, mat=None, n=96, name='lathe', at=(0, 0, 0), sweep=360):
    full = sweep >= 360
    m = n if full else n + 1
    v = [(r * math.cos(math.radians(sweep) * i / n), r * math.sin(math.radians(sweep) * i / n), z) for r, z in prof for i in range(m)]
    f = []
    for a in range(len(prof) - 1):
        for i in range(n):
            j = (i + 1) % m
            f.append((a * m + i, a * m + j, (a + 1) * m + j, (a + 1) * m + i))
    o = mesh(name, v, f, mat)
    b = bmesh.new()
    b.from_mesh(o.data)
    bmesh.ops.remove_doubles(b, verts=b.verts, dist=1e-5)
    bmesh.ops.recalc_face_normals(b, faces=b.faces)
    b.to_mesh(o.data)
    b.free()
    o.data.shade_smooth()
    o.location = at
    return o


def words(t, size, mat=None, font=None, deep=.01, bevel=0, align='CENTER', name='words'):
    c = bpy.data.curves.new(name, 'FONT')
    c.body, c.size, c.extrude, c.bevel_depth, c.align_x, c.align_y = t, size, deep, bevel, align, 'CENTER'
    if font:
        c.font = bpy.data.fonts.load(font)
    o = link(bpy.data.objects.new(name, c))
    if mat:
        c.materials.append(mat)
    return o


def picture(path_or_pixels, w, h, rough=.35, coat=0, glowing=0, name='picture'):
    i = bpy.data.images.load(path_or_pixels) if isinstance(path_or_pixels, str) else load(path_or_pixels)
    m, t, b, o = nodes(name)
    x = t.nodes.new('ShaderNodeTexImage')
    x.image, x.interpolation = i, 'Cubic'
    t.links.new(x.outputs[0], b.inputs['Base Color'])
    b.inputs['Roughness'].default_value = rough
    b.inputs['Coat Weight'].default_value = coat
    if glowing:
        t.links.new(x.outputs[0], b.inputs['Emission Color'])
        b.inputs['Emission Strength'].default_value = glowing
    p = mesh(name, [(-w / 2, -h / 2, 0), (w / 2, -h / 2, 0), (w / 2, h / 2, 0), (-w / 2, h / 2, 0)], [(0, 1, 2, 3)], m, False)
    p.data.uv_layers.new(name='uv')
    for l, uv in zip(p.data.uv_layers[0].data, ((0, 0), (1, 0), (1, 1), (0, 1))):
        l.uv = uv
    return p


def group(objs, at=(0, 0, 0), spin=0, size=1, tilt=(0, 0)):
    e = link(bpy.data.objects.new('group', None))
    for o in objs:
        if o.parent is None:
            o.parent = e
    e.location, e.scale = at, (size,) * 3
    e.rotation_euler = (math.radians(tilt[0]), math.radians(tilt[1]), math.radians(spin))
    return e


def fade(m, low, high, axis='Z', a=0, b=1, space='Object', socket='Base Color'):
    t = m.node_tree
    c, s, r, k = t.nodes.new('ShaderNodeTexCoord'), t.nodes.new('ShaderNodeSeparateXYZ'), t.nodes.new('ShaderNodeMapRange'), t.nodes.new('ShaderNodeMix')
    k.data_type = 'RGBA'
    r.inputs['From Min'].default_value, r.inputs['From Max'].default_value = a, b
    k.inputs[6].default_value, k.inputs[7].default_value = rgb(low), rgb(high)
    t.links.new(c.outputs[space], s.inputs[0]), t.links.new(s.outputs[axis], r.inputs[0]), t.links.new(r.outputs[0], k.inputs[0])
    t.links.new(k.outputs[2], next(n for n in t.nodes if n.type == 'BSDF_PRINCIPLED').inputs[socket])
    return m
