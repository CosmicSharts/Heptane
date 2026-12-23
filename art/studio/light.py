import numpy as np, sys, os
from PIL import Image
from scipy import ndimage as nd

Z = float(os.environ.get('SCALE', 1))
W, H = int(3840 * Z), int(2400 * Z)
CX, CY = W * .5, H * .455


def lin(h):
    c = np.array([(h >> 16 & 255), (h >> 8 & 255), h & 255], np.float32) / 255
    return np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4).astype(np.float32)


def show(a):
    a = np.clip(a, 0, 1)
    return np.where(a <= .0031308, a * 12.92, 1.055 * np.power(a, 1 / 2.4, where=a > 0, out=np.zeros_like(a)) - .055)


def shoulder(a, k=.72):
    return np.where(a < k, a, k + (1 - k) * (1 - np.exp(-(a - k) / (1 - k))))


def soft(a, r):
    r = r * Z
    if r < 1.5:
        return nd.gaussian_filter(a, (r, r) + (0,) * (a.ndim - 2), mode='nearest')
    s = max(1, int(r / 3))
    h, w = a.shape[0] // s * s, a.shape[1] // s * s
    b = a[:h, :w].reshape(h // s, s, w // s, s, -1).mean((1, 3))
    b = nd.gaussian_filter(b, (r / s, r / s, 0), mode='nearest')
    b = nd.zoom(b, (a.shape[0] / b.shape[0], a.shape[1] / b.shape[1], 1), order=1, mode='nearest', grid_mode=True)
    return b.reshape(a.shape).astype(np.float32)


def field(w, h, fx, fy, octaves, seed, gain=.5):
    r, out, amp = np.random.default_rng(seed), np.zeros((h, w), np.float32), 1.
    for _ in range(octaves):
        g = r.random((int(fy) + 3, int(fx) + 3)).astype(np.float32)
        out += amp * nd.zoom(g, (h / g.shape[0], w / g.shape[1]), order=3, mode='nearest', grid_mode=True)[:h, :w]
        fx, fy, amp = fx * 2, fy * 2, amp * gain
    return (out - out.min()) / (out.max() - out.min())


def grid(w=W, h=H):
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    return x + .5, y + .5


def splat(x, y, v, w=W, h=H):
    x, y, v = x.ravel() - .5, y.ravel() - .5, v.ravel()
    k = (x > 0) & (y > 0) & (x < w - 2) & (y < h - 2)
    x, y, v = x[k], y[k], v[k]
    i, j = x.astype(np.int64), y.astype(np.int64)
    u, t = x - i, y - j
    out = np.zeros(w * h, np.float64)
    for di, dj, q in ((0, 0, (1 - u) * (1 - t)), (1, 0, u * (1 - t)), (0, 1, (1 - u) * t), (1, 1, u * t)):
        out += np.bincount((j + dj) * w + i + di, q * v, w * h)
    return out.reshape(h, w).astype(np.float32)


def curve(p, n):
    p = np.array(p, np.float64)
    t = np.linspace(0, len(p) - 1, n)
    return np.stack([nd.map_coordinates(nd.spline_filter1d(p[:, k], 3, mode='nearest'), [t], order=3, mode='nearest', prefilter=False) for k in (0, 1)], 1)


def silk(path, width, turns, spread, threads, seed, n=5200, drift=.6, fade=(.04, .04)):
    r = np.random.default_rng(seed)
    c = curve(path, n) * [W, H]
    d = np.gradient(c, axis=0)
    l = np.hypot(*d.T)
    nx, ny = -d[:, 1] / l, d[:, 0] / l
    t = np.linspace(0, 1, n)
    s = np.linspace(-1, 1, threads)[:, None]
    ph = turns * 2 * np.pi * t + drift * np.sin(2 * np.pi * t * 1.3 + seed)
    a = np.sin(ph[None] + s * spread) + .32 * np.sin(1.7 * ph[None] + s * spread * 1.9 + 1.3)
    w = width * H * (.35 + .65 * np.sin(np.pi * np.clip(t * 1.02, 0, 1)) ** .8)
    o = a * w
    e = np.clip(t / fade[0], 0, 1) * np.clip((1 - t) / fade[1], 0, 1)
    e = e * e * (3 - 2 * e)
    q = (l * e)[None] * (.55 + .45 * np.cos(s * np.pi / 2)) * (.75 + .5 * r.random((threads, 1)))
    return c[:, 0] + nx * o, c[:, 1] + ny * o, np.broadcast_to(q, o.shape) / threads


def rays(a, reach=.35, steps=8, cx=CX, cy=CY):
    out = a
    for k in range(steps):
        z = 1 + reach * 2. ** -(k + 1) * 2
        z = 1 + reach / 2 ** (steps - 1 - k)
        m = nd.affine_transform(out, (1 / z, 1 / z, 1), (cy - cy / z, cx - cx / z, 0), order=1, mode='constant') if a.ndim == 3 else nd.affine_transform(out, (1 / z, 1 / z), (cy - cy / z, cx - cx / z), order=1, mode='constant')
        out = (out + m * .94) / 2
    return out


def base():
    x, y = grid()
    u, v = (x - CX) / H, (y - CY) / H
    warp = (field(W, H, 3, 2, 3, 5) - .5) * .16
    d = np.hypot(u * .92, v * 1.08) * (1 + warp)
    stops = [0, .10, .22, .40, .62, .90, 1.2]
    cols = np.stack([lin(c) for c in (0xaeeafa, 0x7fd4f2, 0x3fa9df, 0x1b7cc4, 0x0f57a0, 0x093f7e, 0x062b5c)])
    a = np.stack([np.interp(d, stops, cols[:, k]) for k in range(3)], -1).astype(np.float32)

    def tint(cx, cy, r, c, k):
        g = np.exp(-(np.hypot((x / W - cx) * W / H, y / H - cy) / r) ** 2)[..., None] * k
        return a * (1 - g) + lin(c) * g
    a = tint(.02, 1.02, .75, 0x1f8f8c, .62)
    a = tint(.20, 1.06, .42, 0x3fb48a, .34)
    a = tint(1.0, .02, .80, 0x0d357f, .50)
    a = tint(.98, .98, .55, 0x0a4c94, .40)
    a = tint(.10, .0, .55, 0x0a4a92, .35)
    ang = np.arctan2(v, u)
    for seed, f, k, r in ((3, 9, .20, .60), (4, 30, .11, .50), (6, 90, .05, .40)):
        q, t = np.random.default_rng(seed), np.linspace(-np.pi, np.pi, 8193)
        n = sum(np.exp(-((j - f) / (f * .55)) ** 2) * q.normal() * np.cos(j * t + q.uniform(0, 6.283)) for j in range(1, int(f * 2.2)))
        n = np.clip(n / n.std() * .30 + .15, 0, 1) ** 1.5
        s = np.interp(ang, t, n).astype(np.float32)
        up = .55 + .45 * np.clip(-np.sin(ang), -.2, 1)
        a += (s * up * np.exp(-(np.hypot(u, v) / r) ** 1.5) * k)[..., None] * lin(0xbff0ff)
    return a


RIBBONS = [
    ([(-.22, .97), (.10, .865), (.34, .67), (.55, .60), (.78, .66), (1.24, .40)], .050, 1.15, 1.5, 0x9fe6ff, .80, 0),
    ([(-.22, .68), (.12, .80), (.38, .745), (.60, .55), (.84, .47), (1.24, .64)], .040, 1.45, 1.2, 0x7fdcff, .58, 0),
    ([(-.22, 1.06), (.14, .93), (.40, .83), (.66, .80), (.88, .88), (1.24, .76)], .070, .95, 1.7, 0x79e8d8, .60, 7),
    ([(-.22, .42), (.10, .34), (.33, .42), (.52, .33), (.76, .22), (1.24, .28)], .030, 1.6, 1.0, 0x8fd2ff, .26, 14),
]


def threads(i, density=1.):
    path, w, turns, spread, tint, k, blur = RIBBONS[i]
    x, y, q = silk(path, w, turns, spread, int(1500 * density), 11 + i)
    sheet = splat(x, y, q) * 26
    x, y, q = silk(path, w * 1.06, turns, spread * 1.04, 46, 31 + i)
    lines = splat(x, y, q) * 13
    if blur:
        sheet, lines = soft(sheet, blur), soft(lines, blur * .6)
    else:
        sheet = soft(sheet, 1.2)
    a = sheet[..., None] * lin(tint) + lines[..., None] * (lin(tint) * .4 + .6)
    return a * k


def near(a, k=.75, r=.45):
    x, y = grid()
    return a * (.55 + k * np.exp(-(np.hypot(x - CX, y - CY) / (r * H)) ** 2))[..., None]


def bokeh(seed, n, size, k, tint, mid=(.5, .62), spread=(.42, .20)):
    r = np.random.default_rng(seed)
    a = np.zeros((H, W, 3), np.float32)
    for _ in range(n):
        cx, cy = r.normal(mid[0], spread[0]) * W, r.normal(mid[1], spread[1]) * H
        rad = size * H * r.uniform(.45, 1.5)
        x0, x1, y0, y1 = int(cx - rad * 1.3), int(cx + rad * 1.3), int(cy - rad * 1.3), int(cy + rad * 1.3)
        x0, y0, x1, y1 = max(0, x0), max(0, y0), min(W, x1), min(H, y1)
        if x1 <= x0 or y1 <= y0:
            continue
        yy, xx = np.mgrid[y0:y1, x0:x1].astype(np.float32)
        q = np.hypot(xx - cx, yy - cy) / rad
        e = np.clip((1 - q) * rad / max(2., rad * .10), 0, 1)
        disc = e * e * (3 - 2 * e) * (.70 + .30 * np.clip((q - .5) / .5, 0, 1) ** 2)
        a[y0:y1, x0:x1] += (disc * k * r.uniform(.25, 1))[..., None] * lin(tint)
    return a


def dust(seed, n, k):
    r = np.random.default_rng(seed)
    x, y, v = [], [], []
    for i in (0, 1):
        path, w, turns, spread, *_ = RIBBONS[i]
        a, b, _ = silk(path, w * 1.5, turns, spread, 40, 11 + i)
        j, c = r.integers(0, a.shape[0], n), r.integers(int(a.shape[1] * .12), int(a.shape[1] * .88), n)
        x.append(a[j, c]), y.append(b[j, c]), v.append(r.random(n) ** 5 + .05)
    s = splat(np.concatenate(x), np.concatenate(y), np.concatenate(v) * 60 * Z * Z)
    return (nd.gaussian_filter(s, .9 * Z + .2) + soft(s, 5) * 2.4 + soft(s, 20) * 4)[..., None] * lin(0xd8f6ff) * k


def bloom(a, k=.10, at=.6):
    b = np.clip(a - at, 0, 3)
    return a + k * (soft(b, 10) + soft(b, 36) * 1.1 + soft(b, 120) * 1.4)


def save(a, path, q=95):
    r = np.random.default_rng(1)
    a = show(shoulder(np.clip(a, 0, None))) * 255
    a = a + r.random(a.shape, np.float32) - r.random(a.shape, np.float32) * .5 - .25
    i = Image.fromarray(np.clip(a + .0, 0, 255).astype(np.uint8))
    i.save(path, quality=q, subsampling=0) if path.endswith('.jpg') else i.save(path)
