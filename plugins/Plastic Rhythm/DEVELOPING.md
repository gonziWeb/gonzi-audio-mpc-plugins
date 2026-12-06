# Plastic Rhythm: developer notes

How Plastic Rhythm is put together and built. The user manual is `README.md`, the history `CHANGELOG.md`, the
licences `LICENSING.md`.

## Source files

- `src/PlasticRhythm.cpp`: parameters (their order is permanent: see the table in README.md), the eleven tracks and
  the choice of machine, the note maps, the sequencer (patterns, ACC row, ratchets, copy / paste, the clock that
  follows the MPC), the kick's rumble, the pedal, levels, programs, saved state ("PRH1").
- `src/x0x/`: X0X's 808 and 909 engines (GPL-3.0-only), as they are except three variables made `thread_local`.
- `src/monolith/`: the drive pedals of Gonzi Audio's Monolith (Rodent, Orange) with BYOD's circuit models and
  chowdsp_wdf.
- `tools/make_skin.py`: draws the whole screen (Pillow) and writes `skins/TUI.json` and `skins/Q-Links.json`. It runs
  the SDK's generator on `ui.json` first and edits its output; never write `Q-Links.json` from scratch (the MPC ignores
  a map without its "Program Mode Q-Links" part).

## Building and checking

```
python3 tools/build.py "plugins/Plastic Rhythm"
python3 "plugins/Plastic Rhythm/tools/make_skin.py" --preview /tmp/plastic-rhythm   # after a build; draws the pages
python3 tools/build.py "plugins/Plastic Rhythm"                                      # again: the build copies skins/
.sdk-tools/host_sim "plugins/Plastic Rhythm/build/native/plastic-rhythm.so" test --seconds 6
g++ -O2 -std=c++17 -Iframework gonzi/tools/test_plastic_rhythm.cpp -o .sdk-tools/test_plastic_rhythm -ldl
.sdk-tools/test_plastic_rhythm "plugins/Plastic Rhythm/build/native/plastic-rhythm.so"
g++ -O2 -std=c++17 -Iframework gonzi/tools/render_seq.cpp -o .sdk-tools/render_seq -ldl
.sdk-tools/render_seq "plugins/Plastic Rhythm/build/native/plastic-rhythm.so" demo.wav 126 2 1/66=0.5 9/66=0.5
python3 tools/package.py "plugins/Plastic Rhythm"
```

`render_seq` arguments: output, bpm, bars per section, then sections `program/param=normalised/...` (66 = Seq; 0.5
= Song). The screen's ratchet keys are "taps": the plugin counts every change of one (see the comments in the code);
keep that in mind when automating or testing them.
