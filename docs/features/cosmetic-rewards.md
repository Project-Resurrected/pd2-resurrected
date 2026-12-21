# Cosmetic rewards

Design for [#1716](https://github.com/synpoox/pd2-resurrected/issues/1716).
[The account owns each unlock](../adr/0009-account-wide-cosmetic-unlocks.md). Characters choose their looks independently.
Keep effects within Diablo II's dark fantasy style and make portal entrances easy to read in combat.

## Angelic town portal (retired)

The Angelic Portal (Solar Eclipse) and its 1,000,000 monster-kill unlock are retired (#3537), with no grandfathering.
Lifetime [kill totals](../player-persistence.md#account-statistics) stay as they are. A stored Angelic choice (portal
choice 2) reads as Default and is never equipped, granted or reused for another look. Rendering variant 2 stays in the
portal variant list only so Black Invader keeps variant 3.

## Archangel's Wake

Archangel's Wake (#3541) is a town portal look the account owns (`archangels_wake` in the
[handoff](#account-appearance-handoff)). A pointed arch of flame-like gold strands flares from bright roots into a fine
crown tuft. From the crown a long silk sweep per side cascades down, then rises in an S that curls back inward, and a
lower sweep runs out from under each root: grey-lilac gauze led by white threads with sparse gold strands. The deep
violet doorway holds rising nebula filaments, stars and a dim eddy on its floor; broken gold rings sit behind the
arch's head and sweep once in front, and light pools on the ground. Highlights glide along the strands, the wings
breathe and sway out of step and motes rise, on one 12 second loop. Each character equips it under
Inventory > Cosmetics > Town Portal. It is portal choice 5 and rendering variant 4, after Black Invader (3); the retired
choice and variant 2 are never reused. Without ownership a stored Wake shows the Default portal and stays stored until
the player picks another one. In multiplayer the guest sends the choice with its aura, as Black Invader, and the host
shows it. A map entrance opened by its owner takes the look too. `tools/archangels_wake.py` builds the effect, its
masks and both portal variant lists.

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

## Angelic Footprints

An account that owns the `angelic_footprints` look can pick Angelic Footprints under Inventory > Cosmetics > Footsteps.
It is its own choice: owning it neither needs nor grants Genesis or Chronicle. Each step leaves a white core in a gold
halo whose sparks rise as they fade. `tools/angelic_footsteps.py` derives it from the stock Chronicle print and checks
the output per game build. The host marks the wearer with PD2R state 292, and each client draws PD2R missile 1129.
Only the host's own and single-player characters show it for now; a guest's choice reaches the host with #3540.
If the look lapses, the saved choice shows as None and stays stored.

## Account appearance handoff

Account looks are owned by the account. What a character wears is that character's preference (#3536).
The launcher hands core-rules the signed-in account's response once per launch, and the game reads it at start:

- `PD2R_ACCOUNT_APPEARANCE`: the account response body, verbatim JSON. Set to `null` when signed out.
- `PD2R_GENESIS_FOOTSTEPS=1`: the older launcher's flag. It counts only when `PD2R_ACCOUNT_APPEARANCE` is not set
  at all; any value of that variable, even empty, `null`, invalid or stale, overrides it.

The body is the legacy `{"genesis_footsteps":true}` or version 1:

```json
{"genesis_footsteps":true,"appearance":{"version":1,"revision":12,"issued_at":1797789600,"valid_until":1797790500,
 "looks":[{"id":"genesis_footsteps","until":null},{"id":"angelic_wings","until":null}],
 "title":{"id":"genesis_founder","until":null},"badge":{"id":"member_2","until":1800381600}}}
```

Rules:

- Not valid JSON (RFC 8259, strictly), not an object, `null`, empty, or a top-level known member repeated or any
  top-level member name with an escape: owns nothing.
- A valid version 1 block grants rights only while `issued_at <= now < valid_until`. The game checks this on every
  read and equip, for looks, title and badge. Outside the window it owns nothing at all, Genesis included,
  whatever the legacy bool says. An entry's `until` is exclusive; `null` means the account owns it permanently,
  which still shows only inside the window.
- A valid block has each of `version` (1), `revision`, `issued_at`, `valid_until`, `looks`, `title` and `badge`
  exactly once, and no member name in the block or its entries has an escape. Numbers are nonnegative integers and `valid_until > issued_at`. `looks` is an array of at most
  256 entries; `title` and `badge` are an entry or `null`. An entry has `id` and `until` (`null` or a nonnegative
  integer). Ids match `[a-z][a-z0-9_]{0,31}` and look ids are unique. The top-level `genesis_footsteps` is a bool
  and is `true` exactly when `looks` has `genesis_footsteps` with `until: null`.
- Unknown members are skipped and unknown well-formed look ids are ignored.
- A missing, `null`, incomplete, inconsistent or ill-typed block, or another `version`, grants nothing from the block.
  The body then counts as legacy: only `"genesis_footsteps": true` grants Genesis Footsteps, permanently.
- Ownership never writes a choice. A saved look the account does not own now (signed out, offline, stale, expired
  or lost) displays as the category's default and stays stored, so it returns when the account owns it again.
  Only owned looks can be equipped.

Code: `plugin/common/account_appearance.h` (`Parse`, `Load`, `Owns`). A new look adds its id to `Looks` and its choice
to its category's `Allows` in `plugin/common/player_store.h`, gated by `appearance::Owns(<id>, now)` as Genesis is.
Titles and badges are parsed (`Account::Shown`) for the name display; nothing draws them yet. The plugin log's
Cosmetics tab line ends with `account looks: none`, `legacy Genesis`, `current` or `stale`.
