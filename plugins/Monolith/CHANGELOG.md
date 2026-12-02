# Monolith: changelog

Newest first. The manual is `README.md`; how the plugin is built is in `DEVELOPING.md`.

## 1.13.0

- **Pages in the MODEL picker**: 16 models a page, with arrows and "page / pages" on the type's name bar when a type
  has more than 16 models; it opens on the page of the block's model. No type has more than 16 yet, so the arrows do
  not show today: this lifts the limit for the next models. New parameter 117 Model Page (appended).

## 1.12.1

- Q-Links fixed on MPCs with four Q-Link knobs (MPC One): the knobs bank by rows now (knobs 1-4, then 5-8). Before,
  the first two knobs of each bank did nothing (the skin banked by columns). This was probably also why switching
  blocks with the Q-Links felt unreliable in 1.6-1.11.

## 1.12.0

- **Q-Links 1-8 now turn knobs 1-8 of the block shown on the screen** (touch a block to choose it), with that
  block's knob names on the MPC. They no longer switch blocks on and off (1.6-1.11), which was unreliable. Eight relay
  parameters Q1-Q8 (109-116) were appended for this.

## 1.11.0

- **Public release.** Model names that were other companies' product names were replaced by names of our own, so
  that the plugin can be listed in community catalogues (they refuse trademarks in names). Projects and presets saved
  with the old names keep their models: the lists did not move, and the old names are mapped to the new ones.
  The sound is unchanged.
- New user manual (`README.md`); the history moved here, the developer notes to `DEVELOPING.md`.
- The MPC Plugin SDK (MIT) and JSON for Modern C++ (MIT) licence texts now travel with the plugin in
  `Content/Licences/`.

| Old model name | New name |
|---|---|
| Green Screamer | Green Drive |
| Gold Centaur | Gold Horse |
| Blue Driver | Blue Crunch |
| Obsessive | Fixation |
| Bluesbreaker | Brit Blues |
| Timmy | Glass Drive |
| Tube Drive | Valve Drive |
| Ram Muff | Ram Fuzz |
| Super Fuzz | Scoop Fuzz |
| Face Germanium | Round Germanium |
| Face Silicon | Round Silicon |
| War Fuzz | Wall Fuzz |
| Bender MkII | Brit Fuzz MkII |
| Dyna Squash | Squash Comp |
| Cry Wah | Classic Wah |
| Mu Filter | Envelope Funk |
| Sub Boss | Sub Two |
| Blackface Twin | Blackface 85 |
| Blackface Deluxe | Blackface 22 |
| Top Boost 30 | Chime 30 |
| JCM 800 | Brit 800 |
| Hi-Watt | Big Watt |
| Supergroup | Midlands 100 |
| Sunn T | Solar 100 |
| Fridge SVT | Fridge Bass |
| Rectified | Mega Gain |
| 4x12 Greenback | 4x12 Green |
| 4x12 V-Thirty | 4x12 Modern |
| Mistress Flange | Sweep Flange |
| Space Echo | Tri-Head Echo |

| Old program name | New name |
|---|---|
| Clean Twin | Clean Blackface |
| Blues Breaker | Brit Blues |
| Sabbath | Heavy Seventies |

## 1.10.3

- Octo Fuzz back to the hand-drawn wedge (the same drawing as Octave Fuzz; the rocket of 1.10.2 is gone).

## 1.10.2

- Miniatures touched up: Solar 100 (details at least 2 dots thick, so it reads on the MODEL page too), Octo Fuzz (the
  rocket-shaped Octavia, apart from Octave Fuzz's wedge), Citrus Squeeze (a small stomp box, apart from Juicer's plug).

## 1.10.1

- **Hand-drawn miniatures** for all the models, by Gonzi Audio (`tools/thumbs/*.png`, drawn on the 52-dot grid after
  the gear that inspired each model; no logos or printed artwork). The generated silhouettes stay as the fallback.

## 1.10

- **Comp**: four new models, two of them from known circuits: Gray OTA (CA3080 feedback compressor, Ross / Dyna
  Comp family) and Citrus Squeeze (Orange Squeezer JFET), plus Swell (Slow Gear style) and One Sixty (dbx 160 style).
- **Filter** (the Wah type, renamed): Step, Seq and Random filters, Ladder Sweep and Resonator (4-pole ladder).
  New sixth knob Sync for the LFO and step filters; knobs renamed on those models (Freq, Depth, Reso, Mix, Rate).
- **Mod**: Ring Mod, Bit Crush, Slicer, Detune.
- Programs Funk Squeeze, Swell Pad, Glitch Slice. New miniatures and descriptions for the 13 models.
- Projects saved before 1.3 (positions only) still find their models: the 1.2 list lengths of Comp, Filter and Mod
  are known. `plugin.json` licence corrected to GPL-3.0-or-later.

## 1.9

- **New Dist model: Brackets**, the Parentheses Fuzz (octave-up fuzz, RAT-style distortion and a boost in
  one box), modelled from its schematic and parts list. Signal path: octave-up rectifier (2N5089 gain stage,
  2N5087 phase splitter, germanium diodes) blended with the dry signal by the Octave knob, then the RAT section
  (LM308 stage, our copy of BYOD's circuit simulation with a switchable clipping root), the Filter, the Amplitude,
  then the BS170 MOSFET boost (solved per sample around its drain-to-gate self-bias, 2x oversampled).
- On a Dist block set to Brackets the knobs are renamed: **Distortion** (Gain), **Filter** (Tone, right = brighter),
  **Octave** (Bass: 0 = dry, 1 = full octave), **Boost** (Mix: 0 = Off, then the boost on with its level),
  **Clipping** (Bias: None / LED / 1N4148 / Germanium, as on the pedal's 4-way switch). Block Level = Amplitude.
- The clipping switch changes the level a lot on the real pedal; we keep part of it (None is louder, Germanium
  quieter). CPU: about the same as Rodent, plus the boost's oversampling when Boost is up.

## 1.8

- **The board shows each block's model**: its miniature takes the place of the type picture (type name and model
  name under it, as before). Blocks without a model list (Off, Gate, NAM, IR, EQ) keep the type picture. One film
  strip per type (`mini_<type>.png`, a frame per model) follows the block's Model parameter.

## 1.7

- **A miniature for every model** in the MODEL page (pedals, amps, cabinets, racks, tape machines...), drawn as LCD
  dots by `tools/thumbs.py`: generic silhouettes (number of knobs, footswitch, speakers), no logos or brand artwork.
  Each can be replaced by hand-made art: see `tools/thumbs/README.md` and `tools/thumbs/examples.png`.
- Model descriptions wrap onto two lines at one size.

## 1.6

- **Octave block** (new type, last in the TYPE grid, now 8 x 2): **Sub Two** (one and two octaves down that keep
  the guitar's shape: the polarity of the filtered signal flips with an analog-style divider, the trick of the 80s
  octave pedals), **Fat Sub** (a square sub that follows your playing, synth-like), **Octo Fuzz** (octave-up fuzz:
  a transistor stage, a germanium full-wave rectifier, an output stage, after the Octavia's idea; best on single
  notes up the neck, guitar tone rolled back). Choosing a model sets its knobs. Our own models.
- **Pedal tone circuits**: Green Drive uses the Tube Screamer's tone stage (BYOD's wave digital filter), Ram Fuzz
  and Green Russian the Big Muff tone stack with each version's component values (the famous mid scoop at noon),
  Rodent the RAT filter (1.5k + 100k log pot into 3.3 nF). Levels recalibrated.
- **12AX7 stages in the amps**: each preamp stage follows a real 12AX7 curve (Koren's triode model with grid current,
  computed as Guitarix does) around its bias point, with the cathode bias shifting on loud notes. A little more
  harmonic content at low gain (about 1 % on the cleans, as on real valves), same levels.
- **Q-Links 1-8 switch blocks 1-8 on / off.**
- Program **Octave Doom**: Sub Two into Green Russian, Solar 100, 4x12, a little hall.

## 1.4.1 fixes

- The MODEL page was empty on the MPC: every text label shown under a condition (model names and their lines, the
  "no list" note, the tuner hint) was hidden by the MPC, because a label has no parameter and was marked "hide when
  invalid". Fixed in the skin generator.
- No Q-Link highlight frame any more (no rectangles, and the page hides the highlight).


## Before 1.6


A 1980s handheld LCD game crossed with a digital watch. The pedalboard is a grey-green LCD window in a maroon case
with a gold trim: each block is a black LCD pictogram, and the pictograms of the other types show faintly behind it,
like the unlit segments of a real LCD; block numbers are seven-segment digits. The settings sit on a watch face: a
brushed steel bezel with small printed captions around an LCD panel, where knobs are arcs of segments, faders are
segment bars, switches are LCD icons and all the text is in LCD ink. The Type and Model fields are drawn by the MPC
itself (dark boxes, like a watch's inverted display). Drawn by `tools/lcd_theme.py`; no logo, character or brand.

**1.5: pixels and shadows.** Everything on the LCD is drawn on a dot grid (2 screen pixels a dot since 1.5.1; 3 in
1.5.0 was a touch too coarse), and every lit segment casts a soft shadow on the reflector behind it, as on a Game & Watch. All the fixed
text (captions, model names and their lines, the choice buttons, hints) is set in pixel fonts, **Silkscreen** and
**Pixelify Sans** (SIL Open Font License, `tools/fonts/`), and drawn into the images. The MPC's own text labels can
show neither these fonts nor, on the One under OS 3.10.1, fixed text at all (the cause of the empty MODEL page and the
empty choice buttons before 1.5). Parameter names and values (Gain 5.0, the block's model...) are still written by the
MPC in its font, because they change.


### Compatibility with 0.x projects

The parameters of 0.5.0 are unchanged and new ones were appended, so a 0.5 project opens with its blocks, files,
levels and switches; blocks 7 and 8 stay Off. Drive, Delay, Reverb and Mod blocks of 0.x now use the new model
lists, so their sound and knob ranges differ a little.

