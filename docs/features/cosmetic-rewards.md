# Cosmetic rewards

Design for [#1716](https://github.com/synpoox/pd2-resurrected/issues/1716).
[The account owns each unlock](../adr/0009-account-wide-cosmetic-unlocks.md). Characters choose their looks independently.
Keep effects within Diablo II's dark fantasy style and make portal entrances easy to read in combat.

## Angelic town portal

The Angelic Portal is the only new town portal reward at launch.
It unlocks automatically at **1,000,000 tracked monster kills** on the account. A player already at or above the threshold qualifies immediately.
Notify the player when it unlocks. Each character keeps its current portal until the player equips the Angelic Portal on that character.
Add the [lifetime Hardcore and Softcore totals](../player-persistence.md#account-statistics), including retired and deleted characters.
Keep the existing count of two kills for each fortified non-boss map monster. The two mode reports remain separate.

The portal should look like an entrance Tyrael would step through. Use the [motion reference](https://www.youtube.com/watch?v=dyrjGj7eAbE)
with fewer spikes, softer flowing shapes and no pillars. Favor brilliant white and gold.
The motion and silhouette should make it a clear step up from [Chronicle gold](../research/cosmetics/portal-vfx-variant.md), even at gameplay scale.

## Uber boss rewards

A solo Tier 2 kill of Diablo Clone, Rathma or Lucion unlocks that boss's existing PD2 cosmetic aura for the account.
Use the [recorded solo Tier 2 kills](../player-persistence.md#character-combat-statistics) for retroactive credit.
Rathma's reward should be blue. Preserve the original PD2 looks for all three bosses.

Each character can display one cosmetic aura at a time, independently of its portal and gameplay auras.
A character with no choice shows no backlight, even at level 99. Inventory > Cosmetics offers None first, then the native
Chronicle backlight, the level 99 glow (level 99 only) and the unlocked boss auras. None stays off until the player picks another one.

[Issue #3325](https://github.com/synpoox/pd2-resurrected/issues/3325) tracks restoring the boss rewards.
The [original port omitted the trophy flags](../pd2/uber-bosses-dll.md#6-guaranteed-drops-and-rolls)
and [the level 99 implementation](https://github.com/synpoox/pd2-resurrected/issues/1838) excluded the boss markers.
Verify the PD2 marker for each solo Tier 2 kill and its appearance in HD before treating the existing overlay entries as complete.

## Genesis Footsteps

The first character save accepted in Genesis permanently unlocks Silver Smoke footsteps for the signed-in account.
Signing in, having a role or playing in the pilot does not qualify. The unlock follows the account into Standard
and later leagues. It is separate from the Black Invader Portal and its six Season Challenges.

Choose None, Chronicle Footsteps or Genesis Footsteps under Inventory > Cosmetics > Footsteps for each character.
Chronicle still requires the Sets category. In multiplayer, the guest sends only the selected look alongside
its aura and portal. The host mirrors it with PD2R state 291. Each client draws a short-lived visual
(PD2R missile 1128) at moving players' positions. A late joiner can read the current state without replaying steps.
