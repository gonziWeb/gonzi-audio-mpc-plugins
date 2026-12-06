#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Gonzi Audio
"""Plastic Acid's skin (1.0.0, formerly Acid Rat): see-through plastic, like the old translucent computers and game pads.

  python3 "plugins/Plastic Acid/tools/make_skin.py" [--preview out_prefix]     (from the SDK root, after a build)

  SEQUENCE   the pattern: per step a NOTE knob (its note on a green display under it), UP, DOWN, ACC, SLIDE, TIME
             (note / tie / rest) and END; along the top Pattern 1-8, PLAY (STOP / MPC / FREE / PAD), Swing, Steps,
             RANDOM, CLEAR, then < >, COPY, PASTE, WRITE and the step length.
  SON        the oscilloscope and a level meter in a smoked window, the wave, octave, tune, master, auto volume;
             the filter; accent / slide / echo; the pedal (7 drives, gain, tone, mix) and the echo's time.
  PLUS       everything else: the line generator, the oscillator and filter extras, envelopes, LFO, and the CASE:
             the colour of the see-through case (green, purple, orange, black, white), the same on every page.

Built on Plastic Rhythm's recipe (same author, same licence): the SDK's generator runs on ui.json (it writes the
value overlays), then every tab is replaced by our own entries, written as text (TUI.json repeats keys: never
round-trip it through a plain JSON library). What the MPC One cannot show is avoided: no fixed-text Labels (all
captions are drawn into the images), no Indicator; conditions are IndexedEnabling only (the one checked on the
One). Keys are image Buttons, the step light and the oscilloscope FilmStrips, knobs FilmStrip Knobs in our own
components (with the MPC's value overlay on a double tap). The case colour is a parameter (Case): each page has
five backgrounds, one shown per value. Q-Links.json is written here too (banks by rows). The build copies skins/
verbatim, so: build -> make_skin -> build.
"""
import argparse
import json
import math
import os
import random
import shutil
import subprocess
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.normpath(os.path.join(HERE, ".."))
SDK = os.path.normpath(os.path.join(PROJ, "..", ".."))
SKINS = os.path.join(PROJ, "skins")
W, H = 1280, 628
BOLD = "/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed-Bold.ttf"
S = 3                                     # drawing scale for keys (then reduced: smooth edges)

# candy colours of translucent 90s plastic
TANGERINE, BONDI, GRAPE, LIME, STRAW = (255, 128, 30), (0, 168, 190), (128, 70, 200), (150, 210, 40), (240, 60, 110)
SMOKE, MILK = (64, 60, 74), (228, 226, 238)
BEATS = [TANGERINE, BONDI, GRAPE, LIME]
LCD_BG, LCD_FG = (28, 40, 30), (190, 255, 150)
CASES = [   # name, tint, opacity over the board, caption ink, plate fill (RGBA)
    ("GREEN", (70, 175, 60), 0.62, (255, 255, 255), (6, 30, 6, 120)),
    ("PURPLE", (95, 55, 170), 0.66, (255, 255, 255), (20, 10, 40, 120)),
    ("ORANGE", (232, 112, 22), 0.60, (255, 255, 255), (40, 14, 0, 110)),
    ("BLACK", (26, 24, 32), 0.78, (236, 232, 245), (0, 0, 0, 120)),
    ("WHITE", (226, 228, 236), 0.62, (40, 34, 64), (255, 255, 255, 90)),
]


def font(size):
    return ImageFont.truetype(BOLD, int(size))


def shade(c, k):
    return tuple(max(0, min(255, int(v * k))) for v in c)


def light(c):
    return tuple(min(255, int(v * 1.5) + 40) for v in c)


# ---- ordered JSON (Monolith's) ---------------------------------------------------------------------------------
class Obj(list):
    def get(self, key):
        return next(v for k, v in self if k == key)

    def set(self, key, value):
        for i, (k, _) in enumerate(self):
            if k == key:
                self[i] = (k, value)
                return
        self.append((key, value))

    def has(self, key):
        return any(k == key for k, _ in self)


def loads(txt):
    return json.loads(txt, object_pairs_hook=Obj)


def dumps(v, ind=0):
    pad, pad2 = " " * ind, " " * (ind + 4)
    if isinstance(v, Obj):
        if not v:
            return "{}"
        return "{\n" + ",\n".join(pad2 + json.dumps(k) + ": " + dumps(x, ind + 4) for k, x in v) + "\n" + pad + "}"
    if isinstance(v, list):
        if not v:
            return "[]"
        return "[\n" + ",\n".join(pad2 + dumps(x, ind + 4) for x in v) + "\n" + pad + "]"
    return json.dumps(v)


def obj(d):
    if isinstance(d, Obj):
        return d
    if isinstance(d, dict):
        return Obj((k, obj(x)) for k, x in d.items())
    if isinstance(d, list):
        return [obj(x) for x in d]
    return d


def save(im, name):
    im.save(os.path.join(SKINS, name), optimize=True)
    return name


# ---- drawing: the case and the board under it --------------------------------------------------------------------
def pcb(w, h, seed=3):
    """the circuit board seen through the case: green board, gold traces, chips (a little out of focus)"""
    rnd = random.Random(seed)
    im = Image.new("RGB", (w, h), (18, 60, 40))
    d = ImageDraw.Draw(im)
    for _ in range(140):
        x, y = rnd.randrange(0, w), rnd.randrange(0, h)
        for _ in range(rnd.randint(2, 4)):
            if rnd.random() < .5:
                nx, ny = x + rnd.choice((-1, 1)) * rnd.randint(30, 220), y
            else:
                nx, ny = x, y + rnd.choice((-1, 1)) * rnd.randint(20, 120)
            d.line((x, y, nx, ny), fill=(170, 150, 70), width=rnd.choice((2, 2, 3)))
            x, y = nx, ny
        d.ellipse((x - 4, y - 4, x + 4, y + 4), fill=(200, 180, 90))
    for _ in range(14):
        x, y, cw, ch = rnd.randrange(0, w - 120), rnd.randrange(0, h - 60), rnd.randint(60, 130), rnd.randint(26, 50)
        d.rectangle((x, y, x + cw, y + ch), fill=(22, 22, 26))
        for k in range(6, cw - 4, 9):
            d.rectangle((x + k, y - 5, x + k + 4, y), fill=(190, 190, 196))
            d.rectangle((x + k, y + ch, x + k + 4, y + ch + 5), fill=(190, 190, 196))
    for _ in range(30):
        x, y = rnd.randrange(0, w), rnd.randrange(0, h)
        d.rectangle((x, y, x + 14, y + 6), fill=rnd.choice([(120, 80, 40), (40, 40, 44), (200, 200, 190)]))
    return im.filter(ImageFilter.GaussianBlur(1.6))


def case_bg(tint, opacity, seed):
    """the translucent case over the board: tint, fine horizontal ribs, a soft shine at the top"""
    board = pcb(W, H, seed)
    im = Image.blend(board, Image.new("RGB", (W, H), tint), opacity)
    ribs = Image.new("L", (W, H), 0)
    rd = ImageDraw.Draw(ribs)
    for y in range(0, H, 4):
        rd.line((0, y, W, y), fill=16)
    im = Image.composite(Image.new("RGB", (W, H), (255, 255, 255)), im, ribs)
    shine = Image.linear_gradient("L").resize((W, H)).point(lambda v: max(0, 70 - v // 2))
    return Image.composite(Image.new("RGB", (W, H), (255, 255, 255)), im, shine)


# ---- drawing: see-through keys and knobs ---------------------------------------------------------------------------
def clear_key(w, h, col, on=False, label=None, fg=(255, 255, 255), size=15, led=True, radius=7, glyph=None, stem=True, ink=(30, 24, 50)):
    """a see-through key: coloured body you can see into, the switch stem inside, lit from within when on"""
    k = S
    W2, H2 = w * k, h * k
    im = Image.new("RGBA", (W2, H2), (0, 0, 0, 0))
    sh = Image.new("L", (W2, H2), 0)
    ImageDraw.Draw(sh).rounded_rectangle((3 * k, 5 * k, W2 - 2 * k, H2 - 1), radius=radius * k, fill=120)
    im.paste(Image.new("RGBA", (W2, H2), (0, 0, 0, 255)), (0, 0), sh.filter(ImageFilter.GaussianBlur(2.5 * k)))
    box = (k, k, W2 - 3 * k, H2 - 4 * k)
    cx, cy = W2 / 2, (box[1] + box[3]) / 2
    if on:      # the light spills out round the key
        outer = Image.new("RGBA", (W2, H2), (0, 0, 0, 0))
        ImageDraw.Draw(outer).rounded_rectangle(box, radius=radius * k, fill=light(col) + (150,))
        im.alpha_composite(outer.filter(ImageFilter.GaussianBlur(4 * k)))
    body = Image.new("RGBA", (W2, H2), (0, 0, 0, 0))
    bd = ImageDraw.Draw(body)
    bd.rounded_rectangle(box, radius=radius * k, fill=(light(col) if on else col) + (225 if on else 150,))
    sw, shh = min(9 * k, W2 * 0.2), min(8 * k, H2 * 0.22)
    if stem:
        bd.rounded_rectangle((cx - sw, cy - shh * 0.7, cx + sw, cy + shh), radius=3 * k, fill=shade(col, 0.45) + (110 if on else 170,))
    im.alpha_composite(body)
    if on:
        glow = Image.new("RGBA", (W2, H2), (0, 0, 0, 0))
        ImageDraw.Draw(glow).ellipse((cx - W2 * .42, cy - H2 * .48, cx + W2 * .42, cy + H2 * .48), fill=(255, 255, 255, 140))
        im.alpha_composite(glow.filter(ImageFilter.GaussianBlur(5 * k)))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle(box, radius=radius * k, outline=light(col) + (240,), width=k)
    gl = Image.new("L", (W2, H2), 0)
    ImageDraw.Draw(gl).rounded_rectangle((box[0] + 4 * k, box[1] + 2 * k, box[2] - 4 * k, box[1] + (box[3] - box[1]) * 0.35),
                                         radius=4 * k, fill=110)
    im.paste(Image.new("RGBA", (W2, H2), (255, 255, 255, 255)), (0, 0), gl.filter(ImageFilter.GaussianBlur(1.5 * k)))
    if led:
        lx, ly = cx, box[1] + 7 * k
        if on:
            d.ellipse((lx - 6 * k, ly - 3 * k, lx + 6 * k, ly + 3 * k), fill=(255, 255, 255))
        else:
            d.ellipse((lx - 5 * k, ly - 2 * k, lx + 5 * k, ly + 2 * k), fill=(255, 255, 255, 70))
    ty = cy + (3 * k if led else 0)
    if label:
        f = font(size * k)
        d.text((cx + k, ty + k), label, font=f, fill=(0, 0, 0, 100), anchor="mm")
        d.text((cx, ty), label, font=f, fill=fg, anchor="mm")
    r = 10 * k
    if glyph == "note":         # a big solid dot
        d.ellipse((cx - r, ty - r, cx + r, ty + r), fill=ink)
    elif glyph == "tie":        # a thick ring hanging on a line from the step before
        d.line((box[0], ty, cx - r, ty), fill=ink, width=4 * k)
        d.ellipse((cx - r, ty - r, cx + r, ty + r), outline=ink, width=4 * k)
    elif glyph == "rest":       # a long flat dash
        d.line((cx - 14 * k, ty, cx + 14 * k, ty), fill=ink, width=4 * k)
    elif glyph in ("left", "right"):
        q = 6 * k
        pts = ((cx - q, ty), (cx + q * .8, ty - q), (cx + q * .8, ty + q)) if glyph == "left" else ((cx + q, ty), (cx - q * .8, ty - q), (cx - q * .8, ty + q))
        d.polygon(pts, fill=fg)
    return im.resize((w, h), Image.LANCZOS)


def pair(stem, w, h, col, label=None, size=15, led=True, fg=(255, 255, 255), glyph=None):
    on = clear_key(w, h, col, True, label, fg, size, led, glyph=glyph)
    off = clear_key(w, h, col, False, label, fg, size, led, glyph=glyph)
    return save(on, stem + "_on.png"), save(off, stem + "_off.png")


def knob_strip(size, col, bipolar):
    """a see-through knob: coloured skirt you can see into, a white index, a glossy dome; 127 frames"""
    name = "ar_knob%d_%02x%02x%02x%s.png" % (size, col[0], col[1], col[2], "_bi" if bipolar else "")
    if os.path.exists(os.path.join(SKINS, name)):
        return name
    k = 4
    n = size * k
    c = n / 2
    base = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(base)
    for i in range(11):
        a = math.radians(-135 + 27 * i)
        d.line((c + math.sin(a) * n * .45, c - math.cos(a) * n * .45, c + math.sin(a) * n * .5, c - math.cos(a) * n * .5),
               fill=(255, 255, 255, 255) if (bipolar and i == 5) else (235, 230, 245, 200), width=k + (k if bipolar and i == 5 else 0))
    sh = Image.new("L", (n, n), 0)
    ImageDraw.Draw(sh).ellipse((n * .14, n * .17, n * .9, n * .93), fill=150)
    base.paste(Image.new("RGBA", (n, n), (0, 0, 0, 255)), (0, 0), sh.filter(ImageFilter.GaussianBlur(n * .03)))
    body = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    bd = ImageDraw.Draw(body)
    bd.ellipse((n * .12, n * .12, n * .88, n * .88), fill=col + (170,))
    for i in range(30):
        a = math.radians(i * 12)
        bd.line((c + math.sin(a) * n * .3, c - math.cos(a) * n * .3, c + math.sin(a) * n * .37, c - math.cos(a) * n * .37),
                fill=shade(col, .6) + (140,), width=k)
    base.alpha_composite(body)
    rim = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    ImageDraw.Draw(rim).ellipse((n * .12, n * .12, n * .88, n * .88), outline=light(col) + (235,), width=k)
    hl = Image.new("L", (n, n), 0)
    ImageDraw.Draw(hl).ellipse((n * .26, n * .2, n * .56, n * .4), fill=130)
    hl = hl.filter(ImageFilter.GaussianBlur(n * .03))
    frames = 127
    strip = Image.new("RGBA", (size, size * frames), (0, 0, 0, 0))
    for f in range(frames):
        im = base.copy()
        a = math.radians(-135 + 270 * f / (frames - 1))
        ImageDraw.Draw(im).line((c + math.sin(a) * n * .06, c - math.cos(a) * n * .06, c + math.sin(a) * n * .34, c - math.cos(a) * n * .34),
                                fill=(255, 255, 255, 255), width=int(n * .05))
        im.alpha_composite(rim)
        im.paste(Image.new("RGBA", (n, n), (255, 255, 255, 255)), (0, 0), hl)
        strip.paste(im.resize((size, size), Image.LANCZOS), (0, f * size))
    return save(strip, name)


def scope_strip(col_w, h, levels):
    """a column of the oscilloscope's trace: frame k = a short glowing dash at level k (0 bottom)"""
    s = 3
    st = Image.new("RGBA", (col_w, h * levels), (0, 0, 0, 0))
    for k in range(levels):
        y = (6 + (1 - k / (levels - 1)) * (h - 12)) * s
        lay = Image.new("RGBA", (col_w * s, h * s), (0, 0, 0, 0))
        ImageDraw.Draw(lay).rounded_rectangle((0, y - 2.4 * s, col_w * s, y + 2.4 * s), radius=2.4 * s, fill=LCD_FG + (255,))
        im = Image.blend(Image.new("RGBA", lay.size, (0, 0, 0, 0)), lay.filter(ImageFilter.GaussianBlur(3 * s)), 0.8)
        im.alpha_composite(lay)
        ImageDraw.Draw(im).line((s, y, col_w * s - s, y), fill=(235, 255, 225, 255), width=s)
        st.paste(im.resize((col_w, h), Image.LANCZOS), (0, k * h))
    return save(st, "ar_scope.png")


def light_strip(xs, w_cell, total_w, h):
    """17 frames: no light, then the light on step 1..16 (number + a small white LED)"""
    strip = Image.new("RGBA", (total_w, h * 17), (0, 0, 0, 0))
    for k in range(17):
        im = Image.new("RGBA", (total_w * S, h * S), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        for st in range(16):
            lit = k == st + 1
            cx = (xs[st] + w_cell / 2) * S
            d.text((cx - 12 * S, h * S / 2), str(st + 1), font=font(14 * S), fill=(255, 255, 255) if lit else (225, 220, 240), anchor="mm",
                   stroke_width=2 * S, stroke_fill=(30, 24, 44))      # (a dark rim: readable on every case, the white one too)
            r, lx = 6 * S, cx + 12 * S
            if lit:
                d.ellipse((lx - r - 4 * S, h * S / 2 - r - 4 * S, lx + r + 4 * S, h * S / 2 + r + 4 * S), fill=(255, 255, 255, 110))
            d.ellipse((lx - r, h * S / 2 - r, lx + r, h * S / 2 + r), fill=(255, 255, 255) if lit else (0, 0, 0, 90),
                      outline=(30, 24, 44, 220), width=2 * S)
        strip.paste(im.resize((total_w, h), Image.LANCZOS), (0, k * h))
    return save(strip, "ar_light.png")


def meter_imgs(w, h):
    out = []
    for kind in ("off", "peak", "rms"):
        im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        n = 24
        for k in range(n):
            y1 = h - 3 - k * (h - 6) / n
            y0 = y1 - (h - 6) / n + 2
            if kind == "off":
                col = (40, 60, 44)
            else:
                col = (255, 80, 70) if k >= 21 else (255, 210, 70) if k >= 17 else LCD_FG
                if kind == "rms":
                    col = shade(col, .6)
            d.rectangle((3, y0, w - 3, y1), fill=col + (255,))
        out.append(save(im, "ar_meter_%s.png" % kind))
    return out


# ---- TUI entries -----------------------------------------------------------------------------------------------
def P(i):
    return "Parameter %d" % i


def entry(name, wtype, data, x, y, w, h, remap=None, focus="No"):
    return obj({"version": 2, "componentData": {"version": 1, "name": name, "type": wtype, "data": data},
                "handle remapping": {"version": 1, "map": [{"key": "Data", "value": remap}] if remap else []},
                "bounds": {"version": 1, "acceptsHWFocus": focus, "showWhenDataModelInvalid": "Show",
                           "whenVisible": "Always", "boundsType": "Absolute", "bounds": "%d %d %d %d" % (x, y, w, h)}})


def image(name, fname, x, y, w, h):
    return entry(name, "Image", {"version": 2, "imageType": "Regular", "colour": "0", "image": fname}, x, y, w, h)


def film(name, fname, frames, handle, x, y, w, h):
    return entry(name, "Image", {"version": 2, "imageType": "FilmStrip", "colour": "0", "image": fname,
                                 "numFrames": frames, "handleName": handle}, x, y, w, h)


def button(name, imgs, handle, x, y, w, h, bid=1, group=1):
    return entry(name, "Button", {"version": 2, "onImage": imgs[0], "offImage": imgs[1], "buttonId": bid,
                                  "numButtonsInGroup": group, "handleName": handle, "gestureBehaviour": "Instant"}, x, y, w, h)


def only_when(e, handle):
    """show an entry only while a handle is valid (IndexedEnabling/<i>/<n>/<handle>: while that choice is i)"""
    b = e.get("bounds")
    b.set("version", 2)
    b.set("showWhenDataModelInvalid", "Hide")
    b.append(("additionalInvalidatingHandles", [handle]))
    return e


def label_style(size, colour):
    return {"version": 1, "font": {"version": 1, "name": "Titillium Web", "style": "Regular", "height": float(size)},
            "colour": colour, "justification": "horizontallyCentred verticallyCentred", "case": "Original"}


COMPS = {}     # component key -> (w, h)


def knob_comp(size, col, bipolar=False, qlink=False, lcd=False):
    """one of our components: a knob over its value (green on a display for the notes), double tap = value overlay"""
    key = "ar knob %d %02x%02x%02x%s%s%s" % (size, col[0], col[1], col[2], " bi" if bipolar else "", " q" if qlink else "", " lcd" if lcd else "")
    if key in COMPS:
        return key
    w = max(size + 12, 64)
    h = size + (34 if lcd else 26)
    acts = ([{"version": 1, "onAction": "Mouse Down", "handler": "Q-Link", "handleName": "Data", "additionalData": ""}] if qlink else []) + \
           [{"version": 1, "onAction": "Double Click", "handler": "Show Overlay", "handleName": "Data",
             "additionalData": "knob overlay bipolar" if bipolar else "knob overlay"},
            {"version": 1, "onAction": "Enter Pressed", "handler": "Show Overlay", "handleName": "Data",
             "additionalData": "knob overlay bipolar" if bipolar else "knob overlay"}]
    focus = entry("focus", "Focus", {"version": 1, "backgroundColour": "19ffffff", "outlineColour": "ffffffff",
                                     "backgroundInset": 1.0, "outlineThickness": 1.0}, 0, 0, w, h)
    focus.get("bounds").set("whenVisible", "WhenFocussed")
    knob = entry("knob", "Knob", {"version": 2, "knobType": "FilmStrip", "filmStrip": knob_strip(size, col, bipolar),
                                  "numFrames": 127, "invert": False, "handleName": "Data"}, (w - size) // 2, 0, size, size)
    if lcd:
        value = entry("value", "Label", {"version": 1, "textStyle": label_style(21, "ffbeff96"), "type": "Value", "handleName": "Data"},
                      (w - 52) // 2, size + 5, 52, 26)
    else:
        value = entry("value", "Label", {"version": 1, "textStyle": label_style(16, "ffffffff"), "type": "Value", "handleName": "Data"},
                      0, size + 3, w, 21)
    COMPS[key] = (w, h, obj({"key": key, "value": {
        "version": 2, "actions": acts,
        "backgroundData": {"version": 1, "focussed": {"version": 1, "colour": "00000000", "image": ""},
                           "unfocussed": {"version": 1, "colour": "00000000", "image": ""}},
        "ignoreMousePresses": False, "disableCoarseDataWheel": False,
        "componentsData": [focus, knob, value]}}))
    return key


class Page:
    """one tab: its entries, and what is drawn into its five backgrounds (captions, plates, value pills)"""

    def __init__(self, name):
        self.name, self.comps, self.decor = name, [], []

    def add(self, e):
        self.comps.append(e)
        return e

    def caption(self, x, y, text, size=13, anchor="la"):
        self.decor.append(("text", x, y, text, size, anchor))

    def plate(self, box, title=None, radius=12):
        self.decor.append(("plate", box, radius))
        if title:
            self.caption(box[0] + 12, box[1] + 8, title, 15)

    def knob(self, name, param, x, y, size, col, bipolar=False, caption=None, lcd=False, qlink=False):
        key = knob_comp(size, col, bipolar, qlink, lcd)
        w, h, _ = COMPS[key]
        if caption:
            self.caption(x + w / 2, y - 16, caption, 12, "ma")
        if lcd:
            self.decor.append(("lcd", (x + (w - 54) / 2, y + size + 4, x + (w + 54) / 2, y + size + 32)))
        else:
            self.decor.append(("pill", (x + 4, y + size + 3, x + w - 4, y + size + 24)))
        return self.add(entry(name, key, {"version": 1, "handleName": "Data"}, x, y, w, h, remap=P(param), focus="Yes"))

    def backgrounds(self, case_param, seed):
        """the five case colours of this page as one film strip on Case (a frame each)"""
        frames = []
        for ci, (cname, tint, op, ink, platecol) in enumerate(CASES):
            bg = case_bg(tint, op, seed).convert("RGBA")
            ov = Image.new("RGBA", (W, H), (0, 0, 0, 0))
            d = ImageDraw.Draw(ov)
            for item in self.decor:
                if item[0] == "plate":
                    _, box, r = item
                    d.rounded_rectangle(box, radius=r, fill=platecol, outline=(255, 255, 255, 130) if ci != 4 else (60, 50, 90, 140), width=2)
                elif item[0] == "pill":
                    d.rounded_rectangle(item[1], radius=8, fill=(0, 0, 0, 120))
                elif item[0] == "lcd":
                    d.rounded_rectangle(item[1], radius=5, fill=LCD_BG + (255,), outline=(120, 140, 120, 255))
                elif item[0] == "line":
                    d.line(item[1], fill=(255, 255, 255, 110) if ci != 4 else (60, 50, 90, 120), width=2)
                elif item[0] == "window":
                    x0, y0, x1, y1 = item[1]
                    d.rounded_rectangle((x0, y0, x1, y1), radius=14, fill=(30, 26, 34, 255), outline=(255, 255, 255, 150), width=2)
                    d.rounded_rectangle((x0 + 12, y0 + 12, x1 - 12, y1 - 12), radius=8, fill=(14, 26, 16, 255))
                    for kk in range(11):
                        xx = item[2][0] + (item[2][2] - item[2][0]) * kk / 10
                        d.line((xx, item[2][1], xx, item[2][3]), fill=(30, 60, 36, 255))
                    for kk in range(7):
                        yy = item[2][1] + (item[2][3] - item[2][1]) * kk / 6
                        d.line((item[2][0], yy, item[2][2], yy), fill=(30, 60, 36, 255))
            for item in self.decor:
                if item[0] == "text":
                    _, x, y, text, size, anchor = item
                    d.text((x, y), text, font=font(size), fill=ink + (255,), anchor=anchor)
                elif item[0] == "lcdtext":
                    _, x, y, text, size, anchor = item
                    d.text((x, y), text, font=font(size), fill=LCD_FG + (255,), anchor=anchor)
            d.text((W - 14, H - 12), "PLASTIC ACID  ·  GONZI AUDIO", font=font(12), fill=ink + (200,), anchor="rd")
            bg.alpha_composite(ov)
            frames.append(bg.convert("RGB"))
        strip = Image.new("RGB", (W, H * len(frames)))
        for i, f in enumerate(frames):
            strip.paste(f, (0, i * H))
        fname = "bg_%s.jpg" % self.name.lower()
        strip.save(os.path.join(SKINS, fname), quality=84)
        return [film("case", fname, len(frames), P(case_param), 0, 0, W, H)]


# ---- the pages -------------------------------------------------------------------------------------------------
# One MPC tab holds the three pages: each page's entries show while Page = its number (IndexedEnabling, ANDed with
# any condition of their own: Beat & Dungeon does the same on the One). The plugin knows the page shown, so the
# sixteen Q-Link relays turn what that page is about. The page keys sit in a bar at the bottom of every page.
BAR_Y, BAR_H = 584, 40
PAGE_NAMES = ("SEQUENCE", "SOUND", "MORE")


def col_x(st):
    return 112 + st * 72 + (st // 4) * 8


def page_bar(pg, p):
    for i, lab in enumerate(PAGE_NAMES):
        pg.add(button("page %s" % lab, pair("page%d" % i, 190, BAR_H, SMOKE, lab, 16), P(p["Page"]), 12 + i * 198, BAR_Y, 190, BAR_H, i, 3))
    pg.caption(624, BAR_Y + 4, "Q-LINKS: they turn what this page is about", 11)
    pg.caption(624, BAR_Y + 20, "(the 16 notes here, the classic knobs on SOUND)", 11)


def page_sequence(p):
    pg = Page("SEQUENCE")
    pg.caption(12, 5, "PATTERN")
    for n in range(8):
        pg.add(button("pattern %d" % (n + 1), pair("pat%d" % (n + 1), 46, 46, SMOKE, str(n + 1), 18), P(p["Pattern"]),
                      12 + n * 50, 22, 46, 46, n, 8))
    pg.caption(430, 5, "PLAY")
    x = 430
    for lab, w, val in (("STOP", 64, 0), ("MPC", 64, 2), ("FREE", 70, 3), ("PAD", 60, 1)):     # Seq: Off, Keys, Song, Free
        pg.add(button("play %s" % lab, pair("play%d" % val, w, 46, SMOKE, lab), P(p["Seq"]), x, 22, w, 46, val, 4))
        x += w + 4
    pg.knob("swing", p["Swing"], 694, 22, 40, TANGERINE, caption="SWING")
    pg.knob("steps", p["Steps"], 768, 22, 40, TANGERINE, caption="STEPS")
    pg.add(button("random", pair("random", 124, 46, TANGERINE, "RANDOM", 16, led=False), P(p["Random"]),
                  856, 22, 124, 46))
    pg.add(button("clear", pair("clear", 112, 46, STRAW, "CLEAR", 15, led=False), P(p["Clear"]),
                  986, 22, 112, 46))
    pg.caption(1112, 14, "MPC: with the MPC's PLAY", 11)
    pg.caption(1112, 29, "FREE: plays right now", 11)
    pg.caption(1112, 44, "PAD: while a pad is held", 11)
    pg.caption(1112, 59, "CLEAR: empties the pattern", 11)
    pg.caption(12, 81, "SHIFT ALL STEPS")
    x = 12
    pg.add(button("shl", pair("shl", 56, 38, SMOKE, None, 14, led=False, glyph="left"), P(p["Shift <"]), 12, 98, 56, 38))
    pg.add(button("shr", pair("shr", 56, 38, SMOKE, None, 14, led=False, glyph="right"), P(p["Shift >"]), 72, 98, 56, 38))
    pg.add(button("copy", pair("copy", 84, 38, SMOKE, "COPY", 14, led=False), P(p["Copy"]), 146, 98, 84, 38))
    pg.add(button("paste", pair("paste", 84, 38, SMOKE, "PASTE", 14, led=False), P(p["Paste"]), 234, 98, 84, 38))
    pg.add(button("write", pair("write", 96, 38, SMOKE, "WRITE", 14), P(p["Write"]), 322, 98, 96, 38))
    pg.caption(430, 81, "STEP SIZE")
    for i, lab in enumerate(("1/8", "1/8T", "1/16", "1/16T", "1/32")):
        pg.add(button("rate %s" % lab, pair("rate%d" % i, 58, 38, SMOKE, lab, 13), P(p["Rate"]), 430 + i * 62, 98, 58, 38, i, 5))
    pg.caption(756, 96, "< > : move the whole pattern one step left / right", 12)
    pg.caption(756, 112, "COPY, choose a pattern, PASTE : copies it there", 12)
    pg.caption(756, 128, "WRITE : play the notes on the pads, one per step", 12)
    # the grid
    pg.plate((8, 144, W - 8, 528))
    for name, y in (("NOTE", 186), ("UP", 290), ("DOWN", 332), ("ACC", 374), ("SLIDE", 416), ("TIME", 458), ("END", 501)):
        pg.caption(18, y, name, 15, "lm")
    for g in (1, 2, 3):
        xg = col_x(4 * g) - 6
        pg.decor.append(("line", (xg, 152, xg, 520)))
    xs = [col_x(st) - col_x(0) for st in range(16)]
    total = col_x(15) + 64 - col_x(0)
    pg.add(film("light", light_strip(xs, 64, total, 22), 17, P(p["Pos"]), col_x(0), 149, total, 22))
    end_keys = (save(clear_key(64, 30, TANGERINE, True, "END", size=12, led=False), "end_on.png"),
                save(clear_key(64, 30, SMOKE, False, led=False), "end_off.png"))
    # TIME: three looks that cannot be mixed up: a white key with a big dot (note), an orange key with a ring on a
    # line (tie: the note before goes on), a dark key with a pale dash (rest)
    time_keys = {"note": save(clear_key(64, 38, MILK, True, led=False, glyph="note", stem=False), "time_note.png"),
                 "tie": save(clear_key(64, 38, TANGERINE, True, led=False, glyph="tie", stem=False, ink=(40, 20, 0)), "time_tie.png"),
                 "rest": save(clear_key(64, 38, SMOKE, False, led=False, glyph="rest", stem=False, ink=(200, 196, 214)), "time_rest.png")}
    for st in range(16):
        x, n, col = col_x(st), st + 1, BEATS[st // 4]
        pg.knob("note %d" % n, p["S%d Note" % n], x, 174, 50, col, lcd=True)
        oc = P(p["S%d Oct" % n])
        up, down = pair("up%d" % (st // 4), 64, 38, col), pair("down%d" % (st // 4), 64, 38, col)
        for v, lit, bid in ((0, False, 2), (1, False, 2), (2, True, 1)):        # Oct: 0 down, 1 mid, 2 up
            pg.add(only_when(button("up %d %d" % (n, v), (up[0], up[0]) if lit else (up[1], up[1]), oc, x, 271, 64, 38, bid, 3),
                             "IndexedEnabling/%d/3/%s" % (v, oc)))
        for v, lit, bid in ((1, False, 0), (2, False, 0), (0, True, 1)):
            pg.add(only_when(button("down %d %d" % (n, v), (down[0], down[0]) if lit else (down[1], down[1]), oc, x, 313, 64, 38, bid, 3),
                             "IndexedEnabling/%d/3/%s" % (v, oc)))
        pg.add(button("acc %d" % n, pair("acc", 64, 38, STRAW), P(p["S%d Acc" % n]), x, 355, 64, 38))
        pg.add(button("slide %d" % n, pair("slide%d" % (st // 4), 64, 38, col), P(p["S%d Slide" % n]), x, 397, 64, 38))
        tm = P(p["S%d Time" % n])
        for v, (gl, nxt) in enumerate((("note", 1), ("tie", 2), ("rest", 0))):
            im = time_keys[gl]
            pg.add(only_when(button("time %d %s" % (n, gl), (im, im), tm, x, 439, 64, 38, nxt, 3), "IndexedEnabling/%d/3/%s" % (v, tm)))
        pg.add(button("end %d" % n, end_keys, P(p["Steps"]), x, 486, 64, 30, st, 16))
    pg.caption(112, 538, "TIME:  white ●  note    orange ○  tie (the note before goes on)    dark –  rest      touch to change", 12)
    pg.caption(112, 556, "NOTE: turn the knob or a Q-Link (bank 1 = steps 1-4 ...)    UP / DOWN: the octave    END: the last step", 12)
    page_bar(pg, p)
    return pg


def page_son(p):
    pg = Page("SOUND")
    sx0, sy0, sx1, sy1 = 30, 28, 540, 178
    pg.decor.append(("window", (10, 10, 640, 196), (sx0, sy0, sx1, sy1)))
    pg.decor.append(("lcdtext", 36, 32, "SCOPE", 12, "la"))
    pg.decor.append(("lcdtext", 588, 32, "LEVEL", 11, "ma"))
    pitch = (sx1 - sx0) / 128.0
    scope = scope_strip(10, sy1 - sy0, 64)
    for j in range(128):
        pg.add(film("scope %d" % (j + 1), scope, 64, P(p["Scope %d" % (j + 1)]), round(sx0 + j * pitch - (10 - pitch) / 2), sy0, 10, sy1 - sy0))
    off, peak, rms = meter_imgs(36, 128)
    pg.add(entry("meter", "Meter", {"version": 3, "direction": "Up", "invert": False, "inactiveImage": off, "peakImage": peak,
                                    "rmsImage": rms, "peakHandle": P(p["Level"]), "rmsHandle": P(p["Level"]),
                                    "peakHoldHandle": "Hold/" + P(p["Level"]), "peakHoldSize": 5, "peakHoldColour": "ffffffff"},
                 570, 50, 36, 128))
    pg.caption(660, 12, "WAVE")
    for i, lab in enumerate(("SAW", "SQUARE")):
        pg.add(button("wave %s" % lab, pair("wave%d" % i, 96, 46, LIME, lab), P(p["Wave"]), 660 + i * 100, 30, 96, 46, i, 2))
    pg.knob("octave", p["Octave"], 896, 32, 60, MILK, True, "OCTAVE")
    pg.knob("tune", p["Tune"], 1016, 32, 60, MILK, True, "TUNE")
    pg.knob("master", p["Master"], 1136, 32, 60, MILK, False, "MASTER")
    pg.add(button("auto gain", pair("autogain", 120, 46, LIME, "AUTO GAIN", 14), P(p["Auto Gain"]), 660, 130, 120, 46))
    pg.caption(790, 140, "keeps the same loudness", 11)
    pg.caption(790, 155, "when you turn the drive up", 11)
    pg.plate((10, 204, 630, 384), "FILTER")
    for i, (prm, cap) in enumerate((("Cutoff", "CUTOFF"), ("Reso", "RESONANCE"), ("Env Mod", "ENV MOD"), ("Decay", "DECAY"))):
        pg.knob(prm, p[prm], int(10 + 155 * (i + .5) - 42), 252, 72, BONDI, caption=cap)
    pg.plate((640, 204, 1270, 384), "ACCENT  ·  SLIDE  ·  ECHO")
    for i, (prm, cap) in enumerate((("Accent", "ACCENT"), ("Acc Decay", "ACC DECAY"), ("Slide", "SLIDE"),
                                    ("Delay Mix", "ECHO"), ("Delay Fdbk", "FEEDBACK"))):
        pg.knob(prm, p[prm], int(640 + 126 * (i + .5) - 42), 252, 72, GRAPE, caption=cap)
    pg.plate((10, 392, 1270, 576), "PEDAL")
    # Drive Type values (Plastic Acid 1.0.0): Off 0, Soft 1, Rodent 2, Orange 3, Fuzz 4, Crush 5
    for i, lab in enumerate(("OFF", "SOFT", "RODENT", "ORANGE", "FUZZ", "CRUSH")):
        pg.add(button("drive %s" % lab, pair("drv%d" % i, 90, 50, STRAW if i else SMOKE, lab, 14), P(p["Drive Type"]),
                      20 + i * 96, 424, 90, 50, i, 6))
    pg.caption(20, 488, "pick a pedal, then set GAIN, TONE and MIX   (RODENT and ORANGE: circuit models from Monolith)", 12)
    pg.caption(20, 506, "MIX: blends it with the clean sound (keeps the low end)", 12)
    for i, (prm, cap, bi) in enumerate((("Drive", "GAIN", False), ("Dist Tone", "TONE", True), ("Dist Mix", "MIX", False))):
        pg.knob(prm, p[prm], 630 + i * 136, 438, 80, STRAW, bi, cap)
    pg.caption(1060, 400, "ECHO TIME", 13)
    for i, lab in enumerate(("1/16", "1/8T", "1/8", "1/8.", "1/4")):
        pg.add(button("delay %s" % lab, pair("dly%d" % i, 62, 46, GRAPE, lab, 13), P(p["Delay Time"]),
                      1060 + (i % 3) * 68, 424 + (i // 3) * 54, 62, 46, i, 5))
    page_bar(pg, p)
    return pg


def page_plus(p):
    pg = Page("MORE")
    bands = [
        ("WHAT RANDOM WRITES  ·  NOTE LENGTH  ·  ACCENT FROM PADS", 6, TANGERINE,
         [("Root", "ROOT", 0), ("Scale", "SCALE", 0), ("Base Oct", "OCTAVE", 0), ("Oct Range", "RANGE", 0), ("Density", "DENSITY", 0),
          ("Seq Accent", "ACCENTS", 0), ("Seq Slide", "SLIDES", 0), ("Gate", "GATE", 0), ("Acc Vel", "ACC VEL", 0)]),
        ("OSCILLATOR  ·  FILTER", 144, BONDI,
         [("Blend", "BLEND", 0), ("Pulse W", "PULSE W", 0), ("Sub", "SUB", 0), ("Sub Oct", "SUB OCT", 0), ("Noise", "NOISE", 0),
          ("Cut Shift", "CUT SHIFT", 1), ("Key Track", "KEY TRACK", 0), ("Filter FM", "FILTER FM", 0), ("Low Cut", "LOW CUT", 0),
          ("Acc Sweep", "ACC SWEEP", 0), ("Analog", "ANALOG", 0)]),
        ("ENVELOPES  ·  LFO", 282, GRAPE,
         [("Env Attack", "ENV ATTACK", 0), ("Amp Attack", "AMP ATTACK", 0), ("Amp Decay", "AMP DECAY", 0), ("Release", "RELEASE", 0),
          ("LFO Shape", "LFO SHAPE", 0), ("LFO Sync", "LFO SYNC", 0), ("LFO Rate", "LFO RATE", 0), ("LFO Div", "LFO DIV", 0),
          ("LFO>Cut", "LFO > CUT", 0), ("LFO>Pitch", "LFO > PITCH", 0), ("LFO>PW", "LFO > PW", 0)]),
    ]
    for title, y, col, knobs in bands:
        pg.plate((8, y, W - 8, y + 130), title)
        for i, (prm, cap, bi) in enumerate(knobs):
            pg.knob(prm, p[prm], 18 + i * 92, y + 46, 52, col, bool(bi), cap)
    pg.plate((8, 420, W - 8, 576), "CASE  :  the colour of the screen (programs leave it alone)")
    for i, (cname, tint, *_rest) in enumerate(CASES):
        fg = (40, 34, 64) if i == 4 else (255, 255, 255)
        pg.add(button("case %s" % cname, pair("case%d" % i, 150, 64, tint, cname, 17, fg=fg), P(p["Case"]), 24 + i * 166, 466, 150, 64, i, 5))
    pg.caption(870, 470, "Double tap a knob: its value, large.", 12)
    pg.caption(870, 490, "The Q-Links turn what the page shown is about.", 12)
    page_bar(pg, p)
    return pg


def qlinks(p):
    q = {"Q-Link %d" % (i + 1): p["Q%d" % (i + 1)] for i in range(16)}
    return obj({"version": 4, "info": {"version": 1, "type": "CompleteDescription"},
                "Screen Mode Q-Links": {"version": 4, "map": [{"Tab": 1, "SubTab": 1, "Bank Direction": "Row", "Q-Links": q}]},
                "Program Mode Q-Links": q})


def build_skin():
    params = os.path.join(PROJ, "build", "params.json")
    if not os.path.isfile(params):
        sys.exit("make_skin: build the plugin once first (build/params.json is missing)")
    plist = json.load(open(params))["params"]
    p = {q["name"]: q["index"] for q in plist}
    for n in ["Case", "Page", "Q16", "Scope 128", "S16 Time", "Random", "Seq", "Pos"]:
        if n not in p:
            sys.exit("make_skin: parameter %r missing: build Plastic Acid first" % n)
    tmp = os.path.join(PROJ, "build", "skin-gen")
    shutil.rmtree(tmp, ignore_errors=True)
    subprocess.check_call([sys.executable, os.path.join(SDK, "tools", "gen_ui.py"), "--params", params, "--ui",
                           os.path.join(PROJ, "ui.json"), "--out", tmp, "--kit-cache", os.path.join(PROJ, "build")])
    shutil.rmtree(SKINS, ignore_errors=True)
    os.makedirs(SKINS)
    tui = loads(open(os.path.join(tmp, "TUI.json"), encoding="utf-8").read())
    print("make_skin: drawing (the knobs take a moment)")
    pages = [page_sequence(p), page_son(p), page_plus(p)]
    comps = []
    for i, pg in enumerate(pages):          # one tab: each page's entries while Page = i (ANDed with their own conditions)
        cond = "IndexedEnabling/%d/3/%s" % (i, P(p["Page"]))
        for e in pg.backgrounds(p["Case"], 3 + 7 * i) + pg.comps:
            b = e.get("bounds")
            if b.has("additionalInvalidatingHandles"):
                b.get("additionalInvalidatingHandles").insert(0, cond)
            else:
                only_when(e, cond)
            comps.append(e)
    root = obj({"version": 4, "actions": [],
                "backgroundData": {"version": 1, "focussed": {"version": 1, "colour": "ff282430", "image": ""},
                                   "unfocussed": {"version": 1, "colour": "ff282430", "image": ""}},
                "ignoreMousePresses": False, "disableCoarseDataWheel": False, "hideQLinkBounds": True})
    root.append(("componentsData", comps))
    t = obj({"version": 1, "tabName": "PLASTIC ACID", "fnKeyIndex": 0, "fnKeySubIndex": 0})
    t.append(("componentDefinition", root))
    t.append(("qlinkBoundsData", []))
    tabs = [t]
    pd = tui.get("pageData")
    pd.get("componentDefinitions").get("localComponentDefinitions").extend(v[2] for v in COMPS.values())
    pd.set("tabs", tabs)
    open(os.path.join(SKINS, "TUI.json"), "w", encoding="utf-8").write(dumps(tui) + "\n")
    open(os.path.join(SKINS, "Q-Links.json"), "w", encoding="utf-8").write(dumps(qlinks(p)) + "\n")
    for f in os.listdir(tmp):       # the generator's images, so its shared definitions find every file they name
        if f.endswith(".png") and not os.path.exists(os.path.join(SKINS, f)):
            shutil.copy(os.path.join(tmp, f), SKINS)
    size = sum(os.path.getsize(os.path.join(SKINS, f)) for f in os.listdir(SKINS))
    print("make_skin: skins/ written (%d files, %.1f MB)" % (len(os.listdir(SKINS)), size / 1e6))
    return p, plist


# ---- preview: what the MPC should show ------------------------------------------------------------------------------
def preview(prefix, p, plist, case_index=1):
    vals = {q["index"]: q["default"] for q in plist}
    disp = {q["index"]: q["display"] for q in plist}
    vals[p["Pos"]] = 5 / 16.0
    vals[p["Seq"]] = 1.0
    vals[p["Case"]] = case_index / 4.0
    vals[p["S2 Oct"]] = 1.0
    vals[p["S3 Time"]] = 0.5
    vals[p["S4 Time"]] = 0.5
    vals[p["Level"]] = 0.7
    vals[p["Drive Type"]] = 7 / 7.0
    vals[p["Drive"]] = 0.62
    for j in range(128):
        t = j / 127 * 2
        v = sum(math.sin(math.tau * h * t) / h * (0.62 ** h) * (2.6 if h == 4 else 1) for h in range(1, 10)) * 0.95
        vals[p["Scope %d" % (j + 1)]] = (max(-1, min(1, v)) + 1) / 2
    names = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B", "C'"]
    for st in range(16):
        disp[p["S%d Note" % (st + 1)]] = names[int(round(vals[p["S%d Note" % (st + 1)]] * 12))]
    tui = loads(open(os.path.join(SKINS, "TUI.json"), encoding="utf-8").read())
    defs = {kv.get("key"): kv.get("value") for kv in tui.get("pageData").get("componentDefinitions").get("localComponentDefinitions")}

    def pnum(h):
        h = h.replace("ResetOnGestureEnd/", "").replace("Hold/", "")
        return int(h.split()[-1]) if h.startswith("Parameter") else None

    def draw(im, comps, ox, oy, data_param=None):
        for e in comps:
            cd, bd = e.get("componentData"), e.get("bounds")
            hidden = False
            if bd.has("additionalInvalidatingHandles"):
                for hnd in bd.get("additionalInvalidatingHandles"):
                    _, i, n, rest = hnd.split("/", 3)
                    hidden |= int(round(vals.get(pnum(rest), 0) * (int(n) - 1))) != int(i)
            if hidden:
                continue
            x, y, w, h = (int(v) for v in bd.get("bounds").split())
            x, y = x + ox, y + oy
            typ, data = cd.get("type"), cd.get("data")
            if typ == "Image":
                src = Image.open(os.path.join(SKINS, data.get("image"))).convert("RGBA")
                if data.get("imageType") == "FilmStrip":
                    n = data.get("numFrames")
                    fh = src.height // n
                    k = int(round(vals.get(pnum(data.get("handleName")), 0) * (n - 1)))
                    src = src.crop((0, k * fh, src.width, (k + 1) * fh))
                if src.size != (w, h):
                    src = src.resize((w, h))
                im.alpha_composite(src, (x, y))
            elif typ == "Button":
                v = vals.get(pnum(data.get("handleName")), 0)
                n = data.get("numButtonsInGroup")
                on = (v >= 0.5) if n == 1 else (int(round(v * (n - 1))) == data.get("buttonId"))
                im.alpha_composite(Image.open(os.path.join(SKINS, data.get("onImage" if on else "offImage"))).convert("RGBA"), (x, y))
            elif typ == "Knob":
                src = Image.open(os.path.join(SKINS, data.get("filmStrip"))).convert("RGBA")
                n = data.get("numFrames")
                fh = src.height // n
                k = int(round(vals.get(data_param, 0) * (n - 1)))
                im.alpha_composite(src.crop((0, k * fh, src.width, (k + 1) * fh)), (x, y))
            elif typ == "Meter":
                off = Image.open(os.path.join(SKINS, data.get("inactiveImage"))).convert("RGBA")
                pk = Image.open(os.path.join(SKINS, data.get("peakImage"))).convert("RGBA")
                im.alpha_composite(off, (x, y))
                cut = int(h * (1 - vals.get(pnum(data.get("peakHandle")), 0)))
                im.alpha_composite(pk.crop((0, cut, w, h)), (x, y + cut))
            elif typ == "Label" and data.get("type") == "Value":
                col = data.get("textStyle")["colour"] if isinstance(data.get("textStyle"), dict) else data.get("textStyle").get("colour")
                rgb = tuple(int(col[i:i + 2], 16) for i in (2, 4, 6))
                ImageDraw.Draw(im).text((x + w // 2, y + h // 2), disp.get(data_param, ""), font=font(15), fill=rgb, anchor="mm")
            elif typ in defs:
                draw(im, defs[typ].get("componentsData"), x, y, pnum(e.get("handle remapping").get("map")[0].get("value")))

    outs = []
    t = tui.get("pageData").get("tabs")[0]
    for pi, pname in enumerate(PAGE_NAMES):
        vals[p["Page"]] = pi / 2.0
        page = Image.new("RGBA", (W, H), (40, 36, 48, 255))
        draw(page, t.get("componentDefinition").get("componentsData"), 0, 0)
        out = "%s-%s-%s.png" % (prefix, pname.lower(), CASES[case_index][0].lower())
        page.convert("RGB").save(out)
        outs.append(out)
        print("preview:", out)
    return outs


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--preview", help="also draw the pages: <prefix>-<page>-<case>.png")
    ap.add_argument("--case", type=int, default=-1, help="preview only this case colour (0-4); default: purple + one page per other case")
    a = ap.parse_args()
    p, plist = build_skin()
    if a.preview:
        if a.case >= 0:
            preview(a.preview, p, plist, a.case)
        else:
            for ci in range(5):
                preview(a.preview, p, plist, ci)
