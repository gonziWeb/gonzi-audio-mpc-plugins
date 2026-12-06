# Publishing Plastic Rhythm

Files used to list Plastic Rhythm in community catalogues.

- `plastic-rhythm-1280x628.png`: the catalogue picture (1280 x 628, the SEQUENCE page as drawn by
  `tools/make_skin.py --preview`; a photo of the MPC's screen can replace it).
- `open-mpc-catalog-entry.json`: the entry for the Open MPC catalogue (`catalog/plugins/plastic-rhythm.json` in
  `open-mpc/mpc-vst-plugins`).

## Release assets (GitHub release on the public repository)

- `plastic-rhythm-<version>-mpc.zip`: for people: the plugin folder, `INSTALL.txt`, `README.md`, `LICENSE`,
  `LICENSING.md` and the source zip.
- `Plastic-Rhythm-<version>-mpc-sdk.zip`: for the Open MPC catalogue: only the folder
  `Gonzi Audio - VST - Plastic Rhythm/`.

## Steps

1. Publish a GitHub release (tag `plastic-rhythm-v<version>`) with the two zips.
2. Fork `open-mpc/mpc-vst-plugins`, add `catalog/plugins/plastic-rhythm.json`, open one pull request.
3. `tested.json` at the repository root names the device and firmware the release was tested on.
