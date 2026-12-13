# Infernal Descent prototype (local only)

A playtest build for a more active Demon Warlock. It is not for merge or release, and its numbers are not balanced.

## The skill

- **Infernal Descent** is a new Warlock skill, `skills.txt` id 683 (appended after Mon Bloodwarp). It sits in the
  Demon tree at row 5, column 3 (`skilldesc.txt` `infernal descent`): required level 24, prerequisite Summon Defiler.
  Bind Demon now requires it in place of Summon Defiler. The icon is a placeholder (cel 42 of the Warlock sheet).
  The Demon tab's tree art is D2R's with a box added there and the arrows Summon Defiler -> Infernal Descent -> Bind
  Demon (`tools/pd2_skilltrees.py` `INSERTED`, HD, lowend and controller sprites); the other tabs stay D2R's.
  Blood Boil is back to its `origin/next` row, tooltip and strings.
- The Warlock now has 31 class skills. The extended save format holds them (ADR 0003): a 30-skill Warlock save loaded
  and saved on this build. Id 683 is over 511, so an item oskill or charges of it would need an id under 512
  (#2852); class and tab bonuses are fine.
- It casts like Meteor (srvdo/cltdo 28) with the missile `infernalmeteorcenter`. The impact is a quarter of the
  skill's fire damage. `localdelay` 13 (0.5 s). `srvmissileb`/`c` are blank (stock Meteor's are extra centres). The
  HD effect is `infernal_meteor_target`, a copy of `meteor_target_indicator` with `hardKillOnDestroy`, so its burst
  plays at the impact, not 2.4 s later. Stock Meteor is unchanged.
- Tooltip: imps per meteor (`calc3`), shots per imp (`Param5`), imp duration (`calc4` / 25), maximum imps (9), imp
  and impact fire damage, cooldown and mana.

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
- Landings trip D2R's `nSkill >= 0` assertion (D2RLoader logs it once per session): srvdo 114 gives the summon its
  monstats `Skill1`, which `wildimp` leaves blank on purpose (the Imp AI casts `Skill1` as its teleport). Harmless:
  the lookup returns null.
- Multiplayer: the tracker is per game, but no TCP/IP game was run.
- Placeholder art: Meteor visuals; the Legacy imp keeps the stock Act 5 look.
