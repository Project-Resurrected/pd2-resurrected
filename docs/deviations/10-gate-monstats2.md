# Deviation list: gate patterns for monstats2

Part of the [deviation list](README.md). How the rows work: [gate patterns](10-gate-patterns.md).

| Deviation | Gate |
|---|---|
| Invaders map event: spawn and drops | `monstats2.InvaderAmazon.RHv` `monstats2.InvaderAmazon.LHv` `monstats2.InvaderAmazon.SHv` `monstats2.InvaderAmazon.RH` `monstats2.InvaderAmazon.SH` `monstats2.InvaderAmazon.TotalPieces` `monstats2.InvaderAssassin.HDv` `monstats2.InvaderAssassin.RHv` `monstats2.InvaderAssassin.LHv` `monstats2.InvaderBarbarian.HDv` `monstats2.InvaderBarbarian.RHv` `monstats2.InvaderBarbarian.LHv` `monstats2.InvaderDruid.HDv` `monstats2.InvaderDruid.SHv` `monstats2.InvaderNecromancer.HDv` `monstats2.InvaderNecromancer.TRv` `monstats2.InvaderNecromancer.S3v` `monstats2.InvaderPaladin.HDv` `monstats2.InvaderPaladin.RHv` `monstats2.InvaderPaladin.SHv` `monstats2.InvaderSorceress.HDv` `monstats2.InvaderSorceress.RHv` `monstats2.InvaderSorceress.SHv` `monstats2.InvaderSorceress.SH` `monstats2.InvaderSorceress.TotalPieces` |
| Dclone's soul pillars: targetable, and the novas stop on them and on his skeleton adds | `monstats2.UberTrappedSoul.isSel` `monstats2.UberTrappedSoul.isAtt` |
| Classic columns D2R's tables dropped (Beta, Expansion, charstats tot and Percent*, objects SpawnMax to Flicker, objgroup Offset, SHRINES, WELLS, overlay Dir and Open, levels EntryFile, montype strsing, monstats2 Heart and BodyPart, monumod fInit, pettype idx, superuniques EClass, hireling Share, Head, Torso, Weapon and Shield, skilldesc ListPool, str mana and unnamed columns) | `monstats2.*.heart` `monstats2.*.bodypart` |
| Lucion is hovered by a fixed hit box (monstats2 `noGfxHitTest`), not by his sprite | `monstats2.Lucion.noGfxHitTest` `monstats2.Lucion.ht*` |
| Lucion's new HD and Legacy art draws one layer: monstats2 S1 and S2 are off | `monstats2.Lucion.S1` `monstats2.Lucion.S2` `monstats2.Lucion.S1v` `monstats2.Lucion.S2v` |
| Zhar's new HD and Legacy art draws one layer: monstats2 S1 is off | `monstats2.zhar.S1` `monstats2.zhar.S1v` |
