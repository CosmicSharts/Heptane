import json, os, sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw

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


def shrink(a, n, firm=1):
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
        m = (pale * {16: .62, 20: .60, 24: .56, 32: .46, 40: .36, 48: .30}[n] * firm).clip(0, .95)[..., None]
        rgb = rgb * (1 - m) + np.array([.36, .47, .60]) * m
    return Image.fromarray((np.concatenate([rgb, alpha], -1) * 255 + .5).astype(np.uint8), 'RGBA')


def sheet(n, pad, lines):
    k = 8
    im = Image.new('RGBA', (n * k, n * k))
    d = ImageDraw.Draw(im)
    u = lambda v: round(v * n / 16) * k
    l, t, r, b, c = u(2), u(2 if pad else 1), u(14), u(15), u(4)
    shape = [(l, t), (r, t), (r, b), (l, b)] if pad else [(l, t), (r - c, t), (r, t + c), (r, b), (l, b)]
    d.polygon([(x + (k if x > l else 0), y + (k if y > t else 0)) for x, y in shape], fill=(20, 34, 60, 44))
    d.polygon(shape, fill=(92, 118, 156))
    page = Image.new('RGBA', im.size)
    g = ImageDraw.Draw(page)
    for y in range(t, b):
        f = (y - t) / (b - t)
        g.line([(l, y), (r, y)], fill=tuple(int(p + (q - p) * f) for p, q in zip((255, 255, 255), (206, 226, 246) if pad else (226, 236, 247))))
    m = Image.new('L', im.size)
    i = [(l + k, t + k), (r - k, t + k), (r - k, b - k), (l + k, b - k)] if pad else [(l + k, t + k), (r - c - k // 2, t + k), (r - k, t + c + k // 2), (r - k, b - k), (l + k, b - k)]
    ImageDraw.Draw(m).polygon([(x - (x > l + k), y - (y > t + k)) for x, y in i], fill=255)
    im.paste(page, (0, 0), m)
    if pad:
        for x in range(l + k, r - k, 2 * k):
            d.rectangle((x, t - k, x + k - 1, t + k - 1), fill=(120, 132, 150)), d.rectangle((x, t - k, x + k - 1, t - 1), fill=(178, 188, 204))
    else:
        d.polygon([(r - c, t), (r - c, t + c), (r, t + c)], fill=(92, 118, 156)), d.polygon([(r - c + k, t + 2 * k), (r - c + k, t + c - k), (r - 2 * k, t + c - k)], fill=(232, 240, 250))
    if lines:
        for q, y in enumerate(range(t + (3 if pad else u(4) // k) * k, b - 2 * k, 2 * k)):
            d.rectangle((l + 2 * k, y, r - (2 if pad else (2, 4, 3)[q % 3]) * k - 1 - (0 if pad or y > t + c else c - k), y + k - 1), fill=(120, 164, 214) if pad else (150, 163, 182))
    return im.resize((n, n), Image.BOX)


HAND = {'apps/heptane-notepad': (1, 1), 'mimetypes/text-x-generic': (0, 1), 'mimetypes/unknown': (0, 0)}


ALSO = {
    'devices/media-optical': 'application-x-cd-image application-vnd.efi.iso application-x-iso application-x-raw-disk-image application-x-k3b application-x-cue',
    'mimetypes/text-x-generic': 'text-x-log text-x-readme text-x-changelog text-x-copying text-x-credits text-x-authors text-x-install text-x-nfo text-x-plain text-enriched text-x-ldif text-x-hex text-x-katefilelist application-x-subrip application-x-srt text-x-tex text-x-bibtex text-troff application-x-troff-man text-x-texinfo text-sgml application-postscript application-x-gzpostscript application-epub+zip application-vnd.amazon.ebook application-x-mobipocket-ebook',
    'mimetypes/text-x-script': 'text-x-c++hdr text-x-c++src text-x-chdr text-x-csrc text-x-csharp text-csharp text-x-java text-x-java-source text-x-javascript application-x-javascript application-x-perl application-x-php application-x-ruby application-x-awk application-x-m4 application-x-executable-script text-css text-x-cmake text-x-makefile text-x-patch text-x-pascal text-x-haskell text-x-qml text-x-sql text-x-tcl text-x-po text-x-rpm-spec text-x-adasrc text-x-objchdr text-x-objcsrc text-x-dtd text-x-opml text-x-opml+xml text-rdf text-rdf+xml text-mathml application-xsd application-xslt+xml application-atom+xml application-rss+xml application-x-designer application-x-python-bytecode application-x-object application-x-java application-x-kcsrc application-sql text-x-sql',
    'mimetypes/application-zip': 'application-gzip application-x-gzip application-x-bzip application-x-bzip-compressed-tar application-x-xz-compressed-tar application-x-lzma-compressed-tar application-x-xz-pkg application-x-compress application-x-tarz application-x-cpio application-x-archive application-x-ar application-x-arc application-x-arj application-x-ace application-x-lha application-x-lzop application-x-tzo application-x-zoo application-x-jar application-x-java-archive application-x-pak',
    'mimetypes/x-office-document': 'application-msword-template application-vnd.oasis.opendocument.text-master application-vnd.oasis.opendocument.text-template application-vnd.oasis.opendocument.web.template application-vnd.sun.xml.writer application-vnd.sun.xml.writer.global application-vnd.sun.xml.writer.template application-vnd.wordperfect application-x-abiword application-x-kword application-x-mswrite application-sxw libreoffice-text libreoffice-text-template libreoffice-oasis-text libreoffice-oasis-text-template libreoffice-oasis-web-template',
    'mimetypes/x-office-spreadsheet': 'application-vnd.oasis.opendocument.spreadsheet-template application-vnd.sun.xml.calc application-vnd.sun.xml.calc.template application-x-gnumeric application-x-quattropro libreoffice-spreadsheet libreoffice-spreadsheet-template libreoffice-oasis-spreadsheet libreoffice-oasis-spreadsheet-template',
    'mimetypes/x-office-presentation': 'application-vnd.oasis.opendocument.presentation-template application-vnd.sun.xml.impress application-vnd.sun.xml.impress.template libreoffice-presentation libreoffice-presentation-template libreoffice-oasis-presentation libreoffice-oasis-presentation-template',
    'mimetypes/image-x-generic': 'image-svg+xml-compressed image-jpeg2000 image-vnd.adobe.photoshop image-x-adobe-dng image-x-compressed-xcf image-x-emf image-x-eps image-x-krita application-x-krita image-x-portable-bitmap image-x-psd image-x-tga image-x-win-bitmap image-x-win-bmp image-x-wmf image-x-xcf image-x-xfig application-x-wmf application-illustrator application-vnd.oasis.opendocument.graphics application-vnd.oasis.opendocument.image application-vnd.sun.xml.draw libreoffice-drawing libreoffice-oasis-drawing x-office-drawing',
    'mimetypes/audio-x-generic': 'audio-ac3 audio-midi audio-mp2 audio-mp3 audio-mp4 audio-x-adpcm audio-x-aiff audio-x-flac audio-x-flac+ogg audio-x-monkey audio-x-mp2 audio-x-mpeg audio-x-speex+ogg application-ogg application-x-cda',
    'mimetypes/video-x-generic': 'video-x-flv video-x-ms-wmp video-x-ms-wmv video-x-msvideo video-x-ogm+ogg video-x-theor+ogg video-x-wmv video-x-anim video-x-flic video-x-mng video-vivo video-vnd.rn-realvideo application-vnd.rn-realmedia application-x-flash-video application-x-shockwave-flash',
    'mimetypes/font-x-generic': 'application-x-font-afm application-x-font-bdf application-x-font-otf application-x-font-pcf application-x-font-snf application-x-font-type1 fonts-package',
    'mimetypes/unknown': 'application-x-trash application-x-zerosize encrypted application-pgp application-pgp-encrypted application-pgp-keys application-pgp-signature application-x-pem-key application-pkcs7-mime application-pkcs7-signature application-x-sqlite2 application-x-sqlite3 application-vnd.sqlite3 application-x-bittorrent',
}


def masters(src, out):
    out.mkdir(parents=True, exist_ok=True)
    for f in sorted(Path(src).glob('*.png')):
        shrink(tidy(Image.open(f)), 256).save(out / f.name, optimize=True)


def theme(src, out, small):
    names = json.loads((src / 'names.json').read_text())
    for first, more in ALSO.items():
        if first not in names:
            print('no', first)
        else:
            names[first] += ['mimetypes/' + m for m in more.split() if 'mimetypes/' + m not in names[first]]
    for first, every in names.items():
        f = src / (first.replace('/', '_') + '.png')
        if not f.exists():
            continue
        a = np.asarray(Image.open(f)).astype(np.float32) / 255
        for n in SIZES:
            hand = n < 25 and first in HAND
            if not hand and n < small.get(first, small['*']):
                continue
            home = out / str(n) / f'{first}.png'
            home.parent.mkdir(parents=True, exist_ok=True)
            home.unlink(missing_ok=True)
            (sheet(n, *HAND[first]) if hand else shrink(a, n, 1.4 if first.startswith("mimetypes") and n < 32 else 1)).save(home, optimize=True)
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
