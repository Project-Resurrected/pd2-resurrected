# Contributing

PD2 Resurrected is a Diablo II: Resurrected mod; players: see the [README](README.md). This page is the one entry point for contributors. Contributions are under the MIT license ([LICENSE](LICENSE)).

Security problems: do not open a public issue; see [SECURITY.md](SECURITY.md).

## What you need, by contribution type

| You want to | You need | Start at |
|---|---|---|
| Not sure where to start | Nothing | [Contribution pathways](docs/contributions/pathways.md): a first task, check and credit for each type |
| Fix or write docs | A text editor and git | [Docs](#docs) |
| Change data tables (items, skills, monsters, strings) | git, Python 3.13 (`py`), the [d2rAI-toolkit](#setup) | [Data tables](#data-tables) |
| Contribute art (icons, HD assets) | Same as data tables, plus [Real-ESRGAN](https://github.com/xinntao/Real-ESRGAN/releases) only if you upscale PD2 frames | [Art](#art) |
| Test in game, report bugs | D2R and the released mod ([README](README.md)) | [QA](#qa-and-game-testing) |
| Change native plugins (C++) | git, Python, the [d2rAI-toolkit](#setup), CMake, Visual Studio; D2R only for in-game checks | [Plugins](#native-plugins) |

None of this needs the owner's drives, test slots, CI runners or any AI tool.

## Architecture in brief

- The mod's data is committed in `files/data/`; those tables are the source ([ADR 0007](docs/adr/0007-mod-data-committed-tables-are-the-source.md)). No Blizzard files or PD2 archives are committed.
- `plugin/` builds the D2RLoader plugins (`core-rules` PD2's engine rules, `core-events` native maps and events, `core-ui` item pictures and stack screens); split by multiplayer scope in [ADR 0004](docs/adr/0004-plugins-split-by-multiplayer-scope.md).
- `tools/` holds the build, install, import and diff scripts; `tests/` their tests and the in-game checks.
- Decisions: [`docs/adr/`](docs/adr/). Terms: [`GLOSSARY.md`](GLOSSARY.md). Docs index: [`docs/README.md`](docs/README.md). Plan: [map issue #143](https://github.com/Project-Resurrected/pd2-resurrected/issues/143).

## Setup

1. Fork and clone this repository; branch from the default branch (see [Pull requests](#pull-requests)).
2. Clone the public [d2rAI-toolkit](https://github.com/Project-Resurrected/d2rAI-toolkit) beside it (or anywhere, and set `D2R_TOOLKIT` to it).
3. From the mod root, run the toolkit's doctor for the work you will do. `--install` fetches the pin and initialises the submodules that work needs; it never moves your toolkit checkout or touches a game install:

```bash
py -3 ..\d2rAI-toolkit\tools\doctor.py --capability <docs|data|plugin|game|re> [--install]
```

When your toolkit checkout is not at `toolkit.version`, the doctor prints the two commands for a detached worktree at the pin and the `D2R_TOOLKIT` setting; run them and rerun it. Its output (`OK`, `MISSING` with the fix, `OPTIONAL`) and the full list are in the toolkit's [docs/doctor.md](https://github.com/Project-Resurrected/d2rAI-toolkit/blob/57265b8d6432610ea5bc25a3d5b242e4da6381c6/docs/doctor.md). In short, every capability needs Python 3.12+ (3.13 recommended), Git and the toolkit at the pin, and:

| Capability | Work | Also needs |
|---|---|---|
| `docs` | docs, issues, reviews | nothing |
| `data` | table builds (`modkit build`) | the toolkit's CascLib submodule, CMake, and a vanilla data cache (`MODKIT_CACHE`). With no cache yet: a built CascLib (or `MODKIT_CASCLIB`) and a D2R install to fill it |
| `plugin` | `plugin\build.ps1` | the toolkit's PluginSDK submodule, CMake, Visual Studio (MSVC x64 C++ tools), and the pinned SQLite source archive. No game install |
| `game` | in-game checks | D2R and a testing config (see [QA](#qa-and-game-testing)) |
| `re` | reverse engineering | Ghidra (`MODKIT_GHIDRA`), an analysed D2R project, CascLib |

CMake fetches and verifies the SQLite amalgamation on initial configure. Offline builds can pass
`-DFETCHCONTENT_SOURCE_DIR_SQLITE=<unpacked amalgamation>` to CMake after verifying the archive against
the SHA-256 in [plugin/CMakeLists.txt](plugin/CMakeLists.txt).

The tool tests and plugin builds need no game install and no PD2 data. `plugin\build.ps1` stops at once when the toolkit it finds is off the pin and prints the same worktree commands.

Building and installing the mod into a game needs D2R:

```bash
py -3 <toolkit>/release/companions.py fetch
py -3 -m modkit build .
py -3 <toolkit>/release/companions.py install --game DIR
```

`<toolkit>` is the toolkit checkout. Run `modkit` and the last command with it on `PYTHONPATH`. `companions.py fetch` downloads the pinned companion plugins in `companions/manifest.json` (SHA-256 checked, never committed); `install` is `modkit install` plus the companions, plugin settings (`companions/config/`) and the vanilla tables the loot filter needs. The data is already committed, so no extract or merge runs per build. Only maintainers bump the toolkit pin.

Before you push, run the tool tests that cover your change (no PD2 data needed); docs-only changes need none unless a test reads the changed file. The first line installs their dependencies at the CI pins (`.github/workflows/hosted.yml`):

```bash
py -3 -m pip install numpy==2.5.4 Pillow==13.0.0 PyYAML==6.0.3
py -3 -m unittest discover -s tools/tests -p "test_<area>.py"
```

Run only the affected cases, files or build targets locally. Hosted CI runs the full suite.

## Docs

Edit the Markdown and open a PR. On a verified docs-only PR, `hosted-table-diff` checks portability and the reference fixtures and `hosted-unit` runs in full. Changes to the deviation list run full parity and stock validation.

## Data tables

Edit the table or JSON in `files/data/`; never add a JSON patch. D2R JSON keys are case-sensitive (see [AGENTS.md](AGENTS.md), "Mod data"). Anything that deliberately differs from PD2 gets a row in its section of [docs/deviations/](docs/deviations/README.md), which is the table-diff gate's input. Check your change with the tool tests that cover it and, for a work item's scope, paste the output of this diff into the PR:

```bash
py -3 tools/pd2_diff.py --scope P2
```

Hosted parity and stock validation use committed reference fixtures and run without a PD2 or D2R install. Run the hosted parity scope locally with `py -3 tools/pd2_diff.py --scope alpha` and stock validation with `py -3 tools/pd2_validate.py`.

## Art

Put HD assets where the existing ones live (`art/`, `merge/art/`, `files/`); ask in the issue if unsure. Ascendant-specific assets: [docs/contributions/ascendant-assets.md](docs/contributions/ascendant-assets.md). Do not commit Blizzard or PD2 files.

## QA and game testing

Open an issue with the steps to reproduce. Manual regression checks: [docs/testing/TESTING.md](docs/testing/TESTING.md). Console commands: [docs/console-commands.md](docs/console-commands.md). Never install into your own game: test in a copy of D2R.

- **Manual development install:** `tools\install.ps1 -Game <your D2R copy> -Data .` into any D2R folder that is not a test slot. It keeps the copy's savepath and leaves unrelated plugins in its game-wide `d2rloader\plugins`; only our old copies move out.
- **Test slots, at any path:** a slot is whatever your toolkit testing config names (`game.slots_dir`/`slot_dirs`; copy the toolkit's [`testing/testing.example.toml`](https://github.com/Project-Resurrected/d2rAI-toolkit/blob/57265b8d6432610ea5bc25a3d5b242e4da6381c6/testing/testing.example.toml), see its `testing/README.md`). Set `MODKIT_TESTING_CONFIG` to it, lock the slot (`testing/game_slots.py lock <N> <you>`) and set `MODKIT_RUN=<you>`: `install.ps1` refuses an unlocked slot, the config's `install_dir` (your source game) and a slot of another config before writing anything, and installs into the slot's own save folder.
- With no testing config found, only a `D2RLoader-s<N>.exe` in the folder (a slot's loader copy) keeps `install.ps1` off a slot. `-DryRun` on a slot still needs its lock.
- `-DryRun` prints what would be copied and moved and writes nothing. Moved plugins go to `-BackupDir`, else `MODKIT_BACKUPS`, else `backups\` beside the testing config, else `~\.d2r-modkit\backups` (never inside the game folder).

## Native plugins

Plugin layout is above. Shared code (log, guards, the `d2r::api` binding and engine addresses other projects use) comes from d2rAI-toolkit's `shared/plugin-common`, found by the toolkit finder (`D2R_TOOLKIT` or `-DD2R_TOOLKIT=<checkout>`, else a walk up), together with the PluginSDK in its `third_party/PluginSDK` (this repo has no PluginSDK copy of its own); the addresses only PD2 uses live in `plugin/common/pd2_engine.h`.

```powershell
powershell -ExecutionPolicy Bypass -File plugin\build.ps1
powershell -ExecutionPolicy Bypass -File tools\install.ps1 -Game <D2R folder> [-Data <modkit project>]
```

Rules for new rules, hooks and logging are in [AGENTS.md](AGENTS.md), "Plugin code". Game checks for d2rAI-toolkit's `game_checks.py` are in `tests/game/` (setup and run in `core_rules_checks.py`).

## Pull requests

- Branch from and target the repository's default branch (the development branch, `default_branch` in `.d2r-project.toml`). It is `main` until the next/main cutover ([#2444](https://github.com/Project-Resurrected/pd2-resurrected/issues/2444)); after it, `next` is the default and `main` takes only release and hotfix promotions.
- Open an issue first (or name an existing one). The PR body opens with `Closes #<issue>` (or `Part of #<issue>`).
- Add `changelog.d/<issue>-<slug>.md` (the issue number, not the PR number), one plain sentence under ~100 characters with no @mentions, for anything a player would notice. Never edit `CHANGELOG.md`.
- Findings from one game check go in one PR.
- Open the PR once your targeted local checks pass. The `next` ruleset requires `hosted-table-diff` and `hosted-unit` on GitHub-hosted runners. Both run alongside independent review. See [CI tiers](docs/agents/ci-tiers.md) for coverage.
- Data-only changes (tables and JSON in `files/data/`) merge on review plus CI. Cite prior game checks that still cover the behavior. For a specific gameplay change that targeted tests cannot verify, a maintainer can check it in game. Say in the PR what you tested and what remains unverified.

### Pull requests from forks

- `hosted-table-diff` and `hosted-unit` run on your PR once a maintainer approves the workflow run. The maintainer reads changes to workflows and the files they run before approval. A new push requires review of the new head and any new GitHub approval. You can dispatch `hosted` from your fork to check your branch before opening the PR.
- Maintainers squash-merge independently reviewed fork PRs directly from the reviewed head, preserving your contributor credit. See [fork validation](docs/agents/fork-validation.md).

## Finding a task and getting credit

- Pick an issue labelled [`good first issue`](https://github.com/Project-Resurrected/pd2-resurrected/issues?q=is%3Aissue+is%3Aopen+label%3A%22good+first+issue%22) or [`help wanted`](https://github.com/Project-Resurrected/pd2-resurrected/issues?q=is%3Aissue+is%3Aopen+label%3A%22help+wanted%22); `area:*` labels show the kind of work.
- Claim it by commenting; a maintainer assigns you; nobody else picks it up. Agents skip assigned and labelled issues. Details: [docs/agents/triage-labels.md](docs/agents/triage-labels.md).
- Credit: a squash merge keeps you as the commit author, so you appear in the repository history and contributor list. For a player-visible change, add a `changelog.d/<issue>-<slug>.md` fragment; end the fragment line with `(#<issue>, thanks @<handle>)`. The fold copies the line verbatim into `CHANGELOG.md`, which keeps it; player patch notes carry no issue numbers or handles, so the maintainer leaves it out there.

## Maintainers and agents

Release, PD2 import, runners, game slots and AI-lane rules are not needed to contribute: [docs/process/maintainer-release.md](docs/process/maintainer-release.md), [docs/agents/maintainer.md](docs/agents/maintainer.md), [AGENTS.md](AGENTS.md).
