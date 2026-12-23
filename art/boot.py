import sys, os, math, subprocess, zipfile
import numpy as np
from PIL import Image, ImageFilter
exec(open(os.path.join(os.path.dirname(__file__), 'icons.py')).read().rsplit('\nmain()\n', 1)[0])

share = OUT + '/usr/share'
theme = share + '/plymouth/themes/heptane'
S = 200


def draw(body, w, h, out, scale=1):
    d = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}"><defs>{"".join(defs)}</defs>{body}</svg>'
    subprocess.run(['rsvg-convert', '-w', str(w * scale), '-h', str(h * scale), '-o', out], input=d.encode(), check=True)
    return Image.open(out)


def splash():
    os.makedirs(theme, exist_ok=True)
    pic = np.asarray(draw(mark(S / 2, S / 2, 52), S, S, '/tmp/mark.png').convert('RGBA'), float) / 255
    flat = pic[..., :3] * pic[..., 3:]
    halo = np.asarray(Image.fromarray((flat * 255).astype('uint8')).filter(ImageFilter.GaussianBlur(11)), float) / 255
    y, x = np.mgrid[0:S, 0:S]
    lights = [((1, .30, .12), -90), ((.46, .86, .10), 0), ((1, .74, .08), 90), ((.12, .52, 1), 180)]
    smooth = lambda t: max(0, min(1, t)) ** 2 * (3 - 2 * max(0, min(1, t)))
    for i in range(96):
        a = np.zeros((S, S, 3))
        done = smooth((i - 42) / 14)
        for c, end in lights:
            for j in range(14):
                t = i / 50 - j * .014
                if t < 0:
                    continue
                e = 1 - (1 - min(1, t)) ** 2.4
                r = 27 + 66 * (1 - e)
                q = math.radians(end + 300 * (1 - e))
                size = (5 + 5 * e) * (1 - .05 * j)
                k = np.exp(-((x - S / 2 - r * math.cos(q)) ** 2 + (y - S / 2 - r * math.sin(q)) ** 2) / (2 * size * size)) * min(1, t * 6) * (1 if j == 0 else .16 * (1 - j / 14))
                a += k[..., None] * np.array(c) + (k ** 5)[..., None] * (.55 if j == 0 else 0)
        beat = .5 - .5 * math.cos(2 * math.pi * max(0, i - 56) / 40)
        a = a * (1 - done) + (flat * (.92 + .08 * beat) + halo * (.75 + .85 * beat)) * done
        Image.fromarray((np.clip(a, 0, 1) * 255).astype('uint8')).save(f'{theme}/f{i}.png', optimize=True)
    def label(t, s, o):
        i = draw(f'<text x="150" y="26" text-anchor="middle" font-family="Selawik" font-size="{s}" fill="#ffffff">{t}</text>', 300, 38, f'{theme}/{o}.png')
        a, _, b, _ = i.getbbox()
        i.crop((a, 0, b, 38)).save(f'{theme}/{o}.png')
    label('Starting Heptane', 21, 'starting'), label('Shutting down...', 20, 'shutdown'), label('Restarting...', 20, 'restart')
    for k in range(18):
        arc = ''.join(path(f'M{12 + 8 * math.cos(a):.2f},{12 + 8 * math.sin(a):.2f} A8,8 0 0 1 {12 + 8 * math.cos(b):.2f},{12 + 8 * math.sin(b):.2f}', 'none', '#ffffff', 3, opacity=f'{(n / 23) ** 1.5:.2f}') for n in range(24) for a, b in [((n + k * 4 / 3) * math.pi / 12, (n + 1.15 + k * 4 / 3) * math.pi / 12)])
        draw(arc, 24, 24, f'{theme}/r{k}.png')
    Image.open(share + '/heptane/logon.jpg').convert('RGB').resize((960, 600), Image.LANCZOS).save(theme + '/logon.png', optimize=True)


W = 'xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main"'
X = 'xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"'
P = 'xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main" xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships" xmlns:p="http://schemas.openxmlformats.org/presentationml/2006/main"'
REL = 'http://schemas.openxmlformats.org/officeDocument/2006/relationships/'
CT = 'application/vnd.openxmlformats-officedocument.'


def pack(name, parts, kinds, main):
    rels = lambda l: '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">' + ''.join(f'<Relationship Id="rId{i + 1}" Type="{REL}{t}" Target="{u}"/>' for i, (t, u) in enumerate(l)) + '</Relationships>'
    with zipfile.ZipFile(f'{share}/heptane/new/{name}', 'w', zipfile.ZIP_DEFLATED) as z:
        put = lambda p, s: z.writestr(zipfile.ZipInfo(p, (2026, 1, 1, 0, 0, 0)), '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\n' + s, zipfile.ZIP_DEFLATED)
        put('[Content_Types].xml', '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="xml" ContentType="application/xml"/>' + ''.join(f'<Override PartName="/{p}" ContentType="{CT}{t}+xml"/>' for p, t in kinds) + '</Types>')
        put('_rels/.rels', rels([('officeDocument', main)]))
        for p, s in parts.items():
            put(p, rels(s) if isinstance(s, list) else s)


def templates():
    d = share + '/heptane/new'
    os.makedirs(d, exist_ok=True)
    pack('WordCraft Document.docx', {'word/document.xml': f'<w:document {W}><w:body><w:p/><w:sectPr><w:pgSz w:w="12240" w:h="15840"/><w:pgMar w:top="1440" w:right="1440" w:bottom="1440" w:left="1440" w:header="720" w:footer="720" w:gutter="0"/></w:sectPr></w:body></w:document>',
         'word/styles.xml': f'<w:styles {W}><w:docDefaults><w:rPrDefault><w:rPr><w:rFonts w:ascii="Calibri" w:hAnsi="Calibri" w:cs="Calibri"/><w:sz w:val="22"/></w:rPr></w:rPrDefault><w:pPrDefault><w:pPr><w:spacing w:after="200" w:line="276" w:lineRule="auto"/></w:pPr></w:pPrDefault></w:docDefaults><w:style w:type="paragraph" w:default="1" w:styleId="Normal"><w:name w:val="Normal"/></w:style></w:styles>',
         'word/_rels/document.xml.rels': [('styles', 'styles.xml')]}, [('word/document.xml', 'wordprocessingml.document.main'), ('word/styles.xml', 'wordprocessingml.styles')], 'word/document.xml')
    pack('GridCraft Worksheet.xlsx', {'xl/workbook.xml': f'<workbook {X} xmlns:r="{REL[:-1]}"><sheets>' + ''.join(f'<sheet name="Sheet{i}" sheetId="{i}" r:id="rId{i}"/>' for i in (1, 2, 3)) + '</sheets></workbook>',
         **{f'xl/worksheets/sheet{i}.xml': f'<worksheet {X}><sheetData/></worksheet>' for i in (1, 2, 3)},
         'xl/styles.xml': f'<styleSheet {X}><fonts count="1"><font><sz val="11"/><name val="Calibri"/></font></fonts><fills count="2"><fill><patternFill patternType="none"/></fill><fill><patternFill patternType="gray125"/></fill></fills><borders count="1"><border><left/><right/><top/><bottom/><diagonal/></border></borders><cellStyleXfs count="1"><xf/></cellStyleXfs><cellXfs count="1"><xf xfId="0"/></cellXfs><cellStyles count="1"><cellStyle name="Normal" xfId="0" builtinId="0"/></cellStyles></styleSheet>',
         'xl/_rels/workbook.xml.rels': [('worksheet', f'worksheets/sheet{i}.xml') for i in (1, 2, 3)] + [('styles', 'styles.xml')]},
         [('xl/workbook.xml', 'spreadsheetml.sheet.main'), ('xl/styles.xml', 'spreadsheetml.styles')] + [(f'xl/worksheets/sheet{i}.xml', 'spreadsheetml.worksheet') for i in (1, 2, 3)], 'xl/workbook.xml')
    tree = lambda s='': f'<p:cSld><p:spTree><p:nvGrpSpPr><p:cNvPr id="1" name=""/><p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr><p:grpSpPr/>{s}</p:spTree></p:cSld>'
    hole = lambda i, n, t, y, h: f'<p:sp><p:nvSpPr><p:cNvPr id="{i}" name="{n}"/><p:cNvSpPr/><p:nvPr><p:ph type="{t}"/></p:nvPr></p:nvSpPr><p:spPr><a:xfrm><a:off x="685800" y="{y}"/><a:ext cx="7772400" cy="{h}"/></a:xfrm></p:spPr><p:txBody><a:bodyPr anchor="ctr"/><a:p><a:pPr algn="ctr"/><a:endParaRPr lang="en-US"/></a:p></p:txBody></p:sp>'
    body = hole(2, 'Title', 'ctrTitle', 2130425, 1470025) + hole(3, 'Subtitle', 'subTitle', 3886200, 1752600)
    fill = '<a:solidFill><a:schemeClr val="phClr"/></a:solidFill>'
    pack('DeckCraft Presentation.pptx', {'ppt/presentation.xml': f'<p:presentation {P}><p:sldMasterIdLst><p:sldMasterId id="2147483648" r:id="rId1"/></p:sldMasterIdLst><p:sldIdLst><p:sldId id="256" r:id="rId2"/></p:sldIdLst><p:sldSz cx="9144000" cy="6858000" type="screen4x3"/><p:notesSz cx="6858000" cy="9144000"/></p:presentation>',
         'ppt/slides/slide1.xml': f'<p:sld {P}>{tree(body)}</p:sld>', 'ppt/slideLayouts/slideLayout1.xml': f'<p:sldLayout {P} type="title">{tree(body)}</p:sldLayout>',
         'ppt/slideMasters/slideMaster1.xml': f'<p:sldMaster {P}>{tree(hole(2, "Title", "title", 274638, 1143000) + hole(3, "Text", "body", 1600200, 4525963))}<p:clrMap bg1="lt1" tx1="dk1" bg2="lt2" tx2="dk2" accent1="accent1" accent2="accent2" accent3="accent3" accent4="accent4" accent5="accent5" accent6="accent6" hlink="hlink" folHlink="folHlink"/><p:sldLayoutIdLst><p:sldLayoutId id="2147483649" r:id="rId1"/></p:sldLayoutIdLst></p:sldMaster>',
         'ppt/theme/theme1.xml': '<a:theme xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main" name="Office"><a:themeElements><a:clrScheme name="Office">' + ''.join(f'<a:{n}><a:srgbClr val="{c}"/></a:{n}>' for n, c in zip('dk1 lt1 dk2 lt2 accent1 accent2 accent3 accent4 accent5 accent6 hlink folHlink'.split(), '000000 FFFFFF 1F497D EEECE1 4F81BD C0504D 9BBB59 8064A2 4BACC6 F79646 0000FF 800080'.split())) + '</a:clrScheme><a:fontScheme name="Office"><a:majorFont><a:latin typeface="Calibri"/><a:ea typeface=""/><a:cs typeface=""/></a:majorFont><a:minorFont><a:latin typeface="Calibri"/><a:ea typeface=""/><a:cs typeface=""/></a:minorFont></a:fontScheme><a:fmtScheme name="Office"><a:fillStyleLst>' + fill * 3 + '</a:fillStyleLst><a:lnStyleLst>' + f'<a:ln w="9525">{fill}</a:ln>' * 3 + '</a:lnStyleLst><a:effectStyleLst>' + '<a:effectStyle><a:effectLst/></a:effectStyle>' * 3 + '</a:effectStyleLst><a:bgFillStyleLst>' + fill * 3 + '</a:bgFillStyleLst></a:fmtScheme></a:themeElements></a:theme>',
         'ppt/_rels/presentation.xml.rels': [('slideMaster', 'slideMasters/slideMaster1.xml'), ('slide', 'slides/slide1.xml'), ('theme', 'theme/theme1.xml')], 'ppt/slides/_rels/slide1.xml.rels': [('slideLayout', '../slideLayouts/slideLayout1.xml')],
         'ppt/slideLayouts/_rels/slideLayout1.xml.rels': [('slideMaster', '../slideMasters/slideMaster1.xml')], 'ppt/slideMasters/_rels/slideMaster1.xml.rels': [('slideLayout', '../slideLayouts/slideLayout1.xml'), ('theme', '../theme/theme1.xml')]},
         [('ppt/presentation.xml', 'presentationml.presentation.main'), ('ppt/slides/slide1.xml', 'presentationml.slide'), ('ppt/slideLayouts/slideLayout1.xml', 'presentationml.slideLayout'), ('ppt/slideMasters/slideMaster1.xml', 'presentationml.slideMaster'), ('ppt/theme/theme1.xml', 'theme')], 'ppt/presentation.xml')
    open(d + '/Text Document.txt', 'w').close()
    open(d + '/Rich Text Document.rtf', 'w').write('{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0 Calibri;}}\\f0\\fs22\\par}\n')
    zipfile.ZipFile(d + '/Compressed (zipped) Folder.zip', 'w').close()
    Image.new('RGB', (640, 480), 'white').save(d + '/Bitmap Image.bmp')


splash(), templates()
