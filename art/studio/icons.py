import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from parts import *

ICONS = {}
FOLD = dict(high=13, side=11, at=(0, 0, .93), wide=2.36)


def icon(*names, **view):
    def keep(f):
        ICONS[names[0]] = (f, names, view)
        return f
    return keep


def inside(*names, **k):
    def keep(f):
        def both():
            folder(gap=24)
            old = set(bpy.data.objects)
            f()
            for o in set(bpy.data.objects) - old:
                if not o.parent: o.location += Vector((-.03, 0, .13))
        ICONS[names[0]] = (both, names, FOLD | k)
        return f
    return keep


@icon('places/folder', 'places/folder-open', 'mimetypes/inode-directory', **FOLD)
def _():
    folder()


@inside('places/folder-documents', 'places/folder-text')
def _():
    stand(document(.78, 1.02, pic=False), (.10, -.62, .01), -4, 6)
    stand(document(.78, 1.02), (.34, -.86, .01), 5, 8)


@inside('places/folder-music', 'places/folder-sound')
def _():
    stand(note(), (.02, -.86, .02), 2, 4, 1.02)


@inside('places/folder-pictures', 'places/folder-image')
def _():
    stand(print_('dawn'), (-.10, -.60, .01), -6, 10, 1.05)
    stand(print_('lagoon'), (.10, -.90, .01), 4, 14, 1.05)


@inside('places/folder-videos', 'places/folder-video')
def _():
    stand(film(), (.28, -.80, .02), 8, 4, 1.0)


@inside('places/folder-downloads', 'places/folder-download')
def _():
    stand(arrow(), (.10, -.86, .06), 2, 4, .98)


@inside('places/folder-favorites', 'places/user-bookmarks')
def _():
    stand(star(), (.52, -.82, .60), 2, 4, 1.02)


@inside('places/user-home', 'places/folder-home')
def _():
    bust().location = (.48, -.82, 0)


@inside('places/folder-publicshare')
def _():
    a, b = bust(), bust((0x9be25c, 0x3b8c12), 0x2c1c10, 0xd9a373)
    a.location, a.scale = (.18, -.70, 0), (.82,) * 3
    b.location, b.scale = (.66, -1.0, 0), (.82,) * 3


@inside('places/folder-network', 'places/folder-remote')
def _():
    e = earth(.56)
    e.location = (.46, -.86, .57)


@inside('places/folder-games')
def _():
    piece('king', 0xf6eedd, .92).location = (.32, -.78, 0)
    piece('pawn', 0x2a2622, .92).location = (.76, -1.02, 0)


@inside('places/folder-templates')
def _():
    stand(leaf(.80, 1.02, .16, rules(.10, .50, .6, 5, .08, .022) + [flat(rect(.10, .60, .70, .86), .004, 0, solid(0xbcd8f4, .7))]), (.22, -.82, .01), 4, 8)


@icon('mimetypes/application-zip', 'mimetypes/application-x-compressed-tar', 'mimetypes/application-x-tar', 'mimetypes/application-x-7z-compressed', 'mimetypes/application-x-rar', 'mimetypes/application-vnd.rar', 'mimetypes/package-x-archive', 'apps/ark', 'apps/archive-extract', **FOLD)
def _():
    folder()
    m, d = chrome(0xe8ecf0, .2), solid(0x4c4f54, .6)
    z = [flat(rect(.80, .03, 1.02, 1.60), .012, .003, d)]
    z[0].location.z = .02
    for i in range(25):
        s = 1 if i % 2 else -1
        z.append(box((.095, .036, .05), (.91 + s * .032, .06 + i * .062, .045), mat=m, bevel=.012))
    z.append(slab(.20, .19, .09, .05, .02, 6, .01, (.91, .20, .075), mat=m))
    z.append(flat(rounded([(.86, .16, .03), (.96, .16, .03), (.985, -.14, .05), (.835, -.14, .05)][::-1]), .035, .012, m, holes=(disc(.91, -.06, .035)[::-1],)))
    z[-1].location.z = .125
    stand(z, (-.95, .17, .02), -27)


@icon('places/library', high=17, side=13, at=(0, 0, .78), wide=2.5)
def _():
    for i, c in enumerate(((0x7cc4ff, 0x1f72cc), (0xffe27a, 0xeeaa1c), (0xb8ec74, 0x4f9e18), (0xffa878, 0xdf4c14))):
        k = manila(c)
        b = flat(rounded([(0, 0, .05), (1.42, 0, .05), (1.42, 1.42, .09), (.80, 1.42, .05), (.70, 1.56, .08), (.14, 1.56, .08), (.04, 1.42, .04), (0, 1.42, .04)]), .07, .025, k)
        up(b, (-.78 + i * .06, .52 - i * .30, .12), 6)
        up(flat(rect(0, 0, 1.34, 1.38, .02), .03, .004, paper()), (-.75 + i * .06, .45 - i * .30, .12), 6)
    g = tinted((.55, .82, .97), .5, 1.45)
    g2 = [slab(1.9, .62, .05, .09, .02, 6, mat=g) for _ in range(2)]
    up(g2[0], (0, -.62, .34)), up(g2[1], (.0, .74, .34))
    for x in (-.93, .93):
        s = slab(1.36, .62, .05, .09, .02, 6, mat=g)
        up(s, (x, .06, .34), 90)
    box((1.88, 1.36, .05), (0, .06, .035), mat=g, bevel=.02)


SCREEN = dict(high=9, side=17, at=(.02, 0, .93), wide=2.36)
SIGN = dict(high=5, side=0, at=(0, 0, 1.0), wide=2.24)


@icon('devices/computer', 'places/computer', 'devices/video-display', **SCREEN)
def _():
    monitor()


@icon('places/user-desktop', 'places/desktop', **SCREEN)
def _():
    monitor(DESK())


def DESK():
    a = screen(640, 400)
    a[372:] = np.linspace(.10, .02, 28)[:, None, None] * np.array([.9, 1.1, 1.4]) + np.array(rgb(0x2a4a68)[:3]) * .7
    for i in range(3):
        a[30 + i * 74:74 + i * 74, 26:70] = np.array(rgb((0xffd76a, 0xdfeaf2, 0x7cc4f4)[i])[:3])
    a[378:396, 8:26] = np.array(rgb(0x9adcf4)[:3])
    return a


@icon('places/network', 'places/network-workgroup', 'devices/network-workgroup', 'apps/preferences-system-network', **SCREEN)
def _():
    e = monitor()
    e.location, e.scale = (-.13, .1, .22), (.86,) * 3
    g = earth(.52)
    g.location = (.60, -.55, .50)


@icon('places/user-trash', high=17, side=0, at=(0, 0, .80), wide=2.16)
def _():
    bin_()


@icon('places/user-trash-full', 'status/user-trash-full', high=17, side=0, at=(0, 0, .98), wide=2.48)
def _():
    bin_(True)


DRIVE = dict(high=30, side=17, at=(0, 0, .30), wide=2.62)


@icon('devices/drive-harddisk', **DRIVE)
def _():
    drive()


@icon('devices/drive-harddisk-system', **DRIVE)
def _():
    drive(top=gem_mark(1.12, .07))


@icon('devices/drive-optical', high=30, side=17, at=(0, 0, .46), wide=2.62)
def _():
    d = solid(0x20252a, .4)
    drive(front=[up(slab(1.50, .10, .04, .02, .008, 4, 0, mat=d), (-.05, -.0, .36))], led=0xffb02e)
    group(cd(.74), (.02, .05, .80), 0, 1, (8, -6))


@icon('devices/media-optical', 'mimetypes/application-x-cd-image', high=40, side=0, at=(0, 0, .60), wide=2.30)
def _():
    e = group(cd(1.0), (0, 0, .62))
    e.rotation_euler = (math.radians(38), 0, 0)


@icon('devices/drive-removable-media', 'devices/drive-removable-media-usb', high=34, side=0, at=(.06, 0, .32), wide=2.42)
def _():
    group(usb(), (-.24, .06, .34), 24, 1.12, (0, -8))


@icon('devices/drive-network', high=26, side=17, at=(0, 0, .42), wide=2.66)
def _():
    drive()
    g = earth(.42)
    g.location = (.62, -.62, 1.02)


@icon('devices/network-server', high=14, side=30, at=(0, 0, .90), wide=2.50)
def _():
    tower()


@icon('status/dialog-information', **SIGN)
def _():
    stand(button((0x6fd0ff, 0x0b52bc)) + [domed(o) for o in info_sign(white())], (0, 0, 1.0), 0, 6)


@icon('status/dialog-question', 'apps/help-browser', 'actions/help-contents', **SIGN)
def _():
    q = words('?', 1.30, white(), FONT['semi'], .02, .012)
    q.location = (0, -.02, 0)
    stand(button((0x6fd0ff, 0x0b52bc)) + [domed(solidify(q))], (0, 0, 1.0), 0, 6)


@icon('status/dialog-error', **SIGN)
def _():
    stand(button((0xff8a66, 0xc41200)) + [domed(o) for o in cross_sign(white())], (0, 0, 1.0), 0, 6)


@icon('status/dialog-warning', high=5, side=0, at=(0, 0, .93), wide=2.26)
def _():
    k = gloss(0xffcf0a, 1, .18)
    fade(k, 0xf7a400, 0xffec5c, 'Y', -.75, .75)
    tri = lambda s, r: rounded([(-1.06 * s, -.76 * s, r), (1.06 * s, -.76 * s, r), (0, 1.12 * s, r)], 12)
    d = solid(0x1d1a12, .25, coat=1)
    bang = [flat(rounded([(-.085, -.10, .06), (.085, -.10, .06), (.135, .56, .10), (-.135, .56, .10)]), .06, .02, d), flat(disc(0, -.36, .125), .06, .02, d)]
    for o in bang:
        o.location.z = .30
    stand([prism(tri(1, .24), .18, .07, 8, 0, mat=chrome(0xf6f2e6, .16)), prism(tri(.885, .17), .30, .07, 8, .10, mat=k, rings=30), *bang], (0, 0, .82), 0, 5)


BLUE, GOLD = (0x7cc4ff, 0x0d4fb2), (0xffe978, 0xf0a200)
GUARD = dict(high=5, side=0, at=(0, 0, 1.0), wide=2.28)


@icon('status/security-high', 'apps/preferences-security', **GUARD)
def _():
    stand(shield_((BLUE, GOLD)), (0, 0, 1.0), 0, 5)


@icon('status/security-medium', **GUARD)
def _():
    y = ((0xfff07a, 0xf2a800), (0xffe45c, 0xe99600))
    m = solid(0x2a2210, .25, coat=1)
    b = [flat(rounded([(-.09, -.14, .06), (.09, -.14, .06), (.15, .52, .10), (-.15, .52, .10)]), .06, .02, m), flat(disc(0, -.42, .14), .06, .02, m)]
    for o in b:
        o.location.z = .33
    stand(shield_(y) + b, (0, 0, 1.0), 0, 5)


@icon('status/security-low', **GUARD)
def _():
    r = ((0xff8c70, 0xc81600), (0xff7a5c, 0xb51000))
    x = cross_sign(white(), .40, .20)
    for o in x:
        o.location.z = .33
    stand(shield_(r) + x, (0, 0, 1.0), 0, 5)


@icon('status/security-ok', **GUARD)
def _():
    g = ((0xb2ee70, 0x3a9410), (0xa2e65c, 0x2f850a))
    t = tick(white(), .92, .06)
    t.location.z = .33
    stand(shield_(g) + [t], (0, 0, 1.0), 0, 5)


@icon('apps/heptane-explorer', 'apps/system-file-manager', high=14, side=0, at=(0, 0, .90), wide=2.34)
def _():
    up(flat(rounded([(0, 0, .05), (1.72, 0, .05), (1.72, 1.50, .09), (.94, 1.50, .05), (.82, 1.68, .09), (.14, 1.68, .09), (.04, 1.50, .04), (0, 1.50, .04)]), .05, .018, manila((0xf4cc62, 0xd9a02e))), (-.86, .36, .16), 0)
    for i, (dx, h, lean) in enumerate(((.05, 1.56, 0), (.09, 1.50, -3))):
        up(flat(rect(0, 0, 1.60, h, .01), .012, .003, paper()), (-.86 + dx, .28 - i * .05, .16), 0, lean)
    up(flat(rounded([(0, 0, .05), (1.72, 0, .05), (1.72, 1.34, .09), (0, 1.34, .09)]), .05, .018, manila((0xfde38e, 0xf0bf4c))), (-.86, .12, .16), 0, -6)
    e = gloss(0x9bd6ff, 1, .12)
    fade(e, 0x1f74cc, 0xbfe8ff, 'Z', 0, .84)
    g = gloss(0x4aa6ee, 1, .10)
    fade(g, 0x1257b0, 0x7cc8fb, 'Y', 0, .80)
    k = g.node_tree.nodes['Principled BSDF']
    k.inputs['Alpha'].default_value = .84
    side = gloss(0x2f86d8, 1, .14)
    n = 40
    prof = [(-1 + 2 * i / n, .74 + .08 * (-1 + 2 * i / n) ** 2) for i in range(n + 1)]
    up(flat(rounded([(-1, 0, .16), (1, 0, .16)] + [(x, y, 0) for x, y in prof[::-1]]), .10, .04, g), (0, -.50, .02))
    tube([(x, -.50, y + .02) for x, y in prof], .042, e)
    for x in (-1, 1):
        box((.09, .92, .74), (x * .955, -.04, .42), mat=side, bevel=.04)
        tube([(x * .985, -.50, .83), (x * .975, -.30, .80), (x * .97, .42, .80)], .040, e)
        ball(.040, (x * .97, .42, .80), e, 3)
    box((2.0, 1.04, .10), (0, -.02, .05), mat=side, bevel=.045)


@icon('apps/heptane-player', 'apps/multimedia-player', **SIGN)
def _():
    k = button((0xffc35c, 0xe05a00))
    t = domed(flat(rounded([(-.26, -.44, .05), (.50, 0, .06), (-.26, .44, .05)]), .05, .018, white(power=.6)))
    r = lathe([(.90, .0), (1.0, -.02), (1.10, .05), (1.10, .13), (1.0, .20), (.90, .16)], gloss(0x2a86e2, 1, .15), 160)
    stand([*k, t, r], (0, 0, 1.0), 0, 6, .95)


@icon('apps/heptane-calc', 'apps/accessories-calculator', high=10, side=14, at=(0, 0, .93), wide=2.24)
def _():
    stand(calculator(), (0, 0, .94), 0, 14, 1.02)


@icon('apps/heptane-notepad', 'apps/accessories-text-editor', high=12, side=-12, at=(.04, 0, .87), wide=2.24)
def _():
    stand(notepad(), (-.70, .10, .02), 0, 16, 1.03)


@icon('apps/heptane-notes', high=26, side=0, at=(0, 0, .52), wide=2.30)
def _():
    m = solid(0xfff07a, .6)
    fade(m, 0xf3cf2e, 0xfff9a8, 'Y', -.9, .9)
    b = m.node_tree.nodes['Principled BSDF']
    b.inputs['Subsurface Weight'].default_value, b.inputs['Subsurface Scale'].default_value = .15, .05

    def curl(x, y):
        k = max(0, (x - y) * .5 - .42)
        return (x - k * .55, y + k * .55, .05 + 1.35 * k ** 1.7)
    for i in range(3):
        o = sheet(1.72, 1.72, 60, 60, curl if i == 2 else (lambda x, y: (x, y, .05)), m)
        o.modifiers.new('s', 'SOLIDIFY').thickness = .012
        o.location.z, o.rotation_euler.z = i * .022, math.radians((-3, 2, 0)[i])
        if i == 2:
            top = o
    k = solid(0x36587c, .7)
    for i, l in enumerate((1.0, .82, .92, .5)):
        t = flat(rounded([(-.62, 0, .015), (-.62 + l * 1.1, 0, .015), (-.62 + l * 1.1, .035, .015), (-.62, .035, .015)]), .004, 0, k)
        t.location = (0, .46 - i * .24, .108)
    pin = gloss(0xe2371c, 1, .15)
    g = group([ball(.12, (0, 0, .30), pin, 4), lathe([(0, .02), (.13, .03), (.145, .06), (.08, .09), (.055, .22), (0, .22)], pin, 48)], (0, .70, .10))
    for o in list(bpy.data.objects):
        if o.parent is None and o.type in ('MESH', 'CURVE') and o.name != 'floor':
            pass
    e = group([o for o in bpy.data.objects if o.type != 'LIGHT' and o.type != 'CAMERA' and o.name != 'floor' and o.parent is None], (0, 0, .50), -6)
    e.rotation_euler = (math.radians(34), 0, math.radians(-6))


@icon('apps/heptane-snip', 'apps/accessories-screenshot', high=12, side=0, at=(0, 0, .96), wide=2.30)
def _():
    d = gloss(0xe2371c, 1, .3)
    e = [(.98 * math.cos(a), .80 * math.sin(a)) for a in (2 * math.pi * i / 160 for i in range(160))]
    dash = [tube([(x, y, 0) for x, y in (e + e)[i:i + 7]], .035, d) for i in range(0, 160, 10)]
    p = flat(rounded([(-1.04, -.86, .04), (1.04, -.86, .04), (1.04, .86, .04), (-1.04, .86, .04)]), .02, .005, paper(0xf7fafc))
    i = picture(photo_file('lagoon'), 1.90, 1.54, .4, .5)
    i.location.z = .013
    for o in dash:
        o.location.z = .05
    stand([p, i, *dash], (0, .30, .98), 0, 6)
    s = group(scissors())
    s.rotation_mode = 'QUATERNION'
    s.rotation_quaternion = (Matrix.Rotation(math.radians(82), 4, 'X') @ Matrix.Rotation(math.radians(-34), 4, 'Z')).to_quaternion()
    s.location, s.scale = (.06, -.40, .98), (.90,) * 3


@icon('apps/heptane-taskmgr', 'apps/utilities-system-monitor', high=9, side=17, at=(0, 0, .82), wide=2.34)
def _():
    window_(2.02, 1.62, 'graph', glowing=1.2)


@icon('apps/utilities-terminal', 'apps/heptane-cmd', high=9, side=17, at=(0, 0, .80), wide=2.34)
def _():
    e = window_(2.02, 1.58, 'term', glowing=1)
    t = words('C:\\>_', .46, white(0xf4f4f4, .8), FONT['regular'], .004, 0, 'LEFT')
    t.location, t.parent = (-.84, .36, .062), e


@icon('apps/heptane-terminal', high=9, side=17, at=(0, 0, .80), wide=2.34)
def _():
    e = window_(2.02, 1.58, 'shell', glowing=1)
    t = words('>_', .92, white(0xffffff, .9), FONT['bold'], .01, 0, 'LEFT')
    t.location, t.parent = (-.80, -.22, .064), e


@icon('apps/kolourpaint', 'apps/heptane-paint', 'apps/org.kde.kolourpaint', high=30, side=0, at=(0, 0, .50), wide=2.40)
def _():
    e = group(palette(), (0, 0, .52), 0, 1.02)
    e.rotation_euler = (math.radians(34), 0, math.radians(4))
    b = brush()
    b.rotation_mode = 'QUATERNION'
    b.rotation_quaternion = (Matrix.Rotation(math.radians(30), 4, 'X') @ Matrix.Rotation(math.radians(-126), 4, 'Y')).to_quaternion()
    b.location, b.scale = (1.06, -.34, 1.62), (1.0,) * 3


@icon('apps/heptane-photos', 'apps/image-viewer', high=10, side=0, at=(0, 0, .86), wide=2.36)
def _():
    stand(print_('dawn', 1.46, 1.10, .07), (-1.06, .10, .36), 8, 10)
    stand(print_('meadow', 1.46, 1.10, .07), (-.74, -.14, .24), 0, 12)
    stand(print_('lagoon', 1.46, 1.10, .07), (-.46, -.44, .04), -7, 14)


@icon('categories/preferences-system', 'apps/preferences-system', 'apps/systemsettings', high=9, side=14, at=(0, 0, .90), wide=2.36)
def _():
    k = gloss(0x3a8fdc, 1, .2)
    fade(k, 0x1558a6, 0x9ad4fb, 'Y', -.8, .8)
    w = gloss(0xf6fafd, .8, .3)
    p = [slab(2.0, 1.66, .16, .14, .05, 8, 0, mat=k), slab(1.80, 1.46, .02, .06, .006, 6, 0, (0, 0, .085), mat=w)]
    pie = lambda a, b, r, c, z: flat([(0, 0)] + [(r * math.cos(math.radians(t)), r * math.sin(math.radians(t))) for t in np.linspace(a, b, 40)], .10, .02, gloss(c, 1, .2))
    q = pie(-250, 60, .40, 0x2f86dc, 0)
    q.location = (-.44, .28, .14)
    r = pie(66, 104, .40, 0xffb41c, 0)
    r.location = (-.42, .33, .15)
    p += [q, r]
    for i, (v, c) in enumerate(((.25, 0x4aa81e), (.70, 0xe2441c), (.48, 0x2478d2))):
        y = .54 - i * .24
        p.append(slab(.72, .05, .03, .025, .01, 4, 0, (.40, y, .10), mat=solid(0xaebdcb, .4)))
        p.append(slab(.10, .19, .09, .03, .02, 5, 0, (.04 + .72 * v, y, .14), mat=gloss(c, 1, .2)))
    for i, (h, c) in enumerate(((.20, 0x5cb4f2), (.36, 0x55b024), (.28, 0xffc02c), (.46, 0xea5a28), (.34, 0x2478d2), (.42, 0x8d62cc))):
        p.append(slab(.19, h, .09, .02, .012, 4, 0, (-.66 + i * .265, -.64 + h / 2, .14), mat=gloss(c, 1, .2)))
    stand(p, (0, 0, .90), 0, 8)


@icon('apps/preferences-desktop-theme', 'mimetypes/application-x-theme', **SCREEN)
def _():
    e = monitor()
    e.location, e.scale = (-.10, .12, .14), (.90,) * 3
    s = stand(swatches(), (.42, -.70, .06), 0, 8, .92)


@icon('apps/preferences-desktop-wallpaper', **SCREEN)
def _():
    monitor(photo_file('meadow'))


@icon('apps/preferences-system-time', high=9, side=-10, at=(0, 0, .95), wide=2.36)
def _():
    stand(calendar(), (-1.06, .16, .22), 0, 8, 1.14)
    stand(clock(), (.42, -.42, .68), 0, 6, .66)


@icon('apps/system-software-update', high=9, side=0, at=(0, 0, .94), wide=2.36)
def _():
    m = gem_mark(2.35, .20)
    stand(m, (0, .12, 1.0), 0, 6)
    a = [(.62 * math.cos(math.radians(t)), .62 * math.sin(math.radians(t)), 0) for t in range(150, 401, 6)]
    k = gloss(0x4fb81e, 1, .18)
    fade(k, 0x2a8a08, 0x9aec58, 'Y', -.6, .6)
    ring = tube(a, .085, k)
    x, y, _ = a[-1]
    t = math.radians(400 + 90)
    tip = flat(rounded([(-.24, 0, .03), (.24, 0, .03), (0, .34, .03)]), .17, .05, k)
    tip.location, tip.rotation_euler.z = (x, y, 0), t - math.pi / 2
    stand([ring, tip], (.42, -.55, .66), 0, 6, .78)


@icon('mimetypes/package-x-generic', 'mimetypes/application-vnd.debian.binary-package', 'mimetypes/application-x-deb', 'apps/heptane-setup', high=22, side=26, at=(0, 0, .76), wide=3.06)
def _():
    carton()
    e = group(cd(.62), (.02, .06, 1.02))
    e.rotation_euler = (math.radians(70), math.radians(8), math.radians(12))


@icon('categories/applications-other', 'apps/preferences-desktop-default-applications', high=16, side=18, at=(.02, 0, .76), wide=2.66)
def _():
    window_(1.62, 1.26, 'app', z=.42, lean=6).location.x = -.18
    c = group([o for o in [None] if o])
    before = set(bpy.data.objects)
    carton(False)
    b = group([o for o in bpy.data.objects if o not in before and o.parent is None], (.46, -.62, 0), 0, .62)


@icon('categories/applications-games', 'apps/preferences-desktop-gaming', high=12, side=0, at=(0, 0, .86), wide=2.30)
def _():
    piece('king', 0xf6eedd, 1.16).location = (-.34, .16, 0)
    piece('pawn', 0x2a2622, 1.16).location = (.40, -.26, 0)
    piece('pawn', 0xf6eedd, 1.16).location = (.62, .55, 0)


@icon('status/flag', 'apps/action-center', high=6, side=-8, at=(.02, 0, .95), wide=2.24)
def _():
    group([flag(), *[o for o in bpy.data.objects if o.name.startswith('lathe')]], (-.52, 0, 0))


def bits(*parts):
    return [p for q in parts for p in (q if isinstance(q, list) else [q])]


PAGE = dict(high=9, side=12, at=(.02, 0, .88), wide=2.16)


def sheet_of(*names, **k):
    def keep(f):
        def both():
            body = f() or []
            stand(leaf(1.32, 1.72, .34, body, thick=.018), (-.66, 0, .02), 0, 5)
        ICONS[names[0]] = (both, names, PAGE | k)
        return f
    return keep


def raise_(objs, z=.014):
    for o in objs:
        o.location.z += z
    return objs


def tag(c, t, font='bold', size=.62):
    k = gloss(c[1], 1, .18)
    fade(k, c[1], c[0], 'Y', -.42, .42)
    p = slab(.86, .86, .11, .12, .04, 8, .02, (.12, .40, .10), mat=k)
    w = words(t, size, white(power=.7), FONT[font], .02, .008)
    w.location = (.12, .395, .185)
    return [p, w]


@sheet_of('mimetypes/text-x-generic', 'mimetypes/text-plain')
def _():
    return raise_(rules(.16, 1.30, 1.0, 9, .125, .034, 0x7ba4cc))


@sheet_of('mimetypes/unknown', 'mimetypes/application-octet-stream')
def _():
    pass


@sheet_of('mimetypes/x-office-document', 'mimetypes/application-vnd.openxmlformats-officedocument.wordprocessingml.document', 'mimetypes/application-msword', 'mimetypes/application-vnd.oasis.opendocument.text', 'mimetypes/application-rtf', 'mimetypes/text-rtf')
def _():
    return raise_(rules(.16, 1.36, .80, 2, .125, .034, 0x9db8d4) + rules(.66, .98, .50, 6, .125, .034, 0x9db8d4)) + tag((0x5fb0ff, 0x1450b4), 'W')


@sheet_of('mimetypes/x-office-spreadsheet', 'mimetypes/application-vnd.openxmlformats-officedocument.spreadsheetml.sheet', 'mimetypes/application-vnd.ms-excel', 'mimetypes/application-vnd.oasis.opendocument.spreadsheet', 'mimetypes/text-csv')
def _():
    g = solid(0x9cc4a4, .7)
    out = []
    for i in range(8):
        o = flat(rect(.14, .16 + i * .155, 1.18, .172 + i * .155), .004, 0, g)
        out.append(o)
    for i in range(5):
        out.append(flat(rect(.14 + i * .26, .16, .152 + i * .26, 1.245), .004, 0, g))
    out.append(flat(rect(.14, 1.09, 1.19, 1.245), .003, 0, solid(0xcfe8d2, .7)))
    return raise_(out) + tag((0x7fd86c, 0x1f7c1c), 'X')


@sheet_of('mimetypes/x-office-presentation', 'mimetypes/application-vnd.openxmlformats-officedocument.presentationml.presentation', 'mimetypes/application-vnd.ms-powerpoint', 'mimetypes/application-vnd.oasis.opendocument.presentation')
def _():
    out = [flat(rect(.14, .72, 1.18, 1.36, .02), .004, 0, solid(0xfbe0cc, .7))]
    pie = lambda a, b, c: flat([(.80, 1.04)] + [(.80 + .24 * math.cos(math.radians(t)), 1.04 + .24 * math.sin(math.radians(t))) for t in np.linspace(a, b, 40)], .03, .006, gloss(c))
    return raise_(out) + raise_([pie(90, 330, 0xf08a3c), pie(332, 448, 0xc43e1c)], .03) + raise_(rules(.74, .50, .42, 3, .125, .034, 0xd8b8a4)) + tag((0xffa25c, 0xc83c10), 'P')


@sheet_of('mimetypes/application-pdf')
def _():
    k = gloss(0xd8281c, 1, .2)
    fade(k, 0xa80c04, 0xff6a50, 'Y', .10, .58)
    b = slab(1.42, .50, .08, .06, .03, 8, .012, (.56, .34, .07), mat=k)
    w = words('PDF', .46, white(power=.7), FONT['bold'], .02, .006)
    w.location = (.56, .335, .13)
    return raise_(rules(.16, 1.36, 1.0, 6, .125, .034, 0xb4c2d0)) + [b, w]


@sheet_of('mimetypes/image-x-generic', 'mimetypes/image-jpeg', 'mimetypes/image-png', 'mimetypes/image-gif', 'mimetypes/image-bmp', 'mimetypes/image-tiff', 'mimetypes/image-webp', 'mimetypes/image-svg+xml')
def _():
    p = picture(photo_file('lagoon'), 1.08, .80, .3, .8)
    p.location = (.66, .74, .016)
    return [p]


@sheet_of('mimetypes/audio-x-generic', 'mimetypes/audio-mpeg', 'mimetypes/audio-x-wav', 'mimetypes/audio-flac', 'mimetypes/audio-ogg')
def _():
    g = group(note())
    g.location, g.scale = (.20, .20, .07), (.92,) * 3
    return [g]


@sheet_of('mimetypes/video-x-generic', 'mimetypes/video-mp4', 'mimetypes/video-x-matroska', 'mimetypes/video-quicktime', 'mimetypes/video-webm')
def _():
    f = film()
    f[0].location, f[0].scale = (.37, .16, .07), (1.0, 1.0, .25)
    return f


@sheet_of('mimetypes/text-html', 'mimetypes/application-xhtml+xml', 'mimetypes/application-x-mswinurl')
def _():
    e = earth(.46)
    e.location, e.rotation_euler = (.66, .68, .12), (math.radians(16 - 90), 0, math.radians(-68))
    e.rotation_mode = 'QUATERNION'
    e.rotation_quaternion = (Matrix.Rotation(math.radians(-90), 4, 'X') @ Matrix.Rotation(math.radians(16), 4, 'X') @ Matrix.Rotation(math.radians(-68), 4, 'Z')).to_quaternion()
    e.scale = (1, 1, 1)
    return raise_(rules(.16, 1.50, .66, 1, .125, .034, 0x9db8d4)) + [e]


@sheet_of('mimetypes/text-x-script', 'mimetypes/application-x-shellscript', 'mimetypes/text-x-python', 'mimetypes/application-javascript', 'mimetypes/application-json', 'mimetypes/application-xml', 'mimetypes/text-xml', 'mimetypes/application-x-sharedlib', 'mimetypes/text-x-ini', 'mimetypes/application-x-yaml')
def _():
    a, b = group(gear(.40, 10, .14)), group(gear(.27, 8, .14, c=0x8fc2ee))
    a.location, b.location = (.52, .62, .10), (.92, 1.02, .10)
    b.rotation_euler.z = .25
    return raise_(rules(.16, 1.50, .66, 1, .125, .034, 0x9db8d4)) + [a, b]


@icon('mimetypes/application-x-bat', high=9, side=17, at=(0, 0, .80), wide=2.34)
def _():
    e = window_(2.02, 1.58, 'doc')
    for r, x, y, a, c in ((.45, -.26, .02, 0, 0x9fb0c0), (.31, .39, -.30, 16, 0x3f8fd8)):
        g = group(gear(r, 10 if r > .4 else 8, .10, .40, c))
        g.parent, g.location, g.rotation_euler.z = e, (x, y, .09), math.radians(a)


@sheet_of('mimetypes/font-x-generic', 'mimetypes/font-ttf', 'mimetypes/font-otf', 'mimetypes/application-x-font-ttf')
def _():
    a, b = words('A', .92, gloss(0x1f66c8, 1, .2), FONT['bold'], .03, .008), words('a', .80, gloss(0xe2701c, 1, .2), FONT['semi'], .03, .008)
    a.location, b.location = (.46, .86, .06), (.90, .56, .06)
    return [a, b]


@icon('mimetypes/application-x-executable', 'mimetypes/application-x-desktop', 'mimetypes/application-x-ms-dos-executable', 'mimetypes/application-vnd.microsoft.portable-executable', 'mimetypes/application-x-pie-executable', high=9, side=17, at=(0, 0, .80), wide=2.34)
def _():
    window_(2.02, 1.58, 'app')


@icon('devices/printer', 'apps/printer', 'apps/system-config-printer', 'devices/printer-network', high=20, side=20, at=(0, -.12, .74), wide=2.66)
def _():
    printer()


@icon('devices/audio-card', 'apps/audio-card', 'apps/preferences-desktop-sound', high=10, side=-24, at=(0, 0, .93), wide=2.34)
def _():
    s = speaker()
    g = stand(s, (0, 0, .92), 0, 0, 1.10)


@icon('devices/input-mouse', 'apps/preferences-desktop-mouse', high=34, side=0, at=(.26, .16, .22), wide=2.50)
def _():
    e = mouse()
    group([o for o in bpy.data.objects if o.type in ('MESH', 'CURVE') and o.name != 'floor' and o.parent is None], (0, 0, 0), -26, 1.05)


@icon('devices/input-keyboard', 'apps/preferences-desktop-keyboard', 'apps/input-keyboard-virtual', high=38, side=0, at=(0, 0, .16), wide=2.50)
def _():
    e = group(keyboard(), (0, 0, .16), 14, 1.02)
    e.rotation_euler = (math.radians(10), 0, math.radians(14))


@icon('apps/system-users', 'apps/preferences-system-users', 'categories/system-users', high=9, side=0, at=(0, 0, .74), wide=2.26)
def _():
    a, b = bust((0x9be25c, 0x3b8c12), 0x2c1c10, 0xd9a373), bust()
    a.location, a.scale = (.40, .42, .10), (1.02,) * 3
    b.location, b.scale = (-.30, -.34, 0), (1.10,) * 3


@icon('places/user-identity', 'apps/user-info', high=9, side=0, at=(0, 0, .74), wide=2.0)
def _():
    bust().scale = (1.16,) * 3


@icon('apps/preferences-desktop-accessibility', **SIGN)
def _():
    m = white()
    f = [flat(disc(0, .46, .13), .04, .015, m), flat(rounded([(-.52, .26, .05), (.52, .26, .05), (.52, .13, .05), (.13, .08, .03), (.13, -.12, .03), (.28, -.56, .06), (.13, -.60, .06), (0, -.22, .03), (-.13, -.60, .06), (-.28, -.56, .06), (-.13, -.12, .03), (-.13, .08, .03), (-.52, .13, .05)][::-1]), .04, .015, m)]
    stand(button((0x6fd0ff, 0x0b52bc)) + [domed(o) for o in f], (0, 0, 1.0), 0, 6)


@icon('apps/preferences-system-power-management', 'apps/preferences-system-power', 'devices/battery', high=12, side=0, at=(0, 0, .84), wide=2.16)
def _():
    battery()
    e = group([o for o in bpy.data.objects if o.type == 'MESH' and o.name != 'floor'], (-.26, .1, 0))
    p = solid(0x2a2f35, .35, coat=.8)
    b = [slab(.52, .46, .34, .10, .05, 6, 0, mat=p)] + [slab(.07, .30, .04, .012, .008, 4, 0, (x, .34, 0), mat=chrome()) for x in (-.13, .13)]
    stand(b, (.58, -.40, .62), 0, 0, .95)
    cable([(.58, -.40, .42), (.58, -.40, .22), (.42, -.52, .05), (.0, -.66, .05), (-.60, -.60, .05)], .05, 0x2a2f35)


@icon('apps/preferences-desktop-font', high=13, side=11, at=(0, 0, .93), wide=2.36)
def _():
    folder(gap=24)
    w = words('A', 1.34, gloss(0x1f66c8, 1, .18), FONT['bold'], .06, .02)
    w.location = (0, .50, 0)
    stand([w], (.50, -.80, .02), 2, 4)


@icon('apps/preferences-system-firewall', 'apps/security-firewall', high=12, side=16, at=(0, 0, .90), wide=2.46)
def _():
    mortar = solid(0xd8d2c8, .8)
    box((1.86, .34, 1.45), (-.02, .24, .745), mat=mortar, bevel=.02)
    rng = np.random.default_rng(2)
    for r in range(6):
        for i in range(-1, 5):
            x0, x1 = -.98 + i * .48 + (r % 2) * .24, -.98 + i * .48 + (r % 2) * .24 + .45
            x0, x1 = max(x0, -.98), min(x1, .94)
            if x1 - x0 > .08:
                h = rng.uniform(-.10, .10)
                c = tuple(np.clip(np.array(rgb(0xc0502c)[:3]) * (1 + h * 2.4), 0, 1)) + (1,)
                box((x1 - x0, .42, .205), ((x0 + x1) / 2, .24, .135 + r * .243), mat=solid(c, .7), bevel=.025)
    e = earth(.56)
    e.location = (.46, -.56, .56)


@icon('apps/computer-manage', 'apps/preferences-system-hardware', 'apps/heptane-devices', **SCREEN)
def _():
    e = monitor()
    e.location, e.scale = (-.12, .12, .14), (.88,) * 3
    a = stand(gear(.52, 10, .18), (.50, -.62, .56), 0, 4)


@icon('apps/preferences-other', 'apps/heptane-admin', high=13, side=11, at=(0, 0, .93), wide=2.36)
def _():
    folder(gap=24)
    a, b = stand(gear(.52, 10, .18), (.36, -.80, .56), 0, 4), stand(gear(.32, 8, .18, c=0x8fc2ee), (.86, -.92, 1.04), 0, 4)
    b.children[0].rotation_euler.z = b.children[1].rotation_euler.z = .24


@icon('apps/preferences-desktop-locale', high=9, side=-10, at=(.06, 0, .98), wide=2.44)
def _():
    e = earth(.86)
    e.location = (-.20, .20, 1.10)
    lathe([(0, 0), (.42, 0), (.44, .02), (.40, .06), (.12, .10), (.07, .24), (0, .24)], chrome(0xe8c46a, .2), 72).location = (-.20, .20, 0)
    stand(clock(), (.52, -.60, .60), 0, 6, .55)


@icon('apps/preferences-system-troubleshoot', **SCREEN)
def _():
    e = monitor()
    e.location, e.scale = (-.12, .12, .14), (.88,) * 3
    w = chrome(0xdfe5eb, .14)
    s = flat(rounded([(-.085, -.62, .08), (.085, -.62, .08), (.085, .36, .05), (.27, .50, .08), (.27, .92, .06), (.12, .98, .03), (.12, .66, .05), (-.12, .66, .05), (-.12, .98, .03), (-.27, .92, .06), (-.27, .50, .08), (-.085, .36, .05)]), .13, .04, w)
    s.rotation_euler.z = math.radians(-34)
    stand([s], (.44, -.62, .62), 0, 4, .92)


@icon('devices/network-wired', 'status/network-wired', high=9, side=17, at=(.02, 0, .93), wide=2.36)
def _():
    a = monitor(w=1.5, h=.98, z=.46)
    a.location = (-.36, .42, .40)
    b = monitor(w=1.5, h=.98, z=.46)
    b.location = (.30, -.42, 0)


@icon('devices/network-wireless', 'status/network-wireless', high=9, side=17, at=(.02, 0, .95), wide=2.36)
def _():
    a = monitor()
    a.location, a.scale = (-.12, .1, 0), (.90,) * 3
    k = gloss(0x55b024, 1, .2)
    fade(k, 0x2f8c0c, 0xa4ee60, 'Y', 0, 1)
    arcs = [flat([(r1 * math.cos(math.radians(t)), r1 * math.sin(math.radians(t))) for t in range(45, 136, 3)] + [(r0 * math.cos(math.radians(t)), r0 * math.sin(math.radians(t))) for t in range(135, 44, -3)], .09, .03, k) for r0, r1 in ((.30, .42), (.54, .66), (.78, .90))] + [ball(.12, (0, .08, 0), k, 4)]
    stand(arcs, (.52, -.60, .86), 0, 4, .92)


@icon('apps/xdg-email', 'apps/internet-mail', 'actions/mail-message-new', high=14, side=10, at=(0, 0, .72), wide=2.36)
def _():
    p = solid(0xfff3cf, .5, coat=.2)
    fade(p, 0xf2d694, 0xfffbec, 'Y', -.7, .7)
    e = [flat(rounded([(-1, -.66, .04), (1, -.66, .04), (1, .66, .04), (-1, .66, .04)]), .05, .015, p)]
    f = flat(rounded([(-.97, .64, .04), (0, -.16, .10), (.97, .64, .04)]), .03, .010, solid(0xfff6dc, .5, coat=.2))
    f.location.z = .045
    s = slab(.30, .36, .02, .01, .004, 3, 0, (.74, .40, .012), mat=paper())
    e.append(f)
    k = lathe([(0, .05), (.15, .05), (.18, .03), (.18, 0)], gloss(0xc8240c, 1, .25), 48)
    k.location = (0, -.12, .06)
    e.append(k)
    stand(e, (0, 0, .72), 0, 14)


@icon('apps/dialog-password', 'status/dialog-password', 'apps/preferences-desktop-user-password', high=10, side=0, at=(0, 0, .86), wide=2.20)
def _():
    k = key_()
    k.rotation_mode = 'QUATERNION'
    k.rotation_quaternion = (Matrix.Rotation(math.radians(80), 4, 'X') @ Matrix.Rotation(math.radians(-38), 4, 'Z')).to_quaternion()
    k.location, k.scale = (.10, -.30, .92), (1.0,) * 3


@icon('status/object-locked', 'apps/preferences-desktop-screensaver', 'actions/system-lock-screen', high=9, side=16, at=(0, 0, .82), wide=2.20)
def _():
    stand(padlock(), (0, 0, .46), 0, 0, 1.10)


@icon('apps/zoom-in', 'apps/heptane-magnify', high=10, side=0, at=(.02, 0, .90), wide=2.16)
def _():
    stand(lens_(.66, .92), (-.24, 0, 1.16), 0, 6)


@icon('apps/org.gnome.DiskUtility', high=26, side=17, at=(0, 0, .44), wide=2.66)
def _():
    drive()
    stand(gear(.44, 10, .16), (.60, -.98, .52), 0, 6)


@icon('devices/scanner', 'apps/org.gnome.SimpleScan', high=22, side=20, at=(0, .1, .78), wide=3.0)
def _():
    a = solid(0xe9edf0, .3, coat=.5)
    fade(a, 0xb9c3cc, 0xf6f8fa, 'Z', -.15, .15)
    box((1.96, 1.40, .26), (0, 0, .16), mat=a, bevel=.07, seg=8)
    g = solid(0x0f3040, .08, coat=1)
    b = g.node_tree.nodes['Principled BSDF']
    b.inputs['Emission Color'].default_value, b.inputs['Emission Strength'].default_value = rgb(0x2a9ad0), .30
    slab(1.62, 1.06, .02, .03, .006, 4, 0, (0, -.02, .296), mat=g)
    box((1.56, .06, .012), (0, -.20, .312), mat=glow(0xc8fbff, 7), bevel=.004)
    l = box((1.92, 1.34, .10), (0, 0, 0), mat=solid(0x59636d, .3, coat=.7), bevel=.04)
    l.rotation_euler, l.location = (math.radians(66), 0, 0), (0, .92, .92)


@icon('apps/org.remmina.Remmina', 'apps/krdc', 'apps/preferences-desktop-remote-desktop', **SCREEN)
def _():
    a = monitor(w=1.34, h=.90, z=.40)
    a.location = (-.46, .46, .62)
    b = monitor(w=1.34, h=.90, z=.40)
    b.location = (.42, -.36, 0)
    k = gloss(0x4fb81e, 1, .2)
    fade(k, 0x2a8a08, 0xa8f060, 'Y', -.3, .3)
    p = rounded([(-.40, .10, .03), (.04, .10, .02), (.04, .28, .03), (.44, 0, .05), (.04, -.28, .03), (.04, -.10, .02), (-.40, -.10, .03)][::-1])
    o = flat(p, .12, .04, k)
    o.rotation_euler.z = math.radians(-42)
    stand([o], (.02, -.82, 1.05), 0, 4, 1.05)


@icon('apps/accessories-character-map', high=10, side=14, at=(0, 0, .90), wide=2.34)
def _():
    k = [gloss(c, 1, .2) for c in (0x2f7fd6, 0x55a81c, 0xe8641c, 0x8a55c8)]
    for i, (t, x, z) in enumerate((('@', -.48, 1.36), ('\u00e9', .48, 1.36), ('\u00df', -.48, .44), ('&', .48, .44))):
        c = solid(0xf4f7fa, .3, coat=.8)
        w = words(t, .72, k[i], FONT['semi'], .02, .006)
        w.location = (0, 0, .13)
        stand([slab(.86, .86, .22, .10, .05, 8, .01, mat=c), w], (x, 0, z), 0, 0)


@icon('apps/blueman', 'apps/blueman-device', 'apps/preferences-system-bluetooth', 'status/bluetooth', high=5, side=0, at=(0, 0, .98), wide=2.20)
def _():
    k = gloss(0x1f7fe4, 1, .18)
    fade(k, 0x0a3fa0, 0x6cc0ff, 'Y', -.9, .9)
    m = white()
    p = [(-.34, -.36), (.30, .28), (0, .60), (0, -.60), (.30, -.28), (-.34, .36)]
    r = tube([(x, y, .22) for x, y in p], .055, m)
    e = slab(1.42, 1.86, .24, .70, .09, 10, .10, mat=k)
    stand([e, r], (0, 0, .98), 0, 4)


def cards():
    R, B = gloss(0xd21f14, .6, .3), gloss(0x1b1d20, .6, .3)
    suit = {'h': [(0, -.36), (.36, .06), (.38, .26), (.24, .36), (.10, .33), (0, .20), (-.10, .33), (-.24, .36), (-.38, .26), (-.36, .06)], 'd': [(0, -.40), (.30, 0), (0, .40), (-.30, 0)]}

    def spade(m, s, x, y):
        q = [flat(rounded([(0, .42, .02), (.36, .02, .10), (.34, -.20, .14), (.14, -.26, .10), (.04, -.12, .02), (-.04, -.12, .02), (-.14, -.26, .10), (-.34, -.20, .14), (-.36, .02, .10)][::-1]), .004, 0, m), flat([(-.02, -.10), (.02, -.10), (.14, -.42), (-.14, -.42)][::-1], .004, 0, m)]
        g = group(q)
        g.location, g.scale = (x, y, .014), (s,) * 3
        return g

    def heart(m, s, x, y):
        h = [(.0, -.38)] + [(.46 * math.sin(t) ** 3 * .86, (.36 * math.cos(t) - .14 * math.cos(2 * t) - .055 * math.cos(3 * t) - .03 * math.cos(4 * t))) for t in np.linspace(math.pi, 0, 30)][1:] + [(-.46 * math.sin(t) ** 3 * .86, (.36 * math.cos(t) - .14 * math.cos(2 * t) - .055 * math.cos(3 * t) - .03 * math.cos(4 * t))) for t in np.linspace(0, math.pi, 30)][1:-1]
        o = flat(h, .004, 0, m)
        o.location, o.scale = (x, y, .014), (s,) * 3
        return o

    def card(t, m, s, spin, x, y, z):
        w, h = 1.06, 1.48
        a = words(t, .30, m, FONT['bold'], .002)
        a.location = (-w / 2 + .15, h / 2 - .18, .012)
        b = [flat(rounded([(-w / 2, -h / 2, .09), (w / 2, -h / 2, .09), (w / 2, h / 2, .09), (-w / 2, h / 2, .09)]), .018, .005, paper()), a, s(m, 1.05, 0, -.06), s(m, .30, -w / 2 + .15, h / 2 - .40)]
        e = stand(b, (x, y, z), 0, 8)
        e.rotation_quaternion = (Matrix.Rotation(math.radians(82), 4, 'X') @ Matrix.Rotation(math.radians(spin), 4, 'Z')).to_quaternion()
        return e
    return R, B, spade, heart, card


@icon('apps/heptane-solitaire', 'apps/kpat', high=14, side=0, at=(.03, 0, .86), wide=2.56)
def _():
    R, B, spade, heart, card = cards()
    card('K', B, spade, 20, -.40, .20, .92)
    card('Q', R, heart, 3, .02, .05, .92)
    card('A', B, spade, -15, .44, -.10, .86)


@icon('apps/heptane-freecell', high=14, side=0, at=(.06, 0, .82), wide=2.62)
def _():
    R, B, spade, heart, card = cards()
    for i, (t, m, s) in enumerate((('A', R, heart), ('A', B, spade), ('A', R, heart), ('K', B, spade))):
        card(t, m, s, 27 - i * 18, -.42 + i * .28, .24 - i * .13, .82 + (.04 if i in (1, 2) else 0))


@icon('apps/heptane-spider', high=16, side=0, at=(.14, 0, .82), wide=2.56)
def _():
    R, B, spade, heart, card = cards()
    card('K', B, spade, 14, -.34, .16, .90)
    card('A', B, spade, -8, .22, 0, .88)
    k = solid(0x15171b, .16, 0, 1)
    q = [ball(.21, (0, -.09, 0), k, 5), ball(.125, (0, .19, .01), k, 5)]
    q[0].scale = (.92, 1.18, .80)
    for n in (1, -1):
        for a, l, f in ((62, .52, .46), (24, .50, .40), (-12, .50, .40), (-48, .60, .52)):
            v = Vector((math.cos(math.radians(a)) * n, math.sin(math.radians(a)), 0))
            q.append(tube([v * .10 + Vector((0, .08, .02)), v * l * .55 + Vector((0, .06, .22)), v * l + Vector((0, .04, .10)), v * (l + f * .45) + Vector((0, -.02, -.10))], .017, k))
        e = ball(.026, (n * .05, .285, .06), solid(0xff3b22, .2, coat=1), 4)
        q.append(e)
    stand(q, (.50, -.42, .60), -14, 12, 1.12)


@icon('apps/heptane-minesweeper', high=16, side=0, at=(0, 0, .80), wide=2.20)
def _():
    k = solid(0x22262b, .22, .5, 1)
    ball(.66, (0, 0, .82), k, 6)
    s = chrome(0xb4bec8, .2)
    for a in ((1, 0, 0), (-1, 0, 0), (0, 0, 1), (0, -1, 0), (.7, 0, .7), (-.7, 0, .7), (.7, 0, -.7), (-.7, 0, -.7), (.5, -.7, .5), (-.5, -.7, .5), (.5, -.7, -.5), (-.5, -.7, -.5), (0, 1, 0)):
        v = Vector(a).normalized()
        o = lathe([(0, .60), (.11, .60), (.10, .72), (.055, .86), (0, .90)], s, 32)
        o.rotation_mode = 'QUATERNION'
        o.rotation_quaternion = v.to_track_quat('Z', 'Y')
        o.location = (0, 0, .82)


@icon('apps/kmahjongg', high=22, side=24, at=(0, 0, .66), wide=2.30)
def _():
    iv, gr = solid(0xfbf6e6, .28, coat=.9), gloss(0x2f8f4a, 1, .25)
    R, G, B = gloss(0xcf2412, .7, .3), gloss(0x1f8a34, .7, .3), gloss(0x1f55b8, .7, .3)

    def tile(face, x, y, z, spin, lean=62):
        b = [slab(.92, 1.24, .34, .09, .045, 8, 0, (0, 0, .10), mat=iv), slab(.92, 1.24, .22, .09, .045, 8, 0, (0, 0, -.16), mat=gr), *face]
        return stand(b, (x, y, z), spin, lean)
    dot = lambda m, x, y, r: [flat(disc(x, y, r), .01, .003, m, holes=(disc(x, y, r * .62)[::-1],)), flat(disc(x, y, r * .36), .01, .003, m)]
    f1 = bits(*[dot(m, x, y, .17) for m, x, y in ((G, -.20, .36), (B, .20, .36), (R, 0, 0), (B, -.20, -.36), (G, .20, -.36))])
    f2 = [slab(.075, .36, .02, .03, .006, 4, 0, (x, y, 0), mat=m) for m, x, y in ((G, -.22, .28), (R, 0, .28), (G, .22, .28), (B, -.22, -.24), (G, 0, -.24), (B, .22, -.24))]
    w = words('\u4e2d', .80, R, None, .006, 0)
    for o in f1 + f2:
        o.location.z = .275
    tile(f1, -.52, .30, .56, 6, 12)
    tile(f2, .50, .08, .56, -8, 14)
    bpy.data.objects.remove(w)


def pen(c=0x123a78):
    a, g, s = gloss(c, 1, .12), chrome(0xe9c46a, .16), chrome(0xe6ebf0, .1)
    b = [lathe([(0, 1.62), (.05, 1.61), (.085, 1.55), (.102, 1.30), (.108, .72)], a, 64), lathe([(.108, .72), (.116, .715), (.116, .665), (.108, .66)], g, 64),
         lathe([(.108, .66), (.104, .40), (.088, .22), (.074, .16)], a, 64), lathe([(.074, .16), (.080, .155), (.080, .13), (.066, .125), (.05, .10), (0, .10)], g, 64)]
    n = flat(rounded([(0, -.16, .006), (.062, .04, .04), (.045, .13), (-.045, .13), (-.062, .04, .04)]), .012, .003, g, holes=(disc(0, .055, .012, n=20)[::-1],))
    n.location.z = .03
    slit = flat(rect(-.0025, -.12, .0025, .05), .004, 0, solid(0x1a1a1a, .6))
    slit.location.z = .037
    clip = tube([(0, 1.50, .10), (0, 1.46, .15), (0, 1.15, .135), (0, .90, .125)], .018, g)
    for o in b:
        o.rotation_euler.x = math.radians(-90)
    return b + [n, slit, clip]


@icon('apps/heptane-wordpad', high=13, side=-13, at=(-.38, 0, .86), wide=2.12)
def _():
    stand(document(1.16, 1.52), (-.86, .16, .02), 4, 14)
    e = group(pen())
    e.rotation_euler = (math.radians(58), math.radians(-38), math.radians(8))
    e.location, e.scale = (-.10, -.52, .36), (.98,) * 3


@inside('places/folder-saved-search', 'mimetypes/application-x-saved-search')
def _():
    stand(lens_(.40, .56), (-.06, -.92, .74), 0, 4)


@icon('apps/heptane-gadgets', high=14, side=0, at=(.13, 0, .86), wide=2.62)
def _():
    stand(clock(.66), (-.30, .22, .98), 6, 6)
    stand(calendar(), (.42, -.26, .02), -10, 8, .62)


@icon('apps/heptane-osk', high=30, side=-14, at=(.08, 0, .52), wide=2.86)
def _():
    e = window_(1.9, 1.25, 'doc')
    e.location, e.scale = (-.08, .50, e.location.z * .9), (.90,) * 3
    group(keyboard(), (.06, -.52, .06), 8, 1.0)


def microphone():
    s, k = chrome(0xdfe5ea, .14), gloss(0x23282e, 1, .2)
    m = solid(0x9aa5b0, .28, 1)
    q = [lathe([(0, .50), (.12, .485), (.22, .42), (.28, .30), (.30, .14), (.30, 0)], m, 72), lathe([(.30, .01), (.325, .0), (.325, -.09), (.30, -.10)], s, 72), lathe([(.30, -.10), (.27, -.24), (.17, -.62), (.15, -.98), (.12, -1.02), (0, -1.02)], k, 72)]
    for i in range(20):
        a = math.pi * i / 20
        q.append(tube([(.303 * math.cos(a) * math.cos(t), .303 * math.sin(a) * math.cos(t), .20 + (.31 if math.sin(t) > 0 else .20) * math.sin(t)) for t in (math.pi * (j / 30) - 0 for j in range(31))], .007, s))
    for z, r in ((.06, .303), (.13, .305), (.20, .303), (.27, .295), (.34, .27), (.41, .225), (.465, .16)):
        q.append(tube([(r * math.cos(a), r * math.sin(a), z) for a in (2 * math.pi * i / 48 for i in range(48))], .008, s, closed=True))
    return q


@icon('apps/heptane-recorder', high=14, side=0, at=(0, 0, .86), wide=2.16)
def _():
    e = group(microphone())
    e.rotation_euler = (math.radians(-10), math.radians(26), 0)
    e.location, e.scale = (-.06, 0, 1.02), (1.12,) * 3
    stand(button((0xff6a4d, 0xb80f08), .30, .14), (.56, -.50, .34), 0, 8)


@icon('apps/heptane-cleanup', high=26, side=17, at=(0, 0, .56), wide=2.80)
def _():
    drive()
    w, g = solid(0xc98b4a, .4, coat=.6), solid(0xf0cf7a, .8)
    q = [tube([(0, 0, .44), (0, 0, 1.30)], .055, w), lathe([(0, .46), (.10, .46), (.15, .36), (.16, .28), (0, .28)], gloss(0xc9281a, 1, .2), 48)]
    for i in range(150):
        a, r = i * 2.39996, .15 * math.sqrt((i + .5) / 150)
        q.append(tube([(r * math.cos(a), r * math.sin(a), .30), (r * 1.55 * math.cos(a), r * 1.35 * math.sin(a), .12), (r * 2.1 * math.cos(a) + .02, r * 1.8 * math.sin(a), -.06)], .010, g))
    e = group(q)
    e.rotation_euler = (math.radians(14), math.radians(30), 0)
    e.location, e.scale = (.34, -.62, .50), (1.05,) * 3


@icon('apps/heptane-narrator', high=13, side=0, at=(0, 0, .88), wide=2.44)
def _():
    monitor()
    g = gloss(0x2a7fe0, 1, .2)
    n = 44
    p = [(.50 * math.cos(a), .36 * math.sin(a)) for a in (math.radians(-118 + 330 * i / n) for i in range(n + 1))] + [(-.42, -.56)]
    b = flat(p, .10, .04, g)
    dots = [flat(rect(-.26, .10 - i * .13, .26 - (i == 2) * .18, .16 - i * .13), .02, .006, white(0xffffff, .5)) for i in range(3)]
    for d in dots:
        d.location.z = .055
    stand([b] + dots, (.62, -.66, .62), 0, 6, .90)


@icon('apps/heptane-welcome', high=13, side=0, at=(0, 0, .88), wide=2.44)
def _():
    monitor()
    stand(star(.44), (.62, -.62, .46), -8, 8)


def main():
    if ARGS[0] == 'names':
        json.dump({n: v[1] for n, v in ICONS.items()}, open(ARGS[1], 'w'))
        return
    out, size, samples, names = ARGS[0], int(ARGS[1]), int(ARGS[2]), ARGS[3:] or list(ICONS)
    for n in names:
        f, _, view = ICONS[n]
        view = dict(view)
        wide = view.pop('wide', 2.3)
        studio(size, samples, dist=10, lens=360 / wide, **view)
        f()
        shoot(f'{out}/{n.replace("/", "_")}.png')
        print('MADE', n, flush=True)


main()
