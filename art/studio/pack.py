import json, os, sys
from pathlib import Path
import numpy as np
from PIL import Image

SIZES = (16, 20, 24, 32, 40, 48, 64, 96, 128, 256)
SHARP = {16: .75, 20: .7, 24: .6, 32: .5, 40: .42, 48: .36, 64: .28, 96: .18, 128: .12}


def ramp(a, b, t):
    t = np.clip((t - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def tidy(img):
    a = np.asarray(img.convert('RGBA')).astype(np.float32) / 255
    n = a.shape[0]
    y, x = np.mgrid[0:n, 0:n] / (n - 1)
    edge = np.minimum(np.minimum(x, 1 - x), 1 - y)
    dark = 1 - ramp(.06, .22, a[..., :3].max(-1))
    thin = 1 - ramp(.80, .95, a[..., 3])
    a[..., 3] *= 1 - dark * thin * (1 - ramp(0, .085, edge))
    return a


def shrink(a, n):
    p = a.copy()
    p[..., :3] *= p[..., 3:]
    c = [np.asarray(Image.fromarray(p[..., i]).resize((n, n), Image.LANCZOS)) for i in range(4)]
    p = np.stack(c, -1)
    k = SHARP.get(n, 0)
    if k:
        q = np.pad(p, ((1, 1), (1, 1), (0, 0)), 'edge')
        blur = (4 * q[1:-1, 1:-1] + 2 * (q[:-2, 1:-1] + q[2:, 1:-1] + q[1:-1, :-2] + q[1:-1, 2:]) + q[:-2, :-2] + q[2:, 2:] + q[:-2, 2:] + q[2:, :-2]) / 16
        solid = ramp(.55, .95, blur[..., 3:])
        p = p + (p - blur) * k * np.concatenate([np.repeat(.35 + .65 * solid, 3, -1), np.full_like(solid, .35)], -1)
    alpha = np.clip(p[..., 3:], 0, 1)
    rgb = np.clip(np.where(alpha > .002, p[..., :3] / np.maximum(alpha, .002), 0), 0, 1)
    if n in (16, 20, 24, 32, 40, 48):
        q = np.pad(alpha[..., 0], 1)
        out = 1 - np.minimum(np.minimum(q[:-2, 1:-1], q[2:, 1:-1]), np.minimum(q[1:-1, :-2], q[1:-1, 2:]))
        pale = ramp(.62, .9, rgb.min(-1)) * ramp(.3, .75, out) * ramp(.25, .6, alpha[..., 0])
        m = (pale * {16: .62, 20: .60, 24: .56, 32: .46, 40: .36, 48: .30}[n])[..., None]
        rgb = rgb * (1 - m) + np.array([.36, .47, .60]) * m
    return Image.fromarray((np.concatenate([rgb, alpha], -1) * 255 + .5).astype(np.uint8), 'RGBA')


def masters(src, out):
    out.mkdir(parents=True, exist_ok=True)
    for f in sorted(Path(src).glob('*.png')):
        shrink(tidy(Image.open(f)), 256).save(out / f.name, optimize=True)


def theme(src, out, small):
    names = json.loads((src / 'names.json').read_text())
    for first, every in names.items():
        f = src / (first.replace('/', '_') + '.png')
        if not f.exists():
            continue
        a = np.asarray(Image.open(f)).astype(np.float32) / 255
        for n in SIZES:
            if n < small.get(first, small['*']):
                continue
            home = out / str(n) / f'{first}.png'
            home.parent.mkdir(parents=True, exist_ok=True)
            home.unlink(missing_ok=True)
            shrink(a, n).save(home, optimize=True)
            for other in every[1:]:
                link = out / str(n) / f'{other}.png'
                link.parent.mkdir(parents=True, exist_ok=True)
                link.unlink(missing_ok=True)
                link.symlink_to(os.path.relpath(home, link.parent))


def orbs(src, out):
    for state in ('normal', 'hot', 'down'):
        a = np.asarray(Image.open(src / f'orb-{state}.png').convert('RGBA')).astype(np.float32) / 255
        n = a.shape[0]
        y, x = (np.mgrid[0:n, 0:n] + .5) / n * 2.32 - 1.16
        r = np.hypot(x, y)
        body = np.clip((1.022 - r) * n / 2.32 / 1.3, 0, 1)
        big = np.zeros((round(n * 54 / 45),) * 2 + (4,), np.float32)
        m = (big.shape[0] - n) // 2
        y, x = (np.mgrid[0:big.shape[0], 0:big.shape[0]] + .5 - big.shape[0] / 2) / n * 2.32
        r = np.hypot(x, y)
        if state == 'hot':
            big[..., :3], big[..., 3] = (.66, .93, 1), np.exp(-np.clip(r - 1, 0, None) / .10) * .85
        else:
            big[..., 3] = np.exp(-(np.clip(np.hypot(x, y - .035) - .99, 0, None) / .085) ** 1.4) * .55
        big[..., 3] *= 1 - ramp(1.22, 1.38, r)
        o = np.zeros_like(big)
        o[m:m + n, m:m + n, :3] = a[..., :3]
        o[m:m + n, m:m + n, 3] = body
        al = o[..., 3:] + big[..., 3:] * (1 - o[..., 3:])
        big[..., :3] = np.where(al > 0, (o[..., :3] * o[..., 3:] + big[..., :3] * big[..., 3:] * (1 - o[..., 3:])) / np.maximum(al, 1e-4), 0)
        big[..., 3:] = al
        for k, name in ((54, ''), (108, '@2x')):
            SHARP[54], SHARP[108] = .3, .15
            shrink(big, k).save(out / f'orb-{state}{name}.png', optimize=True)


if __name__ == '__main__':
    what, src, out = sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3])
    if what == 'masters':
        masters(src, out)
    elif what == 'orbs':
        orbs(src, out)
    else:
        theme(src, out, json.loads((src / 'small.json').read_text()))
