# Deviation list: gate patterns for misc

Part of the [deviation list](README.md). How the rows work: [gate patterns](10-gate-patterns.md).

| Deviation | Gate |
|---|---|
| The Identify scroll and tome keep D2R's spellicon (0) | `misc.isc.spellicon` `misc.ibk.spellicon` |
| The Scroll of Inifuss and the Key to the Cairn Stones keep D2R's read flags | `misc.bks.useable` `misc.bkd.useable` `misc.bkd.pSpell` `misc.bkd.spelldesc` `misc.bkd.spelldescstr` |
| The Potion of Life, Scroll of Resistance and Book of Skill keep D2R's item spell | `misc.xyz.pSpell` `misc.xyz.spelldesc` `misc.xyz.spelldescstr` `misc.tr2.pSpell` `misc.tr2.spelldesc` `misc.tr2.spelldescstr` `misc.ass.pSpell` `misc.ass.spelldesc` `misc.ass.spelldescstr` |
| The Horadric Cube keeps D2R's "Right Click to Open" line | `misc.box.spelldesc` `misc.box.spelldescstr` |
| The small Rejuvenation Potion uses D2R's percentage formatter | `misc.rvs.spelldesc` `misc.rvs.spelldesccalc` |
| The Token of Absolution keeps D2R's respec item spell | `misc.toa.pSpell` |
| The Keys of Terror and Hate keep D2R's stock inventory art | `misc.pk1.invfile` `misc.pk2.invfile` |
| Skeletons keep D2R's idle sound, and the uber organs D2R's drop and use sounds | `misc.dhn.dropsound` `misc.dhn.usesound` `misc.bey.dropsound` `misc.bey.usesound` `misc.mbr.dropsound` `misc.mbr.usesound` |
| The Uber Ancients map (`uba`) never drops: it leaves every treasure class and is unspawnable | `misc.uba.spawnable` |
| PD2's `t`-code map items (t1me-t3me, unique, dungeon and PvP maps) and the Cartographer-only map affixes | `misc.t11.*` `misc.t12.*` `misc.t13.*` `misc.t14.*` `misc.t15.*` `misc.t16.*` `misc.t17.*` `misc.t18.*` `misc.t21.*` `misc.t22.*` `misc.t23.*` `misc.t24.*` `misc.t25.*` `misc.t26.*` `misc.t27.*` `misc.t28.*` `misc.t29.*` `misc.t2a.*` `misc.t31.*` `misc.t32.*` `misc.t33.*` `misc.t34.*` `misc.t35.*` `misc.t36.*` `misc.t37.*` `misc.t38.*` `misc.t39.*` `misc.t3a.*` `misc.t3b.*` `misc.t41.*` `misc.t42.*` `misc.t43.*` `misc.t44.*` `misc.t51.*` `misc.t52.*` `misc.t53.*` `misc.t54.*` `misc.t55.*` `misc.t56.*` `misc.t57.*` `misc.t58.*` `misc.t61.*` `misc.t62.*` `misc.t69.*` `misc.t99.*` |
| PD2 item columns that are empty or set only on rows D2R shares: armor absorbs, spelloffset, throwable; misc special, throwable; weapons special and an unnamed column; gems nummods; sets level; runes server; uniqueitems ladder | `misc.*.special` `misc.*.throwable` |
| PD2 misc columns normcode, ubercode, ultracode | `misc.*.normcode` `misc.*.ubercode` `misc.*.ultracode` |
| PD2's art, beta and spreadsheet columns (Source Art, Game Art, OpenBetaGfx, szFlavorText, books Namco and Completed, treasure-class totals) | `misc.*.source art` `misc.*.game art` `misc.*.szflavortext` |
| The Monastery Map item `t41` ([#1249](https://github.com/synpoox/pd2-resurrected/issues/1249)) | `misc.t41.*` |
| In Legacy, PD2's shards, Demonic Cubes and Black Soulstone lie on the ground as D2R's Worldstone Shards do | `misc.wss.flippyfile` `misc.imrn.flippyfile` `misc.dcho.flippyfile` `misc.cwss.flippyfile` `misc.iwss.flippyfile` `misc.irrn.flippyfile` |
| The Uber Ancients map (`uba`): no item spell | `misc.uba.pSpell` |
| Retired PD2 Uber Tristram and Uber Ancients items, and Bone Fragment | `misc.ubtm.spawnable` `misc.ubtm.useable` `misc.ubtm.invfile` `misc.rtmf.useable` `misc.rtmf.invfile` `misc.uba.useable` `misc.uba.invfile` `misc.ubaa.spawnable` `misc.ubaa.invfile` `misc.ubab.spawnable` `misc.ubab.invfile` `misc.ubac.spawnable` `misc.ubac.invfile` |
| Uber keys: item spell 19 and the arena level they open | `misc.ubtm.pSpell` `misc.dcma.pSpell` `misc.dcma.len` `misc.rtma.pSpell` `misc.luca.pSpell` |
