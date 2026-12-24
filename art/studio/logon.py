import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from light import *

x, y = grid()
u, v = x / W, y / H
d = np.hypot((u - .50) * W / H * .80, (v + .06) * 1.02) * (1 + (field(W, H, 3, 2, 3, 8) - .5) * .22)
stops = [0, .16, .34, .55, .80, 1.1, 1.5]
cols = np.stack([lin(c) for c in (0x9adcf6, 0x5fbbe8, 0x2f8dcc, 0x1a67ab, 0x0f4a88, 0x09356a, 0x05244d)])
a = np.stack([np.interp(d, stops, cols[:, k]) for k in range(3)], -1).astype(np.float32)
for cx, cy, r, c, k in ((.02, .98, .62, 0x2a9d8c, .60), (.16, 1.08, .36, 0x57c08a, .30), (1.02, .96, .70, 0x123f86, .55), (.98, .10, .50, 0x0d3b80, .40)):
    g = np.exp(-(np.hypot((u - cx) * W / H, v - cy) / r) ** 2)[..., None] * k
    a = a * (1 - g) + lin(c) * g

ang = np.arctan2(v + .10, (u - .5) * W / H)
for seed, f, k, r in ((13, 10, .085, .85), (14, 34, .035, .65)):
    q, t = np.random.default_rng(seed), np.linspace(-np.pi, np.pi, 8193)
    n = sum(np.exp(-((j - f) / (f * .55)) ** 2) * q.normal() * np.cos(j * t + q.uniform(0, 6.283)) for j in range(1, int(f * 2.2)))
    n = np.clip(n / n.std() * .30 + .12, 0, 1) ** 1.5
    a += (np.interp(ang, t, n).astype(np.float32) * np.exp(-(np.hypot((u - .5) * W / H, v + .10) / r) ** 2) * k)[..., None] * lin(0xc6f1ff)

calm = 1 - .80 * np.exp(-(np.hypot((u - .5) / .33, (v - .55) / .56)) ** 4)
RIBBONS[:] = [
    ([(-.22, .60), (.04, .76), (.24, .90), (.50, .97), (.80, .90), (1.24, .66)], .060, 1.2, 1.5, 0x9fe6ff, .62, 0),
    ([(-.22, .90), (.08, .95), (.30, .84), (.55, .93), (.84, .99), (1.24, .84)], .046, 1.5, 1.3, 0x8fe8e0, .42, 0),
    ([(-.22, .36), (.04, .58), (.20, .80), (.42, 1.00), (.70, 1.10), (1.24, 1.06)], .075, .9, 1.6, 0x86dcff, .34, 14),
    ([(-.22, .12), (.14, .16), (.42, .05), (.70, .10), (.92, .20), (1.24, .10)], .050, 1.3, 1.1, 0xa8e2ff, .15, 34),
]
for i in (3, 2, 1, 0):
    a += threads(i) * calm[..., None]
a += bokeh(5, 16, .034, .055, 0xa6ecff, (.10, .80), (.09, .11))
a += dust(23, 12, .7) * calm[..., None]
a *= (1 - .30 * np.clip(np.hypot((u - .5) * 1.25, (v - .45) * 1.1) - .42, 0, 1) ** 1.4 * 2)[..., None]
save(bloom(a, .10, .55) * .92, sys.argv[1], 93)
