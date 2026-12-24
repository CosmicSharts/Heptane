import sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

src, out = Path(sys.argv[1]), Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
FROM = np.array([[255, 255, 255], [0, 0, 0], [226, 0, 24], [94, 91, 222], [214, 176, 30]], float)
TO = np.array([[255, 255, 255], [24, 22, 26], [190, 28, 30], [38, 72, 146], [236, 184, 62]], float)
for f in sorted(src.glob('*.png')):
    a = Image.open(f).convert('RGBA')
    b = Image.new('RGBA', a.size, 'white')
    b.alpha_composite(a)
    w, h = b.size
    rgb = np.asarray(b.convert('RGB')).astype(float)
    d = ((rgb[:, :, None] - FROM) ** 2).sum(-1)
    k = 1 / (d + 60) ** 1.6
    k /= k.sum(-1, keepdims=True)
    v = (k[..., None] * TO).sum(2)
    y, x = np.mgrid[0:h, 0:w]
    lum = 1 + .10 * np.cos((x / w - .32) * 3.0) - .06
    ink = rgb.min(-1) < 235
    v = np.where(ink[..., None], np.clip(v * lum[..., None], 0, 255), v)
    im = Image.fromarray(v.astype(np.uint8))
    m = int(w * .022)
    g = ImageDraw.Draw(im)
    iw, ih = int(w * .165), int(h * .235)
    g.rectangle((0, 0, iw, ih), fill='white')
    g.rectangle((w - iw, h - ih, w, h), fill='white')
    v = np.array(im)
    at, n = ndimage.label(v.min(-1) < 200, np.ones((3, 3)))
    size = ndimage.sum_labels(np.ones_like(at), at, range(n + 1))
    for i, box in enumerate(ndimage.find_objects(at), 1):
        r, c = box
        side = c.stop < w * .26 and r.stop < h * .34 or c.start > w * .74 and r.start > h * .66
        corner = (r.start < m or r.stop > h - m) and (c.start < m or c.stop > w - m)
        if side and size[i] < 500: v[box][at[box] == i] = 255
        if corner:
            q = np.zeros((h, w), bool)
            for a in (slice(0, m * 3), slice(h - m * 3, h)):
                for b_ in (slice(0, m * 3), slice(w - m * 3, w)): q[a, b_] = True
            v[(at == i) & q] = 255
    im = Image.fromarray(v)
    im = im.crop((m, m, w - m, h - m)).resize((int((w - 2 * m) * .84), int((h - 2 * m) * .84)), Image.LANCZOS)
    im.quantize(96, dither=Image.Dither.NONE).save(out / f.name, optimize=True)
