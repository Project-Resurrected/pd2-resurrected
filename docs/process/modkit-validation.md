# modkit validation errors

What modkit's validation (`python -m modkit build .`) reports on the committed `files/data`, and what is left alone. `modkit build` prints only the first 15; `out/validation.md` groups them with 3 examples per kind.

**Rule:** a PR whose fix changes gameplay is not merged until an in-game test shows it works and breaks nothing else (Hell, a level 90+ character). A data-only edit that leaves behaviour unchanged merges on review and CI ([AGENTS.md](../../AGENTS.md), "Merge gate"). Tool tests, the diff gate and CI don't show what D2R does with the data.

**Enforced (#171 Step 5):** validation is mandatory. `modkit build` exits non-zero on any error or a validator crash, and nothing passes `--no-validate`: `tools/install.ps1` stops before installing (`-NoValidate` is an ignored, warned no-op kept for old briefs), the `table-diff` check's "Modkit validation" step fails the PR, and the release build stops. `tools/tests/test_modkit_validation.py` and `test_install_plugins.py` guard this. "Need a plugin" findings and warnings do not fail.

Counts, full `validate.validate` list after `modkit build` ([#171](https://github.com/Project-Resurrected/pd2-resurrected/issues/171); toolkit d7fd924, 2026-12-04, `migration/loader-1.4.0`):

| State | Errors |
|---|---|
| Audit (2026-12-04) | 81 |
| After the modkit false-positive fixes (Step 1) | 44 |
| After the data fixes (Step 2) | 25 |
| After the owner-approved fixes (Step 3) | 21 |
| After the flag values (Step 4) | 15 |
| After the invalid TC names (Step 4) | 3 |
| After the last three (Step 4b) | 0 |

320 findings "need a plugin" and 207 are warnings; neither fails the build. The plugins provide the former (function numbers above D2R's, free slots, extended saves, `mod.json` `pluginValues`).

## Fixed

Blank where PD2 names a row no table defines (1.13c finds no row, so the game behaves as before), or holds a note in a number column (1.13c reads 0). Two property codes are lowercased (1.13c looks codes up in any case). One deviations row covers them.

| Table | Rows | Column | Was |
|---|---|---|---|
| missiles | leapattacknova | ExplosionMissile | `doubledamage1` |
| missiles | sharptoothchainpoison | ProgOverlay | `sharptoothchainpoisontrail` |
| monprop | fenris, firegolem | prop2, prop2 (N), prop2 (H) | `inc_splash_radius` |
| properties | phasing | set3 | `phasing` |
| properties | map-mon-splash | set1 | `skill/chance/level` (PD2's own note, [origin-bugs](../pd2/origin-bugs.md)) |
| runes | Ferocity | T1Code6 | `Thorns` (now `thorns`) |
| setitems | Naj's Circlet | prop3 | `Light` (now `light`) |
| skills | Bash | srvmissilea, srvmissileb | `bashgroundspike`, `bashgroundsmoke` |
| skills | Holy Light | srvmissilea | `holylight` |
| skills | Whirlwind, Blade Dance | aurastat2 | `item_attackrate` |
| skills | proc_SplashDamage, Skeleton Splash | skilldesc | `proc skill (special, melee splash)` |
| skills | RathmaSummon | summon | `rathmaBoneGolem` |
| skills | RathmaBoneSpear | castoverlay | `sorceress_cast_cold` |
| uniqueitems | Skullder's Ire | prop7, prop8 | `*vit`, `*enr` (commented-out codes) |

Also restored: the 18 `lvlmaze` rows of the retired Cartographer maze levels (138-141, 152-153, 158-169), exactly as before #2517 removed them. Their `levels` rows stay, and nothing leads to them: this does not make any map reachable.

Flag values set to 1: skills `ItemTgtDo` `10` (FingermageBossNova, RathmaTeethNova, LeoricSummonNova), states `restrict`
`2` (delerium, cowset), uniqueitems `nolimit` `6` (String of Ears). All three columns are boolean bits (Excel field
type `0x1d`; D2R 93847 descriptors: skills +0x24 bit 29, states +0x10 bit 18, uniqueitems +0x2c bit 1). D2R's Excel
parser (`0xa12770`) reads the cell as a decimal number and sets the bit for any nonzero value (`0xa13258`: `test r9d,r9d`, then
`0xa1ba30` ORs the bit, else `0xa1b810` clears it), so 10, 2 and 6 compile to the same record as 1. No plugin or tool
reads the raw cells (core-rules reads the compiled ItemTgtDo bit, skill +0x27 bit 0x20).

Unknown TC names blanked: monstats `Uber Soul` in `TreasureClass(H)`, `TreasureClassChamp(H)`, `TreasureClassUnique(H)`
(ubermephisto, uberdiablo, uberbaal) and `Special` in `TreasureClass`, `TreasureClassChamp`, `TreasureClassUnique`
(tcextradrop). D2R's link lookup (`0xa121f0`) stores an unknown name as `0xFFFF` and an empty cell as TC 0, the empty row
the TC table registers first (`0x3a7b30`). `TcRecord` (`0x397290`) returns null for both (0 silently, `0xFFFF` after an
assert report), and `0x441300` drops only on a record, so both mean no TC drop; 1.13c's chooser (D2Game `0x6fc95680`) has
no zero test either. D2R's own chooser (`0x3e2b45a`) jumps through a pointer decrypted at run time and was not read.
The uber primes drop through plugin code by class id (`uber_tristram.cpp`, `uber_drops.cpp`), not these cells, and
nothing spawns `tcextradrop` in PD2 or the port ([countess-extra-drop](../research/pd2/countess-extra-drop.md)).

Owner-approved PD2-origin fixes ([origin-bugs](../pd2/origin-bugs.md)): monstats `NameStr` strings `Cantor Boss` and `Chain Lightning Sentry` added; skills `EType` `magic` -> `mag` on IskatuMagicOrb and SharptoothUnholyOrb (changes gameplay; not yet game-checked).

## Last three (Step 4b)

All three cells are now unreachable or compile to what PD2 ran, so nothing changes in game.

- **skills Bone Wall `calc2` `par34` -> `par3`.** D2R reads it: srvdo 60 (`0x55d1c0`) evaluates the formula at record
  `+0x194` (`calc2`, toolkit `offsets.h`), halves it and, above 1, spawns the two side wall-makers. PD2's shipped 1.13c
  `skills.bin`/`skillscode.bin` compile it to `04 0a 00` (push skill-calc code `0x0a`, end): 1.13c's 4-char code lookup
  read `par34` as `par3` (Param3 = 8), so `par3` is PD2's runtime value. Vanilla D2R's `ln34` with the same
  Param3 8, Param4 0 is also 8.
- **monpreset Act 3 `rathma` -> `place_nothing`.** No table defines `rathma`, PD2's own MonPreset has the same cell,
  and no DS1 (all 2,730 PD2 maps) or level places Act III preset 45, so 1.13c never spawned from it. `place_nothing`
  (already used 28 times here) keeps the row; a blank cell might make D2R drop the row and shift every later Act III
  preset index.
- **states `black` `colorshift` `115` -> `74`.** Only monprop `shadowmonprop` applies `black` (D2R id 266, PD2 220), in
  PD2's table and in ours: it is on `shadowofhate`, `shadowofterror` and `shadowofdestruction`, the shadows of the Spire
  of Darkness event. No plugin applies it, and no `SetState(…, 220)` stands out in `ProjectDiablo.dll` (its 14 `0xDC`
  immediates are buffer sizes, UI coordinates and switch tables). D2R stores the byte raw at record `+0x21`, no load
  check; its guide names 0-114 and 130, and 74 is "Color to Black". The engine's handling of 115 was not traced, so
  whether the shadows look as in PD2 is open; 74 follows the state's name. Owner may veto in [#171](https://github.com/Project-Resurrected/pd2-resurrected/issues/171).
