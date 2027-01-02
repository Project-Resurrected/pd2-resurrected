# tools

`tools/` stays flat: the file name's prefix is its family. Each script has one line here, and each `.py` is named by a
test in `tools/tests/` or says why not (`No test:`). `tools/tests/test_layout.py` fails when a script is missing here.

## CI and gate

`hosted-table-diff` and `hosted-unit` are required on `next`. Both use GitHub-hosted runners, including for approved
external fork runs. The offline tools below support the hosted jobs and local checks. See [CI tiers](../docs/agents/ci-tiers.md)
for the fork trial, the `main` promotion and the remaining self-hosted release jobs.

- `check_plugin_repro.py`: fails when a built plugin DLL can differ between two builds of one commit (#2537).
- `entry_uses.py`: writes each plugin's `entry_uses.inc`, the signature entries every part, rule and slot can reach, from the built objects; the plugin build's CTest runs `--check` (#1080).
- `hosted_unit.py`: runs Python discovery for hosted Windows CI and rejects unexpected skips.
- `hosted_parity.py`: checks every pinned PD2 table exactly once and fails on unexplained differences.
- `hosted_portability.py`: runs the pinned portability scanner and uses a first-parent diff when the PR base has a verified push.
- `pd2_diff.py`: compares the committed tables to the PD2 baseline.
- `pd2_diff_reference.py`: compares committed tables against the offline PD2 parity fixture.
- `pd2_validate.py`: builds and validates the committed mod against the offline stock D2R fixture.
- `reference_data.py`: verifies and reads the compressed upstream reference metadata.
- `reference_projection_audit.py`: detects complete upstream tables recoverable from combined fixtures.
- `upstream_reference.py`: regenerates metadata from pinned source inputs or verifies it offline.

## Install

- `install.ps1`: installs the built plugins (and optionally a modkit build) into a D2R folder; the toolkit's
  `testing/install_target.py` decides what `-Game` is and where its backups go (#2523).
- `loot_filter_upgrade.ps1` backs up the previous filter and keeps player settings and profiles during installation.
- `mirror_base_bank.py`: copies the RotW tables into the Classic/LoD bank, `excel/base/` (#1853).
- `map_objects.py` translates negative object IDs in the packaged native maps (#3770, #4036, #4037).
- `model_lod_records.py`: the loader's saved model records for the mod's models (#2732).
- `prewarm_model_lod.py` reads the installed 2.5D model headers in parallel before launch (#3124).
- `loader140_cache.py`: generates `plugin/common/loader140_cache.inc`, the loader 1.4.0 image build cache (#2680). No test: run once per loader image; its output is committed.

## Multiplayer

- `guest_item_grid.py` reads item footprints and withdrawal eligibility for the guest Cube shortcut at CMake configure time.

- `lan_admission.py`: authenticates PD2R direct TCP/IP connections and forwards their byte streams.
- `lan_progress.py`: exchanges committed, unranked progress for the relay's selected character.
- `player_identity.py`: manages PD2R character UUIDs and verified save pairs.

## PD2 data: import, merge and tables

- `pd2_extract.py`: extracts the PD2 baseline's data files into git-ignored `pd2-data/` (ADR 0007).
- `pd2_import.py`: imports a PD2 version's raw data for the `pd2-import` branch (ADR 0007).
- `pd2_merge.py`: merges the extracted PD2 data by the committed rules in `merge/` (ADR 0007).
- `pd2_port.py`: the mod's choices for the toolkit's classic import.
- `pd2_table.py`: the toolkit's table reader for the tools, and the one place that finds the toolkit.
- `pd2_tables.py`: the tables with no id list, named in `merge/tables.json`. No test: runs inside `pd2_merge.py`.
- `pd2_items.py`: item tables with no id list, by `merge/item-tables.txt`.
- `pd2_levels.py`: the PD2-only areas' monster presets (#151).
- `native_map_rooms.py`: rooms a player can make per native map level, for the Monsters Remaining coverage check (#3504); writes plugin/common/native_map_rooms.h.
- `pd2_blank_tiles.py`: blank DT1 tiles and Dt1Mask bits for PD2 map DS1 tile keys no DT1 of the level type holds (#3083, #3087).
- `pd2_skilldesc.py`: maps PD2's skilldesc line functions onto D2R's (#73). No test: runs inside `pd2_tables.py` during the merge.
- `pd2_standins.py`: points unbuilt engine rules at the closest D2R function (`merge/standins.tsv`). No test: runs inside `pd2_merge.py`.
- `pd2_strings.py`: PD2's strings: the `merge/strings.json` rule and new string IDs.
- `pd2_animdata.py`: `animdata.d2`, the classic frame timing D2R's server still runs on.
- `pd2_sounds.py`: PD2's own sounds as FLAC and their `sounds.txt` rows (#206).

## PD2 HD looks

- `pd2_missiles_hd.py`: HD entries for the missiles PD2 adds.
- `pd2_monsters_hd.py`: HD entries for the monsters PD2 adds.
- `pd2_objects_hd.py`: HD entries for the objects PD2 adds.
- `pd2_overlays_hd.py`: HD entries for the overlays PD2 adds.
- `archangels_wake.py` builds the Archangel's Wake portal particles, its masks and both variant lists from the Angelic Portal's billboard builder. Add `--verify` to check the committed files without writing.
- `solar_eclipse.py` audits the retained Wake path in CASC and rebuilds the retired Angelic particles, masks and town variant list with pinned AssetKit. Pass `--game <stock-install>` and add `--verify` to check the stock source and generated bindings without writing. See [qualification and controls](../docs/research/cosmetics/portal-vfx-variant.md#angelic-portal-readiness-3330).
- `pd2_invaders_hd.py`: the seven Invader HD units in player-class art (#1215).
- `pd2_sequence_states_hd.py`: D2R state machines and body motion for PD2's sequence skills.

## PD2 art

- `pd2_art.py`: HD art from PD2's classic pictures, upscaled 4x with Real-ESRGAN (#205).
- `pd2_art_qa.py`: compares a map's legacy, stock 4x and remastered art from one camera and reports the HD remaster metrics (#2923).
- `pd2_art_coverage.py`: reads the 2.5D cache and reports, per layout, tiles remastered and on stock 4x and the remaster metrics (#2937).
- `pd2_art_gen.py`: map remaster guide planner, request cache and import of Codex-painted sheets (#2922).
- `pd2_art_register.py`: cuts a repainted guide sheet back to per-tile 4x map art, colour-locked and gated (#2921).
- `pd2_art_mxl.py`: MXL2012-D2R's floor and sprite colour corrections, vendored for pd2_art_register (#2921).
- `pd2_panels.py`: D2R panel art redrawn for the grids PD2 makes wider (#299).
- `pd2_skill_icons.py`: skill icon sheets from PD2's art.
- `pd2_skilltrees.py`: skill tree backgrounds redrawn to PD2's layout (#84).

## 2.5D maps

- `pd2_25d_stage.py`: stages one PD2 fixed preset as a 1x HD overlay (#2321).
- `pd2_25d_light.py`: classic light and tile coverage for the stage (#2324).
- `pd2_25d_upscale.py`: 4x tile atlases for a staged overlay (#2323).
- `pd2_25d_assemble.py`: builds a map's 4x atlases from cached cells by tile sha, no GPU (#3082).
- `pd2_25d_automap.py`: automap rows and checks for a staged preset (#2325).
- `pd2_25d_install.py`: builds the 2.5D floor and wall images (#2418).
- `link_maps.py`: links an install to 2.5D maps already built, no key and no build (#3054).
- `native_liquid_waterways.py` selects water in the Kurast, Fallen Gardens and Rathma layouts.
- `native_liquid_desert.py` selects canal and oasis water in Caldeum, Marketplace, Cistern, Aranoch and the Djinn ponds.
- `native_liquid_stony.py` selects river beds and mixed bridge tiles in Blood Moon and Skovos Stronghold.
- `native_liquid_mountain.py` selects the rivers in Descent, Daken-Shar and Hidden Waterways.
- `native_liquid_icecave.py` fits ice cave water around floes, shelves and planks in five layouts.
- `native_lava_maps.py`: applies native liquids to finished maps for `install.ps1` and, with `--require`, `release.yml` (#3644, #3646). Its docstring describes how to opt in with `native_liquid_<slug>.py`. Generated files stay in `PD2R_CACHE\native-lava` and out of Git.
- `native_liquid_blood.py` fits Travincal blood around bones and terraces in River of Blood and the Temple of the Triune moat.
- `native_liquid_sewers.py` fits moving water around masonry, algae and boats in the Sewers of Harrogath.
- `native_liquid_lava.py`: opts the three Phlegethon layouts into moving lava using `native_lava.py` and `native_lava_dress.py`.
- `native_lava.py`: one Phlegethon map's lava surface, rock bank and terrain, fitted to the painted lava, as a preset fragment.
- `native_liquid_demon_road.py` fits moving lava beneath the bridges in all four Demon Road layouts (#3647).
- `native_lava_dress.py`: D2R's own lava effects and lights for that map, within an entity budget, as a second fragment.
- `native_liquid_hellcaves.py` fits moving lava beneath the broken rock in Stygian Caverns and Stronghold of Acheron (#3651).
- `native_lava_overlay.py`: merges fragments into the map's preset, `model_lod_desc.bin` and model records; `size` measures the packed growth.
- `native_shore.py` matches installed floor variants to DS1 layers and traces water around opaque cutouts.
- `native_riverbed.py` identifies cobbles and pond edges in river tiles and their recoloured copies.
- `native_lava_common.py`: a 2.5D map's DS1 cells and what blocks walking on them, for the two builders.
- `native_liquid_poisoned_well.py` fits native sewer water to the two floor atlases of each Poisoned Well layout (#3648).
- `native_water.py` builds a water fragment without opting in any maps. In the map script run by `build(context)`, call
  `native_water.emit(name, blocks, wet, out, namespace="marsh")` and return the fresh fragment directory in the builder's list.
  Key `blocks` by `(x // 64, z // 64, floor_entity_y)`. Each value is a list of upward-facing `(n, 3, 2)` triangle arrays
  in absolute cell coordinates (x, z). Supply a 1024-square boolean `wet[z, x]` mask at four texels per cell.
  Override the Act III river with `preset`, `model`, `flow_suffix`, `transmission` and `foam`. The default `lift=0.015`
  places water at band y + 0.055. For other encodings supply `write_flow(wet, path)` and `direction` in radians.
  Pass `flow_suffix=None` to retain a constant-current donor's direction and skip the flow texture (`UseFlowTexture=0`).
  For Ice Cave water, use `preset="hd/env/preset/expansion/icecave/riverice01.json"`,
  `model=native_water.ICE_MODEL + "riverice01.model"` and `flow_suffix="/riverice01_flow.texture"`.
  The builder checks the four material maps before replacing the biome placeholder or empty texture list.
- `native_liquid_torajan_jungle.py` fits Act III river water to the painted banks in all three Torajan Jungle layouts (#3649).
- `check_clean_rebuild.py`: a clean rebuild of the 2.5D maps equals the cached installed tree, by sha256 (#2938).
- `pd2_25d_art.py`: puts stored per-tile repaint art on the 4x atlases between the upscale and the stage 4x (#2920).
- `moved_25d_keys.py`: pairs new 2.5D cache keys with the entries they already have, so a key edit builds nothing (#3629).
- `prune_25d_cache.py`: inventories the shared 2.5D cache and, with `--delete`, removes what nothing uses (#2506); `install.ps1` runs it
  in the background under 150 GB free. With the pinned toolkit as `--toolkit`, set `MODKIT_CASCLIB` (#3032).

## Art makers

- `ascendant_assets.py`: verifies the optional Ascendant assets and merges their model registrations.
- `make_inventory_lock.py`: the inventory padlock buttons from PD2's padlock (#1578).
- `make_unique_icons.py`: the uniques' HD inventory icons and their ground models (#3579).
- `throwing_potions.py`: the cold and lightning throwing potions' bottles, recoloured from D2R's gas potions (#4044). Test: `test_throwing_potions.py`.
- `genesis_footsteps.py` builds the Silver Smoke effect from the installed Chronicle graph and verifies its output before the Cosmetics previews render.
- `angelic_footsteps.py` builds the white-gold Angelic Footprints effect the same way.
- `angelic_wings.py` builds the white-gold Angelic Wings ribbons, which take their facing from the way the unit walks.
- `cosmetics_art.py`: renders the inventory Cosmetics tab art into `files/data` (animated previews of each option in `cosmetics.txt`, made with AssetKit like the stock Chronicle reward animations; the inset backdrop; the header tabs). It is derived from Blizzard art, so it is gitignored; `release.yml` runs it so the release package carries it, as with the 2.5D maps, and `install.ps1` runs it for every dev install. Finished art is kept once per set of inputs (game build, renderer, effect files, options) in `PD2R_CACHE\cosmetics`, so a matching install from any path only copies it; the 3 last used versions stay (#3499). Players never run it.
- `map_immunities.py`: writes each map item's immunity tooltip strings from the map monsters (#3122). Test: `test_map_immunities.py`.

## Release

- `prepare_release.py`: release preparation; never tags or publishes (#2108, #2447).
- `release_precheck.py`: refuses an `out/data` that still holds the retired converter's output (#965).
- `standalone_package.py`: packs a staged release into one MPQ v1 and the standalone manual 7z; fails near the 4 GiB limit (#3237).
- `alpha_stage.py`: stages the Alpha League profile (PD2RLeague) and its local manifest from a verified release; publishes nothing (#3473).
- `season_catalog.py`: Season Challenges fact-key registry and the season catalog validate, preview and pin workflow (#3506). Test: `test_season_catalog.py`.
- `season_challenges_layout.py`: writes or checks the Season Challenges panel layout and its pooled scroll rows (#3495). Test: `test_season_challenges_panel.py`.
