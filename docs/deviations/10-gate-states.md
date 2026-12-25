# Deviation list: gate patterns for states

Part of the [deviation list](README.md). How the rows work: [gate patterns](10-gate-patterns.md).

| Deviation | Gate |
|---|---|
| PD2 state column blue | `states.*.blue` |
| PD2 state column immed | `states.*.immed` |
| Healer-cured states are curable | `states.poison.curable` `states.freeze.curable` `states.cold.curable` `states.openwounds.curable` `states.battlecry.curable` |
| Mind Blast stack state omits the martial arts client callbacks | `states.progressive_mindblast.setfunc` `states.progressive_mindblast.remfunc` |
| Function numbers of the exact data rows (Monster frenzy, Baal Corpse Explode client start, `*12` server hit, and `skilldelay`) | `states.skilldelay.remfunc` |
| Boolean flag cells PD2 writes as 10, 2 and 6 hold 1 | `states.delerium.restrict` `states.cowset.restrict` |
| Bone Wall `calc2` reads `par3`, monpreset Act 3 `rathma` reads `place_nothing`, state `black` colorshift reads 74 | `states.black.colorshift` |
