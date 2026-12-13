# Native hooks in TCP/IP games (#2143)

Checkpoint `3a04df25` on `feature/tcpip-guest-parity` extends the [original audit at 01a60485][base].
Only the intervening changes were reviewed here. A listen host runs S (server) and C (local client).
A guest runs C alone. Sending work to the host UI thread cannot update a guest display.

## Changes since 01a60485

Two new signature hooks appear in the inventory below. **S** `OrmusGroundItem` consumes a thread-local
grant for the same game's ring before the initial ground broadcast. The executor restores the previous
grant on return and resends a stored reward to its owner (#2140). **C** `DirectStackGridClick` intercepts
Ctrl placement and queues an **S** transaction locally or through the split channel (#363). Unsupported
guest transport falls through to the original click (static coverage only). The image gate, 70 slots
and 53 routes are unchanged.

### Five new channels

Numbers are local to each plugin. A peer handle identifies a connection. Each mutation also needs
server-side evidence of ownership. The two display queries cannot change game state.

| Plugin and channel | Authority and lifetime |
| --- | --- |
| core-rules 2 · `item/stack_split_network` | C supplies cursor and cell observations. S resolves the peer, rechecks the stack and target, and controls the debit. One pending job per peer, token and serial with cached last outcome. Disconnect/rejection retires peer state and local ready resets all slots. |
| core-events 1 · `maps/event_players` | Hello registers a peer only. S takes the actor from native UseItem, checks the game, actor and held map again, then matches the runtime item to the local or re-resolved peer inventory. One ticketed stack job, session replaced on local ready/leave, departed peers removed (#2136). |
| core-events 2 · `maps/native_map_sync` | S answers rate-limited level polls from its read-only map snapshot, including Horazon levels, independently of the host HUD. No proof of player location. C matches serial and level, expires replies and clears on travel or disconnect. Game transitions clear the host copy (#3307). |
| core-ui 3 · `monsters_remaining` | S verifies a live peer and separately finds the supplied player ID in the requested area. These checks do **not** bind that ID to the peer. Only S supplies the count. Peer jobs end on disconnect, C resets on level changes and join/leave clears the ledger (#2132). |
| core-ui 4 · `binds/transfer` | C reports the source item. S resolves the peer, verifies the item and row access and chooses the carried Cube or inventory destination. One pending job per peer, host epoch and increasing serial. Disconnect drops peer work and ready/leave resets the session (#2130). |

### Changed paths

- **C/S** Core-ui 1 (`stash_affinity_parts/watch`) now carries reserved Shift deposits and destination
  glows. Tab/base selection is per peer. S rechecks the source cell, lock and routing, caps withdrawals
  and sends the item code back for C to highlight. Tab changes invalidate pending requests and game
  transitions reset peer state. Existing core-ui 2 supplies session locks on the paired core. Protected
  rows require a synced, unlocked peer. Ordinary guest stash moves call the checked native grid action
  (`binds/guest_stash`) without installing a hook or adding a channel (#2191, #2130).
- **S** `cube_rules` re-finds the presser by game and player ID, resolves the local or remote handle
  and compares both native and SDK Cube inputs before payment. A session ticket guards one pending
  reroll. Immediate sends take an explicit recipient (#2134).
- **S** `max_level_aura` scans live in-game clients for eligible level 99 players. Lifecycle events
  advance a process ticket, invalidating older callbacks. Leave stops requeueing (#2137).
- **S** Invader death rolls share `common/kill_owner.h` with LAN progression. Follow up to two summon
  or missile owner links in the current game, falling back to the invader for unowned kills. Held
  spawn loot is separate. Guest wolf credit was observed twice, missile-only credit has native tests
  and map bonus attribution remains open (#3181, #3336).

## Remaining display finding

- **Purgatory #3303.** In core-rules, `item/equip.cpp:133-171,219-225` sends durability changes through
  the server callback. The client wrapper handles charged skills. `item/strikes.cpp:196-204,270-292`
  recomputes the bonus on the server and queues the unit ID, stat and value on that process's UI thread.
  There is no peer send in this mirror. Change the guest's ethereal gear and compare the guest tooltip
  with server damage independently (local controls #320, #446).

### Sequential game reuse under #2141

All six baseline risks have mitigations. Links give prior observations on the cited builds.
The last column records deterministic native regressions separately from what occurred in game.

| Issue and mitigation | Prior game evidence | Synthetic case |
| --- | --- | --- |
| #3299 Royal Fire clears both seed maps on leave | [Matching client centres for 7 then 6 casts][fire] with different controller IDs. Server seeds unobserved. | Same ID after leave across server, host client and fresh guest |
| #3300 Torajan clears nest counts on leave, retains frame rollback fallback | [Capped at 35, spawned again after recreation][nest]. Elapsed time only approximated frame order. | Same address and ID at equal or later frame |
| #3301 Wanderer consumes a boss ID once in game counters | [Unrelated reused monster ID yielded zero shards][boss]. New boss paid six once. | Exact game ID reuse |
| #3304 Holy Sword keys the window by game address, game ID and defender, invalidates on join/leave | [Damage counts consistent with parries][parry] for the same player ID in two games. Indirect only. | First roll inside the previous four-frame window |
| #3305 Lucion clears client dash state on leave | [Movement resumed within 93 ms after mid-dash recreation][dash]. Landing rings visible, no start missile configured. | Identical address and target dispatch velocity and start callback once |
| #3306 Vengeance clears links on join/leave and takes the newest game, address and ID match | [Link totals advanced in both games][links]. Marker survival unobserved. | Address reuse and ring wrap with competing entries |

These resets depend on local lifecycle delivery. Vengeance still has 256 slots and no marker identity
for a removed effect within one game. Recreating one local game cannot establish dedicated-server safety.

### Concurrent hosting

These cases require isolation before supporting several live games per process. They do not by themselves
show leakage between successive TCP/IP sessions.

- Reroll, Cube leftovers, stacked map use and aura scheduling still have process-wide jobs or tickets.
  Socket and admission state, peer tables and HUD snapshots assume one local session. A leave or ready
  event can invalidate another game's work. A dedicated process may lack those local events entirely.
- In core-events, `maps/invaders.cpp:148-158,579` keys held items by game and invader but clears **all**
  entries on GameLeft. Leave one game while another has held loot.
- `treasure_fallen.cpp:55,103-107` resets one counting array on game pointer, ID or frame rollback.
  Interleaving games evicts the other game's counts. Wanderer has a game-owned boss counter but retains a finite delayed
  queue and a unit-ID spot ring. A mutex around a shared cache cannot establish game ownership.
- Compare the removed ethereal game pointer (#2788). The deferred recount in `item/equip.cpp` resolves
  a game/unit key. That fix and the separate local UI mirror have different lifetimes.

## How to read the inventory

This extends [B1](../loader-1.4.0/lanes/b1-plugins.md) and [B2](../loader-1.4.0/lanes/b2-core-rules.md)
with current installer locations and roles. #2605 covered network and save behavior at `3438f09`.
Keep its stack and persistence controls (#2616, #2617, #2129, synpoox/d2rAI-toolkit#376).
The [LAN identity notes](lan-character-identity-2802.md) cover later changes.

**S** is server execution, **C** client execution, **B** shared code or paired paths in both processes.
Roles describe the affected operation, including conditional installs. For shared helpers the classification
allows both callers. It does not assert a measured call frequency or successful installation on every loader.
Each source stem below denotes a .cpp file in the named plugin. Numbers locate installs or the common writer
for a loop. All entries in a row inherit its role and lifetime unless split explicitly.

- **S** defaults to the supplied actor, victim, item owner or game object for that call. Engine effects
  and scheduled events belong to that game or unit. No implicit local player. **C** defaults to the
  local input, widget or client copy of the supplied unit for the call or frame, including other players.
  **B** uses each side's own copy. Exceptions and retained data are called out below.
- Code edits, original function pointers, dispatch tables, relays, immutable row caches and diagnostic
  totals last for the plugin/process. They convey no player identity. The inventory counts install paths,
  including wrappers and table writes. SDK listeners, engine calls, per-item stat edits, private widget
  vtables and renderer buffers are not additional executable hooks.
- Recheck by searching production plugin sources for `InstallInlineHook`, `HookBySignature`,
  `PatchWriteU8`, `PatchWriteU64`, `PatchBytes`, `stageBytePatch`, `RedirectCall`, `SwapThunkSlot`,
  `RegisterAt`, `PD2R_SLOT` and `PD2R_ROUTE`. Follow grouped requests and shared writers to their callers.
  Settings-host registers services and placements supplies data. Neither adds a native site.

### Image and site checks

[image_gate.h](../../../plugin/common/image_gate.h) binds game stamp `0x69a774a9` and checks the
D2RCore version export for 1.4.x. A missing or refused version, wrong game or image off switch clears
the binding and skips all parts. Accepted parts still pass their off list and declared signature checks.
The paired cache uses core stamp `0x6b0f6e5b` and expected bytes. A different accepted core scans shared
signatures instead. RecordOffsets follows the pinned game. Inventory lock separately limits guest sync
to the paired core. The historical loader migration failures are not the current gate.

There is a save protection exception outside the part list. `core-rules/plugin.cpp:196-200` calls
`InstallMercGear` **before** Bind. `merc_rules.cpp:184-219,242-257` resolves two independent signatures
and stages both expected armor tests together. Failure terminates before character load (#1627).

Signature hooks require a unique match and entry bytes. Inline hooks can also use an existing pinned
RVA plus expected prologue (CubeExecutor), a shared resolved entry (PlayerTick) or a derived call target
(shaman resurrection). Slot writes check zero, stock or the saved current pointer. Expected bytes protect
byte patches and call redirects through MutationService. The common redirect and thunk writers are
`item/thunk_hooks.cpp:21-89`, grouped item patches use `item/patches.cpp:14-38`. A chain of individual
installs can partially succeed. Only a grouped transaction couples its writes.

## Core-events

| Role | Installer and affected operation | Owner and retained state |
| --- | --- | --- |
| S | cube_ops 103 recipe search, maps/anya_maps 119 gift, maps/ormus_ring 91-93 OrmusGroundItem and reward | Transmuter or quest recipient, ground ring publication #2140 |
| S | map_events 935-954 RoomPopulate, UseItem, altar operate | Game counters, user and altar. Local panel #2135 and stacked use #2136 |
| S | map_open 201-207 portal operate, PresetSpawn, SpawnCore | Room, entering player and monster in that game |
| S | maps/native_open 260-280 consume patch, spell use/check | Using player and map item, open state in game counters |
| S | maps/native_area 209-211 area level and drop request, maps/native_stats 202 PlayerTick | Game area, drop and ticked player. Map modifiers follow unit state |
| S | maps/native_zhar 425, lucion_chests 116 operate slots | Interacting player and object |
| S | uber_entry 422-424 spell check/use and 546 RoomReleasable, uber_tristram 96 stock drop patch | Player, portal room, game completion bits |
| B | maps/gheed_store 447 price calls B, 573-583 create/fill/buy/keep S | Stock and buying player, each UI computes its quote |
| C | maps/native_map_panel 361 HUD update | Local level and game snapshot #3307 |
| C | maps/invader_art 76-78 DCC and both COF paths, maps/legacy_tile_cache 44 DT1 cap | Render request and process cache |

All AI registry swaps are **S**. Toolkit `ai_registry.cpp:63` checks the expected think pointer on the
first write per row and dispatches by monster class. The actor is the current monster in its game.
The registrations are dclone_ai 418-421, guardian_ai 129-130, lucion_ai 580-582, nihlathak_ai 245,
prime_minions 148, rathma_ai 761-768, treasure_fallen 244, maps/gheed_store 577, maps/invaders 554,
maps/megademon_ai 369-393, maps/wanderer 401, maps/warlord_ai 230 and core-rules skill/blade_sentinel 304.
See the retained-state exceptions above.

## Core-ui

| Role | Installer and affected operation | Owner and retained state |
| --- | --- | --- |
| C | corruption_marks 289-291 properties/socket text, descdam_lines 326 damage table, menu_names 31 NPC line | Hovered item, skill or menu |
| C | hotkeys 634,691 input/right click, pad_binds 439-441 stack activate/right click | Local selection, deferred inventory actions #2130, #2131, #2191, #363 |
| C | inventory_lock 982-986 cell/swap preview | Local cursor. S command filter separately resolves sender and tracks peer locks by session (#2133, #2710) |
| C | item_quantity 205-211 GetMaxStack override, stash and grid draw | Shared getter only overridden for the drawing thread's item |
| C | legacy_cel_cache 304 frame release, optional 244-259 load/upload/reset/destroy traces | Renderer pool and frame lifetime |
| C | legacy_point_buttons 57 level button, level_automap 260 tile lookup | Local widget and level |
| B | monsters_remaining 395-402 build/text C, region spawn S | Game ledger and guest polls, cleared on join/leave #2132 |

## Core-rules

The [B2 slots](../loader-1.4.0/lanes/b2-core-rules-slots.csv) classify individually by table.
`skill_functions.cpp:74-113` and distributed registrations supply 70 entries. **S** covers SrvSt 10,
SrvDo 17, MissileSrvDo 2, MissileSrvHit 10 and MissileSrvDmg 5. **C** covers CltSt 2, CltDo 16,
MissileCltDo 3 and MissileCltHit 5. Each uses the current caster or missile and its owner for the
cast, hit or unit event. The [53 routes](../loader-1.4.0/lanes/b2-core-rules-routes.csv) all use
**S** slot 190 through `skill_functions.cpp:37-56` and toolkit `skill_router.cpp:68`.
The strike-local branch at 63 is **C** for all displayed actors. Check #2138 for extended state timing,
#2139 for fragment visibility and #3299, #3300, #3305, #3306 for retained state.

### Items, persistence and AI

| Role | Installer and operation | Owner and lifetime exceptions |
| --- | --- | --- |
| S | lan_identity 372-375 endpoint/allocation, set_home 98 SaveRead | Joining client, admission ticket and persistent character identity #2794 |
| S | almanac 78, item/books 58 spell slots, shrine_rules 197-220 gem upgrade and shrine rows | User, inventory, shrine effect on unit |
| B | buy_stacks 141-147 finder and type S then C, item_prices 146,282-307 price table, sellability, quantity guard, gamble and repair | Buyer/seller and UI quote |
| S | cube_rules 625 executor, cube_stacks 338,507 match patch and input hook | Current press, session batch #2129, reroll #2134 |
| C | item/stack_split 276 DirectStackGridClick | Local cursor, S split transaction #363 |
| S | stash_stacks 263,315 deposit, count and add relays | Depositor and stack, deferred split #2128, #2616 |
| S | socket_rules 136,568,646 stackability, classifier, filler mods | Socket user and item, peer/session queue #2119, #3239 |
| B | loot_rules 192 decoder B, 231,276,309,714,738-752 durability, quantity, imbue, ethereal, affix, staff mods and seal sweep S | Decoded item or generated drop, process imbue RNG |
| S | merc_ai 348-356 think, attack and roll, summon_ai 486,606-636 leash, Shadow init/think and redirected calls | Pet, AI state and its owner |
| B | merc_rules 169,231-233 icon/menu and hire flag C, 211 gear checks B | Local NPC menu, server load/equip and client drop |
| B | item/charms 267,284-290 check/display relays or thunk swaps, item/crafted_level_req 257 requirement B and display C | Wearer inventory and inspected item |
| C | item/dye_tint 106-114 ItemColor, HD call and draw | Rendered item |
| B | item/equip 300-302 aura tick S and stat callback registration B | Unit state, deferred recount and tooltip #3303 |
| B | item/map_items 97,128 affix and item makers S, 110 merge B | Generated item or cursor pair, affix hook after table load |
| S | item/ormus 85 property, item/replenish 107-110 schedule/event | Rolled item and owner, charge timer on item |
| S | item/crushing_blow 312 relays, item/curses 449-459 apply/boss, item/strikes 152-153,338-346 crit stub/join, missile roll and AddLife | Attacker, target and hit |
| B | item/patches 55 telekinesis B, 81 shrine potions S, 106,160,271,334-336 freeze/chill/stun/curse S, 451 dual wield B, 581-583 pierce S/C | Selected item or affected unit, missile and owner |

B2's boss aura redirects have moved to an EncounterService provider (`boss_aura.cpp:92-105`).
The inventory above counts only current plugin-owned mutations.

### Skill directory and missile wrappers

| Role | Installer and affected sites | Owner or state |
| --- | --- | --- |
| S | ally_buff 161, aura_charge_rate 62, monster_curse 96, slow_missiles 54, taunt 117, uber_cloak_restriction 93 | Caster and aura targets, timed states |
| S | baal_wave_delay 31, shaman_resurrection 48, monster_life_per_player 40, monster_mana_steal 54-58 shift and both burn calls | Game population, monster AI, hit |
| S | blade_sentinel 278-279 init/do, blood_golem 131 heal, decoy 124 summon/init, pet_leash 126-139 prethink/follow sites | Pet and summoner, AI lifetime |
| S | raven 155-157 summon/do, revive_events 90,109 event/do, summon_think 89 three delays, unsummon 130 | Owner, pet and unit events |
| S | blaze_phasing 143 server do | Unit watch pruned by game/frame, separate local prediction callback |
| S | busy_mode_gate 113,130-136 mode and both recovery windows, dodge_no_mode 57 StartMode, inferno_start 63 | Player command and current mode |
| S | charge_up 233 AddCharge, holy_sword_smite 95-97 QueueHit/do, holy_sword_parry 258 AvoidRoll | Attacker and defender, avoid window #3304 |
| S | chilling_armor 32 bolt start, thorns 170-178 aura slot, event and both missile redirects | Wearer, source and reflected hit |
| S | combat_statistics 24 death, level_xp 74-75 type/factor, noexp 59 recipient test | Victim or XP recipient, character counters |
| S | dragon_talon_kick 76-78 argument/builder, kick_base 141-143 elemental/fill, fend_splash 122 start/do, frenzy 195-198 helper/swing | Current melee action |
| S | leech 98-100 call/events, power_strike 74 start, weapon_durability 51-54 leap call and both arguments | Hit participants and equipment |
| S | portal_room_classes 115-121 record/free, portal_state_time 37-38 state/timer, portal_travel 117 quest relay | Game room and portal user |
| S | quest_drop_game 88-90 three flag calls, redemption 93 corpse, skeleton_key 74 KeyUse | Killer and game quest record, caster or key user |
| S | running_defense 38, to_hit 65 | Attack roll |
| S | sacrifice 281-286 life, kill and argument, sacrifice_hit_flag 42, sacrifice_missile 73-76 damage/area, missile/hydra_fireball 39 hit slot | Killer, missile owner and target |
| C | decoy_strafe_hd 94, hunger_corpse 48, sheet_to_hit 157-171 | Animation, corpse targeting and local sheet |
| B | gold_cap 35, melee_reach 232 UnitInReach B and 253 WhirlSearch S | Player economy, attacker and target |
| B | grim_ward_corpse 60-62 corpse S/draw C, gust_cooldown 122-128 server do and two client dos | Caster and selected corpse or cooldown |
| B | mind_blast 170,194 conversion/mask S and 212-215 draw/range C | Caster state and target |
| B | skill_sequences 228-236 retime S, frame C, lookup B | Acting unit, validated process rows |
| B | unlimited_books 56-59 client/server skill, void_knight_missile 106-108 server/client slots | Book holder or missile caster |
| B | whirlwind 61,174 delay/start S and 176 target C | Attacker and current path |

## Integration check

The [epic record][epic] separates merged work from guest acceptance. Keep #2637, #2653, #2775 and
#2832 evidence where unchanged. Recheck later A1/B1/B2/C1 changes against this checkpoint, including
manual stacking #3334, identification #3340, controller #2131, altar recovery #2135/#3341, Purgatory
#3303, timers #2138 and fragments #2139. Concurrent hosting remains future work under #2141.

Final acceptance stays open. Use matching D2R 3.4.95032 and Loader/Core 1.4.0-beta with independent
disposable saves. Observe both seats, channel delivery (historical #2690), independent padlocks,
reconnect, save/reload and a second game in the same process.

[base]: https://github.com/synpoox/pd2-resurrected/blob/01a60485/docs/research/multiplayer/native-hooks-2143.md
[epic]: https://github.com/synpoox/pd2-resurrected/issues/2127#issuecomment-7667683111
[fire]: https://github.com/synpoox/pd2-resurrected/pull/3319#issuecomment-7669225579
[nest]: https://github.com/synpoox/pd2-resurrected/pull/3318#issuecomment-7668508259
[boss]: https://github.com/synpoox/pd2-resurrected/pull/3314#issuecomment-7668669467
[parry]: https://github.com/synpoox/pd2-resurrected/pull/3317#issuecomment-7668420967
[dash]: https://github.com/synpoox/pd2-resurrected/pull/3320#issuecomment-7668670141
[links]: https://github.com/synpoox/pd2-resurrected/pull/3316#issuecomment-7668353729
