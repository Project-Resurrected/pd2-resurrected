# Map cube recipes (#1306, part of #1303)

Table edits only: `cubemain.txt` (65 rows appended under the existing Catalyst rows), `misc.txt` (`upmp`, `fort`), and the orb strings. Art for the two orbs was already in place (#1292).

Shared choices:
- Maps are Cartographer items (`t1m`, `t2m`, `t3m`). A recipe that changes a map's quality (orbs) uses `usetype,<quality>`, which makes a new random map of the same type and tier. Heroic, corrupt and fortify use `usetype,rar,mod`, which keeps the map and adds the mods, so the affixes and the stats of earlier recipes stay and stack (d2r-tools `docs/cartographer/tables.md`, "Map level on the item"). Never `useitem` with a mod on a map (it breaks misc items).
- No recipe outputs a magic map. Maps never roll magic, so PD2's rows that need a magic map (scour, reroll, 3-to-1) match nothing, and its rows that upgrade or make one work on normal maps instead (#3730). The orb strings do not mention magic maps.
- PD2's stat ids are +53 here: `corruptor` 361 is 414, heroic 458 is 511.
- Refusal rows (op 30) stand directly before the first real row of their group and stop a normal map from taking a heroic or corrupt ingredient, as the Catalyst row does. core-events runs them (`cube_ops.cpp`): the first enabled op-30 row whose inputs all match ends the transmute with nothing made. Fortify is the exception: PD2's three fortify refusal rows are left out, so a normal map takes an Orb of Fortification (#1400).
- Normal maps with equal stats stack to 50 (#1328); rare maps never stack. A recipe takes several maps of one kind with one line and `qty=N` (for example `t1m,nor,qty=3`), and `numinputs` is the summed qty, as in the rune and gem recipes. core-rules counts a stack as its quantity, so one stack of 3 or more, or separate maps, match; the unused leftover is remade by `cube_stacks` and keeps its Area Level. Separate `qty=1` lines of the same type do not match.

## Orbs (PD2 rows 3-20, 1965-1976, 2161-2163)
Per tier, each plain orb row is followed by its imbued row (`urma`, `rrra`, `irra`, `irma`, PD2 1965-1968):
- Angelic (`upma` + rune + perfect gem) and imbued `urma`: normal to rare.
- Horadrim (`rera` + rune + perfect gem) and imbued `rrra`: reroll a rare.
- Zakarum (`imra` + jewel + rune) and imbued `irra`: normal to rare.
- Arcane (`imma`) and imbued `irma`: a new normal map of the same tier. It outputs `t1m,nor` / `t2m,nor` / `t3m,nor`, because `usetype,nor` on a normal map hands back the same map.
- Orb of Destruction (`scou`): rare back to normal.
Changed: every orb row refuses a corrupted map (op 18, `corruptor` 414 equal to 0), as in PD2.

## Tier upgrade (PD2 rows 21-34)
Three same-tier normal maps plus `upmp` give one next-tier normal map, for T1 to T2 and T2 to T3. PD2 lists seven input shapes per tier for its stack layouts; one row per tier with `qty=3` covers them, because a stack of 3 or more matches (#1324).

## 3 to 1 (PD2 rows 2125-2139)
Three normal maps of a tier (one stack of 3 or more works) give one normal map; three rare (separate items) give one rare, and three dungeons one dungeon. Changed: PD2's T1 normal row has an input with no `nor` quality (a bug); the port's rows name `nor` for all three tiers. PD2's disabled duplicate rows are not ported.

## Heroic (PD2 rows 202, 204)
Rare map plus `std`: gated on `heroic` 511 equal to 0 (op 18), so a second `std` is refused; adds the `heroed` flag, +20% magic find, +20% gold, +20% density, +10% experience (PD2's values). Refusal row for normal maps first.

## Corrupt (PD2 rows 203, 205, 211-221)
A single roll row (map + `wss`, `corruptor` 0) adds a random `corruptnum` from 1 to 3000 and returns the shard. The op 16 rows set the `corrupt` mark and add 3001 to `corruptor`, above all recipe thresholds. The stat has 12 save bits (maximum 4095), so the full sum may exceed its saved range. T1 to T3 each have 11 thresholds from 270 to 2970 in steps of 270. T4 has ten from 300 to 3000 in steps of 300 and ends at res-all-max (mark 87). Ported outcomes (PD2's `corrupt` marks 78-88, with PD2's per-tier ranges): deadlystrike (`map-mon-deadlystrike`, density, experience), nofreeze-hp (`map-mon-nofreeze-hp%`: cannot be frozen and monster life, density, experience), swing-cast (its penalty stops at -20%, #4090), damageresist, speed-all, mag-gold, density, arealevel, monster rarity (`map-glob-monsterrarity`), res-all-max and dropjewelry (`map-mon-dropjewelry`: Jeweler's drop, [#1318](https://github.com/synpoox/pd2-resurrected/issues/1318)). Monster rarity is also on swing-cast, damageresist, speed-all, mag-gold and res-all-max (10-15 on T1, 15-20 on T2 and 20-25 on T3 and T4). Swing-cast and speed-all are one property with one roll (`map-play-swing-cast`: attack and cast speed; `map-play-speed-all`: those and movement speed). Rolls 2971 to 3000 make one of the eight unique maps instead (`m33`-`m40`, on T1 to T3 maps).

## Fortify (PD2 rows 1917-1922)
Any map plus `fort` (#1400: a normal map too, and a stack of normal maps gives one fortified map and returns the rest, as the orb rows do; fortified maps do not stack, #3902; PD2 refuses a normal map): +100% monster life, +40% monster damage (magic +20%), -50% density, +100% experience and +100% chance to drop additional items ([#1317](https://github.com/synpoox/pd2-resurrected/issues/1317)) from monsters that are no map boss (a map boss gives its normal experience and has a 25% chance of the extra drop), +30% faster run/walk for the player (PD2: player velocity 30). The rows add only `map-glob-skirmish-mode` and `map-play-velocitypercent`, as PD2's do. core-events gives the rest, from the skirmish stat on the monster: the experience is a second kill award ([#3623](https://github.com/Project-Resurrected/pd2-resurrected/issues/3623)), as in PD2 (`0x10379990`).

## Anya (#1324)
Anya sells `upmp` and `fort` as PD2's Drehya does: `AnyaMin`/`AnyaMax` 1, no magic columns, price 200000 (`upmp`) and 15000 (`fort`). The vendor columns already equal PD2's `misc.txt`, so no table row changed.

## Class ear + map (PD2 rows 2186-2206, #1347)
A rare map plus one invader ear (`ivez` Amazon, `ivea` Assassin, `iveb` Barbarian, `ived` Druid, `iven` Necromancer, `ives` Sorceress, `ivep` Paladin) gives the same map with the ear's mods, kept on top of its own (`usetype,rar,mod`). The recipe is gated on `treacherous` (stat 402, PD2 276) equal to 0, so a map takes one ear. A refusal row per ear stops a normal map. PD2 has no "corrupted ear" condition: the only gate is `treacherous`. core-events already reads `treacherous` and the ear-drop stats on a map ([ms4-area-map-stats](../research/maps/ms4-area-map-stats.md)), so this is table-only.

Every row adds the class ear drop (10), +50% drop bonus (`map-drop-bonus`) and `treacherous` = 1 Amazon, 2 Sorceress, 3 Necromancer, 4 Paladin, 5 Barbarian, 6 Druid, 7 Assassin, then two more mods:
- Amazon: monster attack and cast speed +50 (`mon-cast-speed`), monster move speed +25 (`mon-speed`).
- Assassin: monster deadly strike +10, faster hit recovery +120 (`mon-deadly`, `mon-fhr`).
- Barbarian: monster damage +25%, crushing blow +20 (`mon-damage`, `mon-crush`).
- Druid: monster physical as fire +25 (`mon-phys-as-fire`), player max resists -5 (`res-all-max`).
- Necromancer: player life regen -100 (`regen`), monster physical as poison +50 (`mon-phys-as-pois`).
- Sorceress: monster physical as lightning +50 (`mon-phys-as-ltng`), player all resist -25 (`res-all`).
- Paladin: player damage reduction -5% (`red-dmg%`), monster attack rating +50% (`mon-tohit-pct`).

Changes: the ear, Heroic and corrupt roll rows take PD2's `map`, so dungeon maps too (#3738); the refusal rows stop a normal map, and for an ear a unique one. PD2's stat names map to the Cartographer catalogue as in [map-affixes](map-affixes.md); `map_mon_att` (to-hit) is `mon-tohit-pct`.

## Not ported
PD2's other dungeon and unique map rows (in the table are: a tier 3 map plus a Horadrim Scarab to a dungeon map, three dungeon maps to one, dungeon corruption, and fortify for unique maps), the `isc` and gem drop-test rows, and PD2's disabled rows (no `enabled` value). Listed in `docs/deviations.md`.
