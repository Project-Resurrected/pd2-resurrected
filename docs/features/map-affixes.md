# Map affixes (#1305, #2374)

Native maps roll PD2's map affixes in PD2's tier bands. Tables only: the rows are in `magicprefix.txt` and `magicsuffix.txt` (magic maps roll one prefix and one suffix at every item level; rows without `rare` 1 are theirs alone); the rare names are in `rareprefix.txt` and `raresuffix.txt`.

## What the rows carry

All 242 of PD2's map affix rows (118 prefixes, 124 suffixes) carry PD2's own mod codes, params, ranges and bands (`t1m`..`t4m`, with `t4m` etypes on the monster-group prefixes). Each keeps its PD2R row number (a save stores it), so `merge/ids-*.tsv` hold no new rows. The mods name PD2's `map-*` properties (`properties.txt`, appended in #2374), which set PD2's `map_*` stats under PD2R's stat ids (371-561); the native runtime reads them. `LargeMap` keeps its PD2R name (#1384).

Values PD2 gives as a row number are PD2R's:

- the nine monster-group prefixes (`map-glob-add-mon-*`) carry the PD2R monstats row number as min and max (Stygian 690, Lustful 902, Vampiric 1187, Bovine 391, Reanimated 698, Ghastly 1128, Souless 935, Shamanic 802, Rampant 1186);
- the six Splashing rows carry `proc_SplashDamage`'s skill id (430) as the param and the splash level as the max (1 or 2).

PD2's absorb properties point at another element's stat (fire at cold, and so on). The owner's decision (#1311, `docs/deviations.md`) keeps the colour names: each `map-mon-abs-*` property sets its own element's absorb stat. `map-mon-fireres` is not added: its stat `map_mon_fireresist` exists in no table.

## Unique maps

The eight PD2 unique maps are the `uniqueitems` rows named `Zhar the Mad Map` to `Na-Krul's Abyss Map`, with PD2's level, rarity and mods, on the items `m33`-`m40`. Warlord of Blood, Djinn's Domain and Na-Krul's Abyss are on PD2's own level types, which ship since #2370.

## Neutral rows

Teeming, Savage, Hastened, of the Swarm and of Embers (ids 9201-9205, Cartographer's) have `spawnable` 0 and keep their row. The rare names Labyrinth and Warren stay as they are. The Cartographer properties stay until #2377 removes them.

## Test

`tools/tests/test_map_affixes.py`: every map affix row names only real properties and map item types, the rolling set is 103 rows, the Splashing rows use PD2's `map-mon-splash` with the skill id, and the unique rows carry their `m` codes and PD2's mods.
