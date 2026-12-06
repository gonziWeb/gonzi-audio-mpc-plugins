# Changelog

## Plastic Acid 1.0.0 (formerly Acid Rat 1.8.1)

- Renamed **Acid Rat -> Plastic Acid** (the sister of Plastic Rhythm). Same plugin id: delete an old Acid Rat folder.
- **Parameters renumbered once**, before the first publication (290 instead of 311). Gone: the generator as a
  second source (RANDOM writes into the pattern instead), Source, Seed, Length, Mutate, Dice>Pat, the old gate row.
  Saved states still load what exists (by id).
- Pedals: OFF, SOFT, **RODENT**, **ORANGE** (circuit models, formerly shown as RAT and DS-1), FUZZ, CRUSH. Tube and Fold
  removed (Analog and Soft cover them).
- **Eight hand-written factory patterns** (lengths 16, 12 and 8, ties, slides, accents) instead of generated ones.
- Programs revoiced for the saturating filter; Line: Keys / Line: Rave / Tube Warm / Fold Acid replaced by Keys: Hold
  Pad, Rave Song, Deep Growl, Orange Crunch, Free Runner; levels matched within 1 dB.
- Help lines on SEQUENCE (MPC / FREE / PAD / CLEAR); Release shows "Stock" instead of a model number.

## Acid Rat 1.x


- 1.1.0 added the **step sequencer**: eight 16-step patterns you write yourself (page STEP).
- 1.2.0 goes **beyond the 303** (pages TONE and LFO): oscillator blend, pulse width, sub-oscillator and noise; cutoff
  shift, key tracking, filter FM and a low cut; attack, decay and release for the volume, an attack for the filter
  envelope, the size of the accent sweep; a tempo-synced LFO to cutoff, pitch and pulse width.
- 1.3.0: the page STEP is now **the original's grid** (NOTE / UP / DOWN / ACCENT / SLIDE / **TIME**), with a note
  length per step (note, tie, rest), the pattern's length on its own row, and the play mode, Random, Shift, Copy /
  Paste on the page. Four new drives (**Fuzz, Tube, Fold, Crush**), with **Dist Tone**, **Dist Mix** and
  **Auto Gain**. Four programs for the new drives.
- 1.8.1: the keys RANDOM, CLEAR, SHIFT < >, COPY, PASTE are plain buttons the plugin puts back off itself (the
  MPC One ignored the "momentary" binding they had, so they did nothing); a press is caught the moment the MPC sends
  it. **FREE** now keeps its own clock all the time and ignores the MPC's song position (before, it followed it while
  the MPC played, so it behaved like MPC).
- 1.8.0: **Analog** (page MORE, default 50 %): the filter's input stage saturates like the 303's transistor ladder
  (loud notes and accents squeeze the resonance: the "squelch"), and the VCA bends a little on loud notes. 0 % = the
  linear filter of Open303 as before. Levels matched (make-up gain). **Cutoff now goes down to 50 Hz** (the 303's knob
  stops at 314 Hz; below that the whole filter range moves down). Programs Line: Rave and Sub Rat re-balanced.
- 1.7.0: the pedal's **RAT** is now a circuit model (Monolith's "Rodent": BYOD's model of the ProCo RAT's clipping
  stage and filter, 2x oversampled), and a **DS-1** (Monolith's "Orange Dist") sits next to it; both level-matched to
  the clean sound. Programs Rat Bite, Line: Rave, Sub Rat and Screamer sound different (Master re-balanced).
- 1.6.1: the TIME keys easier to read (white dot = note, orange ring = tie, dark dash = rest).
- 1.6.0: the **Q-Links** follow the page shown (the 16 notes on SEQUENCE, the classic knobs on SOUND), the screen in
  **English**, one tab with the page keys at the bottom.
- 1.5.0: **simpler**. Three pages in French (SEQUENCE, SON, PLUS) in **see-through plastic** (like the old translucent
  computers and game pads), the case colour to choose (green, purple, orange, black, white); **PLAY = LIBRE** plays
  your pattern at once at the MPC's tempo; a new instance plays your pattern, not the generator's line.
- 1.4.0: an **oscilloscope** that shows the waveform as you play (and a level needle) at the top of page ACID, a small
