"""Monolith 1.7: a miniature for every model (pedal, amp, cabinet...), drawn as LCD dots like the rest of the skin.

Each model has a small spec: what kind of thing it is (a stomp box, a round fuzz, a wah, a combo, a head on a cab,
a tape machine...) and its visible features (number of knobs, footswitch, toggles, speakers). The drawings are
generic silhouettes, in the spirit of the gear that inspired a model, with no logo, lettering or brand artwork.

Replacing one with hand-made art: put a PNG named after the model (spaces as "_", e.g. "Ram_Muff.png") in
tools/thumbs/. Any size and colours: it is fitted into the miniature's square and turned into LCD dots (dark parts
lit, light / transparent parts off), so draw a dark silhouette with light details on a transparent background.
See tools/thumbs/README.md.
"""
import math
import os

from PIL import Image, ImageDraw

import lcd_theme as T

HERE = os.path.dirname(os.path.abspath(__file__))
CUSTOM = os.path.join(HERE, "thumbs")
S = 3                    # drawn 3x, then turned into dots
INK = T.INK + (255,)
LIT = T.LCD + (255,)     # light details on the dark body
CLEAR = (0, 0, 0, 0)

# ----------------------------------------------------------------------------------------------- the specs
# stomp: w (0..1 of the square), h, knobs (count), layout ("row", "tri", "grid", "row+small"), sw ("round", "pad",
#        "two"), lamp, toggles (count), slant (top edge lower on the right)
SPEC = {
    # Drive
    "Green Drive": ("stomp", dict(w=0.55, h=0.9, knobs=3, layout="tri", sw="pad", lamp=True)),
    "Gold Horse":   ("stomp", dict(w=0.62, h=0.85, knobs=3, layout="row", sw="round", lamp=True)),
    "Yellow OD":      ("stomp", dict(w=0.6, h=0.9, knobs=3, layout="row", sw="pad")),
    "Blue Crunch":    ("stomp", dict(w=0.6, h=0.9, knobs=3, layout="row", sw="pad", toggles=1)),
    "Fixation":      ("stomp", dict(w=0.6, h=0.85, knobs=3, layout="row", sw="round", toggles=1, lamp=True)),
    "Brit Blues":   ("stomp", dict(w=0.62, h=0.85, knobs=3, layout="row", sw="round", toggles=2)),
    "Glass Drive":          ("stomp", dict(w=0.55, h=0.85, knobs=5, layout="row+small", sw="round", toggles=1)),
    "Range Boost":    ("boxtop", dict(knobs=1, toggles=1)),
    "Clean Boost":    ("stomp", dict(w=0.42, h=0.75, knobs=1, layout="row", sw="round", lamp=True)),
    "Valve Drive":     ("stomp", dict(w=0.62, h=0.85, knobs=2, layout="row", sw="round", tube=True)),
    "Silk Drive":     ("stomp", dict(w=0.58, h=0.85, knobs=4, layout="grid", sw="round", lamp=True)),
    "Royal Tone":     ("stomp", dict(w=0.9, h=0.8, knobs=6, layout="grid", sw="two", lamp=True)),
    # Dist
    "Ram Fuzz":       ("stomp", dict(w=0.9, h=0.85, knobs=3, layout="row", sw="round", lamp=True)),
    "Green Russian":  ("stomp", dict(w=0.9, h=0.85, knobs=3, layout="row", sw="round", lamp=True, rounder=True)),
    "Scoop Fuzz":     ("stomp", dict(w=0.85, h=0.8, knobs=3, layout="row", sw="round", toggles=1)),
    "Round Germanium": ("round", dict(knobs=2)),
    "Round Silicon":   ("round", dict(knobs=2, lamp=True)),
    "Wall Fuzz":       ("stomp", dict(w=0.55, h=0.9, knobs=2, layout="row", sw="round", slant=True)),
    "Brit Fuzz MkII":    ("stomp", dict(w=0.8, h=0.75, knobs=3, layout="row", sw="round", slant=True)),
    "Octave Fuzz":    ("stomp", dict(w=0.5, h=0.75, knobs=2, layout="row", sw="round", lamp=True)),
    "Orange Dist":    ("stomp", dict(w=0.5, h=0.85, knobs=2, layout="row", sw="round", lamp=True)),
    "Rodent":         ("stomp", dict(w=0.6, h=0.85, knobs=3, layout="row", sw="round", lamp=True, slant=True)),
    "Plus Dist":      ("stomp", dict(w=0.48, h=0.85, knobs=2, layout="row", sw="round")),
    "Swede Chainsaw": ("stomp", dict(w=0.6, h=0.9, knobs=4, layout="row", sw="pad")),
    "Gold Coast":     ("stomp", dict(w=0.48, h=0.75, knobs=1, layout="row", sw="round", lamp=True)),
    "Brackets":       ("stomp", dict(w=0.7, h=0.9, knobs=5, layout="row+small", sw="two", lamp=True)),
    # Mod
    "Classic Chorus": ("stomp", dict(w=0.6, h=0.9, knobs=4, layout="row", sw="pad")),
    "Wide Chorus":    ("stomp", dict(w=0.62, h=0.85, knobs=3, layout="row", sw="round", lamp=True)),
    "Dimension":      ("rack", dict(buttons=4)),
    "Sweep Flange": ("stomp", dict(w=0.62, h=0.85, knobs=4, layout="grid", sw="round", lamp=True)),
    "Jet Flanger":    ("stomp", dict(w=0.6, h=0.9, knobs=4, layout="row", sw="pad")),
    "Orange Phase":   ("stomp", dict(w=0.48, h=0.75, knobs=1, layout="row", sw="round", lamp=True)),
    "Stone Phase":    ("stomp", dict(w=0.55, h=0.8, knobs=1, layout="row", sw="round", toggles=1)),
    "Vibe Machine":   ("wah", dict(vibe=True)),
    "Tremolo":        ("stomp", dict(w=0.55, h=0.85, knobs=2, layout="row", sw="round", lamp=True)),
    "Harmonic Trem":  ("stomp", dict(w=0.62, h=0.85, knobs=3, layout="row", sw="round")),
    "Vibrato":        ("stomp", dict(w=0.6, h=0.9, knobs=2, layout="row", sw="pad")),
    "Rotary":         ("leslie", dict()),
    "Ring Mod":       ("stomp", dict(w=0.62, h=0.85, knobs=4, layout="grid", sw="round", lamp=True)),
    "Bit Crush":      ("stomp", dict(w=0.55, h=0.85, knobs=3, layout="tri", sw="pad")),
    "Slicer":         ("stomp", dict(w=0.6, h=0.9, knobs=3, layout="row", sw="pad", lamp=True)),
    "Detune":         ("stomp", dict(w=0.55, h=0.85, knobs=2, layout="row", sw="round", toggles=1)),
    # Delay
    "Digital":        ("stomp", dict(w=0.6, h=0.9, knobs=4, layout="row", sw="pad")),
    "Analog":         ("stomp", dict(w=0.6, h=0.85, knobs=3, layout="row", sw="round", lamp=True)),
    "Tape Echo":      ("tape", dict(reels=2)),
    "Tri-Head Echo":     ("tape", dict(reels=1, wide=True)),
    "Ping Pong":      ("rack", dict(buttons=2, lamps=2)),
    "Reverse":        ("stomp", dict(w=0.6, h=0.85, knobs=3, layout="row", sw="round", toggles=1)),
    "Lo-Fi":          ("stomp", dict(w=0.5, h=0.8, knobs=2, layout="row", sw="round", lamp=True)),
    "Mod Delay":      ("stomp", dict(w=0.62, h=0.85, knobs=4, layout="grid", sw="round")),
    # Reverb (Lo-Fi above serves both lists: same name)
    "Room":           ("stomp", dict(w=0.55, h=0.85, knobs=3, layout="row", sw="round")),
    "Hall":           ("stomp", dict(w=0.6, h=0.85, knobs=3, layout="tri", sw="round", lamp=True)),
    "Cathedral":      ("stomp", dict(w=0.6, h=0.9, knobs=3, layout="row", sw="pad")),
    "Plate":          ("plate", dict()),
    "Spring":         ("spring", dict()),
    "Shimmer":        ("stomp", dict(w=0.62, h=0.85, knobs=4, layout="grid", sw="round", lamp=True)),
    "Cloud":          ("stomp", dict(w=0.62, h=0.85, knobs=4, layout="row", sw="round", toggles=1)),
    # Comp
    "Squash Comp":    ("stomp", dict(w=0.5, h=0.8, knobs=2, layout="row", sw="round", lamp=True)),
    "Juicer":         ("stomp", dict(w=0.42, h=0.65, knobs=0, layout="row", sw="round")),
    "Studio VCA":     ("rack", dict(buttons=3, meter=True)),
    "Opto":           ("rack", dict(buttons=1, meter=True, big=True)),
    "Limiter":        ("rack", dict(buttons=2, lamps=3)),
    "Gray OTA":       ("stomp", dict(w=0.5, h=0.8, knobs=2, layout="row", sw="round", lamp=True)),
    "Citrus Squeeze": ("stomp", dict(w=0.42, h=0.7, knobs=1, layout="row", sw="round")),
    "Swell":          ("stomp", dict(w=0.48, h=0.85, knobs=3, layout="row", sw="pad")),
    "One Sixty":      ("rack", dict(buttons=2, meter=True, big=True)),
    # Wah
    "Classic Wah":        ("wah", dict()),
    "V Wah":          ("wah", dict(lamp=True)),
    "Auto Wah":       ("stomp", dict(w=0.6, h=0.85, knobs=3, layout="row", sw="round", lamp=True)),
    "Envelope Funk":      ("stomp", dict(w=0.75, h=0.8, knobs=4, layout="row", sw="round", toggles=2)),
    "LFO Wah":        ("stomp", dict(w=0.6, h=0.85, knobs=3, layout="tri", sw="round")),
    "Step Filter":    ("stomp", dict(w=0.62, h=0.9, knobs=4, layout="row", sw="pad", lamp=True)),
    "Seq Filter":     ("rack", dict(buttons=4, lamps=3)),
    "Random Filter":  ("stomp", dict(w=0.6, h=0.85, knobs=4, layout="grid", sw="round")),
    "Ladder Sweep":   ("boxtop", dict()),
    "Resonator":      ("stomp", dict(w=0.62, h=0.85, knobs=3, layout="row", sw="round", toggles=1)),
    # Octave
    "Sub Two":       ("stomp", dict(w=0.6, h=0.9, knobs=3, layout="row", sw="pad")),
    "Fat Sub":        ("stomp", dict(w=0.62, h=0.85, knobs=3, layout="row", sw="round", lamp=True)),
    "Octo Fuzz":      ("stomp", dict(w=0.48, h=0.75, knobs=2, layout="row", sw="round", lamp=True, slant=True)),
    # Amp
    "Tweed Bass":     ("combo", dict(grille="tweed", speakers=4, knobs=6)),
    "Blackface 85": ("combo", dict(grille="lines", speakers=2, knobs=8, wide=True)),
    "Blackface 22": ("combo", dict(grille="lines", speakers=1, knobs=6)),
    "Chime 30":   ("combo", dict(grille="diamond", speakers=2, knobs=6, toppanel=True)),
    "Plexi 100":      ("stack", dict(knobs=6, cab=4)),
    "Brit 800":        ("stack", dict(knobs=6, cab=4, lamp=True)),
    "Citrus Rock":    ("stack", dict(knobs=5, cab=4, rounder=True)),
    "Big Watt":        ("stack", dict(knobs=6, cab=4, panel="wide")),
    "Midlands 100":     ("stack", dict(knobs=5, cab=2)),
    "Solar 100":         ("stack", dict(knobs=5, cab=2, rounder=True)),
    "Rock Bass V4":   ("stack", dict(knobs=4, cab=4, bass=True)),
    "Fridge Bass":     ("stack", dict(knobs=6, cab=8, bass=True)),
    "Mega Gain":      ("stack", dict(knobs=6, cab=4, slant=True)),
    # Cab
    "1x12 Open":      ("cab", dict(layout=(1, 1), size=12, open=True)),
    "2x12 Open":      ("cab", dict(layout=(2, 1), size=12, open=True)),
    "2x12 Blue":      ("cab", dict(layout=(2, 1), size=12)),
    "4x12 Green": ("cab", dict(layout=(2, 2), size=12)),
    "4x12 Modern":  ("cab", dict(layout=(2, 2), size=12, slant=True)),
    "4x12 Vintage":   ("cab", dict(layout=(2, 2), size=12, slant=True, rounder=True)),
    "4x10 Tweed":     ("cab", dict(layout=(2, 2), size=10, grille="tweed")),
    "1x12 Closed":    ("cab", dict(layout=(1, 1), size=12)),
    "8x10 Fridge":    ("cab", dict(layout=(2, 4), size=10)),
    "2x15 Bass":      ("cab", dict(layout=(1, 2), size=15)),
}


# ----------------------------------------------------------------------------------------------- primitives
def _knob(d, cx, cy, r):
    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=LIT)
    d.line((cx, cy, cx - r * 0.55, cy - r * 0.75), fill=INK, width=max(2, int(r * 0.35)))


def _lamp(d, cx, cy, r):
    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=LIT)


def _toggle(d, cx, cy, s):
    d.rectangle((cx - 3 * s, cy - 2 * s, cx + 3 * s, cy + 2 * s), fill=LIT)
    d.line((cx, cy, cx + 2 * s, cy - 6 * s), fill=LIT, width=2 * s)


def _footswitch(d, cx, cy, r):
    d.ellipse((cx - r, cy - r, cx + r, cy + r), outline=LIT, width=max(2, int(r // 3)))
    d.ellipse((cx - r * 0.35, cy - r * 0.35, cx + r * 0.35, cy + r * 0.35), fill=LIT)


def _knob_positions(n, layout, x0, y0, x1, y1):
    """centres and radius of n knobs in the box"""
    w, h = x1 - x0, y1 - y0
    if n == 0:
        return [], 0
    if layout == "grid":
        cols = math.ceil(n / 2)
        r = min(w / cols / 2.6, h / 2 / 2.6)
        return [(x0 + w * (i % cols + 0.5) / cols, y0 + h * (i // cols + 0.5) / 2) for i in range(n)], r
    if layout == "tri" and n == 3:
        r = min(w / 2 / 2.6, h / 2 / 2.6)
        return [(x0 + w * 0.27, y0 + h * 0.3), (x0 + w * 0.73, y0 + h * 0.3), (x0 + w * 0.5, y0 + h * 0.75)], r
    if layout == "row+small":
        big = min(n, 3)
        r = min(w / big / 2.6, h / 2.6)
        pts = [(x0 + w * (i + 0.5) / big, y0 + h * 0.32) for i in range(big)]
        small = n - big
        pts += [(x0 + w * (i + 0.5) / max(1, small), y0 + h * 0.8) for i in range(small)]
        return pts, r
    r = min(w / n / 2.6, h / 2.4)
    return [(x0 + w * (i + 0.5) / n, y0 + h * 0.5) for i in range(n)], r


def _stomp(d, W, H, w=0.6, h=0.85, knobs=3, layout="row", sw="round", lamp=False, toggles=0, slant=False,
           rounder=False, tube=False):
    bw, bh = W * w, H * h
    x0, y0 = (W - bw) / 2, (H - bh) / 2 + H * 0.02
    x1, y1 = x0 + bw, y0 + bh
    rad = bw * (0.18 if rounder else 0.08)
    d.rounded_rectangle((x0, y0, x1, y1), radius=rad, fill=INK)
    if slant:                                     # a wedge: the top edge falls to the right
        d.polygon([(x0 + bw * 0.45, y0 - 1), (x1 + 1, y0 - 1), (x1 + 1, y0 + bh * 0.12)], fill=CLEAR)
    pad = bw * 0.1
    kb = (x0 + pad, y0 + bh * 0.08, x1 - pad, y0 + bh * (0.42 if sw != "pad" else 0.38))
    pts, r = _knob_positions(knobs, layout, *kb)
    for (cx, cy) in pts:
        _knob(d, cx, cy, r)
    yy = y0 + bh * 0.52
    if tube:
        d.rounded_rectangle((x0 + bw * 0.38, yy - bh * 0.07, x1 - bw * 0.38, yy + bh * 0.1), radius=bw * 0.08, outline=LIT, width=S)
        d.line((x0 + bw * 0.5, yy - bh * 0.02, x0 + bw * 0.5, yy + bh * 0.06), fill=LIT, width=S)
    for i in range(toggles):
        _toggle(d, x0 + bw * (i + 1) / (toggles + 1), yy, S)
    if lamp:
        _lamp(d, x1 - bw * 0.18, y0 + bh * 0.52, max(S * 1.5, bw * 0.045))
    if sw == "pad":                               # a big rubber treadle covering the lower part
        d.rounded_rectangle((x0 + pad * 0.6, y0 + bh * 0.58, x1 - pad * 0.6, y1 - bh * 0.05), radius=rad, fill=LIT)
        for k in range(1, 4):
            yk = y0 + bh * (0.58 + 0.09 * k)
            d.line((x0 + pad * 1.2, yk, x1 - pad * 1.2, yk), fill=INK, width=S)
    elif sw == "two":
        for fx in (0.28, 0.72):
            _footswitch(d, x0 + bw * fx, y0 + bh * 0.78, bh * 0.1)
    else:
        _footswitch(d, (x0 + x1) / 2, y0 + bh * 0.78, min(bw, bh) * 0.12)


def _round(d, W, H, knobs=2, lamp=False):
    r = W * 0.42
    cx, cy = W / 2, H / 2
    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=INK)
    for i in range(knobs):
        _knob(d, cx + (i - (knobs - 1) / 2) * r * 0.75, cy - r * 0.38, r * 0.2)
    _footswitch(d, cx, cy + r * 0.35, r * 0.22)
    if lamp:
        _lamp(d, cx, cy - r * 0.05, r * 0.07)


def _wah(d, W, H, vibe=False, lamp=False):
    x0, x1, y1 = W * 0.18, W * 0.82, H * 0.92
    d.rounded_rectangle((x0, H * 0.62, x1, y1), radius=W * 0.04, fill=INK)          # the base
    d.polygon([(x0 + W * 0.02, H * 0.6), (x1 - W * 0.02, H * 0.6), (x1 - W * 0.05, H * 0.1), (x0 + W * 0.05, H * 0.2)], fill=INK)
    for k in range(5):                                                                  # treadle grip
        yk = H * (0.22 + 0.075 * k)
        d.line((x0 + W * 0.1, yk + H * 0.02, x1 - W * 0.1, yk - H * 0.02), fill=LIT, width=S * 2)
    if vibe:
        _knob(d, W * 0.36, H * 0.77, W * 0.06)
        _knob(d, W * 0.64, H * 0.77, W * 0.06)
    if lamp:
        _lamp(d, x1 - W * 0.1, H * 0.72, W * 0.03)


def _speaker(d, cx, cy, r):
    if r < 15:                                    # small: a lit disc with a dark cone, readable in dots
        d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=LIT)
        d.ellipse((cx - r * 0.45, cy - r * 0.45, cx + r * 0.45, cy + r * 0.45), fill=INK)
        return
    d.ellipse((cx - r, cy - r, cx + r, cy + r), outline=LIT, width=max(S, int(r * 0.18)))
    d.ellipse((cx - r * 0.3, cy - r * 0.3, cx + r * 0.3, cy + r * 0.3), fill=LIT)


def _cab_box(d, x0, y0, x1, y1, layout=(2, 2), grille=None, slant=False, rounder=False, open=False):
    rad = (x1 - x0) * (0.1 if rounder else 0.04)
    d.rounded_rectangle((x0, y0, x1, y1), radius=rad, fill=INK)
    if slant:
        d.polygon([(x0 - 1, y0 - 1), (x1 + 1, y0 - 1), (x1 + 1, y0 + (y1 - y0) * 0.12)], fill=CLEAR)
    cols, rows = layout
    gx0, gy0, gx1, gy1 = x0 + (x1 - x0) * 0.07, y0 + (y1 - y0) * (0.14 if slant else 0.07), x1 - (x1 - x0) * 0.07, y1 - (y1 - y0) * 0.07
    if open:
        gy1 = y0 + (y1 - y0) * 0.8
        d.line((x0 + (x1 - x0) * 0.1, y1 - (y1 - y0) * 0.1, x1 - (x1 - x0) * 0.1, y1 - (y1 - y0) * 0.1), fill=LIT, width=S)
    if grille == "tweed":
        for k in range(-8, 12):
            xk = gx0 + (gx1 - gx0) * k / 8
            d.line((xk, gy1, xk + (gy1 - gy0), gy0), fill=LIT, width=S)
        return
    cw, ch = (gx1 - gx0) / cols, (gy1 - gy0) / rows
    r = min(cw, ch) * 0.42
    for i in range(cols):
        for j in range(rows):
            _speaker(d, gx0 + cw * (i + 0.5), gy0 + ch * (j + 0.5), r)


def _cab(d, W, H, layout=(2, 2), size=12, slant=False, rounder=False, open=False, grille=None):
    cols, rows = layout
    aspect = rows / cols
    w = W * (0.62 if aspect >= 2 else 0.86)
    h = min(H * 0.9, w * max(0.62, aspect * 0.9))
    x0, y0 = (W - w) / 2, (H - h) / 2
    _cab_box(d, x0, y0, x0 + w, y0 + h, layout, grille, slant, rounder, open)


def _combo(d, W, H, grille="lines", speakers=2, knobs=6, wide=False, toppanel=False):
    w = W * (0.94 if wide else 0.84)
    h = H * 0.72
    x0, y0 = (W - w) / 2, (H - h) / 2 + H * 0.04
    x1, y1 = x0 + w, y0 + h
    d.rounded_rectangle((x0, y0, x1, y1), radius=w * 0.05, fill=INK)
    d.rounded_rectangle((W / 2 - w * 0.12, y0 - H * 0.06, W / 2 + w * 0.12, y0 + S), radius=S * 2, fill=INK)  # handle
    py = y0 + h * (0.12 if toppanel else 0.16)
    for i in range(knobs):                                                          # the control strip
        _lamp(d, x0 + w * (0.12 + 0.76 * i / max(1, knobs - 1)), py, max(S * 1.3, w * 0.022))
    gy0 = y0 + h * 0.3
    gx0, gx1, gy1 = x0 + w * 0.07, x1 - w * 0.07, y1 - h * 0.08
    if grille == "tweed":
        for k in range(-10, 14):
            xk = gx0 + (gx1 - gx0) * k / 10
            d.line((xk, gy1, xk + (gy1 - gy0), gy0), fill=LIT, width=S)
        d.rectangle((x0, gy1, x1, y1), fill=INK)
        d.rectangle((x0, y0 + h * 0.26, gx0, y1), fill=INK)
        d.rectangle((gx1, y0 + h * 0.26, x1, y1), fill=INK)
        return
    if grille == "diamond":
        step = (gx1 - gx0) / 8
        for k in range(9):
            for j in range(4):
                cx, cy = gx0 + step * k, gy0 + (gy1 - gy0) * (j + 0.5) / 4
                d.polygon([(cx, cy - step * 0.3), (cx + step * 0.3, cy), (cx, cy + step * 0.3), (cx - step * 0.3, cy)], fill=LIT)
        return
    cols = 2 if speakers >= 2 else 1
    rows = 2 if speakers >= 4 else 1
    cw, ch = (gx1 - gx0) / cols, (gy1 - gy0) / rows
    for i in range(cols):
        for j in range(rows):
            _speaker(d, gx0 + cw * (i + 0.5), gy0 + ch * (j + 0.5), min(cw, ch) * 0.42)
    for k in range(1, 6):                                                            # grille cloth
        yk = gy0 + (gy1 - gy0) * k / 6
        d.line((gx0, yk, gx1, yk), fill=INK, width=S)


def _stack(d, W, H, knobs=6, cab=4, lamp=False, rounder=False, panel=None, bass=False, slant=False):
    w = W * 0.86
    hx0 = (W - w) / 2
    head_h = H * 0.24
    y0 = H * 0.05
    rad = w * (0.12 if rounder else 0.04)
    d.rounded_rectangle((hx0, y0, hx0 + w, y0 + head_h), radius=rad, fill=INK)
    py = y0 + head_h * (0.5 if panel != "wide" else 0.55)
    d.line((hx0 + w * 0.06, py - head_h * 0.28, hx0 + w * 0.94, py - head_h * 0.28), fill=LIT, width=S)
    for i in range(knobs):
        _lamp(d, hx0 + w * (0.12 + 0.68 * i / max(1, knobs - 1)), py + head_h * 0.08, max(S * 1.4, w * 0.026))
    if lamp:
        _lamp(d, hx0 + w * 0.9, py + head_h * 0.08, w * 0.03)
    cy0 = y0 + head_h + H * 0.03
    layout = {2: (2, 1), 4: (2, 2), 8: (2, 4)}[cab]
    cw = w if cab != 8 else w * 0.78
    cx0 = (W - cw) / 2
    _cab_box(d, cx0, cy0, cx0 + cw, H * 0.97, layout, None, slant, rounder)


def _boxtop(d, W, H, knobs=1, toggles=1):
    """a small box that sits on top of an amp"""
    x0, x1, y0, y1 = W * 0.12, W * 0.88, H * 0.36, H * 0.7
    d.rounded_rectangle((x0, y0, x1, y1), radius=W * 0.04, fill=INK)
    d.line((x0 - W * 0.06, y1 + H * 0.1, x1 + W * 0.06, y1 + H * 0.1), fill=INK, width=S * 3)      # the amp under it
    _knob(d, x0 + (x1 - x0) * 0.3, (y0 + y1) / 2, (y1 - y0) * 0.28)
    _toggle(d, x0 + (x1 - x0) * 0.7, (y0 + y1) / 2 + S * 2, S)
    d.line((x1 - W * 0.05, y0, x1 + W * 0.06, y0 - H * 0.16), fill=INK, width=S * 2)              # the cable


def _rack(d, W, H, buttons=2, lamps=0, meter=False, big=False):
    x0, x1, y0, y1 = W * 0.04, W * 0.96, H * 0.3, H * 0.7
    d.rectangle((x0, y0, x1, y1), fill=INK)
    for xe in (x0 + W * 0.04, x1 - W * 0.04):                                        # rack ears
        d.ellipse((xe - S * 1.5, y0 + (y1 - y0) * 0.2 - S * 1.5, xe + S * 1.5, y0 + (y1 - y0) * 0.2 + S * 1.5), fill=LIT)
    xm = x0 + W * 0.12
    if meter:
        mw = W * (0.34 if big else 0.24)
        d.rectangle((xm, y0 + (y1 - y0) * 0.18, xm + mw, y1 - (y1 - y0) * 0.18), fill=LIT)
        d.line((xm + mw * 0.5, y1 - (y1 - y0) * 0.22, xm + mw * 0.75, y0 + (y1 - y0) * 0.28), fill=INK, width=S)
        xm += mw + W * 0.05
    for i in range(lamps):
        _lamp(d, xm + W * 0.05 * (i + 0.5), (y0 + y1) / 2, S * 1.6)
    xm += W * 0.05 * lamps + (W * 0.03 if lamps else 0)
    span = x1 - W * 0.1 - xm
    for i in range(buttons):
        _knob(d, xm + span * (i + 0.5) / buttons, (y0 + y1) / 2, min(span / buttons * 0.32, (y1 - y0) * 0.26))


def _tape(d, W, H, reels=2, wide=False):
    x0, x1, y0, y1 = W * 0.06, W * 0.94, H * (0.3 if wide else 0.22), H * 0.82
    d.rounded_rectangle((x0, y0, x1, y1), radius=W * 0.05, fill=INK)
    ry = y0 + (y1 - y0) * 0.4
    rr = (y1 - y0) * (0.3 if reels == 2 else 0.34)
    xs = [x0 + (x1 - x0) * 0.3, x0 + (x1 - x0) * 0.7] if reels == 2 else [x0 + (x1 - x0) * 0.32]
    for cx in xs:
        d.ellipse((cx - rr, ry - rr, cx + rr, ry + rr), outline=LIT, width=S * 2)
        for a in (0, 120, 240):
            d.line((cx, ry, cx + rr * 0.8 * math.cos(math.radians(a)), ry + rr * 0.8 * math.sin(math.radians(a))), fill=LIT, width=S)
    if reels == 1:                                                                    # tape loop and heads
        d.line((xs[0] + rr, ry - rr * 0.6, x1 - (x1 - x0) * 0.12, ry), fill=LIT, width=S)
        for k in range(3):
            d.rectangle((x0 + (x1 - x0) * (0.58 + k * 0.1), ry - S * 2, x0 + (x1 - x0) * (0.62 + k * 0.1), ry + S * 2), fill=LIT)
    for i in range(4):
        _lamp(d, x0 + (x1 - x0) * (0.2 + 0.2 * i), y1 - (y1 - y0) * 0.14, S * 1.5)


def _spring(d, W, H):
    x0, x1, y0, y1 = W * 0.06, W * 0.94, H * 0.3, H * 0.7
    d.rounded_rectangle((x0, y0, x1, y1), radius=W * 0.03, fill=INK)
    for k in range(3):
        y = y0 + (y1 - y0) * (k + 1) / 4
        pts = [(x0 + W * 0.1 + i * (x1 - x0 - W * 0.2) / 36, y + (S * 2 if i % 2 else -S * 2)) for i in range(37)]
        d.line(pts, fill=LIT, width=S)


def _plate(d, W, H):
    x0, x1, y0, y1 = W * 0.08, W * 0.92, H * 0.16, H * 0.84
    d.rectangle((x0, y0, x1, y1), outline=INK, width=S * 3)
    d.rectangle((x0 + W * 0.12, y0 + H * 0.12, x1 - W * 0.12, y1 - H * 0.12), fill=INK)
    for (cx, cy, ex, ey) in ((x0, y0, x0 + W * 0.12, y0 + H * 0.12), (x1, y0, x1 - W * 0.12, y0 + H * 0.12),
                             (x0, y1, x0 + W * 0.12, y1 - H * 0.12), (x1, y1, x1 - W * 0.12, y1 - H * 0.12)):
        d.line((cx, cy, ex, ey), fill=INK, width=S)
    d.ellipse((W * 0.62, H * 0.38, W * 0.7, H * 0.46), fill=LIT)


def _leslie(d, W, H):
    x0, x1, y0, y1 = W * 0.2, W * 0.8, H * 0.06, H * 0.94
    d.rounded_rectangle((x0, y0, x1, y1), radius=W * 0.03, fill=INK)
    for k in range(4):                                                                # upper louvres
        yk = y0 + (y1 - y0) * (0.08 + 0.06 * k)
        d.line((x0 + W * 0.08, yk, x1 - W * 0.08, yk), fill=LIT, width=S * 2)
    _speaker(d, W / 2, y0 + (y1 - y0) * 0.68, (x1 - x0) * 0.3)


DRAW = {"stomp": _stomp, "round": _round, "wah": _wah, "cab": _cab, "combo": _combo, "stack": _stack,
        "boxtop": _boxtop, "rack": _rack, "tape": _tape, "spring": _spring, "plate": _plate, "leslie": _leslie}


def custom_path(name):
    return os.path.join(CUSTOM, name.replace(" ", "_").replace("/", "_") + ".png")


def thumb(name, size):
    """the miniature of a model, size x size, in LCD dots with their shadow (None when the model has no spec)"""
    p = custom_path(name)
    if os.path.exists(p):
        art = Image.open(p).convert("RGBA")
        art.thumbnail((size * S, size * S), Image.LANCZOS)
        big = Image.new("RGBA", (size * S, size * S), CLEAR)
        # dark = lit: alpha from darkness times the art's own alpha
        g = art.convert("L").point(lambda v: 255 - v)
        a = Image.composite(g, Image.new("L", art.size, 0), art.split()[3])
        ink = Image.new("RGBA", art.size, INK)
        ink.putalpha(a)
        big.alpha_composite(ink, ((size * S - art.width) // 2, (size * S - art.height) // 2))
        return T.lcdify(big, size, size, pix=2)
    if name not in SPEC:
        return None
    kind, opts = SPEC[name]
    big = Image.new("RGBA", (size * S, size * S), CLEAR)
    DRAW[kind](ImageDraw.Draw(big), size * S, size * S, **opts)
    return T.lcdify(big, size, size, pix=2)


if __name__ == "__main__":                       # a contact sheet of every miniature: python3 thumbs.py out.png
    import sys
    names = list(SPEC)
    cols, cell = 10, 96
    sheet = Image.new("RGB", (cols * cell, math.ceil(len(names) / cols) * (cell + 20)), T.LCD)
    for i, n in enumerate(names):
        im = thumb(n, 80)
        x, y = (i % cols) * cell + 8, (i // cols) * (cell + 20) + 4
        sheet.paste(im, (x, y), im)
        ImageDraw.Draw(sheet).text((x - 4, y + 82), n[:15], fill=T.INK)
    sheet.save(sys.argv[1] if len(sys.argv) > 1 else "/tmp/thumbs.png")
