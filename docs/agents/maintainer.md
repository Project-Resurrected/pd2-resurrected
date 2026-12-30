# Maintainer and agent rules

Rules that need the owner's machine, game slots, runners or AI orchestration. Moved here from `AGENTS.md` (#2526); `AGENTS.md` still points agents at this file. External contributors need none of it: see [CONTRIBUTING.md](../../CONTRIBUTING.md).

## Merge gate (owner side)

- Verify the two checks required by ruleset 27018002 on the final head of every PR to `next`. The docs-only shortcut
  in `hosted-table-diff` verifies portability and fixtures, and `hosted-unit` runs in full. See [CI tiers](ci-tiers.md).
- The owner switches ruleset 28514209 during the next `next` → `main` promotion. Keep the self-hosted runner service
  running for manual and automatic releases. Any future service retirement requires explicit owner approval.
- Run only targeted local tests. Start review and any necessary game check while hosted CI runs.
  After fixes, review the new head and verify its required checks. Carry forward unaffected gameplay evidence.
- After merge, delete the branch on the remote and locally.

## Worktrees and local tools

- Remove a worktree only with toolkit `tools/worktree_remove.ps1`
  (`git worktree remove` / `rm -r` follow a junction; a `pd2-data` junction from before #2858 empties the shared extract).
- No `generated/` folder and no junction in a worktree: tools find the PD2 extract from the stamp (#2858). The shared extract is
  write-once and delete-protected; see [game-slots.md](game-slots.md) to remove an old one on purpose.
- Shared local builds and extracts: [local-tools.md](local-tools.md).
- Release, PD2 import, runners: [../process/maintainer-release.md](../process/maintainer-release.md).

## Reverse engineering

- Ghidra per toolkit `knowledge/engine-re.md`; capstone only for quick byte checks.
- D2R: `C:\ghidra-work\project\D2R.gpr`. PD2: `C:\ghidra-work\pd2-project\PD2.gpr`
  (1.13c `D2Game/D2Client/D2Common.dll` and two `ProjectDiablo.dll` builds).
- For current PD2 research, `-Project PD2` defaults to `ProjectDiablo.dll`, whose SHA-256 matches
  [`pd2-baseline.json`](../../pd2-baseline.json) (`e7eec256…`).
- For historical `ProjectDiablo.dll` addresses labeled `PD2.gpr`, use
  `-Project PD2 -Program ProjectDiablo-legacy-2ff6c327.dll`. It retains the original analysis
  (`2ff6c327…`). The offsets between builds vary by address ([#1984](https://github.com/Project-Resurrected/pd2-resurrected/issues/1984)).
- Query: toolkit `tools/ghidra_query.ps1 <Script.java> [-Project PD2 -Program D2Game.dll] <args>`.

## Game checks

Reuse prior gameplay evidence when the behavior it covers is unchanged. A new commit, merge, review or
CI run alone never requires another launch. Before assigning a game check, name the unverified behavior
and explain why earlier evidence and targeted tests cannot establish it. For example, test preference
migration and reload with a temporary database. Recheck rendering only if its behavior may have changed
or the previous observation was inconclusive. Keep explicit release rehearsals and owner requests in scope.

Pre-approved: run them without asking. Only when a check is due (see AGENTS.md Merge gate), run the toolkit `d2r-in-game-testing`
skill plus `docs/agents/game-check.md` (this repo's differences). Grep `docs/console-commands.md` and toolkit
`knowledge/cheat-commands.md` for the command you need; don't read them whole.
Toolkit `knowledge/cheat-commands-all.md` holds commands the slim list lacks: never read it whole,
grep it for the one command needed and read only those lines.

Fixed rules:
- Slots: Slot2-5 only. Name the slot every time; never `lock any`.
- Character: level 99 (reuse an existing save), Hell, no mercenary unless the check requires it. Warp with `goto <level>`
  (no `cheat` prefix on loader 1.4; toolkit `knowledge/cheat-commands.md`); prefer console over clicks.
- Use toolkit console commands for setup. Verify the requested behavior in game. No walking to, fighting or killing a boss unless that is the claim.
  A map check proves only: it opens from its item, its properties, the player's entry spot, the boss's spot.
- Before queuing one, look for an earlier result: merged PRs, and the issue, its parent, sibling and gate issues.
  Cite the existing result and the relevant change in the PR. Record only new observations on the existing issue or PR.
- Stop after 5 minutes with no progress. Follow [slot closeout](game-slots.md#closeout-and-forward-refresh)
  and record the remaining step on the existing issue or PR.
- Tooltips and monster name plates are the owner's.
- Report in words. Never commit, push or upload a screenshot, to any branch.

## Lanes (orchestrator)

- Follow the toolkit `d2r-orchestrator` skill.
- Models: implementers Sonnet; reviewers and researchers Opus. Opus implements only significant RE (Ghidra, new hook
  sites, PD2 DLL ports), or a lane after 2 Sonnet runs with zero progress. Serious regression checks run on Opus.
- Hand out only the owner's tickets. Small controller side findings go straight to the lane queue.
- Bugs: root cause from code and the issue first, before any game run.
- Lane prompts are self-contained: goal, files, done-when, these rules by reference. No shared "common" file to re-read.
  Game-check briefs name the slot, the save, the required check and how to trigger it, every command, and the one proof.
- Lanes message main with the PR URL as soon as the PR opens; the reviewer starts then, not at the lane's report.
- Scratch scripts are named `l<issue>_*`; never run another lane's script.
- Lane reports: PR URL, CI state, one line per check result. No logs, diffs or file dumps.
- Lanes do not wait on CI: report once the PR is open and the targeted checks pass. Whoever merges reads CI on the final
  head. Every wait has a timeout. Stop any agent, watcher or
  background shell as soon as its result is no longer needed (done, superseded or cut).

## Build pipelines and caches

Learned twice: [pd2-merge-speed.md](../research/process/pd2-merge-speed.md) (#803), then again in the 2.5D maps
build (#2353). Read it before designing or briefing build, cache or install work.

- Measure first (process CPU and IO, `cProfile`) before naming a cause or a fix.
- A cache key covers only the code and inputs the step runs, not whole modules
  ([#2505](https://github.com/Project-Resurrected/pd2-resurrected/issues/2505)). While a build runs, defer every edit to a file a
  key covers (`pd2_25d_*.py` and what `code_of` reaches): one edit redoes every finished map.
- Build a shared output once and point consumers at it: the shared 2.5D cache and the `installed/<key>` tree
  (#2489, #2521), never per-lane caches or copies.
- A prewarm calls the install's own path with the same tables and export; prove 100% cache hits on one DS1 before
  running it wide.
- Never hand-assemble an install tree for a slot or check (AGENTS.md's `install.ps1 -Data .`).

### Native map liquids

`tools/native_lava_maps.py` (#3644) patches finished mod data: `install.ps1` runs it after the maps are linked, `release.yml` on
`out/data` before staging. It never rebuilds a map and is not part of the map cache key.

- To opt in, add `tools/native_liquid_<slug>.py` with a tuple of export names in `MAPS` and a `build(context)` function.
  See `native_liquid_lava.py` for Phlegethon and the `native_lava_maps.py` docstring for the interface. Both install and pack
  discover the module. For split floor atlases supply `fits(m, mod, export)` to validate all pages against the installed models.
  Declare additional geometry inputs in `extra_inputs(m)` and helper scripts in `SOURCES`.
- Phlegethon runs `native_lava.py` (lava, bank, terrain) and `native_lava_dress.py` (effects, lights).
  `native_lava_overlay.py` merges all modules. Never commit the resulting game files. The cache in `PD2R_CACHE\native-lava`
  keeps the last three entries for each module's fragments and the last three merged overlays.
- Map images can be links into the shared cache. Replace a file by a rename, never write through it (`put`; a test covers this).
- Before the first copy the driver writes `.data.native-liquids.json` beside `data`. Keep it with the install. It records
  the modules, layouts and file digests so restore can undo an interrupted copy or a retired module without deleting
  unrelated files. Restore stops before cleanup if a preset matches neither the overlay nor the painted source.
- If the older Phlegethon installer (#3645) stopped after writing the loader records but before finishing the presets,
  recovery checks the remaining painted presets, model sizes and CRCs, flow texture references and LOD table. The
  table must preserve every original entry and add exactly the models identified by the records.
- The newest fitting export wins even on a cache hit. The key includes the headers of the installed floor textures
  referenced by the models, since their dimensions determine which band of the atlas each model uses.
- If game files, CascLib, `scipy` or a matching 1x export are missing, an install reports it and keeps the affected maps painted.
  A release (`--require`) stops before applying any partial overlay.
- D2R reads the terrain only from a preset's `entities` list, not from its `terrain` key. Without it a black plane covers the sunken lava.
- `link_maps.py` first puts the painted presets back, so run the lava step after it.
- Each preset is limited to 6,000 entities and 7,000,000 bytes. Only a painted layout already above 6,000 may opt in to
  at most 6,200 via `ENTITY_LIMITS = {"name": 6200}` in its module (#2846). Both the builder and the final merge use that
  limit. The byte cap stays fixed. `native_lava_overlay.py size` gives the packed growth.
