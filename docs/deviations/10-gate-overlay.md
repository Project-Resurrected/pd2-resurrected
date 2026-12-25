# Deviation list: gate patterns for overlay

Part of the [deviation list](README.md). How the rows work: [gate patterns](10-gate-patterns.md).

| Deviation | Gate |
|---|---|
| Classic columns D2R's tables dropped (Beta, Expansion, charstats tot and Percent*, objects SpawnMax to Flicker, objgroup Offset, SHRINES, WELLS, overlay Dir and Open, levels EntryFile, montype strsing, monstats2 Heart and BodyPart, monumod fInit, pettype idx, superuniques EClass, hireling Share, Head, Torso, Weapon and Shield, skilldesc ListPool, str mana and unnamed columns) | `overlay.*.dir` `overlay.*.open` |
| PD2-only overlays draw D2R stand-ins | `overlay.*.character` |
| Blood Warp uses D2R's Teleport sprite in Legacy | `overlay.blood_warp.Filename` |
| Teleport debuff uses D2R's Teleport sprite in Legacy | `overlay.teleport_debuff.Filename` |
| Sacrifice's explosion overlay has a separate Legacy sprite name | `overlay.sacrifice_explosion.Filename` |
