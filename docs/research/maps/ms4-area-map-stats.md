# [MS4](https://github.com/synpoox/pd2-resurrected/issues/219): area map stats in D2R

> Historical: `plugin/core-maps/map_stats.cpp` was removed in the Cartographer migration ([#942](https://github.com/synpoox/pd2-resurrected/issues/942)); maps are Cartographer's now. Kept for what PD2 does.

Part of [MS4](https://github.com/synpoox/pd2-resurrected/issues/219) ([#219](https://github.com/synpoox/pd2-resurrected/issues/219)); the drop chances are
[#286](https://github.com/synpoox/pd2-resurrected/issues/286) and the extra boss [#289](https://github.com/synpoox/pd2-resurrected/issues/289). PD2's side is
[pd2-map-system-dll.md](../../pd2/map-system-dll.md), section 2 (the area slots). D2R addresses are RVAs in the 93847 dump,
read in Ghidra (`D2R.gpr`). PD2's are VAs in `ProjectDiablo.dll` (`PD2.gpr`).

## Routing

The 2000-2999 rows of [MS3](https://github.com/synpoox/pd2-resurrected/issues/218)'s `Routes` table ([ms3-map-stats.md](ms3-map-stats.md)) are area slots (`Divide - 2000`), in
the port's stat ids. A scratch script checked all 28 against PD2's `itemstatcost.txt`. On opening, `RouteMapStats`
keeps each slot's first value in the per-game counters (`AreaSlot(game, slot)`); PD2's getter `0x1038a9e0` also returns
the first entry.

`map_glob_add_mon_*` values are monstats ids. `tools/pd2_port.py` now remaps them like the other id columns (PD2 690 is
port 690, 1169 is 1186, 1111 is 1128...), so the merged map affixes name the right monster.

## Who reads each slot in PD2

`0x1038a9e0` has five callers: `0x102fc400` (area level), three in the drop hook `0x10372180` (ethereal, corrupted,
sockets) and `0x1038bfc0` (extra boss). The region rewrite `0x1038b4d0` reads the slots itself. Nothing reads slots 7-9
and 15 (the boss drop stats), and slot 10 is only matched in `0x1038aa00` for Horazon's entry ([MS9](https://github.com/synpoox/pd2-resurrected/issues/223)). So leaving those
unported keeps parity.

## D2R's monster region

- `*(game+0x1d0)` is an array of region pointers by level id (`0x508740` reads it). `0x5098b0` builds every region once
  per game (`0x508750`), from the levels row: groups chosen by `0x509940`, each group's component picks by `0x4195e0`.
- The layout is 1.13c's: `+0x10` group count, `+0x11` rarity sum, `+0x12` spawn count, `+0x14` groups of 0x34 bytes
  (`{monstats id u16, rarity u8, picks u8, ..., components at +0x10}`), `+0x2b8` `MonDen` (u32), `+0x2bc`/`+0x2bd`
  `MonUMin`/`MonUMax` (u8). From `+0x2e8` on are D2R's terror zone fields.
- `0x50acf0` spawns a room's packs: it caps `MonDen` at 10000 and spawns when `rand % 100000 <= MonDen`. The pack
  picker `0x419e80` weights the groups by their `+2` byte against the `+0x11` sum.
- D2R never reads the region's monster level (`+0x2dc`, `+0x2e0`), which PD2 rewrites for the area level. Monster, unique
  and item code all get it from `0x508f80(game, level)` (levels `MonLvl`/`MonLvlEx` through `0x32c700`, plus the terror
  zone bump `0x35b340`).

## What the port does

`ApplyArea` (`plugin/core-maps/map_stats.cpp`) rewrites the opened map's region the way `0x1038b4d0` does:

| Slot | Effect |
|---|---|
| 0 density | `MonDen` x (1 + v/100) |
| 1 area level | a hook on `0x508f80` adds v in map areas (138-201) |
| 2 rarity | boss pack min and max x (1 + v/100), truncated to a byte |
| 3 add monster | group `{id, rarity 1, picks 1}`, count and rarity sum + 1, 13 groups at most; an id that is not a monstats row is skipped |
| 4 fortify | density and pack counts x v/100; the monster list gets +100 `item_maxhp_percent`, +40 `damagepercent`, +40 to 329-332, +20 `passive_mag_mastery` (357) and `map_glob_skirmish_mode` (546) = v |
| 12 drop bonus | the monster list gets `map_glob_dropbonus` (399) = v |
| 14 treacherous/phasing | the monster list gets +100 `item_maxhp_percent` and `treacherous` (402) = v |

Since [MS7](https://github.com/synpoox/pd2-resurrected/issues/221), a multi-level map's other levels are rewritten too, after the entry level, as PD2's
`0x383060` does (its list is in [pd2-map-system-dll.md](../../pd2/map-system-dll.md), section 1; `MultiLevels` holds the
port ids). Only the entry level's call adds the fortify, drop bonus and treacherous monster stats. Game check (Slot6,
Hell, level 95 Barbarian): a rare Plains of Torment (`t42`, density +94) took levels 163 and 164 from 2475 to 4801.

## Game check

Slot 7, Hell, the level 95 Paladin, rare maps from `cheat spawn t11,typ r,inv 0`:

- Density: 2062 -> 3422 at +66, 3464 at +68, 2639 at +28, 3361 at +63, each the exact truncation.
- Rarity: +48 took the boss packs from 40-60 to 59-88, +39 to 55-83.
- Add monster: Ghastly (1128) and Rampant (1186) each took the groups from 11 to 12.
- The area level hook installed; with no area level stat the monster level stayed 87.

Not seen: a monster from the added group. About 60 packs in Ruins of Viz-Jun with 1186 added (1 in 12 by weight) showed
none, and the spawner (`0x50acf0`, `0x50b7e0`, `0x509cc0`) has no check that would turn it away; not explained. Also not
run: the area level (it rolls only through corruption), fortify (`fort` spawns since [#310](https://github.com/synpoox/pd2-resurrected/issues/310), but no fortified map was opened yet), drop bonus and
treacherous.

**The added group, read again.** The affix values are PD2 `hcIdx` ids (PD2's `monstats.txt` has an `Expansion` row,
so row and id part after 469): Ghastly adds `wraithMapMod` (port 1128), Rampant `baalminion3MapMod` (port 1186), both
enabled and `isSpawn` with `MinGrp`/`MaxGrp` set and no `spawn` swap. In D2R's spawn path nothing turns the group away:

- The region builder `0x509940` adds a group only when its monstats flag byte `+0x3c` passes, and raises `+0x10`,
  `+0x11` and `+0x12` together, so `+0x12` equals the group count; the port's group lands at index `+0x10`.
- `0x419d20` picks the pack kind: a unique pack while `+0x2c8` (packs so far) is below `+0x2bc`/`+0x2bd`, else a
  champion (rand % 100 > 35) or a normal pack. Both kinds take their monster from `0x419e80`.
- `0x419e80` rolls `rand % (+0x11)` over every group's `+2` rarity. It swaps the pick for its monstats `spawn`
  (`+0x54`) only when that is set (the `isSpawn` flag, `+0x3e`), and a debug override (`0x14238d5b4`) can force one id.
- `0x50acf0` then needs only `MinGrp`/`MaxGrp` (`+0x65`/`+0x66`) and `sparsePopulate` (`+0x67`, blank here) to spawn.
- Both getters of the room's region (`0x2efc10`, `0x2efd00`) read the same level id, so the spawner uses the region
  `ApplyArea` rewrote.

So in a Sewers map (8 groups, rarity sum 9) one pack in 10 should be wraiths of the added group. `ApplyArea` now logs
`map area: level L adds monster M as group G`, and the `added-group-spawn` check in `tests/game/core_events_checks.py`
looks for that monster among the spawned kinds.

## [MS4b](https://github.com/synpoox/pd2-resurrected/issues/286): the drop chances ([#286](https://github.com/synpoox/pd2-resurrected/issues/286))

PD2's drop hook `0x10372180` replaces 1.13c's TC drop (D2R's `0x444680`, which keeps PD2's monster 0x187 check). For a
unit in a map area it reads three slots, in this order (`edx` before each `0x1038a9e0` call):

| Slot | PD2 | D2R |
|---|---|---|
| 13 ethereal | `rand() % 100 < v` sets flag 0x4 in the drop request's flags (1.13c `+0x80`) before the item is made | the same flag at `+0xc0`: D2R's quality roll `0x442d60` then makes an ethereal-capable item ethereal, as for its own 5% roll |
| 6 corrupted | `rand() % 100 < v`, then `0x103649d0(item, 0)` | `CorruptDrop`, below |
| 11 socketed | the item is socketable (D2Common `#10360`), `rand() % 100 < v`, then `0x103816c0` | D2R's socketable test `0x36b410`, then `0x36e880(item, n)` (`#10599`): n clamped to the type's max |

The port hooks `0x43cd50(game, drop, 0)`, which makes the item from the request, and acts only when it returns to the
TC drop (`0x44486b`), so vendors, gambling, the cube and gold pass through.

**Sockets** (`0x103816c0`): not item types 38 `tpot`, 48 `thro` or 56 `misl` (`0x10364cb0` reads the item's own type);
1-2 sockets, 2-4 when the items row is `2handed` (1.13c `+0x11c`, D2R `+0x12b`).

**Corruption** (`0x103649d0`, second argument 0): nothing for an item that has `corrupted`. It walks cubemain: enabled
rows of op 16 or 18 on `corruptor` with a value, whose second input is the Worldstone Shard (or none) and whose first
matches the item by PD2's own test `0x103647d0` (class, type, quality, socketed, ethereal; no tier or runeword flags).
The group's "destroyed (rare)" row is the roll row: rare `usetype` output (`0xff`; `0xfe` is `useitem`, read from PD2's
`cubemain.bin`) and no third mod. It sets the roll to `value + rand() % (1000 - value)`, and the first row after it whose
value beats the roll puts its mods on the item through 1.13c `#10914` (mod type 7), D2R's `0x3d3420`. So a drop is never
destroyed. D2R's record is packed: inputs at `+0x14`, 10 bytes each; output A at `+0x5e`, quality `+0x64`, type
`+0x67`, mods from `+0x77` (`0x529d50`, `0x5269c0`; the field table `0x3e3ff0` gives offsets 0xe lower).

PD2 resolves its 1.13c targets through version tables (`0x103a5f20(dll, table[version])`, negative entries are
ordinals); column 0 is 1.13c.

**Game check** (Hell, level 95): the log read `stats 4/4 installed: ... drops`. In Na-Krul's Abyss (`cheat uniques 519`,
slot 13 at 100), with `cheat mspawn` monsters killed, it logged `map drops: item 178 ethereal 1`. Warlord of Blood
(`cheat uniques 470`, corrupted) and Ureh City (`cheat uniques 509`, socketed) passed in the user's own run.

## [MS4d](https://github.com/synpoox/pd2-resurrected/issues/493): the map-area death drops

PD2's monster-death pipeline `0x1037a330` fills a context (`0x103760a0`) and ends in `0x103799d0`, whose map block
(after the key rolls, inside the map-area test `0x1037c510`) the port lacked. The context holds the monster's stats
493 (fortify, `+0x4c`), 276 (treacherous, `+0x54`, read nowhere after) and 273 (drop bonus, `+0x58`), the boss flag
`+0x48` (the class is in one of six id sets, the same ids as the extra boss sets above without lernaeanhydra1), and the
roll multiplier `+0x50`: 2 for a fortified non-boss, else 1. For a monster that is not a minion (1.13c monster data
`+0x16` & 0x10; D2R `+0x1a`):

| Rule | PD2 | Port (`MapDeathDrops`, `plugin/core-maps/map_stats.cpp`) |
|---|---|---|
| Fortify | one extra drop, 25% for a map boss | the same, through D2R's monster TC drop `0x447b80` (1.13c `0x6fc95680`, PD2's `0x103843d0`) |
| Level set `0x105dea8c` (`0x10199570`), flag `+0x34` | one extra drop in the dungeons: PD2 152, 153 (Monastery Map), 164, 165 (Plains of Torment), 171, 172 (Sanctuary of Sin), 186, 187 (Steppes of Daken-Shar) | native 189, 190, 194, 195, 206, 207 (`ExtraDropLevels`, `native_area.h`); 153 is cut and no map item opens 152 (native 231) |
| Djinn's Domain | one extra drop in PD2 197-199 | native 215-217 (`ExtraDropLevels`) |
| Drop bonus | `rand % 100 < v`: one extra drop | the same |
| Drop stats | per stat, `rand % 100 < v x mult`: TC rows 982-988 (`MapStat Drop*`) or the class ear TCs (list `0x1044ed20`: stat, row), dropped by 1.13c's TC drop at the monster's level | the same TCs by name through `0x4404f0` |

Until [#3609](https://github.com/Project-Resurrected/pd2-resurrected/issues/3609) the port read the level set from the wrong constants, as Zhar's Sanctum (PD2 176-179) and
the uber levels 137, 161, 168 and 188. Neither has an extra drop in PD2, and the dungeons lacked theirs.

The key rolls (`key_drops.cpp`) take their multiplier from the same rule (`DropRollMultiplier`, `plugin/common/boss_sets.h`), not from the area slot.
The unique map roll (rows 1020/1021, then `0x10381510`) is in the MS4e section below.

**Game check** (Slot2, Hell, the level 95 Paladin, level 139 by `cheat goto`): a `cheat mspawnwithstats` zombie with
`map_mon_dropweapons`, `map_glob_dropbonus` and `map_glob_skirmish_mode` at 100, killed by `cheat fstorm`, logged
`drops from "MapStat DropWeapons" (stat 548 = 100, x2)` and `type flags 0x00 ... 2 extra drops, 1 stat drops`, and its
drops lay on the ground. Not seen: a minion skipped, a map boss's 25%, an ear drop.

## Slot 5, the extra boss ([MS4c](https://github.com/synpoox/pd2-resurrected/issues/289))

`0x1038bfc0` wraps 1.13c D2Game's preset spawn (`0x6fd013b0`, game, room, preset). After the normal spawn, in a map area
with slot 5 > 0, it spawns a monster preset (type 1) a second time when its id is in a PD2 set (`0x10371290`, installed
`0x10371300`) or is 1044 (`0x1038d297`).

**The set.** `0x10371290` tests the id (in `ecx`) against six std containers, `0x105de938`, `0x105de7d4`, `0x105de9c8`,
`0x105de9d8`, `0x105de9b0` and `0x105de818`, each filled at start from an int array by `0x10190e30`, `0x10190f10`,
`0x10190ff0`, `0x101910b0`, `0x10191110` and `0x101911f0` (constants at `0x104506f0`-`0x10450870` and immediates). In
PD2 monstats ids; the port's rows are 17 higher here, by name:

| Set | PD2 ids | Monsters |
|---|---|---|
| `0x105de938` | 746, 750, 861, 870, 879, 893, 915, 996, 997, 1242 | megademonboss, unravelerboss, IceBoss, TombBoss, torajanBoss, act2hireTraitorBoss, spiderboss, westmarchMapBoss, doomknight3LibraryBoss, PoisonedWellBoss |
| `0x105de7d4` | 800, 882, 884, 894, 963, 1025, 1026, 1149, 1240, 1243 | ArcaneBoss, ThroneBoss, SewerBoss, archerBoss, CanyonBoss, AshenBoss, lernaeanhydra2, TortureHallsBoss, DarkTempleBoss, DescentBoss |
| `0x105de9c8` | 755, 809, 826, 883, 964, 998, 1121, 1122 | baalminionboss, BastionBoss, CowBoss, SiegeBoss, MarketBoss, leoricMapBoss, DemonRoadBoss, SkovosBoss |
| `0x105de9d8` | 747, 1000, 1103 | fingermageboss, siegebeastMapBoss, KanemithBoss |
| `0x105de9b0` | 743, 1104, 1105 | willowispboss, RadamentBoss, SharpToothBoss |
| `0x105de818` | 1058, 1060-1063, 1094, 1096, 1148, 1164, 1166, 1174, 1175 | ZharTheMad, WarlordOfBlood, Zhar's three minibosses, Iskatu, Rakanoth, ImperialPalaceMiniBoss, ImperialPalaceBossMinion, ImperialPalaceBoss, CityofUrehBoss, CityofUrehMiniBoss |
| (immediate) | 1044 | lernaeanhydra1 |

Port ids: `plugin/common/boss_sets.h`, the one list for the extra boss, Crushing Blow's divisor 30, the death drops and
the kill counters. Every one is a `primeevil`. KyovoshadBoss (port 1209, PD2 1192) and griswoldmap (port 770, PD2 753) are in no set, so PD2 treats
them as ordinary prime evils. Until [#3609](https://github.com/Project-Resurrected/pd2-resurrected/issues/3609) this table was read one 16-byte row off: it missed 20 bosses (those of 12
tiered maps among them) and held 20 ordinary monsters.

**D2R's preset spawn** is `0x4926b0(game, room, preset)` (`D2Game\src\Unit\SUnit.cpp`), the only callee of the room's
preset loop `0x48f190` (1.13c `0x6fd01430`: the same 0x85-0x88 uber level cases, preset ids 0x18d, 0x192, 0x10c, 0x1a,
0x10d). It calls `0x48dc50` (1.13c `0x6fd012d0`), which sends type 1 to `0x50a050` (1.13c `0x6fc67cf0`; "Preset monster
could not be added"). The preset record moved: id `+4`, x `+8`, unit type `+0x20`, y `+0x24` (1.13c `+0x14`, `+0x18`).

`OnPresetSpawn` (`plugin/core-maps/map_stats.cpp`) hooks `0x4926b0`: after the spawn, a type 1 preset in a map area
(levels 138-201, from the room) whose id is in the set gets a second spawn when slot 5 > 0. No PluginSDK service spawns
presets. PD2's wrapper also rewrites or adds presets in about 20 of its levels (PD2 ids 152-199: the dungeons, the unique maps,
the Void); that is the dungeons' and unique maps' work ([MS7](https://github.com/synpoox/pd2-resurrected/issues/221)), not slot 5.

**Game check** (Slot5, Hell, the level 95 Amazon): the log read `stats 5/5 installed: ... extra boss`. A Sewers of
Harrogath map with the Duplicated prefix (`cheat spawn t25,typ m,pre 843,inv 0`) opened with `stat 551 ... -> area slot
as 5` (value 1). `cheat goto` with x and y works only from another level, in absolute coordinates.

**Seen** ([#495](https://github.com/synpoox/pd2-resurrected/issues/495), Slot9, the level 95 Sorceress): a new Sewers map
(`sewermap1.ds1`, origin 15000,10250, boss preset at 399,311) reached by `cheat goto 109` then `cheat goto 142,15395,10556`
logged the preset spawn of monster 901 (SewerBoss) at 15399,10561, then `map area: extra boss 901 in level 142`; two
Sewer Bosses stood at the preset. The Library map can't show it: its DS1's boss preset is a `lesserhydra1` placeholder
(monpreset act 1, row 49) that PD2's wrapper replaces with doomknight3LibraryBoss, which is MS7's preset rewrite (`0x1038b990`, ported by
[#614](https://github.com/synpoox/pd2-resurrected/issues/614)).

## Map stats at a monster's death

PD2 replaces the death mode's start function (D2Game `+0xfa498`) with `0x1037a3a0`, which runs every death step and only then
calls the original, so its steps read the monster's `map` stat list. D2R's death start (`0x444f50`) first runs the cleanup
`0x448a30`, whose `0x2f7ad0` frees each stat list whose state has no `monstaydeath` (`map` has none, in PD2 too), then
drops (`0x444fbe`), and D2RLoader calls the monster-death listener after that. A stat in the list therefore reads 0 there.
The stats only a death step reads (`native_area.h`, `ReadAtDeath`: `map_glob_skirmish_mode`, `map_glob_dropbonus` and the
drop stats) go on the monster itself instead ([#3623](https://github.com/Project-Resurrected/pd2-resurrected/issues/3623)).

## [MS4e](https://github.com/synpoox/pd2-resurrected/issues/494): the unique map drop (`0x10381510`)

**The roll.** `0x103799d0`, PD2's odds-only TC rolls on a monster's death, calls `0x10381510(game, unit)` when the unit's
level passes the map-area test `0x1037c510` and `0x10375ee0` hits TC 1020 `Unique Map Monsters` (Unique 4218, Set 10:
1 in 42180), or TC 1021 `Unique Map MapBoss` (Unique 2250) when one of the death record's `+0x20`, `+0x28`, `+0x30` or
`+0x38` is set. `0x103760a0` fills those from four monster ID sets. The
[Essence audit](../../pd2/map-system-dll.md#pure-demonic-essence-and-outer-void-rewards) lists their
exact membership from the DLL initializers. The mult (`+0x50`) is 2 when the monster has `map_glob_skirmish_mode` (PD2 493) and is no map boss
(`+0x48`, which also counts `0x105debb4` and `0x105dea84`, slot 5's other two sets), else 1.

**The drop.** `0x10381510` takes `0x1036f320(unit) & 7` (the unit's seed), then for each value: the map's base code from
its level (`0x1037c880`, PD2 level in `ecx`), `0x1037ff30(game, unique, 0)` (clears the unique's bit in the game's
dropped-uniques mask at `+0x1b24`, so it can drop again), and `0x1036ebc0(code, 7, 0x83, 0, 0, 1, 3)`: quality unique,
item level 131, by the unit. The eight (PD2 unique id, the port's runtime `uniqueitems` row):

| `& 7` | PD2 level | Unique | Map |
|---|---|---|---|
| 0 | 176 | 432, row 469 | Zhar the Mad (`t51`) |
| 1 | 181 | 433, row 470 | Warlord of Blood (`t52`) |
| 2 | 183 | 436, row 473 | Fallen Gardens (`t53`) |
| 3 | 180 | 453, row 490 | Outer Void (`t55`) |
| 4 | 192 | 452, row 489 | Imperial Palace (`t54`) |
| 5 | 195 | 472, row 509 | Ureh City (`t56`) |
| 6 | 197 | 478, row 515 | Djinn's Domain (`t57`) |
| 7 | 200 | 482, row 519 | Na-Krul's Abyss (`t58`) |

Horazon's handler `0x10377ca0` also calls it, after the portal opens, when CRT `rand() % 10 < 1`.

**The port.** `MapDeathDrops` (`native_area.cpp`, [#3623](https://github.com/Project-Resurrected/pd2-resurrected/issues/3623)) rolls the TC by name on every map-area death, minions
included, with key drops' skirmish mult (1 for the TC 1021 bosses); `DropUniqueMap` draws one of the eight by the
monster's seed and drops it through `DropUniqueAt` (`uber_drops.cpp`, D2R's monster drop with the unique row forced, at
item level 131). Horazon's death calls `DropUniqueMap` on `rand() % 10 < 1`. D2R's unique roll `0x443910`
tests a forced row against the game's dropped-uniques mask too (`game+0x3638`, one bit per row, set on a drop): a second
Ureh City in one game came out normal. So `DropUniqueMap` clears the row's bit first, as `0x1037ff30` does.

**Game check** of the first port ([#494](https://github.com/synpoox/pd2-resurrected/issues/494), on Cartographer's maps; Slot9, Hell, the level 95 Sorceress; a scratch build that forced the first 12 rolls and Horazon's 10%
to hit, not committed): in a Sewers map a kill logged `unique maps: monster 0 in level 142 rolls TC "Unique Map
Monsters" 1 in 42180 x1`, then `unique drop: t54 unique row 489 ... quality 7`. Before the mask fix a second Ureh City
came out quality 2; after it a second Warlord of Blood in one game came out quality 7. In a fortified map the roll
read `x2`. `cheat mspawn summonerMap` killed in the Sewers map logged `horazon: ... red portal to level 170`, then
`horazon: 10% unique map roll hit` and a unique drop.

## [#495](https://github.com/synpoox/pd2-resurrected/issues/495): the area stats seen in game

Slot9, Hell, the level 95 Sorceress, Ruins of Viz-Jun maps (`t11`, level 144, base density 2062, packs 40-60, monster
level 87). Each map was cubed from `cheat spawn <code>,inv 3` (the console spawns straight into the cube):

- **Fortify** (magic map + `fort`, slot 4 = 50): density +30% then x0.5, 2062 -> 1340; packs 40-60 -> 20-30. Monster
  maxhp 8846 -> 17691; monster list totals `25=40 329=40 331=40 330=40 332=40 357=20 546=50`.
- **Treacherous** (magic map + `ivep`, slot 14 = 4): monster maxhp 10995 -> 21989; totals `402=4`.
- **Area level** (magic map + Worldstone Shard: cubemain row 216 came up on the 31st corruption, `+1 to Area Level`,
  slot 1 = 1): `area level +1`, and the level's monsters spawned at monster level 88, not 87.
- **Extra boss**: seen in a Sewers map (slot 5 section above).
- After Save and Exit, a new game opened a second map (`red portal to level 142, 2 opened`). An earlier run's refusal
  ("already open in this game") did not come back.
- Stat 489 (+13% physical as magic) reads 0 in the totals line by design: like PD2's `0x1038aa00`, `Apply` turns the
  phys-as-extra stats 485-489 into the element's min and max damage (489: stats 52 and 53) and never sets 489 itself.

The skirmish mult (slot 4, x2 rolls) stays 1 for the map bosses and their minions, as PD2's `+0x48` does, for the
key rolls as well as the unique map roll ([#529](https://github.com/synpoox/pd2-resurrected/issues/529)): every TC roll in
`0x103799d0` takes `+0x50`.

