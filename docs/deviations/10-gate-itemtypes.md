# Deviation list: gate patterns for itemtypes

Part of the [deviation list](README.md). How the rows work: [gate patterns](10-gate-patterns.md).

| Deviation | Gate |
|---|---|
| Act 3 and Act 5 mercenaries take PD2's weapon types | `itemtypes.mwa5.*` `itemtypes.mwsm.*` `itemtypes.mwsh.*` `itemtypes.mwpl.*` `itemtypes.axe.Equiv2` `itemtypes.hamm.Equiv2` `itemtypes.swor.Equiv2` `itemtypes.mace.Equiv2` `itemtypes.wand.Equiv2` `itemtypes.scep.Equiv2` `itemtypes.orb.Equiv1` `itemtypes.shie.Equiv2` `itemtypes.ashd.Equiv2` |
| Act 2 mercenary wields spears and polearms | `itemtypes.pas.Equiv1` |
| Mercenaries wear an amulet, two rings, gloves, a belt and boots | `itemtypes.tors.Equiv2` `itemtypes.ring.Equiv2` `itemtypes.amul.Equiv2` `itemtypes.glov.Equiv2` `itemtypes.boot.Equiv2` `itemtypes.belt.Equiv2` |
| Quivers are off-hand items, as in D2R | `itemtypes.bowq.Equiv2` `itemtypes.xboq.Equiv2` |
| Map tiers: m01-m40 take PD2's own tier (misc `type` `t1m`-`t5m`), with `t1m` under `cmap`, not PD2's `map` | `itemtypes.t1m.Equiv1` |
| PD2 item price and quality columns: affix transform, divide, add, multiply; itemtypes Charm, Gem, CostFormula; qualityitems' classic columns | `itemtypes.*.charm` `itemtypes.*.gem` `itemtypes.*.costformula` |
