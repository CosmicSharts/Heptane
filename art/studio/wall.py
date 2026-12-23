import sys, os, subprocess
sys.path.insert(0, os.path.dirname(__file__))
from light import *

work, what = sys.argv[1], sys.argv[2:]
HERE = os.path.dirname(os.path.abspath(__file__))
BLENDER = '/Applications/Blender.app/Contents/MacOS/Blender'
SIZE, PX, SAMPLES = int(1000 * Z), 330. * Z, int(os.environ.get('SAMPLES', 160))


def back():
    a = base()
    for i in (3, 2, 1, 0):
        a += near(threads(i))
    a += dust(23, 26, 1)
    np.save(f'{work}/back.npy', a.astype(np.float16))
    return a


def mark(a):
    c = int(CY - SIZE), int(CX - SIZE)
    np.save(f'{work}/near.npy', a[c[0]:c[0] + 2 * SIZE, c[1]:c[1] + 2 * SIZE].astype(np.float16))
    subprocess.run(['nice', '-n', '15', BLENDER, '-b', '--factory-startup', '-P', f'{HERE}/harmony.py', '--', f'{work}/near.npy', f'{work}/mark', str(SIZE), str(PX), str(SAMPLES)], check=True, stdout=subprocess.DEVNULL)


def comp(a):
    m = np.stack([np.load(f'{work}/mark-{c}.npy')[..., k] for k, c in enumerate('rgb')], -1).astype(np.float32)
    al = np.load(f'{work}/mark-a.npy')[..., 3:].astype(np.float32)
    y, x = int(CY - SIZE / 2), int(CX - SIZE / 2)
    lit = np.zeros_like(a)
    lit[y:y + SIZE, x:x + SIZE] = m * al
    halo = np.zeros((H, W, 1), np.float32)
    halo[y:y + SIZE, x:x + SIZE] = al
    a = a + soft(halo, 170) * lin(0xa8e8ff) * .30 + soft(halo, 50) * lin(0xc8f2ff) * .20
    g = lit.mean(-1, keepdims=True)
    a = a + rays(np.clip(g + (lit - g) * 1.2, 0, None), .9) * .42 + rays(soft(halo, 6), .8) * lin(0xb4ecff) * .34
    c = a[y:y + SIZE, x:x + SIZE]
    a[y:y + SIZE, x:x + SIZE] = c * (1 - al) + m * al
    keep = np.ones_like(halo)
    keep[y:y + SIZE, x:x + SIZE] -= al * .8
    a += (soft(lit, 26) * .10 + soft(lit, 90) * .22) * keep
    return a + (bloom(a) - a) * keep


if 'back' in what:
    b = back()
else:
    b = np.load(f'{work}/back.npy').astype(np.float32)
if 'mark' in what:
    mark(b)
save(comp(b), what[-1])
