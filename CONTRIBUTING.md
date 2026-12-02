# Contributing

These plugins are made by Gonzi Audio and Claude (Anthropic's AI), and they are far from finished. Help from anyone is
welcome, whatever you do.

## Report a problem

Open an issue and say:

- which MPC (MPC One, Live II, Force...) and which MPC OS version;
- which plugin and version (it is in the plugin's folder name and `version.xml`);
- what you did, what you expected, and what happened (a short recording helps for sound problems).

## Suggest an idea

Open an issue: a pedal or amp to model, a feature, a better screen layout, a preset. Say why you would use it.

## Change something

1. Fork the repository and build a plugin: `python3 tools/build.py plugins/<Name>` (see the main README).
2. Test it: `.sdk-tools/host_sim plugins/<Name>/build/native/<slug>.so test` must pass. Better still, try it on an MPC.
3. Send a pull request that explains what changes and how you tested it.

Rules that keep the plugins working for everyone:

- **Never change a parameter's id or order**, and append new parameters at the end: projects and presets depend on it.
- **Keep the audio code realtime-safe:** no memory allocation, locks, files or logging in `process()`.
- **Keep it light:** the MPC is a slow ARM computer.
- **Only open-source material:** say where any code, circuit or sound file comes from and its licence. No logos,
  brand names or artwork of other companies in names or skins.
- Each plugin keeps its own licence (Monolith: GPL-3.0-or-later). By contributing, you agree to share your change
  under it.

You can also fork a plugin and make your own version: the licence lets you, as long as you keep it open source and
credit where it comes from.
