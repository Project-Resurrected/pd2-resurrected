# Game check (pd2-resurrected)

The generic recipe (lock, install, start, cheats, warp, shoot, close out, report) is the toolkit's
`d2r-in-game-testing` skill. First check [whether a run is needed](maintainer.md#game-checks). Use the steps below only for a remaining gap.

## Setup for this repo

Set once per shell; every toolkit command below needs them:

```powershell
$env:MODKIT_PROJECT='pd2-resurrected'; $env:MODKIT_TESTING_CONFIG='C:/D2RTestSlots/modkit-testing-pd2.toml'; $env:MODKIT_RUN='<owner>'
```
Git Bash: `export MODKIT_PROJECT=pd2-resurrected MODKIT_TESTING_CONFIG=C:/D2RTestSlots/modkit-testing-pd2.toml MODKIT_RUN=<owner>`

- Slots: Slot2-5 only. Install steps: `docs/agents/game-slots.md`, "Steps" 3-4. `plugin\build.ps1` builds against the toolkit's PluginSDK.
- No free slot: stop and file a `ready-for-agent` issue with the steps left (not `ready-for-human`).
- Closeout for every eligible slot follows [the retention policy](game-slots.md#closeout-and-forward-refresh).
- No DS1 pinning (retired with the converter, #965): skip skill steps 3 and 9's `force_ds1`.
- Character: reuse a level 99 save already in `%USERPROFILE%\Saved Games\Diablo II Resurrected\mods\PD2Resurrected-Slot<N>`. Only if none exists, make one with the skill's "The test character". No mercenary.
- Cheats: `cheat god 1`. `nogethit` and `speedup` are unknown commands on loader 1.4 (toolkit `knowledge/cheat-commands.md`). `goto <level>` is typed bare (`goto 2`); `cheat goto` only prints its usage line. Loader 1.3.1 used `cheat goto`. Before spawning an item that must survive Save and Exit, `cheat savecheatitems 1` first (it applies at spawn time).

## Driving a slot

Follow [the toolkit testing guide's slot commands](https://github.com/Project-Resurrected/d2rAI-toolkit/blob/main/docs/testing.md#slot-commands-for-a-lane).
Put each predictable sequence in one tool call and give it a foreground wait or yield longer than its expected
runtime. Skip shell sleeps beside driver commands. Use the toolkit's condition waits when observing game state. In the game-check brief, group the actions
and mark the screenshots that determine the next step.

## Proof

- Before reserving a slot, apply the [game check criteria](maintainer.md#game-checks). For a remaining gap,
  use one setup, one action and one observation. Record the result on the existing issue or PR.
- Plugins log no per-hit, missile, kill or drop line (#2101). Prove a behaviour by item or unit state, a `core-ui` / `core-rules` status counter, or one screenshot. A setup command alone does not prove the observed behavior.
- Look at a screenshot at reduced size or zoomed to the region that matters. Open each one once. Report in words.
- Tooltips and monster name plates are the owner's (hover reads fail through `game_ctl`).
- Remove any test log line before the PR.

## Check rules

- `install.ps1` never builds 2.5D maps; it links the newest built tree via `tools/link_maps.py` (#3054). A 2.5D cache key missing for a PR head is expected and harmless: do not stop for it and do not run `pd2_25d_install.py`.
- Asserts: PASS means no assert in the PR's paths or in combat. Setup-time asserts already on `next` are noted, not failed. The brief lists the known ones (currently #3145 empty skilldesc text key, #3156 skillDesc index).
- Prove statically what can be proven (PD2 disassembly match, native host checks, signature uniqueness, `pd2_diff`) and game-check only the rest. The brief says which parts are already proven.
- Combat checks: keep `cheat god 1` (the green aura is the level-99 aura), `cheat monfreeze 1` on the target, spawn the one weapon or item needed by console command (no save edits), and read hits from the debug Combat Log. Toolkit `game_ctl.py` has `hold` and `copylog` (toolkit `docs/testing.md`).

## Plugin test commands

Full syntax: `docs/console-commands.md` (grep the command, don't read the whole file).

- **Map event**, one shot for the next map opened: `core-events event wanderer|mendeln|treasure|horazon|gheed|altar|spire|tomb|invaders` (`off` clears). Log: `rolled event <n> ..., console event`. Skips the quality roll. A map is any `cmap` item (type 245).
- **Kill a boss**: never click it down, and never judge its life from god-mode hits. `core-events kill <class>` (or `kill unit <id>`) kills the nearest one through the normal death path (treasure class rolls; `core-maps.log` line `test aid: kill: class .. unit ..`). `core-events life <pct> unit <id>` sets its life. Spawn a superunique with `cheat monster super:<row>`.
- **Corrupt / desecrate**: item on the cursor (or inventory cell 0,0), then `core-events corrupt` or `core-events desecrate` (amulet already corrupted; a failed roll can be run again).

## Driving the pad

- Build d2r-test-harness from its origin/main in a scratch detached worktree, never the main harness checkout.
- d2r-test-harness `tools/pad.py --slot N press <BTN>`, 150 ms presses. Run `game_ctl.py --slot N release` before the first press (d2r-test-harness#4). After that, no mouse input through `game_ctl`.
- Close every panel first: START opens the inventory only when none is open. No grid has focus until the first D-pad press ("Hold to Sort" shows when it does; focus is a green cell).
- LT/RT page the main menu tabs, LB/RB the skill tabs (with Controller QoL, LB is the item modifier). Use the D-pad for cells, not the right stick.
- Stand-in art: identify spawned items by tooltip, not icon.

## Items and places not to test with

- Retired items: `uba`, `ubaa`, `ubab`, `ubac`, `ubtm`, `rtmf`. They don't split or stack like live items. Use runes (`r01` to `r33`).
- A stack spawned above its `maxstack` is refused by D2R itself; it proves nothing.
- Stash: `goto 1` and walk to the real town stash; Click the chest and tabs. `core-ui stash personal` and a `cheat ospawn 267` chest take no harness clicks and break move hotkeys.

## Worktree hygiene

Remove a worktree only with toolkit `tools/worktree_remove.ps1 -Path <worktree> [-DeleteBranch]`. `git worktree remove --force`, `rm -r` and
`gh pr merge --delete-branch` follow any junction in it. Checkouts from before #2858 may still hold a `pd2-data` junction into `C:\pd2r-cache`: `tools/pd2_extract.py` unlinks it, or `cmd /c rmdir pd2-data` (never `rm -r`). Commit or delete scratch files first.

## Host + client check (TCP/IP)

Two slots on one PC: a host slot and a client slot. Lock each once and follow the retention closeout for both.

- Both slots need identical plugin folders (`<slot>\mods\PD2Resurrected\d2rloader\plugins`), or the join fails with "D2RLoader environment does not match the host". Install on both, then copy the host slot's plugin folder over the client's; restore the client's original afterwards (back it up first, e.g. `C:\D2RTestSlots\backups\<lane>-s5plugins`).
- Host on LAN (Multiplayer > Host Game, LAN Only, Hell, Create Game); the client joins 127.0.0.1 (Multiplayer > Browse Games > Direct Join; the field is prefilled). Start the host first.
- Console cheats on the client do nothing in TCP/IP: spawn items on the host, or use a client save that already holds the stack.
- A plugin's connection event carries a valid `peer` on the client too, so never tell client from host by it.
- Proof for stash affinity: client Ctrl+click on a Bossing stack over 50 leaves 50 in its inventory and the rest on the tab.
