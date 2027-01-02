# Deviation list: gate patterns for monstats

Part of the [deviation list](README.md). How the rows work: [gate patterns](10-gate-patterns.md).

| Deviation | Gate |
|---|---|
| Hireling titles: the hireling monsters keep D2R's monstats NameStr (Rogue, DesertMerc, Barbarian), and `act4hire` names the string `Ascendant` | `monstats.roguehire.namestr` `monstats.act2hire.namestr` `monstats.act4hire.namestr` `monstats.act5hire1.namestr` `monstats.act5hire2.namestr` |
| Hireling AI: the merc rows keep D2R's monstats `aip1`-`aip4`; the PD2-only `act4hire` uses `act3hire`'s | `monstats.act4hire.aip*` `monstats.roguehire.aip*` `monstats.act2hire.aip*` `monstats.act3hire.aip*` `monstats.act5hire1.aip*` `monstats.act5hire2.aip*` |
| The Invader Necromancer's skeletons use Necromancer summon parts | `monstats.InvaderNecromancerSkeleton.MonStatsEx` `monstats.InvaderNecromancerSkeleton.TransLvl` |
| Dung Soldier packs in The Djinn's Domain are map monsters throughout | `monstats.scarab1DjinnLight.minion1` |
| Packs in Rathma's Decaying Swamplands drop that area's loot throughout | `monstats.overseerRat2.minion1` `monstats.unraveler3Rat2.minion1` |
| Monster inventories: shared hirelings and Arreat Summit Ancients keep D2R's monstats inventory flag | `monstats.roguehire.inventory` `monstats.act2hire.inventory` `monstats.act3hire.inventory` `monstats.act5hire1.inventory` `monstats.act5hire2.inventory` `monstats.ancientbarb1.inventory` `monstats.ancientbarb2.inventory` `monstats.ancientbarb3.inventory` |
| Monster shield block: monstats NoShldBlock | `monstats.*.noshldblock` |
| Bog Creatures on three maps stay under water until a player comes near | `monstats.frogdemon2Cistern.SplEndGeneric` `monstats.frogdemon2Cistern.SplClientEnd` `monstats.frogdemon2Zhar2.SplEndGeneric` `monstats.frogdemon2Zhar2.SplClientEnd` `monstats.frogdemon2Ureh.SplEndGeneric` `monstats.frogdemon2Ureh.SplClientEnd` |
| The Paladin Invader's Bash uses mode A2 | `monstats.invaderpaladin.Sk3mode` |
| The Fallen Gardens' council members are called Council Member | `monstats.councilmemberFallenGardens.NameStr` |
| Treasure class names PD2 never defines are blank | `monstats.ubermephisto.TreasureClass1(H)` `monstats.ubermephisto.TreasureClass2(H)` `monstats.ubermephisto.TreasureClass3(H)` `monstats.uberdiablo.TreasureClass1(H)` `monstats.uberdiablo.TreasureClass2(H)` `monstats.uberdiablo.TreasureClass3(H)` `monstats.uberbaal.TreasureClass1(H)` `monstats.uberbaal.TreasureClass2(H)` `monstats.uberbaal.TreasureClass3(H)` `monstats.tcextradrop.TreasureClass1` `monstats.tcextradrop.TreasureClass2` `monstats.tcextradrop.TreasureClass3` |
| Hell Spawns in Abaddon and Worldstone Keep Level 2 are demons | `monstats.minion10.demon` `monstats.minion11.demon` |
| A Death Sentry never casts its empty second skill | `monstats.deathsentry.aip3*` |
