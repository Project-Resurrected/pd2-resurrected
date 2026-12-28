# Deviation list: gate patterns for objects

Part of the [deviation list](README.md). How the rows work: [gate patterns](10-gate-patterns.md).

| Deviation | Gate |
|---|---|
| Object graphics: objects keep D2R's Token | `objects.*.token` |
| In Legacy, the dungeons' boss barriers draw D2R's iron gate | `objects.bossblocker_x.FrameCnt0` `objects.bossblocker_x.CycleAnim0` `objects.bossblocker_y.FrameCnt0` `objects.bossblocker_y.CycleAnim0` `objects.bossblocker_x_warp.FrameCnt0` `objects.bossblocker_x_warp.CycleAnim0` `objects.bossblocker_y_warp.FrameCnt0` `objects.bossblocker_y_warp.CycleAnim0` |
| Classic columns D2R's tables dropped (Beta, Expansion, charstats tot and Percent*, objects SpawnMax to Flicker, objgroup Offset, SHRINES, WELLS, overlay Dir and Open, levels EntryFile, montype strsing, monstats2 Heart and BodyPart, monumod fInit, pettype idx, superuniques EClass, hireling Share, Head, Torso, Weapon and Shield, skilldesc ListPool, str mana and unnamed columns) | `objects.*.description - not loaded` `objects.*.spawnmax` `objects.*.trapprob` `objects.*.ntgt*` `objects.*.trans` `objects.*.operaterange` `objects.*.parm5` `objects.*.parm6` `objects.*.parm7` `objects.*.act` `objects.*.flicker` |
| PD2's blank `<reserved>` objects rows 573-583: D2R's rows stand there | `objects.<reserved>*.*` |
| Native dungeon blockers and the Steppes entrance warp | `objects.bossblocker_x_warp.OperateFn` `objects.bossblocker_y_warp.OperateFn` `objects.bossblocker_x.InitFn` `objects.bossblocker_y.InitFn` `objects.bossblocker_x_warp.InitFn` `objects.bossblocker_y_warp.InitFn` |
| PD2 object operate functions: the Uber Ancients' statues and altar, and the PvP tomes | `objects.UberAncientStatue1.OperateFn` `objects.UberAncientStatue2.OperateFn` `objects.UberAncientStatue3.OperateFn` `objects.UberAncientAltar.OperateFn` `objects.PVPTome1.OperateFn` `objects.PVPTome2.OperateFn` |
| Evil Urns always release a champion or unique pack (`objects.txt` `IceCaveEvilUrn` `Parm4` 255) | `objects.evilurn.Parm4` |
| Sacrifice Altar: PD2's operate runs as D2R's slot 35 and a plugin panel | `objects.Sacrifice Altar.OperateFn` |
