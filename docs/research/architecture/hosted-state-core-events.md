# Per-game state in core-events, core-ui and the other plugins (#2141)

Base: `next` at `0c9b42164`. Line numbers are of that commit. This continues the first list in
[plugin-state-2141.md](../multiplayer/plugin-state-2141.md) and the [native hook audit](../multiplayer/native-hooks-2143.md).
It covers `plugin/core-events`, `core-ui`, `buffhud`, `settings-host`, `placements` and the parts of `plugin/common` they
include. `plugin/core-rules` is not covered, except for two entries #2141 names.

**Static reading only.** Two games in one process have not been run. A script listed every namespace, class and function
static that is not `const`; each game or player entry was then read where it is written, read and cleared.

## What D2R does with a game

Read in the 95032 image. These four facts decide what a key has to hold.

| Fact | Where | Consequence |
| --- | --- | --- |
| Game ids come from a counter that takes the next free one of 1024 slots. It goes back to 1 when `0x4049a0` runs, on the server part's shutdown path (`0xb85a0`) | `0x404d9c`-`0x404e0f` | An id can come back. When `0xb85a0` runs in local play was not settled |
| The key that `GameKey(id)` returns is the id itself | `0x40554e` writes it | `GameById(GameKey(id))` and a saved `gameKey` do **not** tell a game made again from the old one |
| A new game's whole block is cleared. D2R's per-game counters (`GameCounter`, game `+0x1aac8`) are in it | `0x404eee`-`0x404f02` | A value kept in the counters starts at zero in every game and needs no cleanup |
| One loop updates every game in turn. A game with no clients is closed after 300000 ms, or at once if game `+0x1a5d8` is set | `0x406400`, `0x406e40`, close `0x4057c0` | A hosted game runs on after its last player leaves. Two games' thinks alternate |

SDK facts (pinned toolkit): gameplay events (`GameJoined`, `GameLeft`, `LocalPlayerReady`) describe the local player and run on
the UI thread. A session change discards queued game work. A dedicated host has no local player. Whether it sends any of these
events was not settled; below, "no local player" assumes it does not.

## Entries #2141 names

| Entry | Holds | Key | Cleared | Left to do |
| --- | --- | --- | --- | --- |
| Torajan nests (#3318), `core-rules/skill/torajan_nest.h:32` | Spawns per nest | Game address and unit id | Any `GameLeft` (`:37`), or a lower frame (`:16`) | No local player: never cleared, and a new game at the same address with a later frame inherits the count. With one: every game's counts go at once |
| Dark Wanderer reward (#3314), `core-events/maps/wanderer_boss.h:12` | Up to three boss unit ids | The game's own counters | With the game, and on the claim | None. The reward is safe; his queue and walk are not (below) |
| Lucion's dash (#3320), `core-rules/skill/lucion_client.cpp:71` | Armed dashes | Client unit address | `GameLeft`, before the next frame | None. Client only |

## Server state kept in the game's own counters

Safe with two games, and a new game starts clean. No change needed.

| What | Keys | Where |
| --- | --- | --- |
| Map event, spawns, rooms, room total, map tier, used map | `MEVT`, `MEVN`, `MR`+level, `MT`+level, `MTIR`, `MQAL` | `map_events.cpp:67-77,503`, `maps/used_map.h:20` |
| Invaders spawned and portals closed | `INVC`, `INVF` | `maps/invaders.cpp:64-65` |
| Wanderer bosses | `DWB0`-`DWB2` | `maps/wanderer_boss.h:13` |
| Open map: level, tier, owner, routed stats | `NMLV`, `NMTR`, `NMOW`, `NM`+list | `maps/native_map.h:53-55`, `maps/native_stats.cpp:55` |
| Dungeon bosses and barriers, Void and Zhar steps and links | `ND`+level, `NMVS`, `NMb`, `NMZP`, `NMZR`, `NMa` | `maps/native_dungeon.cpp:27`, `maps/native_unique.cpp:109-110`, `maps/native_unique.h:107`, `maps/native_zhar.cpp:64-67` |
| Horazon's portal, map openings | `HRZN`, `MAPS` | `horazon.cpp:43`, `open_gate.h:11` |
| Uber tier, entries, stages, exit, saved resists, idle window | `UBRT`, `UBRE`, `UBRS`, `UBRG`, `UBR0`-`UBR1`, `UBRL`, `UBRX`, `UBRY`, `UBL*`, `UBD*`, `UBTP`, `UBTB`, `UBIW` | `uber_entry.cpp:42-43`, `lucion.h:17`, `lucion_ai.cpp:38-44`, `rathma.cpp:359-361`, `rathma_ai.cpp:53-60`, `dclone_ai.cpp:50-53`, `uber_tristram.cpp:34`, `map_open.cpp:57`, `ai_hooks.cpp:65` |

AI state in the monster's own control block (Wanderer, guardian, Warlord, Treasure Fallen's movement) is as safe.

## Server state in plugin variables: core-events

"Game in key" says whether two games with the same unit ids stay apart.

| Entry | Holds | Game in key | Set up and cleared | Two games at once | Last player gone, game made again |
| --- | --- | --- | --- | --- | --- |
| `treasure_fallen.cpp:54-58` `g_counts`, `g_game`, `g_gameId`, `g_frame` | Drops a Treasure Fallen made while hit | Id, but one game's at a time | Think; cleared when game address, id or frame order changes (`:101`) | Each think of one game clears the other's counts. A hurt Fallen then drops at every think, without limit, and nine more on death | Same address and id with a later frame: the old count stays and fewer items drop. Fixed in its own pull request |
| `maps/wanderer.cpp:128` `g_pending` | The Wanderer's boss, due 85 frames after he leaves | Id | Leave; freed when it runs or its game is gone (`:286`) | Eight slots for all games; a ninth Wanderer leaves without a boss (`:291`) | A discarded job keeps its slot for as long as a game with that id exists |
| `maps/wanderer.cpp:129` `g_spots` | Where he walks to | **No**, unit id only | First think; never cleared, overwritten | Two Wanderers with the same unit id share one: the first walks to the second's spot and leaves after three tries | None: his first think sets it |
| `maps/invaders.cpp:152` `g_heldItems` | Item ids an invader holds until he dies | Id and unit | Spawn (`:468`); death (`:482`), any `GameLeft` (`:160`) | One `GameLeft` forgets every game's gear: the invader rolls new gear at death, not what he wears, and nothing if the event is over | No local player: entries stay. A new invader overwrites his own, so no wrong item was found |
| `map_events.cpp:649` `g_stackUse` | One use of a map stack, for the next update | Id, address, session, units | Use; taken by the job (`:658`) | One slot: a second use in the same update is refused and costs no map | Needs a session: without a local player no stack can be used (`:682`) |
| `maps/event_players.cpp:23` `g_session` | The local player and up to eight guests | **No** | `LocalPlayerReady`; `GameLeft` | One list of eight for all games | No local player: `Join` returns at once (`event_players.h:27`), so the altar, map stacks and portal looks have no guests |
| `altar_panel.cpp:93,314` `g_jobs`, `g_grants` | Altar requests and tickets | Id, and `gameKey`, which is the id | Use; `GameLeft` for the jobs. Tickets are checked against the session | A guest is matched to the altar's user by item unit ids (`:282`), which repeat across games | No local player: `OpenAltarPanel` returns (`:742`) |
| `maps/entrance_look.cpp:60-61` `g_looks`, `g_game` | Portal looks by map level | One game's at a time | Opening; `GameLeft` or another game's opening (`:444`) | The other game's looks are lost, and every guest gets the last opener's | No local player: kept until the next opening, and sent only when a guest joins |
| `maps/native_map_sync.cpp:23` `g_host` | The open map's rolls, for guests | **No**, asked by level only (`:50`) | Map use; `GameJoined`, `GameLeft` | Guests read the other game's map properties, or none | No local player: kept until the next map |
| `maps/native_map_sync.cpp:30` `g_limits` | Poll limit per guest | Peer | 500 ms | Eight polls in any half second for all games | None |
| `ai_hooks.cpp:69` `g_alone` | Bosses left alone, by address | **No** | Room release (`uber_entry.cpp:218`); the boss's think | Addresses differ, so none | A boss that never thinks again leaves his mark. A later boss at that address may idle for 15 ticks |

Test commands only, one request for the process: `g_lifePercent`, `g_lifeClass`, `g_lifeAt` (`ai_hooks.cpp:19-23`),
`g_forceNext` (`map_events.cpp:465`), `g_forcedSet` (`maps/invaders.cpp:86`), `g_pending` (`test_item.cpp:36`),
`FirstGame()` (`test_kill.cpp:25`).

Set and read inside one call on one thread, so no game sees another's: `g_forceUnique`, `g_forceExact`, `t_mapGheedBuy`
(`maps/gheed_store.cpp:148,149,345`), `g_pendingGrant` (`maps/ormus_ring.cpp:47`), `g_copying` (`rathma_life.cpp:39`).

## Server state in plugin variables: core-ui and Buff HUD

These parts take "the game" from `FindHostGame()` (`common/host_game.h:26`), the first live one. Its `lastId` is only a hint:
the game is looked up again each time.

| Entry | Holds | Game in key | Set up and cleared | Two games at once | No local player |
| --- | --- | --- | --- | --- | --- |
| `monsters_remaining.cpp:72` `g_regions` | The monster regions of the game that spawned last | **No** | Every spawn (`:98`); `GameJoined`, `GameLeft` | The count is another game's. The room count and the player check use the first game (`:146,205`), so guests of other games get no row | Not cleared: points into a closed game until the next spawn. The read is inside `__try` |
| `monsters_remaining.cpp:198` `g_host` | One read per guest | Peer | Poll; `GameLeft`, disconnect | Eight slots, each held while its guest polls (`monsters_remaining/sync.h:78,91`): a ninth guest gets no row | Works for the first game |
| `inventory_lock.cpp:270,274,322` `g_pending`, `g_guests`, `g_takes` | Guest padlocks and stack takes | Peer and player handle | Guest message; a new session (`:651`) | Eight guests for all games. Commands from a game that is not the first pass unchecked (`:910`) | Works for the first game |
| `binds/stock_channel.inl:15` `pending` | Guest stack tab takes | Peer and session | Guest message; `GameLeft`, disconnect | As above (`:151`) | Off: `HostMessage` needs a session (`:90`) |
| `binds/transfer.cpp:36` `peers` | Guest moves to the Cube and stash | Peer | Guest hello; `GameLeft`, `LocalPlayerReady`, disconnect | Eight guests for all games | Off: `active` is set only by `LocalPlayerReady` (`:89,173`) |
| `stash_affinity_parts/shared.h:104` `g_peers` | Guest stash tabs and bags | Peer | Tab message; `LocalPlayerReady`, disconnect | Sixteen guests for all games | Off: the watch starts on `LocalPlayerReady` and stops without a local player (`watch.cpp:241,384`) |
| `stash_affinity_parts/shared.h:57-58,115-116` `g_noted`, `g_kept`, `g_seen`, `g_shown` | The host player's own bag | Session | Watch; a new session (`watch.cpp:233`) | Local player only | Not used |
| `stash_affinity_parts/shared.h:128` `g_handTaken` | The stack the host took by hand last | **No**, unit id | Take (`stash_affinity.cpp:133`); the next pass (`routing.cpp:157`) | Local player only | Kept if the game ends in the update between the two. A quick move of a stack with that id in the next game then goes to the cursor once |
| `hotkeys.cpp:191-192`, `pad_binds.cpp:55-57,240,251`, `stack_split.cpp:98-105` | The local player's queued job | Ticket or flag | Press; `GameLeft` or `LocalPlayerReady` | Local player only | Not used |
| `buffhud/.../blood_aura.cpp:87-88` `HostRevision`, `HostEntries` | Guests who want their buffs | Peer | Guest message; `GameLeft` | Reads the first game's players (`:244`) and matches by item unit ids (`:221`) | Off with `-d2rds` (`:679`) |
| `buffhud/.../buff_tracker.cpp:99-101` `AuthoritativeGame`, `AuthoritativePlayer`, `LocalPlayerUnitId` | The local player's server unit | Unit id only | `GameJoined`; `GameLeft` | Takes the first game with a player of that id (`:712`), so the HUD can show someone else's buffs | Not used |

`g_pass` (`stash_affinity_parts/shared.h:72`) and the function statics `rooms`, `carried`, `stacks`, `gameListed`, `sa` and `sb` are scratch space,
filled again on each use on the game thread.

## Client or interface only

One client per process, so two games do not meet here.

- core-events: pad focus and panel state (`altar_panel.cpp:68-74,112-116,509-513`), `g_shown`, `g_lates`, `g_refreshAfter`
  (`maps/entrance_look.cpp:108,121,122`), `g_guest`, `g_revision`, `g_nextPoll` (`maps/native_map_sync.cpp:24,25`), the map panel
  (`maps/native_map_panel.cpp:63-67`), map darkness (`level_fx.cpp:129-131`), `g_attempts` (`maps/event_players.cpp:24`).
- core-ui: `stash_tabs.cpp`, `whisper/whisper.cpp`, `legacy_cel_cache.cpp`, `corruption_marks.cpp`, `descdam_lines.cpp`,
  `item_quantity.cpp`, `level_automap.cpp`, `menu_names.cpp`, `legacy_point_buttons.cpp`, and the guest side of the files above.
- Buff HUD: `buff_hud.cpp`, `hud_input.cpp`, `icon_frame_backend.cpp`, `skill_icon_resolver.cpp`, the display bus.
- `settings-host`: the rows other plugins add and the player's own choices. Nothing per game.

## Process-wide

Set at install or table load, or only counted: engine addresses and hook originals, SDK services, signature entries,
`placements` (`common/placements.h:51`), property ids (`common/property_ids.h:68`), the image gate, `LogOnce` marks, random
seeds per thread, and the `g_…` totals the status commands print.

One needs care: `maps/native_unique.cpp:122-126` reads the base and row lists of random uniques from the Reign of the Warlock
tables only (`:427`). The SDK says a dedicated server may host other versions beside it. The row numbers would then be wrong
for those games.

## Risks, smallest fix first

1. **Treasure Fallen's count.** Keep it in the game's counters, as the Wanderer's bosses are. Done in its own pull request.
2. **Monsters Remaining.** Read the region table from the asking player's game, not from the last spawn.
3. **Wanderer and invaders.** Give the spot the game id or keep it in his AI control; free a pending slot by frame; drop held
   items by game id.
4. **Map properties and portal looks.** One record per game, answered from the asking guest's game.
5. **Guest features that need a local player.** Start them without `LocalPlayerReady`, and find the guest's game first. The
   altar and the map stacks match a guest to a player by item unit ids. With guests of two games in one list this can pick
   the wrong player, so the game has to be part of that match before the lists are opened to more games.

## Not settled

- Which local events, if any, a dedicated host sends, and when it discards queued game work.
- Whether the interface services exist there. The padlock part refuses to install without them (`inventory_lock.cpp:1022`).
- Whether D2R runs its server shutdown between two local games, and so restarts the ids at 1.
- `loot-filter.dll` and `death-recap.dll` are shipped without source here and were not read.
- Isolation is not proven. That needs two games in one process, as #2141 says.
