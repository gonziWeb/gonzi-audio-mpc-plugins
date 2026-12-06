# Plastic Acid

![Plastic Acid: the SEQUENCE page](publish/plastic-acid-1280x628.png)

An acid bass line synth with its own step sequencer, for Akai MPC standalone hardware, by Gonzi Audio. The sister of
Plastic Rhythm: the same see-through plastic look, in five colours.

One oscillator (saw or square), the 4-pole diode-ladder filter, the decay envelope, **accent** and **slide**, with an
**Analog** control that lets the filter and the amp saturate. A **16-step sequencer** on the screen (eight patterns,
the classic grid: note, up / down, accent, slide, and a time row for note / tie / rest), a **RANDOM** key that writes
new lines, two **circuit-modelled pedals** plus soft, fuzz and bit-crush drives, a tempo ping-pong delay and an
oscilloscope.

The engine is the one of [X0X](https://github.com/charlesvestal/fm1-x0x) (a firmware for the M-VAVE FM-1): a port of
Robin Schmidt's Open303 with Devilfish-style ranges; RANDOM uses X0X's TB-3PO line generator; the Rodent and Orange
pedals are Monolith's circuit models (BYOD by Jatin Chowdhury, chowdsp_wdf). Licence: **GPL-3.0-only**; see
`LICENSING.md` for who made what, `DEVELOPING.md` for how it is built. Version 1.0.0, uid `G37u`. Developed as
"Acid Rat" (see `CHANGELOG.md`).

Not affiliated with Roland, Boss, ProCo or any maker of the hardware it is inspired by; "303" names a style of
bass line here.

## Install

Copy the folder `Gonzi Audio - VST - Plastic Acid` into `VST2 Plugins/` at the root of a USB drive or SD card. The MPC
needs **MPC OS 3.10.1 or later** with **Preferences -> Enhancements (Beta) -> Enable Enhancements and External Plugin
Support** on. Plastic Acid is an instrument: load it on a plugin track. If an older "Acid Rat" folder is on the drive,
delete it (both use the same plugin id).

## Getting a sound in ten seconds

1. Load Plastic Acid on a plugin track. Page **SEQUENCE** shows pattern 1.
2. Touch **FREE**: it plays at once, at the MPC's tempo. Or touch **MPC** and press PLAY on the MPC.
3. Turn the Q-Links: on SEQUENCE they set the 16 notes; on **SOUND** they are the classic knobs (Cutoff, Reso, Env Mod,
   Decay, Accent, ...).
4. Try patterns 1 to 8 (each a different line), **RANDOM** for a new one, and the programs for sounds.

## The three pages

**SEQUENCE**: patterns 1-8; PLAY: STOP / MPC (plays with the MPC) / FREE (plays now, on its own clock) / PAD (plays
while a pad is held, transposed by it, C3 = as written); SWING and STEPS; RANDOM and CLEAR; SHIFT < > (the whole pattern
one step), COPY / PASTE (between patterns), WRITE (play notes on the pads, one per step); STEP SIZE. The grid: a knob
per step for the note, UP / DOWN for the octave, ACC, SLIDE, TIME (white dot = note, orange ring = tie: the note
before goes on, dark dash = rest) and END (the last step).

**SOUND**: the oscilloscope and level, wave, octave, tune, master, the filter, accent / slide / echo, the pedal (OFF,
SOFT, RODENT, ORANGE, FUZZ, CRUSH with GAIN, TONE, MIX and AUTO GAIN) and the echo time.

**MORE**: what RANDOM writes (root, scale, octave, range, density, accents, slides), the note length (GATE) and the
velocity from which a pad is accented; oscillator and filter extras (blend, pulse width, sub, noise, cut shift, key
track, filter FM, low cut, accent sweep, **ANALOG**); envelopes and LFO; the case colour.

The Q-Links follow the page shown. In Program mode the same 16 Q-Links apply (banked by rows on 4-knob MPCs).

## Playing it from the MPC (Seq = Off)

One note at a time, like the original. A note with velocity at or above **Acc Vel** (100) is accented; a note that
starts while the previous one is still held slides to it. In a sequence: make the first note overlap the next.

## Programs

Plastic Acid, Squelch, Hollow Square, Rodent Bite, Soft Burn, Devil Slide, Dub Acid, Keys: Hold Pad, Rave Song, Deep
Growl, Sub Acid, PWM Hollow, Wobble, Screamer, Slow Riser, S&H Robot, Orange Crunch, Fuzz Box, Crushed, Free Runner.
A program sets the sound (and, for three of them, the play mode); it keeps your patterns, the pattern shown, the page
and the case colour. Levels are matched within 1 dB (about -24 dB RMS on pattern 1).

## Parameters (saved order: permanent from 1.0.0)

| # | Name | What |
|---|---|---|
| 0 | Master | Output level after everything |
| 1 | Cutoff | Resting cutoff (the original knob: 314..2394; below 314 the whole range moves down; the envelope goes far above) |
| 2 | Reso | Resonance |
| 3 | Env Mod | How far the decay envelope opens the filter |
| 4 | Decay | Filter envelope decay of normal notes |
| 5 | Accent | What an accented note adds (level and filter) |
| 6 | Wave | Saw / Square |
| 7 | Tune | Fine tune |
| 8 | Octave | Applied to every note |
| 9 | Slide | Slide time (stock: 60 ms) |
| 10 | Acc Decay | Filter decay of accented notes (stock: 200 ms) |
| 11 | Acc Vel | Velocity from which a played note is accented |
| 12 | Analog | The filter input and the VCA saturate (0 = Open303's linear filter) |
| 13 | Drive | Pedal gain, 0 = bypassed |
| 14 | Drive Type | Off / Soft / Rodent / Orange / Fuzz / Crush |
| 15 | Dist Tone | Dark .. bright |
| 16 | Dist Mix | Driven against clean (100 = all driven) |
| 17 | Auto Gain | The pedal keeps the clean loudness |
| 18 | Delay Mix | Echo level |
| 19 | Delay Time | Tempo division |
| 20 | Delay Fdbk | Echo feedback |
| 21 | Seq | Off / Keys (hold a pad) / Song (with the MPC) / Free (now, own clock) |
| 22 | Rate | Step length |
| 23 | Gate | Note length within a step |
| 24 | Swing | Late odd steps |
| 25 | Pattern | Pattern shown and played (also MIDI notes 12..19) |
| 26 | Steps | The pattern's length |
| 27 | Write | Notes played go into the next step |
| 28 | Density | RANDOM: how many steps play |
| 29 | Seq Accent | RANDOM: chance of an accent |
| 30 | Seq Slide | RANDOM: chance of a slide |
| 31 | Oct Range | RANDOM: octaves used |
| 32 | Root | RANDOM: key |
| 33 | Scale | RANDOM: scale |
| 34 | Base Oct | RANDOM: octave of the root |
| 35 | Blend | The other wave mixed in |
| 36 | Sub | Sub-oscillator (square) level |
| 37 | Sub Oct | 1 or 2 octaves down |
| 38 | Pulse W | Square duty (46.9 = stock) |
| 39 | Noise | White noise into the filter |
| 40 | Cut Shift | Octaves added to the cutoff |
| 41 | Key Track | Cutoff follows the note |
| 42 | Filter FM | The oscillator moves the cutoff |
| 43 | Low Cut | Highpass after the synth |
| 44 | Env Attack | Filter envelope rise (3 = stock) |
| 45 | Acc Sweep | Size of the accent sweep (100 = stock) |
| 46 | Amp Attack | Volume fade-in |
| 47 | Amp Decay | Volume fall while held (1230 = stock) |
| 48 | Release | After the note ends (Stock = 1 ms / 50 ms accented) |
| 49 | LFO Shape | Sine / Triangle / Saw / Square / S&H |
| 50 | LFO Sync | Free (Hz) / Sync (division) |
| 51 | LFO Rate | When Free |
| 52 | LFO Div | When Sync |
| 53 | LFO>Cut | To cutoff (100 = ±3 oct) |
| 54 | LFO>Pitch | To pitch |
| 55 | LFO>PW | To the square's duty |
| 56 | Case | Screen colour (programs leave it) |
| 57 | Page | Page shown (Sequence / Sound / More) |
| 58 | Clear | Key: empty the pattern |
| 59 | Random | Key: a new line from the generator |
| 60 | Shift < | Key: every step one left |
| 61 | Shift > | Key: every step one right |
| 62 | Copy | Key: pattern into the clipboard |
| 63 | Paste | Key: clipboard into the pattern |
| 64-79 | S1..S16 Note | C .. B, C' |
| 80-95 | S1..S16 Oct | Down / Mid / Up |
| 96-111 | S1..S16 Time | Note / Tie / Rest |
| 112-127 | S1..S16 Acc | Accent |
| 128-143 | S1..S16 Slide | Slide into the next step |
| 144 | Pos | Read-only: the step playing (the running light) |
| 145 | Level | Read-only: the level needle |
| 146-273 | Scope 1..128 | Read-only: the oscilloscope |
| 274-289 | Q1..Q16 | The Q-Links' relays: each turns its target on the page shown. Automate the target instead |

The 80 step parameters are the pattern shown: choosing another pattern writes its steps into them, so automate
`Pattern`, not the steps. The keys (Clear ... Paste) are buttons the plugin turns back off itself.

## Tips

- The classic move: Reso around 80 %, Env Mod 60-80 %, short Decay, then ride Cutoff. Cutoff, Reso and Env Mod are
  smoothed, so sweeping them from a Q-Link does not step.
- Analog at 70-100 % with high Reso: the resonance squeezes on accents (the "squelch"). At 0 % the filter is linear.
- With Cutoff and Env Mod near the top and high resonance, accented notes whistle very high: lower Env Mod or Accent.
- The engine's level sits before the pedal, so the drive gets fiercer on accents. Use Master to trim afterwards.

## What is not there

- A pattern cannot be sent to the MPC's sequencer or arranger: plugins cannot send MIDI to the MPC. Record the
  plugin's audio, or play it in Keys mode from a MIDI track and choose patterns there with notes 12 to 19.
- 16 steps at most a pattern; no chaining inside the plugin.
- No pitch bend, mod wheel or sustain pedal; one oscillator and one filter; no per-step parameter locks.
- The LFO runs free or with the tempo; it does not restart on each note. Mono apart from the echoes.

## CPU and testing

One voice, 4x oversampled filter, the pedals 2x: about 0.8 % of a desktop core in the simulator; runs on a
first-generation MPC One (MPC OS 3.10.1), where the author checked the keys, the pages, the Q-Links and Free.
Checked here: the SDK validator, the host simulator at block sizes 32, 128 and 512 (parameter sweep, state round
trip), `gonzi/tools/test_plastic_acid.cpp` (62 checks: playback, running light, Write, patterns, Clear, Random, Shift,
Copy / Paste, ties, save and load, programs keeping the patterns, every pedal distinct and bounded, Auto Gain, Free,
the Q-Link relays, short key presses), 400 random extreme settings finite and bounded, program levels.

## Build

```
python tools/build.py "plugins/Plastic Acid"
python3 "plugins/Plastic Acid/tools/make_skin.py"     # after changing parameters or the skin; then build again
python tools/package.py "plugins/Plastic Acid"
g++ -O2 -std=c++17 -Iframework gonzi/tools/test_plastic_acid.cpp -o .sdk-tools/test_plastic_acid -ldl
.sdk-tools/test_plastic_acid "plugins/Plastic Acid/build/native/plastic-acid.so"
g++ -O2 -std=c++17 -Iframework gonzi/tools/render_plastic_acid.cpp -o .sdk-tools/render_plastic_acid -ldl
.sdk-tools/render_plastic_acid "plugins/Plastic Acid/build/native/plastic-acid.so" listen.wav
```
