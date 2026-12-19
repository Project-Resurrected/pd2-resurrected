# Season Challenges: engine questions (#3506)

Read-only research for the Season Challenges epic (#3505). No game was run for this note.
Confidence words: **static** = proved from code, tables or a committed doc; **observed** = seen in an earlier, recorded
game check (cited); **runtime check** = still needs a game run (listed at the end).
D2R addresses are RVAs. "93847" is D2R 3.3 (toolkit `knowledge/d2r-93847-addresses.md`); the Loader 1.4.0 signature
cache `plugin/common/loader140_cache.inc` gives the RVAs the plugins resolve today. Repo state: `next` at `632e8806`.

## 1. Pause menu: which layout, and how to add a row beside Chronicle

- RotW characters use D2R's `PauseLayoutGarden` panel (`pauselayoutgardenhd.json`, `controller/pauselayoutgardenhd.json`,
  legacy `pauselayoutgarden.json`). Classic and Expansion characters use `PauseLayout` (`pauselayouthd.json` and its
  controller and legacy copies). **Observed:** the #3113 game check saw RotW (PdWarlock) show Chronicle and D2R's own
  Loot Filter screen, while Classic and Expansion showed the mod's `PauseLayout` (PR #3113 comments; commit `624d276a`).
  The engine code that picks the panel by character mode was not traced: **static gap**, the observation stands in.
- Chronicle exists only in the garden layouts. In the D2R extract (`%USERPROFILE%\source\repos\d2r-extract`,
  `data/global/ui/layouts/pauselayoutgardenhd.json`) it is `PauseTableExtra` > `Row Chronicle` > ButtonWidget
  `Chronicle`, `onClickMessage` `PanelManager:OpenPanel:ChroniclePanel`, under `Row Loot Filter`. The table sits at
  `rect` (-329, 115), `rowHeight` 140, `generateFocusLinks` true. The controller copy has free-standing ButtonWidgets
  (`MessageLog`, `Settings`, `Help`, `Exit`, `LootFilter`, `Chronicle`) with no table. **Static.**
- The mod does not ship any garden layout today, and `tools/tests/test_pause_loot_filter.py`
  (`test_rotw_and_legacy_keep_their_native_layouts`) asserts that. Loader 1.4.0 ships its own
  `pauselayoutgarden*.json` in `d2rloader.mpq` (`docs/research/loader-1.4.0/lanes/b3-data.md:35-37`). The #3113 check saw
  Recreate Game on RotW too, so the live garden layout is the Loader's copy, not the stock one. That copy is not
  extracted in this repo: **runtime check** (or a read-only extract) before copying it.
- `PauseLayout` (Classic/Expansion) has no Chronicle. Its matching spot is `PauseTableExtra` > `Row Loot Filter`
  (`files/data/global/ui/layouts/pauselayouthd.json:254-300`; controller: `LootFilter` button, focus `up` to
  `RecreateGame`, `controller/pauselayouthd.json`). **Static.**

Minimal edit, following #3113 (the precedent):

1. RotW: ship the Loader 1.4.0 copies of `pauselayoutgardenhd.json` and `controller/pauselayoutgardenhd.json` unchanged,
   plus one `TableRowWidget` (`Row Challenges`, ButtonWidget `Challenges`, same `PauseMenu\\PauseButton` fields) after
   `Row Chronicle`. Controller: one more ButtonWidget below `Chronicle` with `navigation` links both ways.
2. Classic/Expansion: the same row after `Row Loot Filter` in both shipped `pauselayouthd.json` files.
3. Update `test_pause_loot_filter.py`: the garden files now exist (keep "no duplicate Loot Filter / Chronicle button"),
   and every `navigation` target must exist (that check already runs for the controller layout).
4. Click: no code if the row sends `PanelManager:OpenPanel:<plugin>/<Panel>` for a panel a plugin registered (as
   `aa-settings-host/...` rows do). settings-host passes any non-click `OpenPanel` text through
   (`plugin/settings-host/plugin.cpp:572-582`). A custom message needs a `SharedEvents::UiMessageEvent` listener that
   returns `Consume`, as `OnUiMessage` does for `PausePanelMessage:OpenLootFilter` (`plugin.cpp:559-571`, registered at
   `:653`). The SDK cannot create widgets, so the row must be in the layout file (PR #3113 body). **Static.**
5. A third row in `PauseTableExtra` (y 115 + 3 x 140) may reach the age and violence descriptor images:
   **runtime check** of the spacing in HD and controller.

## 2. Does a dead player still read as in the boss's level?

- D2R keeps a dead player as a live unit in modes 0 (death) and 17 (dead): the death function `0x44db20` (93847,
  `D2Game\src\Unit\SUnitDmg.cpp`) returns at once for a player already in mode 0 or 17, and the player regen event
  `0x42e600` keeps running "for every player, dead or alive" (toolkit `knowledge/d2r-93847-addresses.md`, *Death and
  events* and the function table). **Static.**
- In 1.13c/PD2 the death-mode handler (D2Game mode table `0xfa480`, mode 17; PD2 `0x1036fcd0`) drops the corpse and
  items but warps the player only inside PvP arenas (`docs/research/pd2/w37-server-rules.md:94-104`). So outside PvP the
  dead player stays in the room it died in. **Static for 1.13c/PD2; D2R's death path is not traced: runtime check.**
- Respawn starts from the client: D2R's death modal's Continue button sends `YouDiedModalMessage:Continue`
  (`files/data/global/ui/layouts/youdiedmodalhd.json:212-220`). Its server handler (warp to town) is not traced.
- What an area check reads: the plugins read a unit's level as `UnitRoom` (`0x34b440`) then `RoomLevelId`
  (`0x2efc10`) (`plugin/core-events/open_gate.cpp:19-23` `PlayerLevelId`; `plugin/core-events/ai_common.h` `LevelOf`;
  RVAs in `loader140_cache.inc:141,313`). `UnitDead` (`0x34c2c0`, `loader140_cache.inc:319`) is non-zero for a dying or
  dead unit. Expected: a dead player on the death screen reads the boss level with `UnitDead` != 0; after Continue it
  reads the act town (Harrogath 109 for Act 5 arenas). **Expected from the above; runtime check.**
- The boss's own level comes from the death event, not from players: `MonsterDeathEvent::levelId`
  (`plugin/core-rules/lan_progress.cpp:105`). A rule should compare each player's `PlayerLevelId` with it and decide
  explicitly whether a dead player counts.

## 3. Is the character name a stable in-game identity across a rejoin?

- In a game a player is a native client ID (client `+0`), a player unit ID (`d2r::rva::UnitIdField`; unit `+0x08` in
  93847) and a character name (client `+0x2c`, `d2r::rva::ClientName`, `plugin/common/pd2_engine.h:88-92`). Durable
  identity is PD2R's profile and character UUIDs (`persistence::HomeIdentity`), bound to the host and to authenticated
  guests only (`plugin/core-rules/lan_identity.cpp:679-704` `ResolveProgressActor`; `docs/player-persistence.md:82`).
- On a rejoin the client ID and unit ID change, and unit IDs are reused: a rejoin got client 5 / unit 28, and unit 28
  had already been used earlier in that game (`docs/research/multiplayer/lan-character-identity-2802.md:127-130`).
  **Observed.**
- The name is stable for one character, but it is not unique over time. Loader refuses a second player with the same
  name only while the first is in the game (`D2RLoaderDuplicateCharacterName`); after the first leaves, a different
  save with the same name joins (`lan-character-identity-2802.md:17-24`). The #2802 note rejects raw unit ID, name and
  client ID as identity keys (`:130`, `:149`). **Observed.**
- Recommendation for the solo-Uber rule: key on the verified character identity when there is one
  (`ResolveProgressActor` / `playtime::ResolveLocalProgress`, used by `lan_progress.cpp:34-36` `Actor`). Without one
  (an unauthenticated guest), treat the player as a separate entrant each join, so a rejoin can never make a fight
  count as solo. The name may serve only as a display label. Today the solo test is the `UBRE` entry count == 1
  (`lan_progress.cpp:125-133`), which counts every entry, re-entries included (`plugin/core-events/uber_entry.cpp:494-499`),
  so a rejoin already breaks "solo" there. **Static.**

## 4. Can Uber Tristram (136) and Colossal Summit (137) be opened more than once per game?

- Colossal Summit: the recipe is `cubemain.txt:2277`, inputs `ua1`-`ua5`, output `"Red Portal,lvl=137,qty=1"`. The Red
  Portal handler `0x5da800` (93847) adds 1 to a per-game counter (`0x5d88b0`, game `+0x1aac8`) and with max 1 refuses
  once it is 1 (toolkit `knowledge/d2r-93847-addresses.md` rows `0x5da800`, `0x5d88b0`; `knowledge/cube.md` *Red
  Portal*). So **once per game, static** (93847). Which key the row uses is untraced (`cube.md`), so whether it shares
  PD2R's map/uber gate counter `'MAPS'` (`plugin/core-events/open_gate.h:11`) is a **runtime check**.
- Uber Tristram: the organ recipe is `cubemain.txt:2200` (`dhn`, `bey`, `mbr` -> `Pandemonium Finale Portal`). PD2R does
  not gate it: PD2's `ubtm` key is retired (#1585, `docs/features/uber-bosses.md:22`), and `UberPortalBegin` and the
  `'MAPS'` gate cover only PD2's uber keys (`uber_entry.cpp:31-35`, `:494`). The toolkit says the Pandemonium output
  "records which opened this game" for the three mini levels; it says nothing about a limit on the finale output
  (`knowledge/endgame-events.md:7`). **Not proved: runtime check.**
- Clear detection today (`plugin/core-rules/lan_progress.cpp:64-96`, `OnMonsterDeath` `:98-136`):
  - Diablo Clone: row 806 `uberdiablonew` dies (no level test; his fight is level 170). Credited only when `UBRE` == 1.
  - Lucion: row 1129 dies (level 227 fight). Credited only when `UBRE` == 1.
  - Rathma: rows 952 `rathmaBoneClone` and 953 `rathmaPoisonClone` both die (mask `'PRCS'`) while `UBRG` is 5-7
    (levels 224-226). Credited only when `UBRE` == 1.
  - Uber Tristram: rows 704 `ubermephisto`, 705 `uberdiablo`, 709 `uberbaal` all die (mask `'PTCS'`), level 136. No
    `UBRE` test: `UBRE` is set to 0 for Tristram (`uber_entry.cpp:313-314`) and the organ portal never counts entries.
  - Each mask is per game, so a second Tristram or Rathma clear in one game is never credited.
  - Only the player who lands the closing kill is credited (`kill_owner.h` `PlayerOwner`).
- Colossal Ancients: their monsters are monstats rows 745 `colossal1`, 746 `colossal2`, 747 `colossal3` ("Ancient
  Barbarian 1-3", AIs ColossalWhirlwind/Throw/Leap; row index without the `Expansion` divider). Nothing credits them:
  they fall to `MapCounter`, which only counts native map levels (`lan_progress.cpp:43-46`, `:95`). Rows 1006-1008
  `uberancientbarb1-3` are PD2's cut Uber Ancients (level 168, `uber-bosses.md:20`). D2R's own event code
  (`HandleColossalDeath`, `docs/research/loader-1.4.0/lanes/a2-binary.md:209`) tracks the living Ancients
  (`knowledge/endgame-events.md:12-16`); a "clear" = all three rows dead in level 137. **Static**, except whether a dead
  Ancient can come back (spirits, event reset): **runtime check**.

## For the runtime check

Use one disposable slot (3-5), one game per step unless the step says otherwise.

1. Extract (read-only) or open Loader 1.4.0's `pauselayoutgardenhd.json` and controller copy from the slot's
   `d2rloader.mpq`; record its rows. Then with a RotW character press Esc: confirm the garden layout (Chronicle shown).
2. With a test row added to the garden and `PauseLayout` files: check HD and controller spacing against the descriptor
   images, focus order (up/down), and that the click opens the target panel.
3. Die in a boss level (any Uber arena) and stay on the death screen. Log `PlayerLevelId` and `UnitDead` for the dead
   player at that moment and at a later monster death. Press Continue and log both again (expect town).
4. Multiplayer (TCP/IP): a guest leaves and rejoins the same game. Log client ID, unit ID and `ClientName` before and
   after; confirm `UBRE` and the challenge's own entrant set react as the rule expects.
5. Open the organ portal (`dhn`, `bey`, `mbr`) in Hell Harrogath, then cube a second set in the same game. Record whether
   a second portal opens or the cube refuses.
6. Cube `ua1`-`ua5` twice in one game: confirm the second refusal. In a fresh game, open a PD2 map or uber first, then
   cube `ua1`-`ua5`: confirm whether the `'MAPS'` gate blocks it (shared key or not).
7. Kill the three Colossal Ancients (745-747) in level 137: log each death event's class and level, and whether any
   Ancient returns (spirits or reset) after one dies.
