# Deviation list: gate patterns for pettype

Part of the [deviation list](README.md). How the rows work: [gate patterns](10-gate-patterns.md).

| Deviation | Gate |
|---|---|
| The Light Ascendant's HUD portrait is its own icon (`ruff_a4_light`), the Dark Ascendant's `ruff_a4_portrait` | `pettype.hireable.mclass4` `pettype.hireable.micon4` |
| The vines' and the Shadow's labels among the pet icons are strings of their own | `pettype.vine.name` `pettype.vine2.name` `pettype.shadowwarrior.name` |
| Classic columns D2R's tables dropped (Beta, Expansion, charstats tot and Percent*, objects SpawnMax to Flicker, objgroup Offset, SHRINES, WELLS, overlay Dir and Open, levels EntryFile, montype strsing, monstats2 Heart and BodyPart, monumod fInit, pettype idx, superuniques EClass, hireling Share, Head, Torso, Weapon and Shield, skilldesc ListPool, str mana and unnamed columns) | `pettype.*.idx` |
| Skeleton Archers show D2R's skeleton icon among the pet icons | `pettype.skeletonarcher.baseicon` |
