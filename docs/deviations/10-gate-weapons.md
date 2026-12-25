# Deviation list: gate patterns for weapons

Part of the [deviation list](README.md). How the rows work: [gate patterns](10-gate-patterns.md).

| Deviation | Gate |
|---|---|
| Throwing potions | `weapons.[*].spelldesc` `weapons.[*].spelldescstr` |
| PD2 weapon columns stat1-3, calc1-3 and spelldesccalc | `weapons.*.stat1` `weapons.*.stat2` `weapons.*.stat3` `weapons.*.calc1` `weapons.*.calc2` `weapons.*.calc3` `weapons.*.spelldesccalc` |
| PD2 item columns that are empty or set only on rows D2R shares: armor absorbs, spelloffset, throwable; misc special, throwable; weapons special and an unnamed column; gems nummods; sets level; runes server; uniqueitems ladder | `weapons.*.special` `weapons.*.` |
| PD2's art, beta and spreadsheet columns (Source Art, Game Art, OpenBetaGfx, szFlavorText, books Namco and Completed, treasure-class totals) | `weapons.*.source art` `weapons.*.game art` `weapons.*.openbetagfx` |
| Base inventory artwork for equipment | `weapons.7cr2.invfile` |
