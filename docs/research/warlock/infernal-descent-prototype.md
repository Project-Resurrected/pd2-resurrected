# Infernal Descent prototype (local only)

A throwaway prototype for a more active Demon Warlock. It is not for merge or release, and its numbers are not balanced.

## Temporary substitution

**Blood Boil (skill 380) becomes Infernal Descent.** The row keeps Blood Boil's key, id, tree slot, icon and
prerequisites, so saves keep their layout and the formulas that name `Blood Boil` still parse. Only the prototype
build has this change. Test it on a disposable Warlock.

## How it works

- `skills.txt` Blood Boil: cast like Meteor (srvdo/cltdo 28) with the new missile `infernalmeteorcenter`. Its impact uses
  Blood Boil's fire damage.
- On landing, core-rules (`plugin/core-rules/missile/infernal_descent.cpp`, a wrap of srvhit 14) calls the Raven
  creator (`SummonRavensAt` in `skill/raven.cpp`) at the impact point.
- `calc3` = 3 imps per cast, `petmax` = 6 (the oldest is replaced), `Param5` = 6 attacks per imp.
- `monstats.txt` `wildimp`: the Druid's raven row (Raven AI, which ends the pet after its attacks) drawn as `imp1`. Its
  hits use `firemindam`/`firemaxdam` = the skill's fire damage (`aurastat1-2`).

## Limitations

- There is no timed end. Idle imps stay until they attack 6 times or a new cast replaces them. The pet-end event that
  ends a Decoy left these pets alive in game.
- The pets share the `raven` pet type, so the party frame labels them "Raven".
- Placeholder art: Act 5 imp and Meteor visuals. Solo only. Multiplayer is unchecked.
