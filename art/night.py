#!/usr/bin/env python3
"""night.py: grades each wallpaper and the logon picture for dark mode"""
import sys, pathlib
import numpy as np
np.seterr(all='ignore')
from PIL import Image, ImageFilter

share = pathlib.Path(__file__).resolve().parents[1] / 'system/usr/share/heptane'
rng = np.random.default_rng(7)
LUM = np.array([.2126, .7152, .0722], np.float32)
smooth = lambda x, a, b: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))

def load(p):
    x = np.asarray(Image.open(p).convert('RGB'), np.float32) / 255
    return np.where(x <= .04045, x / 12.92, ((x + .055) / 1.055) ** 2.4).astype(np.float32)

def save(x, p, quality=93):
    x = np.clip(x, 0, 1)
    x = np.where(x <= .0031308, x * 12.92, 1.055 * x ** (1 / 2.4) - .055) * 255
    x += rng.random(x.shape[:2], np.float32)[..., None] - rng.random(x.shape[:2], np.float32)[..., None]
    p.parent.mkdir(exist_ok=True)
    Image.fromarray(np.clip(np.rint(x), 0, 255).astype(np.uint8)).save(p, quality=quality, subsampling=0, optimize=True, progressive=True)

def blur(m, r):
    h, w = m.shape
    k = 8 if r >= 16 else 1
    i = Image.fromarray((np.clip(m, 0, 1) * 255).astype(np.uint8)).resize((w // k, h // k), Image.BOX).filter(ImageFilter.GaussianBlur(r / k))
    return np.asarray(i.resize((w, h), Image.BICUBIC), np.float32) / 255

def grid(x):
    h, w = x.shape[:2]
    return np.linspace(0, 1, h, dtype=np.float32)[:, None], np.linspace(0, 1, w, dtype=np.float32)[None, :]

def grade(x, tint, light, keep, power):
    """less color, a cool tint and deeper shadows"""
    y = (x @ LUM)[..., None]
    c = y + (x - y) * keep
    return np.clip(c, 0, None) * (np.maximum(y, 1e-5) ** (power - 1)) * np.array(tint, np.float32) * light

def stars(shape, clear, count=1500):
    h, w = shape
    s = np.zeros((h, w, 3), np.float32)
    ys, xs, size = rng.integers(3, h - 3, count), rng.integers(3, w - 3, count), rng.pareto(2.2, count)
    warm = rng.random(count)
    d = np.arange(-3, 4)
    for y, x, m, t in zip(ys, xs, np.minimum(size, 7), warm):
        if clear[y, x] < .5: continue
        spot = np.exp(-(d[:, None] ** 2 + d[None] ** 2) / (2 * (.55 + .09 * m) ** 2)) * (.03 + .075 * m)
        s[y - 3:y + 4, x - 3:x + 4] += spot[..., None] * np.array([.82 + .25 * t, .9, 1.08 - .25 * t])
    return s * clear[..., None]

def heptane(x):
    v, u = grid(x)
    near = np.exp(-(((u - .5) * 1.6) ** 2 + (v - .455) ** 2) / .013)[..., None]
    out = grade(x, (.55, .8, 1.05), .23, .95, 1.35)
    return out * (1 - near) + grade(x, (.95, .97, 1), .62, 1.05, 1.15) * near

def aurora(x): return grade(x, (.85, .95, 1), .5, 1, 1.15)

def dawn(x):
    v, u = grid(x)
    out = grade(x, (.62, .62, 1), .2, .85, 1.3)
    glow = np.exp(-(((u - .675) * 1.6) ** 2 * 7 + ((v - .33) * 5) ** 2))[..., None]
    out = out * (1 + 1.3 * glow * np.array([1.3, .8, .6], np.float32))
    clear = (1 - smooth(v, .02, .26)) * np.ones_like(u)
    return out * (.55 + .45 * smooth(v, 0, .32))[..., None] + stars(x.shape[:2], clear, 1300) * .8

def dunes(x):
    v, u = grid(x)
    y = x @ LUM
    pale = 1 - smooth((x[..., 0] - x[..., 2]) / np.maximum(x[..., 0], 1e-4), .30, .42)
    sky = blur(pale * smooth(y, .3, .4) * (v < .47), 1.2) * (1 - smooth(v, .43, .45))
    up, low = np.array([.0018, .0044, .0145], np.float32), np.array([.012, .025, .056], np.float32)
    dome = up + (low - up) * smooth(v, .02, .47)[..., None] ** 1.6
    out = grade(x, (.4, .62, 1.1), .2, .34, 2.3) * (.62 + .38 * (1 - smooth(v, .5, 1)))[..., None]
    haze = np.exp(-((v - .435) / .035) ** 2)[..., None] * .55
    out = out * (1 - haze) + low * haze
    out = out * (1 - sky[..., None]) + dome * sky[..., None]
    return out + stars(x.shape[:2], sky * (1 - smooth(v, .22, .43)), 4200)

def cloudy(x, horizon, tint, light, keep, power):
    """the blue of the sky goes to night, the clouds keep a rim of moonlight"""
    v, u = grid(x)
    y = x @ LUM
    blue = smooth((x[..., 2] - x[..., 0]) / np.maximum(x[..., 2], 1e-4), .12, .5)
    above = 1 - smooth(v, horizon - .012, horizon)
    sky = above * smooth(x[..., 2] - x[..., 1] * .98, 0, .04) * smooth(y, .06, .16)
    whole = above * smooth(np.minimum(x[..., 2], y + .06), .12, .24)
    out = grade(x, tint, light, keep, power)
    up, low = np.array([.0026, .006, .019], np.float32), np.array([.013, .029, .066], np.float32)
    dome = up + (low - up) * smooth(v, 0, horizon)[..., None] ** 1.5
    cloud = dome * .9 + (np.maximum(y, 0) ** 2.1)[..., None] * np.array([.05, .078, .135], np.float32)
    night = cloud * (1 - blue[..., None]) + dome * blue[..., None]
    out = out * (1 - whole[..., None]) + night * whole[..., None]
    clear = np.minimum(smooth(blur(blue * sky, 3), .75, .95), 1 - smooth(v, horizon * .7, horizon))
    return out + stars(x.shape[:2], clear, 3000)

def lagoon(x):
    v, u = grid(x)
    out = cloudy(x, .345, (.34, .66, 1.12), .15, .7, 2.1)
    path = np.exp(-(((u - .62) * 1.6) / .2) ** 2) * smooth(v, .345, .36) * (1 - smooth(v, .55, .68))
    return out * (1 - .42 * smooth(v, .6, 1) + 1.1 * path)[..., None]
def meadow(x): return cloudy(x, .53, (.42, .68, 1.05), .2, .6, 1.4)
def logon(x): return grade(x, (.55, .8, 1.05), .3, .95, 1.3)

if __name__ == '__main__':
    for name, f in {'default': heptane, 'aurora': aurora, 'dawn': dawn, 'dunes': dunes, 'lagoon': lagoon, 'meadow': meadow}.items():
        if len(sys.argv) < 2 or name in sys.argv[1:]: save(f(load(share / f'wallpaper/{name}.jpg')), share / f'wallpaper/night/{name}.jpg')
    if len(sys.argv) < 2 or 'logon' in sys.argv[1:]: save(logon(load(share / 'logon.jpg')), share / 'logon-night.jpg', 88)
