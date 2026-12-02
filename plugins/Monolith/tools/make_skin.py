#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (C) 2026 Gonzi Audio
"""Monolith's skin: a pedalboard on the MPC's screen.

  python3 plugins/Monolith/tools/make_skin.py [--preview out.png]     (from the SDK root, after a build)

Same recipe as the other Gonzi Audio skins: run the SDK's generator on ui.json (controls, Q-Link map and
overlays stay the generator's, which are known to work on the MPC), then add to it, as text:

  RIG page     the whole board on one line: the eight blocks as gear, in signal order, then the input / output
               box. Each block's picture is one film strip (tile.png, a frame a type) bound to the block's
               Type parameter, so the board redraws itself; a lamp (lamp.png) follows On; the type and the
               capture / IR name are Value labels. Touching a block selects it (a radio group of Buttons on
               the UI-only handle Local/9/sel) and its settings appear under the board: the controls of all
               eight blocks sit in the same three rows, each shown only while its block is selected. The
               generator cannot stack controls, so ui.json has one helper page a block (E1..E8); they are
               folded into RIG here (moved up into three tighter rows) and removed.
  BLK pages    one block a page with its 12 controls on the Q-Links (on RIG the hardware knobs cannot follow
               the selected block: a tab has one fixed knob map). Title bar in the type's colour (plate.png).
  everywhere   File and the knobs a type does not use are hidden. The generator can only show a control for
               ONE choice; the Type choices are ordered so that every rule is a range, and its
               IndexedEnabling handles are rewritten as RangedEnabling here (see RULES).

Everything is drawn with Pillow (the look lives in lcd_theme.py): no outside artwork, no brand's gear. The result goes to skins/ (the
build copies skins/ verbatim, so: build -> make_skin -> build). --preview draws what the MPC should show,
with a stand-in font, for a sample rig.
"""
import argparse
import hashlib
import json
import math
import os
import re
import shutil
import subprocess
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lcd_theme as T                                    # the look (1.1): LCD console + digital watch

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.normpath(os.path.join(HERE, ".."))
SDK = os.path.normpath(os.path.join(PROJ, "..", ".."))
SKINS = os.path.join(PROJ, "skins")

W, H = 1280, 628                                              # a tab's area
XS, YS, SW, SH = (23, 343, 663, 983), (45, 196, 346, 497), 278, 107   # the generator's 4 x 4 grid

# The plugin's parameter layout (src/Monolith.cpp): 4 globals, blocks 1-6 (8 each), DI Comp, the tuner's 3,
# blocks 7-8 (8 each), then K5..K8 of every block.
N_GLOBAL, BLOCKS, KNOBS = 4, 8, 8
P_TYPE, P_FILE, P_ON, P_LEVEL, P_K1 = 0, 1, 2, 3, 4
BASE78, BASE_K5, N_PARAMS = 56, 72, 104


def par(block, which):
    if which < 8:
        return N_GLOBAL + block * 8 + which if block < 6 else BASE78 + (block - 6) * 8 + which
    return BASE_K5 + block * 4 + (which - 8)


def decode(n):
    """parameter number -> (block, which), or None for the others"""
    if N_GLOBAL <= n < 52:
        return divmod(n - N_GLOBAL, 8)
    if BASE78 <= n < BASE_K5:
        b, w = divmod(n - BASE78, 8)
        return b + 6, w
    if BASE_K5 <= n < N_PARAMS:
        b, w = divmod(n - BASE_K5, 4)
        return b, w + 8
    return None


TYPES = ("Off", "Gate", "NAM Amp", "IR", "EQ", "Drive", "Delay", "Reverb", "NAM Pedal", "Mod", "Dist", "Amp", "Cab", "Comp", "Filter",
         "Octave")
TITLE = ("EMPTY  -  CHOOSE A TYPE", "NOISE GATE", "AMP  -  NEURAL CAPTURE (NAM)", "CABINET  -  IMPULSE RESPONSE FILE",
         "EQUALISER", "OVERDRIVE  /  BOOST", "DELAY", "REVERB", "PEDAL  -  NEURAL CAPTURE (NAM)", "MODULATION",
         "FUZZ  /  DISTORTION", "AMP", "CABINET", "COMPRESSOR", "WAH  /  FILTER", "OCTAVE")
COLOUR = ((110, 110, 116), (70, 200, 150), (240, 150, 40), (205, 170, 115), (90, 150, 240), (130, 210, 80),
          (175, 125, 245), (80, 200, 230), (240, 110, 70), (235, 110, 190), (230, 70, 60), (250, 190, 60),
          (190, 150, 100), (120, 170, 220), (200, 200, 70), (160, 120, 230))
KNOBS = (("",) * 8, ("Thresh", "Release") + ("",) * 6, ("Gain", "Size", "Bass", "Mid", "Treble", "", "", ""),
         ("Lo Cut", "Hi Cut", "Mix") + ("",) * 5, ("Bass", "Mid", "Mid Freq", "Treble") + ("",) * 4,
         ("Drive", "Tone", "Bass", "Mix") + ("",) * 4, ("Time", "Feedback", "Tone", "Mix", "Mod", "Sync", "", ""),
         ("Decay", "Damp", "Mix", "PreDelay", "Low Cut", "Mod", "", ""), ("Gain", "Size") + ("",) * 6,
         ("Rate", "Depth", "Color", "Mix", "Sync", "", "", ""), ("Gain", "Tone", "Bass", "Mix", "Bias", "", "", ""),
         ("Gain", "Bass", "Mid", "Treble", "Presence", "Master", "Depth", "Sag"), ("Mic", "Room", "Lo Cut", "Hi Cut") + ("",) * 4,
         ("Sustain", "Attack", "Tone", "Mix") + ("",) * 4, ("Pedal", "Range", "Q", "Mix", "Sens", "", "", ""),
         ("Dry", "Oct -1", "Oct -2", "Oct +1", "Tone", "Gain", "", ""))   # for the preview only
FILE_NAME = ("-", "-", "Amp", "IR", "-", "Model", "Model", "Model", "Pedal", "Model", "Model", "Model", "Model", "Model", "Model", "Model")
P_TUNER, P_NOTE, P_CENTS = 53, 54, 55                  # the tuner's switch and its two read-outs
P_INLEVEL, P_AUTO = 104, 105                           # the input meter and Auto Level (1.2)
VIEW = "Local/3/view"                                  # what the settings panel shows for a block: 0 edit, 1 type, 2 model


def read_models():
    """the model lists, in order, read from the plugin's own tables (src/fx_*.h): type number -> names"""
    arrays = {5: ("fx_pedals.h", "kOverdrives"), 10: ("fx_pedals.h", "kDists"), 13: ("fx_pedals.h", "kComps"),
              14: ("fx_pedals.h", "kWahs"), 15: ("fx_octave.h", "kOctaves"), 11: ("fx_amp.h", "kAmps"), 12: ("fx_cab.h", "kCabs"),
              9: ("fx_time.h", "kMods"), 6: ("fx_time.h", "kEchoes"), 7: ("fx_time.h", "kVerbs")}
    out = {}
    for t, (f, arr) in arrays.items():
        src = open(os.path.join(PROJ, "src", f), encoding="utf-8").read()
        a = src.index(arr + "[] = {")
        block = src[a:src.index("};", a)]
        out[t] = re.findall(r'^\s*\{\s*"([^"]+)"', block, re.M)
    return out


MODELS = read_models()
# One line under each model's name in the model picker (our words; README.md says which gear inspired which).
DESC = {
    "Green Drive": "circuit sim, mid-hump drive", "Gold Horse": "circuit sim, clean blend drive", "Yellow OD": "asymmetric overdrive",
    "Blue Crunch": "open, amp-like drive", "Fixation": "MOSFET overdrive", "Brit Blues": "low-gain amp in a box",
    "Glass Drive": "transparent overdrive", "Range Boost": "germanium treble booster", "Clean Boost": "clean boost, up to +20 dB",
    "Valve Drive": "tube-style overdrive", "Silk Drive": "circuit sim, Tone = Voice pot", "Royal Tone": "circuit sim, bluesy overdrive",
    "Ram Fuzz": "circuit sim, sustaining fuzz", "Green Russian": "circuit sim, darker muff", "Scoop Fuzz": "octave fuzz, scooped mids",
    "Round Germanium": "warm vintage fuzz", "Round Silicon": "brighter vintage fuzz", "Wall Fuzz": "wall-of-noise fuzz",
    "Brit Fuzz MkII": "three-transistor fuzz", "Octave Fuzz": "octave-up fuzz", "Orange Dist": "hard-clipping distortion",
    "Rodent": "circuit sim, filter knob", "Plus Dist": "circuit sim, germanium", "Swede Chainsaw": "buzzsaw death-metal tone", "Gold Coast": "circuit, 2x LM386 fuzz", "Brackets": "circuit: octave + RAT + boost",
    "Tweed Bass": "50s tweed, loose and warm", "Blackface 85": "big sparkly clean", "Blackface 22": "small combo, breaks early",
    "Chime 30": "chimey class A", "Plexi 100": "late-60s British stack", "Brit 800": "80s British crunch",
    "Citrus Rock": "thick British, big mids", "Big Watt": "loud, tight, clean", "Midlands 100": "British, doom-approved",
    "Solar 100": "huge US clean, big lows", "Rock Bass V4": "warm tube bass amp", "Fridge Bass": "classic tube bass amp",
    "Mega Gain": "modern high gain",
    "1x12 Open": "combo, airy", "2x12 Open": "big combo", "2x12 Blue": "alnico, chimey", "4x12 Green": "vintage British 4x12",
    "4x12 Modern": "modern, mid-forward", "4x12 Vintage": "70s British, smooth", "4x10 Tweed": "bright, loose",
    "1x12 Closed": "tight, punchy", "8x10 Fridge": "bass cabinet", "2x15 Bass": "deep bass cabinet",
    "Classic Chorus": "warm bucket-brigade chorus", "Wide Chorus": "stereo chorus", "Dimension": "subtle stereo width",
    "Sweep Flange": "slow, gentle flanger", "Jet Flanger": "deep jet flanger", "Orange Phase": "four-stage phaser",
    "Stone Phase": "phaser with feedback", "Vibe Machine": "photocell vibe", "Tremolo": "volume tremolo",
    "Harmonic Trem": "lows and highs in turn", "Vibrato": "pitch vibrato", "Rotary": "rotating speaker, stereo",
    "Digital": "clean repeats", "Analog": "dark bucket-brigade repeats", "Tape Echo": "tape, wow and flutter",
    "Tri-Head Echo": "three tape heads", "Ping Pong": "left / right repeats", "Reverse": "backwards repeats",
    "Lo-Fi": "crunchy, narrow band", "Mod Delay": "chorused repeats",
    "Room": "small room", "Hall": "concert hall", "Cathedral": "very long hall", "Plate": "bright metal plate",
    "Spring": "amp spring tank", "Shimmer": "an octave up in the tail", "Cloud": "huge, slowly moving",
    "Squash Comp": "squashy pedal compressor", "Juicer": "gentle FET squeeze", "Studio VCA": "clean studio compressor",
    "Opto": "smooth optical leveller", "Limiter": "hard limiter",
    "Classic Wah": "classic wah", "V Wah": "vintage, smoother wah", "Auto Wah": "follows your picking",
    "Envelope Funk": "funky envelope filter", "LFO Wah": "wah on a cycle",
    "Step Filter": "random steps, tempo sync", "Seq Filter": "8-step filter pattern", "Random Filter": "gliding random filter",
    "Ladder Sweep": "4-pole ladder, LFO", "Resonator": "ladder opened by picking",
    "Gray OTA": "circuit: OTA squeeze, Ross style", "Citrus Squeeze": "circuit: JFET, Orange Squeezer",
    "Swell": "notes fade in, Slow Gear style", "One Sixty": "RMS studio comp, hard knee",
    "Ring Mod": "metallic ring modulator", "Bit Crush": "fewer bits, lower rate", "Slicer": "chopping gate, tempo sync",
    "Detune": "a few cents apart, stereo",
    "Sub Two": "sub octaves that follow you", "Fat Sub": "synth-like square sub", "Octo Fuzz": "octave-up fuzz, single notes",
}

P_SELECTED, P_PICK_TYPE, P_PICK_MODEL = 106, 107, 108   # the selected block and the pickers' relays (1.2)
# 1.13: the MODEL picker has pages of PAGE_SIZE models, chosen by parameter 117 Model Page (MAX_PAGES steps) with
# arrows at the right end of the bezel. A type with PAGE_SIZE models or fewer shows no arrows.
# MONOLITH_PAGE_SIZE overrides PAGE_SIZE, only to try the arrows on today's lists.
P_PAGE, PAGE_SIZE, MAX_PAGES = 117, int(os.environ.get("MONOLITH_PAGE_SIZE", "16")), 8
PAGE_BTNS = ((452, 34), (488, 52), (542, 34))             # x, width of: previous, "page / pages", next (on the plate's right end)
SEL = "Parameter %d" % P_SELECTED                      # which block the RIG page shows: 0..7, 8 = input / output

# ui.json says visibleWhen <one choice>; that choice names the rule, the types that show the control are here.
# A control with two ranges is written twice (same place, same parameter), one copy a range.
RULES = {1: [(1, 15)],                       # K1, K2 (ui.json: "Gate"): every type but Off
         2: [(2, 3), (5, 15)],               # File / Model (ui.json: "NAM Amp"): every type with a list
         3: [(2, 7), (9, 15)],               # K3 (ui.json: "IR")
         4: [(2, 2), (4, 7), (9, 15)],       # K4 (ui.json: "EQ")
         5: [(2, 2), (6, 7), (9, 11), (14, 15)],   # K5 (ui.json: "Drive")
         6: [(6, 7), (11, 11), (15, 15)],    # K6 (ui.json: "Delay")
         7: [(11, 11)]}                      # K7, K8 (ui.json: "Reverb"): the amps

INK = (12, 12, 13)
PANEL = (27, 27, 30)
EDGE = (58, 58, 64)
BONE = (236, 232, 222)
DIM = (140, 138, 132)
AMBER = (224, 160, 32)

BOLD = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
SANS = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"


def font(path, size):
    return ImageFont.truetype(path, int(size))


def shade(c, k):
    return tuple(max(0, min(255, int(v * k))) for v in c)


# ------------------------------------------------------------------------------------- ordered JSON
class Obj(list):
    """a JSON object as a list of (key, value): TUI.json repeats keys (ui-reference.md 1.8) and their order matters"""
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


def dumps_compact(v):
    """the same JSON without indentation: the MPC reads it the same, and it is much smaller"""
    if isinstance(v, Obj):
        return "{" + ",".join(json.dumps(k) + ":" + dumps_compact(x) for k, x in v) + "}"
    if isinstance(v, list):
        return "[" + ",".join(dumps_compact(x) for x in v) + "]"
    return json.dumps(v)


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
    """a plain dict (insertion order) -> Obj, recursively"""
    if isinstance(d, dict):
        return Obj((k, obj(x)) for k, x in d.items())
    if isinstance(d, list):
        return [obj(x) for x in d]
    return d


# ------------------------------------------------------------------------------------------------- the gear
COLS, TW, GAP, X0 = 9, 135, 6, 8                         # the board: nine places across the screen (8 blocks + in / out)
DTW, DGH = 173, 150                                      # the gear is drawn at this size, then scaled into its place
GEAR_W, GEAR_H = 120, 104
BOARD_Y, BOARD_H = 4, 176                                # a place: number + lamp, gear, type, file name
GEAR_Y, TYPE_Y, FILE_Y = BOARD_Y + 26, BOARD_Y + 132, BOARD_Y + 153


def place_x(i):
    return X0 + i * (TW + GAP)


def knob(d, x, y, r, s, col=BONE):
    d.ellipse(((x - r) * s, (y - r) * s, (x + r) * s, (y + r) * s), fill=(20, 20, 22), outline=(0, 0, 0), width=s)
    d.ellipse(((x - r + 2) * s, (y - r + 2) * s, (x + r - 2) * s, (y + r - 2) * s), outline=(70, 70, 76), width=s)
    d.line((x * s, y * s, (x + r * 0.55) * s, (y - r * 0.75) * s), fill=col, width=2 * s)


def pedal(d, s, col, title, glyph, n_knobs):
    """a stompbox: coloured case, knobs along the top, a drawing of what it does, a footswitch"""
    x0, y0, x1, y1 = (DTW - 120) / 2, 6, (DTW + 120) / 2, DGH - 6
    d.rounded_rectangle((x0 * s, (y0 + 3) * s, x1 * s, (y1 + 3) * s), radius=12 * s, fill=(0, 0, 0))            # shadow
    d.rounded_rectangle((x0 * s, y0 * s, x1 * s, y1 * s), radius=12 * s, fill=shade(col, 0.72), outline=shade(col, 1.15), width=2 * s)
    d.rounded_rectangle(((x0 + 5) * s, (y0 + 5) * s, (x1 - 5) * s, (y0 + 46) * s), radius=8 * s, fill=shade(col, 0.5))
    cx = (x0 + x1) / 2
    for i in range(n_knobs):
        knob(d, cx + (i - (n_knobs - 1) / 2) * (96 / max(n_knobs, 3) + 4), y0 + 25, 12 if n_knobs <= 3 else 10, s)
    glyph(d, s, cx, y0 + 66, INK)
    d.text((cx * s, (y0 + 90) * s), title, font=font(BOLD, 13 * s), fill=INK, anchor="mm")
    d.ellipse(((cx - 12) * s, (y1 - 32) * s, (cx + 12) * s, (y1 - 8) * s), fill=(196, 196, 200), outline=(40, 40, 44), width=2 * s)
    d.ellipse(((cx - 7) * s, (y1 - 27) * s, (cx + 7) * s, (y1 - 13) * s), outline=(120, 120, 126), width=s)


def g_gate(d, s, cx, cy, col):                      # a signal that only passes above a line
    pts = [(cx - 44 + i * 4, cy - (10 if 6 <= i <= 15 else 2) * math.sin(i * 1.3)) for i in range(23)]
    d.line([(x * s, y * s) for x, y in pts], fill=col, width=2 * s, joint="curve")
    d.line(((cx - 46) * s, (cy - 6) * s, (cx + 46) * s, (cy - 6) * s), fill=col, width=s)


def g_drive(d, s, cx, cy, col):                     # a clipped wave
    pts = [(cx - 44 + i * 2, cy - max(-7, min(7, 14 * math.sin(i * 0.36)))) for i in range(45)]
    d.line([(x * s, y * s) for x, y in pts], fill=col, width=2 * s, joint="curve")


def g_eq(d, s, cx, cy, col):                        # three sliders
    for i in (-1, 0, 1):
        x = cx + i * 26
        d.line((x * s, (cy - 11) * s, x * s, (cy + 11) * s), fill=col, width=2 * s)
        y = cy + (-6, 4, -2)[i + 1]
        d.rectangle(((x - 8) * s, (y - 3) * s, (x + 8) * s, (y + 3) * s), fill=col)


def g_delay(d, s, cx, cy, col):                     # repeats, fading
    for i in range(5):
        h = 11 - i * 2.2
        x = cx - 40 + i * 20
        d.rounded_rectangle(((x - 4) * s, (cy - h) * s, (x + 4) * s, (cy + h) * s), radius=2 * s, fill=col)


def g_capture(d, s, cx, cy, col):                   # a small net: this pedal is a neural capture
    pts = ((-30, -8), (-30, 8), (0, -11), (0, 0), (0, 11), (30, 0))
    for a in (0, 1):
        for b in (2, 3, 4):
            d.line(((cx + pts[a][0]) * s, (cy + pts[a][1]) * s, (cx + pts[b][0]) * s, (cy + pts[b][1]) * s), fill=col, width=s)
    for b in (2, 3, 4):
        d.line(((cx + pts[b][0]) * s, (cy + pts[b][1]) * s, (cx + pts[5][0]) * s, (cy + pts[5][1]) * s), fill=col, width=s)
    for x, y in pts:
        d.ellipse(((cx + x - 4) * s, (cy + y - 4) * s, (cx + x + 4) * s, (cy + y + 4) * s), fill=col)


def g_mod(d, s, cx, cy, col):                       # two waves out of step
    for ph, w in ((0.0, 2), (1.6, 1)):
        pts = [(cx - 44 + i * 2, cy - 9 * math.sin(i * 0.29 + ph)) for i in range(45)]
        d.line([(x * s, y * s) for x, y in pts], fill=col, width=w * s, joint="curve")


def g_fuzz(d, s, cx, cy, col):                      # a square wave: everything clipped
    pts = []
    for i in range(5):
        x = cx - 44 + i * 22
        y = cy - 9 if i % 2 == 0 else cy + 9
        pts += [(x, y), (x + 22, y)]
    d.line([(x * s, y * s) for x, y in pts], fill=col, width=2 * s)


def g_comp(d, s, cx, cy, col):                      # a loud and a quiet bar squeezed to one level
    for i, h in enumerate((5, 11, 7, 11, 4, 11, 9)):
        x = cx - 36 + i * 12
        hh = min(h, 8)
        d.rounded_rectangle(((x - 3) * s, (cy - hh) * s, (x + 3) * s, (cy + hh) * s), radius=s, fill=col)
    d.line(((cx - 44) * s, (cy - 9) * s, (cx + 44) * s, (cy - 9) * s), fill=col, width=s)


def wah(d, s, col):
    """a rocker pedal seen from the side and above"""
    x0, y0, x1, y1 = (DTW - 116) / 2, 10, (DTW + 116) / 2, DGH - 8
    d.rounded_rectangle((x0 * s, (y0 + 3) * s, x1 * s, (y1 + 3) * s), radius=14 * s, fill=(0, 0, 0))
    d.rounded_rectangle((x0 * s, y0 * s, x1 * s, y1 * s), radius=14 * s, fill=(36, 36, 40), outline=(90, 90, 96), width=2 * s)
    d.rounded_rectangle(((x0 + 10) * s, (y0 + 10) * s, (x1 - 10) * s, (y1 - 26) * s), radius=10 * s, fill=shade(col, 0.55), outline=shade(col, 1.1), width=2 * s)
    for i in range(7):                                   # the rubber tread
        y = y0 + 20 + i * 12
        d.line(((x0 + 20) * s, y * s, (x1 - 20) * s, y * s), fill=shade(col, 0.35), width=3 * s)
    d.text((DTW / 2 * s, (y1 - 13) * s), "FILTER", font=font(BOLD, 11 * s), fill=shade(col, 1.2), anchor="mm")


def g_reverb(d, s, cx, cy, col):                    # a sound spreading in a room
    for i in range(4):
        r = 7 + i * 8
        d.arc(((cx - 22 - r) * s, (cy - r) * s, (cx - 22 + r) * s, (cy + r) * s), -30, 30, fill=col, width=2 * s)
    d.ellipse(((cx - 26) * s, (cy - 4) * s, (cx - 18) * s, (cy + 4) * s), fill=col)


def amp(d, s, col, label="NAM"):
    """an amp head: tolex box, grille, a control strip"""
    x0, y0, x1, y1 = 7, 26, DTW - 7, DGH - 18
    d.rounded_rectangle((x0 * s, (y0 + 3) * s, x1 * s, (y1 + 3) * s), radius=10 * s, fill=(0, 0, 0))
    d.rounded_rectangle((x0 * s, y0 * s, x1 * s, y1 * s), radius=10 * s, fill=(30, 30, 33), outline=(86, 86, 92), width=2 * s)
    d.rounded_rectangle(((x0 + 40) * s, (y0 - 9) * s, (x1 - 40) * s, (y0 + 2) * s), radius=5 * s, fill=(52, 52, 56))   # the handle
    gx0, gy0, gx1, gy1 = x0 + 9, y0 + 10, x1 - 9, y0 + 58
    d.rectangle((gx0 * s, gy0 * s, gx1 * s, gy1 * s), fill=(56, 46, 30), outline=(110, 96, 70), width=s)
    for i in range(int((gx1 - gx0) / 5)):                                          # grille cloth
        x = gx0 + 3 + i * 5
        d.line((x * s, (gy0 + 2) * s, x * s, (gy1 - 2) * s), fill=(84, 70, 46), width=s)
    d.text(((gx0 + gx1) / 2 * s, (gy0 + gy1) / 2 * s), label, font=font(BOLD, 24 * s), fill=shade(col, 1.05), anchor="mm")
    py0, py1 = gy1 + 8, y1 - 9
    d.rounded_rectangle((gx0 * s, py0 * s, gx1 * s, py1 * s), radius=4 * s, fill=shade(col, 0.85), outline=shade(col, 0.5), width=s)
    for i in range(5):
        knob(d, gx0 + 16 + i * 23, (py0 + py1) / 2, 8, s)
    d.ellipse(((gx1 - 17) * s, ((py0 + py1) / 2 - 4) * s, (gx1 - 9) * s, ((py0 + py1) / 2 + 4) * s), fill=(250, 70, 50))


def cab(d, s, col):
    """a cabinet: two speakers behind a grille"""
    x0, y0, x1, y1 = 7, 18, DTW - 7, DGH - 14
    d.rounded_rectangle((x0 * s, (y0 + 3) * s, x1 * s, (y1 + 3) * s), radius=10 * s, fill=(0, 0, 0))
    d.rounded_rectangle((x0 * s, y0 * s, x1 * s, y1 * s), radius=10 * s, fill=(30, 30, 33), outline=(86, 86, 92), width=2 * s)
    d.rounded_rectangle(((x0 + 8) * s, (y0 + 8) * s, (x1 - 8) * s, (y1 - 8) * s), radius=5 * s, fill=shade(col, 0.34), outline=shade(col, 0.7), width=s)
    for cx in (DTW / 2 - 37, DTW / 2 + 37):
        cy, r = (y0 + y1) / 2, 33
        d.ellipse(((cx - r) * s, (cy - r) * s, (cx + r) * s, (cy + r) * s), fill=(22, 22, 24), outline=shade(col, 0.8), width=2 * s)
        d.ellipse(((cx - r + 8) * s, (cy - r + 8) * s, (cx + r - 8) * s, (cy + r - 8) * s), outline=(60, 60, 64), width=s)
        d.ellipse(((cx - 11) * s, (cy - 11) * s, (cx + 11) * s, (cy + 11) * s), fill=(44, 44, 48), outline=(90, 90, 96), width=s)


def empty(d, s):
    x0, y0, x1, y1 = 34, 22, DTW - 34, DGH - 22
    for i in range(0, 16, 2):                                                      # a dashed outline: a free place on the board
        for y in (y0, y1):
            d.line(((x0 + (x1 - x0) * i / 15) * s, y * s, (x0 + (x1 - x0) * (i + 1) / 15) * s, y * s), fill=(84, 84, 90), width=2 * s)
        for x in (x0, x1):
            d.line((x * s, (y0 + (y1 - y0) * i / 15) * s, x * s, (y0 + (y1 - y0) * (i + 1) / 15) * s), fill=(84, 84, 90), width=2 * s)
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    d.line(((cx - 12) * s, cy * s, (cx + 12) * s, cy * s), fill=(110, 110, 116), width=3 * s)
    d.line((cx * s, (cy - 12) * s, cx * s, (cy + 12) * s), fill=(110, 110, 116), width=3 * s)


def tile(t):
    s = 3
    im = Image.new("RGBA", (DTW * s, DGH * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    col = COLOUR[t]
    if t == 0:
        empty(d, s)
    elif t in (2, 11):
        amp(d, s, col, "NAM" if t == 2 else "AMP")
    elif t in (3, 12):
        cab(d, s, col)
    elif t == 14:
        wah(d, s, col)
    else:
        glyph, name, n = {1: (g_gate, "GATE", 2), 4: (g_eq, "EQ", 4), 5: (g_drive, "DRIVE", 3), 6: (g_delay, "DELAY", 3),
                          7: (g_reverb, "REVERB", 3), 8: (g_capture, "NAM PEDAL", 2), 9: (g_mod, "MOD", 3),
                          10: (g_fuzz, "FUZZ", 3), 13: (g_comp, "COMP", 3)}[t]
        pedal(d, s, col, name, glyph, n)
    im = im.resize((GEAR_W, GEAR_H), Image.LANCZOS)
    out = Image.new("RGBA", (TW, GEAR_H), (0, 0, 0, 0))
    out.paste(im, ((TW - GEAR_W) // 2, 0))
    return out


def strip(frames):
    w, h = frames[0].size
    im = Image.new("RGBA", (w, h * len(frames)), (0, 0, 0, 0))
    for i, f in enumerate(frames):
        im.paste(f, (0, i * h))
    return im


def lamp(on):
    s, n = 4, 26
    im = Image.new("RGBA", (n * s, n * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    c = n * s / 2
    if on:
        g = Image.new("RGBA", im.size, (0, 0, 0, 0))
        ImageDraw.Draw(g).ellipse((c - 11 * s, c - 11 * s, c + 11 * s, c + 11 * s), fill=(255, 70, 40, 190))
        im = Image.alpha_composite(im, g.filter(ImageFilter.GaussianBlur(3 * s)))
        d = ImageDraw.Draw(im)
    d.ellipse((c - 7 * s, c - 7 * s, c + 7 * s, c + 7 * s), fill=(255, 84, 52) if on else (64, 26, 22), outline=(0, 0, 0), width=s)
    d.ellipse((c - 4 * s, c - 5 * s, c, c - s), fill=(255, 190, 170) if on else (96, 50, 44))
    return im.resize((n, n), Image.LANCZOS)


def select_frame(on):
    """the selected place's outline (a Button image: drawn at its own size, so it is exactly a place)"""
    s = 2
    # not fully transparent: if the MPC only takes touches on a button's visible pixels, an invisible one would be dead
    im = Image.new("RGBA", (TW * s, BOARD_H * s), (0, 0, 0, 6))
    if on:
        d = ImageDraw.Draw(im)
        d.rounded_rectangle((s, s, TW * s - s - 1, BOARD_H * s - s - 1), radius=10 * s, outline=AMBER, width=3 * s)
        d.polygon(((TW / 2 - 12) * s, BOARD_H * s - 1, (TW / 2 + 12) * s, BOARD_H * s - 1, TW / 2 * s, (BOARD_H - 11) * s), fill=AMBER)
    return im.resize((TW, BOARD_H), Image.LANCZOS)


TUNER_W, TUNER_H, TUNER_FRAMES = 440, 92, 51
METER_W, METER_H, METER_FRAMES = 560, 40, 61            # the input meter: a frame a dB, -60 .. 0          # the needle: a frame every 2 cents, -50 .. +50


def tuner_frame(k):
    s = 2
    cents = -50 + 2 * k
    ok = abs(cents) <= 3
    im = Image.new("RGBA", (TUNER_W * s, TUNER_H * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((0, 0, TUNER_W * s - 1, TUNER_H * s - 1), radius=9 * s, fill=(14, 14, 16), outline=(40, 150, 90) if ok else EDGE, width=s)
    x0, x1, y = 28, TUNER_W - 28, 56
    d.line((x0 * s, y * s, x1 * s, y * s), fill=(84, 84, 90), width=2 * s)
    for c in range(-50, 51, 10):
        x = x0 + (x1 - x0) * (c + 50) / 100
        d.line((x * s, (y - (12 if c % 50 == 0 else 7)) * s, x * s, y * s), fill=(120, 120, 126), width=s)
    cx = (x0 + x1) / 2
    d.rectangle(((cx - 7) * s, (y - 20) * s, (cx + 7) * s, (y + 8) * s), outline=(60, 190, 110), width=2 * s)   # the target
    f = font(BOLD, 11 * s)
    d.text((x0 * s, (y + 20) * s), "FLAT", font=f, fill=DIM, anchor="lm")
    d.text((x1 * s, (y + 20) * s), "SHARP", font=f, fill=DIM, anchor="rm")
    x = x0 + (x1 - x0) * (cents + 50) / 100
    col = (70, 220, 120) if ok else AMBER
    d.polygon(((x - 9) * s, (y - 34) * s, (x + 9) * s, (y - 34) * s, x * s, (y - 14) * s), fill=col)
    d.rectangle(((x - 2) * s, (y - 16) * s, (x + 2) * s, (y + 6) * s), fill=col)
    return im.resize((TUNER_W, TUNER_H), Image.LANCZOS)


PLATE_W, PLATE_H = 560, 34


def plate(title, col, lit=True):
    s = 2
    im = Image.new("RGBA", (PLATE_W * s, PLATE_H * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((0, 0, PLATE_W * s - 1, PLATE_H * s - 1), radius=7 * s, fill=shade(col, 0.30), outline=shade(col, 0.9), width=s)
    d.rounded_rectangle((0, 0, 14 * s, PLATE_H * s - 1), radius=6 * s, fill=col)
    d.text((30 * s, PLATE_H * s / 2), title, font=font(BOLD, 17 * s), fill=shade(col, 1.25) if lit else DIM, anchor="lm")
    return im.resize((PLATE_W, PLATE_H), Image.LANCZOS)


# --------------------------------------------------------------------------------------------- backgrounds
def board():
    im = Image.new("RGB", (W, H), INK)
    px = im.load()
    for y in range(H):                                   # a faint vertical falloff, like a lit stage floor
        k = 1.0 + 0.5 * math.sin(math.pi * y / H)
        for x in range(W):
            px[x, y] = shade(INK, k)
    n = Image.effect_noise((W, H), 9).convert("RGB")
    return Image.blend(im, n, 0.035)


EDIT_Y = BOARD_Y + BOARD_H + 6                           # under the board: the selected block's settings (three rows)
ROW_SHIFT = {196: 232, 346: 364, 497: 496}               # the generator's rows 1-3 -> RIG's tighter rows
RIG_PANEL = (16, EDIT_Y + 42, W - 16, H - 10)            # the LCD of the watch face, on RIG
TAB_X, TAB_W, TAB_H = (600, 728, 856), 120, 32           # the EDIT / TYPE / MODEL buttons on the bezel
TUNER_BTN = (1000, EDIT_Y + 5, 130, 32)
TYPE_CELL, TYPE_COLS = (144, 176), 8                     # the type picker: 8 x 2 (1.6: sixteen types)
MODEL_CELL, MODEL_COLS = (300, 88), 4                    # the model picker: 4 x 4


def bg_rig():
    s = 2
    im = board().resize((W * s, H * s), Image.BICUBIC)
    d = ImageDraw.Draw(im)
    f_num, f_small = font(BOLD, 16 * s), font(BOLD, 12 * s)
    cy = GEAR_Y + GEAR_H / 2
    d.line((0, cy * s, W * s, cy * s), fill=(0, 0, 0), width=9 * s)                # the cable through the whole board
    d.line((0, cy * s, W * s, cy * s), fill=(70, 70, 76), width=5 * s)
    for i in range(COLS):
        x = place_x(i)
        d.rounded_rectangle((x * s, BOARD_Y * s, (x + TW) * s, (BOARD_Y + BOARD_H) * s), radius=10 * s, fill=PANEL, outline=EDGE, width=s)
        if i < BLOCKS:
            d.ellipse(((x + 6) * s, (BOARD_Y + 5) * s, (x + 26) * s, (BOARD_Y + 25) * s), fill=(48, 48, 54))
            d.text(((x + 16) * s, (BOARD_Y + 15) * s), "%d" % (i + 1), font=f_num, fill=BONE, anchor="mm")
    # the last place: the input / output box
    x = place_x(BLOCKS)
    bx0, by0, bx1, by1 = x + 12, GEAR_Y + 10, x + TW - 12, GEAR_Y + GEAR_H - 10
    d.rounded_rectangle((bx0 * s, by0 * s, bx1 * s, by1 * s), radius=8 * s, fill=(34, 34, 38), outline=AMBER, width=2 * s)
    for k, name in enumerate(("IN", "OUT")):
        jx, jy = (bx0 + bx1) / 2 + (k * 2 - 1) * 27, (by0 + by1) / 2 - 8
        d.ellipse(((jx - 15) * s, (jy - 15) * s, (jx + 15) * s, (jy + 15) * s), fill=(150, 150, 156), outline=(20, 20, 22), width=2 * s)
        d.ellipse(((jx - 7) * s, (jy - 7) * s, (jx + 7) * s, (jy + 7) * s), fill=(10, 10, 12))
        d.text((jx * s, (jy + 30) * s), name, font=f_small, fill=AMBER, anchor="mm")
    d.text(((x + TW / 2) * s, (TYPE_Y + 11) * s), "In / Out", font=font(SANS, 16 * s), fill=BONE, anchor="mm")
    # the settings area
    d.rounded_rectangle((8 * s, EDIT_Y * s, (W - 8) * s, (H - 4) * s), radius=12 * s, fill=PANEL, outline=EDGE, width=s)
    d.text(((W - 22) * s, (EDIT_Y + 23) * s), "TOUCH A BLOCK TO EDIT IT", font=f_small, fill=DIM, anchor="rm")
    return im.resize((W, H), Image.LANCZOS)


def bg_block(n):
    s = 2
    im = board().resize((W * s, H * s), Image.BICUBIC)
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((8 * s, 4 * s, (W - 8) * s, (H - 4) * s), radius=12 * s, fill=PANEL, outline=EDGE, width=s)
    d.text((26 * s, 40 * s), "BLOCK %d" % n, font=font(BOLD, 24 * s), fill=BONE, anchor="lm")
    return im.resize((W, H), Image.LANCZOS)


# ------------------------------------------------------------------------------------------------ the skin
def entry(name, wtype, data, bounds, invalidating=None, focus="No"):
    # "Hide" when the widget's own handle is invalid only for widgets bound to something: a text label's handle is
    # "Invalid" by design, and "Hide" made every conditional label disappear on the MPC (1.4.1: the empty MODEL page)
    unbound = data.get("handleName") in (None, "Invalid")
    b = {"version": 2 if invalidating else 1, "acceptsHWFocus": focus,
         "showWhenDataModelInvalid": "Hide" if invalidating and not unbound else "Show", "whenVisible": "Always",
         "boundsType": "Absolute", "bounds": "%d %d %d %d" % bounds}
    if invalidating:
        b["additionalInvalidatingHandles"] = invalidating
    return obj({"version": 2, "componentData": {"version": 1, "name": name, "type": wtype, "data": data},
                "handle remapping": {"version": 1, "map": []}, "bounds": b})


def image(name, fname, bounds, invalidating=None):
    return entry(name, "Image", {"version": 2, "imageType": "Regular", "colour": "0", "image": fname}, bounds, invalidating)


def film(name, fname, frames, handle, bounds, invalidating=None):
    return entry(name, "Image", {"version": 2, "imageType": "FilmStrip", "colour": "0", "image": fname,
                                 "numFrames": frames, "handleName": handle}, bounds, invalidating)


def value_label(name, handle, bounds, colour, height, invalidating=None):
    return entry(name, "Label",
                 {"version": 1,
                  "textStyle": {"version": 1, "font": {"version": 1, "name": "Titillium Web", "style": "Regular", "height": float(height)},
                                "colour": colour, "justification": "horizontallyCentred verticallyCentred", "case": "Original"},
                  "type": "Value", "handleName": handle}, bounds, invalidating)


def shift(e):
    """move an entry the generator placed in rows 1-3 into RIG's tighter rows"""
    b = e.get("bounds")
    x, y, w, h = (int(v) for v in b.get("bounds").split())
    for y0, y1 in ROW_SHIFT.items():
        if y0 - 40 <= y <= y0 + 60:
            b.set("bounds", "%d %d %d %d" % (x, y + (y1 - y0), w, h))
            return


def text_label(name, text, bounds, colour, height, invalidating=None, just="horizontallyCentred verticallyCentred", style="Regular"):
    return entry(name, "Label",
                 {"version": 1,
                  "textStyle": {"version": 1, "font": {"version": 1, "name": "Titillium Web", "style": style, "height": float(height)},
                                "colour": colour, "justification": just, "case": "Original"},
                  "type": "Text", "handleName": "Invalid", "text": text}, bounds, invalidating)


def text_to_images(tui):
    """1.5: every fixed-text Label (ours and the generator's radio choices) becomes an Image of the same size with the
    text in a pixel font: the MPC showed none of them, and its fonts are not pixel fonts"""
    made = {}

    def convert(e):
        cd = e.get("componentData")
        if cd.get("type") != "Label":
            return
        data = cd.get("data")
        if data.get("type") != "Text":
            return
        text = data.get("text")
        style = data.get("textStyle")
        height = style.get("font").get("height")
        colour = style.get("colour")
        just = style.get("justification")
        b = e.get("bounds")
        x, y, w, h = [int(float(v)) for v in b.get("bounds").split()]
        kind = "title" if height >= 28 else ("name" if height >= 24 else "body")
        fill = tuple(int(colour[i:i + 2], 16) for i in (2, 4, 6))
        key = (text, w, h, kind, fill, just)
        if key not in made:
            fname = "txt_%s.png" % hashlib.md5(repr(key).encode()).hexdigest()[:10]
            T.text_image(text, w, h, kind, fill, just).save(os.path.join(SKINS, fname), optimize=True)
            made[key] = fname
        cd.set("type", "Image")
        cd.set("data", obj({"version": 2, "imageType": "Regular", "colour": "0", "image": made[key]}))
        b.set("showWhenDataModelInvalid", "Show")

    def walk(o):
        if isinstance(o, Obj):
            if o.has("componentData") and o.has("bounds"):
                convert(o)
            for _, v in o:
                walk(v)
        elif isinstance(o, list):
            for v in o:
                walk(v)
    walk(tui)
    print("make_skin: %d fixed texts drawn as images" % len(made))


def button(name, on_img, off_img, bid, n, handle, bounds, invalidating=None):
    return entry(name, "Button", {"version": 2, "onImage": on_img, "offImage": off_img, "buttonId": bid,
                                  "numButtonsInGroup": n, "handleName": handle, "gestureBehaviour": "Instant"},
                 bounds, invalidating, focus="Yes")


TUNER_OFF = "IndexedEnabling/0/2/Parameter %d" % P_TUNER
TUNER_ON = "IndexedEnabling/1/2/Parameter %d" % P_TUNER


def view(i):
    return "IndexedEnabling/%d/3/%s" % (i, VIEW)


def selected(i):
    return "IndexedEnabling/%d/%d/%s" % (i, COLS, SEL)


def only_when(e, handle):
    """add a visibility condition to an entry the generator wrote"""
    b = e.get("bounds")
    b.set("version", 2)
    b.set("showWhenDataModelInvalid", "Hide")
    b.set("additionalInvalidatingHandles", (b.get("additionalInvalidatingHandles") if b.has("additionalInvalidatingHandles") else []) + [handle])


def widen(entries):
    """the generator's "shown for choice i of Type" -> the ranges of RULES (an entry a range)"""
    out = []
    for e in entries:
        b = e.get("bounds")
        hs = b.get("additionalInvalidatingHandles") if b.has("additionalInvalidatingHandles") else []
        m = next((re.fullmatch(r"IndexedEnabling/(\d+)/(\d+)/(Parameter \d+)", h) for h in hs
                  if re.fullmatch(r"IndexedEnabling/(\d+)/(\d+)/(Parameter \d+)", h)), None)
        if m is None:
            out.append(e)
            continue
        for lo, hi in RULES[int(m.group(1))]:
            c = loads(dumps(e))
            c.get("bounds").set("additionalInvalidatingHandles",
                                ["RangedEnabling/%d/%d/%s/%s" % (lo, hi, m.group(2), m.group(3)) if h == m.group(0) else h for h in hs])
            out.append(c)
    return out


def build_skin():
    params = os.path.join(PROJ, "build", "params.json")
    if not os.path.isfile(params):
        sys.exit("make_skin: build the plugin once first (build/params.json is missing)")
    names = [p["name"] for p in json.load(open(params))["params"]]
    for b in range(BLOCKS):          # the handles written below are parameter numbers: make sure they still mean what we think
        if names[par(b, P_TYPE)] != "Block %d" % (b + 1) or names[par(b, P_FILE)] != "%d File" % (b + 1) or names[par(b, P_ON)] != "%d On" % (b + 1) \
                or names[par(b, 11)] != "%d K8" % (b + 1):
            sys.exit("make_skin: the parameter layout changed; update par() / P_* in this script")
    if (names[P_SELECTED], names[P_PICK_TYPE], names[P_PICK_MODEL], names[P_PAGE]) != ("Selected", "Pick Type", "Pick Model", "Model Page"):
        sys.exit("make_skin: the pickers' parameters moved; update P_SELECTED / P_PICK_* in this script")
    if (names[P_INLEVEL], names[P_AUTO]) != ("In Level", "Auto Level"):
        sys.exit("make_skin: the meter's parameters moved; update P_INLEVEL / P_AUTO in this script")
    if (names[P_TUNER], names[P_NOTE], names[P_CENTS]) != ("Tuner", "Note", "Cents"):
        sys.exit("make_skin: the tuner's parameters moved; update P_TUNER / P_NOTE / P_CENTS in this script")
    tmp = os.path.join(PROJ, "build", "skin-gen")
    shutil.rmtree(tmp, ignore_errors=True)
    subprocess.check_call([sys.executable, os.path.join(SDK, "tools", "gen_ui.py"), "--params", params, "--ui",
                           os.path.join(PROJ, "ui.json"), "--out", tmp, "--kit-cache", os.path.join(PROJ, "build")])
    shutil.rmtree(SKINS, ignore_errors=True)
    shutil.copytree(tmp, SKINS)

    print("make_skin: drawing")
    tiles = [T.tile(t, TW, GEAR_W, GEAR_H) for t in range(len(TYPES))]
    # 1.8: on the board, a block whose type has a model list shows that model's miniature (strips "mini_<t>.png",
    # one frame per model, following the block's Model parameter); the type picture stays for the others
    import thumbs
    blank = Image.new("RGBA", (TW, GEAR_H), (0, 0, 0, 0))
    strip([blank if t in MODELS else tiles[t] for t in range(len(TYPES))]).save(os.path.join(SKINS, "tile.png"), optimize=True)
    for t, names in MODELS.items():
        frames = []
        for name in names:
            fr = Image.new("RGBA", (TW, GEAR_H), (0, 0, 0, 0))
            th = thumbs.thumb(name, GEAR_H)
            if th is not None:
                fr.alpha_composite(th, ((TW - GEAR_H) // 2, 0))
            frames.append(fr)
        strip(frames).save(os.path.join(SKINS, "mini_%d.png" % t), optimize=True)
    strip([T.lamp(False), T.lamp(True)]).save(os.path.join(SKINS, "lamp.png"), optimize=True)
    strip([T.plate(TITLE[t], COLOUR[t], t > 0, PLATE_W, PLATE_H) for t in range(len(TYPES))]).save(os.path.join(SKINS, "plate.png"), optimize=True)
    T.plate("INPUT  /  OUTPUT", T.PRINT_ORANGE, True, PLATE_W, PLATE_H).save(os.path.join(SKINS, "plate_io.png"), optimize=True)
    strip([T.tuner_frame(k, TUNER_W, TUNER_H, TUNER_FRAMES) for k in range(TUNER_FRAMES)]).save(os.path.join(SKINS, "tuner.png"), optimize=True)
    T.select_frame(True, TW, BOARD_H).save(os.path.join(SKINS, "sel_on.png"), optimize=True)
    T.select_frame(False, TW, BOARD_H).save(os.path.join(SKINS, "sel_off.png"), optimize=True)
    geo = dict(COLS=COLS, TW=TW, GAP=GAP, X0=X0, BOARD_Y=BOARD_Y, BOARD_H=BOARD_H, GEAR_Y=GEAR_Y, GEAR_H=GEAR_H, TYPE_Y=TYPE_Y,
               EDIT_Y=EDIT_Y, BLOCKS=BLOCKS, ghost=T.ghost_of(tiles), PANEL=RIG_PANEL)
    T.bg_rig(W, H, geo).save(os.path.join(SKINS, "bg_rig.jpg"), quality=90, subsampling=0)
    T.plate("TUNER", T.PRINT_ORANGE, True, PLATE_W, PLATE_H).save(os.path.join(SKINS, "plate_tuner.png"), optimize=True)
    for i, name in enumerate(("EDIT", "TYPE", "MODEL")):
        T.bezel_button(name, True, TAB_W, TAB_H).save(os.path.join(SKINS, "tab_%d_on.png" % i), optimize=True)
        T.bezel_button(name, False, TAB_W, TAB_H).save(os.path.join(SKINS, "tab_%d_off.png" % i), optimize=True)
    T.bezel_button("TUNER", True, TUNER_BTN[2], TUNER_BTN[3]).save(os.path.join(SKINS, "tuner_btn_on.png"), optimize=True)
    T.bezel_button("TUNER", False, TUNER_BTN[2], TUNER_BTN[3], T.PRINT_ORANGE).save(os.path.join(SKINS, "tuner_btn_off.png"), optimize=True)
    T.lcd_button("LISTENING...", True, 220, 50).save(os.path.join(SKINS, "auto_on.png"), optimize=True)
    T.lcd_button("AUTO LEVEL", False, 220, 50).save(os.path.join(SKINS, "auto_off.png"), optimize=True)
    for t in range(len(TYPES)):
        T.type_button(t, TYPES[t], True, *TYPE_CELL).save(os.path.join(SKINS, "type_%d_on.png" % t), optimize=True)
        T.type_button(t, TYPES[t], False, *TYPE_CELL).save(os.path.join(SKINS, "type_%d_off.png" % t), optimize=True)
    for nm, lab in (("prev", "<"), ("next", ">")):
        T.bezel_button(lab, True, PAGE_BTNS[0][1], TAB_H).save(os.path.join(SKINS, "pg_%s_on.png" % nm), optimize=True)
        T.bezel_button(lab, False, PAGE_BTNS[0][1], TAB_H).save(os.path.join(SKINS, "pg_%s_off.png" % nm), optimize=True)
    T.model_frame(True, *MODEL_CELL).save(os.path.join(SKINS, "model_on.png"), optimize=True)
    T.model_frame(False, *MODEL_CELL).save(os.path.join(SKINS, "model_off.png"), optimize=True)
    T.meter_strip(METER_W, METER_H, METER_FRAMES).save(os.path.join(SKINS, "meter.png"), optimize=True)
    # the SDK kit's controls, redrawn as LCD segments (same file names, sizes and frame counts)
    for name, frames, make in (("knob_uni.png", 127, lambda w, h, n: T.knob_strip(w, h, n, False)),
                               ("knob_bi.png", 127, lambda w, h, n: T.knob_strip(w, h, n, True)),
                               ("fader_h_uni.png", 127, lambda w, h, n: T.fader_strip(w, h, n, False)),
                               ("fader_h_bi.png", 127, lambda w, h, n: T.fader_strip(w, h, n, True))):
        f = os.path.join(SKINS, name)
        if os.path.isfile(f):
            w, hh = Image.open(f).size
            make(w, hh // frames, frames).save(f, optimize=True)
    for name, make in (("toggle_on.png", lambda w, h: T.toggle(True, w, h)), ("toggle_off.png", lambda w, h: T.toggle(False, w, h)),
                       ("seg2_on.png", lambda w, h: T.seg_button(True, w, h)), ("seg2_off.png", lambda w, h: T.seg_button(False, w, h)),
                       ("seg3_on.png", lambda w, h: T.seg_button(True, w, h)), ("seg3_off.png", lambda w, h: T.seg_button(False, w, h))):
        f = os.path.join(SKINS, name)
        if os.path.isfile(f):
            make(*Image.open(f).size).save(f, optimize=True)

    path = os.path.join(SKINS, "TUI.json")
    txt = open(path, encoding="utf-8").read()

    # every text the MPC writes on the LCD panels: LCD ink (names a little lighter); the focus frame in watch orange
    txt = txt.replace('"colour": "ffffffff"', '"colour": "%s"' % T.TXT_INK).replace('"colour": "ff6a6a6c"', '"colour": "%s"' % T.TXT_NAME)
    txt = txt.replace('"outlineColour": "ffe0a020"', '"outlineColour": "%s"' % T.TXT_FOCUS)
    tui = loads(txt)
    tabs = tui.get("pageData").get("tabs")
    by_name = {t.get("tabName"): t for t in tabs}

    def entries(tab):
        return by_name[tab].get("componentDefinition").get("componentsData")

    for t in tabs:                                       # one choice -> ranges of choices
        e = t.get("componentDefinition").get("componentsData")
        e[:] = widen(e)
    # RIG: what the generator put there is the input / output box's settings
    rig = entries("RIG")
    for e in rig:
        only_when(e, selected(BLOCKS))
        only_when(e, TUNER_OFF)
        shift(e)
    art, plates, buttons, controls, pickers = [image("board", "bg_rig.jpg", (0, 0, W, H))], [], [], [], []
    px0, py0 = RIG_PANEL[0] + 12, RIG_PANEL[1] + 10
    for b in range(BLOCKS):
        x = place_x(b)
        t = "Parameter %d" % par(b, P_TYPE)
        f = "Parameter %d" % par(b, P_FILE)
        art += [film("gear %d" % (b + 1), "tile.png", len(TYPES), t, (x, GEAR_Y, TW, GEAR_H)),
                film("lamp %d" % (b + 1), "lamp.png", 2, "Parameter %d" % par(b, P_ON), (x + TW - 30, BOARD_Y + 3, 26, 26)),
                value_label("type %d" % (b + 1), t, (x, TYPE_Y, TW, 22), T.TXT_INK, 20),
                value_label("file %d" % (b + 1), f, (x + 2, FILE_Y, TW - 4, 20), T.TXT_INK, 16)]
        for tt, names in MODELS.items():                 # the model's miniature, when the block has that type
            art.append(film("mini %d.%d" % (b + 1, tt), "mini_%d.png" % tt, len(names), f, (x, GEAR_Y, TW, GEAR_H),
                            ["IndexedEnabling/%d/%d/%s" % (tt, len(TYPES), t)]))
        for e in entries("E%d" % (b + 1)):               # EDIT: this block's controls, from its helper page, in RIG's rows
            only_when(e, selected(b))
            only_when(e, view(0))
            only_when(e, TUNER_OFF)
            shift(e)
            controls.append(e)
    # one set of pickers for every block: they edit the relays Pick Type / Pick Model, which the plugin copies to
    # the selected block (and back when another block is selected)
    any_block = "RangedEnabling/0/%d/%d/%s" % (BLOCKS - 1, COLS, SEL)
    pt, pm = "Parameter %d" % P_PICK_TYPE, "Parameter %d" % P_PICK_MODEL
    plates.append(film("plate", "plate.png", len(TYPES), pt, (20, EDIT_Y + 6, PLATE_W, PLATE_H), [any_block, TUNER_OFF]))
    cond = [any_block, view(1), TUNER_OFF]
    for k in range(len(TYPES)):                          # TYPE: the sixteen types as pictures
        c, r = k % TYPE_COLS, k // TYPE_COLS
        bx, by = px0 + c * (TYPE_CELL[0] + 10), py0 + r * (TYPE_CELL[1] + 6)
        pickers.append(button("type %d" % k, "type_%d_on.png" % k, "type_%d_off.png" % k, k, len(TYPES), pt, (bx, by, TYPE_CELL[0], TYPE_CELL[1]), cond))
    pg = "Parameter %d" % P_PAGE
    for tt, names in MODELS.items():                     # MODEL: the models of the selected block's type, by name
        cond = [any_block, view(2), TUNER_OFF, "IndexedEnabling/%d/%d/%s" % (tt, len(TYPES), pt)]
        pages = min(MAX_PAGES, -(-len(names) // PAGE_SIZE))
        if pages > 1:                                    # 1.13: page arrows and "page / pages" for this type
            by = EDIT_Y + 7
            for p in range(pages):
                pc = cond + ["IndexedEnabling/%d/%d/%s" % (p, MAX_PAGES, pg)]
                fname = "pg_%d_%d.png" % (p + 1, pages)
                T.text_image("%d/%d" % (p + 1, pages), PAGE_BTNS[1][1], TAB_H, "name", (178, 188, 158),
                             "horizontallyCentred verticallyCentred").save(os.path.join(SKINS, fname), optimize=True)
                pickers.append(image("page %d.%d" % (tt, p), fname, (PAGE_BTNS[1][0], by, PAGE_BTNS[1][1], TAB_H), pc))
                if p > 0:
                    pickers.append(button("page prev %d.%d" % (tt, p), "pg_prev_on.png", "pg_prev_off.png", p - 1, MAX_PAGES, pg,
                                          (PAGE_BTNS[0][0], by, PAGE_BTNS[0][1], TAB_H), pc))
                if p < pages - 1:
                    pickers.append(button("page next %d.%d" % (tt, p), "pg_next_on.png", "pg_next_off.png", p + 1, MAX_PAGES, pg,
                                          (PAGE_BTNS[2][0], by, PAGE_BTNS[2][1], TAB_H), pc))
        for i, name in enumerate(names[:pages * PAGE_SIZE]):
            c, r = (i % PAGE_SIZE) % MODEL_COLS, (i % PAGE_SIZE) // MODEL_COLS
            bx, by = px0 + c * (MODEL_CELL[0] + 6), py0 + r * (MODEL_CELL[1] + 5)
            # 1.5: the name and its line are drawn into the button's images (the MPC showed no fixed text)
            stem = "model_%d_%d" % (tt, i)
            T.model_button(name, DESC.get(name, ""), True, *MODEL_CELL).save(os.path.join(SKINS, stem + "_on.png"), optimize=True)
            T.model_button(name, DESC.get(name, ""), False, *MODEL_CELL).save(os.path.join(SKINS, stem + "_off.png"), optimize=True)
            on_page = cond + (["IndexedEnabling/%d/%d/%s" % (i // PAGE_SIZE, MAX_PAGES, pg)] if pages > 1 else [])
            pickers.append(button("pick %d.%d" % (tt, i), stem + "_on.png", stem + "_off.png", i, len(names), pm, (bx, by, MODEL_CELL[0], MODEL_CELL[1]), on_page))
    for lo, hi in ((0, 4), (8, 8)):                      # types without a list: say where the file is chosen
        pickers.append(text_label("nolist %d" % lo, "This type has no list: choose its file (captures, IRs) with the Model field in EDIT.",
                                  (px0, py0 + 140, RIG_PANEL[2] - RIG_PANEL[0] - 24, 60), T.TXT_NAME, 26,
                                  [any_block, view(2), TUNER_OFF, "RangedEnabling/%d/%d/%d/%s" % (lo, hi, len(TYPES), pt)]))
    plates.append(image("plate io", "plate_io.png", (20, EDIT_Y + 6, PLATE_W, PLATE_H), [selected(BLOCKS), TUNER_OFF]))
    plates.append(image("plate tuner", "plate_tuner.png", (20, EDIT_Y + 6, PLATE_W, PLATE_H), [TUNER_ON]))
    # the bezel's buttons: EDIT / TYPE / MODEL for a block, and TUNER always
    tabs_cond = [any_block, TUNER_OFF]
    for i in range(3):
        buttons.append(button("view %d" % i, "tab_%d_on.png" % i, "tab_%d_off.png" % i, i, 3, VIEW, (TAB_X[i], EDIT_Y + 5, TAB_W, TAB_H), tabs_cond))
    buttons.append(button("tuner", "tuner_btn_on.png", "tuner_btn_off.png", 1, 1, "Parameter %d" % P_TUNER, TUNER_BTN))
    # In / Out: the input meter and Auto Level, in the free first row
    io = [selected(BLOCKS), TUNER_OFF]
    my = ROW_SHIFT[YS[1]]
    meter = [text_label("meter title", "INPUT LEVEL", (XS[0] + 6, my, 300, 30), T.TXT_NAME, 24, io, "left verticallyCentred"),
             film("meter", "meter.png", METER_FRAMES, "Parameter %d" % P_INLEVEL, (XS[0] + 6, my + 36, METER_W, METER_H), io),
             value_label("meter value", "Parameter %d" % P_INLEVEL, (XS[0] + METER_W + 16, my + 28, 110, 54), T.TXT_INK, 34, io),
             button("auto level", "auto_on.png", "auto_off.png", 1, 1, "Parameter %d" % P_AUTO, (XS[2] + 40, my + 30, 220, 50), io),
             text_label("meter hint", "Play hard: peaks near -12 dB.", (XS[3] - 30, my + 6, 300, 36), T.TXT_NAME, 20, io, "left verticallyCentred"),
             text_label("meter hint 2", "Too low? Tap AUTO LEVEL and play.", (XS[3] - 30, my + 40, 300, 36), T.TXT_NAME, 20, io, "left verticallyCentred")]
    # the tuner, in place of the settings while TUNER is on
    cx = (RIG_PANEL[0] + RIG_PANEL[2]) // 2
    tuner = [value_label("tuner note", "Parameter %d" % P_NOTE, (cx - 200, RIG_PANEL[1] + 20, 400, 130), T.TXT_INK, 120, [TUNER_ON]),
             film("tuner needle", "tuner.png", TUNER_FRAMES, "Parameter %d" % P_CENTS, (cx - TUNER_W // 2, RIG_PANEL[1] + 160, TUNER_W, TUNER_H), [TUNER_ON]),
             film("tuner meter", "meter.png", METER_FRAMES, "Parameter %d" % P_INLEVEL, (cx - METER_W // 2, RIG_PANEL[1] + 290, METER_W, METER_H), [TUNER_ON]),
             text_label("tuner hint", "Tap TUNER again to go back.  The sound is not muted.", (cx - 400, RIG_PANEL[1] + 340, 800, 32), T.TXT_NAME, 22, [TUNER_ON])]
    for i in range(COLS):                                # touch a place to select it
        buttons.append(entry("select %d" % (i + 1), "Button",
                             {"version": 2, "onImage": "sel_on.png", "offImage": "sel_off.png", "buttonId": i,
                              "numButtonsInGroup": COLS, "handleName": SEL, "gestureBehaviour": "Instant"},
                             (place_x(i), BOARD_Y, TW, BOARD_H), focus="Yes"))
    rig[:] = art + buttons + plates + rig + controls + pickers + meter + tuner
    # the helper pages go; no Q-Link pages and no Q-Link map (1.2: the user asked to remove them)
    keep = [t for t in tabs if not re.fullmatch(r"E\d", t.get("tabName"))]
    tabs[:] = keep
    # no Q-Link highlight anywhere (1.4.1: the user still saw it): no rectangles, and the page hides the highlight
    text_to_images(tui)
    for t in tabs:
        t.set("qlinkBoundsData", [])
        cd = t.get("componentDefinition")
        items = list(cd)
        cd[:] = []
        for k, v in items:                               # key order: ..., [repeats], hideQLinkBounds, componentsData
            if k == "componentsData":
                cd.append(("hideQLinkBounds", True))
            cd.append((k, 4 if k == "version" else v))
    open(path, "w", encoding="utf-8").write(dumps_compact(tui) + "\n")
    qpath = os.path.join(SKINS, "Q-Links.json")
    q = loads(open(qpath, encoding="utf-8").read())
    qmap = q.get("Screen Mode Q-Links").get("map")
    qmap[:] = [m for m in qmap if m.get("Tab") == 1]     # one entry for the one tab
    # 1.12: Q-Links 1-8 turn knobs 1-8 of the block shown on the screen, through the relays Q1-Q8 (parameters
    # 109-116; the plugin copies them to the selected block). 1.6-1.11 switched the blocks on / off instead: the user
    # found it unreliable. The others unassigned; same in Program mode. No frame on screen (above).
    ON_PARAMS = [109 + i for i in range(8)]
    for m in qmap:
        # 1.12.1: banks run along rows (1-4, then 5-8). With "Column" a 4-knob MPC (One) banked 13, 9, 5, 1: its
        # first two knobs landed on the unassigned 13 and 9, the user's "the first two of each bank do nothing".
        m.set("Bank Direction", "Row")
        ql = m.get("Q-Links")
        for i, (k, _) in enumerate(ql):
            ql[i] = (k, ON_PARAMS[i] if i < 8 else -1)
    pm = q.get("Program Mode Q-Links")
    for i, (k, _) in enumerate(pm):
        pm[i] = (k, ON_PARAMS[i] if i < 8 else -1)
    open(qpath, "w", encoding="utf-8").write(dumps(q) + "\n")
    print("make_skin: skins/ written (%d files, %d tabs, %d entries on RIG)" % (len(os.listdir(SKINS)), len(keep), len(rig)))


# --------------------------------------------------------------------------------------------- the preview
SAMPLE = {"types": (1, 10, 5, 11, 12, 9, 6, 7), "files": ("", "Ram Fuzz", "Green Drive", "Plexi 100", "4x12 Green", "Vibe Machine", "Tape Echo", "Hall"),
          "on": (1, 1, 0, 1, 1, 1, 1, 1),
          "tuner": {P_TUNER: (1.0, "Tuner", "On"), P_NOTE: (40 / 127, "Note", "E2"), P_CENTS: (0.42, "Cents", "-8 c")},
          "values": {"Thresh": "-60 dB", "Release": "151 ms", "Gain": "+0.0 dB", "Size": "Lite", "Lo Cut": "Off", "Hi Cut": "Off",
                     "Mix": "100 %", "Drive": "40 %", "Tone": "3.2 kHz", "Tight": "183 Hz", "Time": "343 ms", "Feedback": "35 %",
                     "Decay": "1.8 s", "Damp": "50 %", "PreDelay": "12 ms", "Rate": "0.63 Hz", "Depth": "55 %", "Color": "0 %",
                     "Presence": "5.0", "Master": "6.0", "Sag": "5.0", "Mic": "25 %", "Room": "10 %", "Bias": "0 %", "Mod": "25 %", "Sync": "Off",
                     "Low Cut": "88 Hz", "Sustain": "50 %", "Attack": "6.3 ms", "Pedal": "50 %", "Range": "60 %", "Q": "50 %", "Sens": "50 %", "Bass": "+0.0 dB", "Mid": "+0.0 dB", "Mid Freq": "775 Hz",
                     "Treble": "+0.0 dB"}}


def preview(out, shots_wanted):
    tui = json.load(open(os.path.join(SKINS, "TUI.json"), encoding="utf-8"))["pageData"]
    plist = json.load(open(os.path.join(PROJ, "build", "params.json")))["params"]
    defs = {d["key"]: d["value"] for d in tui["componentDefinitions"]["localComponentDefinitions"]}
    cur = {"sel": 0, "view": 0, "tuner": 0}

    def state(h):                                        # (normalised value, name, value text) behind a handle, for the sample rig
        m = re.match(r"Local/(\d+)/(\w+)$", h)
        if m:
            return cur.get(m.group(2), 0) / (int(m.group(1)) - 1), "", ""
        m = re.search(r"Parameter (\d+)$", h)
        if not m:
            return 0.0, "", ""
        n = int(m.group(1))
        if n == P_SELECTED:
            return cur["sel"] / (COLS - 1), "Selected", str(cur["sel"] + 1)
        if n in (P_PICK_TYPE, P_PICK_MODEL):
            b = min(cur["sel"], BLOCKS - 1)
            n = par(b, P_TYPE if n == P_PICK_TYPE else P_FILE)
        if n == P_TUNER:
            return float(cur["tuner"]), "Tuner", "On" if cur["tuner"] else "Off"
        if n == P_PAGE:
            return cur.get("page", 0) / (MAX_PAGES - 1), "Model Page", str(cur.get("page", 0) + 1)
        if n == P_INLEVEL:
            return 42 / 60, "In Level", "-18 dB"
        if n == P_AUTO:
            return 0.0, "Auto Level", "Off"
        if n in SAMPLE["tuner"]:
            return SAMPLE["tuner"][n]
        p = plist[n]
        bw = decode(n)
        if bw is None:
            return p["default"], p["name"], p["display"] + (" " + p["label"] if p["label"] else "")
        b, w = bw
        t = SAMPLE["types"][b]
        if w == P_TYPE:
            return t / (len(TYPES) - 1), p["name"], TYPES[t]
        if w == P_FILE:
            lst = MODELS.get(t, [])
            i = lst.index(SAMPLE["files"][b]) if SAMPLE["files"][b] in lst else 0
            return (i / (len(lst) - 1) if len(lst) > 1 else 0.0), "%d %s" % (b + 1, FILE_NAME[t]), SAMPLE["files"][b]
        if w == P_ON:
            return float(SAMPLE["on"][b]), p["name"], "On" if SAMPLE["on"][b] else "Off"
        if w == P_LEVEL:
            return 0.5, p["name"], "0.0 dB"
        k = KNOBS[t][w - P_K1]
        if t == 11:
            return 0.5, "%d %s" % (b + 1, k), SAMPLE["values"].get(k, "5.0") if k in ("Presence", "Master", "Sag") else "5.0"
        return 0.5, "%d %s" % (b + 1, k or "-"), SAMPLE["values"].get(k, "-")

    def visible(bounds):
        for h in bounds.get("additionalInvalidatingHandles", []):
            m = re.match(r"(Indexed|Ranged)Enabling/((?:\d+/)+)(.+)$", h)
            a = [int(v) for v in m.group(2).strip("/").split("/")]
            step = round(state(m.group(3))[0] * (a[-1] - 1))
            if not (a[0] <= step <= (a[1] if m.group(1) == "Ranged" else a[0])):
                return False
        return True

    def colour(c):
        v = int(c, 16)
        return ((v >> 16) & 255, (v >> 8) & 255, v & 255, (v >> 24) & 255)

    def draw(im, d, cd, bx, by, h):
        t, data = cd["type"], cd["data"]
        if data.get("handleName", "Data") != "Data":
            h = data["handleName"]
        norm, name, text = state(h or "")
        if t == "Image":
            src = Image.open(os.path.join(SKINS, data["image"])).convert("RGBA")
            if data.get("imageType") == "FilmStrip":
                fh = src.height // data["numFrames"]
                f = round(norm * (data["numFrames"] - 1))
                src = src.crop((0, f * fh, src.width, f * fh + fh))
            im.alpha_composite(src.resize((cd["_w"], cd["_h"])) if src.size != (cd["_w"], cd["_h"]) else src, (bx, by))
        elif t == "Knob":
            st = Image.open(os.path.join(SKINS, data["filmStrip"])).convert("RGBA")
            fh = st.height // data["numFrames"]
            f = round(norm * (data["numFrames"] - 1))
            im.alpha_composite(st.crop((0, f * fh, st.width, f * fh + fh)), (bx, by))
        elif t == "Button":
            n = max(2, data["numButtonsInGroup"])
            on = round(norm * (n - 1)) == data["buttonId"]
            b = Image.open(os.path.join(SKINS, data["onImage"] if on else data["offImage"])).convert("RGBA")
            im.alpha_composite(b, (bx + (cd["_w"] - b.width) // 2, by + (cd["_h"] - b.height) // 2))
        elif t == "Label":
            ts = data["textStyle"]
            s = data.get("text") or (name if data.get("type") == "Name" else text)
            f = font(SANS, ts["font"]["height"] * 0.74)
            j = ts["justification"]
            if "entred" in j:
                d.text((bx + cd["_w"] / 2, by + cd["_h"] / 2), s, font=f, fill=colour(ts["colour"]), anchor="mm")
            elif j == "right":
                d.text((bx + cd["_w"], by + cd["_h"] / 2), s, font=f, fill=colour(ts["colour"]), anchor="rm")
            else:
                d.text((bx, by + cd["_h"] / 2), s, font=f, fill=colour(ts["colour"]), anchor="lm")
        elif t == "Slider":                              # the MPC's own name + value bar: a stand-in
            d.rounded_rectangle((bx, by, bx + cd["_w"], by + cd["_h"]), radius=4, fill=(44, 44, 48, 255))
            d.text((bx + 10, by + 22), name.upper(), font=font(SANS, 17), fill=(150, 150, 150, 255), anchor="lm")
            d.text((bx + 10, by + 56), text, font=font(SANS, 22), fill=(255, 255, 255, 255), anchor="lm")

    def shot(tab):
        im = Image.new("RGBA", (W, H), (20, 20, 20, 255))
        d = ImageDraw.Draw(im)
        for e in tab["componentDefinition"]["componentsData"]:
            if not visible(e["bounds"]):
                continue
            cd = dict(e["componentData"])
            x, y, w, h = (int(v) for v in e["bounds"]["bounds"].split())
            remap = {m["key"]: m["value"] for m in e["handle remapping"]["map"]}
            if cd["type"] in defs:
                for sub in defs[cd["type"]]["componentsData"]:
                    if sub["bounds"]["whenVisible"] != "Always":
                        continue
                    sd = dict(sub["componentData"])
                    sx, sy, sd["_w"], sd["_h"] = (int(v) for v in sub["bounds"]["bounds"].split())
                    draw(im, d, sd, x + sx, y + sy, remap.get("Data"))
            else:
                cd["_w"], cd["_h"] = w, h
                draw(im, d, cd, x, y, None)
        return im.convert("RGB")

    shots = []
    for tab in tui["tabs"]:
        for st in shots_wanted:
            cur.update(st)
            shots.append(shot(tab))
    sheet = Image.new("RGB", (W, (H + 12) * len(shots) - 12), (0, 0, 0))
    for i, s in enumerate(shots):
        sheet.paste(s, (0, i * (H + 12)))
    sheet.save(out)
    print("make_skin: preview ->", out)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--preview", help="also draw what the MPC should show, into this PNG")
    ap.add_argument("--select", type=int, nargs="*", default=[3, 1, 8], help="which places the preview selects on RIG (0-8), edit view")
    ap.add_argument("--no-build", action="store_true", help="only the preview, from skins/ as it is")
    a = ap.parse_args()
    if not a.no_build:
        build_skin()
    if a.preview:
        preview(a.preview, [{"sel": k, "view": 0, "tuner": 0} for k in a.select] +
                [{"sel": 3, "view": 1, "tuner": 0}, {"sel": 1, "view": 2, "tuner": 0}, {"sel": 3, "view": 2, "tuner": 0}, {"sel": 3, "view": 0, "tuner": 1}])
