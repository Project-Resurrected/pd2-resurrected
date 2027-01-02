# PD2's map system in the port

How the port rebuilds PD2's map system, decided in [#152](https://github.com/synpoox/pd2-resurrected/issues/152)
(map [#143](https://github.com/synpoox/pd2-resurrected/issues/143)). What PD2's system does is in the
[inventory](../research/maps/pd2-map-system.md)
([#144](https://github.com/synpoox/pd2-resurrected/issues/144)). How D2R Reimagined built its own is in their
[study](../research/maps/reimagined-map-system.md)
([#145](https://github.com/synpoox/pd2-resurrected/issues/145)). Terms (map item, map tier, map area, map stat, map event, invader) are in [GLOSSARY.md](../../GLOSSARY.md). The
work items are placed on [roadmap.md](../roadmap.md) by [#210](https://github.com/synpoox/pd2-resurrected/issues/210); MS6 was folded into [IR6](https://github.com/synpoox/pd2-resurrected/issues/241) there.

## Native object presets

The source layouts retain PD2's signed object IDs. After the HD build, installs and releases run
[`map_objects.py`](../../tools/map_objects.py) on the packaged DS1s. A negative type-2 ID indexes the
classic flat table at `150 * headerAct + id` (zero-based act). D2R needs a nonnegative index in the
same act. A type-2 ID of 150 and up is the `objects.txt` row `ID - 150` in any act; of those, only Bitter
Depths' 20 vault chests are translated (773, `LucionChest` 623,
[#4191](https://github.com/Project-Resurrected/pd2-resurrected/issues/4191)). The appended PD2R rows in
`objpreset.txt` are destinations only.

Across 62 layouts this restores 392 usable objects, 10,109 scenery placements and 158 teleport markers.
The HD fog wash reads only the original positive fog IDs. The 3,155 negative fog placements get D2R's
native particles in HD and classic fog in legacy. The Outer Void effects and Triune chests remain
plugin-owned. Gold proxies and PD2's event placeholders stay out, and so does `ControlObject`, which
D2R's DS1 reader refuses.

A waypoint placement is also an entry marker. In a level with `Position` 0, D2R (`0x3da650`) puts arriving players in
the waypoint's room, else in a room with a warp. Djinn's Domain (215) has only a negative-id waypoint
([#4054](https://github.com/Project-Resurrected/pd2-resurrected/issues/4054)). `SkeletonSpawnHell` and its second row
are the burning skeletons of the lava, no spawner; `PlaceArcaneThingamajig` becomes one of the Arcane Sanctuary's floor
runes.

PD2's Teleport 3 levels 189, 194 and 212 keep D2R mode 1. In the shared teleport core, the closest marker
of each type in the rooms near the caster and adjusted target can trigger a path and landing check.
PD2 slots 137-139 map to PD2R objects 631-633. An X or Y marker tests crossing its coordinate within 24
subtiles on the other axis. An XY marker within 24 tests either axis. A crossing refuses the cast if
the path or the 3x3 landing area collides under mask `0x80d`. The boss gates are separate objects.

## The design now (#1303)

[#942](https://github.com/synpoox/pd2-resurrected/issues/942) (merged in [#1058](https://github.com/synpoox/pd2-resurrected/pull/1058)) cut PD2's map items, map stats, tiers and the generated PD2-only map areas: maps are native Cartographer maps (`m01`-`m25`), and `core-events` keeps the map events and uber fights ([ADR 0006](../adr/0006-cartographer-and-core-events.md), the migration plan, in git history). The owner reversed part of that cut on 2026-11-17 ([#1303](https://github.com/synpoox/pd2-resurrected/issues/1303)): the Cartographer maps get PD2's map progression back, with table edits wherever tables can express it. The sections below `## Scope` describe the older PD2-parity plan; read them for what PD2 does, not for what the port builds.

### Tiers ([#1304](https://github.com/synpoox/pd2-resurrected/issues/1304))

- Every map has one tier, like PD2: T1 opens at area level 87, T2 at 88, T3 at 89 (the native level's `MonLvlEx(H)` in `levels.txt`). Cartographer is retired ([#2367](https://github.com/synpoox/pd2-resurrected/issues/2367)); where this section names it, read the native maps.
- A map's misc `type` is its tier type, `t1m`, `t2m` or `t3m`. Each is a direct child of `cmap` (`Equiv1 cmap`, no chain between tiers, so a T3 map is not a `t2m`). The PD2 rows were reused and repointed, so no code is new. `Magic`/`Rare`/`Normal` match `cmap`.
- The tier line is one string per tier: misc `spelldesc 1`, `spelldescstr` `MapTier1`/`MapTier2`/`MapTier3` ("Tier: 1" ...), with `spelldesccalc`, `stat1` and `calc1` empty. A `spelldesc 2` line with `stat1 hpregen` (#1304's carrier) scaled the number like a healing potion, so the tier read 1/3/4 or 2/4/6 depending on the class ([#1316](https://github.com/synpoox/pd2-resurrected/issues/1316)). The map-open log reads `0 item stat(s)`.
- No map rolls magic naturally. `cmap` and the tier types read Magic 0, Rare 1, Normal 0; a magic map is never made: core-rules refuses the magic affix maker (D2R `0x442c60`, found by signature) for any `cmap` item, so whatever rolled magic (a champion or boss TC, a failed set/rare/unique roll, a forced quality, any call site) falls to the game's normal quality, the same result as Cartographer's roll hook (#1415). The TCs keep PD2's Magic ratios, since itemtypes and TC columns cannot refuse magic. Maps that already exist stay as they are.
- `levelreq` is unchanged. `cmap` holds the T1-T3 types only: `t4m` (dungeons) and `t5m` (uniques) stand outside it. A recipe for any map names PD2's `map`, which every map carries through `type2` (#3738).
- Tier assignment is PD2's, by the map's misc `type`. Each map opens the PD2 level in its misc `len` (`levels.txt` `Id`), which has its name:

| Tier | Area level | Type | Maps (item, level) |
|---|---|---|---|
| T1 | 87 | `t1m` | m01 Fall of Caldeum (185), m03 Ancestral Trial (178), m04 Torajan Jungle (180), m06 Phlegethon (177), m13 Ruins of Viz'jun (175), m16 Shadows of Westmarch (192), m20 Sanatorium (191), m23 Tomb of Zoltun Kulle (183), m24 Lost Temple (187), m26 Poisoned Well (221) |
| T2 | 88 | `t2m` | m02 Throne of Insanity (182), m05 Canyon of Sescheron (188), m08 Horazon's Memory (174), m10 Ashen Plains (196), m15 Pandemonium Citadel (186), m17 Sewers of Harrogath (173), m21 Ruined Cistern (171), m25 Halls of Torture (211), m28 Fortress of Aranoch (222), m29 Descent from Mount Arreat (223) |
| T3 | 89 | `t3m` | m07 River of Blood (176), m09 Arreat Battlefield (172), m11 Kehjistan Marketplace (179), m12 Blood Moon (184), m14 Skovos Stronghold (208), m18 Bastion Keep (181), m19 Kyovashad (219), m22 Royal Crypts (193), m27 Demon Road (209) |

### Anya's maps ([#1323](https://github.com/synpoox/pd2-resurrected/issues/1323))

- As in PD2, Anya's Prison of Ice reward in Hell also puts 3 random T1 maps (item level 99, normal) in the inventory (ground if full), beside Malah's scroll and Anya's class item; Normal and Nightmare get none. Each map is a uniform pick of the misc rows of type `t1m`, read from the loaded tables. `core-events` hooks the gift grant by signature ([research](../research/maps/anya-maps.md)).

### The map event's Gheed ([#1842](https://github.com/synpoox/pd2-resurrected/issues/1842))

- **Stock.** PD2 `0x103846d0` (over 1.13c D2Game `+0xbe2a0`, the gamble fill), for NPC 147 in a map level whose event is Gheed, once per game (event state, game `+0x2628`, set to 2): no plain stock; 1 in 200 Kadala's Heirloom (`0x10388cd0`, [#1915](https://github.com/synpoox/pd2-resurrected/issues/1915): a ring, item level 99, quality 7, uniqueitems row 352 (PD2's Nethercrow, named Kadala's Heirloom), made as a loaded item (request `+0x2c`) so it gets none of a unique's own properties, seeded from the game's seed (D2Game `+0xe0110`, `+0xe00c0`), unidentified, then through 1.13c `#10914`: level requirement 75, 5-10% reduced prices, 50-75% gold, 20-30% magic find and one of six (`rand() % 6`): +1 fire skills, 30-40% fire and -10 to -20% cold resist; +1 cold skills, 30-40% cold and -10 to -20% fire; +1 lightning skills, 30-40% lightning and -10 to -20% poison; +1 poison skills, 30-40% poison and -10 to -20% lightning; +1 magic skills, 6-10 magic damage reduced and -3 to -5% all resist; +30% damage, 6-10 damage reduced and -3 to -5% all resist); then uniques up to 5 items in all (the Heirloom counts), 20 attempts. A row is `rand() % rows` of uniqueitems, drawn up to 10 times until one passes: not a jewel (`jew `), enabled, rarity above 0, `lvl` 1-99, and with `lvl req` 60+ it passes only when `rand() % 100 >= lvl req - 49`. Each is made by `0x103841d0`: item level 99, the row forced, unidentified (1.13c `#10977` clears flag 0x10). They stay unidentified in his store; PD2 also leaves a bought one unidentified (its buy, 1.13c D2Game `0xbe640`, sets no flag 0x10), here it arrives identified ([#1962](https://github.com/synpoox/pd2-resurrected/issues/1962), [deviations](../deviations.md)): D2R's server buy handler `0x53d850` is wrapped by signature and, once it returns, an item that matches the stock test below and now sits in the buyer's inventory (item data `+0xa0`) is identified by D2R's own identify `0x46e8c0` (the call its gamble buy makes), which sets flag 0x10 and sends the item to the buyer's client again (`0x535f60`), host or TCP/IP client; a failed buy leaves it in his store, untouched, and an unidentified item sold to him and bought back is identified too. D2R's buy (`0x53d850`) refuses an item whose server price differs from the client's, and an unidentified unique's buy price differs between the two, so a buy of his stock (a buy from NPC 147 by a player in a map level of an unidentified item, which the server and every client, remote ones too, see alike; [#1924](https://github.com/synpoox/pd2-resurrected/issues/1924)) is priced as PD2 prices it (`0x10385020`: map level `0x1037c510`, NPC 0x93, gamble mode 2; `0x1037c4c0(1000000, 100, 100.0 - stat 0x57)`, `0x10385076` `mov ecx,0xf4240`), 1,000,000 gold less the buyer's reduced-prices percent, on both sides: the calls to D2R's price thunk `0x36f0b0` in the buy handler (`0x53d9c9`, `0x53df48`) and the client's store UI (`0x10cd5f`, `0x10cde4`, `0x10ce69`, `0x10d523`, `0x10d5e7`, `0x10d691`) are redirected, all or none, by signature through MutationService ([deviations](../deviations.md)). `core-events` (`maps/gheed_store.cpp`) puts the same stock in his trade store: D2R's trade fill (93847 `0x53c9f0`) is wrapped and, for the map's Gheed, its plain stock is not made; each unique goes through D2R's store item maker (`0x540ea0`), whose item creation (`0x43d530`) is wrapped to name the unique row during that call. The store record's time (`+0x38`) is stamped as D2R's fill does, so D2R's restock (its plain stock, when a player leaves the Rogue Encampment) waits for its timer. The Heirloom goes through the same maker with its row passed as a loaded item's (D2R request `+0x3c`, which `0x443910` honours as 1.13c does) and its properties through D2R's `0x3d3420` (`ApplyCubeMod`, by signature); being unidentified it is priced and bought as the rest of his stock ([deviations](../deviations.md)). A bought item is gone from his stock for good ([#1923](https://github.com/synpoox/pd2-resurrected/issues/1923)): D2R's restock-on-buy check `0x38c7d0` (keeps a copy of an item whose base is spawnable, meets the vendor's Min/MagicMin and has PermStoreItem 1, as all six quiver bases do) is hooked by signature and says no while the buy handler runs a buy from the map's Gheed; every other vendor keeps it.
- **A store of his own.** D2R has one store record per NPC class, so the Act I Gheed's would be his too. The event's stock lies in
  the record D2R makes for monstats `unused` (1076), PD2's copy of Gheed that nothing spawns ([#4094](https://github.com/Project-Resurrected/pd2-resurrected/issues/4094)). It has no row in
  `npc.txt`, so D2R's check of a town's stores (`0x503290`) never empties or restocks it, and the end of the game (`0x5026f0`)
  frees it with the others. Three D2R functions (95032) that find a store by NPC class are hooked by signature, and for the
  map's Gheed the two records change places while they run: the trade open (`0x540850`), the buy (`0x53d850`) and the
  question whether a player sees an item in a store (`0x540490`). The trade open also gives his unit that inventory
  (`0x540aa0`), where a sale to him goes (`0x53f1a0`). The Act I Gheed keeps his own stock, as in PD2.
- **Standing still.** PD2's Npc think `0x10357340` (monai row 32) idles NPC 147 for 25 frames (`0x103a1910`) in a map level. `core-events` registers Gheed's think on row 32 (D2R's Npc think `0x5c1e80`): in a map level he idles 25 frames, elsewhere D2R's think runs.
- All D2R addresses are found by signature at load; a missed one leaves D2R's store and think. Check: the stock Gheed sells in a map level.

### Map monsters ([#1322](https://github.com/synpoox/pd2-resurrected/issues/1322))

This section describes Cartographer's maps, which are gone with `maps.txt` ([#2377](https://github.com/synpoox/pd2-resurrected/issues/2377)): the map names, tiers and lists below are theirs. A native map spawns the monsters its level names in `levels.txt`, as in PD2.

`maps.txt` `Monsters` (up to 10 monstats Ids, the column Cartographer writes into the map's level) lists the `*map` variants restored in #1253 and the `*map2` rows below. PD2 gave each map area its own per-area monster copies (`zombieSiege`, `mummyIce`, ...); the port has one `*map` row per base class, with PD2's `Map H2H`/`Map Cast`/`Map Miss`/`Map Swarm` `t1` or `t3` classes in `TreasureClass(H)`, `Champ(H)` and `Unique(H)`. A map's list is the monsters of the PD2 area paired with it (levels.txt row whose `Id` is the PD2 map's misc `len`, [map-system-dll.md](../pd2/map-system-dll.md); `mon1`-`mon10`), reduced to the base classes (monstats `BaseId`) that have a `*map` row, and topped up from the closest-themed area when that left fewer than 4 (marked "fill"). Excluded: `baalminionmap` (Rarity 0), the event and boss rows (`summonerMap`, `griswoldmap`, ...) and the Void `*UniqueMap` rows. Every listed row is enabled, `isSpawn` 1 and Rarity above 0 (unit test `test_map_monsters.py`).

Drop tier follows PD2's area, not the map's tier: PD2's per-area copies use `Map ... t1`, `t2` or `t3` by area. The `*map` rows only cover t1 and t3, so `monstats.txt` has 22 `<base>map2` rows (a map2 row's minions are map2 rows too) (copies of the `*map` rows whose three `(H)` TC cells point at the existing `Map ... t2` classes, appended at the end so no class id moves). A list uses `map2` where PD2's area is t2. Where an area's tier is t1 or t3 and the base's only row is the other one, the existing row is used (the two differ only in the `Map Good` area level 85/86/87); those are marked "tier differs".

| Map | PD2 area (PD2 levels.txt Id, area tier) | Monsters (`map` suffix; `2` = `map2`) | Why |
|---|---|---|---|
| m01 Tunneling Depths (T1) | Lost Temple (Spider Map 158, t1) | arach + fill: minion, mosquito, unraveler | name unchanged (Cave's only PD2 area is Crypts, taken by m22); only `arach` has a row; the list is Lost Temple's cave list |
| m02 Necropolis (T2; was Cathedral of Light, #1599) | Cathedral of Light (Monastery Map 152, PD2 `t41`, Crypt tileset) | reanimatedhorde, pantherwoman, bloodlord, bighead, siegebeast | PD2's area tier is not in the table; `reanimatedhordemap`, `pantherwomanmap`, `bloodlordmap`, `bigheadmap` and `siegebeastmap` are t1 rows (tier differs) |
| m03 Ancestral Trial (T2) | Ancestral Trial (Ice Map 146, Ice Caves tileset); arach + fill from Zhar Ice (178, same Ice Caves tileset) | arach (fill), fallenshaman, fallen, reanimatedhorde, siegebeast | unchanged list; Zhar Ice is t3, tier differs |
| m04 Torajan Jungle (T1) | Jungle Map (148, t1) | sandleaper, deathmauler, councilmember + fill: thornhulk, mosquito; #1599 adds `scarabJungle` (PD2 Jungle's beetle row) | fill from Ruins of Viz-Jun (143, t1, Kurast); `deathmaulermap` is t3 (tier differs) |
| m05 Canyon of Sescheron (T1) | Frozen Forest Map (160, t2, Barricade snow tileset) | sandleaper2, doomknight, oblivionknight2, fetish2 | `sandleaper2`, `oblivionknight2` and `fetish2` are t2; `doomknightmap` is t1 (tier differs from t2) |
| m06 Phlegethon (T1) | Lava Map (145, t1) | minion, pantherwoman, fallen, slinger, siegebeast, bloodlord, councilmember, reanimatedhorde, fallenshaman, fetish | the area's list is the `*map` rows themselves; `fetishmap` is t3 (tier differs) |
| m07 River of Blood (T3) | River Of Blood (144, t3) | doomknight, vilemother, zealot, oblivionknight, deathmauler, sk_archer, regurgitator, councilmember | #1419: PD2's list less `baalminionmap` (Rarity 0); `councilmemberBlood` is t3 but `councilmembermap` is t1 (tier differs) |
| m08 Horazon's Memory (T2) | Arcane (142, t2) | zealot2, cantor2, oblivionknight2 + fill: minion2 | `doomknightArcane` is `BaseId` doomknight3 = oblivionknight; fill from Descent (210, t2) |
| m09 Arreat Battlefield (T3) | Siege Map (139, t3) | goatman, bighead, reanimatedhorde, thornhulk, mosquito | all five rows are t1 (tier differs) |
| m10 Ashen Plains (T2) | Ashen Plains Map (175, t2) | sandleaper2, thornhulk2, pantherwoman2, mosquito2, fetish2, slinger2, deathmauler2, cantor2 | #1419: `baboon` has no map row (sandleaper2), `foulcrow` none (mosquito2, a flier), `willowisp` none (cantor2, a caster) |
| m11 Kehjistan Wasteland (T3; was Kehjistan Marketplace, #1599) | Desert Map (147, t3) | PD2 own list: sandraider3Market, flyingscimitarMarket, corruptrogue2Market, mosquito2Market, firetowerMarket, vampire1Market, cr_archer2Market, unraveler3Market | #1599: PD2 original monsters |
| m12 Blood Moon (T1) | Graveyard Map (154, t3; the cow level) | hellbovineMap | #1419: cows only, as PD2's list; no maps.txt or Cartographer column sets the outdoor fill, so the Wilderness trees stay |
| m13 Ruins of Viz'jun (T2) | Kurast (143, t1) | cr_lancer, goatman, cr_archer, bighead, cantor, unraveler, arach, thornhulk, sandleaper, mosquito, fetishshaman | #1599: PD2's 11th row `fetishshamanmap` is included (Cartographer takes 13), so the list is PD2's whole 11; some are t1 rows under a T2 map |
| m14 Leoric's Passage (T3) | none: PD2 has no undead dungeon area at T3 (Crypts Map 170, t3, is m22; Graveyard Map 154, the cow level, is Blood Moon) | sk_archer, zealot, doomknight, oblivionknight | #1595: the Graveyard Map pairing gave cows only; the list is T3 `*map` rows only (all t3, so drop tiers match the T3 map) |
| m15 Cursed Hold (T2) | Halls of Torture Map (193, t2) | sandleaper2, zealot2, sk_archer2, councilmember2, regurgitator2 | all t2 |
| m16 Khazra Den (T2) | Throne Map (150, t2) | cr_archer2, cr_lancer2 + fill: goatman2, fallen2 | fill from Fortress Map (149, t2); Khazra are goatmen |
| m17 Sewers of Harrogath (T3) | Sewers (141, t2) | fetish2, minion2, vilemother, fetishshaman, bloodlord2, mosquito2, sandleaper2, arach | #1419: `vilechild` has no row (vilemother, its parent), `fetishblow` none (fetishshaman), `vampire` none (bloodlord2), `sandraider` none (sandleaper2), `sandmaggot` none (arach) |
| m18 Bastion Keep (T3) | Fortress Map (149, t2) | fallen2, goatman2, fallenshaman2, siegebeast2 | PD2's area tier is t2, below the map's T3 |
| m19 Imperial Palace (T3) | Skovos Stronghold Map (190, t3) | cr_archer, cr_lancer, deathmauler, bighead, thornhulk | cr_archer, cr_lancer, bighead and thornhulk rows are t1 (tier differs) |
| m20 Sanatorium (T1) | Library Map (167, t2) | cr_archer2, cr_lancer2, deathmauler2, bloodlord2 | PD2's area tier is t2, above the map's T1 |
| m21 Ruined Cistern (T2) | Ruined Cistern Map (174, t2) + Sewers (141, t2) | cr_archer2, fetish2, minion2, mosquito2 | Cistern has only `cr_archer`; the sewer list fills |
| m22 Royal Crypts (T3) | Crypts Map (170, t3) | sk_archer, bighead + fill: reanimatedhorde, zealot | fill from Kyovashad (201, t3); `bigheadmap` and `reanimatedhordemap` are t1 (tier differs) |
| m23 Tomb of Zoltun Kulle (T1) | Tomb Map (151, t1) | arach + fill: sandleaper, unraveler, cr_lancer | only `arach` has a row; fill from Ruins of Viz-Jun (143, t1) |
| m24 Lost Temple (T1) | Spider Map (158, t1) | minion, mosquito, unraveler, arach | all t1 |
| m25 Halls of Torture (T3) | Halls of Torture Map (193, t2) | sandleaper2, zealot2, sk_archer2, siegebeast2, bloodlord2, councilmember2, regurgitator2 | #1419: `blunderbore` has no row (siegebeast2), `vampire` none (bloodlord2) |

Map bosses and columns ([#1419](https://github.com/synpoox/pd2-resurrected/issues/1419)): every map has `Density` 150, `Champions` 100 (read, never applied), `Uniques` 100 and `MinCharLevel` 80. Bosses follow PD2's level-to-boss swap (`0x1038b990`): Ashen Plains `AshenBoss`, Halls of Torture `TortureHallsBoss`, Ruined Cistern `lernaeanhydra2` (own bosses.txt entries), Sewers of Harrogath `SewerBoss`, Blood Moon `CowBoss`. Ruins of Viz'jun `unravelerboss` (Karvarousku the Cartographer) and River of Blood `baalminionboss` (Belial Lord of Lies). With Cartographer's 16-entry cap gone (d2r-tools #552), bosses.txt has 21 entries: Johnathan The Damned (`BastionBoss`, PD2's Fortress map) takes Bastion Keep, Indio The Insane (`ThroneBoss`, PD2's Throne Map, 150) takes Khazra Den (no longer sharing Sharptooth with Lost Temple), and Rotting Horror (`PoisonedWellBoss`, PD2's name for it) takes Leoric's Passage again.

Lieutenant of Sin (`megademonboss`, m06 Phlegethon's boss; [#1871](https://github.com/synpoox/pd2-resurrected/issues/1871)) runs PD2's Megademon think (`0x10357710`, monai row 89): while its monstats `aip7(H)` is not 0, each think counts down `mon_cooldown1` and `mon_cooldown2`; at 0 the first casts Skill2 (`MegademonBlazeBoss`) and is reset to `aip7(H)` (1350 thinks), else at 0 the second casts Skill3 (`MegademonArmaBoss`) and is reset to `aip8(H)` (1350), each in its Sk mode at the think's target; otherwise D2R's Megademon think runs. `core-events` (`maps/megademon_ai.cpp`) registers it on row 89 for that class only, with D2R's think (`0x5c04f0`) found by signature.

## Drops ([#1307](https://github.com/synpoox/pd2-resurrected/issues/1307))

- **Treasure classes** are PD2's, over m01-m29 by tier: `Map Tier 1-3` list the maps of each tier (Rare 400, Magic 800 as PD2; a natural magic roll becomes normal), `T1 Map Drop`, `T2 Map Drop` and `T3 Map Drop` pick a tier (T1: 66/33 of T1/T2, T2: 39/40/20, T3: 32/33/33). The `Act 1-5 (H) Good` pools name `Map Tier 1`, so Hell drops outside maps are a T1 pool. `Map Good t1-t3`, `Map Boss T1-T4`, `Treasure Fallen Map`, `UberAncients` and the two `T4*MapBoss` classes call the tier drop again (their P3 no-drop lines are gone). Horazon drops from `Map Tier 1-3` by the map's tier, as PD2 (#2362).
- **Map counts:** each tier holds 10/10/9 maps, as PD2's `Map Tier 1-3`.
- **Stacking** ([#1326](https://github.com/synpoox/pd2-resurrected/issues/1326)): m01-m29 stack to 50, but only normal maps with equal stats merge (a core-rules hook on D2Common's stack-equal check, found at load by its byte signature). A rare map, or one with another Area Level or a forced event, stays its own item. A fortified map never stacks (#3902): the Ctrl+click split (stack held) sets only the forced event on the new piece, a map used from a stack opens without Fortify, and a cube recipe refuses to take part of such a stack.
- **Anya** sells the seven orbs in `misc.txt` (`imma`, `imra`, `rera`, `scou`, `upma`, `upmp`, `fort`): `AnyaMin`/`AnyaMax` 1.
- **Map monsters** are the ones their level names in `levels.txt`; most drop from the `Map ... t1`, `t2` or `t3` classes.
- **Anya's quest reward** in Hell adds three maps ([section above](#anyas-maps-1323), `plugin/core-events/maps/anya_maps.cpp`).

Map affixes are PD2's rows in `magicprefix.txt` and `magicsuffix.txt`, in PD2's tier bands ([#1305](https://github.com/synpoox/pd2-resurrected/issues/1305), [#1309-#1313](https://github.com/synpoox/pd2-resurrected/issues/1309); `docs/features/map-affixes.md`); only the Splashing rows stay neutral. The recipes are in `docs/features/map-recipes.md`.

### Immunity lines ([#3122](https://github.com/synpoox/pd2-resurrected/issues/3122))

Each map item's tooltip has its own `MapTier<code>` string: the tier line, then the highest base Hell resist of 100+ per damage type over its levels' pools and bosses. `tools/map_immunities.py` writes it (its docstring says what counts); run it after changing those monsters, levels or boss tables.

## Scope

In: the tiered maps (map tiers 1-3), dungeons and unique maps; their affixes and uniques; the map recipes; the map stats
on monsters, players and the area; the map events; the invaders.

Out:

- Uber keys (`ubtm`, `dcma`, `rtma`, `luca`, `uba`) belong to the uber-boss milestone.
- The PvP arena maps (`t61`, `t62`) are cut, as all PvP is ([#151](https://github.com/synpoox/pd2-resurrected/issues/151)).
- The Butcher's Lair event is cut because PD2 has it disabled.
- The Maps stash tab is cut, as PD2's stash layouts are, so maps sit in the normal stash. The `.kills maps/dungeons`
  counters are cut too.

The item codes do not give the tier. The item type does (`t1m`..`t3m`): for example, `t12` Horazon's Memory is a tier-2
map and `t14` Sanatorium is tier 1. The research's "T4" and "T5" are only the item types of dungeons and unique maps.

## Decisions

- **Parity: Exact.** The map tables (items, affixes, uniques, recipes, treasure classes) are already merged ([P3](https://github.com/synpoox/pd2-resurrected/issues/47)). The
  code is built to PD2's behaviour. If a map stat cannot be reproduced, only that stat gets its own approximated row on
  the deviation list; no whole group of stats is approximated up front.
- **Opening a map:** a right-click in Harrogath, as in PD2 (misc `pSpell` 12 -> 16). PD2's gates apply: Hell, level 80+,
  the Ancients killed, one map or uber area per game. The plugin makes the red portal itself.
  Reimagined's cube output `Red Portal,lvl=<id>` shows that a red portal reaches any Act V level, but it is not used as
  a recipe, because a recipe would change the controls and skip the gates.
- **Which area a map opens** comes from `ProjectDiablo.dll`, read with Ghidra, never paired by name. [MS1](https://github.com/synpoox/pd2-resurrected/issues/216) found that
  the DLL takes it from the misc `len` column, so the port reads that column
  ([pd2-map-system-dll.md](../pd2/map-system-dll.md), which also holds the gates, stat routing, op 30 and the
  event roll).
- **Map drops:** the [P3](https://github.com/synpoox/pd2-resurrected/issues/47) no-drop lines in `merge/item-tables.txt` come back in the same work item that makes maps openable,
  so no build drops a map you cannot use.
- **Stacking:** normal maps stack to 50 and split as in PD2 (Ctrl+left-click with the stack held). Every PD2 stackable
  shares this, so it is built once in [#316](https://github.com/synpoox/pd2-resurrected/issues/316), not in a map item ([#210](https://github.com/synpoox/pd2-resurrected/issues/210)).
- **Invaders** run their table AIs (the vanilla `BloodRaven`, `Summoner` and so on). That is a cut deviation, by owner decision (2026-12-09).
  The portal's think and the invaders' ears and drops are PD2's (MS10, `plugin/core-events/maps/invaders.cpp`).
  PD2's own invader brain (`AiThink4.cpp`, [MS11](https://github.com/synpoox/pd2-resurrected/issues/225)) is not built.
  An invader's gear is rolled from PD2's `Invader*` treasure classes when the portal spawns it and held until it dies;
  then exactly those items drop, with its ear ([#1708](https://github.com/synpoox/pd2-resurrected/issues/1708)). An invader that dies
  holding nothing (spawned another way) rolls at death. The rolled gear also sets its look, so it wears what it drops
  (`plugin/common/invader_dress.h`): the helm, the body armor's light/medium/heavy parts, the weapons, the shield and the
  Necromancer's head, and nothing in a hand or shield the roll left empty. D2R draws a hand empty, in HD and legacy
  alike, when the class's one pose has no legacy art for its token, so such a base is shown as the nearest (`docs/deviations.md`).
  For game checks, `PD2R_INVADERS=<class>:<set>,...` in the game's environment picks each spawn's class (0 Amazon to
  6 Sorceress) and weapon set (the `ClassDrops` case: Amazon 0 spear, 1 bow, 2 crossbow, 3 javelin; Barbarian 0 two-hander,
  1 thrown, 2 two-handed swords; Sorceress 0 staff, 1 orb), in turn.
  A closed portal leaves the game once its close anim ends, so HD stops drawing it as legacy does (its HD unit has no
  per-mode art, and its particles are killed with it) ([#1711](https://github.com/synpoox/pd2-resurrected/issues/1711)).
- **Plugins:** `core-events` (Shared) holds the code that belongs only to the map system: opening maps, map stats, cube
  op 30, map events and invaders. It is a plugin of its own because the map system is large enough to be used outside
  this project ([ADR 0004](../adr/0004-plugins-split-by-multiplayer-scope.md), amended). Rules the map system shares with
  other content stay in `core-rules`: the
  Find Item and Desecrate monster lists, and the death novas. `core-events` never calls `core-rules`.
- **Rules deferred to the map plan** (core-rules rows and their deviation rows) join the work item that first brings in
  their levels or monsters (table below).
- **D2R Reimagined:** we copy no code from them. Their GPL-3.0 code stays out (ADR 0005), and their map plugin is
  closed source. We use their engine findings as facts, with credit in the research doc: one world rectangle per Act V
  level, automap `Layer` under 100, `Position=0` on new levels, a self-linked entry warp so the portal lands at the
  start, and maze routines that place stairs only for fixed level ids. If a build item hits an engine limit that we
  cannot solve, reverse engineering their `d2rl-maps.dll` with Ghidra becomes an investigation of its own. It is for
  knowledge only, and no code is copied.
- **Level ids:** see [Level ids](#level-ids) below.

## Level ids

The one place for level id facts. The data is the source: `merge/ids-levels.tsv` maps each PD2 level (by name) to its
PD2R id, and `files/data/global/excel/levels.txt` holds the rows. Fix a disagreement in the data, then here.

**A PD2 id is not a PD2R id.** PD2 numbers its own areas 137-210, and D2R already uses 137 (Colossal Summit), so
every PD2 area moved. PD2 DLL constants, PD2 `levels.txt` and `docs/research/` notes written before #2372 use PD2 ids;
PD2R tables, `plugin/placements/`, misc `len` and `goto <level>` use PD2R ids. Name which one you mean, and convert
through `merge/ids-levels.tsv`, never by an offset.

| PD2R id | What | PD2 id | State |
|---|---|---|---|
| 0-137 | D2R's own levels | 0-136 (137: none) | stock |
| 138-144, 152-169 | Cartographer map slots | none | retired ([#2367](https://github.com/synpoox/pd2-resurrected/issues/2367)); no item opens them |
| 145 | Cartographer's Diablo Clone arena | none | retired; the key's saved `len` 145 opens 170 when its DS1 is installed, else it is refused |
| 146-151 | Cartographer's Rathma, Lucion, Temple and Bitter Depths arenas | none | retired; those fights run on 224-228 and 220 |
| 170 | Pandemonium Fortress (Diablo Clone) | 137 | native ([#2369](https://github.com/synpoox/pd2-resurrected/issues/2369)) |
| 171 | Ruined Cistern | 174 | native ([#2372](https://github.com/synpoox/pd2-resurrected/issues/2372)) |
| 172-223 | the other 52 map and event levels, in PD2's order (220 is the Tomb Event Map, Bitter Depths) | 139-210 | native ([#2372](https://github.com/synpoox/pd2-resurrected/issues/2372)) |
| 224-228 | Necropolis Jungle, Swamp, Void (Rathma); Lucion Arena; Lucion Vault (the Temple) | 161-163, 188, 189 | native ([#2369](https://github.com/synpoox/pd2-resurrected/issues/2369)) |
| 229-231 | Mesa, Palace, Monastery Map | 138, 140, 152 | native ([#2329](https://github.com/synpoox/pd2-resurrected/issues/2329)) |

Not shipped (id `-` in `merge/ids-levels.tsv`): Pvp Map, Pvp Map 2, BR Arena (157, 159, 166), Uber Ancients (168), the
Butcher Event Map (173), Guild 1-5 (202-206), the Monastery Map Basement (153) and PD2's Pandemonium Finale (185).

Related ids: lvlprest 1095-1156 (1095 the fortress, 1096-1148 the 53 map and event levels, 1149-1153 the uber levels, 1154-1156 Mesa,
Palace, Monastery), lvlwarp 85-89. lvltypes 36-47 are PD2's 36-40, 42-45 and 47-49 in order (PD2's 41, 46 and 50 are
not shipped); their automap rows live in core-ui's `d2rloader/core-ui/automap.txt`, since D2R's automap knows 36 types
([#2370](https://github.com/synpoox/pd2-resurrected/issues/2370)).

Allocation rules:

- **Append only** (ADR 0003). A new level takes the next id after the current maximum (232 at #2511); porting a cut
  PD2 level turns its `-` into that id and changes no other line. A level type takes the next lvltypes id (48) and needs
  a core-ui automap row.
- **Never reuse 138-169.** Saves, `.ma0` automaps and saved items (the Diablo Clone key's `len` 145) key by level id.
- **Stay under the engine limits:** level ids <= 255 (portal links are bytes) and `Layer` < 100 (toolkit
  `knowledge/tables.md`). Maps on one `Layer` must not overlap, except two halves of one map that `Vis` links:
  they would share their automap lines (#3933).
- Edit `files/data/` and `merge/ids-levels.tsv` in the same PR (ADR 0007); `tools/tests/test_port_rows.py` checks
  `+` lines against the table; add an id collision check there.

## Work items

| # | Work item | Plugin | Blocked by |
|---|---|---|---|
| [MS1](https://github.com/synpoox/pd2-resurrected/issues/216) | Investigation, Ghidra on `ProjectDiablo.dll`: which area each map item opens, the gate checks, how map stats are applied and how density and rarity scale, cube op 30's meaning (block always or block stacked), the event roll and the levels the Vault, Horazon and Void events open; plus whether a plugin can open a red portal to a map area | none | none |
| [MS2](https://github.com/synpoox/pd2-resurrected/issues/217) | Open a map: `pSpell` 16, the gates, one per game, the red portal to its area; maps drop again; the Find Item and Desecrate lists for map-area monsters | core-events, core-rules (lists) | [MS1](https://github.com/synpoox/pd2-resurrected/issues/216), the level pipeline for the tiered map areas |
| [MS3](https://github.com/synpoox/pd2-resurrected/issues/218) | Monster and player map stats (`map_mon_*`, `map_play_*`); the level life regen cap, which [MS3](https://github.com/synpoox/pd2-resurrected/issues/218) found applies only in the PvP arenas, so it is cut with PvP | core-events | [MS2](https://github.com/synpoox/pd2-resurrected/issues/217) |
| [MS4](https://github.com/synpoox/pd2-resurrected/issues/219) | Area map stats (`map_glob_*`): density, area level, monster rarity, extra monster groups, extra boss, fortify, drop stats | core-events | [MS2](https://github.com/synpoox/pd2-resurrected/issues/217) |
| [MS4b](https://github.com/synpoox/pd2-resurrected/issues/286) | The extra boss and the drop chance area stats (corrupted, socketed, ethereal), [#286](https://github.com/synpoox/pd2-resurrected/issues/286) | core-events | [MS4](https://github.com/synpoox/pd2-resurrected/issues/219) |
| [MS5](https://github.com/synpoox/pd2-resurrected/issues/220) | Map recipes: cube op 30, and one recipe per group checked in game | core-events | [MS1](https://github.com/synpoox/pd2-resurrected/issues/216) |
| [MS7](https://github.com/synpoox/pd2-resurrected/issues/221) | Dungeons and unique maps: their multi-level areas, the Nihlathak map death nova and Teleport 3 markers ([#4037](https://github.com/Project-Resurrected/pd2-resurrected/issues/4037)) | core-events, core-rules (nova) | [MS2](https://github.com/synpoox/pd2-resurrected/issues/217), the level pipeline for those areas |
| [MS8](https://github.com/synpoox/pd2-resurrected/issues/222) | Events that only spawn: Dark Wanderer, Shadow of Mendeln, Treasure Fallen, Gheed, Altar of the Catalyst, Spire of Darkness | core-events | [MS4](https://github.com/synpoox/pd2-resurrected/issues/219) |
| [MS9](https://github.com/synpoox/pd2-resurrected/issues/223) | Events that open areas: Horazon, Void/Tomb | core-events | [MS8](https://github.com/synpoox/pd2-resurrected/issues/222), [MS7](https://github.com/synpoox/pd2-resurrected/issues/221) |
| [MS10](https://github.com/synpoox/pd2-resurrected/issues/224) | Invaders on their table AIs (approximated), with their ears | core-events | [MS8](https://github.com/synpoox/pd2-resurrected/issues/222) |

## Game check

The map system is done when all of the following pass, on a level 90+ character in Hell:

- One tier-1, one tier-2 and one tier-3 map, one dungeon and one unique map open, each with its map stats logged on the
  monsters, the players and the area.
- Every event in scope can be forced with a Catalyst Shard (`map_force_event`).
- One recipe from each recipe group in the inventory works.

### Game check (#1307, Slot4, Hell, level 99)

- Drops: `testtreasure` on `cantorboss` (Map Boss T2) gave one map stamped Area Level 87; most runs gave none, so this shows maps drop, not the rates. Anya's shop and her quest reward were not opened in game.

