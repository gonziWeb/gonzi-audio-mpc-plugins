# Plastic Rhythm

An 808 and a 909 in one drum machine for Akai MPC standalone hardware, by Gonzi Audio. Eleven drums, each of which can
play either machine; the whole 16-step pattern on the screen as a grid of lit keys; per-step ratchets; a distortion
pedal on the whole kit; a techno kick rumble; twelve programs.

Both engines come from [X0X](https://github.com/charlesvestal/fm1-x0x) (a firmware for the M-VAVE FM-1): its 808 is a
port of 8W8, where every sound is a model of the original circuit; its 909 is a port of 9W9 / ER-99, with modelled
kick, snare, toms, rim and clap, and sampled hats, crash and ride as on the real machine. The pedal is Gonzi Audio's
Monolith's (BYOD's RAT circuit model). Licence: **GPL-3.0-only** - see `LICENSING.md` for who made what.

Version 1.0.0, uid `GVUx`. Instrument, stereo out, 632 parameters, 12 programs. Tested on an MPC One (first
generation, MPC OS 3.10.1). (It was developed as "Drum Rat" 1.0 - 2.x and "Plastic Rhythm" 2.x; 1.0.0 is the first
public release, with a fresh parameter list: projects saved with those development versions do not load into it.)

## The screen

**SEQUENCE** - the pattern as a grid, like the step keys of a TR: one row per drum (BD at the top, PC at the bottom),
sixteen steps across, coloured by beat. Touch a cell to switch it on (its lamp lights), touch it again to switch it
off. The last row, **ACC**, is the accent: on an accented step every drum that plays is louder, as on the TR-808. A
red lamp above the grid follows the step playing. The name at the start of a row is that drum's **mute** (dark red =
muted). Along the top: **Pattern** 1-8, **RATCHET** (see below), **Play** (STOP / SONG: plays while the MPC plays /
RUN: plays all the time at the MPC's tempo), the step length (1/8, 1/16, 1/32), **Swing**, the number of **Steps**,
**CLEAR** (empties the pattern shown), and **COPY** / **PASTE** (copy a whole pattern onto another: choose the
pattern, COPY, choose another, PASTE).

**Ratchets**: with the **RATCHET** key lit, the notes stay visible and each touch on a cell moves its ratchet on:
**off -> x2 -> x3 -> x4 -> off** (the cell shows the count and as many red bars). A ratcheted hit plays that many hits
spread evenly over its step (an accented step accents them all; with swing, over the swung step). Back in note mode a
small x2 / x3 / x4 on the cell's corner marks it. A ratchet only sounds on a lit cell.

**SOUNDS** - one column per drum: its name key, 808 / 909 (used when Kit = MIX), **Tune**, **Decay**, the volume
fader and **MUTE** (the same mute as on the grid; on the 808's toms, rim and clap a CONGA / CLAVE / MARACA switch for
the alternative sound). Under the columns, the **STEP EDIT** row, as on a TR: touch a drum's name key (its LED lights;
**ACC** at the left selects the accent row), or play its pad, and the sixteen keys show and edit that drum's steps,
with the step light running above them. The step keys and the grid are the same pattern: compose in either. Along
the bottom: Kit, Master, Accent, Drive and its type, Width, BD Tone / Attack, SD Tone / Snappy, and the **PEDAL**:
OFF / RODENT / ORANGE with Gain, Tone and Mix.

**FX** - the kick's **RUMBLE**, the long low growl of Berlin techno. Only the kick feeds it: lightly saturated,
through a small reverb, filtered low and ducked by the kick itself, so each new kick stays clean. **Amount** (0 =
off), **Length** (0.4 to 5 s), **Tone** (40 to 250 Hz), **Duck** (how far it dips under each kick). It follows the BD
fader and mute. Also on this page: the **pad map** (MPC / GM, see below).

**The pedal** runs on the whole kit, after the mix: **RODENT** is a circuit model of the clipping stage of a famous
1970s op-amp distortion (the ProCo RAT) with its filter (Tone to the right = brighter), **ORANGE** a hard-clipping
distortion in the style of the classic orange Boss DS-1, with its tone network (the same models as in Gonzi Audio's
Monolith).
**Gain** is the pedal's distortion knob, **Mix** blends it with the clean kit (parallel distortion: try 40 % on a
909). The level is matched so the kit stays about as loud with the pedal as without. It works on the middle of the
stereo picture (the sides go round it clean, so the kit keeps its width); switching fades over 70 ms.

**Q-Links** (banks of four; touch a control to bring its bank): SEQUENCE: Pattern, Swing, Steps, Master, then Seq,
Rate. SOUNDS (and the MPC's Program Q-Link mode): BD SD LT MT / HT RS CP CH / OH CY PC Master / Drive and the pedal's
Gain, Tone, Mix. FX: Amount, Length, Tone, Duck. A double tap on a knob or fader opens the MPC's large value overlay.

## The eleven tracks

| Track | 808 | 909 |
|---|---|---|
| BD | bass drum | bass drum |
| SD | snare | snare |
| LT, MT, HT | toms, or congas (`Congas`) | toms |
| RS | rim shot, or claves (`Claves`) | rim shot |
| CP | hand clap, or maracas (`Maracas`) | hand clap |
| CH, OH | closed and open hat (the closed one cuts the open one) | the same |
| CY | cymbal | crash |
| PC | cowbell | ride |

**Kit** chooses the machine: `808`, `909`, or `Mix`, where every track uses its own `Mach` switch (page SOUNDS),
for example a 909 kick under 808 hats and clap.

Each track has **Level**, **Tune** and **Decay**. Tune and Decay are offsets from -100 to +100: 0 is that machine's
own factory setting, so a track switched from one machine to the other always lands on its normal sound. Level 80 %
is the factory level. `BD Tone`, `BD Attack`, `SD Tone` and `SD Snappy` work the same way.

## Playing it from the pads

**Pad Map = MPC** (default, page FX): made for the MPC's own pad setup on a plugin track (Pad Perform "Notes" in C major,
which sends white keys only, or Chromatic), from any bank or octave. Every C is the kick; the other white keys
alternate between two sets from one octave to the next, so sixteen pads in a row hold the whole kit.

| Note | C | D | E | F | G | A | B |
|---|---|---|---|---|---|---|---|
| Even octaves (C2 = 48, C4 = 72, ...) | BD | SD | CH | OH | LT | MT | HT |
| Odd octaves (C1 = 36, C3 = 60, ...) | BD | CP | RS | PC | CY | CH | OH |

Black keys, in every octave: C# RS, D# CP, F# PC, G# CY, A# PC.

**Pad Map = GM**: General MIDI drum notes (35/36 BD, 37 RS, 38/40 SD, 39 CP, 41/43 LT, 45/47 MT, 48/50 HT, 42/44 CH,
46 OH, 49/52/55/57 CY, the rest PC), for MIDI files and the MPC's "Classic" pad layout.

Velocity sets the loudness; velocity 127 is an accented hit. Notes below 24 do not play drums: 12 to 19 choose
pattern 1 to 8.

## The sequencer

- **Seq** (Play): `Off` (pads and MIDI tracks only), `Song` (the pattern plays whenever the MPC plays, locked to its
  position), `Run` (the pattern plays all the time at the MPC's tempo, also with the MPC stopped; it locks to the MPC
  when it plays).
- **Pattern** 1-8. They start as House, Electro, Techno, Boom Bap, Trap, Break, Latin and Acid House, all there to be
  overwritten. Each has its own length (**Steps**, 1-16), ACC row and ratchets. A change takes effect at once, on the
  step the clock is on. Notes 12 to 19 choose pattern 1 to 8, so a MIDI track can chain patterns.
- **Mute** (one per drum): the sequencer leaves that drum out. Its pad still plays it.
- **Accent**: how much quieter a normal step is than an accented one. 100 % is the machines' own difference, 0 %
  plays every step at accent level.
- **Rate** 1/8, 1/16, 1/32. **Swing** moves every second step up to half a step late.

The eight patterns are saved with the project. Programs change the sound only (parameters 0-64): the patterns, the
sequencer settings and the pad map stay as they are.

## Programs

Boom 808, Club 909, Rat Mix (909 kick, clap and crash with the 808's snare, hats and cowbell), Long Boom (a long, low
808 kick), Hard 909, Latin 808 (congas, claves, maracas: try pattern 7), Tight 909, Dirt Box, and for techno: Detroit
909 (short, clicky, clipped), Berlin Rumble (deep 909 kick, quieter tops, the Rodent in parallel, a long rumble),
Warehouse 808 (a long 808 kick under the 909's snare, clap and hats, a medium rumble), Indus Crush (a hard bright 909
kick, BFZ drive, the Orange pedal and a short bright rumble).

## Parameters (in saved order - permanent)

| # | Name | Range | What it does |
|---|---|---|---|
| 0 | Master | -40..+6 dB | Output level |
| 1 | Kit | 808 / 909 / Mix | Which machine plays; Mix = each drum's Mach switch |
| 2 | Accent | 0..100 % | See above |
| 3 | Drive | 0..100 % | Each voice's drive stage, added to the machine's own setting (the 909 has some by default) |
| 4 | Drive Type | Diode, Clip, SAT, BFZ, PDIST, Fold, Crush | The drive stage's character (Diode is the 909's own) |
| 5 | Width | 0..100 % | Stereo spread (kick and snare stay in the middle) |
| 6-8 | Congas, Claves, Maracas | Off / On | The 808's alternative sounds |
| 9-41 | BD .. PC: Level, Tune, Decay | 0..100 %, -100..+100, -100..+100 | Three per drum, in drum order |
| 42 | BD Tone | -100..+100 | 808: the kick's tone filter. 909: the depth of its pitch sweep |
| 43 | BD Attack | -100..+100 | The kick's click |
| 44 | SD Tone | -100..+100 | |
| 45 | SD Snappy | -100..+100 | The snare's noise |
| 46-56 | BD .. PC Mach | 808 / 909 | Used when Kit = Mix |
| 57 | Dist | Off / Rodent / Orange | The kit's pedal (RAT-style / DS-1 style) |
| 58-60 | Dist Gain, Dist Tone, Dist Mix | 0..100 % | |
| 61-64 | Rumble, Rumble Len, Rumble Tone, Rumble Duck | %, %, 40-250 Hz, % | The kick's rumble |
| 65 | Pad Map | MPC / GM | |
| 66 | Seq | Off / Song / Run | |
| 67 | Pattern | 1..8 | |
| 68 | Steps | 1..16 | The pattern's length |
| 69 | Rate | 1/8, 1/16, 1/32 | |
| 70 | Swing | 0..100 % | |
| 71-73 | Clear Pat, Copy, Paste | keys | They spring back by themselves |
| 74 | Edit | BD .. PC, ACC | What the STEP EDIT keys show; playing a pad selects it |
| 75 | Grid Mode | Notes / Ratchet | What a touch on the grid edits |
| 76 | Step | 0..16 | Read-only: the step light (0 = stopped) |
| 77-87 | BD Mute .. PC Mute | Off / On | |
| 88-263 | BD 1 .. PC 16 | Off / On | The cells of the pattern shown (BD 1-16, then SD 1-16, ...) |
| 264-279 | ACC 1 .. ACC 16 | Off / On | The accent row of the pattern shown |
| 280-455 | BD RC1 .. PC RC16 | Off / x2 / x3 / x4 | The ratchets of the pattern shown |
| 456-631 | BD R1 .. PC R16 | Off / On | The grid's ratchet keys: every change of one is a "tap" that moves its cell's ratchet on |

Parameters 71-76 and 88-631 are the screen's own and are not automatable: automate `Pattern` (or play notes 12 to
19) to change patterns.

## What is not there

- The accent is one row for all drums (as on the TR-808); the 909's per-instrument accent is not modelled.
- The grid does not dim the cells of a muted row: the row's name shows the mute.
- On the 909 the rim shot has no Decay (as in the engine), and the 909's toms have an Attack control that is not
  brought out.
- In Kit = Mix, a closed hat only cuts the open hat of the same machine.
- No per-step velocity, flam, probability or parameter locks; no pattern chaining inside the plugin (chain with notes
  12 to 19 from a MIDI track); patterns cannot be exported as MIDI (plugins cannot send MIDI to the MPC).
- No reverb or delay sends besides the kick's rumble: use the MPC's insert and send effects. One stereo output.
- The engines run at 44.1 kHz. In a 48 kHz project their output is resampled with linear interpolation, which costs
  a little of the very top of the hats.
- The sounds come from circuit models and were not compared side by side with real TR-808 / TR-909 units.

## Levels, CPU and testing

The two machines are trimmed against each other by measurement so the same pattern has about the same loudness on
both (about -18 dBFS RMS); a soft limiter rounds off anything above -2 dBFS. CPU (desktop core in the SDK's simulator,
full pattern): 0.2-0.4 %, plus about 0.6 % with the Rodent and 0.2 % with the Orange pedal or the rumble. It runs comfortably on a
first-generation MPC One.

Checked: SDK validator; host simulator (block sizes 32-512, parameter sweep, state round trip, silence);
`gonzi/tools/test_plastic_rhythm.cpp` (42 checks: step timing at three block sizes and at 48 kHz on both machines,
Song / Run / Off, pads and pad maps, Kit Mix, the grid and ACC row following Pattern, editing, ACC, mutes, the step
light, a pad selecting the STEP EDIT drum, ratchet taps and timing, Copy / Paste, the rumble, programs, the pedal,
pattern length, Clear, swing, a jump of the song position, saved patterns, two instances, 150 random extreme
settings); `gonzi/tools/test_drum_engines.cpp` (the engines give X0X's samples exactly). On an MPC One: everything
above, by its author.

## Build

```
python tools/build.py "plugins/Plastic Rhythm"
python3 "plugins/Plastic Rhythm/tools/make_skin.py" --preview /tmp/plastic-rhythm     # the pages (skins/), after a build
python tools/build.py "plugins/Plastic Rhythm"                                   # again: the build copies skins/
python tools/package.py "plugins/Plastic Rhythm"
g++ -O2 -std=c++17 -Iframework gonzi/tools/render_seq.cpp -o .sdk-tools/render_seq -ldl
.sdk-tools/render_seq "plugins/Plastic Rhythm/build/native/plastic-rhythm.so" out.wav 122 2 0/66=0.5 1/66=0.5   # program/param=normalised (66 = Seq: Song)
.sdk-tools/render_seq "plugins/Plastic Rhythm/build/native/plastic-rhythm.so" hits.wav 120 hits 0 1                # every drum, soft then accent
g++ -O2 -std=c++17 -Iframework gonzi/tools/test_plastic_rhythm.cpp -o .sdk-tools/test_plastic_rhythm -ldl
.sdk-tools/test_plastic_rhythm "plugins/Plastic Rhythm/build/native/plastic-rhythm.so"
```

The skin is generated, not hand-edited: `tools/make_skin.py` (Pillow) draws every image (no outside artwork) and
writes `skins/TUI.json` and `skins/Q-Links.json`. After changing parameters: build -> make_skin -> build.

`src/x0x/x0x_drum_samples.h` and `x0x_drum_tables.h` are generated: `python3 tools/gen_drum_samples.py
src/x0x/x0x_drum_samples.h` (X0X's script, unchanged) reads the recordings from `assets/909/` next to the `tools`
folder it is in - in this project they are kept in `tools/909/`, so run it from a checkout of X0X or adjust `ASSETS`.

Install: copy `Gonzi Audio - VST - Plastic Rhythm` into `VST2 Plugins/` at the root of a USB drive or SD card. The MPC needs
MPC OS 3.10.1 or later with Preferences -> Enhancements (Beta) -> Enable Enhancements and External Plugin Support on.
