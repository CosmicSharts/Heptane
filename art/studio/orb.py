import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from parts import *

STATES = {'normal': (.60, .60, .78), 'hot': (1.45, 1.05, 1.15), 'down': (.34, .40, .50)}


def plate(power):
    m, t, b, o = nodes('plate')
    n = 512
    y, x = np.mgrid[0:n, 0:n].astype(np.float32) / (n - 1) * 2 - 1
    y = -y
    r = np.hypot(x, y)
    lo = np.array(rgb(0x04182f)[:3]); mid = np.array(rgb(0x0f5c9c)[:3]); hi = np.array(rgb(0x7fe0ff)[:3])
    well = np.clip(1 - r, 0, 1)[..., None]
    pool = np.exp(-((x / .74) ** 2 + ((y + .78) / .62) ** 2))[..., None]
    core = np.exp(-(r / .52) ** 2)[..., None]
    a = lo + (mid - lo) * np.clip(well * 1.7, 0, 1) + hi * (pool * .95 + core * .34)
    p = picture((a * power).astype(np.float32), 2.0, 2.0, .5, 0, 1.0, 'plate')
    p.data.materials[0].node_tree.nodes['Principled BSDF'].inputs['Specular IOR Level'].default_value = 0
    return p


def orb(state, path, size, samples):
    power, lamps, marks = STATES[state]
    s = start(size, size, samples, 'Khronos PBR Neutral', clear=True)
    t = sky([(0, 0x0a1622), (.18, 0x06090d), (.70, 0x0a1017), (.775, 0x9db4c8), (.86, 0xe9f4ff), (1, 0xffffff)], 1, 'Y')
    ray, mix = t.nodes.new('ShaderNodeLightPath'), t.nodes.new('ShaderNodeMapRange')
    mix.inputs['To Min'].default_value, mix.inputs['To Max'].default_value = .30 * lamps, 7.5 * marks
    t.links.new(ray.outputs['Is Glossy Ray'], mix.inputs[0])
    t.links.new(mix.outputs[0], next(n for n in t.nodes if n.type == 'BACKGROUND').inputs[1])
    eye((0, 0, 9), (0, 0, 0), ortho=2.32)
    plate(power)
    e = group(gem_mark(1, .16), (0, 0, .30), 0, 1.62)
    for o in e.children:
        k = o.data.materials[0].node_tree
        b = k.nodes['Principled BSDF']
        src = b.inputs['Base Color'].links[0].from_socket
        k.links.new(src, b.inputs['Emission Color'])
        b.inputs['Emission Strength'].default_value = .62 * marks
    dome = ball(1.0, (0, 0, 0), glass(0xffffff, 0, 1.18), 7)
    dome.scale = (1, 1, .92)
    dome.data.materials[0].node_tree.nodes['Principled BSDF'].inputs['Coat Weight'].default_value = 1
    rim = lathe([(.985 + .040 * math.cos(a), .05 + .060 * math.sin(a)) for a in [i / 24 * 2 * math.pi for i in range(25)]], solid(0x9fc0dc, .22, 1), 160)
    lamp((0, 6.2, 5.6), (0, .2, .4), 6.6, 210 * lamps, 0xf4faff, 2.4).visible_glossy = False
    lamp((0, -5.4, 2.6), (0, 0, .2), 3.2, 70 * lamps, 0x9fe4ff, 1).visible_glossy = False
    shoot(path)


def logo(path, size, samples):
    s = start(size, size, samples, 'Khronos PBR Neutral', clear=True)
    t = sky([(0, 0x5a7a96), (.30, 0x0a1017), (.60, 0x141c26), (.70, 0xc4d8e8), (1, 0xffffff)], 1, 'Y')
    ray, mix = t.nodes.new('ShaderNodeLightPath'), t.nodes.new('ShaderNodeMapRange')
    mix.inputs['To Min'].default_value, mix.inputs['To Max'].default_value = .75, 3.2
    t.links.new(ray.outputs['Is Glossy Ray'], mix.inputs[0])
    t.links.new(mix.outputs[0], next(n for n in t.nodes if n.type == 'BACKGROUND').inputs[1])
    eye((0, 0, 9), (0, 0, 0), ortho=1.0)
    for o in gem_mark(1.06, .22):
        o.data.materials[0].node_tree.nodes['Principled BSDF'].inputs['Emission Strength'].default_value = 0
        k = o.data.materials[0].node_tree
        b = k.nodes['Principled BSDF']
        k.links.new(b.inputs['Base Color'].links[0].from_socket, b.inputs['Emission Color'])
        b.inputs['Emission Strength'].default_value = .30
        b.inputs['Roughness'].default_value = .30
    lamp((0, 4.4, 5.6), (0, 0, 0), 4.4, 170, 0xffffff, 1.6).visible_glossy = False
    lamp((-2.6, 1.0, 4.6), (0, 0, 0), .7, 60, 0xffffff)
    lamp((0, -4.4, 3), (0, 0, 0), 3, 40, 0xe0f2ff).visible_glossy = False
    shoot(path)


if __name__ == '__main__':
    out, size, samples = ARGS[0], int(ARGS[1]), int(ARGS[2])
    for n in ARGS[3:] or [*STATES, 'logo']:
        logo(f'{out}/logo.png', size, samples) if n == 'logo' else orb(n, f'{out}/orb-{n}.png', size, samples)
        print('MADE', n)
