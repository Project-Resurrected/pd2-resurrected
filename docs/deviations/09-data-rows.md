# Deviation list: Data rows

Part of the [deviation list](README.md) index.
<!-- split by docs/deviations/_split.py (#2870) -->

## Data rows

Hook-list rows that need no plugin. Checked in [W3](https://github.com/synpoox/pd2-resurrected/issues/46) (93847, PD2 baseline in `pd2-baseline.json`):

- **Exact by `merge/standins.tsv`**: Monster frenzy (srvdo 109 -> 9, srvst 64 -> 67, by `=`),
  Baal Corpse Explode client start (cltst 82 -> D2R's own blank, past D2R's table end) and the `*12` server hit (D2R's
  own blank or `-`: PD2 reads `*12` as no hit function, and a blank means the same without relying on D2R's parse). The player sees PD2's
  rule, so these are not deviations; only their function numbers differ, and a row in 07 lists those cells for the gate.
- **Equal numbers**: WispBossNova (srvdo 41, cltdo 15) keeps D2R's functions at the same numbers (Royal Fire's 143
  and 83 hold a PD2 branch, so they move: core-rules). The vanilla functions reassigned to other skills keep their numbers; the merge guard passes them.
- **State groups**: two states of one `states.txt` `group` push each other off. PD2 gives Holy Shield and Holy Sword group 4 and
  Bone Armor group 5, the numbers D2R uses for Mark of the Bear and Mark of the Wolf (Metamorphosis). The Marks have 10 and 11
  here, so all of them can be on together, as in D2R ([#3837](https://github.com/Project-Resurrected/pd2-resurrected/issues/3837)).
- **Tables [P3](https://github.com/synpoox/pd2-resurrected/issues/47) merged**, checked against D2R's rows by key (the merge now ships PD2's values in these cells):
  - misc `pSpell` 1-9: 21 rows equal D2R's, 1 PD2-only row uses a value D2R uses. Herb (`hrb`) differs: PD2 9, D2R 10;
    the mod keeps PD2's 9. The owner confirmed the herb is unused in both games ([#3182](https://github.com/synpoox/pd2-resurrected/issues/3182)).
  - properties `func` 3, 8, 22, 24: 35 equal, 63 PD2-only properties use D2R's functions. `fireskill` adds `func2` 3.
  - cubemain `op` 28: PD2's 8 rows set `param` blank, 1 or 2; D2R's 6 rows leave it blank. Same function.
  - itemstatcost `descfunc`: D2R moved nearly every stat to 19, which formats the stat's string itself; PD2 keeps
    0-4, 6-9 and 20. Merged with the strings written for it ([#67](https://github.com/synpoox/pd2-resurrected/issues/67)): see the stat display rows in 03.

- **State remove function 12**: The owner confirmed D2R's native `skilldelay` behavior matches PD2 ([#3175](https://github.com/synpoox/pd2-resurrected/issues/3175)).

### Static reader evidence for the omitted columns

- `general` is set on 13 Season 14 skills, including the basic skills, the six PD2 attack templates, and Force Move. The `ProjectDiablo.dll` audit matched skill-table loads (`+0xb98`, stride `0x23c`) to direct tests and candidate byte loads at offset `0x8`. The classic client tests checked in `D2Client.dll` use neighboring flags, including the `ItemCltCheckStart` test in `0xc9030`. The cut decision is based on the audited consumers. Indirect reads outside these paths were not ruled out.
- Classic missile `Qty` and `SpecialSetup` occupy offsets `0x18e` and `0x190` in the [record definition](https://github.com/ThePhrozenKeep/D2MOO/blob/master/source/D2Common/include/DataTbls/MissilesTbls.h). The matching byte loads at `D2Game.dll` RVAs `0xa3e80` and `0xb6da0` read AI skill records (`+0xb98`, stride `0x23c`), and the `ProjectDiablo.dll` `0x3602b0` setup-offset candidate reads a skill calculation. The PD2 potion hit callback `0x3a8360` uses missile records (`+0xb64`, stride `0x1a4`) to read hit sub-missiles and spawn parameters. The [classic execution path](https://github.com/ThePhrozenKeep/D2MOO/blob/master/source/D2Game/src/SKILLS/Skills.cpp) uses `decquant` to consume weapon or ammo quantity. D2R's server skill dispatcher (93847 RVA `0x43acb0`) masks skill byte `0x24` with `1` and calls the equipped-item quantity path at `0x439320` when the flag and cost conditions hold.

