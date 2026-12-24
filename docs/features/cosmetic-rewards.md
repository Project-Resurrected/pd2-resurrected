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
the player picks another one. The host checks its local account grant at every player sample. A guest sends choice 5
with its aura. That request only shows Wake while the host holds a [verified presentation](#verified-presentation)
listing `archangels_wake` for that admission and player unit. Expiry or withdrawal restores blue for new town portals.
Each client then decides by itself whether to draw it (see [drawing](#who-draws-a-look)).
Renewal restores the selection without another equip. A map entrance takes the opener's current look after a fresh
Wake check at opening time. If that check fails the entrance stays stock red. Existing portals keep their opening look.
`tools/archangels_wake.py` builds the effect, its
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
(PD2R missile 1128) at the positions of moving players whose look it has [verified](#who-draws-a-look). A late joiner can read the current state without replaying steps.

## Angelic Footprints

An account that owns the `angelic_footprints` look can pick Angelic Footprints under Inventory > Cosmetics > Footsteps.
It is its own choice: owning it neither needs nor grants Genesis or Chronicle. Each step leaves a white core in a gold
halo whose sparks rise as they fade. `tools/angelic_footsteps.py` derives it from the stock Chronicle print and checks
the output per game build. The host marks the wearer with PD2R state 292, and each client that has
[verified](#who-draws-a-look) the look draws PD2R missile 1129.
A guest's choice reaches the host through the verified presentation flow below (#3540).
If the look lapses, the saved choice shows as None and stays stored.

## Angelic Wings

An account that owns the `angelic_wings` look can pick Angelic Wings under Inventory > Cosmetics > Back, a category of
its own: the chosen backlight, footsteps and portal stay as they are. Layered ribbons of white-gold energy flow from
the shoulder blades, breathe and trail, sweep back at a run and lag a turn before they settle.
`tools/angelic_wings.py` derives the effect from the stock Chronicle backlight (3.3 and 3.4) and checks the output per
game build. An overlay draws at world yaw 0, so the effect takes its facing from the way the character walks: the
wings show from the first step, stay behind the walking direction and keep it at rest. Taking the overlay off removes
them at once. Turning on the spot without a
step, as when casting, does not turn them ([prototype notes](../research/cosmetics/wings-prototype.md)). The host marks
the wearer with PD2R state 293 and checks the owned look on every sample, so a lapse mid-session hides the wings at once.
The state carries no overlay: each client adds PD2R overlay row 367 (`angelic_wings`) itself once it has
[verified](#who-draws-a-look) the look.
HD only: the Legacy (G) view has no Back tile. A guest's Wings reach the host through the verified presentation flow
below (#3540).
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
Short player messages in the HD HUD can show a title and badge before the name. The
[sender binding](../research/cosmetics/chat-sender-badge.md#binding-a-row-to-a-player) uses the local account
snapshot or the host relay at insertion. Messages with item links, wrapped text or too little space for the
prefix keep the stock presentation. The plugin log's
Cosmetics tab line ends with `account looks: none`, `legacy Genesis`, `current` or `stale`.

## Verified presentation

In a hosted game a player's account looks reach the other players, the host's among them, only through a presentation
the account service signed for that game, that join and that character (#3540). The host carries it and every client
checks it (#3603). Earned and ordinary choices (backlights, boss auras, portals) travel as before. Offline and single-player games keep the launcher handoff above.

Each launch may have a companion, started by the launcher, that holds the account session. The game never sees
account credentials. It talks to the companion over one named pipe whose name the launcher passes in
`PD2R_PRESENTATION_PIPE` (`pd2r-presentation-` plus 16 to 64 of `[A-Za-z0-9_-]`). Without the variable, or with no
companion answering, account looks stay off for guests and gameplay is unaffected.

Pipe protocol, version 1. The companion is the server: local clients of the same Windows user only, message mode.
core-rules opens one connection per request, writes one UTF-8 JSON request (at most 256 bytes), reads one reply
(at most 1024 bytes; a larger one fails), then closes. Each read and write waits at most 2 seconds. All calls run
on one worker thread with a queue of four requests, so the game, UI and frame threads never wait on the pipe.

| Request | When | Reply |
| --- | --- | --- |
| `{"op":"game_open","version":1}` | the host's game starts | `{"game":"<token>","expires_at":<s>}` |
| `{"op":"game_close","version":1,"game":"<token>"}` | the host's game ends | ignored |
| `{"op":"presentation","version":1,"game":"<token>","character":"<name>"}` | a guest learns the game token, or the host's own is open | a presentation |
| the same plus `"player":"<token>"` | refresh, at three quarters of its lifetime | a presentation with that player token |
| `{"op":"account","version":1}` | at three quarters of the account window, or at its end when that comes within 30 s (every 5 minutes without one) | the `PD2R_ACCOUNT_APPEARANCE` body |

Tokens are opaque, 16 to 64 of `[A-Za-z0-9_-]`, and carry no account or character id. A game token holds at most
24 hours. Any other reply, such as `{"error":"..."}`, counts as none: the guest retries after 30 seconds.

The guest numbers each join: entering a game, leaving it, or a new character starts a new one, and a reply for an
earlier join is dropped, so a late reply can never bring back a join token already spent. A refresh must have a later
`issued_at` than the presentation it replaces, and the next one is never asked sooner than 30 seconds later.

The `account` reply bridges the launcher's running-account refresh ([resurrected-launcher#399](https://github.com/synpoox/resurrected-launcher/issues/399),
[#400](https://github.com/synpoox/resurrected-launcher/issues/400)). Only a body with a valid version 1 block, or
exactly `null` (signed out, owns nothing), replaces this process's account snapshot. Anything else counts as a failed
call, including `{"error":"..."}`, malformed JSON and a body whose block is missing or invalid but whose legacy
`genesis_footsteps` is `true`: the legacy grant comes only from the launch handoff. A failed call keeps the snapshot,
which still lapses at its own `valid_until`, and retries after 30 seconds. Readers copy the snapshot under a shared
lock, so a renewal never changes one in use. Without a companion the launch handoff is the only snapshot, as before. On the host
and in single-player, the local character's account looks follow the snapshot on every sample, so they stop at
`valid_until` and return, with the stored choice untouched, when a renewed snapshot grants them again; a new
snapshot also reads the stored choices again, off the game thread.

A presentation:

```json
{"version":1,"binding":{"game":"<game token>","player":"<join token>"},"character":"Example",
 "issued_at":1797789600,"expires_at":1797790200,"looks":["genesis_footsteps","angelic_wings"],
 "title":"genesis_founder","badge":"member_2","proof":"<key_id>.<signature>"}
```

- Each member appears exactly once, nothing else, with no escapes. `title` and `badge` are an id or `null`.
  At most 16 look ids, unique, each `[a-z][a-z0-9_]{0,31}`; ids this build does not know are kept out of display.
- `proof` is the key id, a dot and an Ed25519 signature (unpadded base64url, 64 bytes) over the ASCII
  `pd2r-presentation-v1 <mode> <key_id>`, a line feed, and the presentation without `proof` as compact JSON with
  sorted keys. The game rebuilds that text from the parsed fields.
- `mode` is `live` or `test`. Each build pins its own public keys and mode (`presentation::Pinned`); a key or mode
  from a peer or the environment is never trusted. Release builds trust live keys only, pinned in source by review:
  key id `live-1`.
- A disposable test build may pin test public keys instead:
  `-DPD2R_TEST_PRESENTATION_KEYS="<id>=<key>;..."` (id 1 to 32 of `[A-Za-z0-9_-]`, key 32 bytes as 43 unpadded
  base64url characters). Any other value stops configuration. That build trusts test mode only, warns in its log,
  and its DLL carries a mark `plugin_repro_check` refuses, so it never ships. No private key is ever needed or kept.
- It holds while `issued_at <= now < expires_at`, for at most 600 seconds.
- The `pd2r-presentation-v1` prefix keeps a presentation to this mod. Another Resurrected mod would sign under its own
  `<project>-presentation-v1` domain.

Network (core-rules channel 1): the host sends its game token to each guest that names its player (message 9) and
again when it changes. A guest sends its presentation to the host (message 10, at most 1024 bytes, one a second per
peer). The host keeps it until that peer is bound to an admitted slot (authenticated admission, see
[player persistence](../player-persistence.md)), then accepts it only when:

- the proof holds under the pinned roots, its game token is this game's and the game holds;
- its character matches the name the game gives that slot, so another player's name is refused;
- it holds now and lasts at most 600 seconds;
- its join token is new to this game, or is the one this slot already holds with a later `issued_at`. The first
  accepted join token binds to that slot and stays spent until the game ends: a replay, another slot, or the same
  character after leaving and rejoining is refused, and a rejoin needs a fresh token.

The host shows a guest's requested account look only while an accepted presentation that lists it holds; it checks
every sample, so expiry turns the look off and a refresh back on. The guest's display message names the look it
wants (`P=5` requests Archangel's Wake, `aura-display A P 0 1` Genesis, `... 0 2` Angelic Footprints,
`aura-display A P 0 F 1` Angelic Wings, with `F` 0 for no account footsteps). A guest sends the sixth field only while
Wings is chosen, so removing it sends a shorter form and clears it; a host without this field refuses that display
whole. Without proof the rest of that display
still applies.

The host's own player gets a presentation too, for the game its companion opened. It passes the same checks under a slot
of its own, refreshes like a guest's and is relayed like one.

The host relays each accepted presentation to its peers as the service signed it (message 11, always 1038 bytes: unit
id, serial, text size, text). A message of any other size is refused, so a build with the older summary record and this
one never misread each other. A slot that leaves is withdrawn with the same message and size 0. A joining peer gets the
token and every held record.

Each client, the host's own included, checks a relayed text once, when it arrives: the proof under its own pinned
roots, the token of the game it is in, a life of at most 600 seconds, and a join token no other unit has brought in this
game. The character name and the times are judged on every read. A record that comes before its unit, or was issued ahead
of this clock, therefore waits instead of being lost. A text that fails changes nothing.

Serials grow within a game: a client keeps the newest per unit id and ignores a stale or repeated one, and keeps a
withdrawal even for a unit it never saw, so an older record arriving late stays hidden. A newer slot on a reused unit id
replaces the old record. The client holds 16 units; evicting one raises a serial floor below which unknown units are
refused. Another game clears them.

### Who draws a look

The host's markers (states 291 to 293), portal byte and entrance record say which look a player chose. They draw nothing
by themselves. A client draws an account look for its own player from its own account, and for any other player only
while it holds a checked record that lists the look and is signed for the name this client has for that player:

| Look | Where the client checks | When the proof comes or goes |
| --- | --- | --- |
| Footprints | before each print, 60 ms samples | the next print follows it; prints fade by themselves |
| Angelic Wings | the same sample adds or removes the overlay to match | on or off within one sample, also an overlay the host put on by itself |
| Archangel's Wake, town portal | D2R's HD setup of object 59, by the owner name in packet `0x82` | blue until then; turned over within 250 ms of a proof that comes in the portal's first minute |
| Archangel's Wake, map entrance | the setup of object 60, by the opener's name in the entrance record | stock red until then; as above |
| Title and badge | a new chat line, by the name on that line | the next line follows it |

A portal that has shown the Wake on a client keeps it there for the game, also when it is built again. One whose proof
comes later than its first minute stays blue or red until the client builds it again, as on returning to town.

If a check cannot be installed, that look stays off; earned looks and play are unaffected. Without the
three overlay calls there are no Wings, without the chat rows no title or badge, and without the portal patch an observer
of packet `0x82` clears the Wake from every town portal and entrances stay red.

### Accepted limits

- A modified game on a player's own PC can draw anything on that PC.
- Within its at most 600 seconds, a presentation can be shown again in the same game for the same character name.
- A host decides what its game tells the clients. It can withhold a record, and it can place D2R's ordinary effects and
  missiles where it likes. It cannot make a client's own checks pass.
- A build of the game the plugins do not know turns all of them off, these checks included.

Code: `plugin/core-rules/cosmetics/presentation.h` (`Verify`, `Host`), `presentation_link.cpp` (companion pipe over `plugin/common/pipe_client.h`, guest,
host session, relays, account refresh), `presentation_glue.cpp` (this process's instances),
`plugin/core-rules/lan_identity.cpp` (binding to the slot, the host's own player), `chronicle.cpp` (`DrawLooks`,
`WakeShown`), `plugin/core-events/maps/entrance_look.cpp` (portals). Monocypher 4.0.2 checks the signatures.
`plugin/tests/presentation_flow_check.cpp` runs those parts over real local pipes against a simulated service with a
throwaway test key, a host that forges its relays included: simulated, not a game; the slot binding to game memory and
the drawing need an in-game LAN check.
