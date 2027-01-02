# Process-global plugin state (#2141)

Base: `next` at `b3c4fa6f`. This extends the [native hook audit](native-hooks-2143.md) from hooks to the variables behind
them, for the case of several live games in one process.

**Static reading only.** No build and no game run. The findings below need two live games in one process, which is not
supported today, so none is reported as a current player bug.
Finding 3 was the exception: a refused second map could also trigger it in a single game (#3691). It is fixed (#3692).

Every entry of core-events, core-ui and the other plugins, with its key and cleanup, is in
[hosted-state-core-events.md](../architecture/hosted-state-core-events.md).

They rest on two facts stated in the code: game ids are reused and unit ids restart in each game
(`core-events/treasure_fallen.cpp`, above `ClearCounts`), and `FindHostGame` expects one authoritative game per process
(`common/host_game.h:24`).

## Summary

Two shared helpers cause most of the risk. Fix them first.

1. **Player lookup by unit id alone.** `PeerOf(unitId)` has no game in its key.
2. **`FindHostGame()` returns the first live game it finds.** Callers then treat it as the only game.

## New findings

Not named in the #2143 audit.

| # | State | What goes wrong with two games | Effect |
| --- | --- | --- | --- |
| 1 | `g_peers`, `PeerOf` (`core-rules/socket_rules.cpp:270,275`) | Two guests can have the same unit id. The first claim wins (`:456`), so the second guest is never listed and lookups for them return the first guest. | See 1a to 1c |
| 1a | Cube leftovers (`core-rules/cube_stacks.cpp:287,481`) | The recipe runs on the right player, but the leftover stack is created for the player handle found by unit id. | **Item loss:** one player loses the rest of a stack and a player in another game receives it |
| 1b | Challenge credit (`core-rules/lan_progress.cpp:134`, `socket_rules.cpp:823`) | Credit is sent to the peer found by unit id. | Credit can go to a guest in another game |
| 1c | Stack split, reroll (`socket_rules.cpp:603`, `core-rules/cube_rules.cpp:408`) | Both compare item ids before changing anything, so a wrong handle normally fails the check. | The action is refused |
| 2 | `FindHostGame` (`common/host_game.h:26`) | Only the first game is served by play time and cosmetics (`core-rules/character_time.cpp:145`), chat commands (`core-rules/chat_commands.cpp:270`), kill progress (`core-rules/lan_progress.cpp:213`) and the LAN buff scan (`buffhud/src/systems/blood_aura/blood_aura.cpp:244`). | Other games get no kill credit, play time or chat replies |
| 3 | `g_usedQuality`, `g_usedForced` (`core-events/map_events.cpp:499,549,704`) | Written when a map is used and read when the next native map builds its first room, in any game. | A map's event roll uses another game's map quality or forced event. Fixed by #3692 (`core-events/maps/used_map.h`) |
| 4 | `g_regions` (`core-ui/monsters_remaining.cpp:72,98,166`) | Holds the region table of whichever game spawned a monster last. The area check uses `FindHostGame` (`:202`). | Wrong monsters-remaining count. The pointer can also outlive its game; the read is inside `__try` |
| 5 | `g_host` (`core-events/maps/native_map_sync.cpp:23,143`) | One map snapshot per process, matched to a request by level only (`:50`). | Guests see another game's map properties |
| 6 | `g_looks`, `g_game` (`core-events/maps/entrance_look.cpp:444`) | Opening a portal in one game clears the other game's records, and the result is pushed to every peer. | Wrong or missing portal looks |
| 7 | `g_arenas` (`core-rules/lan_progress.cpp:140`) | Keyed by arena only and cleared whenever any game is left. | Once finding 2 is fixed, a solo Uber clear can be lost to a player in another game |
| 8 | `g_game` (`core-rules/lan_identity.cpp:707,726`) | Set only when a local host player (client id 0) joins. Any other game is refused, and `SaveRead` returns the missing-save error (`core-rules/set_home.cpp`). | With LAN identity required, guests cannot join a second game, or any game on a server with no local player |
| 9 | Guest command filter (`core-ui/inventory_lock.cpp:887,888`) | Looks up the sender in the game from `FindHostGame`. A guest of another game is not found, so the command passes straight to D2R. | Inventory lock is not enforced, and the oversized-stack handling (`:827`) does not run, for guests of other games |
| 10 | Stash watch (`core-ui/stash_affinity_parts/watch.cpp:239`) | Stops before serving any guest when there is no local player. | Guest stash routing does not run on a server with no local player |
| 11 | `g_alone` (`core-events/ai_hooks.cpp:69`) | Boss marks are bare unit pointers with no game or unit id, and are never cleared when a game ends. | Low: a later boss at the same address could idle for 15 ticks once |

## Already known, still present

From the #2143 audit or the comments on #2141.

| State | Remaining risk |
| --- | --- |
| Royal Fire seeds (`skill/royal_fire_seeds.h`) | Keyed by controller id only. Cleared for every game on any leave. |
| Torajan nests (`skill/torajan_nest.h`) | Keyed by game and unit, but any leave clears every game's counts, so a nest can pass its cap. |
| Vengeance links (`skill/vengeance_links.h`) | One game leaving turns links off for all games until the next join event. |
| Holy Sword window (`common/parry_roll.h`) | Keyed correctly. Any leave clears all windows, and 16 slots are shared by all games. |
| Invader held items (`core-events/maps/invaders.cpp:160`) | Keyed correctly. Any leave clears every game's held loot. |
| Treasure Fallen counts (`core-events/treasure_fallen.cpp:101`) | Two games thinking in turn clear each other's counts, so the drop limit can be exceeded. |
| Wanderer spots and queue (`core-events/maps/wanderer.cpp:128,129`) | Spots are keyed by unit id only. Eight queue slots are shared by all games. |
| Guest tables (`core-events/maps/event_players.cpp`, `core-ui/binds/transfer.cpp`, `core-ui/inventory_lock.cpp`) | One local session each. Any leave forgets every guest, so altar, stacked map and transfer requests from other games are refused. Ownership is checked again before items move, so no wrong-player path was found here. |
| Cube reroll and leftover gates (`cube_rules.cpp:371`, `cube_stacks.cpp`) | One job at a time for the whole process. A press in a second game is refused, and any leave cancels the job. |

## State that is safe as it is

| Kind | Examples |
| --- | --- |
| Fixed after install | Engine addresses, hook originals, SDK services, data table rows, property ids |
| Counters for status output | `g_spawned`, `g_drops`, `g_thinks` and similar |
| One call only (`thread_local`) | `t_chargeHit`, `t_cast`, `g_pendingGrant` |
| Stored in the game's own counters | Infernal Descent timers, uber entry counts, the idle window length |
| Keyed by game and unit, checked on use | Blaze phasing watches, ethereal recount, dead portal removal |
| Client or UI only | Panels, hotkeys, stash tabs, whispers, the local player's Buff HUD, Lucion client dashes, map darkness |

## Suggested order

1. Key the peer table by game id and unit id, and pass the game to `RemotePlayerHandle`, `RemotePlayerNamed` and
   `CreditRemotePlayer`. Covers 1a to 1c.
2. Pass the game or its id to `FindHostGame` callers that already have one, such as the monster death event. Loop over live
   games where there is none, such as the play time sample. Covers 2, 9 and part of 4.
3. Move the used map's quality and forced event into the game's own counters, as the map tier (`MTIR`) already is. Covers 3: done by #3692.
4. Replace "clear everything on leave" with clearing one game's entries. This needs a server-side event for a game ending,
   because `GameLeft` describes the local player.

Items 1 and 3 can be covered by native tests with two fake games that share ids.

## Not covered

- Concurrent games have not been run, so isolation is not proven.
- Whether the loader sends `GameJoined` and `GameLeft` on a server with no local player is unknown.
- Whether two games can reuse the same network client id is unknown. Finding 9 assumes they do not.
- Variables were listed by a script that skips resolved addresses and install flags by name, so an oddly named one could
  be missed.
