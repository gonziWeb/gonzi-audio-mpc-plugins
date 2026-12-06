#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Gonzi Audio
"""Plastic Rhythm's skin (2.0-2.3): a TR-style drum machine on two pages, every label in English.

  python3 "plugins/Plastic Rhythm/tools/make_skin.py" [--preview out_prefix]     (from the SDK root, after a build)

  SEQUENCE   the whole pattern: 11 instruments x 16 steps plus the ACC row, a step light above the grid, and
             along the top Pattern 1-8, EDIT (RATCHET mode), PLAY (STOP / SONG / RUN), STEP, Swing, Steps, CLEAR
             and PADS (MPC / GM). A row's name is its Mute; in RATCHET mode it becomes x2 / x3 / x4 and a touch on
             a cell toggles that hit's ratchet (shown in NOTES mode by a small badge).
  SOUNDS     one column per instrument: its name (= select key for the step row), 808 / 909, Tune, Decay, a
             vertical level fader, MUTE (and on the 808 toms / rim / clap the alternative sound); the STEP EDIT row
             (ACC + 16 keys showing the selected instrument); along the bottom the kit's controls and the PEDAL.

Same recipe as the other Gonzi Audio skins: the SDK's generator runs on ui.json (it writes the overlays and the
replacement strings, which are known to work on the MPC), then both tabs are replaced by our own entries, written
as text (TUI.json repeats keys: never round-trip it through a plain JSON library). What the MPC One cannot show is
avoided: no fixed-text Labels (all captions are drawn into the images), no Indicator. Cells, mutes and choices are
image Buttons, the step light a FilmStrip on "Step", knobs and faders FilmStrip Knobs. Q-Links.json is written
here too (banks by rows). The build copies skins/ verbatim, so: build -> make_skin -> build.
"""
import argparse
import json
import math
import os
import shutil
import subprocess
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.normpath(os.path.join(HERE, ".."))
SDK = os.path.normpath(os.path.join(PROJ, "..", ".."))
SKINS = os.path.join(PROJ, "skins")
W, H = 1280, 628

TRACKS = ["BD", "SD", "LT", "MT", "HT", "RS", "CP", "CH", "OH", "CY", "PC"]
LONG = ["KICK", "SNARE", "LOW TOM", "MID TOM", "HIGH TOM", "RIMSHOT", "CLAP", "CLOSED HAT", "OPEN HAT",
        "CYMBAL", "COWBELL/RIDE"]
ALT = {"LT": ("Congas", "CONGA"), "MT": ("Congas", "CONGA"), "HT": ("Congas", "CONGA"), "RS": ("Claves", "CLAVE"),
       "CP": ("Maracas", "MARACA")}

# ---- colours: a TR panel ---------------------------------------------------------------------------------------
PANEL = (34, 34, 37)
PANEL2 = (46, 46, 50)
EDGE = (70, 70, 76)
CREAM = (236, 228, 208)
DIM = (150, 146, 136)
ORANGE = (232, 112, 32)
RED = (226, 44, 32)
KEYS = [(205, 62, 40), (232, 118, 34), (236, 190, 52), (232, 224, 200)]   # the four beats' key colours

BOLD = "/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed-Bold.ttf"
SANS = "/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed.ttf"
S = 3                                                                    # drawing scale (then reduced: smooth edges


def font(size, bold=True):
    return ImageFont.truetype(BOLD if bold else SANS, int(size))


def shade(c, k):
    return tuple(max(0, min(255, int(v * k))) for v in c)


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


# ---- layout ----------------------------------------------------------------------------------------------------
# SEQUENCE
TOP_CAP, TOP_Y, TOP_H = 4, 22, 52
PAT_X, PAT_W, PAT_P = 12, 43, 47
MODE_X, MODE_W = 384, 52                          # NOTES / RATCHET: what a touch on the grid edits
SEQ_X, SEQ_W, SEQ_P = 442, 72, 76
RATE_X, RATE_W, RATE_P = 676, 56, 60
SWING_X, STEPS_X = 858, 940
CLEAR_X, CLEAR_W = 1026, 94
PADS_X, PADS_W, PADS_P = 1126, 69, 73
LIGHT_Y, LIGHT_H = 82, 22
GRID_Y, ROW_P, CELL_H = 110, 42, 36
NAME_X, NAME_W = 8, 96
CELL_X0, CELL_W, CELL_P, GROUP_GAP = 112, 64, 71, 8


def cell_x(st):
    return CELL_X0 + st * CELL_P + (st // 4) * GROUP_GAP


GRID_W = cell_x(15) + CELL_W - CELL_X0

# SOUNDS: eleven columns, the step row, the kit's controls
COL_X0, COL_P, COL_W = 12, 114, 108
Y_SEL, SEL_H = 4, 40                       # the column's name = its select key (the step keys show it)
Y_MACH, MACH_H = 48, 26
Y_CAP_T, Y_TUNE, Y_CAP_D, Y_DECAY = 78, 90, 156, 168
Y_FADER, FADER_W, FADER_H = 236, 44, 128
Y_MUTE, MUTE_H = 390, 30
Y_LIGHT2, LIGHT2_H = 426, 16
Y_KEYS, KEY_H = 444, 56
ACCSEL_X, ACCSEL_W = 12, 58
KEY_X0, KEY_W, KEY_P, KEY_GAP = 78, 68, 73, 8
Y_SEP, Y_BCAP, Y_BOT = 508, 512, 530
KNOB_W, KNOB_H, KNOB = 80, 82, 52                 # the knob component: a 52 px knob over its value
SKNOB_W, SKNOB_H, SKNOB = 80, 64, 42              # the small one (Tune / Decay in the columns, Swing / Steps)
MKNOB_W, MKNOB_H, MKNOB = 64, 70, 46              # the kit's row at the bottom of SOUNDS
LKNOB_W, LKNOB_H, LKNOB = 150, 150, 120           # page FX


def key_x(st):
    return KEY_X0 + st * KEY_P + (st // 4) * KEY_GAP


KEYS_W = key_x(15) + KEY_W - KEY_X0


def col_x(t):
    return COL_X0 + t * COL_P


# ---- drawing: moulded plastic ------------------------------------------------------------------------------------
DARK = (58, 58, 62)                              # the dark function keys
CREAMKEY = (226, 218, 196)


def panel(w, h):
    """brushed dark panel: fine noise, a soft top light, a vignette"""
    im = Image.new("RGB", (w, h), PANEL)
    n = Image.effect_noise((w, h), 18).convert("RGB")
    im = Image.blend(im, n, 0.05)
    brushed = Image.effect_noise((w, 4), 30).resize((w, h), Image.BICUBIC).convert("RGB")
    im = Image.blend(im, brushed, 0.04)
    g = Image.linear_gradient("L").resize((w, h))
    light = Image.new("RGB", (w, h), (70, 70, 76))
    return Image.composite(im, Image.blend(im, light, 0.25), g)


def plastic(w, h, col, label=None, fg=(20, 20, 20), size=16, led=None, radius=6, sub=None, sub_size=9, led_left=False):
    """a moulded key: drop shadow, gradient body, bevel, gloss, an optional LED (None: no LED, 0 off, 1 on)"""
    k = S
    pad = 3
    W2, H2 = (w + 0) * k, (h + 0) * k
    im = Image.new("RGBA", (W2, H2), (0, 0, 0, 0))
    # shadow
    sh = Image.new("L", (W2, H2), 0)
    ImageDraw.Draw(sh).rounded_rectangle((pad * k, (pad + 2) * k, W2 - pad * k + k, H2 - 1), radius=radius * k, fill=170)
    sh = sh.filter(ImageFilter.GaussianBlur(2.2 * k))
    im.paste(Image.new("RGBA", (W2, H2), (0, 0, 0, 255)), (0, 0), sh)
    # body with a vertical gradient
    x0, y0, x1, y1 = pad * k // 2, pad * k // 2, W2 - pad * k, H2 - pad * k - k
    mask = Image.new("L", (W2, H2), 0)
    ImageDraw.Draw(mask).rounded_rectangle((x0, y0, x1, y1), radius=radius * k, fill=255)
    top, bot = shade(col, 1.16), shade(col, 0.78)
    grad = Image.new("RGBA", (W2, H2))
    gd = ImageDraw.Draw(grad)
    for y in range(H2):
        t = min(1.0, max(0.0, (y - y0) / max(1, (y1 - y0))))
        gd.line((0, y, W2, y), fill=tuple(int(top[i] + (bot[i] - top[i]) * t) for i in range(3)) + (255,))
    im.paste(grad, (0, 0), mask)
    d = ImageDraw.Draw(im)
    # bevel: light rim on top, dark rim at the bottom
    d.rounded_rectangle((x0, y0, x1, y1), radius=radius * k, outline=shade(col, 0.55), width=k)
    d.rounded_rectangle((x0 + k, y0 + k, x1 - k, y1 - k), radius=(radius - 1) * k, outline=shade(col, 1.28) + (150,), width=k)
    # gloss on the upper part
    gl = Image.new("L", (W2, H2), 0)
    ImageDraw.Draw(gl).rounded_rectangle((x0 + 3 * k, y0 + 2 * k, x1 - 3 * k, y0 + (y1 - y0) * 0.42), radius=(radius - 2) * k, fill=60)
    gl = gl.filter(ImageFilter.GaussianBlur(1.5 * k))
    im.paste(Image.new("RGBA", (W2, H2), (255, 255, 255, 255)), (0, 0), gl)
    cy_text = (y0 + y1) / 2
    if led is not None:         # a small rectangular LED near the top, as on the TR keys
        lw, lh = (5 * k, 12 * k) if led_left else (12 * k, 5 * k)
        lx, ly = ((x0 + 7 * k, (y0 + y1) / 2 - lh / 2) if led_left else ((x0 + x1) / 2 - lw / 2, y0 + 5 * k))
        if led:
            glow = Image.new("L", (W2, H2), 0)
            ImageDraw.Draw(glow).rounded_rectangle((lx - 3 * k, ly - 3 * k, lx + lw + 3 * k, ly + lh + 3 * k), radius=4 * k, fill=200)
            glow = glow.filter(ImageFilter.GaussianBlur(3 * k))
            im.paste(Image.new("RGBA", (W2, H2), (255, 60, 30, 255)), (0, 0), glow)
            d.rounded_rectangle((lx, ly, lx + lw, ly + lh), radius=2 * k, fill=(255, 52, 30), outline=(255, 170, 140), width=k)
        else:
            d.rounded_rectangle((lx, ly, lx + lw, ly + lh), radius=2 * k, fill=(64, 18, 16), outline=(30, 8, 8), width=k)
        if not led_left:
            cy_text = (ly + lh + y1) / 2
    if label:
        f = font(size * k)
        if sub:
            cy_text -= sub_size * k * 0.55
        d.text(((x0 + x1) / 2, cy_text + k), label, font=f, fill=shade(col, 1.3) + (110,), anchor="mm")   # embossed
        d.text(((x0 + x1) / 2, cy_text), label, font=f, fill=fg, anchor="mm")
        if sub:
            d.text(((x0 + x1) / 2, cy_text + size * k * 0.5 + sub_size * k * 0.7), sub, font=font(sub_size * k), fill=fg, anchor="mm")
    return im.resize((w, h), Image.LANCZOS)


def save(im, name):
    im.save(os.path.join(SKINS, name), optimize=True)
    return name


def pair(stem, w, h, label, size=16, col=DARK, fg=CREAM, on_col=None, on_fg=None, led=True, sub=None, led_left=False):
    """the two images of a latching key: LED off / LED on (and, if asked, another colour when on)"""
    on = plastic(w, h, on_col or col, label, on_fg or fg, size, led=1 if led else None, sub=sub, led_left=led_left)
    off = plastic(w, h, col, label, fg, size, led=0 if led else None, sub=sub, led_left=led_left)
    return save(on, stem + "_on.png"), save(off, stem + "_off.png")


def cell_imgs():
    out = {}
    for g, col in enumerate(KEYS):
        for on in (0, 1):
            im = plastic(CELL_W, CELL_H, col if on else shade(col, 0.48), led=on, radius=5)
            out[(g, on)] = save(im, "cell%d_%s.png" % (g, "on" if on else "off"))
            im = plastic(KEY_W, KEY_H, col, led=on, radius=6)          # the step keys: colour stays, the LED tells
            out[("key", g, on)] = save(im, "key%d_%s.png" % (g, "on" if on else "off"))
    for on in (0, 1):   # ACC
        out[("acc", on)] = save(plastic(CELL_W, CELL_H, RED if on else shade(RED, 0.42), "ACC", (255, 236, 226) if on else (150, 90, 84), 13,
                                        led=None, radius=5), "acc_%s.png" % ("on" if on else "off"))
    return out


def film_badge():
    """4 frames, 24 x 13, on a cell's corner in NOTES mode: nothing / x2 / x3 / x4"""
    w, h = 24, 13
    strip = Image.new("RGBA", (w, h * 4), (0, 0, 0, 0))
    for k in range(1, 4):
        im = Image.new("RGBA", (w * S, h * S), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        d.rounded_rectangle((0, 0, w * S - 1, h * S - 1), radius=3 * S, fill=(20, 20, 22, 225))
        d.text((w * S // 2, h * S // 2), "x%d" % (k + 1), font=font(10 * S), fill=(255, 90, 50), anchor="mm")
        strip.paste(im.resize((w, h), Image.LANCZOS), (0, k * h))
    return save(strip, "rat_badge.png")


def ratchet_strip():
    """4 frames laid over a cell in RATCHET mode: a faint frame (no ratchet) / x2 / x3 / x4 with as many red bars"""
    strip = Image.new("RGBA", (CELL_W, CELL_H * 4), (0, 0, 0, 0))
    for k in range(4):
        im = Image.new("RGBA", (CELL_W * S, CELL_H * S), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        on = k > 0
        d.rounded_rectangle((S, S, CELL_W * S - S, CELL_H * S - S), radius=5 * S,
                            outline=(255, 90, 50, 255) if on else (255, 255, 255, 70), width=(3 if on else 1) * S)
        if on:
            n = k + 1
            bw = 24 + 8 * n
            d.rounded_rectangle((CELL_W * S // 2 - bw * S // 2, CELL_H * S // 2 - 9 * S, CELL_W * S // 2 + bw * S // 2,
                                 CELL_H * S // 2 + 9 * S), radius=4 * S, fill=(20, 20, 22, 230))
            d.text((CELL_W * S // 2 - bw * S // 2 + 13 * S, CELL_H * S // 2), "x%d" % n, font=font(12 * S), fill=CREAM, anchor="mm")
            for i in range(n):
                x = CELL_W * S // 2 - bw * S // 2 + 25 * S + i * 8 * S
                d.rectangle((x, CELL_H * S // 2 - 5 * S, x + 4 * S, CELL_H * S // 2 + 5 * S), fill=(255, 70, 40))
        strip.paste(im.resize((CELL_W, CELL_H), Image.LANCZOS), (0, k * CELL_H))
    return save(strip, "rat_cell.png")


def hint(name, lines, w=NAME_W, h=LIGHT_H):
    im = Image.new("RGBA", (w * S, h * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.text((0, 0), lines[0], font=font(11 * S), fill=DIM)
    d.text((0, 11 * S), lines[1], font=font(9 * S, False), fill=DIM)
    return save(im.resize((w, h), Image.LANCZOS), name)


def light_strip(name, xs, w_cell, total_w, h):
    """17 frames: no light, then the light on step 1..16"""
    frames = []
    for k in range(17):
        im = Image.new("RGBA", (total_w * S, h * S), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        for st in range(16):
            x = xs[st] * S
            lit = k == st + 1
            cx = x + w_cell * S // 2
            d.text((cx - 12 * S, h * S // 2), str(st + 1), font=font(min(15, h - 4) * S), fill=CREAM if lit else DIM, anchor="mm")
            r = min(6, h // 2 - 2) * S
            lx = cx + 10 * S
            if lit:
                d.ellipse((lx - r - 3 * S, h * S // 2 - r - 3 * S, lx + r + 3 * S, h * S // 2 + r + 3 * S), fill=(255, 80, 50, 110))
            d.ellipse((lx - r, h * S // 2 - r, lx + r, h * S // 2 + r), fill=(255, 44, 26) if lit else (72, 24, 20))
        frames.append(im.resize((total_w, h), Image.LANCZOS))
    strip = Image.new("RGBA", (total_w, h * 17), (0, 0, 0, 0))
    for i, f in enumerate(frames):
        strip.paste(f, (0, i * h))
    return save(strip, name)


def knob_strip(size, bipolar):
    """a plastic knob: knurled black skirt that turns, a cap lit from the top left (the light does not turn)"""
    n, s = 127, size
    big = s * 4
    c = big / 2
    # ticks (fixed, printed on the panel around the knob)
    ticks = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    td = ImageDraw.Draw(ticks)
    for i in range(11):
        a = math.radians(-135 + 27 * i)
        td.line((c + math.sin(a) * big * 0.445, c - math.cos(a) * big * 0.445, c + math.sin(a) * big * 0.495,
                 c - math.cos(a) * big * 0.495), fill=CREAM if (bipolar and i == 5) else DIM, width=5)
    # shadow
    shadow = Image.new("L", (big, big), 0)
    ImageDraw.Draw(shadow).ellipse((big * 0.13, big * 0.16, big * 0.89, big * 0.92), fill=200)
    shadow = shadow.filter(ImageFilter.GaussianBlur(big * 0.03))
    # the turning part: skirt with ridges and the pointer
    rot = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    rd = ImageDraw.Draw(rot)
    rd.ellipse((big * 0.12, big * 0.12, big * 0.88, big * 0.88), fill=(22, 22, 24))
    for i in range(36):
        a = math.radians(i * 10)
        rd.line((c + math.sin(a) * big * 0.31, c - math.cos(a) * big * 0.31, c + math.sin(a) * big * 0.375,
                 c - math.cos(a) * big * 0.375), fill=(52, 52, 56), width=4)
    rd.line((c, c - big * 0.37, c, c - big * 0.17), fill=(250, 248, 240), width=int(big * 0.05))
    # the fixed light: cap gradient + highlight
    cap = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    capcol = ORANGE if not bipolar else (214, 200, 168)
    for r in range(int(big * 0.2), 0, -1):          # radial gradient, centre up-left
        t = r / (big * 0.2)
        col = tuple(int(capcol[i] * (0.78 + 0.42 * (1 - t))) for i in range(3))
        ImageDraw.Draw(cap).ellipse((c - r - big * 0.02 * (1 - t), c - r - big * 0.03 * (1 - t), c + r - big * 0.02 * (1 - t),
                                     c + r - big * 0.03 * (1 - t)), fill=tuple(min(255, v) for v in col) + (255,))
    capmask = Image.new("L", (big, big), 0)
    ImageDraw.Draw(capmask).ellipse((c - big * 0.2, c - big * 0.2, c + big * 0.2, c + big * 0.2), fill=255)
    rim = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    ImageDraw.Draw(rim).ellipse((big * 0.12, big * 0.12, big * 0.88, big * 0.88), outline=(95, 95, 100, 255), width=4)
    ImageDraw.Draw(rim).arc((big * 0.14, big * 0.14, big * 0.86, big * 0.86), 200, 290, fill=(140, 140, 146, 200), width=5)
    hl = Image.new("L", (big, big), 0)
    ImageDraw.Draw(hl).ellipse((c - big * 0.13, c - big * 0.16, c + big * 0.02, c - big * 0.05), fill=120)
    hl = hl.filter(ImageFilter.GaussianBlur(big * 0.02))
    strip = Image.new("RGBA", (s, s * n), (0, 0, 0, 0))
    for f in range(n):
        im = ticks.copy()
        im.paste(Image.new("RGBA", (big, big), (0, 0, 0, 255)), (0, 0), shadow)
        im.alpha_composite(rot.rotate(-(-135 + 270 * f / (n - 1)), resample=Image.BICUBIC, center=(c, c)))
        im.alpha_composite(rim)
        im.paste(cap, (0, 0), capmask)
        a = math.radians(-135 + 270 * f / (n - 1))       # the pointer goes on over the cap
        ImageDraw.Draw(im).line((c + math.sin(a) * big * 0.05, c - math.cos(a) * big * 0.05, c + math.sin(a) * big * 0.19,
                                 c - math.cos(a) * big * 0.19), fill=(30, 26, 22), width=int(big * 0.04))
        im.paste(Image.new("RGBA", (big, big), (255, 255, 255, 255)), (0, 0), hl)
        strip.paste(im.resize((s, s), Image.LANCZOS), (0, f * s))
    return save(strip, "dr_knob%d_%s.png" % (size, "bi" if bipolar else "uni"))


def fader_strip():
    """a recessed slot and a ribbed plastic cap"""
    n, w, h = 127, FADER_W, FADER_H
    cap_h = 26
    k = S
    base = Image.new("RGBA", (w * k, h * k), (0, 0, 0, 0))
    d = ImageDraw.Draw(base)
    cx = w * k // 2
    for i in range(11):
        y = (cap_h // 2) * k + (h - cap_h) * k * i // 10
        d.line((cx - 20 * k, y, cx - 13 * k, y), fill=DIM, width=k)
        d.line((cx + 13 * k, y, cx + 20 * k, y), fill=DIM, width=k)
    d.rounded_rectangle((cx - 4 * k, 4 * k, cx + 4 * k, h * k - 4 * k), radius=3 * k, fill=(6, 6, 8), outline=(80, 80, 86), width=k)
    d.line((cx - 3 * k, 5 * k, cx - 3 * k, h * k - 5 * k), fill=(0, 0, 0), width=k)
    strip = Image.new("RGBA", (w, h * n), (0, 0, 0, 0))
    for f in range(n):
        im = base.copy()
        y = int((h - cap_h) * k * (1.0 - f / (n - 1)))
        sh = Image.new("L", (w * k, h * k), 0)
        ImageDraw.Draw(sh).rounded_rectangle((cx - 15 * k, y + 3 * k, cx + 17 * k, y + (cap_h + 3) * k), radius=4 * k, fill=190)
        sh = sh.filter(ImageFilter.GaussianBlur(2 * k))
        im.paste(Image.new("RGBA", (w * k, h * k), (0, 0, 0, 255)), (0, 0), sh)
        capim = plastic(32, cap_h, (198, 192, 178), radius=4)
        cd = ImageDraw.Draw(capim)
        for r in range(4):
            yy = 7 + r * 4
            cd.line((6, yy, 25, yy), fill=(120, 114, 102), width=1)
            cd.line((6, yy + 1, 25, yy + 1), fill=(236, 232, 222), width=1)
        cd.line((3, cap_h // 2, 28, cap_h // 2), fill=ORANGE, width=2)
        im.alpha_composite(capim.resize((32 * k, cap_h * k), Image.LANCZOS), (cx - 16 * k, y))
        strip.paste(im.resize((w, h), Image.LANCZOS), (0, f * h))
    return save(strip, "dr_fader.png")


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


def control(name, comp, param, x, y, w, h):
    """one of our custom components (knob / fader), bound to a parameter through its Data handle"""
    return entry(name, comp, {"version": 1, "handleName": "Data"}, x, y, w, h, remap=P(param), focus="Yes")


def label_style(size, colour, just="horizontallyCentred verticallyCentred"):
    return {"version": 1, "font": {"version": 1, "name": "Titillium Web", "style": "Regular", "height": float(size)},
            "colour": colour, "justification": just, "case": "Original"}


def components():
    """our custom components: knobs (uni / bi, with or without a Q-Link) and the vertical fader"""
    defs = []

    def comp(key, overlay, qlink, inner, w, h):
        acts = ([{"version": 1, "onAction": "Mouse Down", "handler": "Q-Link", "handleName": "Data", "additionalData": ""}] if qlink else []) + \
               [{"version": 1, "onAction": "Double Click", "handler": "Show Overlay", "handleName": "Data", "additionalData": overlay},
                {"version": 1, "onAction": "Enter Pressed", "handler": "Show Overlay", "handleName": "Data", "additionalData": overlay}]
        focus = entry("focus", "Focus", {"version": 1, "backgroundColour": "19ffffff", "outlineColour": "ffe87020",
                                         "backgroundInset": 1.0, "outlineThickness": 1.0}, 0, 0, w, h)
        focus.get("bounds").set("whenVisible", "WhenFocussed")
        value = entry("value", "Label", {"version": 1, "textStyle": label_style(17, "ffece4d0"), "type": "Value", "handleName": "Data"},
                      0, h - 22, w, 22)
        defs.append(obj({"key": key, "value": {
            "version": 2, "actions": acts,
            "backgroundData": {"version": 1, "focussed": {"version": 1, "colour": "00000000", "image": ""},
                               "unfocussed": {"version": 1, "colour": "00000000", "image": ""}},
            "ignoreMousePresses": False, "disableCoarseDataWheel": False,
            "componentsData": [focus, inner, value]}}))

    for size, w, h, tag in ((KNOB, KNOB_W, KNOB_H, ""), (SKNOB, SKNOB_W, SKNOB_H, " s"), (MKNOB, MKNOB_W, MKNOB_H, " m"), (LKNOB, LKNOB_W, LKNOB_H, " l")):
        for bi in (0, 1):
            for q in (0, 1):
                knob = entry("knob", "Knob", {"version": 2, "knobType": "FilmStrip",
                                              "filmStrip": "dr_knob%d_%s.png" % (size, "bi" if bi else "uni"),
                                              "numFrames": 127, "invert": False, "handleName": "Data"},
                             (w - size) // 2, 0, size, size)
                comp("dr knob%s%s%s" % (tag, " bi" if bi else "", " q" if q else ""),
                     "knob overlay bipolar" if bi else "knob overlay", q, knob, w, h)
    fader = entry("fader", "Knob", {"version": 3, "knobType": "FilmStrip", "filmStrip": "dr_fader.png", "numFrames": 127,
                                    "invert": False, "dragOrientation": "Vertical", "handleName": "Data"},
                  (COL_W - FADER_W) // 2, 0, FADER_W, FADER_H)
    comp("dr fader", "knob overlay", 1, fader, COL_W, FADER_H + 22)
    return defs


def tab(name, comps, key):
    root = obj({"version": 4, "actions": [],
                "backgroundData": {"version": 1, "focussed": {"version": 1, "colour": "ff222225", "image": ""},
                                   "unfocussed": {"version": 1, "colour": "ff222225", "image": ""}},
                "ignoreMousePresses": False, "disableCoarseDataWheel": False, "hideQLinkBounds": True})
    root.append(("componentsData", comps))
    t = obj({"version": 1, "tabName": name, "fnKeyIndex": key, "fnKeySubIndex": 0})
    t.append(("componentDefinition", root))
    t.append(("qlinkBoundsData", []))
    return t


# ---- the pages -------------------------------------------------------------------------------------------------
def caption(d, x, y, t, anchor="la", size=13, col=DIM):
    d.text((x, y), t, font=font(size), fill=col, anchor=anchor)


def page_sequence(p, cells):
    bg = panel(W, H)
    d = ImageDraw.Draw(bg)
    caption(d, PAT_X, TOP_CAP, "PATTERN")
    caption(d, SEQ_X, TOP_CAP, "PLAY")
    caption(d, RATE_X, TOP_CAP, "STEP")
    caption(d, MODE_X, TOP_CAP, "EDIT")
    caption(d, SWING_X + SKNOB_W // 2, TOP_CAP, "SWING", "ma")
    caption(d, STEPS_X + SKNOB_W // 2, TOP_CAP, "STEPS", "ma")
    caption(d, CLEAR_X, TOP_CAP, "PLASTIC RHYTHM", size=10, col=ORANGE)
    caption(d, PADS_X, TOP_CAP, "PATTERN")
    d.line((8, LIGHT_Y - 4, W - 8, LIGHT_Y - 4), fill=EDGE, width=1)
    for g in range(4):          # a recessed band under each beat, as on the machines
        x0 = cell_x(4 * g) - 4
        d.rounded_rectangle((x0, GRID_Y - 5, x0 + 3 * CELL_P + CELL_W + 8, GRID_Y + 12 * ROW_P - 1), radius=7,
                            fill=(26, 26, 29), outline=(62, 62, 68))
    caption(d, NAME_X + NAME_W // 2, GRID_Y + 11 * ROW_P + CELL_H // 2, "ACC", "mm", 17, RED)
    save(bg, "bg_seq.png")

    c = [image("panel", "bg_seq.png", 0, 0, W, H)]
    for i in range(8):
        c.append(button("pat %d" % (i + 1), pair("pat%d" % (i + 1), PAT_W, TOP_H, str(i + 1), 19), P(p["Pattern"]),
                        PAT_X + i * PAT_P, TOP_Y, PAT_W, TOP_H, i, 8))
    for i, lab in enumerate(("STOP", "SONG", "RUN")):
        c.append(button("seq %s" % lab, pair("seq%d" % i, SEQ_W, TOP_H, lab, 16), P(p["Seq"]), SEQ_X + i * SEQ_P, TOP_Y, SEQ_W, TOP_H, i, 3))
    for i, lab in enumerate(("1/8", "1/16", "1/32")):
        c.append(button("rate %s" % lab, pair("rate%d" % i, RATE_W, TOP_H, lab, 15), P(p["Rate"]), RATE_X + i * RATE_P, TOP_Y, RATE_W, TOP_H, i, 3))
    c.append(control("swing", "dr knob s q", p["Swing"], SWING_X, 18, SKNOB_W, SKNOB_H))
    c.append(control("steps", "dr knob s q", p["Steps"], STEPS_X, 18, SKNOB_W, SKNOB_H))
    c.append(button("clear", pair("clear", CLEAR_W, TOP_H, "CLEAR", 15, col=(150, 34, 26), led=False, on_col=RED),
                    "ResetOnGestureEnd/" + P(p["Clear Pat"]), CLEAR_X, TOP_Y, CLEAR_W, TOP_H))
    for i, (lab, prm) in enumerate((("COPY", "Copy"), ("PASTE", "Paste"))):
        c.append(button(lab.lower(), pair(lab.lower(), PADS_W, TOP_H, lab, 14, led=False, on_col=ORANGE, on_fg=(20, 20, 20)),
                        P(p[prm]), PADS_X + i * PADS_P, TOP_Y, PADS_W, TOP_H))
    c.append(film("light", light_strip("light.png", [cell_x(st) - CELL_X0 for st in range(16)], CELL_W, GRID_W, LIGHT_H),
                  17, P(p["Step"]), CELL_X0, LIGHT_Y, GRID_W, LIGHT_H))
    gm = P(p["Grid Mode"])
    notes_mode, ratchet_mode = "IndexedEnabling/0/2/" + gm, "IndexedEnabling/1/2/" + gm
    c.append(button("grid mode", pair("mode", MODE_W, TOP_H, "RATCHET", 10, on_col=(170, 40, 30), on_fg=CREAM),
                    gm, MODE_X, TOP_Y, MODE_W, TOP_H))
    badge = film_badge()
    ratcell = ratchet_strip()
    clear_key = save(Image.new("RGBA", (CELL_W, CELL_H), (0, 0, 0, 0)), "clear_key.png")
    c.append(only_when(image("hint notes", hint("hint_notes.png", ("MUTE:", "tap the name")), NAME_X, LIGHT_Y + 2, NAME_W, LIGHT_H), notes_mode))
    c.append(only_when(image("hint ratchet", hint("hint_ratchet.png", ("RATCHET:", "tap: x2 x3 x4 off")), NAME_X, LIGHT_Y + 2, NAME_W, LIGHT_H),
                       ratchet_mode))
    for t, name in enumerate(TRACKS):
        y = GRID_Y + t * ROW_P
        # the name is the Mute: cream = playing, dark red = muted (on = parameter 1 = muted)
        on = save(plastic(NAME_W, CELL_H, (130, 28, 22), name, (255, 210, 200), 17), "row%d_on.png" % t)
        off = save(plastic(NAME_W, CELL_H, CREAMKEY, name, (24, 22, 20), 18), "row%d_off.png" % t)
        c.append(button("mute row %s" % name, (on, off), P(p[name + " Mute"]), NAME_X, y, NAME_W, CELL_H))
        for st in range(16):
            g = st // 4
            rc = P(p["%s RC%d" % (name, st + 1)])
            c.append(button("%s %d" % (name, st + 1), (cells[(g, 1)], cells[(g, 0)]), P(p["%s %d" % (name, st + 1)]),
                            cell_x(st), y, CELL_W, CELL_H))
            # NOTES: a small x2 / x3 / x4 on the corner. RATCHET: the count over the cell, and a see-through key whose
            # every touch is a "tap" the plugin counts (off -> x2 -> x3 -> x4 -> off)
            c.append(only_when(film("%s RC%d badge" % (name, st + 1), badge, 4, rc, cell_x(st) + CELL_W - 26, y + 2, 24, 13), notes_mode))
            c.append(only_when(film("%s RC%d" % (name, st + 1), ratcell, 4, rc, cell_x(st), y, CELL_W, CELL_H), ratchet_mode))
            c.append(only_when(button("%s R%d tap" % (name, st + 1), (clear_key, clear_key), P(p["%s R%d" % (name, st + 1)]),
                                      cell_x(st), y, CELL_W, CELL_H), ratchet_mode))
    y = GRID_Y + 11 * ROW_P
    for st in range(16):
        c.append(button("ACC %d" % (st + 1), (cells[("acc", 1)], cells[("acc", 0)]), P(p["ACC %d" % (st + 1)]), cell_x(st), y, CELL_W, CELL_H))
    return c


def page_sons(p, cells):
    bg = panel(W, H)
    d = ImageDraw.Draw(bg)
    for t, name in enumerate(TRACKS):
        x = col_x(t)
        d.rounded_rectangle((x - 3, Y_SEL - 2, x + COL_W + 2, Y_MUTE + MUTE_H + 4), radius=7, fill=(30, 30, 33), outline=(58, 58, 64))
        caption(d, x + COL_W // 2, Y_CAP_T + 6, "TUNE", "mm", 11)
        caption(d, x + COL_W // 2, Y_CAP_D + 6, "DECAY", "mm", 11)
    # the step row: a recessed strip, its caption
    d.rounded_rectangle((6, Y_LIGHT2 - 4, W - 6, Y_KEYS + KEY_H + 2), radius=8, fill=(24, 24, 27), outline=(62, 62, 68))
    caption(d, ACCSEL_X + ACCSEL_W // 2, Y_LIGHT2 + 7, "STEP EDIT", "mm", 10, ORANGE)
    d.line((8, Y_SEP, W - 8, Y_SEP), fill=EDGE, width=2)
    d.rounded_rectangle((958, Y_SEP + 2, W - 2, H - 2), radius=7, fill=(42, 30, 28), outline=(110, 44, 34))
    caption(d, 12, Y_BCAP, "KIT", size=12)
    caption(d, 352, Y_BCAP, "DRIVE TYPE", size=12)
    for x, t in ((154, "MASTER"), (218, "ACCENT"), (282, "DRIVE"), (636, "WIDTH"), (700, "BD TONE"), (764, "BD ATTACK"),
                 (828, "SD TONE"), (892, "SD SNAPPY"), (1090, "GAIN"), (1152, "TONE"), (1214, "MIX")):
        caption(d, x + MKNOB_W // 2, Y_BCAP, t, "ma", 11)
    caption(d, 964, Y_BCAP, "PEDAL", size=12, col=ORANGE)
    save(bg, "bg_sons.png")

    edit = P(p["Edit"])
    c = [image("panel", "bg_sons.png", 0, 0, W, H)]
    mute = pair("mute", 100, MUTE_H, "MUTE", 14, on_col=(170, 36, 28), on_fg=CREAM)
    mute_half = pair("mute_s", 50, MUTE_H, "MUTE", 11, on_col=(170, 36, 28), on_fg=CREAM, led=False)
    m808, m909 = pair("m808", 51, MACH_H, "808", 13, led=False, on_col=ORANGE, on_fg=(20, 20, 20)), \
        pair("m909", 51, MACH_H, "909", 13, led=False, on_col=ORANGE, on_fg=(20, 20, 20))
    alts = {}
    for t, name in enumerate(TRACKS):
        x = col_x(t)
        # the name: selects the instrument the step keys show (radio group on Edit)
        sel = pair("sel%d" % t, COL_W, SEL_H, name, 17, col=CREAMKEY, fg=(24, 22, 20), sub=LONG[t], led_left=True)
        c.append(button("%s select" % name, sel, edit, x, Y_SEL, COL_W, SEL_H, t, 12))
        c.append(button("%s 808" % name, m808, P(p[name + " Mach"]), x + 2, Y_MACH, 51, MACH_H, 0, 2))
        c.append(button("%s 909" % name, m909, P(p[name + " Mach"]), x + 55, Y_MACH, 51, MACH_H, 1, 2))
        c.append(control("%s tune" % name, "dr knob s bi", p[name + " Tune"], x + (COL_W - SKNOB_W) // 2, Y_TUNE, SKNOB_W, SKNOB_H))
        c.append(control("%s decay" % name, "dr knob s bi", p[name + " Decay"], x + (COL_W - SKNOB_W) // 2, Y_DECAY, SKNOB_W, SKNOB_H))
        c.append(control("%s level" % name, "dr fader", p[name + " Level"], x, Y_FADER, COL_W, FADER_H + 22))
        if name in ALT:         # the 808's alternative sound next to the mute
            prm, lab = ALT[name]
            if lab not in alts:
                alts[lab] = pair("alt_" + lab.lower(), 54, MUTE_H, lab, 11, led=False, on_col=ORANGE, on_fg=(20, 20, 20))
            c.append(button("%s alt" % name, alts[lab], P(p[prm]), x + 54, Y_MUTE, 54, MUTE_H))
            c.append(button("%s mute" % name, mute_half, P(p[name + " Mute"]), x, Y_MUTE, 50, MUTE_H))
        else:
            c.append(button("%s mute" % name, mute, P(p[name + " Mute"]), x + (COL_W - 100) // 2, Y_MUTE, 100, MUTE_H))
    # the step row: ACC as a twelfth instrument, the light, sixteen keys a selected instrument
    c.append(button("ACC select", pair("selacc", ACCSEL_W, KEY_H - 8, "ACC", 15, col=(150, 34, 26), fg=CREAM),
                    edit, ACCSEL_X, Y_KEYS + 4, ACCSEL_W, KEY_H - 8, 11, 12))
    c.append(film("keys light", light_strip("light_keys.png", [key_x(st) - KEY_X0 for st in range(16)], KEY_W, KEYS_W, LIGHT2_H),
                  17, P(p["Step"]), KEY_X0, Y_LIGHT2, KEYS_W, LIGHT2_H))
    acc_keys = (save(plastic(KEY_W, KEY_H, RED, "ACC", (255, 236, 226), 12, led=1), "keyacc_on.png"),
                save(plastic(KEY_W, KEY_H, shade(RED, 0.7), "ACC", (255, 210, 200), 12, led=0), "keyacc_off.png"))
    for t in range(12):
        for st in range(16):
            g = st // 4
            if t < 11:
                imgs, prm = (cells[("key", g, 1)], cells[("key", g, 0)]), p["%s %d" % (TRACKS[t], st + 1)]
            else:
                imgs, prm = acc_keys, p["ACC %d" % (st + 1)]
            c.append(only_when(button("key %d %d" % (t, st + 1), imgs, P(prm), key_x(st), Y_KEYS, KEY_W, KEY_H),
                               "IndexedEnabling/%d/12/%s" % (t, edit)))
    # the kit
    by = Y_BOT + 8
    for i, lab in enumerate(("808", "909", "MIX")):
        c.append(button("kit %s" % lab, pair("kit%d" % i, 44, 48, lab, 14), P(p["Kit"]), 12 + i * 46, by, 44, 48, i, 3))
    for x, prm, comp in ((154, "Master", "dr knob m q"), (218, "Accent", "dr knob m"), (282, "Drive", "dr knob m q"),
                         (636, "Width", "dr knob m"), (700, "BD Tone", "dr knob m bi"), (764, "BD Attack", "dr knob m bi"),
                         (828, "SD Tone", "dr knob m bi"), (892, "SD Snappy", "dr knob m bi"),
                         (1090, "Dist Gain", "dr knob m q"), (1152, "Dist Tone", "dr knob m q"), (1214, "Dist Mix", "dr knob m q")):
        c.append(control(prm, comp, p[prm], x, Y_BOT, MKNOB_W, MKNOB_H))
    for i, lab in enumerate(("DIODE", "CLIP", "SAT", "BFZ", "PDIST", "FOLD", "CRUSH")):
        c.append(button("drive %s" % lab, pair("dt%d" % i, 38, 48, lab, 9), P(p["Drive Type"]), 352 + i * 40, by, 38, 48, i, 7))
    for i, lab in enumerate(("OFF", "RODENT", "ORANGE")):
        c.append(button("dist %s" % lab, pair("dist%d" % i, 40, 48, lab, 8, on_col=(170, 40, 30) if i else DARK), P(p["Dist"]),
                        962 + i * 42, by, 40, 48, i, 3))
    return c


def page_fx(p):
    """2.4: the kick's RUMBLE: four big knobs in a framed block, what each does printed under it"""
    bg = panel(W, H)
    d = ImageDraw.Draw(bg)
    x0, y0, x1, y1 = 60, 40, W - 60, 470
    d.rounded_rectangle((x0, y0, x1, y1), radius=14, fill=(30, 30, 33), outline=(110, 44, 34), width=2)
    d.text((x0 + 30, y0 + 22), "KICK RUMBLE", font=font(34), fill=ORANGE)
    d.text((x0 + 30, y0 + 66), "The kick alone, through a reverb, filtered low and ducked under each new kick:",
           font=font(17, False), fill=CREAM)
    d.text((x0 + 30, y0 + 90), "the long low growl of Berlin techno. Only the kick feeds it (BD on the SOUNDS page).",
           font=font(17, False), fill=DIM)
    names = [("AMOUNT", "how much rumble", "0 = off"), ("LENGTH", "how long it lasts", "0.4 to 5 s"),
             ("TONE", "how deep it is", "low = darker"), ("DUCK", "how far it dips", "under each kick")]
    for i, (n, a, b) in enumerate(names):
        cx = x0 + 120 + i * ((x1 - x0 - 240) // 3)
        d.text((cx, 170), n, font=font(22), fill=CREAM, anchor="mm")
        d.text((cx, 380), a, font=font(15, False), fill=DIM, anchor="mm")
        d.text((cx, 402), b, font=font(13, False), fill=DIM, anchor="mm")
    d.text((x0 + 30, y1 + 40), "Try it: the Berlin Rumble program, a four-on-the-floor kick at 125-135 bpm, then turn AMOUNT up.",
           font=font(16, False), fill=DIM)
    d.text((x0 + 30, y1 + 66), "Q-Links on this page: Amount, Length, Tone, Duck.", font=font(16, False), fill=DIM)
    d.text((W - 440, y1 + 30), "PAD MAP", font=font(15), fill=CREAM)
    d.text((W - 440, y1 + 52), "MPC: every octave holds the kit", font=font(12, False), fill=DIM)
    d.text((W - 440, y1 + 68), "GM: General MIDI drum notes", font=font(12, False), fill=DIM)
    save(bg, "bg_fx.png")
    c = [image("panel", "bg_fx.png", 0, 0, W, H)]
    for i, prm in enumerate(("Rumble", "Rumble Len", "Rumble Tone", "Rumble Duck")):
        cx = x0 + 120 + i * ((x1 - x0 - 240) // 3)
        c.append(control(prm, "dr knob l q", p[prm], cx - LKNOB_W // 2, 190, LKNOB_W, LKNOB_H))
    for i, lab in enumerate(("MPC", "GM")):
        c.append(button("padmap %s" % lab, pair("pm%d" % i, 64, 52, lab, 15), P(p["Pad Map"]), W - 200 + i * 70, 504, 64, 52, i, 2))
    return c


def qlinks(p, gen_path):
    """The SDK generator's own Q-Links.json, only its values changed (as Monolith does, which works on the One).
    2.3.1: 2.0-2.3 wrote the file from scratch without its "Program Mode Q-Links" part, and the One ignored the whole
    map (the user found Q-Link 1 on CP Tune). Banks run along rows: a 4-knob MPC turns Q-Links 1-4, then 5-8, ..."""
    seq = ["Pattern", "Swing", "Steps", "Master", "Seq", "Rate"]
    sounds = [t + " Level" for t in TRACKS] + ["Master", "Drive", "Dist Gain", "Dist Tone", "Dist Mix"]
    per_tab = {1: seq, 2: sounds, 3: ["Rumble", "Rumble Len", "Rumble Tone", "Rumble Duck"]}

    def fill(ql, names):
        names = list(names) + [None] * (16 - len(names))
        for i, (k, _) in enumerate(ql):
            ql[i] = (k, p[names[i]] if i < 16 and names[i] else -1)

    q = loads(open(gen_path, encoding="utf-8").read())
    qmap = q.get("Screen Mode Q-Links").get("map")
    qmap[:] = [m for m in qmap if m.get("Tab") in per_tab]
    for m in qmap:
        m.set("Bank Direction", "Row")
        fill(m.get("Q-Links"), per_tab[m.get("Tab")])
    fill(q.get("Program Mode Q-Links"), sounds)      # outside the plugin's screen: the volumes too
    return q


def build_skin():
    params = os.path.join(PROJ, "build", "params.json")
    if not os.path.isfile(params):
        sys.exit("make_skin: build the plugin once first (build/params.json is missing)")
    plist = json.load(open(params))["params"]
    p = {q["name"]: q["index"] for q in plist}
    for n in ["BD 1", "PC 16", "ACC 16", "PC Mute", "Step", "Pattern", "Clear Pat", "Edit", "Dist", "Dist Mix", "PC R16",
              "Grid Mode", "Rumble Duck", "PC RC16", "Copy", "Paste", "Pad Map"]:
        if n not in p:
            sys.exit("make_skin: parameter %r missing: build the 1.0 plugin first" % n)
    tmp = os.path.join(PROJ, "build", "skin-gen")
    shutil.rmtree(tmp, ignore_errors=True)
    subprocess.check_call([sys.executable, os.path.join(SDK, "tools", "gen_ui.py"), "--params", params, "--ui",
                           os.path.join(PROJ, "ui.json"), "--out", tmp, "--kit-cache", os.path.join(PROJ, "build")])
    shutil.rmtree(SKINS, ignore_errors=True)
    os.makedirs(SKINS)
    tui = loads(open(os.path.join(tmp, "TUI.json"), encoding="utf-8").read())

    print("make_skin: drawing")
    cells = cell_imgs()
    for size in (KNOB, SKNOB, MKNOB, LKNOB):
        knob_strip(size, False)
        knob_strip(size, True)
    fader_strip()
    pd = tui.get("pageData")
    pd.get("componentDefinitions").get("localComponentDefinitions").extend(components())
    pd.set("tabs", [tab("SEQUENCE", page_sequence(p, cells), 0), tab("SOUNDS", page_sons(p, cells), 1), tab("FX", page_fx(p), 2)])
    open(os.path.join(SKINS, "TUI.json"), "w", encoding="utf-8").write(dumps(tui) + "\n")
    open(os.path.join(SKINS, "Q-Links.json"), "w", encoding="utf-8").write(dumps(qlinks(p, os.path.join(tmp, "Q-Links.json"))) + "\n")
    # the generator's images that the overlays may use (knob overlay draws itself; nothing else is needed),
    # kept anyway so the shared component definitions find every file they name
    for f in os.listdir(tmp):
        if f.endswith(".png") and not os.path.exists(os.path.join(SKINS, f)):
            shutil.copy(os.path.join(tmp, f), SKINS)
    print("make_skin: skins/ written (%d files)" % len(os.listdir(SKINS)))
    return p, plist


# ---- preview: what the MPC should show, for the factory pattern -------------------------------------------------
def preview(prefix, p, plist):
    defaults = {q["index"]: q["default"] for q in plist}
    vals = dict(defaults)
    vals[p["Step"]] = 5 / 16.0                    # the light on step 5, as if playing
    vals[p["Seq"]] = 0.5
    vals[p["SD Mute"]] = 1.0
    vals[p["Edit"]] = 7 / 11.0                    # the step keys show the closed hat
    vals[p["Dist"]] = 0.5                         # the Rodent on
    vals[p["CH RC2"]] = 1 / 3.0; vals[p["CH RC10"]] = 2 / 3.0; vals[p["OH RC3"]] = 1.0    # a few ratchets: x2, x3, x4
    vals[p["Rumble"]] = 0.6; vals[p["Rumble Len"]] = 0.6; vals[p["Rumble Tone"]] = (90 - 40) / 210.0; vals[p["Rumble Duck"]] = 0.75
    disp = {q["index"]: q["display"] for q in plist}
    tui = loads(open(os.path.join(SKINS, "TUI.json"), encoding="utf-8").read())
    defs = {kv.get("key"): kv.get("value") for kv in tui.get("pageData").get("componentDefinitions").get("localComponentDefinitions")}
    lab = font(16, False)

    def pnum(h):
        h = h.replace("ResetOnGestureEnd/", "")
        return int(h.split()[-1]) if h.startswith("Parameter") else None

    def draw(im, comps, ox, oy, data_param=None):
        for e in comps:
            cd = e.get("componentData")
            bd = e.get("bounds")
            hidden = False
            for hnd in (bd.get("additionalInvalidatingHandles") if any(k == "additionalInvalidatingHandles" for k, _ in bd) else []):
                if hnd.startswith("IndexedEnabling/"):
                    _, i, n, rest = hnd.split("/", 3)
                    hidden |= int(round(vals.get(pnum(rest), 0) * (int(n) - 1))) != int(i)
            if hidden:
                continue
            x, y, w, h = (int(v) for v in bd.get("bounds").split())
            x += ox
            y += oy
            typ, data = cd.get("type"), cd.get("data")
            if typ == "Image":
                src = Image.open(os.path.join(SKINS, data.get("image"))).convert("RGBA")
                if data.get("imageType") == "FilmStrip":
                    n = data.get("numFrames")
                    hp = data.get("handleName")
                    pi = pnum(hp) if hp != "Data" else data_param
                    fh = src.height // n
                    k = int(round(vals.get(pi, 0) * (n - 1)))
                    src = src.crop((0, k * fh, src.width, (k + 1) * fh))
                im.alpha_composite(src, (x, y))
            elif typ == "Button":
                pi = pnum(data.get("handleName"))
                v = vals.get(pi, 0)
                n = data.get("numButtonsInGroup")
                on = (v >= 0.5) if n == 1 else (int(round(v * (n - 1))) == data.get("buttonId"))
                im.alpha_composite(Image.open(os.path.join(SKINS, data.get("onImage" if on else "offImage"))).convert("RGBA"), (x, y))
            elif typ == "Knob":
                src = Image.open(os.path.join(SKINS, data.get("filmStrip"))).convert("RGBA")
                n = data.get("numFrames")
                fh = src.height // n
                k = int(round(vals.get(data_param, 0) * (n - 1)))
                im.alpha_composite(src.crop((0, k * fh, src.width, (k + 1) * fh)), (x, y))
            elif typ == "Label" and data.get("type") == "Value":
                ImageDraw.Draw(im).text((x + w // 2, y + h // 2), disp.get(data_param, ""), font=lab, fill=CREAM, anchor="mm")
            elif typ in defs:
                pi = pnum(e.get("handle remapping").get("map")[0].get("value"))
                draw(im, defs[typ].get("componentsData"), x, y, pi)

    shots = [(t, "") for t in tui.get("pageData").get("tabs")]
    shots.insert(1, (tui.get("pageData").get("tabs")[0], "-ratchet"))   # SEQUENCE again, in RATCHET mode
    for t, suffix in shots:
        vals[p["Grid Mode"]] = 1.0 if suffix else 0.0
        im = Image.new("RGBA", (W, 800), (12, 12, 12, 255))
        page = Image.new("RGBA", (W, H), (34, 34, 37, 255))
        draw(page, t.get("componentDefinition").get("componentsData"), 0, 0)
        im.alpha_composite(page, (0, 110))
        d = ImageDraw.Draw(im)
        d.text((20, 40), "Plastic Rhythm  -  %s%s" % (t.get("tabName"), "  (RATCHET mode)" if suffix else ""), font=font(30), fill=CREAM)
        tabs = [x.get("tabName") for x in tui.get("pageData").get("tabs")]
        for i, n in enumerate(tabs):
            d.rounded_rectangle((20 + i * 200, 750, 200 + i * 200, 790), radius=6,
                                fill=ORANGE if n == t.get("tabName") else PANEL2)
            d.text((110 + i * 200, 770), n, font=font(18), fill=(20, 20, 20) if n == t.get("tabName") else CREAM, anchor="mm")
        out = "%s-%s%s.png" % (prefix, t.get("tabName").lower(), suffix)
        im.convert("RGB").save(out)
        print("preview:", out)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--preview", help="also draw the pages: <prefix>-sequence.png, <prefix>-sons.png")
    a = ap.parse_args()
    p, plist = build_skin()
    if a.preview:
        preview(a.preview, p, plist)
