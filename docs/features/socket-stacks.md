# Socketing from a stack

PD2's gems and runes stack; D2R's never do, so D2R's socket insert puts the whole cursor unit in the socket. core-rules
(`plugin/core-rules/socket_rules.cpp`, [#2119](https://github.com/synpoox/pd2-resurrected/issues/2119),
[#2616](https://github.com/synpoox/pd2-resurrected/issues/2616), [#3239](https://github.com/synpoox/pd2-resurrected/issues/3239))
sockets one from a stack of N in two clicks, for the host and for joined players. The first click is refused and splits
the stack: one stays on the cursor, and N-1 go to the inventory. The second click sockets that one.

## How it works

1. **Classifier call** (93847 `0x4f9f80`, by signature; redirected to a relay). D2R's socket click handler (`0x4f9f40`)
   first classifies the request (`0x4f2a80`; `(game, player, source id, target id)`, 0 to 4) and goes on only for 3. For a
   source held on the cursor (mode 4) with quantity (stat 70) over 1, the hook returns 0 instead (`socket_stack.h`
   `RefusesHeldStack`). The handler then logs (`0x4dacb0`, behind a feature flag) and returns before its keep/remove
   transaction, so nothing moves and the insert never runs.
2. **The split** is queued for the next game update (`QueueStackSplit`, shared with the stash deposit). It finds the stack
   again on that player's cursor or in their inventory. `SplitOff` submits one `executeTransaction` for that player.
   It debits N-1 from the source and creates exactly N-1 in inventory. For a partial stash deposit it debits and
   creates N minus the amount that fits. The pinned PluginSDK's `D2RLPlugin/item.h` documents both guarantees under
   `TransactionInput` and `Transaction`. A partial debit updates the source in place. Failed validation, creation,
   placement or capacity checks commit nothing and the loader rolls back staged items. A retry reads the stack anew.
   A successful exchange can leave the client waiting for the refused click even though the server has the right
   quantity. For a cursor source, `RefreshCursor` checks the same handle, runtime ID, location and committed count,
   then calls `editItem` with that unchanged count to send the cursor item again. A failed refresh leaves the split
   committed. It never triggers another exchange or a rollback.
   - The local player's handle comes from `LocalPlayerReady`.
   - A joined player's handle comes from its peer (`getPeerPlayer`). Each client's core-rules opens a private SDK network
     channel (`ChannelId` 1, token `PD2R2119`) once its player is ready, and names its player unit id to the host. The host
     keeps unit id -> peer, cleared when a game starts; the first claim of an id wins. The split looks the stack up in
     that peer's player's own cursor and inventory, so a false claim finds nothing and changes nothing.
3. **The second click** classifies a single: D2R's handler, insert and runeword code run unchanged.

If no split can be queued (no player handle yet, or a full queue of 16), the click is refused all the same and the stack
stays whole on the cursor; a manual split still works.

Status line: `stacks split N, held stacks refused for a split H (not queued Q)`: N splits made (stash tabs and sockets),
H socket clicks of a held stack refused with a split queued, Q refused with none queued.

## Pitfalls (read before changing it)

- **Never refuse at the insert.** The handler tests the insert's int return at `0x4fa29c` and, on 0, calls the assert
  reporter at `0x4fa2a4` (`BC_ASSERT: added`, PlrMsg.cpp:5589) before its put-back; D2RLoader 1.4.x ends the game on it.
  The first #2616 design refused there. Refuse at the classifier: its non-3 branch (`0x4f9f8d`) logs and returns.
- **Never write the cursor stack's quantity and let the insert run (#3239's first fix, reverted).** The rest then exists
  only as queued work: a disconnect, a session reset or no room after the insert committed loses N-1. Commit the split
  together. Separate creation, edit and removal calls could leave two stacks totaling 2N-1 if both edit and removal
  failed ([#3262](https://github.com/synpoox/pd2-resurrected/issues/3262)).
- **Gate on the cursor mode.** The classifier only answers this handler, but the source is checked to be mode 4 before a
  split is queued; the split job checks the cursor and inventory again.
- **`createItem` needs `qualityRecordId = RandomQualityRecord`.** 0 is refused with `InvalidArgument` on every container.
- **The SDK answers `Busy` inside the packet handler**, so the split can't be made in the same tick through the SDK.
- **No native same-tick rest (tried, reverted; [#2142](https://github.com/synpoox/pd2-resurrected/issues/2142)).** ItemSpawn,
  the imbue's three ready calls (`0x46ea70`, `0x53bb50`, `0x43c910`), the placer `0x471500` and `SendItem` `0x535f60`
  (flags 1, action 2) left the rest on the server's cursor (seen after a rejoin) but never shown: `0x535f60` updates an item the
  client already knows, and imbue places into the inventory, not the cursor. A native version needs D2R's
  new-item-to-cursor send.
- **Runewords.** When an insert completes a runeword, the handler takes the filler back to the cursor and replays the insert
  later (`0x4b1a29`). The filler is a single by then, so the replay needs no guard.
- **Multiplayer trust.** The SDK cannot map a `PlayerHandle` back to a unit id, so a claim itself is not checked, and a
  modified client can claim another player's id before that player does. The split only touches the stack found with the
  claimed peer's own player, so a false claim splits nothing.
- **Matching plugin sets.** A TCP/IP client with a different plugin set (or plugin versions) than the host could not join.
  Test slots must carry the same companions before a hosted check.

## Known gaps

- Socketing from a stack takes two clicks; the split shows a game update after the first.
- A full inventory leaves the stack whole on the cursor: every click on a socket is refused until the player makes room or
  splits the stack by hand.
- If the host's `LocalPlayerReady` ever fires mid-game, the peer map and the queued splits are cleared, and joined
  players' stacks stay whole until they rejoin.
- Saves written while #2119 was live may hold a socketed gem or rune with quantity over 1; it is harmless (compact, the
  quantity is not saved).
- A client whose channel connection drops mid-game does not reconnect until the next game: its held stacks stay whole on
  a socket click for the rest of that game.
- A client that never connected keeps retrying `connectToHost` for 30 seconds from entering the game (#4068), even after the game
  ends; a retry that overlaps the next game's connect gets `Conflict` and stops. Harmless, but bounded only by that budget.
