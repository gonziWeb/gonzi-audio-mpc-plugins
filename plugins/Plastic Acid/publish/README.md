# Publishing Plastic Acid

Files used to list Plastic Acid in community catalogues.

- `plastic-acid-1280x628.png`: the catalogue picture (1280 x 628, the SEQUENCE page as drawn by
  `tools/make_skin.py --preview`; a photo of the MPC's screen can replace it).
- `open-mpc-catalog-entry.json`: the entry for the Open MPC catalogue (`catalog/plugins/plastic-acid.json` in
  `open-mpc/mpc-vst-plugins`).

## Release assets (GitHub release on the public repository)

- `plastic-acid-<version>-mpc.zip`: for people: the plugin folder, `INSTALL.txt`, `README.md`, `LICENSE`,
  `LICENSING.md` and the source zip.
- `Plastic-Acid-<version>-mpc-sdk.zip`: for the Open MPC catalogue: only the folder
  `Gonzi Audio - VST - Plastic Acid/`.

## Steps

1. Publish a GitHub release (tag `plastic-acid-v<version>`) with the two zips.
2. Fork `open-mpc/mpc-vst-plugins`, add `catalog/plugins/plastic-acid.json`, open one pull request.
3. `tested.json` at the repository root names the device and firmware the release was tested on.
