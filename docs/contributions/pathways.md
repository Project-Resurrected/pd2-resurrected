# Contribution pathways

One section per way to help, each with a first task, how to check it, and how you are credited. Setup, the PR rules and
the validation tiers are in [CONTRIBUTING.md](../../CONTRIBUTING.md); this page does not repeat them. Only the native
plugin pathway needs C++. None of it needs an AI tool.

Where setup is still manual (configurable
test installs [#2523](https://github.com/Project-Resurrected/pd2-resurrected/issues/2523), portable fork CI
[#2524](https://github.com/Project-Resurrected/pd2-resurrected/issues/2524)), this page says what works today and links the issue.

## Credit, for every pathway

- A merged PR is squash-merged under your name: git history is the credit record.
- A player-visible change adds a `changelog.d/<issue>-<slug>.md` line; release notes carry no issue numbers.
- Art you made gets an attribution table in a page under `docs/contributions/`; copy only the attribution table format of [ascendant-assets.md](ascendant-assets.md). Its Blizzard-derived assets were an owner-approved exception, not a precedent.
- Third-party work you rely on keeps its own credit: [NOTICE.md](../../NOTICE.md).
- Say in the PR if you want a different name or none.

## What never goes in a PR

The repo is MIT for our own work only ([NOTICE.md](../../NOTICE.md)). `files/data/` is the one place game-derived data
lives, and only as the edited tables the mod ships ([ADR 0007](../adr/0007-mod-data-committed-tables-are-the-source.md)).

- No Blizzard or PD2 game files: no CASC or MPQ extracts, `.dll`s, `.d2s`/`.d2i` saves, or raw extracted tables or strings.
- No screenshots or recordings of the game, unless an issue asks for one. Describe what you saw in words.
- No art you did not make or cannot license under MIT. Upscales or edits of Blizzard or PD2 art are not yours to license: ask in the issue first.
- No paths, usernames or keys in anything you paste (below).

## Logs and saves

- **Logs**: before pasting, replace your Windows user name and home path (`C:\Users\<you>\...`), machine name and any account or token text with `<user>` / `<redacted>`. Paste only the relevant lines in a code block, not a whole log. Crash reports get the same treatment.
- **Saves**: close the game, then copy your `Saved Games\Diablo II Resurrected` folder somewhere safe before any test. Test with a copy of the character, never your only one. Do not attach saves to issues; describe the character (class, level, difficulty, relevant items) instead.
- Items made with cheat commands are not kept on save by default, so a save is rarely needed as evidence.

## Pathways

### Game testing and QA

- **Needs**: D2R and the released mod ([README](../../README.md)). No build.
- **First task**: pick a row from [docs/testing/TESTING.md](../testing/TESTING.md), run its setup on a copied character, and open an issue with the steps, expected, actual, and the mod version.
- **Validate**: another person can follow your steps and get the same result. Commands: [console-commands.md](../console-commands.md).
- **Credit**: the issue and the fix PR's `Closes` link name you; say so if you want a mention in the fix.
- **Today**: test installs share your D2R folder, so back up first; safer configurable installs are [#2523](https://github.com/Project-Resurrected/pd2-resurrected/issues/2523).

### PD2 parity evidence

- **Needs**: your own PD2 install or play time; no build.
- **First task**: take one row in [docs/deviations.md](../deviations.md) or one `pd2-origin` bug ([origin-bugs.md](../pd2/origin-bugs.md)) and report what live PD2 does: exact steps, the values you saw, your PD2 version. Write numbers as text, not screenshots.
- **Validate**: the issue states the PD2 version and steps so a maintainer can reproduce on live PD2. Odd ports need this evidence before merge.
- **Credit**: named in the issue; the fix PR links it.

### Original art

- **Needs**: your own work and its source files; the data-table setup only to test it in game.
- **First task**: an icon or HUD portrait made from scratch, laid out like the existing sprites (see [ascendant-assets.md](ascendant-assets.md) for the table format and file layout only). Discuss in an issue before starting a large set.
- **Validate**: running the tool tests is optional (CI runs them); install and look at it in game yourself. State in the PR that you made it and license it MIT.
- **Credit**: an attribution table in `docs/contributions/<name>.md`, as in that example. No Blizzard or PD2 art; for upscaled PD2 frames see Art in [CONTRIBUTING.md](../../CONTRIBUTING.md#art).

### Translations

- **Needs**: a text editor. Strings live in `files/data/local/lng/strings/*.json`, one entry per key with a column per language (`deDE`, `frFR`, ...).
- **First task**: fill empty or still-English cells in one language's column of one file, such as `ui.json`, for keys this mod added. Edit only your language's column; never change `id`, `Key` or `enUS`. Keep colour codes, line breaks and `%d`/`%s` placeholders as in `enUS` ([strings-inventory.md](../pd2/strings-inventory.md) lists the markup).
- **Validate**: the file is still valid JSON in the same layout; running the [tool tests](../../CONTRIBUTING.md#setup) (installs numpy, Pillow and PyYAML, then `unittest discover`) is optional (CI runs them). In game, set the language and open the screen if you can.
- **Credit**: git history; ask for a line in the release notes if you translated a whole language.
- **Open**: which locales are accepted, and how translators are listed, are the owner's call. Do not copy PD2's text.

### Documentation

- **Needs**: a text editor and git.
- **First task**: fix a wrong, missing or dead link in a page under `docs/`, or add a missing entry to [GLOSSARY.md](../../GLOSSARY.md).
- **Validate**: every relative link resolves; no personal paths in the text. Docs-only PRs get a fast `table-diff` pass, but on a fork PR `table-diff` and `unit` show red by design (below); a maintainer merges them.
- **Credit**: git history. Docs-only changes need no changelog fragment.

### Data-table edits

- **Needs**: git, Python 3.13 and a clone of the public [d2rAI-toolkit](https://github.com/Project-Resurrected/d2rAI-toolkit) at the pin; the doctor in [CONTRIBUTING.md](../../CONTRIBUTING.md#setup) checks it (`--capability data`).
- **First task**: correct one value in a table under `files/data/` that [docs/deviations.md](../deviations.md) or an issue says is wrong. Edit the table; never add a patch.
- **Validate**: The [tool tests](../../CONTRIBUTING.md#setup) that cover your change. For parity work, `py -3 tools/pd2_diff.py --scope P2` needs a PD2 install; say in the PR if you could not run it and a maintainer will. A deliberate difference from PD2 needs a deviations row. JSON keys are case-sensitive.
- **Credit**: git history and the changelog line.
- **Today**: on a fork PR both `table-diff` and `unit` show red by design ([#901](https://github.com/Project-Resurrected/pd2-resurrected/issues/901)); it is not your fault. A maintainer runs `unit` and `pd2_diff` for you. A hosted tier that needs no game data is described in [docs/agents/ci-tiers.md](../agents/ci-tiers.md); it is switched on for pull requests in [#2525](https://github.com/Project-Resurrected/pd2-resurrected/issues/2525).

### Native plugins (C++)

- **Needs**: CMake, Visual Studio and the toolkit clone above (doctor `--capability plugin`); D2R only for the in-game check. Read [ADR 0004](../adr/0004-plugins-split-by-multiplayer-scope.md) and the plugin rules in [AGENTS.md](../../AGENTS.md).
- **First task**: ask in an issue first. A small start is one new rule, `plugin/core-rules/skill/<rule>.cpp`: one `.cpp` file with its install function and `PD2R_RULE` line; copy a neighbour in the same folder.
- **Validate**: Build the affected target and run the relevant [tool tests](../../CONTRIBUTING.md#setup). Reuse earlier game checks for unchanged behavior. A maintainer can verify a remaining gameplay gap for you. No per-event disk logging.
- **Credit**: git history and the changelog line.
