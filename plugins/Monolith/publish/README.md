# Publishing Monolith

Files used to list Monolith in community catalogues.

- `monolith-1280x628.png`: the catalogue picture (1280 x 628).
- `open-mpc-catalog-entry.json`: the entry for the Open MPC catalogue (`catalog/plugins/monolith.json` in
  `open-mpc/mpc-vst-plugins`). Replace `OWNER/REPO` and `BRANCH` with the public repository that holds the releases.

## Release assets (GitHub release on the public repository)

- `monolith-<version>-mpc.zip`: for people: the plugin folder, `INSTALL.txt`, `README.md` and the source zip.
- `Monolith-<version>-mpc-sdk.zip`: for the Open MPC catalogue: only the folder `Gonzi Audio - VST - Monolith/`.
  With an asset named this way and no `asset_pattern` in the entry, the catalogue converts it itself.

## Steps

1. Publish a GitHub release (tag `monolith-v<version>`) with the two zips.
2. Fork `open-mpc/mpc-vst-plugins`, add `catalog/plugins/monolith.json`, open one pull request.
3. Optional, for the "Verified Gen1" badge: a `tested.json` at the repository root naming the device and firmware
   the newest release was tested on (see the catalogue's README).
