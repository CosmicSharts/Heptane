import sys, os
sys.path.insert(0, os.path.dirname(__file__))
from kit import *

back, out, size, px, samples = ARGS[0], ARGS[1], int(ARGS[2]), float(ARGS[3]), int(ARGS[4])
D = 9.0
half = size / px / 2


def scene(ior):
    s = start(size, size, samples)
    a = np.load(back).astype(np.float32)
    t = sky([(0, 0x06285a), (.5, 0x1b74c0), (.78, 0x9fe2f8), (1, 0xe8fbff)], .55, 'Y')
    eye((0, 0, D), (0, 0, 0), lens=18 / (half / D))
    z, k = 1.1, 1.
    k = half * (D + z) / D * a.shape[0] / size
    g = glow(0xffffff, 1, 'back')
    n = g.node_tree
    i = n.nodes.new('ShaderNodeTexImage')
    i.image = load(a)
    n.links.new(i.outputs[0], n.nodes['Emission'].inputs[0])
    p = mesh('back', [(-k, -k, -z), (k, -k, -z), (k, k, -z), (-k, k, -z)], [(0, 1, 2, 3)], g, False)
    p.data.uv_layers.new(name='uv')
    for l, uv in zip(p.data.uv_layers[0].data, ((0, 0), (1, 0), (1, 1), (0, 1))):
        l.uv = uv
    c = glow(0xffffff, 1, 'card')
    n = c.node_tree
    co, gr, mp, ra = n.nodes.new('ShaderNodeTexCoord'), n.nodes.new('ShaderNodeTexGradient'), n.nodes.new('ShaderNodeMapping'), n.nodes.new('ShaderNodeValToRGB')
    gr.gradient_type = 'SPHERICAL'
    mp.inputs["Scale"].default_value = (.56, .56, .56)
    e = ra.color_ramp.elements
    e[0].color, e[1].color = (.62, .74, .84, 1), (1.6, 1.64, 1.66, 1)
    tr, mi = n.nodes.new('ShaderNodeBsdfTransparent'), n.nodes.new('ShaderNodeMixShader')
    n.links.new(co.outputs['Object'], mp.inputs[0]), n.links.new(mp.outputs[0], gr.inputs[0]), n.links.new(gr.outputs[1], ra.inputs[0])
    n.links.new(ra.outputs[0], n.nodes['Emission'].inputs[0])
    n.links.new(gr.outputs[1], mi.inputs[0]), n.links.new(tr.outputs[0], mi.inputs[1]), n.links.new(n.nodes['Emission'].outputs[0], mi.inputs[2]), n.links.new(mi.outputs[0], n.nodes['Material Output'].inputs[0])
    n.nodes['Emission'].inputs[1].default_value = 2.1
    q = mesh('card', [(-2.4, -2.4, -.8), (2.4, -2.4, -.8), (2.4, 2.4, -.8), (-2.4, 2.4, -.8)], [(0, 1, 2, 3)], c, False)
    q.visible_camera = False
    for (x, y), c in (((0, .47), (.98, .075, .012)), ((.47, 0), (.21, .72, .012)), ((0, -.47), (1.0, .44, .006)), ((-.47, 0), (.015, .25, .97))):
        slab(.592, .592, .30, .11, .05, 14, .04, (x, y, 0), (0, 0, math.pi / 4), tinted(c, .36, ior), 'gem')
    w = glow(0xffffff, 1, 'gloss')
    n = w.node_tree
    co, sp, mp = n.nodes.new('ShaderNodeTexCoord'), n.nodes.new('ShaderNodeSeparateXYZ'), n.nodes.new('ShaderNodeMapRange')
    mp.inputs['From Min'].default_value, mp.inputs['From Max'].default_value, mp.inputs['To Min'].default_value, mp.inputs['To Max'].default_value = .4, 3.4, 3.5, 11
    n.links.new(co.outputs['Object'], sp.inputs[0]), n.links.new(sp.outputs[1], mp.inputs[0]), n.links.new(mp.outputs[0], n.nodes['Emission'].inputs[1])
    q = mesh('card-gloss', [(-4, .4, D + 1), (-4, 3.4, D + 1), (4, 3.4, D + 1), (4, .4, D + 1)], [(0, 1, 2, 3)], w, False)
    q.visible_camera = False
    lamp((-3.4, 3.8, 4.2), (0, 0, 0), 1.2, 70, 0xffffff, 1.2)
    lamp((3.8, .6, 2.6), (0, 0, 0), .3, 60, 0xdff4ff, 3.4)
    lamp((0, -4.2, 2.2), (0, 0, 0), 4.2, 40, 0x9fe0ff, .4)
    return s


for c, ior in zip('rgb', (1.470, 1.482, 1.496)):
    scene(ior)
    shoot(f'{out}-{c}.npy')
s = scene(1.48)
for o in list(bpy.data.objects):
    if o.name.startswith(('back', 'card', 'lamp')):
        bpy.data.objects.remove(o)
for o in bpy.data.objects:
    if o.name.startswith('gem'):
        o.data.materials.clear()
        o.data.materials.append(glow(0xffffff, 1))
s.render.film_transparent, s.cycles.samples, s.cycles.use_denoising = True, 64, False
shoot(f'{out}-a.npy')
