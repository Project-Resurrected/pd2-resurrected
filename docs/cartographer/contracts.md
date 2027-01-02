# Cartographer in PD2R: data base and contracts

> **Cartographer is retired (#2367, ADR 0008).** The mod ships no `cartographer.dll`; #2377 removed its data files
> (`d2rloader/cartographer/`), the `cartoboss:` superuniques, the `*map2` monsters, the `lvlmaze` rows and the map properties
> no row still names (seven stay until the map affixes are recoded, C4); the saved stats and item rows stay for saves. The encounter placements section is still in force.

What PD2R added on top of Cartographer, a pinned companion (0.1.2, #2197) until #2367. The generic parts (map item shape, one map per game, how to check a map catalogue in game) are Cartographer's: [d2r-tools `docs/cartographer`](https://github.com/Project-Resurrected/d2r-tools/tree/main/docs/cartographer) ([first-map](https://github.com/Project-Resurrected/d2r-tools/blob/main/docs/cartographer/first-map.md), [testing](https://github.com/Project-Resurrected/d2r-tools/blob/main/docs/cartographer/testing.md)). A change to anything below is a shared change: it needs a checkpoint.

## What PD2R ships

| Piece | Where | Value |
|---|---|---|
| Native map (removed, #2377) | `d2rloader/cartographer/maps.txt` | Twenty-five maps `m01`-`m25`, one per Cartographer tileset, level 85, each with a PD2 map boss from `bosses.txt` (21 entries); the names, bosses and tuning are in this file's history before #2864 |
| Settings (removed, #2377) | `.../cartographer.txt` | `EventChance 0` (PD2 events stay in `core-events`), `PlayerStats 1` |
| Level slots (removed, #2377) | `.../slots.txt` | Maze 138, MazeCrypt 139, MazeLava 140, MazeIce 141, Outdoor 142, OutdoorSnow 143, OutdoorSiege 144 (202-208 before #1231), MazeDurance 152, MazeArcane 153, OutdoorMesa 154, OutdoorDesert 155, OutdoorWilderness 156, OutdoorKurast 157, MazeDungeon 158, MazeJail 159, MazeLair 160, MazeKurastSewer 161, MazeBarracks 162, MazeHarem 163, MazeBasement 164, MazeSewer 165, MazeCatacombs 166, MazeTombs 167, MazeSpider 168, MazeTemple 169 (#1287, made by d2r-tools' `tools\install.ps1` on a copy of the tables; the arena levels 145-151 sit between) |
| Levels | `merge/ids-levels.tsv` | 138-144, 152-157 and 158-169 `Cartographer ...` (copies of PD2 area rows); lvlmaze rows for 138-141, 152, 153 and 158-169 in the committed `lvlmaze.txt` |
| Item type | `merge/ids-itemtypes.tsv` | `cmap` (id 245), parent `misc`; `t1m`/`t2m`/`t3m` are its children (#1304, `Equiv1 cmap`); the other PD2 `map` and `tNN` types are untouched |
| Item | the committed `misc.txt` | misc `m01` "Tunneling Depths Map": type `t1m`/`t2m`/`t3m` (its tier, children of `cmap`), `pSpell 16`, `belt 0`, `useable 1`, `spellicon -1`, `compactsave 0`, `spawnable 1`, `rarity 0` (`spawnable 0` would keep the item out of treasure class generation) |
| Stats | `merge/ids-itemstatcost.tsv` | `cartographer_map_level` 564, `cartographer_mon_life` .. `_speed` 565-571, `cartographer_map_density` 572, then the 64 catalogue stats `cartographer_mon_tohit` .. `cartographer_mon_phys_as_mag` 573-636 in d2r-tools' installer order (#1331; its installer refuses ids of 511 or more, so PD2R places them), then 13 mod stats 637-649 (#1309: `cartographer_map_drop_weapons`/`_armor`/`_crafting`/`_jewelry`, `cartographer_map_extra_doll` .. `_shriek`; one per Param, routed in `statroutes.txt`) (extended saves allow ids past 511, ADR 0003) |
| Properties | the committed `properties.txt` | Retired with Cartographer (#2377), except `map-level`, `mon-life`, `mon-damage`, `mon-fire-res`, `mon-speed`, `map-density` and `mon-mastery-mag`, which map affix rows still name until C4; `map-force-event-l`, `map-swing-cast`, `map-speed-all`, `map-mag-gold` and `item-quantity` stay on native stats |
| Affixes | `merge/ids-magic*.tsv`, `ids-rare*.tsv` | `cmap` only: Teeming, Savage, Hastened, of the Swarm, of Embers, rare Labyrinth / Warren; magic groups 9201-9205 |
| Acquisition pool | the committed `treasureclassex.txt` | `Act 1-5 (H) Good` slot `Item9` names `Map Tier 1` (PD2's; #1307). Horazon drops from PD2's `Map Tier 1`-`3` by the map's tier (#2362); the tierless `Cartographer Maps` pool is gone and PD2's row 121 `Act 1 Melee A` is back. |
| Catalyst marker | the committed `itemstatcost.txt`, stat `map_force_event` (id 553) | `Save Param Bits` and `Send Param Bits` 6. The marker rides **layer 1** (`MarkerLayer`, [event-link](../features/event-link.md)). Lane B ticket 10 adapts the recipe and owns the game proof that the layer survives a save. |

None of it reads PD2 map items, affixes or recipes. PD2's map rows, code and hooks are cut (#964): `pd2_cutmaps.py` (removed in #2517) deleted the map items, recipes, properties and drop entries, and core-events hooks neither item spell dispatcher, so Cartographer owns both. Kept ids: the retired levels 138-169 and stats 564-572, and the cut items' itemstatcost and itemtypes rows as inert numbers (ADR 0003). PD2's cut map and uber levels are not kept: #1231 deleted levels 138-201 (and their lvlprest rows and lvlwarp 85-89) outright, so the Cartographer levels moved from 202-215 to 138-151 (the owner's decision, 2026-11-16). `merge/ids-levels.tsv` and the other ids lists keep the PD2 names with id `-`.

## Frozen consumer contracts

- **Map icons**: the 60 owner-supplied icons are in `files/data/hd/global/ui/items/misc/pd2/cartoicon_<white|gold|red>_NN(.lowend).sprite` (white 01-20, gold 21-40, red 41-60; 98x98 HD, 49x49 lowend) and as legacy graphics `files/data/global/items/cartoicon_<colour>_NN.dc6` (28x28, units palette, as `cartoicon_white_01.dc6`). A map's misc `invfile` is `cartoicon_<colour>_NN`. A map's `items.json` asset is `pd2/cartoicon_<colour>_NN`, and it needs a copy of `hd/items/misc/pd2/cartoicon_white_01.json` under the same name for its ground model. Maps m01-m25 use 25 of them; the rest are for future maps. The 40 retained PD2 map-item icons (`icemap`, `invmap_*`, ...) were removed (#1587); Imperial Palace Map (unique jewel) uses `cartoicon_red_44`, the other map uniques the stock jewel icon.
- **Map item**: Cartographer's shape ([first-map](https://github.com/Project-Resurrected/d2r-tools/blob/main/docs/cartographer/first-map.md)); in PD2R misc type `t1m`/`t2m`/`t3m` (children of `cmap`). A map is a `maps.txt` row plus a misc row (clone `m01`).
- **Opening**: Harrogath, Hell, red portal; one map per game is Cartographer's rule.
- **Event link**: [event-link.md](../features/event-link.md) (#944). Metadata on layered stats only.
- **Reserved ids**: levels 138-169 retired and never reused ([level ids](../features/map-system.md#level-ids); never build uber arena replacements: vanilla mini-ubers and D2R Tristram arena with PD2 bosses); stats 564-649 taken, 650 up free (none reserved: the fights keep state in game counters); item type 245 taken; magic affix groups 9201-9205 taken.
- **Gapless `+` lines**: new ids run on after the current maximum in the `merge/ids-*.tsv` file, one lane at a time.

## Id and file rules

core-events sources live in `plugin/core-events/maps/` (map events and the Maps tab), `ubers/` (uber fights) and `generic/` (the cube part); `tools/tests/test_cartographer_base.py` checks the data base. Shared files (`merge/ids-*.tsv`, the committed `misc.txt`, `lvlmaze.txt`, `cartographer.txt`, the toolkit part registrar, this file) change one PR at a time.

- Appending new affix ids to `merge/ids-magic*.tsv` and `ids-rare*.tsv`: one PR at a time, always after the current maximum, so #948 and #949 cannot collide.
- Uber-key recipes and uber tiers: recipe and tier behavior is core-rules and `generic/`; the uber-only access, rewards and fights that use them are `ubers/`.
- Removing PD2 map stats must keep `map_force_event` (553): it is the Catalyst marker. The marker needs the func 24 property `map-force-event-l` (#953).
- Native event progress divides by PD2's room count of the level (`plugin/common/event_roll.h`, #4129), not the built level's own count (#956): most of a map's layout is void and never made.

## Known caveats

- `cmap` has `Equiv1 misc` (copied from Herb), so a `misc` type-based pick could roll a map. Not seen in any treasure class; lane A decides whether to cut the parent.
- Affix names are string keys in `item-nameaffixes.json`, added as `texts` and `ids` rows in `merge/strings.json` (a `string` op in a patch would replace the merged file, #996); a name without one reads "Missing string" on the tooltip.
- Slot level `LevelType` (138-144) is set by `set` ops on `levels` (`where: {"Id": ...}`): PD2's merge renumbers LevelType after the `+` lines, so a value in the `+` line is lost and `cartographer check` reports the wrong type.
- `cmap` gets `Magic=0 Rare=1 Normal=0` from the committed `itemtypes.txt` (no map rolls magic; #1304), and `t1m`/`t2m`/`t3m` are repointed to `cmap` with the same flags, and `m01` has `rarity 1`, `level 1`.
- Building the PD2 plugins works against the toolkit commit `toolkit.version` pins; #946 was built against an older toolkit, before the pin.
- `LevelEntry` on levels 138-144: the `+` lines set it empty, but the merged `levels.txt` keeps the template area's string (for example `EnteringCaveLevel1` on 138). Harmless; Cartographer's map names replace the entry text.

## Encounter placements (#947, frozen)

`plugin/common/placements.h` is the one place AI, server/client skills, stage travel, chests and re-entry read an encounter's level and coordinates from. A consumer never holds a level number or a coordinate of its own. Data: one file per encounter in `plugin/placements/` (globbed into both `core-events` and `core-rules`; no edit to CMake or any list). The `placements` part (order 55, lane S) logs the counts and the status command shows lookups that found nothing.

Interface (frozen; a change is a checkpoint): `Binding {encounter, level, target, Source, uber, noWaypoint}`, `Place {encounter, id, x, y, w, h, arg}` (w = h = 0 a point, else the region [x, x+w) x [y, y+h); `arg` a monstats class for a boss spot), `Reg`, `LevelOf(encounter)`, `BindingAt(level)`, `IsUberLevel`, `NoWaypointLevel`, `Find`, `Need`, `SpotOf`. `level` is what consumers read now; `target` the frozen destination. A private author flips `level` to `target` in the same PR that ships the area, and edits the places to the new geometry.

Consumers adapted once (all read the registry): Dclone AI (`dclone_ai.cpp`: centre, souls square), Lucion AI (centre, adds square), Lucion death (`lucion.cpp`: arena and Temple levels, Temple portal), Rathma stages and AI (`rathma.cpp` builds its stage table from `rathma1`-`rathma3`; `rathma_ai.cpp` drops its duplicate spot table), uber entry and re-entry (`uber_entry.cpp`: uber and no-waypoint levels, Tristram level, fountain, grey portals), Void/Tomb event (`map_events.cpp`: Bitter Depths level), the Rathma retreat portal levels (`rathma_ai.cpp`), whose former users `map_bosses.cpp` and `map_stats.cpp` are cut (#964). Chests (`lucion_chests.cpp`) hold no level or coordinate (the object is in the area's DS1); a chest placement goes in the Temple's file as `chest*` places. Skills: the core-rules fight skills (UberDiabSummon/Run, RathmaSummon, the Lucion kit) are built with their fights (#958-#962) and read `placements.h` too; none exists yet.

Reserved levels (appended in `merge/ids-levels.tsv`, so no later PR appends there; an author sets the real fields with `set` ops in its own patch). Before #1231 these were 209-215 (the "Replaces" column is the PD2 level each took the place of, not a number to keep):

| Level | Encounter (binding) | Lane / ticket | Replaces |
|---|---|---|---|
| 145 | `dclone` | D #958 | 138 (the fallback when PD2's DS1 is missing, else the key opens PD2's fortress 170, #2369; built: Cartographer's 1x1 Wilderness (Swamp) arena from `arenas.txt`, #958; its spots are `arenaspots.txt` rows read through `cartographer.arena.v1`, `plugin/core-events/arena_spots.cpp`, not `plugin/placements/`) |
| 146, 147, 148 | `rathma1`, `rathma2`, `rathma3` | D #961 | retired: Rathma is PD2's own levels 224-226 with PD2's DS1s (#2369); the ids stay retired |
| 149 | `lucion` | D #962 | retired: Lucion is PD2's own level 227 with PD2's DS1 (#2369); 149 stays retired |
| 150 | `temple` | D #962 | retired: the Temple is PD2's own level 228 with PD2's DS1, its chests and altar not placed yet ([#2456](https://github.com/Project-Resurrected/pd2-resurrected/issues/2456)); 150 stays retired |
| 151 | `bitterdepths` | C #960 | retired: Bitter Depths is PD2's own level 220 with PD2's DS1 (#2369); 151 stays retired |

No bridge is justified (Horazon's #959 needs a second Cartographer map, which a fixed D2R level cannot be: d2r-tools#485). Frozen without a replacement arena: `miniuber1-3` = D2R levels 133-135 (vanilla, `miniubers.cpp`, bindings only), and `tristram` = D2R's Uber Tristram arena 136 with PD2's bosses (`Source::D2RTristram`, target 136; Tristram is now level 136 with no places (#957)). `harrogath` (109) holds the Blood Fountain and the three grey re-entry portals.

The placement files need no generated output: nothing in `plugin/` reads `generated/`, `out/` or any DT1/DS1/converter product, and `tools/tests/test_placements.py` checks the files against `merge/ids-levels.tsv` and every consumer lookup.

Skipped by the owner: building a representative native static uber area (acceptance criterion 1). The registry is proven on the retained fights instead; the first new arena (#958) is the proof of native static authoring.
