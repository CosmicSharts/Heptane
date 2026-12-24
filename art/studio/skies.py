import sys, os, subprocess
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from land import *

WIDE, LOW, HIGH = 100, -3, 47
KINDS = {'clouds': dict(seed=6, cover=.52, sun=(47, 124), scale=1.), 'clouds2': dict(seed=16, cover=.50, sun=(40, 226), scale=1.)}


def clear_sky(high, side, path):
    s = start(400, 200, 4, 'Raw', 'None')
    s.cycles.use_denoising = False
    heavens(high, side, .10, aerosol_density=.55, ozone_density=1.8).get('set')
    next(n for n in s.world.node_tree.nodes if n.type == 'TEX_SKY').sun_disc = False
    d = bpy.data.cameras.new('eye')
    d.type, d.panorama_type = 'PANO', 'EQUIRECTANGULAR'
    d.longitude_min, d.longitude_max, d.latitude_min, d.latitude_max = (math.radians(v) for v in (-WIDE / 2, WIDE / 2, LOW, HIGH))
    e = link(bpy.data.objects.new('eye', d))
    e.rotation_euler = (math.radians(90), 0, 0)
    s.camera = e
    shoot(path)


def size(a, h, w):
    y, x = np.clip((np.arange(h) + .5) / h * a.shape[0] - .5, 0, a.shape[0] - 1.001), np.clip((np.arange(w) + .5) / w * a.shape[1] - .5, 0, a.shape[1] - 1.001)
    i, j = y.astype(int), x.astype(int)
    u, v = (y - i)[:, None, None].astype(np.float32), (x - j)[None, :, None].astype(np.float32)
    return (a[i][:, j] * (1 - v) + a[i][:, j + 1] * v) * (1 - u) + (a[i + 1][:, j] * (1 - v) + a[i + 1][:, j + 1] * v) * u


def cloud(kind, work, w, tool, aa):
    k, h = KINDS[kind], w * (HIGH - LOW) // WIDE
    clear_sky(*k['sun'], f'{work}/{kind}-sky.npy')
    subprocess.run([tool, f'{work}/{kind}.raw', str(w), str(h), str(k['seed']), str(k['cover']), str(k['sun'][0]), str(k['sun'][1]), str(WIDE), str(LOW), str(HIGH), str(k['scale']), str(aa)], check=True)
    c = np.fromfile(f'{work}/{kind}.raw', np.float32).reshape(h, w, 5)
    sky = size(np.load(f'{work}/{kind}-sky.npy').astype(np.float32)[..., :3], h, w)
    el = math.radians(k['sun'][0])
    sun = np.array([1.0, .93, .82], np.float32) * (1 - .30 * math.exp(-el * 3.2))
    line = int((HIGH - 1.5) / (HIGH - LOW) * h)
    rim = sky[line - 6:line].mean((0, 1))
    zen = sky[:20].mean((0, 1))
    amb = (zen * .55 + rim * .60) * 1.05
    body = c[..., :1] * sun * 5.2 + c[..., 1:2] * amb
    far = np.exp(-(c[..., 2:3] / np.maximum(c[..., 4:5], 1e-4)) / 62000.)
    ink = c[..., 4:5]
    haze = sky * ink
    a = sky * c[..., 3:4] + body * far + haze * (1 - far)
    below = int(HIGH / (HIGH - LOW) * h) - 2
    a[below:] = a[below - 1:below]
    return a


def wrap(a, out, w=10000):
    h = w // 2
    sky = np.zeros((h, w, 3), np.float32)
    lat, lon = 90 - (np.arange(h) + .5) / h * 180, (np.arange(w) + .5) / w * 360 - 180
    line = a[int(HIGH / (HIGH - LOW) * a.shape[0]) - 6].mean(0)
    top = a[:8].mean((0, 1))
    f = np.clip(lat / HIGH, 0, 1)[:, None]
    sky[:] = (line * (1 - f) + top * f)[:, None]
    sky[lat < 0] = line * .5
    ys, xs = np.where((lat <= HIGH) & (lat >= -.4))[0], np.where(np.abs(lon) <= WIDE / 2)[0]
    v, u = np.clip((HIGH - lat[ys]) / (HIGH - LOW) * a.shape[0] - .5, 0, a.shape[0] - 1.001), np.clip((lon[xs] + WIDE / 2) / WIDE * a.shape[1] - .5, 0, a.shape[1] - 1.001)
    i, j = v.astype(int), u.astype(int)
    p, q = (v - i)[:, None, None].astype(np.float32), (u - j)[None, :, None].astype(np.float32)
    r = (a[i][:, j] * (1 - q) + a[i][:, j + 1] * q) * (1 - p) + (a[i + 1][:, j] * (1 - q) + a[i + 1][:, j + 1] * q) * p
    m = (np.clip((WIDE / 2 - np.abs(lon[xs])) / 6, 0, 1)[None, :, None] * np.clip((HIGH - lat[ys]) / 6, 0, 1)[:, None, None]).astype(np.float32)
    sky[np.ix_(ys, xs)] = sky[np.ix_(ys, xs)] * (1 - m) + r * m
    np.save(out, np.roll(sky, -(w // 4), 1).astype(np.float16))


def soft(a, s):
    a = a.astype(np.float32)
    n = math.ceil(3 * s)
    k = np.exp(-np.arange(-n, n + 1) ** 2 / (2 * s * s))
    for x in (0, 1):
        a = sum(np.roll(a, i - n, x) * float(v) for i, v in enumerate(k / k.sum()))
    return a


def ribbon(points, step):
    p = np.array(points, float)
    p = np.concatenate([2 * p[:1] - p[1:2], p, 2 * p[-1:] - p[-2:-1]])
    t = np.linspace(0, 1, 400)[:, None]
    c = [.5 * (2 * b + (c_ - a) * t + (2 * a - 5 * b + 4 * c_ - d) * t ** 2 + (3 * b - a - 3 * c_ + d) * t ** 3) for a, b, c_, d in zip(p, p[1:], p[2:], p[3:])]
    c = np.concatenate(c)
    l = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(c, axis=0).T))])
    q = np.arange(0, l[-1], step)
    return q, np.interp(q, l, c[:, 0]), np.interp(q, l, c[:, 1])


def night(out, w=12800):
    r, h, big = rng(9), w // 2, w / 10000
    top, low = 64, -4
    cut = slice(int((90 - top) / 180 * h), int((90 - low) / 180 * h))
    rows, first = cut.stop - cut.start, cut.start
    lat, lon = np.radians(90 - (np.arange(h) + .5) / h * 180), np.radians((np.arange(w) + .5) / w * 360 - 180)
    f = np.exp(-np.clip(lat, 0, None) / .22)[:, None, None]
    sky = (np.array([.0020, .0038, .0092]) * (1 - f) + np.array([.0050, .0115, .0160]) * f).astype(np.float32) * np.ones((1, w, 1), np.float32)

    def splat(a, b, v):
        x, y = (a / (2 * np.pi) + .5) * w - .5, (.5 - b / np.pi) * h - .5 - first
        i, j = np.floor(x).astype(np.int64), np.floor(y).astype(np.int64)
        u, t = x - i, y - j
        acc = np.zeros(w * rows)
        for di, dj, q in ((0, 0, (1 - u) * (1 - t)), (1, 0, u * (1 - t)), (0, 1, (1 - u) * t), (1, 1, u * t)):
            k = (j + dj >= 0) & (j + dj < rows)
            acc += np.bincount(((j + dj) * w + (i + di) % w)[k], (q * v)[k], w * rows)
        return acc.reshape(rows, w).astype(np.float32)

    n = 30000
    a, b = r.uniform(-np.pi, np.pi, n), np.arcsin(r.uniform(-.05, .9, n))
    mag = np.minimum(r.pareto(1.30, n) * .030 + .011, 2.0)
    star, warm = soft(splat(a, b, mag), .70), soft(splat(a, b, mag * r.random(n)), .70)
    band = np.exp(-((lat[cut, None] - (.62 + .42 * np.sin(lon[None] * 1.1 - .3))) / .13) ** 2)
    cl = np.clip(Noise(71).fbm(lon[None] * 9, lat[cut, None] * 9, 7) * .9 + .5, 0, 1) ** 1.6
    sky[cut] += (band * cl)[..., None] * np.array([.024, .025, .034], np.float32) + star[..., None] * np.array([.80, .92, 1.15], np.float32) + warm[..., None] * np.array([.55, .10, -.25], np.float32)

    glow = np.zeros((rows, w, 3), np.float32)
    bows = ((1, .06, 1., [(760, 640), (420, 470), (130, 420), (-120, 400), (-235, 318), (-150, 232), (20, 214), (150, 200), (205, 142), (110, 74), (-90, 46), (-300, 60)]),
            (2, .12, .34, [(-1000, 560), (-420, 640), (60, 690), (560, 720), (1100, 640)]))
    for seed, step, power, points in bows:
        q = Noise(200 + seed)
        l, x, y = ribbon(points, step)
        z0 = np.zeros(len(l))
        tx, ty = np.gradient(x), np.gradient(y)
        d = np.hypot(tx, ty)
        off = 15 * q.fbm(l / 95, z0, 2) + 5.5 * q.fbm(l / 26, z0 + 5, 2) + 1.5 * q.fbm(l / 7.5, z0 + 9, 2)
        x, y = x - ty / d * off, y + tx / d * off
        bright = np.clip(.60 + 1.25 * q.fbm(l / 170, z0 + 11, 3), .06, 1.8) ** 1.5
        rays = np.clip(.80 + .62 * q.fbm(l / 13, z0 + 21, 3) + .42 * q.fbm(l / 3.1, z0 + 25, 2), .12, 2.2) ** 1.5
        tall = np.clip(1 + 1.1 * q.fbm(l / 24, z0 + 31, 3), .42, 2.4)
        d = np.hypot(x, y)
        m = 230
        u = (np.arange(m)[:, None] + r.random((1, len(l)))) / m
        for colour, base, onset, fall, gain, mode in (((.17, 1., .40), 95, 13, 25, 1., 0), ((.42, .20, .88), 128, 40, 62, .13, 0), ((.95, .16, .50), 88, 9, 5, .085, 1), ((.80, .07, .10), 190, 60, 70, .020, 2)):
            span = (onset + 5 * fall * (tall if mode == 0 else 1)) * np.ones(len(l))
            up = base + span * u ** 1.5
            rise = np.clip((up - base) / onset, 0, 1)
            e = rise * rise * (3 - 2 * rise) * np.exp(-np.clip(up - base - onset, 0, None) / (fall * (tall if mode == 0 else 1)))
            v = e * 1.5 * u ** .5 * span * (bright * rays if mode == 0 else np.clip(bright - .75, 0, 2) * (.4 + .6 * rays) if mode == 1 else bright)
            v = v * gain * power * step / (d * d + up * up)
            el = np.arctan2(up - d * d / 12742., d)
            glow += splat(np.broadcast_to(np.arctan2(x, y), el.shape).ravel(), el.ravel(), v.ravel())[..., None] * np.array(colour, np.float32)
    parts = [soft(glow[..., i], 1.9 * big) for i in range(3)]
    fine = np.stack(parts, -1)

    def haze(s, by):
        a = np.stack([soft(np.pad(fine[:rows // by * by, :, i].reshape(rows // by, by, w // by, by).mean((1, 3)), ((60, 60), (0, 0))), s / by)[60:-60] for i in range(3)], -1)
        return size(a, rows, w)
    unit = .66 / np.percentile(fine.max(-1)[: int(rows * .92)], 99.0)
    sky[cut] += (fine * .80 + haze(40 * big, 8) * .26 + haze(150 * big, 16) * .34) * unit
    sky[lat < -.01] *= .15
    np.save(out, np.roll(sky, -(w // 4), 1).astype(np.float16))
    np.save(out.replace('.npy', '-plate.npy'), sky[int(h * .22):int(h * .52), int(w * .30):int(w * .70)].astype(np.float16))


if __name__ == '__main__':
    work, w, tool, aa = ARGS[0], int(ARGS[1]), ARGS[2], int(ARGS[3])
    for n in ARGS[4:]:
        if n == 'aurora':
            night(f'{work}/aurora.npy')
            print('MADE', n)
            continue
        a = cloud(n, work, w, tool, aa)
        np.save(f'{work}/{n}-plate.npy', a.astype(np.float16))
        wrap(a, f'{work}/{n}.npy')
        print('MADE', n)
