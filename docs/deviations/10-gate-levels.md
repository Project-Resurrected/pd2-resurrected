# Deviation list: gate patterns for levels

Part of the [deviation list](README.md). How the rows work: [gate patterns](10-gate-patterns.md).

| Deviation | Gate |
|---|---|
| PD2's level types, their DT1 files and the PD2-only presets' Dt1Mask: D2R's lvltypes are kept | `levels.*.leveltype` |
| Classic columns D2R's tables dropped (Beta, Expansion, charstats tot and Percent*, objects SpawnMax to Flicker, objgroup Offset, SHRINES, WELLS, overlay Dir and Open, levels EntryFile, montype strsing, monstats2 Heart and BodyPart, monumod fInit, pettype idx, superuniques EClass, hireling Share, Head, Torso, Weapon and Shield, skilldesc ListPool, str mana and unnamed columns) | `levels.*.entryfile` |
| Butcher's Lair map event | `levels.butcher event map.*` |
| Uber Ancients (`uba`, level 168, cube row 1498) | `levels.uber ancients.*` |
| PD2's map and uber levels that stay cut: the Monastery Map Basement (153), PD2's Pandemonium Finale, and their lvlprest rows (Mesa, Palace and the Monastery Map are back at levels 229-231, lvlprest 1154-1156, #2329; the three Necropolis levels and Lucion's arena and vault are back at 224-228, lvlprest 1149-1153, ([#2369](https://github.com/synpoox/pd2-resurrected/issues/2369))) ([#1231](https://github.com/synpoox/pd2-resurrected/issues/1231)) | `levels.monastery map basement.*` `levels.pd2 pandemonium finale.*` |
| Necropolis Void's fourth monster is `voidKnightCorridor`, monstats' own case (D2R keys monsters case-sensitively), where PD2 writes `voidknightCorridor` ([#2369](https://github.com/synpoox/pd2-resurrected/issues/2369)) | `levels.necropolis void.mon4` `levels.necropolis void.nmon4` `levels.necropolis void.umon4` |
| Names PD2 ends with a stray space: Palace Cellar Level 1's waypoint and entrance, Immortal King's Soul Cage | `levels.Act 2 - Basement 1.LevelName` `levels.Act 2 - Basement 1.LevelWarp` |
| levels `DrawEdges` is 0 in every PD2-only area of Act 5 (every shipped one that sets it, incl. Zhar Library, Lucion Vault, Halls of Torture Map), so no floor is drawn past a map's edge | `levels.ashen plains map.drawedges` `levels.zhar *.drawedges` `levels.lucion vault.drawedges` `levels.demon road map.drawedges` `levels.imperial palace map.drawedges` `levels.halls of torture map.drawedges` `levels.imperial boss map.drawedges` `levels.ureh city map.drawedges` `levels.nemyr monastery map.drawedges` `levels.na-krul's abyss map.drawedges` `levels.kyovoshad map.drawedges` `levels.tomb event map.drawedges` `levels.poisoned well map.drawedges` `levels.dark temple map.drawedges` `levels.descent map.drawedges` |
| Maps that overlap in the world have their own automap `Layer` | `levels.outer void map.layer` `levels.poisoned well map.layer` `levels.descent map.layer` |
| PvP: PD2's PvP Map, Pvp Map 2 and BR Arena, and every PvP rule | `levels.pvp map.*` `levels.pvp map 2.*` `levels.br arena.*` |
| Guild halls (Guild 1 to 5) | `levels.guild ?.*` |
