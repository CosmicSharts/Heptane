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
    s.cycles.device = 'GPU' if any(d.use for d in p.devices) else 'CPU'
    s.cycles.samples, s.cycles.use_adaptive_sampling, s.cycles.adaptive_threshold = samples, True, noise_limit
    s.cycles.use_denoising, s.cycles.denoiser = True, 'OPENIMAGEDENOISE'
    s.cycles.max_bounces, s.cycles.transmission_bounces, s.cycles.glossy_bounces = 16, 14, 8
    s.cycles.caustics_refractive = s.cycles.caustics_reflective = True
    s.cycles.blur_glossy = .3
    s.cycles.sample_clamp_indirect = 8
    s.render.resolution_x, s.render.resolution_y, s.render.resolution_percentage = w, h, 100
    s.render.film_transparent = clear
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
