# Infernal Descent prototype (local only)

A throwaway playtest build for a more active Demon Warlock. It is not for merge or release, and its numbers are not
balanced.

## Temporary substitution

**Blood Boil (skill 380) becomes Infernal Descent, in this prototype only.** The row keeps Blood Boil's key, id, tree
slot, icon and prerequisites, so saves keep their layout and the formulas that name `Blood Boil` still parse. Test it
on a disposable Warlock.

## How it works

- `skills.txt` Blood Boil: cast like Meteor (srvdo/cltdo 28) with the new missile `infernalmeteorcenter`. The impact is
  one hit of the skill's fire damage, set to a quarter of Blood Boil's. `srvmissileb`/`c` are blank (stock Meteor's are
  extra centres). The burst about 2.4 s after the impact was the HD effect `meteor_target_indicator`: with
  `hardKillOnDestroy` off, its particles play on after the missile ends. `infernalmeteorcenter` maps to
  `infernal_meteor_target`, a copy with hard-kill on, so one impact shows. Stock Meteor is unchanged.
- On landing, core-rules (`plugin/core-rules/missile/infernal_descent.cpp`, a wrap of srvhit 14) calls the Raven
  creator (`SummonRavensAt` in `skill/raven.cpp`) at the impact point. This includes empty ground.
- Tunable values: `calc3` = 3 imps per cast. `petmax` = 9 per player: the creator replaces the oldest only when a new
  imp spawns. `Param5` = 3 attacks per imp. `calc4` = 200 frames (8 s) of life.
- The imps use `monstats.txt` `wildimp`: the Druid's raven row (Raven AI) drawn as `imp1`. Each imp hit deals
  `firemindam`/`firemaxdam` = 4 x the skill's fire damage (`aurastat1-2`). 3 imps x 3 attacks give up to 36 times
  the impact.
- They shoot: `wildimp` `MissA1` is `infernalimpbolt` (a copy of the imps' `impmiss21`, drawn as
  `expansion_imp_fireball`, `SrcDamage` 128). `CollideKill` 0 lets a bolt fly on through each enemy in its line, and
  `LastCollide` 1 keeps it from hitting the same enemy twice. Native Ravens, Summon Tainted and stock spells are
  untouched.
- Targeting: before the stock Raven think, the wrapper searches 16 subtiles around the imp (D2R's nearest-target
  search with Chain Lightning's flags, as Decoy's auto-aim). If it finds an enemy, it starts an A1 attack at it from
  where the imp stands. Otherwise the stock think moves the imp.
- Lifetime and attack budget: the rule wraps monai row 107's (Raven) think. It counts each attack that the think
  starts (mode A1). After the last attack, or at the end frame, D2R's `RemovePet` takes the imp off the owner's pet list
  and kills it, as the cap replacement does. Two other ways to end an imp failed in game: D2R's raven attack count
  never ran down for these imps, and a zeroed count let an idle imp linger 1-5 s longer. The pet-end event that ends a
  Decoy does not end them either.

## Limitations

- The pets share the `raven` pet type, so the party frame labels them "Raven".
- The lifetime tracker is one fixed ring for the solo prototype.
- The target search has no explicit line-of-sight test. A bolt at an enemy behind a wall hits the wall and still uses
  one of the 3 attacks.
- Placeholder art: Act 5 imp and Meteor visuals.
- Solo only. Multiplayer is unchecked.

## Follow-up for production (not this pass)

The production intent is a separate Demon tree skill with required level 18 and Summon Tainted as the proposed
prerequisite. It does not replace Blood Boil. This needs:

- **A tree slot.** The Demon tree's free grid position, which the Warlock goals hold for the beta's new skill
  (`docs/features/warlock.md`, goal 2).
- **Skill ids.** A new `skills.txt` row is a new id past the class's current 30. Check that it doesn't collide with
  the merged ids (`merge/ids-skills.tsv`). Item skill stats hold ids below 512.
- **Save compatibility.** A 31st Warlock skill changes the save's skill section. Saves and the toolkit's save tools need
  a migration or proof that older characters load.
- **Its own pet type, monster and missile rows.** The pet type gives the "Wild Imp" label. The new monster and missile
  rows go through the id and HD-map steps.
- **Multiplayer storage for the lifetime tracker.**
