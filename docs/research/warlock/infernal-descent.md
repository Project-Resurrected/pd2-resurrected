# Infernal Descent

A Demon Warlock skill for a more active Demon build (#3360).

## The skill

- **Infernal Descent** is a new Warlock skill, `skills.txt` id 683 (appended after Mon Bloodwarp). It sits in the
  Demon tree at row 5, column 3 (`skilldesc.txt` `infernal descent`): required level 24, prerequisite Summon Defiler.
  Bind Demon now requires it in place of Summon Defiler. Its icon is cels 60 (normal) and 61 (pressed) of the HD Warlock sheet; the Legacy sheet repeats cels 42/43 there.
  The Demon tab's tree art is D2R's with a box added there and the arrows Summon Defiler -> Infernal Descent -> Bind
  Demon (`tools/pd2_skilltrees.py` `INSERTED`, HD, lowend and controller sprites); the other tabs stay D2R's.
  Blood Boil is back to its `origin/next` row, tooltip and strings.
- The Warlock now has 31 class skills. The extended save format holds them (ADR 0003): a 30-skill Warlock save loaded
  and saved on this build. Id 683 is over 511, so an item oskill or charges of it would need an id under 512
  (#2852); class and tab bonuses are fine.
- It casts like Meteor (srvdo/cltdo 28) with the missile `infernalmeteorcenter`. The impact deals the skill's fire
  damage (D); each imp bolt deals 4 x D. `localdelay` 13 (0.5 s). `srvmissileb`/`c` are blank (stock Meteor's are extra centres). The
  HD effect is `infernal_meteor_target`, a copy of `meteor_target_indicator` with `hardKillOnDestroy`, so its burst
  plays at the impact, not 2.4 s later. Stock Meteor is unchanged.
- Tooltip: imps per meteor (`calc3`), shots per imp (`Param5`), imp duration (`calc4` / 25), maximum imps (9), imp
  and impact fire damage, cooldown and mana, and the four synergy lines (`dsc3`, D2R's 40 + 76 synergy format).

## Synergies

Hard points only (`blvl`); +skills move neither the shown nor the dealt numbers.

| Synergy | Per hard point | Boosts | Where |
|---|---|---|---|
| Summon Tainted | +5% (`Param8`) | impact and imp fireballs | `EDmgSymPerCalc` |
| Blood Boil | +10% (`Param9`) | impact | `EDmgSymPerCalc`, divided back out of the imps |
| Blood Boil | +5% (`Param6`) | imp fireballs (#3371) | the imps' `aurastatcalc1-2` |
| Demonic Mastery | +10% (`Param7`) | imp fireballs only | the imps' `aurastatcalc1-2` |

Fire mastery (#3363): the imps' `aurastatcalc1-2` multiply by `(100 + stat('passive_fire_mastery'.accr)) / 100`, as Raven's cold mastery does, so the
caster's `+% Fire Skill Damage` applies once to each bolt, read when the imps are summoned (not live). Summon Tainted's own
fire mastery (`passivecalc2`) adds the same stat for its fireballs. Fire pierce is not copied to the imps.

The impact takes `EDmgSymPerCalc` (Tainted + Blood Boil) through the meteor centre's `Skill` column. The imps' fire
damage is `edmn*((100+T*par8+BB*par6+DM*par7)*4)/(100+T*par8+BB*par9)` (and `edmx`): `edmn` already holds Tainted and Blood
Boil, so the division takes Blood Boil's impact share out, and its imp share and Demonic Mastery come in. At 20 hard
points each the synergies give the impact +300% and each imp bolt +400%. The tooltip's imp line uses the same
expression on `enma`/`exma`. Demonic Mastery stays off the impact: its generic bonus already reaches player-cast fire
through Summon Tainted's fire mastery.

Single-target numbers at character level 99 (one cast = 1 impact + 9 bolts: 3 imps x 3 shots; each bolt pierces):

| Case | Impact | Bolt | One cast |
|---|---|---|---|
| Unlock (skill 1, no synergies) | 3-5 | 12-20 | about 150 |
| Skill 20, Tainted 10, Blood Boil 5, Mastery 10 | 106-140 | 583-770 | about 6,200 |
| Skill 20, all three 20 | 212-280 | 1060-1400 | about 11,300 |

For comparison at skill 20 with maxed synergies, per hit: Sorceress Meteor 948-1145 (+ burn), Flame Wave 1631-1848,
Blood Boil 970-1290, Apocalypse 4425-4875. A bolt hits about as hard as Meteor or Blood Boil, below Flame Wave and
Apocalypse; Infernal Descent's damage is the volume (9 piercing bolts a cast, up to 9 imps), and the impact is about 2%
of a cast. Maxed synergies multiply the imps x5 (Meteor x4.6, Flame Wave x7, Apocalypse x5), and the impact x4.

## The imps

- On landing, core-rules (`plugin/core-rules/missile/infernal_descent.cpp`, a wrap of srvhit 14) calls the Raven
  creator (`SummonRavensAt` in `skill/raven.cpp`) at the impact point, empty ground included: `calc3` = 3 imps,
  `petmax` = 9 per player, the oldest replaced only as new ones spawn.
- Pet type `demonimp` (a copy of `raven`) gives the party frame label "Demon Imp" and its own portrait
  (`hd/global/ui/hireables/demonimp.sprite`).
- HD look: `monsters.json` keys `wildimp` to its own unit, `enemy/wildimp.json` (imp1's models and textures) with its own
  colour table, as D2R's Warlock Goatman and Tainted: level0 (TransLvl 0) shifts the imp's KTINT skin (R, G) to hue 321
  and its cloth (B) to 350, at the brightness of Tainted (rendered median value 0.29 against 0.30). Stock Imps keep their
  look. Legacy keeps the stock imp colours.
- `monstats.txt` `wildimp` runs D2R's own Imp AI (monai 122) at the imps' walk speed, with no teleport: its only skill
  is Skill4, **Infernal Imp Missile** (id 684, a copy of Imp Fire Missile that fires `infernalimpbolt`). `aip1-2` 0,
  `aip3` 15, `aip4` 100.
- `infernalimpbolt` (a copy of `impmiss21`, drawn as `expansion_imp_fireball`, `SrcDamage` 128): `CollideKill` 0 flies
  on through each enemy in its line, `LastCollide` 1 keeps it from hitting the same enemy twice. Each hit deals the
  imp's `firemindam`/`firemaxdam`, 4 x the skill's fire damage (`aurastat1-2`).
- Aggression: the rule wraps the Imp think. When the think's tick already holds a live hostile target within 20
  subtiles, the imp casts Infernal Imp Missile at it from where it stands (`AiUseSkill`). Otherwise the stock Imp think
  runs (approach, line of sight, targeting).
- Lifetime: each imp ends after `Param5` = 3 attacks or `calc4` = 200 frames (8 s), whichever comes first, removed at
  once by D2R's `RemovePet`. The attack count drops when an attack starts, so a spent imp is removed only once it has
  left that attack's mode (A1): its last bolt leaves mid-animation. Its end frame and attacks left live in its game's own counters (`rva::GameCounter`, keyed
  by unit id), so each game on a multiplayer host keeps its own. The think checks them, and a per-update watch (the
  SDK ThreadService) checks them too, because the Imp AI does not think while it has no target.

## Checked in game (solo, Hell, Slot 4)

- One impact, no delayed burst; the meteor lands at the cursor.
- Imps fire only at monsters, never at the player or the Goatman. A bolt hits several distinct enemies in a line once
  each. 13-16 bolt hits from one cast in about 7 s against a line of zombies.
- 3-attack budget, 8 s idle expiry, cap 9 with the "Demon Imp" label, the Goatman kept.
- Each imp's third bolt hits (3 hits from each imp on one zombie); the new Demon tab art.

## Limitations

- The direct cast does not test line of sight: a bolt at a target behind a wall hits the wall.
- An imp ends up to about a second after its 8 s.
- A cast at a spot in a wall or cliff plays the cast animation but makes no meteor, so no imps: stock Meteor's do
  (srvdo 28) refuses a target spot its missile collides with.
- Held casts: the imps come from D2R's raven do (srvdo 114), which sets the caster's "do ran" flag (unit +0x124 bit
  0x40). A held cast is 3 frames past its next cast start when the meteor lands, so that flag made the engine skip the
  next cast's srvdo: every other held cast gave nothing. `SummonRavensAt` now keeps the caster's flag as it was. In
  game, held for 9 s: 13 casts, 13 meteors, 3 imps each.
- Blank Skill1: srvdo 114 ends with `0x33efb0 (pet, Skill1, level, 0, file, 0x57)`, Skill1 read from the summon's
  monstats row (+0x1c4, `0x976e0`). `wildimp` has none (-1; the Imp AI casts `Skill1` at `aip3`'s chance, so it stays
  blank), which tripped D2R's `nSkill >= 0` check on every landing. `skill/raven.cpp` redirects that one call (found
  by signature, checked at srvdo 114 + 0x314) and skips a negative id; any other id passes through, so Raven is
  unchanged (A/B in game: same ravens and hits with the redirect off).
- Multiplayer: checked in a TCP/IP game (host and a joining client on one PC): both players' casts make imps that
  fire and end, seen on both screens; no assertion or desync in either log.
- Placeholder art: Meteor visuals; the Legacy imp keeps the stock Act 5 look.
