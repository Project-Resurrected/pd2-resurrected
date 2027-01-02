# The Warlock in PD2's style

The Warlock is the one class not held to the PD2 baseline. It is D2R's Warlock on build 93847, changed only where a
skill falls short of PD2's style: a skill that already meets the bar below stays as D2R has it. No full redesign is
needed. These are its goals, set in [#149](https://github.com/synpoox/pd2-resurrected/issues/149). The tree is not
redrafted ([#150](https://github.com/synpoox/pd2-resurrected/issues/150) was dropped): changes go into the change log one
skill at a time. Balance targets and items were set in [#195](https://github.com/synpoox/pd2-resurrected/issues/195).

## Goals

1. **Identity.** Keep D2R's three trees and their themes: Demon (summons, blood), Eldritch (sword, blades, hexes) and
   Chaos (fire, sigils, miasma).
2. **Skill count.** The class ends at 33 skills, 11 per tree, like PD2's classes. The alpha started with D2R's 30 skills,
   changed where needed, with one grid position per tree left empty for a new skill. It has 31 since
   Infernal Descent ([#3360](https://github.com/synpoox/pd2-resurrected/issues/3360), Demon tree). The rest follow in the beta.
3. **The PD2-style bar.**
   - Every tree carries at least one full endgame build.
   - Main skills get PD2-style synergies written on their descriptions, mostly from their own tree.
   - No dead skills: each skill is a main skill, a synergy, a working one-point utility or a prerequisite worth taking.
   - A mastery per tree is not required.
4. **Allowed changes.** Numbers, synergies, prerequisites, a skill's position inside its own tree, and reworking how one
   skill works while it keeps its theme. Not allowed: moving a skill to another tree, replacing a skill, re-theming a
   tree or reworking a whole tree; PD2 has never done these.
5. **Engine budget.** Only engine rules the port already has or builds anyway: D2R's Warlock functions and PD2's
   functions ported for the other classes. Each new engine rule needs the owner's approval.
6. **Baseline.** D2R's Warlock on build 93847. The change log below records every change from it and why. A D2R patch
   that changes the Warlock is reviewed as a re-baseline, not followed.

## Balance targets

The design targeted one endgame build per tree against a PD2 reference build. Chaos aimed for top tier and Demon
and Eldritch aimed for mid-pack. On
2026-12-10 the owner playtested and accepted the current Demon, Eldritch and Chaos balance for promotion to
`next`. The sign-off was qualitative. The timed comparisons described below were not run.
([Demon #2993](https://github.com/synpoox/pd2-resurrected/issues/2993),
[Eldritch #2994](https://github.com/synpoox/pd2-resurrected/issues/2994),
[Chaos #2995](https://github.com/synpoox/pd2-resurrected/issues/2995))

| Tree | Endgame build | Reference build | Target |
|---|---|---|---|
| Demon | Summoner (Summon Goatman, Summon Tainted, Summon Defiler, Bind Demon); Summon Tainted the likely main summon | PD2's Druid summoner | Mid-pack. Players rank D2R's pure summoner B to C tier, so it needs the most buffs |
| Eldritch | Blade melee (Echoing Strike, Blade Warp, Mirrored Blades) | PD2's Sacrifice Paladin | Mid-pack. Players rank Echoing Strike D2R's strongest Warlock build, so it comes down |
| Chaos | Fire (Ring of Fire, Flame Wave, Apocalypse) | PD2's Combustion Sorceress | Top tier |

Hexes and Miasma stay as synergies or second builds with no target of their own.

**Endgame gear.** Both builds of a test wear the same tier of gear: full skillers, Hellfire Torch, Annihilus, GG
corruptions, high-end runewords and chase uniques from the shared drop pool, but no unique that drops from only one boss.
Each work item writes its exact item list.

**Original benchmark plan.** The reference build would be played in the port itself (PD2's classes are complete and Exact from
alpha 0.1.0), on the same spawned gear and in the same place, on a level 90+ character in Hell. Compared: kill time on a
fixed Hell pack, kill time on one boss, and whether the build survives the pack. Mid-pack means a kill time within about
±20% of the reference's; top tier means at or faster than the Combustion Sorceress. [WL2](https://github.com/synpoox/pd2-resurrected/issues/234) may tune the ±20%.

## Warlock items

The alpha adds no Warlock-only items. It keeps D2R's item lineup: the 15 grimoire bases, the uniques
Measured Wrath, Ars Dul'Mephistos, Ars Tor'Baalos and Ars Al'Diablolos, Horazon's Secrets, the runewords Authority and Void (#3733), Vigilance on
grimoires, the Warlock tree affixes and the Warlock skillers. What the alpha does is make PD2's per-class item rules reach
the Warlock ([WL1](https://github.com/synpoox/pd2-resurrected/issues/233)): Hellfire Torch and Spirit Ward roll a class skill from classes 0-6 only (`randclassskill`), and
grimoires need their corruption outcomes and class-item crafting. Annihilus rolls all skills and needs nothing.

What [WL1](https://github.com/synpoox/pd2-resurrected/issues/233) found and did ([#233](https://github.com/synpoox/pd2-resurrected/issues/233)):

- Hellfire Torch and Spirit Ward roll classes 0-7 (the committed `itemtypes.txt`), as D2R's own Torch does.
- Corruption and crafting already reach grimoires: PD2's rows name item types (`shld,nos`, `shld,mag,noe`), and a
  grimoire is a `shld`.
- PD2 made class affixes ten times as common (frequency 1, 2, 4 -> 10, 20, 40); D2R's Warlock affixes take the same
  (the patch).
- PD2 added, for each other class, +1 class skills on body armor, shields and helms, and two kinds with `rare` 3:
  +2 class skills on the same, and +3 to each tree on the class's items. `rare` 3 means rare items only
  ([#254](https://github.com/synpoox/pd2-resurrected/issues/254)): ProjectDiablo.dll's affix picker (rva `0x389080`,
  its quality from D2Common #10106; asm `0x3892c1`-`0x38934c`) takes `rare` 0 on no rare, crafted or tempered item
  (quality 6, 8, 9), 1 on any, 2 on no crafted or tempered item (no PD2 row has 2), and 3 on quality 6 only. D2R
  reads the column as a flag (`0x58c940`), so core-rules refuses 2 and 3 where PD2 does (`loot_rules.cpp`,
  `docs/features/core-rules.md`). The Warlock gets the same five rows, the
  tree ones on daggers and grimoires as its other tree affixes, at ids 1042-1046 (the `+` lines in
  `merge/ids-magicprefix.tsv`).
- PD2's grand-charm skillers also roll on the PvP charm (`lchp`); PvP is cut, so the Warlock's don't.
- See [Item and mana changes](#item-and-mana-changes) for the adjustments made by the rebalance.

## Work items

| # | Work item | Plugin | Blocked by |
|---|---|---|---|
| [WL1](https://github.com/synpoox/pd2-resurrected/issues/233) | PD2's per-class item rules reach the Warlock: Hellfire Torch and Spirit Ward roll the Warlock (class 7) too, grimoires get corruption outcomes and class-item crafts like PD2's other class items, and any other per-class rule found is fixed or gets an deviation row | none (data) | none |
| [WL2](https://github.com/synpoox/pd2-resurrected/issues/234) | Demon summoner against the Druid summoner: play session, gear list, test, skill changes in the change log | none, unless a change needs an engine rule (goal 5) | [WL1](https://github.com/synpoox/pd2-resurrected/issues/233), the Druid complete |
| [WL3](https://github.com/synpoox/pd2-resurrected/issues/235) | Eldritch blade melee against the Sacrifice Paladin, as [WL2](https://github.com/synpoox/pd2-resurrected/issues/234) | as [WL2](https://github.com/synpoox/pd2-resurrected/issues/234) | [WL1](https://github.com/synpoox/pd2-resurrected/issues/233), [WL2](https://github.com/synpoox/pd2-resurrected/issues/234), the Paladin complete |
| [WL4](https://github.com/synpoox/pd2-resurrected/issues/236) | Chaos fire against the Combustion Sorceress, as [WL2](https://github.com/synpoox/pd2-resurrected/issues/234) | as [WL2](https://github.com/synpoox/pd2-resurrected/issues/234) | [WL1](https://github.com/synpoox/pd2-resurrected/issues/233), [WL2](https://github.com/synpoox/pd2-resurrected/issues/234), the Sorceress complete |

## Changes from D2R's Warlock

| Skill | Change | Why |
|---|---|---|
| Flame Wave | The two burn spawners use `flamewaveburn` instead of PD2's `meteorfire` | Restore D2R's burn ([#2986](https://github.com/synpoox/pd2-resurrected/issues/2986)) |
| Cleave | Arc calculation uses `min(lvl+10,20)` | Reach the cap at level 10 and keep it at higher levels (#2986) |
| Summon Goatman, Summon Tainted, Summon Defiler | Close unbalanced pet formulas (Goatman now also uses the synergy below) | Make all three formulas parse (#2986) |
| Abyss | Cooldown 30 to 50 frames (1.2 to 2 seconds), matching the existing tooltip | Owner-approved delay (#2986) |
| Sigil Lethargy | Slow is `-min(15 + level, 45)` (was a flat -50); defense cut stops at -60. Still not a curse. | PD2's Decrepify caps at -60 and slows bosses; a flat -50 on one point was too much ([#2988](https://github.com/synpoox/pd2-resurrected/issues/2988)) |
| Sigil Rancor | Enrage chance 75% to 100% | PD2's Confuse value; removes the un-enraged quarter that hit harder |
| Sigil Death | Normal-monster execute is `5 + hard points * 2/5` percent (5% at 1, 13% at 20; was a flat 13%); tooltip reads it. The champion, unique and superunique threshold is still 10% | Execute now scales with investment |
| Sigil Death Explosion | 70-120% of the victim's life to 5-10% | PD2's Corpse Explosion values |
| Blood Oath | Redirect `calc1` = `min(blvl,20)`: 1% per hard point, cap 20 | Hard points buy the redirect (#2987) |
| Engorge | Life steal `Param11` 15 to 10, `min(ln21,50)` | Capped like PD2's Life Tap (#2987) |
| Consume | Life `par3 + blvl` | Hard points buy the life (#2987) |
| Bind Demon | Affix gates `calc2-5` read `blvl`; tooltip too | Champion and unique tiers by hard points (#2987) |
| Bind Demon targets | Ship `monpet.txt` with PD2-only demon rows using D2R's stock values as templates ([#3013](https://github.com/synpoox/pd2-resurrected/issues/3013), [#3022](https://github.com/synpoox/pd2-resurrected/issues/3022)). The shipped table omits 54 candidate rows, so Bind Demon cannot bind them: the 22 stock superuniques, 17 boss rows (`boss=1`), 3 boss-fight summons and 12 event spawns (Baal's Minion waves, Void beasts, treasure fallen, Bitter Depths event pack). Boss-pack ordinary demons stay bindable. Removing a row may also stop Consume on that monster (unverified); the owner accepted that possible loss | Owner rule: no event, boss or boss-fight binds ([#2992](https://github.com/synpoox/pd2-resurrected/issues/2992)) |
| Hex Siphon | Enemy damage `-(10 + blvl)` | Hard points buy the debuff, reaching -30% at 20 (#2987) |
| Mirrored Blades | Blade count `calc5` reads `blvl` | Count on hard points (#2987) |
| Summon Defiler, Blood Boil | `localdelay` 25 | Cooldowns (#2987) |
| Summon Goatman | Own damage `Param5/6` 10/10 to 15/15; new synergy +12% per hard point of Summon Tainted and Summon Defiler (a literal 12 in the formula: calc codes read Param1-8 only, all in use); `localdelay` 25; duplicate pierce stat removed | Endgame pet (#2990) |
| Summon Tainted | `localdelay` 25 | Cooldown (#2990) |
| Tainted Fire Ball | Synergy `Param8` 20 to 8, sources Blood Boil and Summon Goatman | Flatter damage (#2990). Level brackets lowered (owner-approved as written): `EMinLev4/5` 48/50 to 38/36, `EMaxLev4/5` 50/55 to 40/38 |
| Blood Oath | Demon life `Param5/6` 50/35 to 25/15; resist `Param8` 79 to 50 | PD2 pet size (#2990) |
| Infernal Descent | New skill (id 683, the class's 31st): Demon tree, row 5, column 3, required level 24, prerequisite Summon Defiler. See [Infernal Descent](../research/warlock/infernal-descent.md) | A more active Demon build ([#3360](https://github.com/synpoox/pd2-resurrected/issues/3360)) |
| Bind Demon | Second prerequisite Summon Defiler to Infernal Descent | The new skill sits between the two (#3360) |
| Summon Tainted | `passivecalc2` adds the player's `passive_fire_mastery` to the demon's own | The player's +% Fire Skill Damage reaches the Tainted's fireballs ([#3363](https://github.com/synpoox/pd2-resurrected/issues/3363)) |
| Summon Tainted | `sumskill4` hands the demon the hard points of Summon Goatman | Tainted Fire Ball's synergy is worked out on the demon ([#3715](https://github.com/Project-Resurrected/pd2-resurrected/issues/3715)) |
| Sigil Death Explosion | Helper skill: `reqlevel` 1 to blank | With 31 class skills, grimoires could roll it as a skill bonus ([#3709](https://github.com/Project-Resurrected/pd2-resurrected/issues/3709)) |

## Item and mana changes

The grimoire bases and their automagic affixes use group 328. This avoids the collision with the movement penalty in
group 306 ([#2986](https://github.com/synpoox/pd2-resurrected/issues/2986)).
The other item and mana changes are from [#2991](https://github.com/synpoox/pd2-resurrected/issues/2991).

- `charstats.txt` Warlock `ManaPerLevel` 6 to 9 (D10).
- `armor.txt`: exceptional and elite grimoires (wa6-waf) get 3 sockets, as the Necromancer's heads do (I3, D6).
- Dreadfang gains melee splash (`splash`, as PD2's melee uniques) (I4).
- Ars Al'Diablolos Apocalypse +3-5 to +1-3 (I5, D7).
- Horazon's Splendor: full-set Enchant oskill 30 to 18, and the two-piece fire pierce on Horazon's Secrets 25 to 15 (I6, D7).
- The four Warlock charge suffixes that list `head` (Miasma Bolt, Lethargy, Rancor, Apocalypse) also roll on `grim` (I7).
- Chaos and Demon tree prefixes (the eight Warlock grimoire-and-knife rows without `tkni`) exclude throwing knives (`tkni`) as Eldritch's do (I8).
- The two +Warlock skills prefixes on knives and grimoires (Devil's, Arch-Devil's) exclude throwing knives too, and the eight
  Warlock charge suffixes take PD2's frequency 10, as every other class's do ([#3716](https://github.com/Project-Resurrected/pd2-resurrected/issues/3716)).

## Proposals omitted from the promotion

- The owner kept the existing Hex Bane and Eldritch Blast damage, synergy values and sources. Hex Siphon's per-kill
  bonus still scales with Engorge. The proposed base-damage rescaling and related synergy tooltip edits were also
  dropped. ([#2989 owner decision](https://github.com/synpoox/pd2-resurrected/issues/2989#issuecomment-7470656276))
- Psychic Ward keeps its original cooldown and stun values, Blade Warp keeps its flat 0.8-second cooldown, and the
  Blood Boil radius tooltip was left as it was. The additional damage levers for Echoing Strike and Mirrored Blades
  stayed out of the accepted balance.
- The epic adds no Blade Warp or Apocalypse engine rule and no additional fire or Miasma damage tuning. The grimoire
  skill-roll list and damage tally command were outside the promotion scope.

The [historical proposal](../research/warlock/rebalance-proposal.md) records the original design and benchmarks.
The [mechanics notes](../research/warlock/mechanics.md#runtime-checks-2985) record what the earlier checks observed.
