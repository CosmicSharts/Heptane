import numpy as np, sys, os, wave
R = 48000
out = sys.argv[1] + '/usr/share/sounds/heptane'
os.makedirs(out + '/stereo', exist_ok=True)
rng = np.random.default_rng(7)


def hz(n): return 440 * 2 ** ((n - 69) / 12)


def env(n, a, d, s=0, r=0):
    t = np.arange(n) / R
    return np.minimum(t / a, 1) * (s + (1 - s) * np.exp(-np.maximum(t - a, 0) / d))


def bell(note, dur, decay=.6, bright=.5):
    t = np.arange(int(dur * R)) / R
    f = hz(note)
    x = sum(a * np.sin(2 * np.pi * f * m * t) * np.exp(-t / (decay / k)) for m, a, k in [(1, 1, 1), (2, .42 * bright, 1.6), (3.01, .22 * bright, 2.6), (4.2, .13 * bright, 4), (6.3, .06 * bright, 7)])
    return x * np.minimum(t / .003, 1)


def pad(note, dur, attack=.5, release=1.2):
    t = np.arange(int(dur * R)) / R
    f = hz(note)
    x = np.zeros_like(t)
    for d in (-.0035, -.0012, .0014, .0031):
        ph = rng.random() * 6.28
        x += sum(np.sin(2 * np.pi * f * (1 + d) * h * t + ph * h) / h ** 1.7 for h in range(1, 7))
    return x / 4 * np.clip(t / attack, 0, 1) ** 1.4 * np.clip((dur - t) / release, 0, 1) ** 1.6


def mix(dur, parts):
    a = np.zeros((int(dur * R), 2))
    for x, at, g, p in parts:
        i = int(at * R)
        x = x[:len(a) - i]
        a[i:i + len(x), 0] += x * g * np.sqrt((1 - p) / 2)
        a[i:i + len(x), 1] += x * g * np.sqrt((1 + p) / 2)
    return a


def room(a, size=1.1, wet=.24):
    n = int(size * R)
    t = np.arange(n) / R
    o = np.zeros((len(a) + n, 2))
    o[:len(a)] = a
    for c in range(2):
        h = rng.standard_normal(n) * np.exp(-t / (size / 5))
        h = np.convolve(h, np.ones(9) / 9, 'same')
        h /= np.sqrt((h ** 2).sum())
        m = len(a) + n
        o[:, c] += wet * np.fft.irfft(np.fft.rfft(a[:, c], 2 * m) * np.fft.rfft(h, 2 * m))[:m]
    return o


def save(name, a, peak=.5):
    a = a / np.abs(a).max() * peak
    a[-2400:] *= np.linspace(1, 0, 2400)[:, None]
    d = rng.random(a.shape) - rng.random(a.shape)
    with wave.open(f'{out}/stereo/{name}.wav', 'wb') as w:
        w.setparams((2, 2, R, 0, 'NONE', None))
        w.writeframes(np.clip(np.round(a * 32767 + d), -32768, 32767).astype('<i2').tobytes())


login = [(pad(n, 4.2, .9, 2.2), .0, .20, p) for n, p in [(51, -.3), (58, .3), (63, -.1), (67, .2), (70, -.4), (74, .4)]]
login += [(bell(n, 3, 1.1, .7), t, g, p) for n, t, g, p in [(75, .22, .34, -.4), (82, .42, .30, .2), (79, .62, .32, .5), (87, .92, .38, 0), (91, 1.02, .18, -.2)]]
save('desktop-login', room(mix(4.6, login), 1.6, .4), .42)
out_ = [(pad(n, 2.4, .25, 1.6), 0, .2, p) for n, p in [(51, -.3), (58, .3), (63, 0), (67, .2)]] + [(bell(n, 2, .8, .5), t, .34, p) for n, t, p in [(87, .02, .3), (82, .2, -.3), (75, .4, 0)]]
save('desktop-logout', room(mix(2.8, out_), 1.4, .36), .4)
save('message-new-instant', room(mix(.9, [(bell(80, .8, .32, .4), 0, .8, -.15), (bell(87, .8, .36, .3), .09, .7, .15)]), .7, .2), .36)
save('dialog-information', room(mix(.9, [(bell(75, .8, .34, .5), 0, .9, 0), (bell(82, .8, .3, .3), .012, .4, .2)]), .7, .2), .4)
save('dialog-question', room(mix(1, [(bell(75, .8, .3, .4), 0, .8, -.1), (bell(80, .8, .34, .4), .12, .8, .1)]), .7, .2), .4)
save('dialog-warning', room(mix(1, [(bell(63, .9, .3, 1), 0, .9, -.1), (bell(70, .9, .3, .8), .004, .7, .1), (bell(75, .9, .22, .5), .008, .35, 0)]), .7, .2), .46)
save('dialog-error', room(mix(1, [(bell(51, .9, .34, 1.3), 0, 1, -.1), (bell(57, .9, .3, 1.1), .003, .7, .1), (bell(39, .9, .3, .6), 0, .8, 0)]), .7, .2), .5)
save('authentication-request', room(mix(1.2, [(bell(68, 1, .4, .8), 0, .8, -.2), (bell(75, 1, .4, .6), .1, .8, 0), (bell(80, 1, .5, .5), .2, .8, .2)]), .9, .26), .44)
save('device-added', room(mix(.9, [(bell(70, .6, .2, .8), 0, .9, -.1), (bell(77, .8, .28, .7), .11, .9, .1)]), .6, .18), .42)
save('device-removed', room(mix(.9, [(bell(77, .6, .2, .8), 0, .9, .1), (bell(70, .8, .28, .7), .11, .9, -.1)]), .6, .18), .42)
save('bell', room(mix(.5, [(bell(82, .4, .16, .3), 0, .9, 0)]), .4, .12), .28)
save('battery-low', room(mix(1.1, [(bell(75, .8, .3, .6), 0, .8, 0), (bell(70, .8, .3, .6), .16, .8, 0), (bell(63, .9, .4, .6), .32, .8, 0)]), .7, .2), .44)
save('battery-caution', room(mix(1.5, [(bell(n, .8, .26, .8), t, .8, p) for n, t, p in [(75, 0, -.2), (69, .13, .2), (75, .36, -.2), (69, .49, .2), (63, .72, 0)]]), .7, .2), .46)
save('message-new-email', room(mix(1.4, [(bell(82, .9, .34, .4), 0, .7, -.2), (bell(87, 1, .4, .35), .13, .7, .2), (bell(94, 1, .5, .25), .27, .45, 0)]), .9, .26), .38)
save('system-shutdown', room(mix(3.2, [(pad(n, 2.9, .2, 2), 0, .2, p) for n, p in [(51, -.3), (58, .3), (63, 0), (67, .2), (74, -.2)]] + [(bell(n, 2, .9, .5), t, .34, p) for n, t, p in [(91, .02, .3), (87, .17, -.3), (82, .34, .2), (75, .56, 0)]]), 1.5, .38), .4)
save('complete', room(mix(1.2, [(bell(n, .9, .36, .5), i * .09, .8, p) for i, (n, p) in enumerate([(75, -.3), (79, 0), (82, .3)])]), .8, .22), .4)
n = int(.62 * R)
t = np.arange(n) / R
c = np.zeros(n)
for _ in range(70):
    i, w = int(rng.random() ** 1.3 * (n - 2400)), int(rng.uniform(200, 1500))
    c[i:i + w] += rng.standard_normal(w) * np.exp(-np.arange(w) / (w / 4)) * rng.uniform(.2, 1)
c = c - np.convolve(c, np.ones(24) / 24, 'same')
save('trash-empty', room(np.stack([c, np.roll(c, 60)], 1) * np.exp(-t / .34)[:, None], .3, .1), .4)
k = int(.05 * R)
q = rng.standard_normal(k) * np.exp(-np.arange(k) / 90) + .6 * np.sin(2 * np.pi * 1900 * np.arange(k) / R) * np.exp(-np.arange(k) / 200)
save('button-pressed', np.concatenate([np.stack([q, q], 1), np.zeros((3000, 2))]), .3)
open(out + '/index.theme', 'w').write('[Sound Theme]\nName=Heptane\nInherits=freedesktop\nDirectories=stereo\n\n[stereo]\nOutputProfile=stereo\n')
