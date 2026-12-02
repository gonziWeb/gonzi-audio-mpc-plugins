# SPDX-License-Identifier: MIT
# Copyright (C) 2026 Gonzi Audio
"""Monolith's look (1.1): a 1980s handheld LCD game crossed with a digital watch.

  the pedalboard   a grey-green LCD window in a maroon plastic case with a gold trim: every block is a black
                   LCD pictogram, and the pictograms of all the other types show faintly behind it, as the
                   unlit segments of a real LCD do; block numbers are seven-segment digits
  the settings     a watch face: brushed dark steel bezel with small printed captions (orange, blue, white)
                   around an LCD panel; knobs are arcs of segments, faders are segment bars, switches are LCD
                   icons, and every text the MPC writes there is in LCD ink

Our own drawings only (Pillow): no logo, no character, no brand. Imported by make_skin.py.
"""
import math
import os

from PIL import Image, ImageDraw, ImageFilter, ImageFont

# ------------------------------------------------------------------------------------------------ palette
LCD = (178, 188, 158)            # the liquid crystal's ground
LCD_EDGE = (146, 156, 128)
INK = (26, 34, 24)               # a lit segment
GHOST_A = 22                     # an unlit segment: the ink at this alpha (of 255)
PLASTIC = (118, 30, 38)          # the console's case
PLASTIC_HI = (150, 48, 54)
GOLD = (204, 168, 92)
GOLD_DK = (128, 98, 44)
STEEL_HI = (92, 94, 100)
STEEL_LO = (26, 27, 30)
PRINT_ORANGE = (238, 132, 46)
PRINT_BLUE = (90, 160, 236)
PRINT_WHITE = (224, 224, 216)

# TUI.json text colours (ARGB hex)
TXT_INK = "ff1a2218"
TXT_NAME = "ff4c5842"
TXT_FOCUS = "ffee842e"

HERE = os.path.dirname(os.path.abspath(__file__))
BOLD = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
COND = "/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed-Bold.ttf"
PRINT = "/usr/share/fonts/truetype/google-fonts/ofl/anton/Anton-Regular.ttf"
if not os.path.isfile(PRINT):
    PRINT = COND


# --------------------------------------------------------------------------- 1.5: pixels, pixel fonts, the shadow
# Everything on the LCD is drawn on a coarse grid (PIX screen pixels a dot), and the lit segments cast a soft shadow
# on the reflector behind them, as on a Game & Watch. Text is set in pixel fonts (SIL OFL, tools/fonts/), drawn
# into the images: the MPC's own text labels show neither these fonts nor, in our tests, fixed text at all.
import numpy as _np

PIX = 2                                        # 1.5.1: 2 (3 was "a touch too pixelated")
SHADOW_OFF = 3
SHADOW = (40, 52, 30)
SHADOW_A = 64
FONT_DIR = os.path.join(HERE, "fonts")
PX_FONTS = {                                   # kind -> candidates (font file, design size, scale), largest first
    "title": [("Silkscreen-Bold.ttf", 8, 3), ("Silkscreen-Bold.ttf", 8, 2), ("Silkscreen-Regular.ttf", 8, 2)],
    "name":  [("Silkscreen-Bold.ttf", 8, 2), ("Silkscreen-Regular.ttf", 8, 2), ("PixelifySans[wght].ttf", 10, 2)],
    "body":  [("PixelifySans[wght].ttf", 12, 2), ("PixelifySans[wght].ttf", 11, 2), ("PixelifySans[wght].ttf", 10, 2),
              ("PixelifySans[wght].ttf", 9, 2)],
    "small": [("Silkscreen-Regular.ttf", 8, 2), ("PixelifySans[wght].ttf", 10, 2), ("PixelifySans[wght].ttf", 9, 2)],
}


def px_mask(text, fontfile, size, scale):
    """the text as a 0/255 mask, drawn without smoothing at its design size, then enlarged dot by dot"""
    f = ImageFont.truetype(os.path.join(FONT_DIR, fontfile), size)
    l, t, r, b = f.getbbox(text or " ")
    m = Image.new("L", (max(1, r - l), max(1, b - t)), 0)
    d = ImageDraw.Draw(m)
    d.fontmode = "1"
    d.text((-l, -t), text, font=f, fill=255)
    return m.resize((m.width * scale, m.height * scale), Image.NEAREST)


def px_fit(text, kind, max_w=None):
    """the largest candidate of a kind whose width fits max_w (the last one, cut with dots, if none does)"""
    for c in PX_FONTS[kind]:
        m = px_mask(text, *c)
        if max_w is None or m.width <= max_w:
            return m
    c = PX_FONTS[kind][-1]
    while len(text) > 1:
        text = text[:-2].rstrip() + "."
        m = px_mask(text, *c)
        if m.width <= max_w:
            return m
    return m


def px_paste(im, mask, x, y, fill=None, shadow=True):
    """composite a mask in ink (or fill) at x, y, with the LCD shadow down and to the right"""
    fill = fill or INK
    if shadow:
        sh = Image.new("RGBA", mask.size, SHADOW + (0,))
        sh.putalpha(mask.point(lambda v: v * SHADOW_A // 255))
        im.alpha_composite(sh, (int(x) + SHADOW_OFF, int(y) + SHADOW_OFF))
    lit = Image.new("RGBA", mask.size, tuple(fill[:3]) + (0,))
    lit.putalpha(mask if len(fill) < 4 else mask.point(lambda v: v * fill[3] // 255))
    im.alpha_composite(lit, (int(x), int(y)))


def px_text(im, xy, text, kind="title", fill=None, anchor="lm", max_w=None, shadow=True):
    """pixel text placed like ImageDraw.text: anchor l/m/r then t/m/b"""
    m = px_fit(text, kind, max_w)
    x, y = xy
    x -= {"l": 0, "m": m.width / 2, "r": m.width}[anchor[0]]
    y -= {"t": 0, "m": m.height / 2, "b": m.height}[anchor[1]]
    px_paste(im, m, round(x), round(y), fill, shadow)
    return m.size


def lcdify(big, w, h, shadow=True, floor=0, pix=None):
    """a drawing made at a larger size -> w x h on the dot grid: lit dots in ink (or LCD colour where the drawing
    was LCD-coloured), faint unlit segments, and the shadow of the lit ones. floor keeps a touchable minimum alpha."""
    P = pix or PIX
    gw, gh = max(1, w // P), max(1, h // P)
    small = _np.array(big.resize((gw, gh), Image.BOX)).astype(_np.int32)
    a = small[..., 3]
    lit = a >= 96
    faint = (a >= 8) & ~lit
    lum = small[..., 0] * 3 + small[..., 1] * 6 + small[..., 2]
    mid = (sum(LCD) + sum(INK)) / 3 * 3.3                           # between ink and LCD in that weighting
    lightdots = lit & (lum > (LCD[0] * 3 + LCD[1] * 6 + LCD[2] + INK[0] * 3 + INK[1] * 6 + INK[2]) / 2)
    out = _np.zeros((gh, gw, 4), _np.uint8)
    out[..., :3] = INK
    out[lightdots, :3] = LCD
    out[lit, 3] = 255
    out[faint, 3] = GHOST_A
    dots = Image.fromarray(out, "RGBA").resize((gw * P, gh * P), Image.NEAREST)
    res = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    ox, oy = (w - gw * P) // 2, (h - gh * P) // 2
    if shadow:
        m = Image.fromarray((lit * SHADOW_A).astype(_np.uint8), "L").resize((gw * P, gh * P), Image.NEAREST)
        sh = Image.new("RGBA", m.size, SHADOW + (0,))
        sh.putalpha(m)
        res.alpha_composite(sh, (ox + SHADOW_OFF, oy + SHADOW_OFF))
    res.alpha_composite(dots, (ox, oy))
    if floor:
        al = _np.array(res)
        low = al[..., 3] < floor
        al[low] = (0, 0, 0, floor)
        res = Image.fromarray(al, "RGBA")
    return res


def font(path, size):
    return ImageFont.truetype(path, int(size))


def ink(a=255):
    return INK + (a,)


def ghost():
    return INK + (GHOST_A,)


# --------------------------------------------------------------------------------------- seven segments
#   a
#  f b
#   g
#  e c
#   d
SEG = {"0": "abcdef", "1": "bc", "2": "abged", "3": "abgcd", "4": "fgbc", "5": "afgcd", "6": "afgedc", "7": "abc",
       "8": "abcdefg", "9": "abcdfg", "-": "g", " ": ""}


def seven(d, x, y, w, h, ch, lit, unlit=None, t=None):
    """one seven-segment digit in the box (x, y, w, h); unlit segments drawn in `unlit` if given"""
    t = t or max(2, int(w * 0.18))
    g = t * 0.5
    hx0, hx1 = x + g + 1, x + w - g - 1
    ym = y + h / 2

    def hseg(yy):
        return [(hx0, yy), (hx0 + g, yy - g), (hx1 - g, yy - g), (hx1, yy), (hx1 - g, yy + g), (hx0 + g, yy + g)]

    def vseg(xx, y0, y1):
        return [(xx, y0), (xx + g, y0 + g), (xx + g, y1 - g), (xx, y1), (xx - g, y1 - g), (xx - g, y0 + g)]

    segs = {"a": hseg(y + g), "g": hseg(ym), "d": hseg(y + h - g),
            "f": vseg(x + g, y + g + 1, ym - 1), "b": vseg(x + w - g, y + g + 1, ym - 1),
            "e": vseg(x + g, ym + 1, y + h - g - 1), "c": vseg(x + w - g, ym + 1, y + h - g - 1)}
    on = SEG.get(ch, "")
    for k, poly in segs.items():
        if k in on:
            d.polygon(poly, fill=lit)
        elif unlit is not None:
            d.polygon(poly, fill=unlit)


# ------------------------------------------------------------------------------------------- surfaces
def noise(size, amount):
    n = Image.effect_noise(size, 40).convert("L")
    return n.point(lambda v: 128 + (v - 128) * amount // 100)


def lcd_panel(im, box, radius=10, s=1):
    """an LCD window: inset shadow, a faint vertical gradient and the diagonal glare of the glass"""
    x0, y0, x1, y1 = box
    w, h = x1 - x0, y1 - y0
    panel = Image.new("RGB", (w, h), LCD)
    px = panel.load()
    for y in range(h):
        k = 1.0 - 0.05 * abs(y / max(1, h - 1) - 0.45)
        for x in range(0, w):
            px[x, y] = tuple(int(c * k) for c in LCD)
    glare = Image.new("L", (w, h), 0)
    gd = ImageDraw.Draw(glare)
    gd.polygon([(int(w * 0.55), 0), (int(w * 0.78), 0), (int(w * 0.62), h), (int(w * 0.39), h)], fill=26)
    glare = glare.filter(ImageFilter.GaussianBlur(18 * s))
    panel = Image.composite(Image.new("RGB", (w, h), (226, 232, 214)), panel, glare)
    panel = Image.blend(panel, Image.merge("RGB", [noise((w, h), 30)] * 3), 0.025)
    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, w - 1, h - 1), radius=radius, fill=255)
    im.paste(panel, (x0, y0), mask)
    # the inset: dark on top and left, light on the bottom edge
    sh = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    sd = ImageDraw.Draw(sh)
    sd.rounded_rectangle((0, 0, w - 1, h - 1), radius=radius, outline=(10, 14, 10, 200), width=max(2, 2 * s))
    sd.line((radius, 3 * s, w - radius, 3 * s), fill=(20, 26, 18, 70), width=3 * s)
    im.alpha_composite(sh, (x0, y0)) if im.mode == "RGBA" else im.paste(sh, (x0, y0), sh)


def plastic(size):
    w, h = size
    im = Image.new("RGB", size, PLASTIC)
    px = im.load()
    for y in range(h):
        k = 1.06 - 0.12 * y / max(1, h - 1)
        c = tuple(min(255, int(v * k)) for v in PLASTIC)
        for x in range(w):
            px[x, y] = c
    return Image.blend(im, Image.merge("RGB", [noise(size, 60)] * 3), 0.03)


def steel(size, radius):
    """brushed dark steel: horizontal grain, a soft highlight at the top"""
    w, h = size
    im = Image.new("RGB", size, STEEL_LO)
    px = im.load()
    for y in range(h):
        t = y / max(1, h - 1)
        k = 1.0 - 0.55 * t + 0.25 * math.exp(-((t - 0.05) / 0.06) ** 2)
        c = tuple(int(lo + (hi - lo) * max(0.0, min(1.0, k * 0.6))) for lo, hi in zip(STEEL_LO, STEEL_HI))
        for x in range(w):
            px[x, y] = c
    grain = Image.effect_noise((w, max(1, h // 1)), 60).convert("L").resize((w, h)).filter(ImageFilter.BoxBlur(0))
    grain = grain.resize((max(1, w // 40), h)).resize((w, h), Image.BILINEAR)
    im = Image.blend(im, Image.merge("RGB", [grain] * 3), 0.06)
    mask = Image.new("L", size, 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, w - 1, h - 1), radius=radius, fill=255)
    out = Image.new("RGBA", size, (0, 0, 0, 0))
    out.paste(im, (0, 0), mask)
    d = ImageDraw.Draw(out)
    d.rounded_rectangle((0, 0, w - 1, h - 1), radius=radius, outline=(120, 122, 128, 255), width=2)
    d.rounded_rectangle((3, 3, w - 4, h - 4), radius=max(2, radius - 3), outline=(8, 8, 10, 255), width=1)
    return out


def screw(d, x, y, r=6):
    d.ellipse((x - r, y - r, x + r, y + r), fill=(150, 152, 158), outline=(40, 40, 44), width=1)
    d.line((x - r * 0.6, y - r * 0.6, x + r * 0.6, y + r * 0.6), fill=(60, 60, 66), width=2)


# ---------------------------------------------------------------------------------------- pictograms
# Drawn in a 173 x 150 box at scale s, black on transparent; details are cut out (transparent) as on a
# real LCD, where a picture is a set of segments with gaps between them.
DW, DH = 173, 150


def _cut(d, shape, *a, **k):
    getattr(d, shape)(*a, fill=(0, 0, 0, 0), **k)


def stomp(d, s, glyph, title):
    """a stompbox seen from above"""
    x0, y0, x1, y1 = 34, 8, 139, 142
    d.rounded_rectangle((x0 * s, y0 * s, x1 * s, y1 * s), radius=12 * s, fill=ink())
    for cx in (60, 86.5, 113):                                       # three knobs, cut out with a pointer left
        r = 9
        _cut(d, "ellipse", ((cx - r) * s, (24 - r) * s, (cx + r) * s, (24 + r) * s))
        d.ellipse(((cx - r + 3) * s, (24 - r + 3) * s, (cx + r - 3) * s, (24 + r - 3) * s), fill=ink())
        _cut(d, "line", (cx * s, 24 * s, cx * s, (24 - r + 3) * s), width=2 * s)
    d.rectangle(((x0 + 6) * s, 42 * s, (x1 - 6) * s, 44 * s), fill=(0, 0, 0, 0))
    glyph(d, s, 86.5, 70)
    f = font(COND, 14 * s)
    d.text((86.5 * s, 98 * s), title, font=f, fill=(0, 0, 0, 0), anchor="mm")
    _cut(d, "ellipse", ((86.5 - 13) * s, 109 * s, (86.5 + 13) * s, 135 * s))   # the footswitch
    d.ellipse(((86.5 - 8) * s, 114 * s, (86.5 + 8) * s, 130 * s), fill=ink())


def _gl_drive(d, s, cx, cy):
    pts = [(cx - 40 + i * 2, cy - max(-8, min(8, 15 * math.sin(i * 0.33)))) for i in range(41)]
    d.line([(x * s, y * s) for x, y in pts], fill=(0, 0, 0, 0), width=4 * s, joint="curve")


def _gl_octave(d, s, cx, cy):
    """two waves, one at half the frequency of the other: an octave"""
    for amp, k, dy in ((7, 0.31, -7), (7, 0.155, 8)):
        pts = [(cx - 40 + i * 2, cy + dy - amp * math.sin(i * 2 * k)) for i in range(41)]
        d.line([(x * s, y * s) for x, y in pts], fill=(0, 0, 0, 0), width=3 * s, joint="curve")


def _gl_fuzz(d, s, cx, cy):
    pts = []
    for i in range(4):
        x = cx - 40 + i * 20
        y = cy - 9 if i % 2 == 0 else cy + 9
        pts += [(x, y), (x + 20, y)]
    d.line([(x * s, y * s) for x, y in pts], fill=(0, 0, 0, 0), width=4 * s)


def _gl_delay(d, s, cx, cy):
    for i in range(5):
        hh = 12 - i * 2.3
        x = cx - 36 + i * 18
        _cut(d, "rectangle", ((x - 4) * s, (cy - hh) * s, (x + 4) * s, (cy + hh) * s))


def _gl_reverb(d, s, cx, cy):
    _cut(d, "ellipse", ((cx - 30) * s, (cy - 4) * s, (cx - 22) * s, (cy + 4) * s))
    for i in range(4):
        r = 8 + i * 8
        d.arc(((cx - 26 - r) * s, (cy - r) * s, (cx - 26 + r) * s, (cy + r) * s), -38, 38, fill=(0, 0, 0, 0), width=3 * s)


def _gl_mod(d, s, cx, cy):
    for ph in (0.0, 1.7):
        pts = [(cx - 40 + i * 2, cy - 9 * math.sin(i * 0.3 + ph)) for i in range(41)]
        d.line([(x * s, y * s) for x, y in pts], fill=(0, 0, 0, 0), width=3 * s, joint="curve")


def _gl_gate(d, s, cx, cy):
    for i in range(4):
        x = cx - 30 + i * 20
        _cut(d, "rectangle", ((x - 3) * s, (cy - 12) * s, (x + 3) * s, (cy + 12) * s))
    _cut(d, "rectangle", ((cx - 40) * s, (cy - 2) * s, (cx + 40) * s, (cy + 2) * s))


def _gl_comp(d, s, cx, cy):
    for sign in (-1, 1):                                              # two arrows squeezing a bar
        x = cx + sign * 30
        _cut(d, "polygon", [((x - sign * 12) * s, cy * s), ((x + sign * 2) * s, (cy - 10) * s), ((x + sign * 2) * s, (cy + 10) * s)])
    _cut(d, "rectangle", ((cx - 5) * s, (cy - 12) * s, (cx + 5) * s, (cy + 12) * s))


def _gl_capture(d, s, cx, cy):
    pts = ((-28, -9), (-28, 9), (0, -12), (0, 0), (0, 12), (28, 0))
    for a in (0, 1):
        for b in (2, 3, 4):
            d.line(((cx + pts[a][0]) * s, (cy + pts[a][1]) * s, (cx + pts[b][0]) * s, (cy + pts[b][1]) * s), fill=(0, 0, 0, 0), width=2 * s)
    for b in (2, 3, 4):
        d.line(((cx + pts[b][0]) * s, (cy + pts[b][1]) * s, (cx + pts[5][0]) * s, (cy + pts[5][1]) * s), fill=(0, 0, 0, 0), width=2 * s)
    for x, y in pts:
        _cut(d, "ellipse", ((cx + x - 4) * s, (cy + y - 4) * s, (cx + x + 4) * s, (cy + y + 4) * s))


def _gl_eq(d, s, cx, cy):
    for i, off in zip((-1, 0, 1), (-6, 5, -2)):
        x = cx + i * 24
        _cut(d, "rectangle", ((x - 1.5) * s, (cy - 13) * s, (x + 1.5) * s, (cy + 13) * s))
        _cut(d, "rectangle", ((x - 8) * s, (cy + off - 3) * s, (x + 8) * s, (cy + off + 3) * s))


def amp_head(d, s, label):
    x0, y0, x1, y1 = 10, 24, 163, 132
    d.rounded_rectangle(((x0 + 44) * s, (y0 - 12) * s, (x1 - 44) * s, (y0 + 2) * s), radius=6 * s, fill=ink())   # handle
    _cut(d, "rounded_rectangle", ((x0 + 56) * s, (y0 - 7) * s, (x1 - 56) * s, (y0 - 2) * s), radius=2 * s)
    d.rounded_rectangle((x0 * s, y0 * s, x1 * s, y1 * s), radius=10 * s, fill=ink())
    gx0, gy0, gx1, gy1 = x0 + 10, y0 + 10, x1 - 10, y0 + 62                     # the grille: cut-out slats
    for i in range(int((gx1 - gx0) / 7)):
        x = gx0 + 2 + i * 7
        _cut(d, "rectangle", (x * s, gy0 * s, (x + 3.5) * s, gy1 * s))
    d.rounded_rectangle(((x0 + 40) * s, (gy0 + 13) * s, (x1 - 40) * s, (gy1 - 13) * s), radius=4 * s, fill=ink())
    d.text((86.5 * s, (gy0 + gy1) / 2 * s), label, font=font(BOLD, 21 * s), fill=(0, 0, 0, 0), anchor="mm")
    for i in range(6):                                                                # the control strip
        cx, cy = gx0 + 12 + i * 23, y1 - 19
        _cut(d, "ellipse", ((cx - 7) * s, (cy - 7) * s, (cx + 7) * s, (cy + 7) * s))
        d.ellipse(((cx - 4) * s, (cy - 4) * s, (cx + 4) * s, (cy + 4) * s), fill=ink())


def cabinet(d, s, label=None):
    x0, y0, x1, y1 = 12, 10, 161, 140
    d.rounded_rectangle((x0 * s, y0 * s, x1 * s, y1 * s), radius=10 * s, fill=ink())
    for cx in (52, 121):
        cy, r = 75, 31
        _cut(d, "ellipse", ((cx - r) * s, (cy - r) * s, (cx + r) * s, (cy + r) * s))
        d.ellipse(((cx - r + 6) * s, (cy - r + 6) * s, (cx + r - 6) * s, (cy + r - 6) * s), fill=ink())
        _cut(d, "ellipse", ((cx - r + 11) * s, (cy - r + 11) * s, (cx + r - 11) * s, (cy + r - 11) * s))
        d.ellipse(((cx - 8) * s, (cy - 8) * s, (cx + 8) * s, (cy + 8) * s), fill=ink())
    if label:
        d.rounded_rectangle((70 * s, 116 * s, 103 * s, 136 * s), radius=3 * s, fill=(0, 0, 0, 0))
        d.text((86.5 * s, 126 * s), label, font=font(BOLD, 13 * s), fill=ink(), anchor="mm")


def wah_pedal(d, s):
    x0, y0, x1, y1 = 30, 8, 143, 142
    d.rounded_rectangle((x0 * s, y0 * s, x1 * s, y1 * s), radius=16 * s, fill=ink())
    for i in range(8):                                                                # the tread
        y = y0 + 14 + i * 12
        _cut(d, "rectangle", ((x0 + 16) * s, y * s, (x1 - 16) * s, (y + 4) * s))
    d.text((86.5 * s, (y1 - 12) * s), "FILTER", font=font(COND, 11 * s), fill=(0, 0, 0, 0), anchor="mm")


def empty_place(d, s):
    x0, y0, x1, y1 = 40, 26, 133, 124
    for i in range(0, 16, 2):
        for y in (y0, y1):
            d.line(((x0 + (x1 - x0) * i / 15) * s, y * s, (x0 + (x1 - x0) * (i + 1) / 15) * s, y * s), fill=ink(), width=3 * s)
        for x in (x0, x1):
            d.line((x * s, (y0 + (y1 - y0) * i / 15) * s, x * s, (y0 + (y1 - y0) * (i + 1) / 15) * s), fill=ink(), width=3 * s)
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    d.rectangle(((cx - 14) * s, (cy - 2.5) * s, (cx + 14) * s, (cy + 2.5) * s), fill=ink())
    d.rectangle(((cx - 2.5) * s, (cy - 14) * s, (cx + 2.5) * s, (cy + 14) * s), fill=ink())


def pictogram(t, big=False):
    """the LCD picture of a block type, 173 x 150 (types: see make_skin.TYPES); big: the 3x drawing itself"""
    s = 3
    im = Image.new("RGBA", (DW * s, DH * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    if t == 0:
        empty_place(d, s)
    elif t in (2, 11):
        amp_head(d, s, "NAM" if t == 2 else "AMP")
    elif t == 3:
        cabinet(d, s, "IR")
    elif t == 12:
        cabinet(d, s)
    elif t == 14:
        wah_pedal(d, s)
    else:
        glyph, name = {1: (_gl_gate, "GATE"), 4: (_gl_eq, "EQ"), 5: (_gl_drive, "DRIVE"), 6: (_gl_delay, "DELAY"),
                       7: (_gl_reverb, "REVERB"), 8: (_gl_capture, "NAM"), 9: (_gl_mod, "MOD"), 10: (_gl_fuzz, "FUZZ"),
                       13: (_gl_comp, "COMP"), 15: (_gl_octave, "OCTAVE")}[t]
        stomp(d, s, glyph, name)
    return im if big else im.resize((DW, DH), Image.LANCZOS)


def tile(t, tw, gw, gh):
    out = Image.new("RGBA", (tw, gh), (0, 0, 0, 0))
    out.paste(lcdify(pictogram(t, big=True), gw, gh, pix=2), ((tw - gw) // 2, 0))      # finer dots: the pictures have detail
    return out


def ghost_of(images):
    """the unlit segments: every pictogram at once, faint"""
    a = None
    for im in images:
        al = im.split()[3].point(lambda v: 255 if v == 255 else 0)      # lit dots only, not their shadows
        a = al if a is None else Image.fromarray(__import__("numpy").maximum(__import__("numpy").array(a), __import__("numpy").array(al)))
    g = Image.new("RGBA", images[0].size, INK + (0,))
    g.putalpha(a.point(lambda v: v * GHOST_A // 255))
    return g


# -------------------------------------------------------------------------------------- small widgets
def lamp(on):
    """the block's On indicator: a small speaker-like segment, lit or not"""
    s, n = 4, 26
    im = Image.new("RGBA", (n * s, n * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    c = ink() if on else ghost()
    d.polygon([(5 * s, 9 * s), (10 * s, 9 * s), (16 * s, 4 * s), (16 * s, 22 * s), (10 * s, 17 * s), (5 * s, 17 * s)], fill=c)
    for i, r in enumerate((4, 7)):
        d.arc(((17 - r) * s, (13 - r) * s, (17 + r) * s, (13 + r) * s), -50, 50, fill=c, width=2 * s)
    return lcdify(im, n, n)


def select_frame(on, w, h):
    """the selected place: four corner brackets and a pointer, in ink"""
    s = 2
    im = Image.new("RGBA", (w * s, h * s), (0, 0, 0, 6))       # never fully transparent: keep it touchable
    if on:
        d = ImageDraw.Draw(im)
        L, t, m = 22, 4, 4
        for x, y, dx, dy in ((m, m, 1, 1), (w - m, m, -1, 1), (m, h - m, 1, -1), (w - m, h - m, -1, -1)):
            d.rectangle((min(x, x + dx * L) * s, min(y, y + dy * t) * s, max(x, x + dx * L) * s, max(y, y + dy * t) * s), fill=ink())
            d.rectangle((min(x, x + dx * t) * s, min(y, y + dy * L) * s, max(x, x + dx * t) * s, max(y, y + dy * L) * s), fill=ink())
        d.polygon([((w / 2 - 9) * s, (h - 2) * s), ((w / 2 + 9) * s, (h - 2) * s), (w / 2 * s, (h - 12) * s)], fill=ink())
    return lcdify(im, w, h, floor=6)


def plate(title, col, lit, w, h):
    """the title of the selected block, printed on the watch bezel"""
    s = 2
    im = Image.new("RGBA", (w * s, h * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((0, 2 * s, w * s - 1, h * s - 2 * s), radius=5 * s, fill=(10, 10, 12, 255), outline=(70, 72, 78, 255), width=s)
    d.rectangle((10 * s, 9 * s, 22 * s, (h - 9) * s), fill=col + (255,))
    im = im.resize((w, h), Image.LANCZOS)
    px_text(im, (34, h / 2), title, "title", (col if lit else (120, 120, 120)), "lm", max_w=w - 40, shadow=False)
    return im


def knob_strip(w, h, frames, bipolar):
    """a knob as an arc of 25 LCD segments; the value's segment is longer"""
    out = Image.new("RGBA", (w, h * frames), (0, 0, 0, 0))
    n, a0, a1 = 25, 135.0, 405.0                     # degrees, clockwise from 3 o'clock (PIL convention)
    s = 3
    for f in range(frames):
        v = f / (frames - 1)
        im = Image.new("RGBA", (w * s, h * s), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        cx, cy = w * s / 2, h * s / 2
        r1, r0 = (w / 2 - 3) * s, (w / 2 - 14) * s
        pos = v * (n - 1)
        for i in range(n):
            ang = math.radians(a0 + (a1 - a0) * i / (n - 1))
            if bipolar:
                lit = (min(pos, 12) - 0.5 <= i <= max(pos, 12) + 0.5)
            else:
                lit = i <= pos + 0.5
            cur = abs(i - pos) < 0.5
            ri = r0 - (5 * s if cur else 0)
            half = math.radians(4.2)
            pts = [(cx + ri * math.cos(ang - half), cy + ri * math.sin(ang - half)), (cx + r1 * math.cos(ang - half * 0.8), cy + r1 * math.sin(ang - half * 0.8)),
                   (cx + r1 * math.cos(ang + half * 0.8), cy + r1 * math.sin(ang + half * 0.8)), (cx + ri * math.cos(ang + half), cy + ri * math.sin(ang + half))]
            d.polygon(pts, fill=ink() if lit else ghost())
        rr = (w / 2 - 20) * s                         # the hub: a ring and a dot pointing at the value
        d.ellipse((cx - rr, cy - rr, cx + rr, cy + rr), outline=ink(150), width=2 * s)
        ang = math.radians(a0 + (a1 - a0) * v)
        d.ellipse((cx + rr * 0.55 * math.cos(ang) - 4 * s, cy + rr * 0.55 * math.sin(ang) - 4 * s,
                   cx + rr * 0.55 * math.cos(ang) + 4 * s, cy + rr * 0.55 * math.sin(ang) + 4 * s), fill=ink())
        out.paste(lcdify(im, w, h), (0, f * h))
    return out


def fader_strip(w, h, frames, bipolar):
    """a fader as a bar of LCD segments, taller towards the top"""
    out = Image.new("RGBA", (w, h * frames), (0, 0, 0, 0))
    n = 31
    s = 3
    for f in range(frames):
        v = f / (frames - 1)
        im = Image.new("RGBA", (w * s, h * s), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        pos = v * (n - 1)
        sw = (w - 12) / n
        for i in range(n):
            lit = (min(pos, 15) - 0.5 <= i <= max(pos, 15) + 0.5) if bipolar else i <= pos + 0.5
            x = 6 + i * sw
            hh = (h - 10) * (0.45 + 0.55 * i / (n - 1))
            d.rectangle((x * s, (h - 4 - hh) * s, (x + sw - 2) * s, (h - 4) * s), fill=ink() if lit else ghost())
        if bipolar:
            d.polygon([((6 + 15.5 * sw - 4) * s, 1 * s), ((6 + 15.5 * sw + 4) * s, 1 * s), ((6 + 15.5 * sw) * s, 6 * s)], fill=ink())
        out.paste(lcdify(im, w, h), (0, f * h))
    return out


def toggle(on, w, h):
    s = 3
    im = Image.new("RGBA", (w * s, h * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((2 * s, 4 * s, (w - 2) * s, (h - 4) * s), radius=(h / 2 - 4) * s, outline=ink(), width=2 * s, fill=ink() if on else None)
    kx = (w - h / 2 - 2) if on else (h / 2 + 2)
    r = h / 2 - 9
    d.ellipse(((kx - r) * s, (h / 2 - r) * s, (kx + r) * s, (h / 2 + r) * s), fill=LCD + (255,) if on else ink())
    return lcdify(im, w, h)


def seg_button(on, w, h):
    """a choice button (the MPC writes its label in ink over it)"""
    s = 3
    im = Image.new("RGBA", (w * s, h * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    if on:
        d.rounded_rectangle((2 * s, 2 * s, (w - 2) * s, (h - 2) * s), radius=4 * s, outline=ink(), width=3 * s)
        d.rectangle((8 * s, (h - 8) * s, (w - 8) * s, (h - 5) * s), fill=ink())
    else:
        d.rounded_rectangle((2 * s, 2 * s, (w - 2) * s, (h - 2) * s), radius=4 * s, outline=ink(70), width=s)
    return lcdify(im, w, h)


def tuner_frame(k, w, h, frames):
    """the tuner as an LCD meter: 25 bars, the one under the needle lit; in tune: the centre and two arrows"""
    s = 2
    cents = -50 + 100 * k / (frames - 1)
    ok = abs(cents) <= 3
    im = Image.new("RGBA", (w * s, h * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    n = 25
    x0, x1, yb = 40, w - 40, 62
    pos = (cents + 50) / 100 * (n - 1)
    for i in range(n):
        x = x0 + (x1 - x0) * i / (n - 1)
        hh = 30 if i == 12 else (20 if i % 6 == 0 else 13)
        lit = abs(i - pos) < 0.5 or (ok and i == 12)
        d.rectangle(((x - 4) * s, (yb - hh) * s, (x + 4) * s, yb * s), fill=ink() if lit else ghost())
    for sign in (-1, 1):                                             # the in-tune arrows
        xa = w / 2 + sign * 34
        d.polygon([((xa + sign * 10) * s, (yb - 22) * s), ((xa + sign * 10) * s, (yb - 6) * s), ((xa - sign * 2) * s, (yb - 14) * s)],
                  fill=ink() if ok else ghost())
    im = lcdify(im, w, h)
    px_text(im, (x0, yb + 16), "FLAT", "small", anchor="lm")
    px_text(im, (x1, yb + 16), "SHARP", "small", anchor="rm")
    if ok:
        px_text(im, (w / 2, yb + 16), "IN TUNE", "small", anchor="mm")
    return im


# --------------------------------------------------------------------------------------------- pages
def caption(d, xy, text, size, col, anchor="lm", s=1, path=PRINT):
    d.text((xy[0] * s, xy[1] * s), text, font=font(path, size * s), fill=col, anchor=anchor)


class Layer:
    """draw translucent things on a separate layer, then composite it (Pillow writes, not blends, on RGBA)"""
    def __init__(self, im):
        self.im = im
        self.ov = Image.new("RGBA", im.size, (0, 0, 0, 0))
        self.d = ImageDraw.Draw(self.ov)

    def flush(self):
        self.im.alpha_composite(self.ov)
        self.ov = Image.new("RGBA", self.im.size, (0, 0, 0, 0))
        self.d = ImageDraw.Draw(self.ov)


def bg_rig(W, H, g):
    """g: the board geometry from make_skin (COLS, TW, GAP, X0, BOARD_Y, BOARD_H, GEAR_Y, GEAR_H, TYPE_Y, EDIT_Y,
    BLOCKS, ghost image, PANEL = the LCD box of the settings)"""
    im = plastic((W, H)).convert("RGBA")
    L = Layer(im)
    # the console's LCD window, framed in black, with the gold trim under it
    win = (4, 2, W - 4, g["BOARD_Y"] + g["BOARD_H"] + 2)
    L.d.rounded_rectangle((win[0] - 2, win[1], win[2] + 2, win[3] + 2), radius=12, fill=(14, 10, 10, 255))
    ty = win[3] + 4
    L.d.rectangle((0, ty, W, ty + 3), fill=GOLD + (255,))
    L.d.line((0, ty + 4, W, ty + 4), fill=GOLD_DK + (255,), width=1)
    L.flush()
    lcd_panel(im, (win[0] + 2, win[1] + 2, win[2] - 2, win[3] - 2), radius=10)
    # inside the window: the ghost segments, the cable, the seven-segment numbers, the in / out picture
    for i in range(g["BLOCKS"]):
        im.alpha_composite(g["ghost"], (g["X0"] + i * (g["TW"] + g["GAP"]), g["GEAR_Y"]))
    d = L.d
    cy = g["GEAR_Y"] + g["GEAR_H"] // 2
    for x in range(10, W - 10, 14):
        d.rectangle((x, cy - 2, x + 7, cy + 1), fill=ink(80))
    for i in range(g["COLS"]):
        x = g["X0"] + i * (g["TW"] + g["GAP"])
        if i < g["BLOCKS"]:
            seven(d, x + 7, g["BOARD_Y"] + 4, 13, 22, " ", ink(), ghost(), t=3)       # the unlit 8 behind the digit
        if i:
            for y in range(g["BOARD_Y"] + 8, g["BOARD_Y"] + g["BOARD_H"] - 6, 8):
                d.rectangle((x - g["GAP"] // 2 - 1, y, x - g["GAP"] // 2, y + 3), fill=ink(50))
    L.flush()
    d = L.d
    for i in range(g["BLOCKS"]):
        x = g["X0"] + i * (g["TW"] + g["GAP"])
        seven(d, x + 7, g["BOARD_Y"] + 4, 13, 22, str(i + 1), ink(), None, t=3)
    x = g["X0"] + g["BLOCKS"] * (g["TW"] + g["GAP"])
    jx = x + g["TW"] / 2
    for k, name in enumerate(("IN", "OUT")):                      # two jacks
        px_ = jx + (k * 2 - 1) * 28
        py = g["GEAR_Y"] + 34
        d.ellipse((px_ - 17, py - 17, px_ + 17, py + 17), fill=ink())
        d.ellipse((px_ - 10, py - 10, px_ + 10, py + 10), fill=LCD + (255,))
        d.ellipse((px_ - 5, py - 5, px_ + 5, py + 5), fill=ink())
        px_text(L.ov, (px_, py + 30), name, "small", anchor="mm")
    px_text(L.ov, (jx, g["TYPE_Y"] + 11), "IN / OUT", "small", anchor="mm")
    L.flush()
    # the watch face for the settings
    ey = g["EDIT_Y"]
    im.alpha_composite(steel((W - 12, H - ey - 4), 16), (6, ey))
    lcd_panel(im, g["PANEL"], radius=10)
    d = L.d
    px_text(L.ov, (W - 24, ey + 13), "MONOLITH", "name", PRINT_WHITE, "rm", shadow=False)
    px_text(L.ov, (W - 24, ey + 31), "GUITAR FX", "small", PRINT_BLUE, "rm", shadow=False)
    L.flush()
    return im.convert("RGB")


def bg_block(W, H, n, panel):
    im = plastic((W, H)).convert("RGBA")
    im.alpha_composite(steel((W - 12, H - 8), 16), (6, 4))
    lcd_panel(im, (24, 30, 88, 66), radius=5)                    # the block's number on a small LCD
    lcd_panel(im, panel, radius=10)
    L = Layer(im)
    d = L.d
    for k, x in enumerate((34, 58)):
        seven(d, x, 34, 18, 28, " ", ink(), ghost(), t=4)
    L.flush()
    d = L.d
    seven(d, 34, 34, 18, 28, "0", ink(), None, t=4)
    seven(d, 58, 34, 18, 28, str(n), ink(), None, t=4)
    caption(d, (26, 20), "BLOCK", 12, PRINT_ORANGE + (255,), path=COND)
    caption(d, (W - 24, 22), "MONOLITH", 15, PRINT_WHITE + (255,), anchor="rm")
    caption(d, (W - 24, 46), "Q-LINKS", 10, PRINT_BLUE + (255,), anchor="rm", path=COND)
    for x, y in ((18, 16), (W - 18, 16), (18, H - 14), (W - 18, H - 14)):
        screw(d, x, y, 5)
    L.flush()
    return im.convert("RGB")


# --------------------------------------------------------------------------------- 1.2: pickers, tuner, meter
def bezel_button(label, on, w, h, colour=None):
    """a button printed on the watch bezel: dark when off, a lit LCD segment when on"""
    s = 3
    im = Image.new("RGBA", (w * s, h * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    if on:
        d.rounded_rectangle((s, s, (w - 1) * s, (h - 1) * s), radius=6 * s, fill=LCD + (255,), outline=(10, 12, 10, 255), width=2 * s)
    else:
        d.rounded_rectangle((s, s, (w - 1) * s, (h - 1) * s), radius=6 * s, fill=(18, 18, 20, 255), outline=(96, 98, 104, 255), width=s)
    im = im.resize((w, h), Image.LANCZOS)
    px_text(im, (w / 2, h / 2), label, "name" if h < 40 else "title", INK if on else (colour or PRINT_WHITE), "mm", max_w=w - 8, shadow=on)
    return im


def lcd_button(label, on, w, h):
    """a button on the LCD: an ink outline, filled (inverted) when on"""
    s = 3
    im = Image.new("RGBA", (w * s, h * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((2 * s, 2 * s, (w - 2) * s, (h - 2) * s), radius=6 * s, outline=ink(), width=2 * s, fill=ink() if on else None)
    im = lcdify(im, w, h)
    px_text(im, (w / 2, h / 2), label, "name", LCD if on else INK, "mm", max_w=w - 16, shadow=not on)
    return im


def type_button(t, name, on, w, h):
    """one cell of the type picker: the type's pictogram and its name; inverted when it is the block's type"""
    s = 2
    im = Image.new("RGBA", (w * s, h * s), (0, 0, 0, 6))
    d = ImageDraw.Draw(im)
    if on:
        d.rounded_rectangle((2 * s, 2 * s, (w - 2) * s, (h - 2) * s), radius=8 * s, fill=ink())
    else:
        d.rounded_rectangle((2 * s, 2 * s, (w - 2) * s, (h - 2) * s), radius=8 * s, outline=ink(90), width=s)
    pic = pictogram(t)
    ph = min(h - 34, int((w - 8) * DH / DW))
    pw = int(ph * DW / DH)
    pic = pic.resize((pw * s, ph * s), Image.LANCZOS)
    if on:                                                       # the pictogram in LCD colour on the ink
        a = pic.split()[3]
        pic = Image.new("RGBA", pic.size, LCD + (0,))
        pic.putalpha(a)
    im.alpha_composite(pic, ((w * s - pw * s) // 2, 4 * s))
    im = lcdify(im, w, h, floor=6, pix=2)
    px_text(im, (w / 2, h - 15), name.upper(), "small", LCD if on else INK, "mm", max_w=w - 8, shadow=not on)
    return im


def model_frame(on, w, h):
    """one cell of the model picker (the MPC writes the model's name over it): ghost outline, or ink brackets and a bar"""
    s = 2
    im = Image.new("RGBA", (w * s, h * s), (0, 0, 0, 6))
    d = ImageDraw.Draw(im)
    if on:
        d.rounded_rectangle((2 * s, 2 * s, (w - 2) * s, (h - 2) * s), radius=6 * s, outline=ink(), width=3 * s)
        d.rectangle((10 * s, (h - 9) * s, (w - 10) * s, (h - 6) * s), fill=ink())
        d.polygon([(10 * s, (h / 2 - 7) * s), (10 * s, (h / 2 + 7) * s), (18 * s, h / 2 * s)], fill=ink())
    else:
        d.rounded_rectangle((2 * s, 2 * s, (w - 2) * s, (h - 2) * s), radius=6 * s, outline=ink(70), width=s)
    return lcdify(im, w, h, floor=6)


def model_button(name, desc, on, w, h):
    """1.5: one cell of the model picker with its name and line drawn in (the MPC did not show text labels)"""
    im = model_frame(on, w, h)
    tx = 24
    try:                                          # 1.7: the model's miniature at the left
        import thumbs
        th = thumbs.thumb(name, h - 12)
    except Exception:
        th = None
    if th is not None:
        im.alpha_composite(th, (10, 4))
        tx = h + 4
    px_text(im, (tx, 12), name, "name", anchor="lt", max_w=w - tx - 10)
    if desc:
        # one size for every line (1.7): wrap onto a second line rather than shrink
        f = ("PixelifySans[wght].ttf", 10, 2)
        maxw = w - tx - 10
        words, lines, cur = desc.split(), [], ""
        for wd in words:
            t = (cur + " " + wd).strip()
            if px_mask(t, *f).width <= maxw or not cur:
                cur = t
            else:
                lines.append(cur)
                cur = wd
        lines.append(cur)
        lines = lines[:2]
        top = 36 if len(lines) == 2 else 46
        asc = ImageFont.truetype(os.path.join(FONT_DIR, f[0]), f[1]).getbbox("Ag")[1]
        for k, ln in enumerate(lines):
            fnt = ImageFont.truetype(os.path.join(FONT_DIR, f[0]), f[1])
            off = (fnt.getbbox(ln)[1] - asc) * f[2]            # keep every line on the same baseline grid
            m = px_mask(ln, *f)
            if m.width > maxw:
                m = px_fit(ln, "body", maxw)
            px_paste(im, m, tx, top + k * 22 + off, (76, 88, 66))
    return im


def text_image(text, w, h, kind, fill, just):
    """a fixed text as an image of the label's size (left / centred, vertically centred)"""
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    m = px_fit(text, kind, w - PIX - 2)
    x = 0 if "left" in just else ((w - PIX - m.width) / 2 if "horizontallyCentred" in just else w - PIX - m.width)
    y = (h - PIX - m.height) / 2
    px_paste(im, m, round(max(0, x)), round(max(0, y)), fill)
    return im


def meter_strip(w, h, frames):
    """the input meter: -60 .. 0 dB in 40 segments; the zone to aim for (-18 .. -6 dB) is marked under it"""
    out = Image.new("RGBA", (w, h * frames), (0, 0, 0, 0))
    n = 40
    s = 2
    for f in range(frames):
        db = -60.0 + 60.0 * f / (frames - 1)
        im = Image.new("RGBA", (w * s, h * s), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        sw = (w - 4) / n
        for i in range(n):
            seg_db = -60.0 + 60.0 * (i + 1) / n
            lit = seg_db <= db + 0.01 and f > 0
            x = 2 + i * sw
            top = 4 if seg_db > -3 else 9                          # the last segments are taller: too hot
            d.rectangle((x * s, top * s, (x + sw - 2) * s, (h - 14) * s), fill=ink() if lit else ghost())
        x0, x1 = 2 + (w - 4) * (42 / 60), 2 + (w - 4) * (54 / 60)   # -18 .. -6 dB
        d.rectangle((x0 * s, (h - 9) * s, x1 * s, (h - 6) * s), fill=ink())
        for x, t in ((2, "-60"), (2 + (w - 4) * 0.5, "-30"), (w - 2, "0")):
            pass
        out.paste(lcdify(im, w, h), (0, f * h))
    return out
