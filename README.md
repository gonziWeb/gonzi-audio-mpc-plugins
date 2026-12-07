# Gonzi Audio plugins for Akai MPC

Open-source instrument and effect plugins for **Akai MPC standalone**, by Gonzi Audio. They are built with inMusic's
official [MPC Plugin SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk) and install the official way:
copy a folder into `VST2 Plugins`. No root access and no firmware change.

## Who made this

Everything here is made by **two of us: Gonzi Audio and Claude**, Anthropic's AI. Gonzi Audio had the ideas, chose
the sounds, tested on a real MPC One and drew the miniatures; Claude wrote the code, the models and the skins from
what Gonzi Audio asked for and heard.

**It is a work in progress.** These plugins were made quickly and tested on one MPC: there are surely things that do
not work well, and plenty to improve and to add. **Anyone can improve them.** Report a bug, suggest an idea, or
change the code and share it: everything is open source. See [CONTRIBUTING.md](CONTRIBUTING.md).

## Plugins

| Plugin | Kind | What it is | Licence | Docs |
|---|---|---|---|---|
| **Monolith** | effect | Guitar and bass multi-effect: 8 blocks, 103 models (10 circuit simulations), NAM captures, IRs, tuner | GPL-3.0-or-later | [manual](plugins/Monolith/README.md) |
| **Plastic Acid** | instrument | Acid bass line synth: its own 16-step sequencer on screen (8 patterns, note / tie / rest, accent, slide, RANDOM), Open303 engine, circuit-modelled pedals, oscilloscope | GPL-3.0-only | [manual](plugins/Plastic%20Acid/README.md) |
| **Plastic Rhythm** | instrument | 808 + 909 drum machine: circuit-modelled engines, the whole 16-step grid on screen, step edit, ratchets, distortion pedal, techno kick rumble | GPL-3.0-only | [manual](plugins/Plastic%20Rhythm/README.md) |

Downloads are on the [Releases](../../releases) page. Each release zip contains the plugin folder, the install
instructions, the manual and the complete source code.

## Thanks: the open-source work these plugins stand on

We did not start from nothing. Our plugins use code and sounds from these projects, with thanks to their authors:

- **[Open303](https://sourceforge.net/projects/open303/)** by **Robin Schmidt** (rs-met), MIT: the 303 synthesis model
  (oscillators, the diode-ladder "TeeBeeFilter" with coefficients by mystran and kunn, envelopes, accent, slide) inside
  Plastic Acid's bass engine.
- **[X0X](https://github.com/charlesvestal/fm1-x0x)** by **Charles Vestal** and contributors, GPL-3.0: Plastic Acid's
  bass engine and line generator (from schwung-303 and schwung-tb3po, after the Phazerville Hemisphere Suite's TB_3PO
  by djphazer and contributors), and the 808 and 909 engines of Plastic Rhythm, ported from **[8W8](https://github.com/athousanddetails/schwung-8W8)** (athousanddetails
  and Gustavo Lima) and **[9W9](https://github.com/athousanddetails/schwung-9W9)** (athousanddetails), itself after
  **[ER-99](https://github.com/matthewcieplak/er-99)** by **Matthew Cieplak** (also the 909's cymbal recordings); with
  speed-ups after [Optimist](https://github.com/w0ts/optimist) (henri / hdavid). The 808 models follow the papers of
  Kurt James Werner, Jonathan S. Abel and Julius O. Smith.

- **[BYOD](https://github.com/Chowdhury-DSP/BYOD)** by **Chowdhury DSP** (Jatin Chowdhury), GPL-3.0: the circuit
  simulations of the Tube Screamer, RAT, Distortion+, ZenDrive, Big Muff, Klon Centaur and King of Tone, the Tube
  Screamer tone circuit and the Big Muff tone stack. Our Parentheses Fuzz model is built on BYOD's RAT circuit.
- **[chowdsp_wdf](https://github.com/Chowdhury-DSP/chowdsp_wdf)** by **Chowdhury DSP**, BSD-3-Clause: the wave digital
  filter library those simulations run on.
- **[Guitarix](https://github.com/brummer10/guitarix)** (Hermann Meyer, James Warden, Andreas Degert, Pete Shorthose and
  contributors), GPL-2.0-or-later: the 12AX7 tube model (method and constants, after Norman Koren's triode model) behind
  Monolith's amps, and the **BestPlugins Mega Pack 2** cabinet impulse responses by **David Fau Casquel** that come with
  the plugin.
- **[Neural Amp Modeler Core](https://github.com/sdatkinson/NeuralAmpModelerCore)** by **Steven Atkinson**, MIT: the
  engine that plays NAM captures.
- **[Eigen](https://eigen.tuxfamily.org)** (MPL-2.0) and **[JSON for Modern C++](https://github.com/nlohmann/json)** by
  Niels Lohmann (MIT), used by NAM Core.
- **[MPC Plugin SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk)** by inMusic, MIT: the framework and
  build tools.
- The pixel fonts **Silkscreen** and **Pixelify Sans** (SIL OFL 1.1), used to draw the skin.

Monolith's bundled impulse responses: the three `Gonzi *.wav` files are our own IRs (synthetic, no recording, MIT).
The twenty `BP *.wav` files are the BestPlugins Mega Pack 2 credited above (GPL-2.0-or-later), not ours. Details in
[Monolith's manual](plugins/Monolith/README.md).

Plastic Acid's and Plastic Rhythm's pedals reuse Monolith's BYOD-based RAT circuit. The full lists, with the exact
files, versions and licences, are in [plugins/Monolith/LICENSING.md](plugins/Monolith/LICENSING.md),
[plugins/Plastic Acid/LICENSING.md](plugins/Plastic%20Acid/LICENSING.md) and
[plugins/Plastic Rhythm/LICENSING.md](plugins/Plastic%20Rhythm/LICENSING.md). None of these projects made or endorse
our plugins.

## Installing a plugin

1. You need an MPC standalone on **MPC OS 3.10.1 or later**, with *Preferences → Enhancements (Beta) → Enable
   Enhancements and External Plugin Support* switched on.
2. Unzip the release and copy the folder `Gonzi Audio - VST - <Name>` into a folder named `VST2 Plugins` at the root
   of a drive the MPC uses.
3. Restart the MPC and load the plugin from the plugin list (manufacturer **Gonzi Audio**).

## Building from source

This repository carries the parts of the MPC Plugin SDK needed to build (`framework/`, `tools/`, `schemas/`,
`ui-kit/`, MIT licence in `LICENSE-MPC-SDK`).

```
python3 tools/build.py plugins/Monolith
.sdk-tools/host_sim plugins/Monolith/build/native/monolith.so test --wav plugins/Monolith/build/test.wav
python3 tools/package.py plugins/Monolith

python3 tools/build.py "plugins/Plastic Rhythm"
python3 tools/build.py "plugins/Plastic Acid"
```

The build fetches its compiler (zig) on first run. See each plugin's `DEVELOPING.md`.

## Licences

Each plugin has its own licence and credits (`plugins/<Name>/LICENSE`, `plugins/<Name>/LICENSING.md`). The SDK
parts are MIT, (c) inMusic Brands, Inc. "MPC" and "Akai Professional" are trademarks of inMusic Brands, Inc.; these
plugins are not made or endorsed by inMusic. TR-808, TR-909 and TB-303 are names of Roland Corporation, used only to say
what Plastic Rhythm's and Plastic Acid's engines model; Roland does not make or endorse them.
