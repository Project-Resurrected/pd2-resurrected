# Deviation list: gate patterns for missiles

Part of the [deviation list](README.md). How the rows work: [gate patterns](10-gate-patterns.md).

| Deviation | Gate |
|---|---|
| Dclone's soul pillars: targetable, and the novas stop on them and on his skeleton adds | `missiles.ubernova.CollideFriend` |
| PD2 missile LevRange | `missiles.*.levrange` |
| PD2 missile Qty and SpecialSetup outside throwing potions | `missiles.[*].qty` |
| Throwing potions | `missiles.[*].specialsetup` |
| Function numbers of the exact data rows (Monster frenzy, Baal Corpse Explode client start, `*12` server hit, and `skilldelay`) | `missiles.royalstrikechainlightning.pSrvHitFunc` `missiles.royalstrikechainlightning.pCltHitFunc` `missiles.boichaosice.pSrvHitFunc` `missiles.boichaosice.pCltHitFunc` |
| PD2 cells that name a row no table defines, or hold a note in a number column, are blank; two property codes are lowercased | `missiles.leapattacknova.ExplosionMissile` `missiles.sharptoothchainpoison.ProgOverlay` |
| Fists of Fire meteor: center row hits as SrvHit 14 with fofmeteor's damage | `missiles.fofmeteorcenter.*` |
