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

Downloads are on the [Releases](../../releases) page. Each release zip contains the plugin folder, the install
instructions, the manual and the complete source code.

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
```

The build fetches its compiler (zig) on first run. See each plugin's `DEVELOPING.md`.

## Licences

Each plugin has its own licence and credits (`plugins/<Name>/LICENSE`, `plugins/<Name>/LICENSING.md`). The SDK
parts are MIT, (c) inMusic Brands, Inc. "MPC" and "Akai Professional" are trademarks of inMusic Brands, Inc.; these
plugins are not made or endorsed by inMusic.
