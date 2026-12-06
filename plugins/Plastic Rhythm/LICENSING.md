# Plastic Rhythm: licensing and credits

Plastic Rhythm is free software under the **GNU General Public License, version 3 only** (`GPL-3.0-only`, full text in
`LICENSE`). You may use, study, change and share it. If you give someone the plugin, give them its complete source
under the same licence too (the source zip that comes inside each release zip, or this folder).

Plastic Rhythm puts the two drum machines of **X0X**, a free firmware for the M-VAVE FM-1, into the MPC plugin format.
Nothing of M-VAVE's own firmware is used. Plastic Rhythm is not made or endorsed by the authors named below, by M-VAVE, by
Roland or by Akai / inMusic.

## Who made what

| What | Licence | Author |
| --- | --- | --- |
| `src/x0x/drum808.c`, `drum808.h`: the 808 | GPL-3.0-only | [X0X](https://github.com/charlesvestal/fm1-x0x) (Charles Vestal and contributors; commit 512c0da, `firmware/src/dsp/`), with speed-ups after [Optimist](https://github.com/w0ts/optimist) (henri / hdavid). X0X ported it from [8W8](https://github.com/athousanddetails/schwung-8W8) (athousanddetails and Gustavo Lima, GPL-3.0); circuit models after the TR-808 service notes and the papers of Kurt James Werner, Jonathan S. Abel and Julius O. Smith; the rim shot after sc808 (Yoshinosuke Horiuchi / Sam Aaron, MIT) |
| `src/x0x/drum909.c`, `drum909.h`, `drum909_dsp.h`: the 909 | GPL-3.0-only | X0X, ported from [9W9](https://github.com/athousanddetails/schwung-9W9) (athousanddetails, GPL-3.0), itself after [ER-99](https://github.com/matthewcieplak/er-99) (Matthew Cieplak, GPL-3.0) |
| The 909's hi-hat, ride and crash recordings: `tools/909/*.wav`, and as data in `src/x0x/x0x_drum_samples.h` | GPL-3.0 | ER-99, through 9W9 and X0X |
| `src/x0x/x0x_drum_samples.h`, `x0x_drum_tables.h`: written by `tools/gen_drum_samples.py` (X0X's, unchanged) from those recordings | GPL-3.0-only | X0X |
| `src/x0x/fastmath.h`, `x0x_param.h` | GPL-3.0-only | X0X |
| `src/PlasticRhythm.cpp`, `ui.json`, `tools/make_skin.py` and the images it draws in `skins/`, the three lines marked "Plastic Rhythm" in `src/x0x/`, `gonzi/tools/render_seq.cpp`, `test_plastic_rhythm.cpp`, `test_drum_engines.cpp` | GPL-3.0-only | Copyright (C) 2026 Gonzi Audio |
| `src/monolith/fx_pedals.h`, `fx_paren.h`, `fx_common.h`, `byod/byod_compat.h` (the kit's pedal; copied unchanged from Gonzi Audio's Monolith) | GPL-3.0-or-later (`fx_common.h`, `byod_compat.h`: MIT) | Copyright (C) 2026 Gonzi Audio; `muffToneCoefs` and `ParenRatWDF` follow BYOD (Chowdhury DSP, GPL-3.0) |
| `src/monolith/byod/*WDF.h`, `byod_more.h`: BYOD's circuit models (the RAT's clipping stage is `MouseDriveWDF.h`) | GPL-3.0 (`byod/LICENSE-GPL3`) | [BYOD](https://github.com/Chowdhury-DSP/BYOD) by Chowdhury DSP (Jatin Chowdhury), commit 1cf22b6; changes (include line, a `step()` method) marked in each file |
| `src/monolith/chowdsp_wdf/`: the wave digital filter library | BSD-3-Clause (`chowdsp_wdf/LICENSE`, also in `Content/LICENSES/`) | (c) 2022 Chowdhury-DSP, commit 43bcd29, unchanged |
| `framework/` (the SDK, not in this folder) | MIT | inMusic Brands, Inc. |

MIT, BSD-3-Clause and GPL-3.0-or-later material may be combined into a GPL-3.0-only work; the plugin built from it is GPL-3.0-only as a whole.

## What Plastic Rhythm changed

- `drum808.c` and `drum909.c`: three file-level variables that hold "the render in progress" (`d8_dry_r`, `d9_dry_r`,
  `d9_pl0` / `d9_pr0`) are declared `X0X_TLS`, which the plugin defines as `thread_local`, so that two plugin
  instances can render at the same time on two processor cores. Nothing else is changed: the output is the same as
  X0X's own sources compiled as C, sample for sample (`gonzi/tools/test_drum_engines.cpp`: 60 s of random hits and
  pot changes on both machines).
- The sources are compiled as C++ inside `namespace x0x`, in `PlasticRhythm.cpp`.
- New in `PlasticRhythm.cpp`, by Gonzi Audio: the eleven shared tracks and the choice of machine per track, the note maps,
  the 16-step sequencer and its eight patterns, accent row, ratchets and copy / paste, the clock that follows the
  MPC, the level trims between the two machines, the kick's rumble (it uses the engines' reverb send of the kick as
  its input), the resampling at host rates other than 44.1 kHz, the master level and soft limiter, the programs, the
  screen (`tools/make_skin.py`).
- Not taken from X0X: its reverb and delay sends and master stage (`fxbus`, `master`), its sequencer, pattern
  editor, probability and motion, the 303s (those are in Acid Rat), the break player and everything specific to the
  FM-1.

## The kit's pedal

The "Rodent" and "Orange" choices of Dist are Monolith's "Rodent" and "Orange Dist" models: the first runs BYOD's
wave-digital-filter model of the ProCo RAT's clipping stage (op-amp gain set by the Distortion pot, 1N914 diodes) and
the RAT's filter; the second is our own simplified hard-clipping distortion in the style of the Boss DS-1, with its
tone network. They are evocations, not measured copies. ProCo RAT is a trademark of Radial Engineering; Boss and DS-1
are trademarks of Roland Corporation; neither is affiliated with Plastic Rhythm.

## Trademarks

TR-808 and TR-909 are names of Roland Corporation, used only to say what the engines model.
