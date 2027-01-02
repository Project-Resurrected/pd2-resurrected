# PD2's map system in ProjectDiablo.dll

Resolves [MS1](https://github.com/synpoox/pd2-resurrected/issues/216) ([#216](https://github.com/synpoox/pd2-resurrected/issues/216), map system [#143](https://github.com/synpoox/pd2-resurrected/issues/143), design
[map-system.md](../features/map-system.md)). It reads `ProjectDiablo.dll` with Ghidra (project `PD2.gpr`, AGENTS.md) to settle
what the table inventory ([#144](https://github.com/synpoox/pd2-resurrected/issues/144)) left to the DLL: which area each map item opens, the gates, how map stats reach monsters,
players and the area, how density and rarity scale, cube op 30, the event roll, and the levels the events open. It ends
with whether a D2R plugin can open a red portal to a map area. Findings only: no PD2 or Blizzard file content is in this repo.

Addresses are RVAs from the DLL's `0x10000000` base. Level ids are PD2's `levels` ids. Stat ids are PD2's
`itemstatcost` ids (the port remaps them, `merge/ids-itemstatcost.tsv`).

## Answer in brief

- **The area is data, not a DLL table.** The map handler evaluates the item's misc `len` column as an item calc
  (D2Common ordinal 10428) and uses the result as the level id. Every map row holds its level there (section 1), so the
  port reads `len` too. The `missiletype` column picks the portal object (584 `xactportal_red` for maps).
- **Gates:** Hell, character level 80+, Rite of Passage done (Hell quest 39), standing in Harrogath (level 109), and no
  map yet in this game (the game's map-event field is 0). Uber areas skip the level-80 check. Levels 152, 153 (the
  disabled Cathedral of Light) and 255 always fail.
- **Map stats are routed by the `Divide` column.** PD2 repurposes `itemstatcost.Divide` on `map_*` stats: below 1000 the
  stat goes to monsters as that vanilla stat id; `1xxx` goes to players as stat `xxx`; `2xxx` is area slot `xxx`; `3xxx`
  is phys-as-extra damage; `1024` (the default) goes to monsters unchanged. Monsters get their list on spawn, players on
  entering a map area, both as a stat list under state 198.
- **Density and rarity scale by `1 + v/100`.** They multiply the level's monster-region `MonDen` and its champion/unique
  pack min and max. Area level adds `v`. Fortify (skirmish mode) multiplies all three by `v/100` and adds fixed monster
  stats.
- **Cube op 30 blocks always.** If an op-30 row matches the cube's contents, the transmute stops and nothing is made, so
  the row shadows the rows after it. Its inputs (for example `nor` maps) decide what it blocks; stacking does not.
- **Event roll:** tiered maps only. Chance by the map's quality: rare 34%, magic 17%, normal 11%; a Catalyst Shard
  (`map_force_event`) forces one. The event is one of 9, uniform (8 when forced: no Altar of the Catalyst). Dungeons,
  unique maps, uber and PvP areas never roll.
- **Events that open areas:** the Void/Tomb event (one event: `MapEventNotifyVoid` is never used) spawns a gold portal to
  level 207. Horazon's death opens a red portal to a random tiered map of the same or the next tier, never the current
  level, and copies the map's area stats onto it.
- **A plugin can open a red portal to a map area.** D2R's portal maker (`0x432ce0` in the 93847 dump) takes the
  destination level and object 60, the red portal. It needs the same act and a level id up to 255; the port's map
  levels (Act V, 170-231, [level ids](../features/map-system.md#level-ids)) fit both. PD2's own portal objects (`OperateFn` 77) do not exist in D2R's 75-entry
  operate table, so the port uses object 60.

## 1. Opening a map

The use handler is `0x383060`, called from `0x36b9f0` with (game, player, item). Its order:

1. Refuse if the player unit's `+0x6C` word is set, or the game's map-event field (`game+0x1DF4`) is above 0. Value
   0x28 (set by the Uber Tristram cube recipe, op 28) is the one exception: it lets levels 136 and 185 open.
2. Look up the item's `ItemsTxt` record and evaluate its `len` calc (`+0xB0`) through D2Common ordinal 10428 (the item
   calc evaluator). The result is the target level. `missiletype` (`+0xFA`) is the portal object; 0 means object 60.
3. Refuse levels 152, 153 and 255 (`0x37f450`).
4. PvP arenas (157, 159, 166; `0x37c7b0`) only open from the Rogue Encampment (level 1). Cut with PvP.
5. Otherwise: refuse in Normal and Nightmare. In Hell, refuse a character below level 80 unless the target is in the
   uber set {136, 137, 161, 162, 163, 168, 185, 188, 189}. Refuse if the Hell quest record lacks quest 39 (Rite of
   Passage, the Ancients). Refuse unless the player stands in level 109 (Harrogath).
6. Uber keys whose target is in {137, 161, 168, 188} go to their own branch (uber milestone, not covered here).
7. Make the portal pair next to the player with `0x38a300` (room, x, y, level, object): it places the object, sets its
   destination and builds the return portal in the target level.
8. Route the map's stats (section 2), send the client packet 0x55 with up to 24 of them (the map tooltip in the HUD),
   and apply the area stats to the level (`0x38b4d0`).
9. Set the map-event field: unique maps get their own value (0x1E-0x24, below); otherwise the event roll (section 4).

| Map | Code | Level (`len`) | Map | Code | Level (`len`) |
|---|---|---|---|---|---|
| T1 Ruins of Viz-Jun | t11 | 143 | T2 Horazon's Memory | t12 | 142 |
| T1 Sanatorium | t14 | 167 | T2 Ruined Cistern | t16 | 174 |
| T1 Poisoned Well | t18 | 208 | T2 Halls of Torture | t17 | 193 |
| T1 Phlegethon | t21 | 145 | T2 Sewers of Harrogath | t25 | 141 |
| T1 Torajan Jungle | t22 | 148 | T2 Fortress of Aranoch | t29 | 209 |
| T1 Tomb of Zoltun Kulle | t24 | 151 | T2 Descent from Mount Arreat | t2a | 210 |
| T1 Shadows of Westmarch | t26 | 169 | T2 Throne of Insanity | t32 | 150 |
| T1 Lost Temple | t33 | 158 | T2 Pandemonium Citadel | t37 | 156 |
| T1 Ancestral Trial | t34 | 146 | T2 Canyon of Sescheron | t38 | 160 |
| T1 Fall of Caldeum | t36 | 155 | T2 Ashen Plains | t3a | 175 |
| T3 Bastion Keep | t13 | 149 | Dungeon Plains of Torment | t42 | 164 |
| T3 Royal Crypts | t15 | 170 | Dungeon Sanctuary of Sin | t43 | 171 |
| T3 Arreat Battlefield | t23 | 139 | Dungeon Steppes of Daken-Shar | t44 | 186 |
| T3 Demon Road | t27 | 191 | Unique Zhar's Sanctum | t51 | 176 |
| T3 Skovos Stronghold | t28 | 190 | Unique Warlord of Blood | t52 | 181 |
| T3 River of Blood | t31 | 144 | Unique Fallen Gardens | t53 | 183 |
| T3 Blood Moon | t35 | 154 | Unique Imperial Palace | t54 | 192 |
| T3 Kehjistan Marketplace | t39 | 147 | Unique Outer Void | t55 | 180 |
| T3 Kyovashad | t3b | 201 | Unique City of Ureh | t56 | 195 |
| Disabled Cathedral of Light | t41 | 152 (refused) | Unique Djinn's Domain | t57 | 197 |
| | | | Unique Na-Krul's Abyss | t58 | 200 |

The handler applies the area stats to every level of a multi-level map, hard-coded by entry level: Zhar 176-179,
Warlord of Blood 181-182, Fallen Gardens 183-184, Imperial Palace 192 and 194, Ureh 195-196, Djinn's Domain 197-199, and
the dungeons 164-165, 171-172, 186-187 (and the disabled 152-153). Outer Void 180 and Na-Krul 200 are one level. The
entry level is the `len` value above.

**Event-type values** in `game+0x1DF4`: 0 none yet; 9 dungeon (no event); 10 no event rolled; 11-21 the events
(section 4); 0x1E Zhar (176), 0x1F Warlord of Blood (181), 0x20 Fallen Gardens (183), 0x21 Outer Void (180), 0x22
Imperial Palace (192), 0x23 Ureh (195), 0x24 Djinn's Domain (197); 0x28-0x2D uber areas.

## 2. Map stats

**Routing.** The handler walks the item's stat list and reads each stat's `itemstatcost` record at `+0x0C`, which is
the `Divide` column. PD2 uses it as a route:

| `Divide` | Goes to | Stat applied | Examples |
|---|---|---|---|
| 0 | nothing, except stat 500 `map_force_event`, which forces an event | | |
| 1-999 | monster list | the vanilla stat whose id is the value | `map_mon_firemindam` 48 -> `firemindam`; `map_mon_ac%` 16 -> `item_armor_percent` |
| 1024 (default) | monster list | the stat itself | `heroic`, `corrupted`, `corruptor`, `map_defense` (no effect on monsters) |
| 1000-1999 | player list | stat `Divide - 1000` | `map_play_magicbonus` 1080 -> `item_magicbonus` |
| 2000-2999 | area list | slot `Divide - 2000` | `map_glob_density` 2000 -> slot 0 |
| 3000-3999 | phys-as-extra handler | | the five `map_mon_phys_as_extra_*` |

The 1-999 band holds 57 stats (every `map_mon_*` stat except the five phys-as-extra ones, and the six class ear-drop stats), 1xxx the 22 `map_play_*`
stats, and 2xxx the 25 `map_glob_*` stats plus `treacherous` and `phasing`. The port must keep these `Divide` values, or carry the routing in a table of
its own.

**Area slots** (`game+0x2630`, 8 bytes each: slot, value):

| Slot | Stats | Effect | Read by |
|---|---|---|---|
| 0 | `map_glob_density` | level `MonDen` x (1 + v/100) | `0x38b4d0` |
| 1 | `map_glob_arealevel` | area level + v | `0x38b4d0`, `0x2fc400` |
| 2 | `map_glob_monsterrarity` | champion/unique pack min and max x (1 + v/100) | `0x38b4d0` |
| 3 | the nine `map_glob_add_mon_*` | one more monster group: v is the monstats id (13 groups at most) | `0x38b4d0` |
| 4 | `map_glob_skirmish_mode` (fortify) | density and pack counts x v/100; monsters +100 `item_maxhp_percent`, +40 `damagepercent`, +40 to each of the four elemental masteries, +20 `passive_mag_mastery`, and `map_glob_skirmish_mode` (493) = v | `0x38b4d0` |
| 5 | `map_glob_extra_boss` | extra boss | `0x38bfc0` |
| 6 | `map_glob_dropcorrupted` | v% chance a drop is corrupted | drop hook `0x372180` |
| 7-9, 15 | boss drop stats (skillers, corrupted unique, uber mats, puzzle box, facet, treasure) | boss drops | not read here |
| 10 | `map_glob_sundermonsters` | (also the Horazon entry, section 4) | not read here |
| 11 | `map_glob_dropsocketed` | v% chance a drop gets sockets | drop hook `0x372180` |
| 12 | `map_glob_dropbonus` | monsters get `map_glob_dropbonus` (273) = v | `0x38b4d0` |
| 13 | `map_glob_dropethereal` | v% chance a drop is ethereal | drop hook `0x372180` |
| 14 | `treacherous`, `phasing` (ear recipes) | monsters +100 `item_maxhp_percent` and `treacherous` (276) = v | `0x38b4d0` |

**Where the area slots land.** `0x38b4d0` (game, level, first) writes D2Game's monster region of that level
(`game+0xF0 + level*4`): `+0x2B8` `MonDen`, `+0x2BC` and `+0x2BD` the boss (champion/unique pack) min and max, `+0x14` the
13 monster groups, `+0x2DC` and `+0x2E0` the monster level. Those are the same fields D2R fills from the `levels` row
(`MonDen`, `MonUMin`/`MonUMax`, `mon1`-`mon25`, `MonLvlEx`), so the port can scale them where D2R builds a level's
monster region. Density's multiplier is also kept in `game+0x262C`. Slots 4, 12 and 14 add stats to the monster list only
on the first call.

**Monsters.** On spawn (`0x38af90`, called from `0x371590` and `0x371c30`), a monster in a map area (levels 137-210,
not the guild halls 202-206; `0x37c510`) gets the monster list. A monster whose monstats `Align` byte (`+0x4C`) is set
(allies, neutral) gets an empty list. The list is applied by `0x38aa00` as a stat list under state 198. Two cases are
rewritten on the way:

- `item_maxhp_percent` multiplies the monster's current `maxhp` by `v/100` directly.
- Phys-as-extra (stats 432-436, extra elemental damage equal to a share of the monster's physical damage) adds elemental damage computed from the monster's `mindamage` and `maxdamage`: fire 48/49,
  lightning 50/51, magic 52/53, cold 54/55 with length 25, poison 57/58 with length 125.

**Players.** A hook on the player's level change (`0x38b000`) applies the player list under state 198 when the new level
is a map area, and removes state 198 and state 212 when it is not.

## 3. Cube op 30

Two functions decide it. `0x365fe0` collects the candidate rows for the cube's contents. Every other op must pass its
filters there (difficulty, class, input count, and a stackable-item check); op-30 rows skip them. `0x366f40` then walks
the candidates in order. The first row whose inputs fully match (`0x364e30`) is used, and if that row's op is 30, the
function returns without making anything. Op 31 calls `CubeFunctions.cpp` (`0x3669b0`) instead.

So op 30 is **block always**: a matching op-30 row ends the transmute. It narrows by its inputs, as the inventory's first
reading said (`nor` maps for heroic, corrupt, fortify, Catalyst and ears; `uni` maps for ears). Whether the input is a
stack does not matter. D2R passes unknown ops, so without a plugin an op-30 row would run as a recipe ([MS5](https://github.com/synpoox/pd2-resurrected/issues/220)).

## 4. Map events

**Roll** (in `0x383060`, after the stats). Tiered maps only: the roll is skipped when the level is in the dungeon set
{152, 153, 164, 165, 171, 172, 186, 187} (they get 9), the unique-map set {176-184, 192, 194-200}, the uber set or the
PvP set.

- Chance: rare (and any other quality) 34%, magic 17%, normal 11%, by the item's quality. A map carrying stat 500
  `map_force_event` always rolls.
- Pick: up to 40 draws of `rand() % 12`; the first draw that names an event wins, so each of the 9 events has an equal
  chance (8 when forced, which skips the Altar of the Catalyst).

| Draw | Value | Event | Notify string | What spawns |
|---|---|---|---|---|
| 0, 3, 7 | | none, draw again | | |
| 1 | 11 | Shadow of Mendeln | `MapEventNotifyMendeln` | monster 922 `nihlathakMap` |
| 2 | 12 | Horazon | `MapEventNotifyHorazon` | monster 919 `summonerMap` |
| 4 | 14 | Dark Wanderer | `MapEventNotifyDarkWanderer` | monster 921 `darkwandererMap`, up to 3 |
| 5 | 15 | Treasure Fallen | `MapEventNotifyTreasure` | monster 945 `treasurefallenMap`, up to 3 |
| 6 | 16 | Spire of Darkness | `MapEventNotifyTainted` | object 593 `TaintedSunMapEventAltar` and three object 374, then waves of 993-995 (`shadowofhate`, `shadowofterror`, `shadowofdestruction`) |
| 8 | 18 | Gheed | `MapEventNotifyGheed` | monster 147 `gheed` and object 594 `empty_eventmarker` (invisible, AutoMap 1499) at its spot |
| 9 | 19 | Altar of the Catalyst | `MapEventNotifyShard` | object 611 `ForceShardAltar` |
| 10 | 20 | Corrupted Heroes (invaders) | `MapEventNotifyInvaders` | monster 1182 `InvaderPortal`, up to 3 |
| 11 | 21 | Void / Tomb | `MapEventNotifyTomb` | object 586 `xactportal_gold` to level 207, and object 594 |

Value 13 (Butcher's Lair, `MapEventNotifyButcher*`, level 173) and 17 are never drawn: Butcher is disabled, as [#152](https://github.com/synpoox/pd2-resurrected/issues/152) says.

**When it spawns** (`0x36fef0`, run as rooms of a map area activate). The event waits for the level's progress:
`progress = region[+0x04] x 100 / constant(level)`, where the constant is a hard-coded per-level switch (`0x38b1d0`). For
the tiered maps it is 120-280 (for example Arreat Battlefield 139: 240, Phlegethon 145: 270, Lost Temple 158: 120);
unknown levels use 200. `region[+0x04]` counts the level's rooms activated so far: 1.13c D2Game's room monster spawn
(`0x6fc67a20`, which PD2's spawner wraps and calls last) first calls `0x6fc66cd0`, which adds 1 to it
([MS8](https://github.com/synpoox/pd2-resurrected/issues/222)). So the constant is a room count,
about the rooms a full clear makes. The port's `MapRooms` (`plugin/common/event_roll.h`) holds all 26 by native level (#4129).

- One-shot events (Mendeln, Horazon, Gheed, Altar, Void/Tomb): spawn once when `rand() % 100 + progress > 140`.
- Dark Wanderer and Treasure Fallen: the n-th of 3 spawns when `n x 25 < progress` and `rand() % 100 < 25`.
- Invaders: the n-th of 3 when `25 + (n-1) x 20 < progress` and `rand() % 100 < 25`.
- Spire of Darkness: the altar spawns with a 20% roll once `region[+0x04] > 15`; its waves follow, and at progress above
  90 `0x36eb30` runs.

The spawn point is the activating room's centre. Each spawn sends the notify string (client message).

**The altars** ([#504](https://github.com/synpoox/pd2-resurrected/issues/504), [#505](https://github.com/synpoox/pd2-resurrected/issues/505)). Both use PD2's operate 79 (`0x3aa460`; PD2's
operate table is filled in `0x36c320`: 77 `0x3a9780`, 78 `0x3aa270`, 79 `0x3aa460`, 80 `0x3aa670`). `game+0x2628` is
the event's state:

- Altar of the Catalyst (event 19): the spawn places object 611 by the spot search, state 1. The first use sets the
  altar's mode 1, adds its open event and spawns monster 1064 `GuardianOfFate` 10-29 subtiles from it (40 tries, spot
  size 2), state 2. Its death (`0x378080`, event 19 and state 2) sets state 3 and kills the `GuardianOfFateClone`s
  (1065) around it; the guardian's AI (`0x35a6b0`) summons them. The next use sets mode 3 and drops 2 or 3 `iwss`
  (Catalyst Shard) by the altar at item level 90 (`0x36ebc0`), state 4.
- Spire of Darkness (event 16): the altar goes at a random point of the room (`0x389ea0`), then the spot search; fog
  object 374 at (x+2, y), (x, y+2) and (x-1, y-1); state 1. The use sets the altar's mode 1, darkens the level's act
  (`0x37dc70`: packet 0x53, D2's Tainted Sun) and plays sounds 0xa78 and 0x24 to the user's level (`0x37f240`), state 2.
  While the state is 2-49 each room activation draws `rand() % 6`: 1, 2 or 3 spawn a group of 993, 994 or 995 (MinGrp to
  MaxGrp read from the monstats record, +0x2f and +0x30: 3-6, 8-14, 1) at the room's centre +- 5 (spot size 10).
  A shadow's death step (`0x378170`, class 993-995, state 2-49) rolls `rand % 0x960 < 1000 / (MinGrp + MaxGrp)` and
  drops a Pandemonium key by it (`0x36ebc0`): 993 Hate `pk2`, 994 Terror `pk1`, 995 Destruction `pk3`. Only a drop that
  worked counts (state + 1); past 6 counted drops (state - 2 > 5) it runs `0x36eb30`. The port rolls on the monster's
  seed and drops at the monster, not through PD2's spot search ([#1582](https://github.com/synpoox/pd2-resurrected/issues/1582)).
  `0x36eb30`, past progress 90 or those 6 keys: state 50, the darkness lifted (`0x37dc70` with 0), sound 0x26d for the level's players
  (`0x37f240`, packet 0x2c), and every 993-995 in the game killed without drops (`0x356e00`; it reads only the first
  monster of each of the 128 lists at `game+0x1320`).

The objects go through `0x38a060`, which spawns an object in mode 0 (it passes `type != 2` as the mode) and sets
bits `0x3000000` of its unit flags.

**Void / Tomb** (event 21): the spawn places object 586 `xactportal_gold` by the spot search, then `0x38a1f0` places
another 586 in level 207 at its spot (`0x38a000`) and `0x38a510` links the two both ways; object 594 marks the spot.

**Horazon** (`0x377ca0`, on `summonerMap`'s death while the event is live). It builds a pool from three hard-coded level
lists, which match the misc `len` tiers exactly:

- T1 {143, 145, 146, 148, 151, 155, 158, 167, 169, 208}
- T2 {141, 142, 150, 156, 160, 174, 175, 193, 209, 210}
- T3 {139, 144, 147, 149, 154, 170, 190, 191, 201}

Three flags on the event context pick the lists: T1 and T2, T2 and T3, or T3 alone. That fits the wiki's "same or higher
tier". The flags are the dying monster's level: `0x3760a0` sets them when it is in the T1 set (`0x105deb18`), the
T2 set (`0x105debf4`) or the T3 set (`0x105deb08`), the same sets the pool is built from ([MS9](https://github.com/synpoox/pd2-resurrected/issues/223)). The handler
runs only while the event is Horazon's and `game+0x2628` is 1, which its portal raises, so once per game. It draws a
level other than the current one, adds an area entry (slot 10, value = the level), applies the area stats to that
level (`0x38b4d0` with first = 0, so no monster stats are added again), and opens a red portal (object 60) to it at
the monster (`0x38a300`). With a 10% roll it calls `0x381510`, the unique map drop
([ms4-area-map-stats.md](../research/maps/ms4-area-map-stats.md)). Then it drops from treasureclassex rows 54-56 (`Map Tier
1`, `Map Tier 2`, `Map Tier 3`; `0x37f430` adds the row to the compiled TC base): 3, 2 and 1 picks in a T1 map, 1, 3
and 2 in T2, 1, 2 and 3 in T3, through 1.13c's TC drop (`0x30f120`).

**Void / Tomb.** One event. `MapEventNotifyVoid` has no code reference, so there is no separate Void event or Treasure
Vault: the gold portal leads to level 207, "The Bitter Depths", whose treasure classes are `Map Void`, `Map Void2` and
`Map Void3`.

**No events at all** spawn in the uber areas and unique-map areas (the set at RVA `0x5def44`).

## 5. A red portal from a D2R plugin

D2R's portal maker `0x432ce0` (game, unit, room, x, y, destLevel, &object, objectId, 0, 1), from the toolkit's
[address notes](https://github.com/synpoox/d2rAI-toolkit/blob/ce0a3174ec1ca7c08a1d27d54e63ab1aa9e844d3/knowledge/d2r-93847-addresses.md), is the
counterpart of PD2's `0x38a300`: it places the portal object, sets its destination and places the return portal.
Object 60 is the red portal. D2R's limits that apply ([toolkit `engine-limits.md`](https://github.com/synpoox/d2rAI-toolkit/blob/ce0a3174ec1ca7c08a1d27d54e63ab1aa9e844d3/knowledge/engine-limits.md)):

- Portals link levels **within one act**. Harrogath and all map areas are Act V.
- The destination setter `0x34e9d0` keeps one byte. The port's map-area level ids (170-231) are below 256.
- PD2's portal objects (584 red, 585, 622 for keys) use `OperateFn` 77, past the end of D2R's 75-entry operate table.
  The port uses object 60, or its own object with a function written into a free operate slot (slot 60 is null).

Reimagined's cube output `Red Portal,lvl=<id>` shows the same route reaching Act V levels ([#145](https://github.com/synpoox/pd2-resurrected/issues/145)). Not tested here: no
plugin in this repo calls `0x432ce0` yet.

## 6. Readers of the dungeon and unique map values

[MS7b](https://github.com/synpoox/pd2-resurrected/issues/499), read in Ghidra: `FindDisp 0x1df4` over ProjectDiablo.dll
lists every instruction on the field; these are the ones that test 9 or 0x1E-0x24. Monsters are PD2 `hcIdx` (the port's
id is 17 more), levels PD2 ids. Most readers are entries of the monster-death switch `0x10378d80` (keyed on the dead
monster's class), which PD2's death handler `0x1037a330` calls. Its context is: +0 game, +8 the monster, +0xC the
killer's player (when a player), +0x14 the uniqueitems table, +0x5C an item code for the drop helper `0x1036ebc0`
(code, quality, item level). `0x1038a300` (x, y, level, object) is the portal at the body with its return portal.

| Value | Reader | When | What it does | Port |
|---|---|---|---|---|
| 0x1E Zhar | `0x10376ea0` | ZharTheMad (1058) dies, `game+0x262a` < 4 | sets +0x262a to 4; gold portal (586) to Harrogath; a magic Grand Charm (`cm3`, quality 4) at item level 99 with its prefix forced: `0x102e5110` takes the (`rand()` % 21)th row of the set `0x105deb88` (filled by `0x1019a0c0`: one-based magicprefix ids 430-432, 442-444, 454-456, 466-468, 478-480, 490-492, 502-504, which are the txt's data rows of those numbers since the compile drops the `Expansion` row: the grand charm skill tabs), passed as the drop's prefix (1.13c request +0x68) | yes ([#531](https://github.com/synpoox/pd2-resurrected/issues/531)) |
| 0x1E | `0x10376dc0` | a mini-boss (1061-1063) dies, +0x262a < 4 | 1 in 2: the same charm at item level 90, its prefix forced the same way | yes ([#531](https://github.com/synpoox/pd2-resurrected/issues/531)) |
| 0x1E | `0x103aa670` (object operate 80, table slot 0x140) | Zhar's seals (`zharportal_blue` 598, `zharportal_red` 599) and `ZharTomeObject` 600 are used; any other event refuses (the player's sound 0x13) | an open portal warps through the portal operate `0x103a9780`; a tome not yet read (mode 0) finds a blue portal in the player's rooms (`0x1038d3a0`), else a red one, and opens it (mode 1, event 1 after its FrameCnt1 frames); a blue one steps +0x262a 0 -> 1 -> 2, the red one to 3 (if below); sounds 4704-4706 (`zhar_intro1`-`3`) for the steps and 4707 (`zhar_book`) for every tome, to the level's players (packet 0x2c, `0x1037f240`) | yes ([#531](https://github.com/synpoox/pd2-resurrected/issues/531)) |
| levels 176-179 | `0x1038bfc0` (preset rewrite, no event test) | Zhar's placeholders: in the hub (176) objects 601-603 (`preset_placeholder_A`-`C`); in the wings (177-179) 601 and 602 | the hub's get an open blue portal (598), linked both ways (`0x1038a510`, mode 2) to a new open blue portal at spot 11 of wing 177, 178 or 179 (`0x1038a1f0`); in a wing, 601 gets a closed portal linked one way to an `empty` marker (587) in the hub: red (599) in the wing `game+0x7c` % 3 picks, to the hub's spot 0, else blue (598) to its spot 11 plus (-0x19, 0xf), (-0x19, -0x19) or (0xf, -0x19); 602 gets the tome (600) | yes ([#531](https://github.com/synpoox/pd2-resurrected/issues/531); trips are warps) |
| map levels | `0x1038b990` (from `0x1038bfc0`; no event test but level 185's) | a monster preset of a map level (`0x1037c510`: 0x89-0xd2 but 0xca-0xce) | the boss swap: `lesserhydra1` (738) becomes the level's boss in about 45 levels (192's case is dead code: `0x1038bfc0` spawns its 0x47c on a free spot, `0x1038a0d0`, keeps it in +0x2600 and returns 0) (e.g. 176 ZharTheMad 1058; 177-179 his mini-bosses 1062, 1063, 1061; 167 doomknight3LibraryBoss 997), `lesserhydra2`/`3` (739/740) in 144 and 182; 891 in 183 is dropped (returns 0). In 185 with value 0x29, `lesserhydra1` rolls `rand()` % 20 < 1 for each prime (704, 705, 709) whose bit (2, 4, 8 in `game+0x2628`) is unset (the opening `0x10383060` sets +0x2628 to 0), `lesserhydra2` takes the first unset one, and one that places none is dropped. `0x1038bfc0` rewrites levels 194-196 itself first (Ureh 1171/1172/1175, Nemyr 1174; 194's bosses 1168/1166/1164 it spawns itself, `0x1038a060` and `0x1037cd00`, and keeps in +0x2600-0x260c) | yes ([#614](https://github.com/synpoox/pd2-resurrected/issues/614)) |
| 0x1F Warlord | `0x10376fb0` | WarlordOfBlood (1060) dies | gold portal; 2-3 random uniques (any with flags, rarity and level 1-99) at item level 99; kills the `demonpillar`s (1057) in his room and the rooms next to it | yes (MS7c; the monster's item level) |
| 0x1F | `0x1036fef0` (room activation) | a room of level 182 that overlaps x 0x5a10-0x5a88, y 0x25c2-0x263a (subtiles, `0x1037d900`) | the room gets no monsters (the arena) | yes (MS7c) |
| 0x20 Fallen Gardens | `0x103774f0` | Iskatu (1094) dies | gold portal; one of the eight Rainbow Facets (unique records 392-399) at item level 99 (`0x103841d0`) | yes |
| 0x20 | `0x10377490` | Rakanoth (1096) dies | red portal (584) to level 184, the Diamond Gate | yes |
| 0x21 Outer Void | `0x10379170` (every death, after the switch) | a monster in one of three PD2 boss sets dies | three steps in `game+0x2628`, each needing a death from the next set (`0x105deb54`, `0x105dea4c`, `0x105debcc`, filled by `0x10199350`, `0x10199430`, `0x10199510`): twice a ghostly portal (585) at the body linked to an `empty` marker (587) at the level's origin (levels `OffsetX/Y` x 5) plus (485, 930), then (845, 590); then the gold portal to Harrogath; each step drops a normal item at item level 130, one of `0x105debc4`'s nine (`0x10199d50`: `dcho`, `dcso`, `dcbl`, `rtmv`, `rtmo`, `cm2f`, `lucb`, `lucc`, `lucd`; `0x1037a420` is the list's index) | yes ([#532](https://github.com/synpoox/pd2-resurrected/issues/532); in-level link, item level) |
| 0x21 | `0x10371590` (a monster brought back with its room) | the monster store's +0x4c is 0xd5, which `0x10371520` writes when a monster with state 213 is stored | gets state 213's list again: +5 stat 25 (damage %), +10 stats 329-332 (masteries) | kept instead: its room is not released ([#532](https://github.com/synpoox/pd2-resurrected/issues/532)) |
| level 180 | `0x1038bfc0` (preset rewrite, no event test) | the Outer Void's placeholders: monsters 738-740 (`lesserhydra1`-`3`), objects 601-603 (`preset_placeholder_A`-`C`) | a monster becomes a random boss of `0x105df4cc`, `0x105df3c4` or `0x105df544` (the three death sets' ids; `rand()`), at 200/175/150% max life, it and its minions with state 213's list; an object gets a red portal (584) linked to an `empty` marker at the level's origin plus (0x18, 0x43), (0x41, 0x86) or (0xa6, 0x2c) tiles | yes ([#532](https://github.com/synpoox/pd2-resurrected/issues/532); in-level link) |
| 0x22 Imperial Palace | `0x103775b0` | Kamyr, ImperialPalaceMiniBoss (1148), dies | red portal at the body linked to the arena's `empty` marker (`0x1038a1f0`, `0x1038a510`); a Puzzle Piece (`lpp`, quality 7) at item level 130 | portal to level 194, piece |
| 0x22 | `0x10377670` | ImperialPalaceBoss (1166) dies | clears `game+0x2604` if it held him; gold portal; a Puzzle Box (`lbox`, quality 7) at item level 130 | portal, box |
| 0x23 Ureh | `0x10377270` | CityofUrehBoss (1174) dies | gold portal; 3 random uniques (as Warlord's, and the base's `gemsockets`, items +0x138, above 0) at item level 99 | yes (MS7c; the monster's item level) |
| 0x24 Djinn's Domain | none | | no reader tests 0x24; the Djinn bosses' deaths (`0x10378c30`, the archived `0x10378bc0`) do not read the field | |
| any | `0x10378c30` | DjinnLightBoss, DjinnDarkBoss (1195, 1196) or TombEventBoss (1241) dies | 60 more items of the boss's own Hell TC, by the timer `0x103727f0`: up to three per roll, a roll every 5 frames | yes, on one frame ([#3622](https://github.com/Project-Resurrected/pd2-resurrected/issues/3622)) |
| any | `0x10378c80` | NaKrulBoss (1194) dies | 3 random uniques (any row with flags, rarity and level 1-99, forced after its dropped-uniques bit is cleared) at the monster's level, with the request's ethereal flag | yes ([#3622](https://github.com/Project-Resurrected/pd2-resurrected/issues/3622)) |
| 9 dungeon | `0x1038bfc0` (preset rewrite) | placing a dungeon's boss preset (`0x2e2`) | stores the boss in `game+0x2600` and its barriers (616–619) in +0x2604-0x261c. Plains places seven at four-subtile intervals along the blocker. Sanctuary places two at (`x ± 5, y + 1`). Steppes substitutes the warp blocker. With value 9, +0x2628 0 -> 1 | yes ([#533](https://github.com/synpoox/pd2-resurrected/issues/533)) |
| 9 | `0x10377890`, `0x103778f0`, `0x10377a30` | the stored boss (SharpToothBoss 1105, willowispboss 743, RadamentBoss 1104) dies | +0x2628 1 -> 2. The stored barriers animate to mode 2 and clear collision (`0x10380590`) | yes ([#533](https://github.com/synpoox/pd2-resurrected/issues/533)) |
| 9 | `0x1038daf0` (object init) and operate 77 | `bossblocker_x`, `_y`, `_x_warp`, `_y_warp` (616–619) | init opens a late blocker when +0x2628 is 2. Operating the opened warp blocker uses the warp tile in its room | approximated. Native dungeons keep the closed blockers and live boss in their rooms. The Steppes gate reveals a red portal to Kanemith Dungeon at the cave mouth ([#533](https://github.com/synpoox/pd2-resurrected/issues/533)) |

Every unique map boss death also adds 1 to two counters in the killer's player data (+0x39d, +0x419), which PD2's
`.kills` chat command reads (`0x10361a70`); the port cuts them (docs/deviations.md). `0x102fcd60`
prints the field's value; `0x10366f40` and `0x10383060` set it.

## Pure Demonic Essence and Outer Void rewards

[#3178](https://github.com/synpoox/pd2-resurrected/issues/3178) traces both drop paths in Season 14
`ProjectDiablo.dll`. The VAs below use the archived SHA-256 `2ff6c327…60bbfb` at image base `0x10000000`.
The pinned Live DLL (`e7eec256…e903b`) has the same paths at `0x10379470` and `0x103791e0`, respectively.
Both builds were checked statically. The Live `pd2data.mpq` tables contain no `dcbl` entry in `TreasureClassEx.txt`.

The death context builder `0x103760a0` gets the corpse's room level and checks `0x1037c510` before
setting the class flags. The test accepts PD2 levels 137–210 except 202–206. The shipped areas
map to port levels 170–231 by name in `merge/ids-levels.tsv`, including the Uber areas and the
Mesa, Palace and Monastery maps. The dispatcher `0x1037a330` calls
`0x10379400` after the class-specific death handler and Outer Void step. Its later generic loot filters
do not gate this roll. The credited player is used for kill counters only. The base roll does not
scale with player count, difficulty, Fortify, magic find, or NoDrop.

| First matching class set | Death flag | Set and initializer | Pure Demonic Essence roll |
| --- | --- | --- | --- |
| Outer Void A (PD2 IDs 861, 879, 870, 893, 746, 996, 750, 915, 1242, 997) | `+0x20` | `0x105deb54`, `0x10199350` | `0x10379453`: 1 in 11 |
| Outer Void B (1026, 800, 1025, 894, 884, 963, 882, 1149, 1240, 1243) | `+0x28` | `0x105dea4c`, `0x10199430` | `0x1037947f`: 1 in 25 |
| Outer Void C (826, 998, 883, 809, 1121, 1122, 755, 964) | `+0x30` | `0x105debcc`, `0x10199510` | `0x103794e9`: 1 in 15 |
| fingermageboss, siegebeastMapBoss, KanemithBoss (747, 1000, 1103) | `+0x38` | `0x105debdc`, `0x101995d0` | `0x10379596`: 1 in 20 |

The A–C initializers load their class IDs from archived constants at `0x10450740/60`, `0x10450750/0x10450860`,
and `0x104506f0/0x104507d0`, with the remaining IDs set as immediates. The separate spawn-set initializers
`0x101c3600`, `0x101c36e0`, and `0x101c37c0` load the same values. The spawn draw
(`0x1038c203` for A) indexes the sorted set with CRT `rand() % setSize`. The port stores those lists
in the same order for spawning and step eligibility and translates the IDs by row position in the raw PD2 `MonStats.txt`, skipping the
`Expansion` divider. In Live `monstats.bin` the first word of each 424-byte row stores its runtime ID.
For example, IDs 1240–1243 select DarkTempleBoss, TombEventBoss, PoisonedWellBoss, and DescentBoss in
that order. The text table's `hcIdx` column has gaps in this range.

Each branch builds the four bytes `64 63 62 6c` and drops on residue zero from `0x1036f320(deadMonster) % N`.
Other classes receive no base Essence roll. B, C and D also independently roll the Horadrim Scarab (`scrb`) at
1 in 15, 1 in 15 and 1 in 6, also at item level 130; A has no such roll. The port makes both rolls
(`MapBossEssenceDrop`, [#3622](https://github.com/Project-Resurrected/pd2-resurrected/issues/3622)).
The DLL requests quality 7 and item level 130 for the base drop. `Misc.txt` defines `dcbl` as a stackable
Uber Blood with `unique=0`, and `ItemTypes.txt` makes `ubr` normal-only, as it does `scrb`. The port drops a normal
material at the corpse at item level 130.

After its rolls the D branch starts a loot shower of 60 `T4FinalMapBoss` items, and the three dungeon mid bosses
(willowispboss, RadamentBoss, SharpToothBoss 743, 1104, 1105, flag `+0x3c`) one of 30 `T4MidMapBoss` items. The Live
`0x10379470` starts them at `0x103796aa`. The TC index is a constant (`0x40c`, `0x40b`) plus the compiled base
(`0x1037f4a0`), so rows 1036 and 1035. The timer `0x103727f0` rolls the TC with the boss as the killer for at most three
items, then runs again 5 frames later until none are left. The port drops the whole shower on one frame
([#3622](https://github.com/Project-Resurrected/pd2-resurrected/issues/3622)).

The earlier Outer Void handler tests event `0x21` and advances only when the next A, B or C set matches.
It takes CRT `rand() % 9` (first step at `0x10379200`), starts at the ordered set's first element
(`0x1037a420`), and advances via `0x10361590` and the tree iterator `0x10295660`. The packed-code order
is `lucb, lucc, lucd, cm2f, dcbl, dcho, rtmo, dcso, rtmv`. `dcbl` is index 4, which is selected by
3,641 of the CRT's 32,768 possible outputs. Each completed step requests one normal level-130 item.
The separate base roll runs even if the step also yields Essence, and can run on an eligible death that
does not advance the step.

`UniqueItems.txt` gives the Outer Void Map a fixed 1 from `map-glob-boss-dropubermats`.
`Properties.txt` maps it to stat 211 and `ItemStatCost.txt` sets `Divide=2009`. The map opener
`0x10383060` stores it as area slot 9. The slot getter `0x1038a9e0` is called with slots 1, 5, 6,
11 and 13. The direct slot lookup from `0x1038aa00` requests slot 10, and the regional switch at
`0x1038b4d0` has no slot 9 arm. Neither reward handler reads the stat. The affix describes the event's
guaranteed pool draw and has no effect on base eligibility or odds. The port retains the routed stat
and derives the reward from the active Outer Void map and step.

## Horazon's second map: the resist rewrite

`0x1038aa70` (`0x1038ae69`), which gives a spawning monster its map stat list, looks for the area entry of slot 10. When
its value is the monster's level, the list gets minus the monster's base resist for stats 39, 43, 41, 45, 36 and 37, so
each positive resist ends at 0 and no monster there is immune. Horazon's handler writes that entry (`0x10377f43`). For a resist
of 0 or less PD2 writes the value of the stat before it, a slip the port does not copy ([#3623](https://github.com/Project-Resurrected/pd2-resurrected/issues/3623): owner decision): there
such a resist stays as it is.

## Not settled here

- Slot 5's spawn in D2R terms. [MS4](https://github.com/synpoox/pd2-resurrected/issues/219) found no reader of slots 7, 8 or 15, and slot 10 only in `0x38aa00` (Horazon) ([ms4-area-map-stats.md](../research/maps/ms4-area-map-stats.md)).

## Game check

Not run in PD2. These are static readings of PD2's DLL. A check in PD2's single player needs a level 80+ Hell character
with the Ancients done and map items, which we don't have. The port's game checks test the same behaviour instead: [MS2](https://github.com/synpoox/pd2-resurrected/issues/217)
the areas and gates, [MS5](https://github.com/synpoox/pd2-resurrected/issues/220) the recipes and op 30.
