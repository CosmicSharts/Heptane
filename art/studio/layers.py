import sys, os, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from parts import *
from bpy_extras.object_utils import world_to_camera_view as see

OUT, SIZE, SAMPLES = ARGS[0], int(ARGS[1]), int(ARGS[2])
FOLD = dict(high=13, side=11, at=(-.03, 0, .82), dist=10, lens=360 / 2.50)
GAP = 52


def layer(name, keep, floor=True):
    s = studio(SIZE, SAMPLES, floor=floor, **FOLD)
    g = folder(papers=False, gap=GAP)
    parts = list(g.children)
    for i, o in enumerate(parts):
        if i not in keep:
            if floor: o.visible_camera = False
            else: o.hide_render = True
    shoot(f'{OUT}/{name}.png')
    print('MADE', name, flush=True)


def corners():
    s = studio(SIZE, 1, **FOLD)
    quads = []
    for spin, dx, y, lift in ((-3, .17, .20, .06), (-15, .15, .12, .05)):
        p = up(mesh('q', [(0, 0, 0), (1.60, 0, 0), (1.60, 1.60, 0), (0, 1.60, 0)], [(0, 1, 2, 3)], paper(), False), (-.93 + dx, y, lift), spin)
        bpy.context.view_layer.update()
        c = [see(s, s.camera, p.matrix_world @ v.co) for v in p.data.vertices]
        quads.append([[round(v.x, 4), round(1 - v.y, 4)] for v in (c[3], c[2], c[1], c[0])])
    print('MADE', json.dumps(quads), flush=True)


corners()
layer('back', (0,))
layer('front', (1, 2), False)
