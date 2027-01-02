# Per-game state in core-rules (#2141)

Base: `next` at `0c9b42164`. Every variable in `plugin/core-rules`, and in the parts of `plugin/common` it includes, that can
change after the plugins are installed: who owns it, what its key is, when it is cleared, and what goes wrong with two games
in one process or when a game is made again. It is the full list behind the core-rules part of
[Process-global plugin state](../multiplayer/plugin-state-2141.md), which names the risks across all plugins.

**Static reading only.** No game was run, and two live games in one process are not supported today. So a risk below is not a
report of a bug that players see.

Paths are relative to `plugin/core-rules`, or to `plugin` when they start with `common/`.

## Result

- **No fault was found that a host, guest or solo player is sure to meet today.** Every per-game table is cleared, or checks
  its game again, when the local player leaves or is ready in the next game.
- One case is open: the guest tables are cleared when the host's own player is ready. A guest that registers before that loses
  its entry for the whole game. Whether a guest can be that fast is not known.
- **The clearing is what does not fit a hosted server.** It follows the events of the local player. With two games it clears
  too much. With no local player it clears nothing, and a few features never start.
- The risks fall into five groups, see [Risk groups](#risk-groups).
- Newer code already has a safe pattern: the value lives in the game's own counters, see
  [State kept in the game](#state-kept-in-the-game).

## What the events do

| Fact | Source |
| --- | --- |
| `GameJoined`, `GameLeft` and `LocalPlayerReady` are events of the local player, sent on the UI thread. The SDK has no event for a game that starts or ends on the server. | PluginSDK `lifecycle_events.h` |
| Recreate Game sends the old game's `GameLeft` after the new game has read the host's save. | `chat_commands.cpp:517` |
| The loader drops queued game-thread jobs when the session changes. It does not say so for UI jobs. | PluginSDK `threads.h` |
| On a host, no connection event names a guest that left. Tables ask for it when the next guest registers. | `common/peer_left.h:1` |
| Game ids are used again, so an id alone does not name a game. | `common/host_game.h:15` |

Not known: whether the loader sends any of the three events on a server with no local player. "No local player" below assumes
that it does not.

## Game and player state on the server

"Leave" is `GameLeft`, "ready" is `LocalPlayerReady`, "join" is `GameJoined`, all of the local player.

### Skills

| State | Holds | Key | Set and cleared | Two games | No local player, or the game made again |
| --- | --- | --- | --- | --- | --- |
| `g_makerSeeds` `skill/walls.cpp:50`, server half `skill/royal_fire_seeds.h:39` | Next seed of a caster's Firestorm flames | Unit id and type (`skill/walls.cpp:72`). **No game** | Set per flame `skill/royal_fire_seeds.h:18`. All cleared on leave `:34` | Casters with the same id share one sequence, and any leave restarts it for all. Each client counts only the casts it saw, so flames are drawn away from the ground that burns | Never cleared: a caster whose id was used before starts in the middle of the old sequence, its client at the start |
| `g_royalSeeds` `skill/royal_fire.cpp:49`, same type | Where LucionControl's next ring of Royal Fire starts | Unit id of the controller. **No game** | Set per cast `skill/royal_fire.cpp:68`. All cleared on leave | The order of the spots changes. Clients stay right, because the server sends each ring it made `skill/royal_fire.cpp:102` | As before: only the order of the spots |
| `g_monsterSeeds` `skill/walls.cpp:53` | One counter for the four monster walls | None, on purpose (comment above it) | Never cleared | None: no client follows it | None |
| `g_nests` `skill/monster_kits.cpp:93`, map `skill/torajan_nest.h:32` | How many monsters each Torajan nest made | Game pointer and unit id, no game id | Set `skill/monster_kits.cpp:110`. All cleared on leave `skill/torajan_nest.h:37`. A lower frame restarts a count `:16` | A leave in one game restarts the counts in all: a nest makes more than its cap | Entries stay. A later game at the same address and a higher frame takes over an old count, so a nest stops early |
| `g_avoidWindow` `skill/holy_sword_parry.cpp:69`, slots `common/parry_roll.h:99` | The frame until which a player's avoid roll is off (4 frames) | Game pointer, game id and unit id `skill/holy_sword_parry.cpp:102` | Set `skill/holy_sword_parry.cpp:110`. All cleared after a leave or join `common/parry_roll.h:60` | A leave or join in one game ends the window in all. 16 slots for all games: a full table overwrites one `common/parry_roll.h:86` | Not cleared, but harmless: an entry counts only within 4 frames of its own end `common/parry_roll.h:97` |
| `g_links` `skill/vengeance.cpp:193`, ring `skill/vengeance_links.h:56` | Vengeance's chain hits that wait for their delay | Game pointer, unit pointer and unit id `skill/vengeance_links.h:47` | Set `skill/vengeance.cpp:293`, taken `:235`. All cleared on leave and join, and on only after a join `skill/vengeance_links.h:28` | A leave turns the chain off in every game until the next join. A join drops the other games' waiting links | The chain never turns on |
| `g_blazeWatches` `skill/blaze_phasing.cpp:42` | Units in Blaze's state, looked at once per update | Game id, unit type and unit id; the value holds the game pointer and frame `skill/blaze_phasing.cpp:62` | Set `:98`, erased by its own job `:59` and pruned at each cast `:86` | Safe | Safe: a dropped watch counts as stale `common/phasing.h:42` |

### Guests

| State | Holds | Key | Set and cleared | Two games | No local player, or the game made again |
| --- | --- | --- | --- | --- | --- |
| `g_peers` `socket_rules.cpp:271` | Which network peer plays which unit | Unit id. **No game** | Set when a guest registers `:499`. All cleared on ready `:588`, guests that left when the next one registers `:445` | Of two guests with the same unit id only the first is listed `:485`. Lookups for the second find the first: see the users below | Guests that left stay until the next guest registers |
| `g_creditHost` `socket_rules.cpp:291`, list `alpha/challenge_credit.h:169` | Season Challenge credit that a guest has not confirmed | The guest's token, and one random id for the game | Token `socket_rules.cpp:315`, credit `:848`. All cleared, with a new id, on ready `:593` | Ready in one game drops the credit and the token of every game's guests. They get no more credit until they rejoin | No credit is given, because the mode is read from the local player `lan_progress.cpp:113`. Once that is solved: the game id stays 0 and the numbers start at 1 after a server restart, so a guest whose D2R kept running takes the first credits for repeats `alpha/challenge_credit.h:181` |
| `slots` `item/stack_split_network.cpp:34` | Per guest: session token, last Ctrl placement, one waiting job | Peer handle, never used twice. The player is looked up again in the job `:52` | Set on hello `:92`. All cleared on ready `:156`, and by a disconnect event that names nobody `:150` | Ready in one game ends the session of every guest. A guest says hello only while it has no token `:132`, so its Ctrl placements are refused from then on | `active` `:24` is set only on ready `:160`, so guests get no Ctrl placement at all |
| `g_pending`, `g_pendingCount` `socket_rules.cpp:174` | Stacks waiting to be split | Unit id and item id. **No game** | Set `:673`, taken `:619`, cleared on ready `:241` | The owner is found through `g_peers`. The job checks the item id only, so it could split the first guest's stack with the same item id. Nothing is lost | Safe: a lost job leaves the stack whole |

Users of `g_peers`:

| User | With the wrong guest |
| --- | --- |
| Cube leftovers `cube_stacks.cpp:321` | The transmute is refused, because the cube behind the handle must hold the presser's items `cube_stacks.cpp:295`. Item ids start again in each game, so equal ids in both cubes would pass |
| Demonic Cube reroll `cube_rules.cpp:408` | Refused: both item ids and quantities must match `cube_rules.cpp:427` |
| Challenge credit `lan_progress.cpp:134`, `:193` | A guest in another game gets the credit |
| Lucion's Nova, Punish and Royal Fire `socket_rules.cpp:778` | Sent to the guests of every game, and drawn where a unit of that id and class exists `skill/lucion_client.cpp:136`. With no local player nothing is sent, so no guest sees them `socket_rules.cpp:773` |

### Cube jobs

One press waits at a time, for the whole process. Nothing is used up before the job runs.

| State | Holds | Key | Set and cleared | Two games | No local player, or the game made again |
| --- | --- | --- | --- | --- | --- |
| `g_request`, `g_gate` `cube_stacks.cpp:216` | A transmute that leaves part of a stack | Game id and player id | Set `:483`, done `:339`, cancelled on ready and leave `:235` | A press in another game is refused while one waits. A ready or leave cancels the waiting press of any game | The press works for guests. Nothing cancels it, but the loader drops the job with its session: if it does so without an event, the gate stays shut |
| `g_press`, `g_gate` `cube_rules.cpp:371` | A Demonic Cube reroll | Game id and player id | Set `:475`, done `:458`, cancelled `:380` | As above | As above |
| `g_inJob`, `g_jobPlayer`, `g_pending`, `g_pendingCount` `cube_stacks.cpp:219` | The leftovers of the job that runs now | None | Set and cleared inside one job `:328` | Safe while all games share one game thread | Safe |

### Play time, chat and Season Challenges

These work on one game: the first live one that `FindHostGame` finds. `lastId` (`common/host_game.h:27`) keeps it on that game
until the game ends.

| State | Holds | Key | Set and cleared | Two games | No local player, or the game made again |
| --- | --- | --- | --- | --- | --- |
| `g_local` `character_time.cpp:72`, `g_ready` `:84`, `g_sampleQueued` `:85`, `g_readyUnit` `:89` | The local player's game, unit, character and session | Game pointer and unit id | Set when the save is read `:568` and on ready `:458`. Cleared on leave `:431` | One game only | Not set: no play time, statistics or challenge facts are kept |
| `g_actors` `character_time.cpp:79`, `g_finalTime` `:80` | Play time not yet written, per player | A random session id and the character | Set `:237`. Written and cleared on leave `:410` | Only the sampled game `:158` is counted. 16 slots for all games | No sample runs |
| `g_arenas` `lan_progress.cpp:140` | Who was seen in each Uber arena since its last clear | Arena. **No game** | Set `:170`. One arena cleared by a clear `alpha/uber_clears.h:82`, all on leave `lan_progress.cpp:198` | Only the first game is looked at today. Once all are, players of two games count as one group and no solo clear is given | No sample runs, so only the players at the last kill are seen, and no clear is credited `lan_progress.cpp:190`. Once samples run there, nothing clears an unfinished fight |
| `g_pending` `chat_commands.cpp:93`, `g_completed` `:94`, `g_statRequests` `:89`, `g_statReplies` `:90`, their counts, `g_generation` `:97` | Chat commands on their way, and their answers | Answers: generation, game key, game id, unit id, client id. Commands: unit id, client id and ticket, **no game** `:60` | All cleared on ready, leave and Recreate Game `:514`, `:701` | Commands are looked up in the first game `:272`. Another game's guests get no answer. Any ready or leave drops all | Commands are refused, because there is no local unit `:543` |
| `g_localUnit` `chat_commands.cpp:98`, `g_localGame`, `g_recreating`, `g_localPlayer`, `g_localIdentity` `:102` | The local player, for `/set-home` and Recreate Game | Game and unit pointers, compared only `:400` | Set when the save is read `:705`. Cleared on leave `:523`; the late leave of Recreate Game is skipped `:521` | One local player, so safe | Not set |

### LAN identity

Used only when the LAN host file is there (`lan_identity.cpp:622`).

| State | Holds | Key | Set and cleared | Two games | No local player, or the game made again |
| --- | --- | --- | --- | --- | --- |
| `g_game` `lan_identity.cpp:96`, `g_progressHost`, `g_progressHostIdentity`, `g_hostName`, `g_hostUnit`, `g_progressSession`, `g_hadGuest` `:102` | The one hosted game and its host | None: there is one | Set when client 0 has joined `:748`, `:785`. Cleared when client 0 starts a game `:724` and on leave `:691` | Guests of any other game are refused `:728` | Never set: every guest is refused |
| `g_admissions` `lan_identity.cpp:94`, `g_requests` `:95` | Guests let in, and commands waiting for a guest's first step | Ticket, client id, unit pointer and id, peer. No game, but all belong to `g_game` | Set `:197`, `:960`. Cleared one by one `:161`, all with the game `:701` | As `g_game`. 32 and 16 slots for all games | As `g_game` |
| `g_provider` `lan_identity.cpp:104`, `g_providerAmbiguous` `:105`, `g_epoch` `:103` | The network side of that game | None | Set `:333`. Cleared with the game `:699` | A second network provider turns admission off for all `:334` | As `g_game` |
| `g_session` `cosmetics/presentation_glue.cpp:20`, `g_opening` `:21`, `g_hosting` `:24` | The game's token and the account looks it accepted | One game, by epoch `cosmetics/presentation_link.h:156` | Set with `g_game` `lan_identity.cpp:751`. Cleared with it `:690`, `:704` | One game only | Never opened |
| `sentGeneration` `socket_rules.cpp:376` | The last token change that was sent to the guests | The session's change count, which never goes back `cosmetics/presentation_link.h:170` | Set per change `socket_rules.cpp:382` | One game only | Safe |

## The local player's own state

It follows the one local player and needs no game in its key. A server with no local player does not use it.

| State | Holds | Cleared |
| --- | --- | --- |
| `g_localPlayer` `socket_rules.cpp:181`, `g_localId` `:184` | The local player's handle and unit id | Replaced on ready `:234`. The SDK refuses an old handle |
| `g_local` `cube_rules.cpp:373`, `g_localPlayer` `cube_stacks.cpp:224` | The same handle for the cube jobs | On leave, replaced on ready |
| `g_replica`, `g_replicaMode`, `g_replicaCreated` `character_time.cpp:86`, `g_replicaName`, `g_replicaNonce`, `g_replicaBinding` `:92` | A guest's own character, as the host confirmed it | On leave `:424` |
| `next` `character_time.cpp:345` | When a guest asks for that again | Never: a wait of 5 seconds at most |
| `g_choices` `character_time.cpp:73`, `g_cosmeticRevision`, `g_nextCosmeticRead`, `g_displayRetries`, `g_sentPortal` `:77`, `g_rightsSeen` `:78` | The cosmetic choices that were read and sent | On leave `:418`, except the two change counts |
| `g_casts` `socket_rules.cpp:190`, `g_nextTicket` `:191` | Lucion's rings waiting for the UI thread | On ready `:237` |
| `suspended` `item/stack_split.cpp:30`, `warned` `:31` | Ctrl placement is off, because a count could not be checked | Never: off until the game is restarted. A guest's own stop ends with its session `item/stack_split_guest.h:43` |
| `g_hint` `player_persistence.cpp:56` | "In a game" or "left", for the launcher | Replaced on ready and leave |

## Client and UI only

| State | Holds | Cleared |
| --- | --- | --- |
| Client half of `g_makerSeeds` and `g_royalSeeds` `skill/royal_fire_seeds.h:39` | A client's own count of a caster's flames. Royal Fire no longer uses it | On leave |
| `g_dashes` `skill/lucion_client.cpp:71` | Lucion's dashes in progress, by unit pointer | At the first dash after a leave `skill/lucion_dash.h:26` |
| `g_throwers` `missile/return_missiles.cpp:83` | Who threw a returning weapon, by missile id | Each entry when it is done `:168`, lost ones at the next throw `:121` |
| `session` `item/guest_eth.cpp:11` | Whether a guest's ethereal count is refreshed | On leave and ready `:33` |
| `g_creditGuest` `socket_rules.cpp:292`, `g_acks` `:293`, `token` `:303` | Credits this guest took, answers to send, its name to hosts | The answers on ready `:594`. The rest stays on purpose, so that a rejoin counts nothing twice |
| `g_connected` `socket_rules.cpp:532`, `g_connectTries` `:273` | The guest's connection to the host | On ready `:596` |
| `clientToken`, `serial` `item/stack_split_network.cpp:22`, `attempts` `:23`, `active` `:24` | A guest's Ctrl placement session | On ready `:158`. `serial` only grows |
| `g_guest` `cosmetics/presentation_glue.cpp:19`, `g_relays` `:22` | This player's own look to show, and the looks of others | At the end of a game `:80`, `:102` |
| `g_rows` `cosmetics/chat_rows.cpp:17` | Chat lines with a badge | On ready and leave, by a new session number `cosmetics/chat_rows.h:68` |
| `g_backlight`, `g_portal`, `g_footsteps` `cosmetics/chronicle.cpp:63`, `g_bound` `:64` | Chronicle rewards to keep in step | When the character changes `:239` |
| `g_prints` `cosmetics/chronicle.cpp:65`, `trails` `:167`, `after` `:168` | Footprints drawn | By time, and when a player is out of sight |
| `cosmetics/tab.cpp:99` to `:141`, `g_art` `:306`, `refused` `:655` | The Cosmetics page | Drawn again when it opens |
| `alpha/season_challenges.cpp:68` to `:84`, `:320` to `:341`, `opening` `:491` | The Season Challenges panel | Follows the facts file, not a game |

## The whole process

| State | Holds |
| --- | --- |
| `g_writes` `player_persistence.cpp:42`, `g_progress` `:45`, `g_groupSize` `:47` and their indexes | Rows waiting for the database. Each row carries its own character and session |
| `g_earned` `player_persistence.cpp:59`, `g_held`, `g_base`, `g_session` `:64`, `g_factsVersion` `:65` | This profile's Season Challenge facts, by mode |
| `g_statRows` `item/strikes.cpp:166`, `g_typeRows` `item_prices.cpp:185` and `socket_rules.cpp:101`, `g_lightRow` `merc_rules.cpp:119`, `g_impClass` `missile/infernal_descent.cpp:47` | Table rows, looked up once |
| `g_imbueSeed` `loot_rules.cpp:528` | The random numbers for the Armageddon imbue. Any game moves them on |
| `g_cap` `stash_stacks.cpp:106` | How many of one thing a stash tab takes. Goes down when D2RCore refuses an add, and stays down until a restart, for every game |
| `snapshot` `common/account_appearance.h:45`, `Revision` `:37`, `g_companion` `cosmetics/presentation_glue.cpp:18`, `g_account` `:23` | The account that is signed in |
| `g_dpsLease` `item/crushing_blow.cpp:23`, `g_dpsMisses` `:24` | The connection to the damage meter |

Also process-wide, and not listed one by one: signature entries, original functions, service pointers and channel handles,
locks, worker threads and their stop flags, ticket numbers that only grow, file paths, install flags and reports, the rule registries, property ids and
placements, switches set once at install, and the counters and "logged once" flags for `core-rules status` and the log.

## One call only

These `thread_local` values belong to one D2R call on one thread, and are set again or put back before the next, so no game
sees another's: `cosmetics/chat_rows.cpp`,
`item/crushing_blow.cpp`, `item/dye_tint.cpp`, `missile/infernal_descent.cpp`, `shrine_rules.cpp`, and in `skill/`
`blade_sentinel.cpp`, `charge_up.cpp`, `corpse_blast.cpp`, `decoy.cpp`, `holy_sword_parry.cpp`, `kick_base.cpp`, `leech.cpp`,
`level_xp.cpp`, `melee_splash.cpp`, `raven.cpp`, `sacrifice_missile.cpp`, `slow_prime_evil.cpp` and `spin_splash.cpp`.

One stays longer: `t_lifeUnit` and `t_lifeBefore` (`skill/sacrifice.cpp:106`) keep the last unit that lost life on that thread
until the next loss or kill. The pointer is only compared `skill/sacrifice.cpp:228`.

## State kept in the game

These rules keep their value in the game's own counters, so each game has its own and a new game starts at zero:

| State | Key |
| --- | --- |
| Infernal Descent's imps `missile/infernal_descent.cpp:50` | A tag and the imp's unit id |
| Blade delay per player `missile/fragments.cpp:196` | A tag and the player's unit id |
| Lucion's fight `skill/lucion_kit.cpp:54`, the Rathma pair `common/rathma_pair.h:18` | A tag |
| Bosses credited once `lan_progress.cpp:57`, `:89`, `:92`, `:177` | A tag |

## Jobs

| Job | Carries | Another game |
| --- | --- | --- |
| Ethereal count `item/equip.cpp:155`, Blaze `skill/blaze_phasing.cpp:64`, Infernal Descent `missile/infernal_descent.cpp:82` | Game id, unit type and unit id | Looked up again when the job runs. Safe |
| Tooltip values to the client `item/strikes.cpp:292` | Unit id, stat and value. **No game** | With two games the local client shows a value of the other game's player with the same id, until the next change |
| Chat line to the host `socket_rules.cpp:825` | The text | Goes to the host of the game this client is in |

## Risk groups

| Group | State | Effect | Smallest fix |
| --- | --- | --- | --- |
| 1. Skill state cleared by the local player | `g_makerSeeds`, `g_nests`, `g_avoidWindow`, `g_links` | Vengeance stops chaining, Firestorm is drawn in the wrong place, a nest passes its cap | Keep the first three in the game's counters. Give a Vengeance link its end frame and drop the on/off switch |
| 2. Guests known by unit id alone | `g_peers`, `g_creditHost`, `slots`, `g_pending`, `g_localId` | Credit goes to another game's guest. Guests lose features when someone else's game starts | Key by game and unit id. Clear one guest, not all |
| 3. Only the first live game is served | `lastId`, `g_local`, `g_actors`, `g_arenas`, the chat queues | No kill credit, play time or chat answers in other games | Take the game from the event or the request. Loop over the live games where there is none |
| 4. One cube job per process | `g_request`, `g_press`, both gates | Presses in another game are refused or cancelled | One slot per player instead of one in all |
| 5. LAN identity knows one game | `g_game` and everything cleared with it | Guests of a second game, or of a server with no local player, are refused | One record per game |

Groups 1 and 4 need nothing from the loader. Group 2 needs the game of a network peer, which the SDK does not give today.

## Since the first list

[plugin-state-2141.md](../multiplayer/plugin-state-2141.md) was written at `b3c4fa6f`. Since then:

- Its finding 1a (a leftover stack made for a player in another game) is mostly closed: the cube behind the handle is checked
  now (`cube_stacks.cpp:295`).
- Royal Fire is sent by the server (#4005), so its shared sequence can no longer draw a ring in the wrong place.
- Firestorm got a sequence of its own (#4004), with the risk that Royal Fire had.

## How the list was made

A script listed every variable outside a function, every `static` and every `thread_local` in both folders. That list was
checked, file by file, against the writable data symbols in the built object files of `core-rules.dll`. The only names it had
missed were registrations, "logged once" flags, and `lastId` and `next`, which are in the tables above. Each variable that
holds a game, a player, a unit, an item or a guest was then read where it is set, used and cleared.

Not covered:

- Two games were never run side by side.
- It is not known whether D2R runs all its games on one thread.
- The Cosmetics page and the Season Challenges panel were only looked through for state that outlives a game.
- The toolkit's own library has variables too. They are not listed.
