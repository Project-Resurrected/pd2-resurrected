# Deviation list: gate patterns for missiles

Part of the [deviation list](README.md). How the rows work: [gate patterns](10-gate-patterns.md).

| Deviation | Gate |
|---|---|
| Blade Fury hit delay across throws | `missiles.bladefragment1.pSrvDoFunc` |
| Dclone's soul pillars: targetable, and the novas stop on them and on his skeleton adds | `missiles.ubernova.CollideFriend` |
| PD2 missile LevRange | `missiles.*.levrange` `missiles.blaze.range` `missiles.firewallmaker.range` `missiles.firesmall.range` `missiles.firemedium.range` `missiles.monblizcenter.range` `missiles.redlightmissile.range` `missiles.greenlightmissile.range` `missiles.bluelightmissile.range` `missiles.whitelightmissile.range` `missiles.bonewallmaker.range` `missiles.grimwardscare.range` `missiles.mephistoflyingrocksbig.range` `missiles.mephistoflyingrockssmall.range` `missiles.towermistfade.range` `missiles.countessfirewall.range` `missiles.towerchestspawner.range` `missiles.throwingstar.range` `missiles.acidspray.range` `missiles.blade creeper.range` `missiles.distraction fog.range` `missiles.catapult meteor fire.range` `missiles.healing vortex.range` `missiles.moltenboulder.range` `missiles.firestormmaker.range` `missiles.sentryspikeonground.range` `missiles.phoenixtrail.range` `missiles.rabiesplague.range` `missiles.baal taunt lightning.range` `missiles.blade shield attachment.range` `missiles.sentrylightningbolt2.range` `missiles.sentrylightningbolt.range` |
| PD2 missile Qty and SpecialSetup outside throwing potions | `missiles.[*].qty` |
| Throwing potions | `missiles.[*].specialsetup` |
| Inferno Sentry's flames have their sound in flight | `missiles.inferno sentry [12].TravelSound` `missiles.inferno sentry [12].HitSound` |
| Function numbers of the exact data rows (Monster frenzy, Baal Corpse Explode client start, `*12` server hit, and `skilldelay`) | `missiles.royalstrikechainlightning.pSrvHitFunc` `missiles.royalstrikechainlightning.pCltHitFunc` `missiles.boichaosice.pSrvHitFunc` `missiles.boichaosice.pCltHitFunc` |
| PD2 cells that name a row no table defines, or hold a note in a number column, are blank; two property codes are lowercased | `missiles.leapattacknova.ExplosionMissile` `missiles.sharptoothchainpoison.ProgOverlay` |
| Fists of Fire meteor: center row hits as SrvHit 14 with fofmeteor's damage | `missiles.fofmeteorcenter.*` |
| Rabies' plague missile: collision Size 3 | `missiles.rabiesplague.Size` |
| Split Throw: each client starts the returning weapon itself | `missiles.splitthrow*.pCltDoFunc` `missiles.splitthrow*.pCltHitFunc` `missiles.splitthrow*.CltHitSubMissile1` |
| Corpse Explosion's gore goes away after 30 seconds | `missiles.corpseexplosion.pCltDoFunc` `missiles.corpseexplosion.CltParam1` |
| What a dying vine and Sacrifice's explosion leave on the ground goes away | `missiles.vine beast death.pCltDoFunc` `missiles.sacrificecorpseexplosion.pCltDoFunc` |
| Iskatu's orb and the Dream Eaters' bolt burst into as many missiles on the screen as on the server | `missiles.IskatuMagicOrb.cHitPar1` `missiles.voidbolt.cHitPar1` |
