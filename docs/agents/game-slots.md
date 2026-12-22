# Game slots

A **game slot** is a separate copy of the D2R install for one test run, with its own plugins, mod data and saves.
"Set up a slot" means: lock one, install a build into it, and hand it over. d2rAI-toolkit's `testing/` folder holds the
tools (`game_slots.py`, `game_ctl.py`, `game_checks.py`; its [`testing/README.md`](https://github.com/synpoox/d2rAI-toolkit/blob/732a7146e71402a48d8fd379887b75977a971ad1/testing/README.md), which also describes the fixture pattern our
`tests/game/fixtures/*` follow: one tiny mod per check).

## This machine

- Slots live in `C:\D2RTestSlots\Slot<N>`. Which slots PD2 Resurrected may lock is not written here: it is the toolkit's slot
  registry, `~/.d2r-modkit/slots.toml` (machine config; `game_slots lock` refuses a slot another project owns, and an owned
  slot when no project is given). On this machine the registry gives it Slot2-Slot5. Always name the slot: a bare `lock`
  or `setup` must not pick one for you, and never `lock any`.
- Start a slot only through its `C:\D2RTestSlots\Slot<N>` path. Slots 2, 3 and 5 are junctions to F:. Started from the real
  `F:\D2RTestSlots\Slot<N>` path, the game stops at "You have not been online in the last 30 days … verify the product
  license", while the same slot, mod and saves work through C: (seen on Slot3). Do not touch license settings: fix the path.
  The launcher refuses a junction as the D2R folder, so a launcher test uses Slot4, which is really on C:.
- Every toolkit command here sets `MODKIT_PROJECT=pd2-resurrected` (who is asking the registry) and
  `MODKIT_TESTING_CONFIG=C:\D2RTestSlots\modkit-testing-pd2.toml` (or `--config`). With no config the toolkit refuses to
  touch a slot instead of using its default config.
- Use Reign of the Warlock characters for PD2 gameplay checks. For a native-mode inventory check, create a
  fresh character with **Classic** or **Lord of Destruction** selected under Game Version. LoD characters
  have an X badge on character select. Both modes read `excel/base/`, which the build fills with the mod's tables (#1853).
  Use a fresh character for each mode. Changing a character's mode with the console has crashed the game (#442).
- A slot's saves are in `Saved Games\Diablo II Resurrected\mods\PD2Resurrected-Slot<N>`. Test characters follow
  AGENTS.md's testing rules.

## Game version (3.4 and 3.3)

One build of the mod runs on D2R 3.4 (build 95032) and 3.3 (93847): D2RLoader 1.4 runs its own engine image
(`0x69a774a9` on the tested 1.4.0-beta, 93847's code; loader 1.3.1's was `0x6ab3782c`) with the installed game's data, so every plugin signature and address is the same on both
(#1509). The tables and strings the mod ships replace the game's; of the files 3.4 changed, only `propertygroups.txt`
(one new row) and the `ui-controller` and `vo` strings reach the game from 3.4.

- Slot 1, the config's `install_dir`, is the owner's 3.4 game, `C:\Games\Diablo II Resurrected`: read only, never
  written, launched or locked. Slots 2-5 are made from it and run 3.4.
- After a D2R patch, sync each slot, one at a time, with the lock held: `game_slots.py lock <N> <owner>`,
  `game_slots.py setup <N>`, `unlock`. Under `Data` the sync mirrors slot 1 and removes the CASC files the patch dropped
  (a stale `.idx` fails with "needs repair"). It hard-links on the same drive and copies (about 30 GB) to a slot on F:.
- A 3.3 slot: `C:\Games\Diablo II Resurrected Infernal Edition` is a 3.3 copy (also read only). Copy the config, set
  its `install_dir` to that folder, and run `setup <N>` with `MODKIT_TESTING_CONFIG` pointing at the copy; run `setup`
  with the normal config to bring the slot back to 3.4.
- Which version a slot runs: `Version` in `<slot>\.build.info`, or the loader log's `[BUILD] D2R version` line. Our
  plugins log it too, with the image check: `core-rules: 0.3.2 loaded (mod PD2Resurrected, D2R 3.4.0, image 0x69a774a9
  (expects 0x69a774a9, match), ...)`. The loader's `mod build 93847` comes from the mod's dataversion, not the game: it is no mismatch on 3.4.

## Steps

The per-check recipe (cheats, shots, unlock) is `docs/agents/game-check.md`; these are the slot basics.

1. `MODKIT_PROJECT=pd2-resurrected MODKIT_TESTING_CONFIG=C:/D2RTestSlots/modkit-testing-pd2.toml python <toolkit>/testing/game_slots.py status` and pick a free slot your registry entry allows (here 2-5).
2. `MODKIT_PROJECT=pd2-resurrected MODKIT_TESTING_CONFIG=C:/D2RTestSlots/modkit-testing-pd2.toml MODKIT_RUN=<owner> python <toolkit>/testing/game_slots.py lock <N> <owner>`. For a slot the owner tests by hand, use an owner name
   such as `owner-<work item>`: a manual lock lasts until `unlock`.
3. Build and install: `plugin\build.ps1`, then, with `MODKIT_RUN` set to the lock's owner,
   `tools\install.ps1 -Game C:\D2RTestSlots\Slot<N> -Data .` (it copies the committed `files/data`; no extract
   or merge; modkit validation always runs, and a validation error or validator crash stops the install, #171). modkit install refuses a slot, so `install.ps1` installs a slot's data through
   the toolkit's `testing/slot_install.py`, which keeps the slot's own savepath and needs the lock held by `MODKIT_RUN`. `install.ps1` checks the lock first (`game_slots.py check <N> $MODKIT_RUN`) and writes nothing, failing, when `MODKIT_RUN` is unset or does not hold it (#1241).
   `install.ps1` installs our plugins (`core-rules.dll`, `core-events.dll`, `core-ui.dll`) mod-scoped, in
   `<slot>\mods\PD2Resurrected\d2rloader\plugins`, beside the companions (#1180). A slot gets the pinned companions
   (`companions/manifest.json`) like every install: `install.ps1` fetches them and, for a slot
   (modkit install refuses one), lays them into the slot's mod folder with the toolkit's `release/companions.py` `overlay()`. Cartographer
   is retired (#2367): an old `cartographer.dll` in the mod folder is moved to the backups, and `-NoCartographer` is a no-op. It leaves only the test harness
   (`test-harness.dll`, `d2r-testharness-console.txt`) in the game-wide `<slot>\d2rloader\plugins`: it moves anything else there,
   our old game-wide copies included, to `C:\D2RTestSlots\backups\stray-plugins-<date>\Slot<N>\` (the `backups` folder beside the testing config; `-BackupDir` or `MODKIT_BACKUPS` overrides) and lists it. `-DryRun` lists what it would copy and move and writes nothing. A slot is whatever the testing config names, at any path (#2523): `install.ps1` refuses the config's `install_dir` and a folder with a `D2RLoader-s<N>.exe` the config does not name. Pass `-KeepExtras` to keep third-party plugins in the game-wide folder (our old copies still go).
   Our plugin logs and `<plugin>-off.txt` files are now in the mod's `d2rloader\logs` and `d2rloader\config`.
   The word `image` in an off list refuses even the expected game image, so every part of that plugin stays off (#2614). It is a wrong-identity control fixture, for test slots only: put it in all four files, `core-rules-off.txt`, `core-maps-off.txt`, `core-ui-off.txt` and `aa-settings-host-off.txt`.
4. Check the installed data holds the change (the table row in `out/data`).
5. For a hand test, write the slot, its lock owner and its closeout command into the game-check issue.
6. Close out the slot under the same lock. For an owner handoff, give the owner the applicable steps below.

## Closeout and forward refresh

Keep the verified source build installed on every registry-permitted PD2R test slot used for a source build.
While holding its manual lock, stop
only the lane's processes and remove its temporary files or restore the original contents of files it overrode.
Compare the installed files used by the check with the exact build source. Fetch `origin/next` and use
`git merge-base --is-ancestor <installed-sha> origin/next` to label the installed SHA as merged (exit 0) or
candidate (exit 1). Investigate other exits. A squash merge does not change the SHA of an installed candidate.

Run `python <toolkit>/testing/slot_finish.py --slot <N> --sha <installed-sha> --kind <candidate-or-merged> --evidence "<comparison or evidence path>"`
with the lane environment. `install.ps1 -Data` records the run's rollback (`slot_install.py --rollback`, the old mod
folder renamed to `<Mod>.pre-test-<time>`), and `slot_finish.py` deletes exactly that folder before it unlocks (#3476).
If it exits 2 the lock and rollback stay: fix what it names and rerun it. Verify the slot is free with `game_slots.py status`.
Leave other same-parent backups in place. Restore the recorded rollback by same-parent renames only after a failed or
incomplete install or a requested rollback.
After recovery, verify the slot and use `game_slots.py unlock <N> <owner>` with the lane environment.
Keep the lock if recovery is incomplete. Published release rehearsals still use their explicit restore procedure.

When refreshing a free slot after merge, install only the fetched `origin/next` tip. Use
`git merge-base --is-ancestor <known-merged-baseline> <new-sha>` and confirm the intended PRs are present.
For a squashed candidate, check its merged commit on `next`. Keep the lock through install and file verification
before recording the merged SHA. Preserve the slot's saves, junction targets and shared caches.

## Shared cache

The folder `PD2R_CACHE` names (opt-in: unset, every worktree works alone; the owner's is `C:\pd2r-cache`) holds what every worktree would otherwise rebuild (d2rAI-toolkit's `shared/classic_import/cache.py`, #440; the toolkit is found as `toolkit_path.py` prints it):

- `pd2_extract.py` (no `--out`; `pd2_import.py` runs it, the gate passes `--out pd2-data`) reads the PD2 install from `--install` or `PD2R_PD2_INSTALL` and extracts once per extract stamp into `extract\<key>\`.
  Every checkout finds that folder from its own `pd2-baseline.json` (`pd2_table.pd2_extract`): no worktree links to it, so deleting a
  worktree never empties it (#2858). It extracts into `<key>.new` and renames it into place when complete, so an interrupted run never leaves a
  half extract there. A finished `extract\<key>\` is write-once: never replaced, its files read-only and delete-denied for Everyone, so even
  `rm -r` or `git worktree remove` through a link fails. Delete an old one on purpose with `icacls <folder> /remove:d *S-1-1-0 /t`,
  then `attrib -r <folder>\* /s`. A lock (`extract.lock`) lets one extract run at a time; the others wait, then skip. `PD2R_PD2_DATA` names another extract folder
  outright; else a checkout whose `pd2-data` is a real folder reads that instead: delete it to use the cache. A `pd2-data` link stops
  every tool with an error; `pd2_extract.py` unlinks it (the link only).
- `install.ps1` (modkit install) writes only the `out\data` files that differ from the slot's and touches nothing outside
  `<slot>\mods\PD2Resurrected`, so moving a slot between builds is quick.
- Only `pd2_import.py` (through `pd2_merge.py`) uses the rule cache (`rules\<key>\`, pruned to `PD2R_CACHE_GB`, default 20) and
  the merge slots (`PD2R_MERGE_SLOTS`, default 4); a normal build or install runs no merge.
- Removing a worktree: the toolkit's `tools/worktree_remove.ps1` only (`docs/agents/game-check.md`, "Worktree hygiene").
