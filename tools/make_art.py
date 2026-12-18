"""Draws the port's own pictures: the launcher background, the launcher logo, the exe icon and the Android icons.

Everything is drawn from code; no picture of the original game is used (not cut out, recoloured, enlarged or traced), so the
result may go into the repository and the releases. It only resembles the game's mood: two flat-shaded, low-polygon fighters
facing each other in a lit ring at night. The logo is the port's own wordmark (OPEN FIGHTER TURBO) in a system font, the same
design as the Android icon of the repository.

usage: py -I tools/make_art.py [out folder, default: art/ in the repository]
writes <out>/launcher_scene.bmp, <out>/launcher_logo.bmp, <out>/fxfighter.ico, <out>/icon.png and
<out>/android/res/mipmap-*/ic_launcher*.png (+ the adaptive icon), which android/build.py lays over android/app/res.
The exe gets the icon through CMake (FX_ICON, default art/fxfighter.ico); the launchers read data/launcher_*.bmp next to the game. Needs Pillow and the Windows fonts (Segoe UI / Arial).
The same run gives the same pictures."""
import math
import os
import random
import sys
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'art')
FONTS = os.path.join(os.environ.get('WINDIR', 'C:/Windows'), 'Fonts')

ORANGE = (255, 154, 46)
BLUE = (70, 170, 255)


def font(size, names=('seguibl.ttf', 'ariblk.ttf', 'arialbd.ttf')):
    for n in names:
        p = os.path.join(FONTS, n)
        if os.path.exists(p):
            return ImageFont.truetype(p, size)
    return ImageFont.load_default()


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))


def vgrad(w, h, stops):
    im = Image.new('RGB', (w, h))
    d = ImageDraw.Draw(im)
    for y in range(h):
        t = y / max(1, h - 1)
        c = stops[-1][1]
        for i in range(len(stops) - 1):
            if stops[i][0] <= t <= stops[i + 1][0]:
                c = lerp(stops[i][1], stops[i + 1][1], (t - stops[i][0]) / max(1e-6, stops[i + 1][0] - stops[i][0]))
                break
        d.line((0, y, w, y), fill=c)
    return im


def glow(size, box, colour, blur):
    im = Image.new('RGB', size)
    ImageDraw.Draw(im).ellipse(box, fill=colour)
    return im.filter(ImageFilter.GaussianBlur(blur))


# ---------------------------------------------------------------- a low-polygon fighter (own design)
def shade(c, k):
    return tuple(max(0, min(255, int(v * k))) for v in c)


def limb(d, a, b, wa, wb, col, light):
    """a tapered limb from a to b, two flat faces: the lit one and the dark one (light = direction of the light, -1 left / 1 right)"""
    ax, ay = a
    bx, by = b
    dx, dy = bx - ax, by - ay
    n = math.hypot(dx, dy) or 1
    nx, ny = -dy / n, dx / n
    left = [(ax + nx * wa, ay + ny * wa), (bx + nx * wb, by + ny * wb), (bx, by), (ax, ay)]
    right = [(ax, ay), (bx, by), (bx - nx * wb, by - ny * wb), (ax - nx * wa, ay - ny * wa)]
    lit = (nx * light) > 0
    d.polygon(left, fill=shade(col, 1.15 if lit else 0.62))
    d.polygon(right, fill=shade(col, 0.62 if lit else 1.15))
    for p, w in ((a, wa), (b, wb)):                     # a faceted joint
        pts = [(p[0] + math.cos(i * math.tau / 6) * w, p[1] + math.sin(i * math.tau / 6) * w) for i in range(6)]
        d.polygon(pts, fill=shade(col, 0.85))


def fighter(d, joints, skin, suit, belt, light, s):
    j = joints
    # the far arm and leg first, darker
    limb(d, j['hip'], j['knee2'], 15 * s, 11 * s, shade(suit, 0.7), light)
    limb(d, j['knee2'], j['foot2'], 11 * s, 8 * s, shade(suit, 0.7), light)
    limb(d, j['sh2'], j['el2'], 10 * s, 8 * s, shade(skin, 0.7), light)
    limb(d, j['el2'], j['ha2'], 8 * s, 9 * s, shade(skin, 0.7), light)
    # the body: chest and belly as facets
    hx, hy = j['hip']
    nx_, ny_ = j['neck']
    w1, w2 = 30 * s, 20 * s
    chest = [(nx_ - w1, ny_ + 6 * s), (nx_ + w1, ny_ + 6 * s), (hx + w2, hy - 8 * s), (hx - w2, hy - 8 * s)]
    mid = ((nx_ + hx) / 2, (ny_ + hy) / 2)
    d.polygon([chest[0], chest[1], mid], fill=shade(skin, 1.1))
    d.polygon([chest[1], chest[2], mid], fill=shade(skin, 0.8 if light < 0 else 1.0))
    d.polygon([chest[2], chest[3], mid], fill=shade(skin, 0.7))
    d.polygon([chest[3], chest[0], mid], fill=shade(skin, 1.0 if light < 0 else 0.8))
    d.polygon([(hx - w2 - 2 * s, hy - 12 * s), (hx + w2 + 2 * s, hy - 12 * s), (hx + w2 + 4 * s, hy + 4 * s), (hx - w2 - 4 * s, hy + 4 * s)], fill=belt)
    # the near leg and arm
    limb(d, j['hip'], j['knee'], 16 * s, 12 * s, suit, light)
    limb(d, j['knee'], j['foot'], 12 * s, 8 * s, suit, light)
    fx, fy = j['foot']
    d.polygon([(fx - 8 * s, fy - 4 * s), (fx + 14 * s * (1 if j['foot'][0] > j['knee'][0] else -1), fy + 2 * s), (fx - 6 * s, fy + 6 * s)], fill=shade(suit, 0.5))
    limb(d, j['sh'], j['el'], 11 * s, 9 * s, skin, light)
    limb(d, j['el'], j['ha'], 9 * s, 10 * s, skin, light)
    # the head: a faceted octagon with a darker jaw
    cx, cy = j['head']
    r = 17 * s
    pts = [(cx + math.cos(i * math.tau / 8 + 0.39) * r, cy + math.sin(i * math.tau / 8 + 0.39) * r * 1.15) for i in range(8)]
    for i in range(8):
        k = 0.65 + 0.5 * (0.5 + 0.5 * math.cos(i * math.tau / 8 + 0.39 - (0 if light > 0 else math.pi)))
        d.polygon([(cx, cy), pts[i], pts[(i + 1) % 8]], fill=shade(skin, k))
    d.polygon([pts[0], pts[1], pts[2], pts[3]], fill=shade(belt, 0.9))       # hair band / mask


def pose(base, flip, s, kind):
    """joints of a fighting stance, base = point between the feet on the floor"""
    bx, by = base
    f = -1 if flip else 1
    if kind == 'guard':
        rel = dict(foot=(40, 0), knee=(30, -70), hip=(0, -140), foot2=(-50, 0), knee2=(-40, -68), neck=(8, -255), head=(14, -290),
                   sh=(22, -245), el=(62, -205), ha=(70, -255), sh2=(-14, -245), el2=(30, -200), ha2=(40, -240))
    else:                                               # a high kick
        rel = dict(foot=(150, -205), knee=(70, -150), hip=(-6, -138), foot2=(-40, 0), knee2=(-28, -70), neck=(-40, -245),
                   head=(-48, -280), sh=(-22, -236), el=(10, -205), ha=(-6, -250), sh2=(-58, -236), el2=(-96, -205), ha2=(-120, -230))
    return {k: (bx + f * x * s, by + y * s) for k, (x, y) in rel.items()}


# ---------------------------------------------------------------- the launcher background
def scene(W=1600, H=1000):
    rnd = random.Random(1995)
    im = vgrad(W, H, [(0, (6, 8, 22)), (0.45, (18, 24, 58)), (0.62, (44, 40, 90)), (1, (10, 10, 24))])
    d = ImageDraw.Draw(im)
    for i in range(220):                                # stars
        x, y = rnd.random() * W, rnd.random() * H * 0.45
        b = rnd.randint(90, 220)
        d.point((x, y), fill=(b, b, min(255, b + 35)))
    horizon = int(H * 0.6)
    # far away: a skyline of flat-shaded blocks with a few lit windows
    x = 0
    while x < W:
        bw = rnd.randint(40, 110)
        bh = rnd.randint(40, 190)
        c = rnd.randint(18, 34)
        d.rectangle((x, horizon - bh, x + bw, horizon), fill=(c, c + 4, c + 18))
        d.polygon([(x + bw, horizon - bh), (x + bw + 12, horizon - bh + 8), (x + bw + 12, horizon), (x + bw, horizon)], fill=(c - 8, c - 6, c + 6))
        for k in range(rnd.randint(0, 9)):
            wx, wy = x + rnd.randint(4, bw - 8), horizon - rnd.randint(8, bh - 4)
            d.rectangle((wx, wy, wx + 3, wy + 4), fill=rnd.choice([(255, 200, 120), (150, 200, 255), (255, 240, 200)]))
        x += bw + rnd.randint(0, 14)
    # two spotlight beams from above
    beams = Image.new('RGB', im.size)
    bd = ImageDraw.Draw(beams)
    for sx, tx, col in ((W * 0.18, W * 0.42, (90, 60, 30)), (W * 0.84, W * 0.6, (30, 60, 100))):
        bd.polygon([(sx - 20, 0), (sx + 20, 0), (tx + 260, H * 0.82), (tx - 260, H * 0.82)], fill=col)
    im = ImageChops.add(im, beams.filter(ImageFilter.GaussianBlur(40)))
    d = ImageDraw.Draw(im)
    # the ring: a perspective floor of square tiles inside an ellipse, with a glowing edge
    cx, cy, rx, ry = W * 0.52, H * 0.79, W * 0.56, H * 0.17
    floor = Image.new('RGB', im.size, (0, 0, 0))
    fd = ImageDraw.Draw(floor)
    vp = (cx, cy - ry * 3.2)                            # the vanishing point
    rows = [cy - ry + (2 * ry) * (t / 10) ** 1.4 for t in range(11)]
    cols = [cx + (i - 10) * rx / 5 for i in range(21)]
    for r in range(10):
        for c in range(20):
            def at(xb, y):
                k = (y - vp[1]) / (cy + ry - vp[1])
                return vp[0] + (xb - vp[0]) * k, y
            p = [at(cols[c], rows[r]), at(cols[c + 1], rows[r]), at(cols[c + 1], rows[r + 1]), at(cols[c], rows[r + 1])]
            light = 1 - abs(c - 10) / 12
            base = (52, 46, 70) if (r + c) % 2 else (34, 30, 52)
            fd.polygon(p, fill=shade(base, 0.6 + 0.6 * light))
    mask = Image.new('L', im.size, 0)
    ImageDraw.Draw(mask).ellipse((cx - rx, cy - ry, cx + rx, cy + ry), fill=255)
    im.paste(floor, (0, 0), mask)
    ring = Image.new('RGB', im.size)
    ImageDraw.Draw(ring).ellipse((cx - rx, cy - ry, cx + rx, cy + ry), outline=ORANGE, width=6)
    im = ImageChops.add(im, ring.filter(ImageFilter.GaussianBlur(10)))
    im = ImageChops.add(im, ring)
    im = ImageChops.add(im, glow(im.size, (cx - rx * 0.6, cy - ry * 0.5, cx + rx * 0.6, cy + ry * 0.5), (60, 40, 20), 60))
    # the fighters, drawn at 2x and shrunk for smooth edges, with soft shadows on the floor
    S = 2
    layer = Image.new('RGBA', (W * S, H * S), (0, 0, 0, 0))
    ld = ImageDraw.Draw(layer)
    s = 1.55 * S
    a = (W * 0.36 * S, H * 0.82 * S)
    b = (W * 0.7 * S, H * 0.82 * S)
    sh = Image.new('RGBA', layer.size, (0, 0, 0, 0))
    sd = ImageDraw.Draw(sh)
    for p in (a, b):
        sd.ellipse((p[0] - 150 * S, p[1] - 22 * S, p[0] + 150 * S, p[1] + 22 * S), fill=(0, 0, 0, 150))
    layer = Image.alpha_composite(layer, sh.filter(ImageFilter.GaussianBlur(14 * S)))
    ld = ImageDraw.Draw(layer)
    fighter(ld, pose(a, False, s, 'kick'), (226, 150, 100), (200, 50, 40), (30, 30, 36), 1, s)
    fighter(ld, pose(b, True, s, 'guard'), (180, 120, 86), (40, 90, 190), (240, 210, 60), -1, s)
    im = Image.alpha_composite(im.convert('RGBA'), layer.resize((W, H), Image.LANCZOS))
    # a hit spark where the kick lands
    hx, hy = pose(a, False, 1.55, 'kick')['foot']
    sp = Image.new('RGB', (W, H))
    spd = ImageDraw.Draw(sp)
    for i in range(12):
        ang = i * math.tau / 12 + 0.2
        L = 70 if i % 2 else 38
        spd.polygon([(hx + 8, hy), (hx + math.cos(ang) * L + 8, hy + math.sin(ang) * L), (hx + math.cos(ang + 0.2) * 12 + 8, hy + math.sin(ang + 0.2) * 12)],
                    fill=(255, 220, 140))
    im = ImageChops.add(im.convert('RGB'), sp.filter(ImageFilter.GaussianBlur(3)))
    im = ImageChops.add(im, sp)
    return im


# ---------------------------------------------------------------- the wordmark: OPEN over FIGHTER over TURBO; the icon has OF over TURBO
def wordmark(w, fx_size, turbo_size, sub=None, top='FX', bottom='TURBO'):
    S = 3
    im = Image.new('RGBA', (w * S, int((fx_size + turbo_size + (turbo_size * 0.6 if sub else 0)) * 1.25) * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    f1, f2 = font(fx_size * S, ('seguibli.ttf', 'seguibl.ttf', 'ariblk.ttf')), font(turbo_size * S, ('seguibli.ttf', 'seguibl.ttf', 'ariblk.ttf'))
    def centred(text, f, y, fill, depth, depth_col):
        bx = d.textbbox((0, 0), text, font=f)
        x = (im.width - (bx[2] - bx[0])) / 2 - bx[0]
        for k in range(depth, 0, -1):                   # the extruded side
            d.text((x + k, y + k - bx[1]), text, font=f, fill=depth_col)
        d.text((x, y - bx[1]), text, font=f, fill=fill)
        return bx[3] - bx[1]
    y = 0
    y += centred(top, f1, y, ORANGE, int(fx_size * 0.08) * S, (120, 50, 10)) + int(fx_size * 0.12) * S
    y += centred(bottom, f2, y, BLUE, int(turbo_size * 0.08) * S, (14, 40, 100)) + int(turbo_size * 0.3) * S
    if sub:
        centred(sub, font(int(turbo_size * 0.42) * S, ('segoeuib.ttf', 'arialbd.ttf')), y, (200, 205, 220), 0, None)
    box = im.getbbox()
    return im.crop(box).resize(((box[2] - box[0]) // S, (box[3] - box[1]) // S), Image.LANCZOS)


def logo():
    """on black: the launchers treat dark pixels as transparent"""
    mark = wordmark(620, 130, 92, 'TURBO', 'OPEN', 'FIGHTER')
    im = Image.new('RGB', (mark.width + 40, mark.height + 40), (0, 0, 0))
    im.paste(mark, (20, 20), mark)
    return im


# ---------------------------------------------------------------- the icon
def icon(size=512):
    S = size * 2
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    tile = vgrad(S, S, [(0, (26, 44, 110)), (1, (8, 14, 42))]).convert('RGBA')
    mask = Image.new('L', (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, S - 1, S - 1), radius=S // 5, fill=255)
    im.paste(tile, (0, 0), mask)
    d.rounded_rectangle((S * 0.015, S * 0.015, S * 0.985, S * 0.985), radius=S // 5, outline=(70, 110, 200), width=max(2, S // 90))
    mark = wordmark(S, int(S * 0.42), int(S * 0.2), None, 'OF')
    k = min(S * 0.8 / mark.width, S * 0.78 / mark.height)
    mark = mark.resize((int(mark.width * k), int(mark.height * k)), Image.LANCZOS)
    im.alpha_composite(mark, ((S - mark.width) // 2, (S - mark.height) // 2))
    return im.resize((size, size), Image.LANCZOS)


def foreground(size):
    """the adaptive icon's front layer: the wordmark inside the middle 66/108, the rest transparent"""
    im = Image.new('RGBA', (size, size), (0, 0, 0, 0))
    mark = wordmark(size * 2, int(size * 0.5), int(size * 0.24), None, 'OF')
    k = min(size * 0.56 / mark.width, size * 0.5 / mark.height)
    mark = mark.resize((int(mark.width * k), int(mark.height * k)), Image.LANCZOS)
    im.alpha_composite(mark, ((size - mark.width) // 2, (size - mark.height) // 2))
    return im


def main():
    os.makedirs(OUT, exist_ok=True)
    scene().resize((1280, 800), Image.LANCZOS).save(os.path.join(OUT, 'launcher_scene.bmp'), 'BMP')
    logo().save(os.path.join(OUT, 'launcher_logo.bmp'), 'BMP')
    ic = icon(512)
    ic.save(os.path.join(OUT, 'icon.png'))
    ic.save(os.path.join(OUT, 'fxfighter.ico'), sizes=[(16, 16), (20, 20), (24, 24), (32, 32), (40, 40), (48, 48), (64, 64), (128, 128), (256, 256)])
    res = os.path.join(OUT, 'android', 'res')
    for name, s in (('mdpi', 48), ('hdpi', 72), ('xhdpi', 96), ('xxhdpi', 144), ('xxxhdpi', 192)):
        dd = os.path.join(res, 'mipmap-' + name)
        os.makedirs(dd, exist_ok=True)
        icon(s).save(os.path.join(dd, 'ic_launcher.png'))
        foreground(s * 108 // 48).save(os.path.join(dd, 'ic_launcher_foreground.png'))
    a = os.path.join(res, 'mipmap-anydpi-v26')
    os.makedirs(a, exist_ok=True)
    with open(os.path.join(a, 'ic_launcher.xml'), 'w', newline='\n') as f:
        f.write('<?xml version="1.0" encoding="utf-8"?>\n<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">\n'
                '    <background android:drawable="@color/ic_launcher_background"/>\n    <foreground android:drawable="@mipmap/ic_launcher_foreground"/>\n'
                '</adaptive-icon>\n')
    v = os.path.join(res, 'values')
    os.makedirs(v, exist_ok=True)
    with open(os.path.join(v, 'ic_launcher_colors.xml'), 'w', newline='\n') as f:
        f.write('<?xml version="1.0" encoding="utf-8"?>\n<resources>\n    <color name="ic_launcher_background">#121E50</color>\n</resources>\n')
    print('written:', OUT)


main()
