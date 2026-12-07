# Monolith

**A guitar and bass multi-effect for Akai MPC standalone, by Gonzi Audio.** Version 1.13.0. Free software (GPL-3.0).

Monolith turns your MPC into a pedalboard and amp rig. It has eight blocks in a row, in signal order, like a
pedalboard, or a Zoom MS-50G style multi-effect. For each block you choose a **type** (overdrive, fuzz, amp, cabinet,
delay...), then a **model** of that type, then its settings.

- **103 built-in models**: overdrives, fuzzes, compressors, wahs and filters, octavers, modulations, amps,
  cabinets, delays and reverbs. No files to add.
- **Ten circuit simulations** of real pedals, component by component: Tube Screamer, RAT, Distortion+, ZenDrive,
  Klon, Big Muff (two versions), King of Tone, Acapulco Gold, Parentheses Fuzz.
- **Neural Amp Modeler captures** (`.nam`, including TONE3000's A2 format) and **cabinet impulse responses** (`.wav`)
  can stand in for an amp, a pedal or a cabinet.
- **27 built-in patches**, a **tuner**, **Auto Level** for the input, and **Q-Links that turn the knobs of the block on screen**.
- A one-page touch screen styled after a 1980s handheld LCD game, with a hand-drawn miniature for every model.

Built with inMusic's official [MPC Plugin SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk). It needs
no root access and no firmware change.

> **A two-person, work-in-progress project.** Monolith was made by Gonzi Audio and Claude, Anthropic's AI, working
> together: one played, listened and decided, the other wrote the code. It works on our MPC One, but there are surely
> things that do not work well yet, and plenty to improve and to add. **Anyone can improve it**: report a problem,
> suggest an idea, or change the code and share it (see [Contributing](#contributing)).

---

## Contents

1. [Requirements](#requirements)
2. [Installing](#installing)
3. [Quick start](#quick-start)
4. [The screen](#the-screen)
5. [How the signal flows](#how-the-signal-flows)
6. [Global settings](#global-settings)
7. [Block types and their knobs](#block-types-and-their-knobs)
8. [The models](#the-models)
9. [Your own NAM captures and IRs](#your-own-nam-captures-and-irs)
10. [Q-Links](#q-links)
11. [Built-in patches](#built-in-patches)
12. [Saving your sounds](#saving-your-sounds)
13. [CPU](#cpu)
14. [Tips](#tips)
15. [Known limitations](#known-limitations)
16. [Troubleshooting](#troubleshooting)
17. [Credits, licence and trademarks](#credits-licence-and-trademarks)
18. [Contributing](#contributing)

---

## Requirements

- An Akai MPC standalone running **MPC OS 3.10.1 or later**:
  - **32-bit models:** MPC X, X SE, Live, Live II, One, One+, Key 61, Key 37, and the Force.
  - **64-bit models:** MPC Live III and MPC XL.
- **External plugins enabled** on the MPC: *Preferences → Enhancements (Beta) → Enable Enhancements and External
  Plugin Support*.
- A drive the MPC can see (SD card, USB drive or internal drive) with some free space. The plugin folder is about
  6 MB.

Monolith was developed and tested on a first-generation MPC One running MPC OS 3.10.1.

## Installing

1. Download `monolith-<version>-mpc.zip` and unzip it on your computer.
2. Copy the folder **`Gonzi Audio - VST - Monolith`** into a folder named **`VST2 Plugins`** at the root of a drive
   the MPC uses. Create `VST2 Plugins` if it does not exist yet.
3. Put the drive in the MPC (or connect it) and restart the MPC.
4. Load **Monolith** (manufacturer **Gonzi Audio**) as an **insert effect** on the track or input your guitar comes
   through.

To update, replace the folder with the new one. Your projects and presets keep their settings. To uninstall, delete
the folder.

The zip also contains `Monolith-<version>-source.zip`, the complete source code (see the licence section).

**Installing from the Open MPC catalogue:** Monolith is a standard SDK plugin. The folder above is all it needs. Any
installer that puts this folder in `VST2 Plugins` on MPC OS 3.10.1 or later works too.

## Quick start

1. Plug your guitar into the MPC's input and give it a track with Monolith as an insert effect.
2. Touch the **In / Out** place at the right end of the board, then touch **AUTO LEVEL** and strum hard for a few
   seconds. Monolith sets the input gain for you (see [Input level](#input-level)).
3. Open the MPC's preset list for the plugin and try the built-in patches (**Classic Rock**, **Doom**, **Funk
   Squeeze**...).
4. Touch a block on the board to edit it. Use **TYPE** to change what it is, **MODEL** to pick a model, and **EDIT**
   for its knobs.

---

## The screen

Monolith has one page, **RIG**.

**The board** (top) shows the eight blocks in signal order, from left to right. Each block shows the miniature of its
model, its type and model names, and a lamp that is lit when the block is on. The ninth place, at the right end, is
**In / Out**. Touch any place to select it: its settings appear underneath.

**Three buttons** on the bezel choose what you see for the selected block:

| Button | Shows |
|---|---|
| **EDIT** | Type, Model, On, Level and the knobs this type uses (up to eight) |
| **TYPE** | All sixteen types as pictures. Touch one to give it to the block |
| **MODEL** | The models of the block's type, each with its miniature and one line saying what it is, 16 to a page. Touch one to load it. When a type has more than 16 models, arrows and "1/2" appear at the right end of the type's name bar to turn the pages (it opens on the page of the block's model). NAM and IR blocks have no list: choose their file with the Model field in EDIT |

**TUNER** (bezel, always there) turns the whole panel into a tuner. Touch it again to go back.

**In / Out** (the ninth place) holds the global settings: In Chan, Quality, DI Comp, Input, Output, the input meter
and AUTO LEVEL.

Parameter names and values (for example "Gain 5.0") are written by the MPC in its own font, because they change.
Everything else (captions, model names, descriptions) is drawn into the skin's images. This is needed because the
MPC One under MPC OS 3.10.1 does not show fixed text labels.

---

## How the signal flows

```
input ─► Input gain ─► [DI Comp] ─► block 1 ─► block 2 ─► ... ─► block 8 ─► Output gain ─► limiter ─► output
              │
              └─► tuner and input meter (before any block)
```

- **The order of the blocks is the order of the signal.** A typical rig: Gate, Comp, Drive, Amp, Cab, Mod, Delay,
  Reverb.
- **Mono, then stereo.** A guitar is mono, so the chain starts mono. Reverbs, Ping Pong, Wide Chorus, Dimension,
  Rotary and Detune make it stereo. A mono block placed after them folds it back to mono, so put the stereo blocks
  last.
- **A block that is Off (type) or switched off costs no CPU** and passes the sound through.
- **Each block has a Level** (−24 to +24 dB) after it. Use it to balance a pedal against the next one, as you would
  with a pedal's volume knob.
- **Output limiter** (always on): transparent up to −3 dBFS, then it rounds the peaks off below 0 dBFS.
- **Latency:** the drives and amps run at twice the sample rate (against aliasing) and add 15 samples (0.3 ms) each.
  The rest adds none.

---

## Global settings

Touch **In / Out** to see them.

| Setting | Range | What it does |
|---|---|---|
| **Input** | −24 to +36 dB | Gain at the input, before everything. Set it with AUTO LEVEL |
| **In Chan** | L+R, Left, Right | Which input channel(s) feed the rig. Use Left or Right if your guitar is on one side of a stereo input |
| **DI Comp** | off / on | A treble lift for a passive guitar plugged straight into the MPC's line input. A buffer pedal or DI box in front of the MPC is the real fix |
| **Quality** | Hi-Fi, Eco | **NAM captures only.** The standalone MPC runs at 44.1 kHz and most captures are made at 48 kHz. Hi-Fi converts the sample rate around the capture (exact tone, more CPU). Eco feeds the capture at 44.1 kHz directly: less CPU, but the tone comes out a little darker (about 8 %). No effect on the built-in models |
| **Output** | −60 to +12 dB | Final volume. Each built-in patch sets it so that the patches play at about the same loudness |
| **AUTO LEVEL** | button | Listens for a few seconds and sets Input. See below |
| **Input meter** | | Your guitar's peaks after Input |

### Input level

Play hard and look at the input meter: the peaks should reach about **−12 dB** (the mark under the meter spans −18
to −6). Much lower, and the drives and amps get too little signal: they sound thin and clean. **AUTO LEVEL**: touch it
and strum hard for a few seconds. It sets Input so that your loudest peaks land at −12 dB, then switches off.

The MPC's inputs are line inputs. A passive guitar plugged straight in loses some treble and level. Input gain fixes
the level; DI Comp or, better, a buffer pedal or DI box fixes the tone.

### Tuner

Touch **TUNER**. The note appears in large letters (E2, A2...) with a meter from 50 cents flat to 50 cents sharp.
Both arrows light up within 3 cents. The tuner listens to the input before any block, and the sound is not muted.
Touch TUNER again to go back. It costs a little CPU while it is on.

---

## Block types and their knobs

Every block has **Type**, **Model** (or **File** for NAM and IR), **On** and **Level**. Choosing another type puts
the knobs back to that type's defaults. Choosing another model keeps the knobs where they are (except Octave, whose
models load their own settings).

**Sync** (Delay, Mod, Filter): **Off**, or a note value at the MPC's tempo (1/1, 1/2, 1/4., 1/4, 1/4 T, 1/8., 1/8,
1/8 T, 1/16). When Sync is on, the Time or Rate knob shows the note value and is not used.

| Type | Models | Knobs |
|---|---|---|
| **Off** | | The block is empty |
| **Gate** | noise gate | **Thresh** (−90 to −20 dB), **Release** (10 ms to 1 s) |
| **Comp** | 9 compressors | **Sustain** (how hard it squeezes), **Attack** (per model, in ms), **Tone** (treble after it), **Mix** (dry under the squeezed signal: parallel compression). On Swell: **Sens**, **Rise** |
| **Drive** | 12 overdrives and boosts | **Drive**, **Tone**, **Bass** (how much low end goes into the clipping), **Mix** |
| **Dist** | 14 fuzzes and distortions | **Gain**, **Tone**, **Bass**, **Mix**, **Bias** (starves the transistor: sputter and gating). Brackets has its own knobs (see below) |
| **Octave** | 3 octave pedals | **Dry**, **Oct −1**, **Oct −2**, **Oct +1**, **Tone** (700 Hz to 12 kHz), **Gain** (tracking for the subs, fuzz for Octo Fuzz) |
| **Filter** | 10 wahs and filters | **Pedal**, **Range**, **Q**, **Mix**, **Sens**, **Sync**. On the LFO and step filters: **Freq**, **Depth**, **Reso**, **Mix**, **Rate**, **Sync**. On Resonator: **Freq**, **Range**, **Reso**, **Mix**, **Sens** |
| **Amp** | 13 amps | **Gain**, **Bass**, **Mid**, **Treble**, **Presence**, **Master**, **Depth** (low resonance of the power amp), **Sag** (how much the power supply droops on loud notes: bloom and compression). They read 0 to 10 |
| **Cab** | 10 cabinets | **Mic** (centre of the cone = bright, edge = dark), **Room**, **Lo Cut** (Off, 20-500 Hz), **Hi Cut** (2-20 kHz, Off) |
| **EQ** | 3-band | **Bass**, **Mid**, **Treble** (±15 dB), **Mid Freq** (200 Hz to 3 kHz) |
| **Mod** | 16 modulations | **Rate** (per model), **Depth**, **Color** (feedback or the model's flavour), **Mix**, **Sync** |
| **Delay** | 8 delays, up to 2 s | **Time** (20 ms to 2 s), **Feedback**, **Tone** (0.8-14 kHz), **Mix**, **Mod** (wow, flutter or chorus on the repeats), **Sync** |
| **Reverb** | 8 reverbs, stereo | **Decay** (0.3-10 s), **Damp**, **Mix**, **PreDelay** (0-200 ms), **Low Cut** (Off, 20-600 Hz), **Mod** |
| **NAM Amp** | your `.nam` amp captures | **Gain** (±24 dB into the capture), **Size** (Lite / Full, A2 captures only), **Bass**, **Mid**, **Treble** (±15 dB, after the capture) |
| **NAM Pedal** | your `.nam` pedal captures | **Gain**, **Size** |
| **IR** | your `.wav` impulse responses | **Lo Cut**, **Hi Cut**, **Mix** |

A plugin cannot read an expression pedal. To sweep a wah, put its **Pedal** knob on a Q-Link and turn it, or use the
auto-wahs and filters.

---

## The models

The names on the screen are our own. Each model is **in the spirit of** a well-known piece of gear, named below only
to say what inspired it. These names are trademarks of their owners, and Gonzi Audio has no link with them.

Most models are **our own recipe**: gain stages, clipping, tone network and filters, tuned by measurement
(distortion and frequency response). They are not measured copies. The models marked **circuit** run a simulation
of the real circuit instead, component by component (resistors, capacitors, op-amps, transistors, diodes). They
react to your picking and to the guitar's volume knob like the original, and cost about three times the CPU.

### Drive (overdrives and boosts)

| Model | In the spirit of | Character |
|---|---|---|
| Green Drive | Ibanez TS808 Tube Screamer (circuit, with its tone circuit) | mid-hump drive |
| Gold Horse | Klon Centaur (circuit of the gain stage, with its clean blend) | transparent, clean blend |
| Yellow OD | Boss SD-1 Super OverDrive | asymmetric overdrive |
| Blue Crunch | Boss BD-2 Blues Driver | open, amp-like drive |
| Fixation | Fulltone OCD | MOSFET overdrive |
| Brit Blues | Marshall Bluesbreaker pedal | low-gain amp in a box |
| Glass Drive | Paul Cochrane Timmy | transparent overdrive |
| Range Boost | Dallas Rangemaster | germanium treble booster |
| Clean Boost | Xotic EP Booster | clean boost, up to +20 dB |
| Valve Drive | B.K. Butler Tube Driver | tube-style overdrive |
| Silk Drive | Hermida ZenDrive (circuit) | Tone = the pedal's Voice pot |
| Royal Tone | Analogman King of Tone, overdrive side (circuit) | bluesy overdrive |

### Dist (fuzzes and distortions)

| Model | In the spirit of | Character |
|---|---|---|
| Ram Fuzz | Electro-Harmonix Big Muff Pi "Ram's Head" (circuit, with its tone stack) | sustaining fuzz. Gain = Sustain |
| Green Russian | Electro-Harmonix Big Muff Pi, Russian "green" (circuit) | darker muff |
| Scoop Fuzz | Univox Super-Fuzz | octave fuzz, scooped mids |
| Round Germanium | Dallas Arbiter Fuzz Face, germanium | warm vintage fuzz |
| Round Silicon | Dallas Arbiter Fuzz Face, silicon (BC108) | brighter vintage fuzz |
| Wall Fuzz | Death By Audio Fuzz War | wall-of-noise fuzz |
| Brit Fuzz MkII | Sola Sound Tone Bender MkII | three-transistor fuzz |
| Octave Fuzz | Roger Mayer / Tycobrahe Octavia | octave-up fuzz |
| Orange Dist | Boss DS-1 Distortion | hard-clipping distortion |
| Rodent | ProCo RAT (circuit, with its filter) | filter knob |
| Plus Dist | MXR Distortion+ (circuit) | germanium diodes |
| Swede Chainsaw | Boss HM-2 Heavy Metal, everything up | buzzsaw death-metal tone |
| Gold Coast | EarthQuaker Devices Acapulco Gold (circuit, our own model) | two LM386 chips |
| Brackets | Parentheses Fuzz (circuit, our own model) | octave + RAT + boost |

**Gold Coast** is two LM386 amplifier chips in series (gain 200, a 68k / 4.7 nF low-pass, gain 20). The pedal itself
only has a volume knob, so the knobs are: **Gain** = the guitar's volume into the pedal, **Tone** = the value of C4
(stock at noon, the classic mod), **Bias** = the battery voltage (9 V down to 4.5 V, "dying battery"), **Mix**.

**Brackets** has the pedal's own knobs: **Distortion**, **Filter** (right = brighter), **Octave** (0 = dry, 1 = full
octave-up), **Boost** (0 = off, then the MOSFET boost on with its level), **Clipping** (None / LED / 1N4148 /
Germanium, the pedal's 4-way switch), and Level = the pedal's Amplitude. The clipping switch changes the level a lot
on the real pedal, and Monolith keeps part of that: None is louder, Germanium quieter.

### Octave

| Model | In the spirit of | Character |
|---|---|---|
| Sub Two | Boss OC-2 Octave | one and two octaves down that keep the guitar's own shape (an analog-style divider) |
| Fat Sub | our own | a square sub that follows your playing, synth-like |
| Octo Fuzz | Roger Mayer / Tycobrahe Octavia (after the published circuit) | octave-up fuzz. Best on single notes up the neck, guitar tone rolled back |

Choosing an Octave model also sets its knobs. Octave pedals are monophonic: chords confuse them, as on the real ones.

### Comp

| Model | In the spirit of | Character |
|---|---|---|
| Squash Comp | MXR Dyna Comp | squashy pedal compressor |
| Juicer | Dan Armstrong Orange Squeezer | gentle FET squeeze |
| Studio VCA | studio VCA compressor | clean studio compressor |
| Opto | optical leveller | smooth, program-dependent release |
| Limiter | studio limiter | hard limiter |
| Gray OTA | Ross Compressor / Dyna Comp family (circuit-based: the CA3080 OTA feedback loop and the OTA's input saturation) | breathing OTA squeeze |
| Citrus Squeeze | Dan Armstrong Orange Squeezer (circuit-based: the JFET divider, with its touch of even distortion) | soft, warm |
| Swell | Boss SG-1 Slow Gear | each pick fades in. **Sens** = sensitivity, **Rise** = fade-in time |
| One Sixty | dbx 160 | RMS detector, hard knee |

### Filter (wahs and filters)

| Model | In the spirit of | Character |
|---|---|---|
| Classic Wah | Dunlop Cry Baby | classic wah (Pedal knob) |
| V Wah | Vox V847 | vintage, smoother wah |
| Auto Wah | auto-wah | follows your picking |
| Envelope Funk | Musitronics Mu-Tron III | funky envelope filter |
| LFO Wah | | a wah on a cycle |
| Step Filter | | random steps, tempo sync |
| Seq Filter | | an 8-step filter pattern |
| Random Filter | | gliding random filter |
| Ladder Sweep | Moog Moogerfooger MF-101 (a 4-pole transistor ladder) | swept by an LFO |
| Resonator | | the ladder opened by your picking |

### Mod

| Model | In the spirit of | Character |
|---|---|---|
| Classic Chorus | Boss CE-2 | warm bucket-brigade chorus |
| Wide Chorus | | stereo chorus |
| Dimension | Roland Dimension D | subtle stereo width |
| Sweep Flange | Electro-Harmonix Electric Mistress | slow, gentle flanger |
| Jet Flanger | MXR M117 | deep jet flanger |
| Orange Phase | MXR Phase 90 | four-stage phaser |
| Stone Phase | Electro-Harmonix Small Stone | phaser with feedback (Color) |
| Vibe Machine | Shin-ei Uni-Vibe | photocell vibe. Mix goes from chorus to vibrato |
| Tremolo | | volume tremolo. Color = soft to square |
| Harmonic Trem | Fender brownface amps | lows and highs pulse in turn |
| Vibrato | | pitch vibrato |
| Rotary | Leslie speaker | horn and drum speed up at their own pace. Stereo |
| Ring Mod | Moog Moogerfooger MF-102 | Rate = carrier (30 Hz to 1.5 kHz). Color squares the carrier off |
| Bit Crush | | Rate = sample rate kept, Depth = bits removed, Color = smoothing |
| Slicer | | a chopping gate, use Sync. Color = gate length |
| Detune | | two voices a few cents up and down. Stereo. Color = spread |

### Amp

| Model | In the spirit of | Character | Tone stack |
|---|---|---|---|
| Tweed Bass | Fender Bassman 5F6-A | 50s tweed, loose and warm | Fender/Marshall "FMV" network, real values |
| Blackface 85 | Fender Twin Reverb (AB763) | big sparkly clean | FMV |
| Blackface 22 | Fender Deluxe Reverb | small combo, breaks up early | FMV |
| Chime 30 | Vox AC30 Top Boost | chimey class A. No negative feedback: Presence is a "cut" | FMV, approximate |
| Plexi 100 | Marshall 1959 Super Lead | late-60s British stack | FMV |
| Brit 800 | Marshall JCM800 2203 | 80s British crunch | FMV |
| Citrus Rock | Orange OR120 | thick British, big mids | active-style EQ |
| Big Watt | Hiwatt DR103 | loud, tight, clean | active-style EQ |
| Midlands 100 | Laney Supergroup | British, doom-approved | FMV |
| Solar 100 | Sunn Model T | huge US clean, big lows | FMV |
| Rock Bass V4 | Ampeg V-4 | warm tube bass amp | active-style EQ |
| Fridge Bass | Ampeg SVT | classic tube bass amp | active-style EQ |
| Mega Gain | Mesa/Boogie Dual Rectifier | modern high gain | FMV |

With a firmly picked note, Blackface 85, Big Watt and Fridge Bass stay clean up to about 5 and break up towards 10.
Blackface 22, Tweed Bass and Chime 30 crunch from about 5. Plexi 100, Brit 800, Citrus Rock, Midlands 100 and Mega
Gain are already driven at 3. The amps are built from 12AX7 triode stages (Koren's model), the tone stack after
Yeh & Smith, and a power amp with sag.

### Cab

| Model | Character |
|---|---|
| 1x12 Open | combo, airy |
| 2x12 Open | big combo |
| 2x12 Blue | alnico, chimey (Vox, Celestion Alnico Blue) |
| 4x12 Green | vintage British 4x12 (Marshall 1960, Celestion G12M) |
| 4x12 Modern | modern, mid-forward (Celestion Vintage 30) |
| 4x12 Vintage | 70s British, smooth (Celestion G12H) |
| 4x10 Tweed | bright, loose |
| 1x12 Closed | tight, punchy |
| 8x10 Fridge | bass cabinet (Ampeg SVT 8x10) |
| 2x15 Bass | deep bass cabinet |

The cabinets are **drawn responses** turned into impulse responses: the speaker's resonance, the cone's break-up
peaks, the treble roll-off and the mic's position. They are not recordings. Real IRs (an IR block) sound more
natural. Moving Mic or Room rebuilds the response in steps, which can click while you play.

### Delay

| Model | In the spirit of | Character |
|---|---|---|
| Digital | | clean repeats |
| Analog | bucket-brigade delays | dark repeats |
| Tape Echo | Maestro Echoplex | tape, wow and flutter |
| Tri-Head Echo | Roland RE-201 | three tape heads |
| Ping Pong | | left / right repeats. Stereo |
| Reverse | | backwards repeats |
| Lo-Fi | | crunchy, narrow band |
| Mod Delay | | chorused repeats |

### Reverb

| Model | Character |
|---|---|
| Room | small room |
| Hall | concert hall |
| Cathedral | very long hall |
| Plate | bright metal plate |
| Spring | amp spring tank |
| Shimmer | an octave up feeding the tail (Mod sets how much) |
| Lo-Fi | crunchy, narrow band |
| Cloud | huge, slowly moving |

---

## Your own NAM captures and IRs

On the drive, open `VST2 Plugins/Gonzi Audio - VST - Monolith/Content/` and copy:

| Files | Folder | Block |
|---|---|---|
| `.nam` captures of amps (or full rigs) | `NAM/` | NAM Amp |
| `.nam` captures of pedals | `NAM/Pedals/` | NAM Pedal |
| `.wav` cabinet impulse responses | `IR/` | IR |

- Subfolders are fine, for example one per pack.
- **The list is read when the plugin is added to a track.** After copying new files, reload the project, or remove
  the plugin and insert it again.
- A capture counts as a **pedal** when its folder name contains "pedal", when its file name contains "pedal", or when
  its metadata says `gear_type: pedal`. Everything else counts as an amp.
- **Captures:** the standard NAM WaveNet and LSTM files and the A2 format. Captures from **TONE3000** work as they
  are. A2 captures are the lightest on CPU (Size = Lite).
- **Impulse responses:** any sample rate, mono or stereo (the first channel is used), up to 186 ms.
- A project remembers each block's file **by name**, so adding files does not mix up your projects.
- **Included:** 20 free cabinet IRs, the **BestPlugins Mega Pack 2** (GPL, from the Guitarix project), in
  `IR/Pack BestPlugins/`. They are named by tone from darkest to brightest (`BP Dark 1` ... `BP Fizz 1`), and
  `CREDITS.txt` there says which amp each was captured with. There is also an example A2 capture,
  `NAM/Example A2.nam`.
- **Where the included files come from, and their licences:**

  | Files | Origin | Licence |
  |---|---|---|
  | `IR/Gonzi 112 Open.wav`, `IR/Gonzi 412 Bright.wav`, `IR/Gonzi 412 Dark.wav` | Gonzi Audio's own. Synthetic: computed by `tools/make_irs.py`, with no recording and no one else's IR involved | MIT, (c) 2026 Gonzi Audio |
  | `IR/Pack BestPlugins/BP *.wav` (all 20, including `BP Bright 1`, `2` and `3`) | Not ours: the BestPlugins Mega Pack 2 by David Fau Casquel, from [Guitarix](https://github.com/brummer10/guitarix) (`trunk/IR/BestPlugins_Amps`). Renamed, audio unchanged | GPL-2.0-or-later, (c) 2013 David Fau Casquel |
  | `NAM/Example A2.nam` | `example_models/A2.nam` of Neural Amp Modeler Core | MIT, (c) 2023 Steven Atkinson |
- Free IRs whose licence allows sharing are also available on **Soundwoofer**. Each capture and IR pack has its own
  licence.

The engine is Neural Amp Modeler Core (version 0.6), the same as in the official NAM plugin, so a capture sounds the
same. Loudness is normalised from the capture's metadata (to −22 dB, a little lower than the NAM plugin's −18 dB, for
headroom).

---

## Q-Links

**Q-Links 1 to 8 turn the knobs of the block shown on the screen.** Touch a block on the board: Q-Link 1 turns its
first knob, Q-Link 2 its second, and so on, in the order of the EDIT page. The Q-Link names on the MPC follow the
block (Gain, Bass, Mid... for an amp, Decay, Damp, Mix... for a reverb). The screen and the Q-Links stay in step both
ways. Q-Links on a knob the block does not use do nothing, and so do all of them while In / Out is shown. This works
in the Q-Link **Screen** and **Program** modes. On an MPC with four Q-Link knobs (MPC One), knobs 5 to 8 are on the
next Q-Link bank.

To switch a block on or off, touch it and use its **On** switch on the EDIT page. Pads cannot switch a pedal: an
effect plugin does not receive MIDI notes on the MPC.

---

## Built-in patches

Open the MPC's preset list for the plugin. The patches play at about the same loudness.

| Patch | Chain |
|---|---|
| Clean Blackface | Comp (Studio VCA) → Blackface 85 → 2x12 Open → Classic Chorus → Digital delay → Spring |
| Brit Blues | Brit Blues → Blackface 22 → 1x12 Open → Room |
| Classic Rock | Gate → Green Drive → Plexi 100 → 4x12 Green → Analog delay → Plate |
| Hard Rock 800 | Gate → Green Drive → Brit 800 → 4x12 Modern → Digital delay |
| Stoner Fuzz | Ram Fuzz → Citrus Rock → 4x12 Vintage → Room |
| Doom | Green Russian → Solar 100 → 4x12 Vintage → Hall |
| Heavy Seventies | Range Boost → Midlands 100 → 4x12 Green → Room |
| Shoegaze | Ram Fuzz → Vibe Machine → Blackface 85 → 2x12 Blue → Reverse delay → Shimmer |
| Surf | Blackface 85 → 2x12 Open → Tremolo → Spring |
| Psych Vibe | Round Germanium → Vibe Machine → Big Watt → 4x12 Green → Tape Echo |
| Metal | Gate → Green Drive → Mega Gain → 4x12 Modern → Digital delay |
| Funk Wah | Squash Comp → Auto Wah → Blackface 85 → 2x12 Open → Room |
| Chainsaw | Gate → Swede Chainsaw → Brit 800 → 4x12 Vintage |
| Fuzz Bass | Opto → Brit Fuzz MkII → Fridge Bass → 8x10 Fridge |
| Ambient | Blackface 85 → 2x12 Open → Dimension → Mod Delay → Cloud |
| Fuzz Stack | Rodent (light) → Green Russian → Gold Coast → Fridge Bass → 4x12 Green → Lo-Fi reverb. The heaviest patch, with three circuit simulations |
| Octave Doom | Sub Two → Green Russian → Solar 100 → 4x12 Vintage → Hall |
| Brackets Fuzz | Brackets → Citrus Rock → 4x12 Vintage → Room |
| Funk Squeeze | Gray OTA → Resonator → Blackface 85 → 2x12 Open → Room |
| Swell Pad | Swell → Blackface 22 → 1x12 Open → Detune → Digital delay → Hall |
| Glitch Slice | Rodent → Step Filter (1/16) → Brit 800 → 4x12 Modern → Slicer (1/8) |

Six more patches need files of your own (a NAM capture and an IR): **Amp + Cab**, **Boosted Amp**, **Lead Echo**,
**Ambient Wash**, **Pedal + Amp**, **Cab Only**. They load the first capture (and, for Pedal + Amp, the first pedal capture) and the first IR in the lists.

---

## Saving your sounds

Use the MPC's own plugin presets. On the plugin's screen, open the preset menu and save. The MPC stores the whole
Monolith state (all eight blocks, with their files) in its `Plugin Presets` folder and lists it with the built-in
patches. A project also keeps the plugin's settings.

Presets saved this way belong to the drive the plugin is installed on, because the MPC writes the plugin's path into
them.

---

## CPU

These are measurements on a desktop computer (one core), scaled with a measurement on an MPC One. On the One, a NAM
capture with a cabinet IR used about 1.45 % of a desktop core and about 22 points of the One's CPU meter. Treat the
MPC column as an estimate.

| Block | Desktop core | MPC One, estimate |
|---|---|---|
| Amp model | 0.55-0.9 % | about 8-14 points |
| Drive or Dist model | 0.3-0.6 % | about 5-9 points |
| Circuit-simulated pedal | 0.6-1.1 % (Brackets up to about 2 %) | about 9-16 points (Brackets more) |
| Cab model or IR | about 0.15 % | about 2-3 points |
| Mod, Delay, Reverb, Comp, Filter, Gate, EQ | 0.03-0.2 % | 1-3 points each |
| A whole patch (5-6 blocks) | 1-2 % | about 15-30 points |
| NAM capture, A2 Lite | about 1.3 % | about 20 points |

A full built-in rig costs about what one NAM capture does. Blocks that are off cost nothing. On a first-generation
MPC, keep an eye on the CPU meter when you stack several circuit simulations.

---

## Tips

- **Gain staging:** set Input with AUTO LEVEL first. A drive in front of an amp works like on a real amp: low Drive
  with high Level pushes the amp, high Drive cleans up less.
- **Noise:** put a Gate first, before the drives. Monolith's models make no hiss of their own; they amplify what
  comes in.
- **Stereo:** keep the stereo blocks (reverbs, Ping Pong, Wide Chorus, Dimension, Rotary, Detune) at the end of the
  chain.
- **Bass:** Fuzz Bass, the Rock Bass V4 and Fridge Bass amps, the 8x10 Fridge and 2x15 Bass cabinets, and a Drive's
  Bass knob turned down to keep the lows clean.
- **Live:** the Q-Links follow the block you touch: touch the amp, and the four Q-Links of an MPC One are Gain, Bass, Mid, Treble.

---

## Known limitations

- **No parallel paths** (two amps side by side) and no pitch shifter.
- **No expression pedal:** a plugin cannot read one. Use a Q-Link on the wah's Pedal knob.
- **No MIDI:** effect plugins receive no MIDI on the MPC, so pads cannot switch blocks.
- **Clicks:** switching a block's type or model while playing can click, and so can moving a Cab's Mic or Room.
- **Circuit simulations** cover the drive stages, and the tone circuits of the Tube Screamer, Big Muff and RAT. The
  other tone controls are our own networks. They have not been compared with the real pedals.
- **Files:** NAM captures and IRs go through a computer and the drive. Nothing is downloaded on the device.

## Troubleshooting

| Problem | What to check |
|---|---|
| Monolith is not in the plugin list | MPC OS 3.10.1 or later; *Enable Enhancements and External Plugin Support* is on; the folder is named exactly `Gonzi Audio - VST - Monolith` and sits in `VST2 Plugins` at the root of the drive; restart the MPC |
| No sound, or very quiet | The input meter: run AUTO LEVEL. In Chan matches the input your guitar is on. Blocks are on. Output is not at −60 |
| Thin, fizzy distortion | Input too low or too high: AUTO LEVEL. A passive guitar straight into the MPC: DI Comp, or a buffer pedal |
| My new captures or IRs are not listed | The list is read when the plugin is added to a track: reload the project or insert the plugin again. Check the folders (`NAM/`, `NAM/Pedals/`, `IR/`) |
| CPU too high | Fewer circuit simulations, A2 captures with Size = Lite, Quality = Eco for captures, switch off blocks you do not use |
| A preset made on another drive does not load | MPC presets store the plugin's path. Install the plugin on the same drive, or save the preset again |

---

## Credits, licence and trademarks

**Monolith** is made by **Gonzi Audio** and **Claude** (Anthropic's AI), together: ideas, sound choices, tests on the
MPC and the hand-drawn miniatures by Gonzi Audio; code, models and skin written by Claude, from what Gonzi Audio asked
for and heard.

**Licence: GNU General Public License, version 3** (`LICENSE`). You may use, study, change and share Monolith. If you
share the plugin, share its complete source under the same licence too: each release zip carries
`Monolith-<version>-source.zip`.

Monolith stands on the work of others, with thanks:

- **[BYOD](https://github.com/Chowdhury-DSP/BYOD)** by Chowdhury DSP (Jatin Chowdhury), GPL-3.0: circuit models of the
  Tube Screamer, RAT, Distortion+, ZenDrive, Big Muff, Klon Centaur and King of Tone, the Tube Screamer tone circuit and
  the Big Muff tone stack. Brackets is built on BYOD's RAT circuit.
- **[chowdsp_wdf](https://github.com/Chowdhury-DSP/chowdsp_wdf)** by Chowdhury DSP (BSD-3-Clause): the wave digital
  filter library.
- **[Guitarix](https://github.com/brummer10/guitarix)** (GPL-2.0-or-later): the 12AX7 tube model method and constants
  (after Norman Koren's triode model), and the BestPlugins Mega Pack 2 IRs by David Fau Casquel.
- **[Neural Amp Modeler Core](https://github.com/sdatkinson/NeuralAmpModelerCore)** by Steven Atkinson (MIT),
  **[Eigen](https://eigen.tuxfamily.org)** (MPL-2.0), **[JSON for Modern C++](https://github.com/nlohmann/json)** by
  Niels Lohmann (MIT).
- **[MPC Plugin SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk)** by inMusic Brands, Inc. (MIT).
- Fonts **Silkscreen** and **Pixelify Sans** (SIL OFL 1.1), used to draw the skin.

The details, and what the licences ask of anyone who shares the plugin, are in `LICENSING.md`. The licence texts
travel with the plugin in `Content/Licences/`.

**Trademarks.** Monolith is not made or endorsed by inMusic, Akai Professional, Chowdhury DSP, the Guitarix team,
or the makers of the pedals and amplifiers named in this manual. Their names are used only to describe what inspired
each model, and belong to their owners. "MPC" and "Akai Professional" are trademarks of inMusic Brands, Inc. "VST" is
a trademark of Steinberg Media Technologies GmbH.

## Contributing

Monolith is surely not finished and certainly not bug-free: it was built quickly, by two, and tested on one MPC. Help
is welcome, from anyone:

- **Something does not work or sounds wrong?** Open an issue on the repository: say which MPC, which MPC OS version,
  which block and model, and what you heard.
- **An idea?** A pedal or amp to model, a feature, a better layout: open an issue too.
- **You code, draw or measure gear?** Change it and send a pull request, or fork it and make your own version. The
  GPL lets you, as long as your version stays open source too. `DEVELOPING.md` explains how it is built, and
  `tools/thumbs/README.md` how to draw a miniature.

Ideas we have not done yet: dimming the miniature of a block that is off, a parallel path (two amps), more circuit
simulations (Mu-Tron III, Small Stone, Phase 90...), comparing the models with the real pedals, and anything you
find missing.

**More:** `CHANGELOG.md` (history), `DEVELOPING.md` (how it is built), `LICENSING.md` (licences).
