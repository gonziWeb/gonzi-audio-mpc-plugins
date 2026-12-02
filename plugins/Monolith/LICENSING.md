# Monolith: licences

Since 1.3.0, Monolith as a whole is free software under the **GNU General Public License, version 3**
(`GPL-3.0`, full text in `LICENSE` and in `Content/Licences/GPL-3.0.txt`), because it now includes circuit
models from BYOD (GPL-3.0) and impulse responses from Guitarix (GPL-2.0-or-later). You may use, study, change
and share it. If you give someone the plugin, give them its complete source under the same licence too: the
source zip that comes inside each release zip, or this folder. Versions up to 1.2.0 were MIT and stay so.

| Part | Where | Licence |
|---|---|---|
| Monolith's own code (plugin, model engines, tools, synthetic IRs) | `src/Monolith.cpp`, `src/fx_*.h` (except `fx_pedals.h` and `fx_amp.h`, GPL-3.0-or-later since 1.6, see below), `src/rig_dsp.h`, `src/nam_bridge.h`, `src/nam_engine.cpp`, `src/byod/byod_compat.h`, `tools/`, `Content/IR/Gonzi *.wav` | MIT, (c) 2026 Gonzi Audio (combined into the GPL-3.0 whole) |
| BYOD circuit models: Tube Screamer, RAT (MouseDrive), MXR Distortion+, ZenDrive clipping stages | `src/byod/*WDF.h` (from github.com/Chowdhury-DSP/BYOD, `src/processors/drive`, commit 1cf22b6) | GPL-3.0, (c) Chowdhury DSP (Jatin Chowdhury). Changes: the include line and a `step()` method, marked in each file |
| Brackets (Parentheses Fuzz) | `src/fx_paren.h`: our octave and boost models; `ParenRatWDF` is a copy of BYOD's MouseDrive WDF with our clipping-switch root | GPL-3.0-or-later; the copied part (c) Chowdhury DSP, GPL-3.0 |
| BYOD circuit models: Big Muff Pi clipping stages, Klon Centaur gain stage, King of Tone overdrive (1.4) | `src/byod/byod_more.h` (same BYOD commit; `big_muff/`, `centaur/`, `king_of_tone/`) | GPL-3.0, (c) Chowdhury DSP. Changes listed at the top of the file (JUCE / chowdsp_utils pieces replaced, one sample at a time, 2 Newton iterations) |
| BYOD Tube Screamer tone circuit (1.6) | `src/byod/TubeScreamerToneWDF.h` (same BYOD commit, `tone/tube_screamer_tone/`) and the Big Muff tone-stack equations in `src/fx_pedals.h` (`muffToneCoefs`, from `tone/BigMuffTone`) | GPL-3.0, (c) Chowdhury DSP. Changes: the include line |
| 12AX7 transfer curve method and constants (1.6) | `src/fx_amp.h` (`Tube12AX7`), rewritten in C++ from Guitarix `tools/tube_transfer.py` (Koren's triode model, 12AX7 constants, grid current) | GPL-2.0-or-later, (c) Hermann Meyer, James Warden, Andreas Degert, Pete Shorthose |
| chowdsp_wdf (wave digital filter library) | `src/chowdsp_wdf/` (unchanged, commit 43bcd29) | BSD-3-Clause, (c) 2022 Chowdhury-DSP; `Content/Licences/chowdsp_wdf-BSD3.txt` |
| BestPlugins Mega Pack 2 cabinet IRs | `Content/IR/Pack BestPlugins/` (from Guitarix, `trunk/IR/BestPlugins_Amps`; renamed, otherwise unchanged; `CREDITS.txt` there gives the original names) | GPL-2.0-or-later, (c) 2013 David Fau Casquel |
| Neural Amp Modeler Core | `src/NAM/` (unchanged, commit d3189ed, 2026-11-10) | MIT, (c) 2023 Steven Atkinson |
| Eigen | `src/Eigen/`, `src/unsupported/Eigen/FFT` (unchanged, commit bc3b398) | MPL-2.0 (some files BSD / Apache-2.0, see the headers) |
| JSON for Modern C++ | `src/json.hpp` | MIT, (c) 2013-2025 Niels Lohmann; `Content/Licences/nlohmann-json-MIT.txt` |
| Example capture | `Content/NAM/Example A2.nam` (`example_models/A2.nam` of NAM Core) | MIT, with NAM Core |
| MPC Plugin SDK framework | compiled in; `framework/` in the source zip | MIT, (c) 2026 inMusic Brands, Inc.; `Content/Licences/MPC-Plugin-SDK-MIT.txt` |
| Model miniatures (1.10.1) | `tools/thumbs/*.png`, drawn into `skins/` | hand-drawn by Gonzi Audio (Sunn T and Citrus Squeeze redrawn by Claude), GPL-3.0 with the rest |
| Pixel fonts Silkscreen and Pixelify Sans (used only to draw the skin's images; no font file is in the plugin) | `tools/fonts/` | SIL OFL 1.1, (c) 2001 The Silkscreen Project Authors, (c) 2021 The Pixelify Sans Project Authors; `tools/fonts/OFL-*.txt` |

MIT, BSD-3-Clause, MPL-2.0 and GPL-2.0-or-later material may be combined into a GPL-3.0 work. Eigen is used
as unmodified headers; its source is here and at https://gitlab.com/libeigen/eigen. The licence texts travel
with the plugin in `Content/Licences/` and next to the IR pack.

The model names are our own (1.11 renamed the ones that were other companies' product names). The manual names
the gear each model is in the spirit of only to describe it; those names are trademarks of their owners.

Monolith is not made or endorsed by Chowdhury DSP, the Guitarix team, BestPlugins, Akai / inMusic, or by the
makers of the pedals and amplifiers its models and IRs are named after or were captured from.

Captures and impulse responses that users add are theirs: each TONE3000 capture and each IR pack has its own
licence.
