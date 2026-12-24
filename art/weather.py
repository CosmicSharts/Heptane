import sys
from pathlib import Path
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter

out = Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True)
W, H = 1120, 824
y, x = np.mgrid[0:H, 0:W].astype(np.float32)
u, v = (x / W - .5) * W / H, y / H


def noise(px, py, seed):
    g = np.random.default_rng(seed).random((256, 256), np.float32) * 2 * np.pi
    i, j = np.floor(px).astype(int), np.floor(py).astype(int)
    f, h = px - i, py - j
    s, t = f * f * f * (f * (f * 6 - 15) + 10), h * h * h * (h * (h * 6 - 15) + 10)
    def dot(a, b):
        k = g[(j + b) % 256, (i + a) % 256]
        return np.cos(k) * (f - a) + np.sin(k) * (h - b)
    top, low = dot(0, 0) * (1 - s) + dot(1, 0) * s, dot(0, 1) * (1 - s) + dot(1, 1) * s
    return (top * (1 - t) + low * t) * 1.5


def fbm(px, py, seed, n=8, gain=.52, billow=False):
    a, amp, tot = np.zeros_like(px), 1., 0.
    for k in range(n):
        w = noise(px * 2 ** k + k * 17.3, py * 2 ** k + k * 9.1, seed + k)
        a += amp * (1 - 2 * abs(w) if billow else w); tot += amp; amp *= gain
    return a / tot


def smooth(a, b, t):
    t = np.clip((t - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def shift(a, dx, dy):
    return np.roll(np.roll(a, int(dy), 0), int(dx), 1)


def cumulus(seed, cover, scale, sun, soft=.30):
    px, py = u * scale + 7, v * scale * 1.5 + 3
    wx, wy = fbm(px * .7, py * .7, seed + 50, 3), fbm(px * .7, py * .7, seed + 60, 3)
    d = .62 * fbm(px + wx * .7, py + wy * .7, seed) + .38 * fbm(px * 1.6 + wx, py * 1.6 + wy, seed + 20, 7, .55, True)
    d = d + cover
    dens = smooth(0, soft, d)
    thick = np.clip(d, 0, None)
    t = np.zeros_like(d)
    dx, dy = (sun[0] - u), (sun[1] - v)
    ang = np.arctan2(sun[1] - .55, sun[0])
    for k in range(1, 15):
        r = 5.2 * k
        t += np.roll(np.roll(thick, int(-r * np.sin(ang)), 0), int(-r * np.cos(ang)), 1)
    return dens, np.exp(-t * .42), thick


def tone(c):
    return np.clip((c * (2.51 * c + .03)) / (c * (2.43 * c + .59) + .14), 0, 1) ** (1 / 2.2)


def ramp(stops):
    t = [s[0] for s in stops]
    return np.stack([np.interp(v, t, [((s[1] >> n & 255) / 255) ** 2.2 for s in stops]) for n in (16, 8, 0)], -1)


def save(name, img, grain=.006):
    img = np.clip(tone(img) + np.random.default_rng(1).normal(0, grain, img.shape[:2])[..., None], 0, 1)
    Image.fromarray((img * 255).astype(np.uint8)).resize((560, 412), Image.LANCZOS).save(out / f'{name}.jpg', quality=88, optimize=True)


def glow(at, r, k=2.):
    return np.exp(-(np.hypot(u - at[0], v - at[1]) / r) ** k)


def cloudy(base, layers, sun, lit, dim, haze=0):
    img = base
    for seed, cover, scale, soft, bright in layers:
        d, t, th = cumulus(seed, cover, scale, sun, soft)
        near = glow(sun, .55, 1.5)
        col = np.array(dim) * (.55 + .45 * v[..., None]) + np.array(lit) * (t[..., None] * (1 + 1.4 * near[..., None])) * bright
        a = (d * (.93 if haze == 0 else .97))[..., None]
        img = img * (1 - a) + col * a
    return img


def stars(n=520):
    r = np.random.default_rng(4)
    a = np.zeros((H, W), np.float32)
    a[r.integers(0, int(H * .9), n), r.integers(0, W, n)] = r.random(n) ** 5 * 26 + .6
    return gaussian_filter(a, 1.15)[..., None] * np.array([.92, .96, 1.1])


def moon(img, at=(-.32, .30), r=.105):
    dx, dy = (u - at[0]) / r, (v - at[1]) / r
    z = np.sqrt(np.clip(1 - dx ** 2 - dy ** 2, 0, 1))
    seas = smooth(-.05, .25, fbm(dx * 1.5 + 4, dy * 1.5 + 9, 90, 6))
    rough = fbm(dx * 7, dy * 7, 120, 6)
    lit = (.9 - .36 * seas + .16 * rough) * np.clip(dx * -.35 + dy * -.25 + z * .95, 0, 1) ** .6
    a = np.clip((1 - np.hypot(dx, dy)) * r * H / 1.6, 0, 1)
    img = img + (glow(at, .34, 1.1) * .10 + glow(at, .15, 1.6) * .16)[..., None] * np.array([.75, .88, 1.1])
    return img * (1 - a[..., None]) + (lit * a)[..., None] * np.array([1.18, 1.14, 1.02]) * 1.25


day = [(0, 0x0f57ae), (.45, 0x3f8fd8), (.8, 0x8fc4ec), (1, 0xc4e0f3)]
night = [(0, 0x02060f), (.5, 0x071a38), (1, 0x17406a)]
sun = (-.36, .27)


def sunny(img):
    r = np.hypot(u - sun[0], v - sun[1])
    a = np.arctan2(v - sun[1], u - sun[0])
    ray = .5 + .5 * noise(a * 5.1 + 40, np.zeros_like(a) + 3.3, 7)
    img = img + (np.exp(-r / .055) * 5 + np.exp(-r / .20) * .85 * (.55 + .75 * ray) + np.exp(-r / .55) * .24)[..., None] * np.array([1.08, 1, .84])
    return img + (smooth(.052, .044, r) * 9)[..., None] * np.array([1.05, 1, .88])


white, blue = (1.5, 1.45, 1.36), (.20, .30, .46)
save('clear', sunny(cloudy(ramp(day), [(300, -.21, 2.1, .5, .72)], sun, white, blue)))
save('partly', cloudy(sunny(ramp(day)), [(11, -.15, 1.7, .24, .72), (47, -.19, 1.3, .20, .86)], sun, white, blue))
save('cloudy', cloudy(ramp([(0, 0x5d7488), (1, 0xb7c5cf)]), [(21, .28, 1.5, .6, .30), (33, .10, 1.15, .42, .36)], (-.2, -.25), (1.1, 1.12, 1.14), (.17, .21, .26)))
save('fog', cloudy(ramp([(0, 0x93a2ad), (1, 0xdce2e5)]), [(71, .22, .9, .9, .34)], (0, -.3), (1.2, 1.22, 1.24), (.40, .43, .46), 1) * .72 + .22)
grey = cloudy(ramp([(0, 0x36434f), (1, 0x83929d)]), [(25, .34, 1.5, .55, .17), (39, .16, 1.2, .4, .20)], (-.2, -.3), (1, 1.04, 1.1), (.075, .10, .135))


def streaks(n, length, slant, seed, bright):
    r = np.random.default_rng(seed)
    a = np.zeros((H, W), np.float32)
    for sx, sy, k in zip(r.integers(0, W, n), r.integers(-80, H, n), r.random(n)):
        l = int(length * (.4 + k))
        t = np.arange(l)
        yy, xx = sy + t, (sx + t * slant).astype(int)
        ok = (yy >= 0) & (yy < H) & (xx >= 0) & (xx < W)
        a[yy[ok], xx[ok]] += bright * (.25 + k) * np.sin(np.pi * t[ok] / l)
    return gaussian_filter(a, .95)[..., None]


def flakes(img, seed=8):
    r = np.random.default_rng(seed)
    for size, n, k in ((2.2, 620, .55), (4.4, 170, .8), (9, 34, .75), (17, 9, .5)):
        a = np.zeros((H, W), np.float32)
        for cx, cy, b in zip(r.integers(0, W, n), r.integers(0, H, n), r.random(n)):
            q = int(size * 2)
            y0, y1, x0, x1 = max(0, cy - q), min(H, cy + q), max(0, cx - q), min(W, cx + q)
            yy, xx = np.mgrid[y0:y1, x0:x1]
            a[y0:y1, x0:x1] = np.maximum(a[y0:y1, x0:x1], np.clip(1.25 - np.hypot(xx - cx, yy - cy) / size, 0, 1) * (.5 + .5 * b))
        a = (gaussian_filter(a, size * .22) * k)[..., None]
        img = img * (1 - a) + np.array([1.25, 1.3, 1.36]) * a
    return img


def bolt(img, at=(-.16, .26)):
    r = np.random.default_rng(12)
    a = np.zeros((H, W), np.float32)
    def walk(px, py, d, n, w):
        for _ in range(n):
            d += r.normal(0, .55); d *= .82
            qx, qy = px + np.sin(d) * 15, py + abs(np.cos(d)) * 15
            for t in np.linspace(0, 1, 24):
                cx, cy = int(px + (qx - px) * t), int(py + (qy - py) * t)
                if 0 <= cx < W - 3 and 0 <= cy < H - 3: a[cy:cy + w, cx:cx + w] = 1
            if w > 1 and r.random() < .16: walk(qx, qy, d + r.choice((-1, 1)) * .9, n // 3, 1)
            px, py = qx, qy
    walk((at[0] * H / W + .5) * W, at[1] * H, .1, 34, 3)
    b = lambda s, k: gaussian_filter(a, s) * k
    return img + (b(1, 5) + b(7, 3.2) + b(34, 3.4))[..., None] * np.array([.82, .88, 1.2]) + glow((at[0], .22), .42, 1.6)[..., None] * np.array([.16, .18, .28])


save('rain', grey * .9 + streaks(1150, 74, .16, 3, .30) * np.array([.85, .95, 1.05]))
save('snow', flakes(cloudy(ramp([(0, 0x74869a), (1, 0xc9d6e0)]), [(25, .30, 1.4, .6, .28)], (-.2, -.3), (1.1, 1.15, 1.2), (.24, .29, .36))))
storm = cloudy(ramp([(0, 0x151b26), (1, 0x4a5464)]), [(25, .36, 1.5, .55, .09), (39, .18, 1.2, .4, .11)], (-.2, -.3), (.9, .95, 1.15), (.030, .040, .062))
save('storm', bolt(storm) + streaks(700, 80, .2, 5, .13))

dark = ramp(night)
lune, steel = (.62, .74, .98), (.012, .020, .038)
at = (-.32, .30)
save('clear-night', moon(dark + stars(), at))
save('partly-night', cloudy(moon(dark + stars(), at), [(11, -.15, 1.7, .26, .20), (47, -.19, 1.3, .22, .24)], at, lune, steel))
save('cloudy-night', cloudy(dark, [(21, .28, 1.5, .6, .10), (33, .10, 1.15, .42, .12)], at, lune, (.014, .022, .040)))
save('fog-night', cloudy(dark, [(71, .22, .9, .9, .11)], (0, -.3), lune, (.05, .065, .09), 1) * .85 + .02)
dim = cloudy(dark, [(25, .34, 1.5, .55, .06), (39, .16, 1.2, .4, .07)], (-.2, -.3), lune, (.010, .016, .030))
save('rain-night', dim + streaks(1150, 74, .16, 3, .10) * np.array([.7, .85, 1.1]))
save('snow-night', flakes(dim * 1.3) * .62 + dim * .38)
save('storm-night', bolt(dim * .8) + streaks(700, 80, .2, 5, .07))
