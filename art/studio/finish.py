import sys
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter as blur

LOOK = {'dawn': (.0, 1.06, .75), 'dunes': (.55, 1.16, 0), 'lagoon': (.15, 1.05, 0), 'meadow': (.15, 1.05, 0), 'aurora': (.1, 1.05, 0)}


def finish(src, out, name):
    a = np.asarray(Image.open(src).convert('RGB') if Image.open(src).mode == 'RGB' else Image.open(src)).astype(np.float32)[..., :3]
    a /= 65535 if a.max() > 255 else 255
    curve, rich, glare = LOOK[name]
    a += curve * (a * a * (3 - 2 * a) - a)
    grey = (a * (.2126, .7152, .0722)).sum(-1, keepdims=True)
    a = grey + (a - grey) * rich
    if glare:
        m = np.clip((grey[..., 0] - .97) / .03, 0, 1).astype(np.float32)
        for s, w, c in ((7, .8, (1, .97, .9)), (26, .42, (1, .90, .74)), (110, .22, (1, .80, .56)), (380, .12, (1, .72, .5))):
            b = blur(m, s)
            a = 1 - (1 - np.clip(a, 0, 1)) * (1 - (b / b.max() * w * glare)[..., None] * np.array(c, np.float32))
    a += np.random.default_rng(1).normal(0, .0045, a.shape[:2])[..., None].astype(np.float32)
    Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8)).save(out, quality=93, subsampling=0, optimize=True)


finish(*sys.argv[1:4])
