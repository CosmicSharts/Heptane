import sys
import numpy as np
from PIL import Image

N = 768
y, x = np.mgrid[0:N, 0:N]
X, Y = (x + .5) / N * 2 - 1, 1 - (y + .5) / N * 2
R = np.hypot(X, Y) * 1.012
Z = np.sqrt(np.clip(1 - R ** 2, 0, 1))
rng = np.random.default_rng(5)


def noise(px, py, scale, seed):
    g = np.random.default_rng(seed).random((64, 64))
    u, v = px * scale + 20, py * scale + 20
    i, j = np.floor(u).astype(int), np.floor(v).astype(int)
    f, h = u - i, v - j
    f, h = f * f * (3 - 2 * f), h * h * (3 - 2 * h)
    a = lambda p, q: g[(j + q) % 64, (i + p) % 64]
    return (a(0, 0) * (1 - f) + a(1, 0) * f) * (1 - h) + (a(0, 1) * (1 - f) + a(1, 1) * f) * h


def swirl(px, py, seed):
    wx, wy = noise(px, py, 1.6, seed) - .5, noise(px, py, 1.6, seed + 1) - .5
    return sum(noise(px + wx * 1.5, py * 2.1 + wy * 1.5, 1.7 * 2 ** k, seed + 2 + k) / 2 ** k for k in range(5)) / 1.94 - .5


def gauss(l, m, a, b):
    return np.exp(-.5 * ((l - m) / np.where(l < m, a, b)) ** 2)


L = np.arange(390, 701, 6.)
cie = np.stack([1.056 * gauss(L, 599.8, 37.9, 31) + .362 * gauss(L, 442, 16, 26.7) - .065 * gauss(L, 501.1, 20.4, 26.2),
                .821 * gauss(L, 568.8, 46.9, 40.5) + .286 * gauss(L, 530.9, 16.3, 31.1),
                1.217 * gauss(L, 437, 11.8, 36) + .681 * gauss(L, 459, 26, 13.8)], 1)
rgb = cie @ np.array([[3.2406, -1.5372, -.4986], [-.9689, 1.8758, .0415], [.0557, -.204, 1.057]]).T
rgb /= rgb.sum(0)


def film(cos, d):
    n = 1.33
    ct = np.sqrt(1 - (1 - cos ** 2) / n ** 2)
    rs, rp = ((cos - n * ct) / (cos + n * ct)) ** 2, ((ct - n * cos) / (ct + n * cos)) ** 2
    r = np.clip((rs + rp) / 2, 0, .97)
    f = 4 * r / (1 - r) ** 2
    out = np.zeros((*cos.shape, 3))
    for l, c in zip(L, rgb):
        s = np.sin(2 * np.pi * n * d * ct / l) ** 2
        out += (f * s / (1 + f * s))[..., None] * c
    return np.clip(out, 0, None)


def soft(v, e):
    return 1 / (1 + np.exp(np.clip(-v / e, -60, 60)))


def room(dx, dy, dz):
    sky = .08 + .27 * soft(dy - .02, .12) + .18 * np.clip(dy, 0, 1)
    ground = .12 * soft(-dy, .2)
    out = np.stack([sky * .80 + ground * .8, sky * .93 + ground * .95, sky * 1.12 + ground * .8], -1)
    for ax, ay, w, h, k, tint in ((-.62, .52, .26, .30, 60, (1, 1.02, 1.05)), (.70, -.30, .16, .15, 16, (1, .97, .92))):
        n = np.array([ax, ay, .62]); n /= np.linalg.norm(n)
        u = np.cross([0, 1, 0], n); u /= np.linalg.norm(u)
        v = np.cross(n, u)
        q = np.maximum(dx * n[0] + dy * n[1] + dz * n[2], 1e-3)
        p, r = (dx * u[0] + dy * u[1] + dz * u[2]) / q, (dx * v[0] + dy * v[1] + dz * v[2]) / q
        pane = soft(w - abs(p), .010) * soft(h - abs(r), .010) * (1 - .85 * soft(.012 - abs(p), .004)) * (1 - .85 * soft(.012 - abs(r), .004)) * (q > .02)
        out += pane[..., None] * k * np.array(tint)
    return out


thick = 560 - 300 * (Y * .5 + .5) ** .9
front = film(Z, thick + 250 * swirl(X / (Z + .75), Y / (Z + .75), 3))
back = film(Z, thick + 250 * swirl(-X / (Z + .75), Y / (Z + .75), 40))
nx, ny, nz = X, Y, Z
light = front * room(2 * nz * nx, 2 * nz * ny, 2 * nz * nz - 1)
light += (1 - front) ** 2 * back * room(-2 * nz * nx, -2 * nz * ny, 2 * nz * nz - 1) * .8
light *= 1.75
light = 1 - np.exp(-light * 1.25)
light = np.where(light < .0031308, light * 12.92, 1.055 * np.clip(light, 1e-6, 1) ** (1 / 2.4) - .055)
edge = np.clip((1 - R) * N / 2 / 1.4, 0, 1)
light *= edge[..., None]
rim = np.clip(front.mean(-1), 0, 1) * .45 * edge
alpha = np.maximum(light.max(-1), rim)
out = np.dstack([light / np.maximum(alpha, 1e-4)[..., None], alpha])
Image.fromarray((np.clip(out, 0, 1) * 255 + rng.random(out.shape) * .99).clip(0, 255).astype(np.uint8), 'RGBA').resize((512, 512), Image.LANCZOS).save(sys.argv[1], optimize=True)
