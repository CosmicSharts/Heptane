import numpy as np, sys, os
from PIL import Image, ImageFilter, ImageDraw

OUT = sys.argv[1]
W, H = 3840, 2160
rng = np.random.default_rng(7)
Y, X = np.mgrid[0:H, 0:W].astype(np.float32)
U, V = X / W, Y / H


def rgb(h):
    return np.array([(h >> 16 & 255), (h >> 8 & 255), h & 255], np.float32) / 255


def lerp(a, b, t):
    return a + (b - a) * t[..., None]


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def ramp(t, stops):
    out = np.zeros(t.shape + (3,), np.float32)
    for c in range(3):
        out[..., c] = np.interp(t, [s[0] for s in stops], [rgb(s[1])[c] for s in stops])
    return out


def screen(a, b):
    return 1 - (1 - a) * (1 - np.clip(b, 0, 1))


def noise(w, h, fx, fy, octaves=5, seed=0, gain=.5):
    r = np.random.default_rng(seed)
    out = np.zeros((h, w), np.float32)
    amp = 1
    for _ in range(octaves):
        g = r.random((max(2, int(fy) + 2), max(2, int(fx) + 2))).astype(np.float32)
        out += amp * np.asarray(Image.fromarray(g).resize((w, h), Image.BICUBIC))
        amp *= gain
        fx, fy = fx * 2, fy * 2
    out -= out.min()
    return out / out.max()


def blur(a, r):
    s = max(1, int(r // 4))
    if a.ndim == 2:
        i = Image.fromarray(a)
        i = i.resize((a.shape[1] // s, a.shape[0] // s), Image.BOX)
        i = Image.fromarray(np.asarray(i)).filter(ImageFilter.GaussianBlur(r / s)) if False else gauss(np.asarray(i), r / s)
        return np.asarray(Image.fromarray(i).resize((a.shape[1], a.shape[0]), Image.BICUBIC))
    return np.stack([blur(a[..., c], r) for c in range(a.shape[2])], -1)


def gauss(a, s):
    n = int(s * 3) + 1
    k = np.exp(-np.arange(-n, n + 1) ** 2 / (2 * s * s)).astype(np.float32)
    k /= k.sum()
    p = np.pad(a, ((n, n), (n, n)), 'edge')
    p = np.apply_along_axis(lambda m: np.convolve(m, k, 'valid'), 1, p)
    return np.apply_along_axis(lambda m: np.convolve(m, k, 'valid'), 0, p).astype(np.float32)


def save(a, name, q=93):
    a = np.clip(a, 0, 1) * 255 + rng.random(a.shape, np.float32) - .5
    Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).save(os.path.join(OUT, name), quality=q, subsampling=0)
    print(name)


def ribbon(phase, amp, base, freq, thick, sharp=1.0):
    y = base + amp * np.sin(U * freq + phase) + amp * .45 * np.sin(U * freq * 2.3 + phase * 1.7)
    d = (V - y) / thick
    return np.where(d < 0, np.exp(-(d * 9 * sharp) ** 2), np.exp(-d * 2.2)) * smooth(1.25, .1, np.abs(U - .5) * 2)


def harmony(dark=False):
    d = np.hypot((U - .5) * 1.55, V - .47)
    a = ramp(d, [(0, 0x6fd0f2), (.16, 0x35a5de), (.38, 0x1a72bd), (.68, 0x0b4389), (1.05, 0x062a5e)])
    a = lerp(a, rgb(0x2fae9a)[None, None], .34 * smooth(.95, .1, np.hypot((U - .08) * 1.3, V - 1.0)))
    a = lerp(a, rgb(0x123a86)[None, None], .5 * smooth(.9, .1, np.hypot((U - 1.0) * 1.3, V - .05)))
    ang = np.arctan2(V - .47, (U - .5) * 16 / 9)
    rays = np.zeros_like(U)
    for k in range(26):
        t, w, s = rng.uniform(-np.pi, np.pi), rng.uniform(.012, .07), rng.uniform(.15, 1)
        e = np.abs(np.angle(np.exp(1j * (ang - t))))
        rays += s * np.exp(-(e / w) ** 2)
    a = screen(a, (rays * .10 * np.exp(-d * 2.6))[..., None] * np.array([.75, .95, 1], np.float32))
    for p, amp, b, f, t, s, k in [(0.3, .055, .60, 5.2, .22, 1, .30), (1.9, .07, .66, 4.1, .30, .8, .22), (3.6, .05, .54, 6.0, .16, 1.4, .18), (5.0, .09, .74, 3.4, .36, .7, .16)]:
        a = screen(a, (ribbon(p, amp, b, f, t, s) * k)[..., None] * np.array([.62, .93, 1], np.float32))
    for _ in range(46):
        x, y, r, s = rng.random(), rng.normal(.55, .2), rng.uniform(.004, .03), rng.uniform(.03, .13)
        q = np.hypot((U - x) * 16 / 9, V - y) / r
        a = screen(a, (s * smooth(1.08, .92, q) * (.55 + .45 * smooth(.55, 1, q)))[..., None] * np.array([.8, .97, 1], np.float32))
    a *= (1 - .42 * smooth(.55, 1.2, d))[..., None]
    return a


def mark(size):
    s = size * 3
    img = np.zeros((s, s, 4), np.float32)
    yy, xx = np.mgrid[0:s, 0:s].astype(np.float32) / s - .5
    for (cx, cy), lo, hi, edge in [((0, -.235), 0xe8401c, 0xffa06a, 0xffd9b8), ((.235, 0), 0x58a618, 0xc4ec7a, 0xeaffc8), ((0, .235), 0xf2a70c, 0xffe27a, 0xfff6c8), ((-.235, 0), 0x1b74c8, 0x7cc8f8, 0xd4f0ff)]:
        u, v = (xx - cx), (yy - cy)
        a, b = (u + v) / np.sqrt(2), (u - v) / np.sqrt(2)
        h, r = .148, .05
        q = np.hypot(np.maximum(np.abs(a) - h + r, 0), np.maximum(np.abs(b) - h + r, 0)) + np.minimum(np.maximum(np.abs(a), np.abs(b)) - h + r, 0) - r
        m = np.clip(.5 - q * s / 1.5, 0, 1)
        t = np.clip((v + h * 1.3) / (h * 2.6), 0, 1)
        c = lerp(np.broadcast_to(rgb(hi), xx.shape + (3,)), rgb(lo), t)
        shine = smooth(.02, -.10, v + u * .25) * .35
        c = c + (1 - c) * shine[..., None]
        rim = np.exp(-((q + .012) / .008) ** 2) * .75
        c = lerp(c, rgb(edge), rim)
        img[..., :3] = lerp(img[..., :3], c, m)
        img[..., 3] = np.maximum(img[..., 3], m)
    return np.asarray(Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8)).resize((size, size), Image.LANCZOS)).astype(np.float32) / 255


def stamp(a, m, cx, cy, glow=1.0):
    n = m.shape[0]
    x, y = int(cx - n / 2), int(cy - n / 2)
    halo = np.zeros((H, W), np.float32)
    halo[y:y + n, x:x + n] = m[..., 3]
    a = screen(a, (blur(halo, n * .32) * .85 * glow)[..., None] * np.array([.80, .96, 1], np.float32))
    a = screen(a, (blur(halo, n * .08) * .45 * glow)[..., None])
    b = a[y:y + n, x:x + n]
    a[y:y + n, x:x + n] = lerp(b, m[..., :3], m[..., 3])
    return a


def ridge(seed, base, amp, freq, rough=5):
    n = noise(W, 4, freq, 1, rough, seed, .52)[0]
    return base + amp * (.5 - n)


def layers(sky, rows, haze):
    a = sky
    for i, (seed, base, amp, freq, top, low) in enumerate(rows):
        y = ridge(seed, base, amp, freq, 6)[None, :]
        m = np.clip((V - y) * H / 1.6 + .5, 0, 1)
        t = np.clip((V - y) / .24, 0, 1)
        c = lerp(np.broadcast_to(rgb(top), t.shape + (3,)), rgb(low), t)
        tex = noise(W, H, 60 + 20 * i, 90 + 30 * i, 4, seed + 90, .6) - .5
        c = c * (1 + .10 * (i + 1) / len(rows) * tex)[..., None]
        a = lerp(a, c, m)
        a = lerp(a, rgb(haze), m * smooth(.0, .20, V - y) * .32 * (1 - i / len(rows)))
    return a


def sun(a, x, y, r, tint, power=1.0):
    d = np.hypot((U - x) * 16 / 9, V - y)
    a = screen(a, (np.exp(-(d / (r * 9))) * .62 * power)[..., None] * rgb(tint))
    a = screen(a, (np.exp(-(d / (r * 2.6)) ** 2) * .55 * power)[..., None] * rgb(tint))
    return lerp(a, rgb(0xfffbe8), smooth(r * 1.03, r * .97, d))


def dawn():
    a = ramp(V, [(0, 0x35548f), (.25, 0x7d86ae), (.42, 0xe3a98d), (.56, 0xffd9a0), (1, 0xffe6bc)])
    c = noise(W, H, 5, 16, 6, 31, .55)
    a = lerp(a, rgb(0xffd2b0), smooth(.5, .82, c) * .45 * smooth(.6, .1, V))
    a = sun(a, .64, .50, .026, 0xffd68c)
    return layers(a, [(3, .56, .13, 5, 0xb08a96, 0xd8ab9c), (4, .62, .17, 6, 0x84708c, 0xb68f92), (9, .70, .20, 5, 0x574f74, 0x8a6f82), (6, .80, .22, 6, 0x322f50, 0x54466a), (12, .93, .22, 5, 0x15142a, 0x1e1b33)], 0xffd4a8)


def aurora():
    a = ramp(V, [(0, 0x04081c), (.5, 0x0a1d3c), (.8, 0x14385a), (1, 0x1c5060)])
    n = 5200
    img = np.zeros((H, W), np.float32)
    xs, ys, s = rng.integers(2, W - 2, n), rng.integers(2, int(H * .8), n), rng.random(n) ** 7
    img[ys, xs] = .25 + s
    big = s > .4
    for x, y, q in zip(xs[big], ys[big], s[big]):
        img[y - 1:y + 2, x - 1:x + 2] += q * .5
    a = screen(a, (img + blur(img, 5) * 14)[..., None] * np.array([.85, .93, 1], np.float32))
    for k, (seed, base, amp, tint, top) in enumerate([(41, .62, .34, 0x35f0a0, 0x6a4ce0), (42, .52, .26, 0x2fd6c4, 0x9a3fd0), (43, .70, .22, 0x74f58c, 0x3f6ae0)]):
        y = (base + amp * (noise(W, 4, 3.2, 1, 4, seed, .45)[0] - .5))[None, :]
        streak = np.repeat(noise(W, 4, 150, 1, 3, seed + 7, .6)[:1], H, 0) * .6 + np.repeat(noise(W, 4, 14, 1, 3, seed + 9, .6)[:1], H, 0) * .8
        d = (y - V)
        lit = np.where(d > 0, np.exp(-d / .20), np.exp(-(d / .012) ** 2)) * smooth(.35, 1.15, streak)
        t = np.clip(d / .34, 0, 1)
        a = screen(a, lit[..., None] * lerp(np.broadcast_to(rgb(tint), t.shape + (3,)), rgb(top), t) * .72)
    return layers(a, [(51, .84, .16, 6, 0x0b1c2c, 0x0e2636), (52, .93, .17, 7, 0x040b14, 0x050d16)], 0x1b4a58)


def dunes():
    a = ramp(V, [(0, 0x3f8fd4), (.32, 0x9cccea), (.46, 0xe6eee6)])
    for i, (seed, base, amp, freq) in enumerate([(61, .45, .10, 3), (62, .54, .16, 2), (63, .66, .22, 2), (64, .82, .26, 1.6)]):
        y = ridge(seed, base, amp, freq, 2)
        s = np.gradient(blur(np.repeat(y[None], 8, 0), 6)[0]) * W
        lit = np.clip(.5 - s * 1.15, 0, 1)[None, :]
        depth = np.clip((V - y[None]) / .30, 0, 1)
        k = np.clip(lit * (1 - depth * .55) + depth * .24, 0, 1)
        c = ramp(k, [(0, 0x7a3f1c), (.35, 0xb5662c), (.62, 0xe09a4e), (1, 0xffd694)])
        rip = np.sin((V - y[None]) * (420 - 70 * i) + noise(W, H, 6, 4, 3, seed + 5) * 34 + U * 26)
        c = c * (1 + .035 * (i + 1) / 2 * rip * smooth(0, .10, depth))[..., None]
        c = lerp(c, rgb(0xf4dcb4), np.full_like(V, .42 * (1 - i / 3.2)).clip(0, 1))
        a = lerp(a, c, np.clip((V - y[None]) * H / 1.6 + .5, 0, 1))
    return a


def lagoon():
    hz = .46
    a = ramp(V, [(0, 0x1c6fc4), (.24, 0x5fb2e6), (hz, 0xd6f0f6)])
    c = noise(W, H, 6, 15, 7, 71, .56)
    m = smooth(.52, .80, c) * smooth(hz, .05, V)
    a = lerp(a, lerp(np.broadcast_to(rgb(0xffffff), V.shape + (3,)), rgb(0xb8d4e8), smooth(.5, .9, noise(W, H, 6, 15, 7, 72, .56))), m * .92)
    t = np.clip((V - hz) / (1 - hz), 0, 1)
    sea = ramp(t, [(0, 0x1f7fb8), (.18, 0x1c9cc4), (.52, 0x3fc8c8), (.80, 0x96e6d0), (1, 0xf2e4c0)])
    p = 1 / (t + .035)
    n1 = np.sin(p * 46 + 5 * noise(W, H, 9, 30, 4, 73) + np.sin(U * 9) * 1.4)
    n2 = noise(W, H, 40, 240, 3, 74, .6)
    glint = smooth(.55, .95, n2) * smooth(-.2, 1, n1) * smooth(1, .1, t)
    sea = screen(sea, (glint * .55)[..., None])
    web = np.abs(np.sin((U - .5) * p * 22 + 9 * noise(W, H, 14, 26, 4, 75)) * np.sin(p * 30 + 8 * noise(W, H, 12, 24, 4, 76)))
    sea = screen(sea, (smooth(.86, 1, 1 - web) * .20 * smooth(.25, .8, t))[..., None])
    a = np.where((V > hz)[..., None], sea, a)
    y = ridge(77, hz - .012, .055, 5, 6)[None, :] + .05 * smooth(.0, .5, np.abs(U - .82))
    isle = np.clip((V - y) * H / 1.6, 0, 1) * (V <= hz)
    a = lerp(a, lerp(np.broadcast_to(rgb(0x4f8f86), V.shape + (3,)), rgb(0x2c6a62), smooth(hz - .05, hz, V)), isle)
    return a


def meadow():
    a = ramp(V, [(0, 0x2b7fd0), (.3, 0x86c4ee), (.5, 0xeaf6f4)])
    c = noise(W, H, 7, 12, 7, 81, .56)
    a = lerp(a, rgb(0xffffff), smooth(.50, .78, c) * .9 * smooth(.55, .02, V))
    return layers(a, [(82, .52, .10, 5, 0x9cc4c0, 0xb4d6c4), (83, .58, .11, 4, 0x74ae88, 0x98c888), (84, .67, .13, 3, 0x4f9a4a, 0x7cbc50), (85, .80, .16, 2, 0x3a8c2c, 0x5cb030), (86, .97, .12, 2, 0x1f6a1c, 0x2f8a22)], 0xe6f4c4)


def small(name, size, a):
    Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8)).resize(size, Image.LANCZOS).save(os.path.join(OUT, name))


if __name__ == '__main__':
    todo = sys.argv[2:]
    jobs = {
        'default': lambda: save(stamp(harmony(), mark(620), W * .5, H * .455), 'wallpaper/default.jpg'),
        'logon': lambda: save(lerp(harmony() * .82, rgb(0x0b4f7a), np.full((H, W), .18, np.float32)), 'logon.jpg'),
        'dawn': lambda: save(dawn(), 'wallpaper/dawn.jpg'),
        'aurora': lambda: save(aurora(), 'wallpaper/aurora.jpg'),
        'dunes': lambda: save(dunes(), 'wallpaper/dunes.jpg'),
        'lagoon': lambda: save(lagoon(), 'wallpaper/lagoon.jpg'),
        'meadow': lambda: save(meadow(), 'wallpaper/meadow.jpg'),
    }
    if not todo:
        for n in (512, 256, 128, 64, 48, 32, 24, 16):
            m = mark(max(n, 64))
            Image.fromarray((m * 255).astype(np.uint8)).resize((n, n), Image.LANCZOS).save(os.path.join(OUT, f'logo-{n}.png'))
    for t in todo:
        jobs[t]()
