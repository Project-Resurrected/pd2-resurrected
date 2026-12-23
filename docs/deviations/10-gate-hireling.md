# Deviation list: gate patterns for hireling

Part of the [deviation list](README.md). How the rows work: [gate patterns](10-gate-patterns.md).

| Deviation | Gate |
|---|---|
| Greiz no longer offers the Holy Freeze Act 2 mercenary | `hireling.100/10/*.Seller` `hireling.100/10/*.Act` |
| Hireling descriptions: D2R's hirelings keep D2R's HireDesc | `hireling.*.hiredesc` |
| Hireling ids 30 to 38: PD2's Ascendant and second Rogue Scout set are at ids 39 to 47 | `hireling.*.[*]` |
| PD2 hireling columns WType1 and WType2: the weapon rule is D2R's monstats `rightArmItemType` and `leftArmItemType` | `hireling.*.wtype1` `hireling.*.wtype2` |
| Classic columns D2R's tables dropped (Beta, Expansion, charstats tot and Percent*, objects SpawnMax to Flicker, objgroup Offset, SHRINES, WELLS, overlay Dir and Open, levels EntryFile, montype strsing, monstats2 Heart and BodyPart, monumod fInit, pettype idx, superuniques EClass, hireling Share, Head, Torso, Weapon and Shield, skilldesc ListPool, str mana and unnamed columns) | `hireling.*.share` `hireling.*.head` `hireling.*.torso` `hireling.*.weapon` `hireling.*.shield` |
