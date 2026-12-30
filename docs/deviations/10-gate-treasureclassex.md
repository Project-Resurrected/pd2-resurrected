# Deviation list: gate patterns for treasureclassex

Part of the [deviation list](README.md). How the rows work: [gate patterns](10-gate-patterns.md).

| Deviation | Gate |
|---|---|
| PD2's `t`-code map items (t1me-t3me, unique, dungeon and PvP maps) and the Cartographer-only map affixes | `treasureclassex.*map*.*` |
| PD2's art, beta and spreadsheet columns (Source Art, Game Art, OpenBetaGfx, szFlavorText, books Namco and Completed, treasure-class totals) | `treasureclassex.*.sumitems` `treasureclassex.*.totalprob` `treasureclassex.*.dropchance` `treasureclassex.*.term` |
| Uber ingredient drops: dcso comes from treasure-class data | `treasureclassex.Diablo (H).*6` `treasureclassex.Diabloq (H).*4` `treasureclassex.Baal (H).*6` `treasureclassex.Baalq (H).*4` |
| Hell Act 1 weapon and armor treasure classes: the entry naming a missing Normal class is cleared | `treasureclassex.Act 1 (H) Weap A.Item9` `treasureclassex.Act 1 (H) Weap A.Prob9` `treasureclassex.Act 1 (H) Armo A.Item9` `treasureclassex.Act 1 (H) Armo A.Prob9` |
| Map drops of class items and shields: grimoires stand beside the other classes' items | `treasureclassex.Druid Ear Drop.Item8` `treasureclassex.Druid Ear Drop.Prob8` `treasureclassex.Paladin Ear Drop.Item5` `treasureclassex.Paladin Ear Drop.Prob5` |
| Invader drop lists: Dusk Shroud, tier 2 bolts and Mythical Sword | `treasureclassex.InvaderLightArmor.Item1` `treasureclassex.InvaderAmazonBolt.Item2` `treasureclassex.Invader1hSword.Prob8` |
