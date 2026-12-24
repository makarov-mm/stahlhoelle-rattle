# Stahlhölle distribution notes

The [MIT licence](../LICENSE) covers the project code. Imported works retain their own terms. The [notices](../assets/NOTICES.txt) ship with the game. Keep them and all four upstream licence and credit files in the assets directory.

## What goes into the build

| Material | Origin and evidence |
| --- | --- |
| Code | Project MIT notice, including the Promzona contact solver and the shader adaptations named in the notices. |
| Rattle worker | `stahl_plan` consists of the project code in [rattle/](../rattle/) and parts of the [Rattle](https://github.com/anthropics/rattle) library, distributed under the Apache License 2.0. Rattle's licence and notices ship beside it. |
| Vorbis decoder | [stb_vorbis.c](../third_party/stb_vorbis.c), distributed under its MIT option. |
| 6 PNG panels | [LibreQuake](https://github.com/lavenderdotpet/LibreQuake), BSD 3-Clause. |
| JPEG decoder | [stb_image.h](../third_party/stb_image.h), distributed under its MIT option. It reads the skins of the characters. |
| 22 SMD3 characters | [tools/forge](../tools/forge/) builds the player, the enemies, the bosses and the capsule specimens from code: it meshes signed distance fields, unwraps and bakes them, and computes the poses. No scans, photographs or third-party models go in. The tool bundles [xatlas](../tools/forge/third_party/xatlas-LICENSE.txt), parts of [meshoptimizer](../tools/forge/third_party/meshoptimizer-LICENSE.md) and stb_image_write, all under MIT terms. None of them ships with the game. |
| 38 SMD2 models | An offline Blender generator ([build_weapons_and_items.py](../tools/build_weapons_and_items.py)) sculpts and bakes the weapons, pickups, projectiles and props. |
| 111 recorded effects | LibreQuake, BSD 3-Clause. The original metadata identifies at least 24 Freedoom contributions and 5 Blasphemer contributions. Both projects' notices and credits are included. |
| 9 synthesized breach & mutant effects | [breach_audio.py](../tools/breach_audio.py) synthesizes the containment glass shatter, fluid gush and lab-grown mutant voices offline from oscillators and filtered noise. |
| Model palette | [Palette generator](../tools/palette.py) with authored RGB stops. The 256 entries preserve skin indices and the 32 emissive slots. |
| 10 music tracks | LibreQuake recordings restored from this repository at `4a15c62`. The Ogg tags credit MarkieMusic, Immorpher and Futuretime23 / Ivo Malfa. Verify the terms for each recording before distribution. |
| 13 scenery loops | The [scenery generator](../tools/scenery.py) synthesizes the loops offline from oscillators and noise. |
| 21 SMDL scenery models | Offline Blender generators ([build_lab_bays.py](../tools/build_lab_bays.py), [build_dioramas_early.py](../tools/build_dioramas_early.py), [build_dioramas_late.py](../tools/build_dioramas_late.py)) sculpt and bake the laboratory and entrance diorama models. The capsule specimens are SMD3 characters under the same file extension. |

The [inventory](asset-sources.csv) records a SHA-256 digest for every distributed asset. For rows marked `project snapshot`, the source path, blob and revision refer to this repository. For an upstream row, use the LibreQuake repository at the commit in `Ref` and the path in `Source`. The Git blob ID is in `SourceBlob`. The two snapshots are [b8a85ba](https://github.com/lavenderdotpet/LibreQuake/tree/b8a85baa94629a5acf5f1b81aa61a1eb3f39812f) and [5266d1b](https://github.com/lavenderdotpet/LibreQuake/tree/5266d1b26302047f4c4c0f9a65150e21c8b5c416). The entries marked `exact` or `exact older` match the source bytes. Of the 111 effects, 29 match exactly and 82 marked `PCM` have identical samples, rate, channels and bit depth in a different WAV container.

See the upstream [licence summary](https://github.com/lavenderdotpet/LibreQuake/blob/b8a85baa94629a5acf5f1b81aa61a1eb3f39812f/docs/README-IMPORTANT-LICENCE-INFO), [BSD terms](../assets/LibreQuake-COPYING.txt), [LibreQuake](../assets/LibreQuake-CREDITS.txt), [Freedoom](../assets/Freedoom-CREDITS.txt) and [Blasphemer](../assets/Blasphemer-CREDITS.txt) credits. The credit lists cover the upstream projects as a whole. Do not imply endorsement. The package excludes QuakeC, progs.dat, pop.lmp, PAK archives and the upstream palette. A match establishes the immediate source. Independent ownership of every underlying contribution has not been verified.

## Reproducibility

The game runs without Python. To regenerate local media, install NumPy and SoundFile in a development environment. The reference render used Python 3.12, NumPy 2.3.5, SoundFile 0.14.0 and libsndfile 1.2.2.

```sh
python tools/palette.py
python tools/scenery.py obj/audio/scenery
```

The palette command writes the tracked table. The scenery command renders to a staging folder. The optional [score generator](../tools/score.py) produces an alternative soundtrack and is not used in the build. Review changed sources, permissions, credits and digests before updating the inventory. See the [release check](../README.md#release-check).

## Release checklist

- **Windows** — start with a clean Release build. Use the packaging tool to avoid including development tools, stale executables, SDK files, screenshots or a local profile. Check runtime prerequisites on a clean Windows machine.
- **Worker** — [build.sh](../rattle/build.sh) puts the licence and the notices of the Rattle checkout beside `stahl_plan`. The notices name folders in Rattle's library with the licences of other projects. Before distribution, check which of them apply. Players need WSL 2 with Ubuntu-24.04.
- **Name and store materials** — the preliminary public search found no clear exact game-title match. Check earlier titles and similar marks in each intended market, including Stahlhölle, Stahlhoelle, Stahlholle and spaced variants. See [DPMA and TMview](https://www.dpma.de/recherchieren/schutzrechte-recherchieren/marken-recherchieren) and [USPTO](https://www.uspto.gov/trademarks/search/comprehensive-clearance-search-similar-trademarks). There is no formal trademark clearance. Review the logo, screenshots, store copy, trailer and any separate soundtrack release independently.
- **Steam** — confirm the [distribution rights](https://partner.steamgames.com/doc/gettingstarted/onboarding) for the final depot. Complete the [Content Survey](https://partner.steamgames.com/doc/gettingstarted/contentsurvey) for violence, dismemberment, horror and AI-assisted content. Check [age ratings for Germany](https://partner.steamgames.com/doc/gettingstarted/contentsurvey/germany). The following draft covers the reviewed work. Update it if additional content is added.

> AI tools assisted development of the environmental scenes, animated effects, model colour palette, the code that sculpts and animates the character models and the code used to synthesize ambient sound effects. Ambient loops are rendered before release. The game uses procedural animation and rendering at runtime without a generative AI model.
