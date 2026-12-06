# Plastic Acid: developer notes

How Plastic Acid is put together and built. The user manual is `README.md`, the history `CHANGELOG.md` (Plastic Acid
was developed as "Acid Rat"), the licences `LICENSING.md`.

## Source files

- `src/PlasticAcid.cpp`: parameters (their order is permanent: see the table in README.md), the step sequencer
  (eight patterns kept in the saved state, the 80 step parameters showing the current one, Write, the keys, the clock
  that follows the MPC or runs free), the factory patterns, RANDOM (TB-3PO), the pedals, the echo, the oscilloscope
  and the Q-Link relays, programs.
- `src/x0x/`: X0X's `bass303` engine (an Open303 port, GPL-3.0-only) and TB-3PO; Gonzi Audio's additions are marked
  "Acid Rat" in the code (the plugin's development name): the host's sample rate, the soft drive's flag, the
  extensions (blend, sub, noise, filter FM, envelopes) and the saturating ladder input and VCA ("Analog").
- `src/monolith/`: the Rodent and Orange pedals of Gonzi Audio's Monolith, with BYOD's circuit models and
  chowdsp_wdf.
- `tools/make_skin.py`: draws the whole screen (Pillow) and writes `skins/TUI.json` and `skins/Q-Links.json`. It runs
  the SDK's generator on `ui.json` first and edits its output.

## The screen's keys

RANDOM, CLEAR, SHIFT < >, COPY and PASTE are plain buttons bound to their parameter. The plugin remembers a press in
`parameterChanged` (the MPC One ignores `ResetOnGestureEnd/`), acts once, then sets the parameter back to 0 and tells
the host, so the key goes dark again. The screen only follows values the plugin changes itself when the plugin calls
`notifyHostParameterChanged`.

## Building and checking

```
python3 tools/build.py "plugins/Plastic Acid"
python3 "plugins/Plastic Acid/tools/make_skin.py" --preview /tmp/plastic-acid   # after a build; draws the pages
python3 tools/build.py "plugins/Plastic Acid"                                    # again: the build copies skins/
.sdk-tools/host_sim "plugins/Plastic Acid/build/native/plastic-acid.so" test --seconds 6
g++ -O2 -std=c++17 -Iframework gonzi/tools/test_plastic_acid.cpp -o .sdk-tools/test_plastic_acid -ldl
.sdk-tools/test_plastic_acid "plugins/Plastic Acid/build/native/plastic-acid.so"
g++ -O2 -std=c++17 -Iframework gonzi/tools/render_plastic_acid.cpp -o .sdk-tools/render_plastic_acid -ldl
.sdk-tools/render_plastic_acid "plugins/Plastic Acid/build/native/plastic-acid.so" listen.wav
python3 tools/package.py "plugins/Plastic Acid"
```

`render_plastic_acid` prints every program's level (pattern 1 in Song mode; they sit at about -24 dB RMS) and writes
the eight factory patterns, each with a program, then a Cutoff sweep down to 50 Hz. Both tools find parameters by
name.

Being GPL, the people's zip also carries the source: after `package.py`, add `plastic-acid-<version>-source.zip`
(`git archive` of `plugins/Plastic Acid`), `LICENSE` and `LICENSING.md` to it.
