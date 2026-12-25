# Alpha League session hint

core-rules tells the launcher when an Alpha League game starts and ends, so automatic save sync
([launcher #329](https://github.com/Project-Resurrected/resurrected-launcher/issues/329)) can tell Save and Exit apart from
periodic writes ([#3472](https://github.com/Project-Resurrected/pd2-resurrected/issues/3472)). The same release core-rules.dll
ships for Standard and Alpha. It adds no hook: it uses the SDK lifecycle events core-rules already handles
(`OnSession` in `plugin/core-rules/chat_commands.cpp`).

## Opt-in

The hint is written only when both hold at plugin load:

1. The process environment has `PD2R_ALPHA_RUN` set to exactly 32 lowercase hex digits. The launcher makes a fresh
   value for every launch.
2. The active mod's `modinfo.json` savepath is `PD2RLeague` (the launcher's Alpha profile, launcher #326;
   case-insensitive, one trailing slash allowed).

| Case | Result |
| --- | --- |
| `PD2R_ALPHA_RUN` unset or empty (Standard, every normal launch) | Off. No file, no log line. |
| Malformed (wrong length, upper case, other characters) | Off. One `Alpha session hint off: ... malformed` warning at load. |
| Valid, but the savepath is not `PD2RLeague` | Off. One warning at load. Standard is never written to. |
| Valid on the Alpha profile | On. One `Alpha session hint on` line at load. |
| Player database could not open (see [player-persistence.md](player-persistence.md)) | Off: the hint uses its writer thread. |

## File

`pd2r-session.json` in the Alpha save folder (`Saved Games\Diablo II Resurrected\mods\PD2RLeague\`), one line:

```json
{"version":1,"run":"<PD2R_ALPHA_RUN>","pid":1234,"generation":3,"state":"in-game"}
```

- `version`: 1. A reader rejects any other value.
- `run`: the launch's `PD2R_ALPHA_RUN`, echoed. A reader rejects a file whose run is not the one it set, so a file
  left by an earlier launch is stale.
- `pid`: the game process id. A reader can reject a file from a process it did not start.
- `generation`: starts at 1 in each process and grows by one for every entry or departure. Published values only grow.
- `state`: `in-game` after the local player is ready, `left` after the local player leaves a game.

The payload has no account, character name, path, save data or credential.

The file is written to `pd2r-session.json.tmp`, flushed, then renamed over `pd2r-session.json`
(`MoveFileEx` replace + write-through). A reader sees the previous document or the new one, never a partial one.
Readers ignore the `.tmp` file. A sync must not upload either file.

## Transitions

| Event | Written |
| --- | --- |
| `LocalPlayerReady` (new game, join, rejoin) | `in-game` |
| `GameLeft` (Save and Exit, leaving a joined game, disconnect) | `left` |
| Recreate Game | `in-game` for the new game only. The old game's late `GameLeft` is already filtered by the existing check, so it writes nothing. |
| Plugin unload or process exit | Nothing. The launcher sees the process end. |

Writes run on the player database's writer thread, never on the game thread. Only the latest state is kept: a rejoin
before the writer runs replaces the unpublished `left`, so the reader sees `in-game` with the higher generation.
A departure is published after the database writes queued before it and the SQLite backup. There is no per-event
logging; a failed write logs one warning per process.

## What `left` does not mean

`left` is a hint, not proof that the game finished writing the character or the stash. The game saves on its own
schedule. The launcher must still check that the save set is stable (unchanged sizes and times, files closed) before it
syncs, and treat process exit as the final departure.

## Environment

The plugin reads `PD2R_ALPHA_RUN` with `getenv_s` at load, like the existing `PD2R_INVADERS` and `PD2R_MAP_EVENT`
check knobs, so the variable must be in the game process's environment when it starts. Set it in the environment the
launcher passes to the process it creates. If D2RLoader starts `D2R.exe` as a child with a custom environment block,
the value would not arrive and the load log shows no `Alpha session hint` line; the fix is then for the launcher to
pass it through the loader's own launch, not a file or argument. The disposable check below confirms this.

## Disposable solo check

On a throwaway Alpha profile and character:

1. Launch with a fresh `PD2R_ALPHA_RUN`. The plugin log shows `Alpha session hint on`.
2. Enter a game: the file has `in-game`, generation 1, the run you set and the game's pid.
3. Save and Exit: `left`, generation 2.
4. Rejoin at once: `in-game`, a higher generation.
5. Recreate Game: `in-game` only, never `left` for the old game.
6. Launch without the variable, and with `PD2R_ALPHA_RUN=XYZ`: no new file (delete the old one first); the second
   logs one malformed warning.
7. Launch Standard with a valid value: no file in the Standard save folder.

Multiplayer gaps: joining another player's TCP/IP game and host disconnects are expected to follow the same
`LocalPlayerReady` and `GameLeft` events, but they are not yet checked in game.
