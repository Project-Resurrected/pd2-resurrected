# Zhar the Mad's missiles in HD (#3107)

## Barrage and Strike follow-up (2026-12-12)

On Loader and Core 1.4.0-beta, Zhar's actual casts resolved `ZharBolts` through `zhar_bolts` and
`ZharFireball` through `zhar_fireball`. The earlier lookup check missed the word separators.
Changing the models under the existing spellings left both projectiles invisible. Adding just those
two keys with the original models restored the spreading fan of 14 firebolts and the short fireball
flight before the explosion. Paired Legacy captures retained the yellow bolts and fireball.
The earlier row-bisection proposal below is superseded.

The rule behind the separators (#3705): D2R's converter (3.4 `0x6669f0`) lower-cases a missile's name and puts a `_`
before a capital that follows a letter or digit, and before a digit that follows a letter. 49 other PD2 missiles had only
the spelling without the separators. `hd_key` in [pd2_missiles_hd.py](../../../tools/pd2_missiles_hd.py) now follows it.

## Ring and Armageddon follow-up (2026-12-12)

The chained ring uses the default electric Nova layer without a source-skill filter, isolated to
ZharNovaOrbHitMissile. The impact uses the stock Armageddon layer filtered on ZharArmageddon.
In isolated casts the Legacy rock and trail were pale blue before impact, and the central plume
was blue-white. HD showed orange in both phases. The HD rock carries the trail itself, so the
empty tail definition stays untouched. The Zhar-only variants reuse the existing blue flame gradient.
Rebuild them with [armageddon.py](../../../art/monsters/zhar/src/armageddon.py) and AssetKit.

## Original investigation

Investigation of 2026-12-07/08, on loader 1.4.0 (game image stamp 0x69a774a9) and `next` at 155d7680. Zhar is
`ZharTheMad`: monstats code `$4`, HD model `summoner`. The owner saw this in game, in HD:

| Effect | Missile chain | HD (legacy draws all) |
|-|-|-|
| Barrage | ZharBolts | nothing |
| Strike | ZharFireball, then fireexplode | the explosion only |
| Armageddon | Zhararmageddonrock / tail / explosion | meteors and impact, without the Armageddon look |
| Lightning ring | Zhararmageddonrock, then ZharNovaOrb (no art), then ZharNovaOrbHitMissile | nothing |
| Zhar himself | `$4` uses the summoner model | T-pose: the model has no A1, S1 or S2 clip |

## Causes

| Effect | Status | Cause | Fix (not applied; regenerate with the audit's `--fixes`) |
|-|-|-|-|
| Lightning ring | **Proven in game** | `electric_nova.json` (D2R's own file) has two entities, both with a skill filter: an empty one (the default layer) and `Attack`. ZharNovaOrbHitMissile comes from another missile's hit, and no skill names it, so neither layer drew. A copy with the filters removed drew the rings. The base game uses `electric_nova` only for Nova, which a skill fires directly. Which source skill the game gives the hit missile is unproven; `Attack` (skill 0) is likely. | Map the missile to `electric_nova_chained` (default layer only, no filter). Four other PD2 missiles are made the same way and probably miss too, unverified: `powerstrikenova2`, `powerstrikenova2valk`, `thunderstormnova`, `frozenorbnova light`. |
| Armageddon burst | Proven in data | `exp_arrow_explode.json` draws its Armageddon layer only for source skill `Armageddon`; Zhar's skill is `ZharArmageddon`. | Copy the entity, filtered on `ZharArmageddon` (the PR 1405 pattern). |
| Barrage bolts | **Open**; narrowed to the missile row | See below | none yet |
| Strike projectile | Unclear | The bolt cause may cover it too | none yet |

### Ruled out for the bolts

| Hypothesis | How it was ruled out |
|-|-|
| Missing key, or a case mismatch in `missiles.json` | Both spellings are present; other mixed-case missiles draw (owner) |
| The client never creates the missile | `cltdofunc` 17 at `0x2af010` uses `cltmissileb` for monsters (the check at `0x34b340`) and creates the missile through `0x1b7760` |
| The HD definition | Game run 2: ZharBolts pointed at the fireball definition, which draws, still showed nothing |
| Release-point tracking | Game run 1: copies without `TrackReleasePointDefinitionComponent` still drew nothing |
| Zhar's cast mode has no HD clip | Game run 4: cast in S1, which has a clip (`skill1`), still drew nothing |
| The HD name lookup | Reverse engineering: the name table is built at `0x663ea0` and read at `0x662fb0`; the missile case returns the row's entry with no condition |
| Zhar as the owner (**likely, not confirmed**) | Live sweep: both detector versions called ZharBolts fired by the **player** missing in HD. Nobody checked the frames by eye, and the sweep spawns through `ClientCreateMissile`, not the skill's own `cltdofunc` 17 |

So the drop most likely depends on the ZharBolts missiles.txt row itself. Before bisecting, confirm the player-owner
result by eye in one frame pair. Its row is a clone of succubusmiss: firebolt model,
`yoffset -15`, Range 120, Vel 10, `NextHit 1`, `NextDelay 4`. Teeth has the same skill functions and draws. Nova
and Teeth both use `NextHit` and draw, so `NextHit` alone is not the cause.

**Next step:** bisect the row. In a test slot, copy firebolt's values into the slot's own ZharBolts row one column (or
half the columns) at a time. After each change, restart, fire it with `msweep <row> player` and look at HD. The column
that brings the visual back becomes a static rule for the offline audit.

## Tools (toolkit, PR synpoox/d2rAI-toolkit#468)

How to run them: the toolkit's `docs/missile-audit.md`. The `d2r-hd`, `d2r-skill`, `d2r-monsters` and
`d2r-in-game-testing` skills link to it.

| Tool | Use | Trust |
|-|-|-|
| `python -m hdkit.fx.missile_audit` | Offline audit of every missile, or of a `--monster`, `--skill` or `--missile` chain: missing or null keys, missing or empty definitions and effect files, skill filters, clone skills without layers, chained missiles on an Attack filter. `--fixes` writes proposals. | Data causes only; cannot see the bolt case |
| `testing/plugins/missile-sweep` (`msweep <row> [player\|monster]`) | Fires one missile on the client in a test slot | Works; best for bisection |
| `testing/missile_sweep.py` | Fires every missile and compares HD with legacy frames | **Experimental**: dim missiles and frame noise overlap, so results are wrong in both directions |
| `testing/unit_probe.py` | Reads the client's live missiles and their positions, read-only; knows the 1.4.0 layout | Verified live |
| `game_ctl.py ... key g` | Toggles HD and legacy for paired screenshots | The evidence behind every proven row above |
| `python -m hdkit.view fx ... --missile <name>` | Offline HD render of one missile | Cannot draw event-driven layers ("0 draws"); never reproduced an in-game miss |

Audit of `next` (1125 missiles): 1 error (`colossal thunderstorm` has legacy art and no HD key; stand-in
`lightningbolt_big`), 26 clone skills without their template's layer (Armageddon, Blaze, Meteor, Immolation Arrow and
Inferno clones: Blood Raven, the Megademon bosses, Radament's meteor, the A3 merc's Meteor, Sharptooth, Uber Tal,
Kanemith, "Armageddon SelfAura"), and the 5 chained `electric_nova` missiles.

## What didn't work

- **Offline renders as evidence:** every projectile resolved to a non-empty definition that draws offline. The miss is
  decided in the game, so only paired in-game screenshots settled anything.
- **Fixing the bolts through their HD definition** (copies without release-point tracking, then a remap to the fireball
  definition): no change in game. Don't retry it.
- **The live sweep's pixel detector:** after about an hour of calibration it still gives a false "visible" for one owner
  each of ZharBolts and the ring hit missile, and an earlier version flagged thin arrows as missing.
- **Spawning through the server's `CreateMissile`:** the unit never reaches the client. Use `ClientCreateMissile`.

## Test setup notes

- Spawn-and-watch checks: `goto 2` (Blood Moor), then `cheat mspawn ZharTheMad`, with no easykill so he keeps casting.
  He casts Barrage only at range, so stand away from him.
- An HDKit config used beside game checks must wait only on the slot it reads CASC from (for example
  `C:/D2RTestSlots/runs/game.lock.4` with `dir` set to Slot 4). A `game.lock*` glob hangs while any other lane plays.
- When auditing a ref other than the worktree's, export all of `files/data/hd`, not just `hd/missiles`: effect files
  live under `hd/vfx`.
