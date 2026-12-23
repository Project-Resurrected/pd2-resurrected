# pd2-resurrected: agent rules

Stable rules only; details live in the linked files. Toolkit paths are relative to `D2R_TOOLKIT`: always a
worktree at the `toolkit.version` pin. Toolkit main is only for pin bumps.
`py -3 -c "import sys, pathlib; sys.path.insert(0, 'tools'); import pd2_table; print(pd2_table.toolkit(pathlib.Path.cwd()))"` prints it.
`rg` skips huge data files (`.ignore`). Git: `git grep <text> -- ':!files/data/hd/texture_desc_cache.json' ':!files/data/hd/env/preset/pd2r25d'`

## Issues and PRs

- GitHub Issues via `gh`. Filing rules and labels: `docs/agents/issue-tracker.md`, `docs/agents/triage-labels.md`.
- `ready-for-agent` means approved: run it, even if the text still says "waiting for review".
- A PR body opens with `Closes #<n>` (or `Part of #<n>`). No issue yet: open one first.
- A PD2 bug we fix also gets `pd2-origin` and a row in `docs/pd2/origin-bugs.md`.
- Controller PRs update `docs/controller.md`; binds mirror PD2 or D2R native binds, never invented.
- Skip issues assigned to anyone but the owner (`synpoox`) or labelled `good first issue`/`help wanted`, unless handed out.
- Fork PRs to `next` run hosted CI after maintainer approval and merge directly after review of the current head.
  Follow [fork validation](docs/agents/fork-validation.md).

## Tests

- Run targeted local tests only. Choose named cases, files or build targets covering the change and its direct
  regressions. This applies to implementers, reviewers and orchestrators, including delegated work. Leave full
  suites to hosted CI. For docs, check affected links, examples and any tests that read the changed files.
- Push and open the PR as soon as the targeted checks pass. CI and review run at the same time; don't wait for one to start
  the other. Don't rerun a test or build that already passed on the same head.

## Merge gate

- PRs to `next` need both required GitHub-hosted checks, `hosted-table-diff` and `hosted-unit`, green on the final head and a
  MERGEABLE PR. The owner switches the `main` ruleset during the next promotion. See [CI tiers](docs/agents/ci-tiers.md).
- Review the latest commit while CI runs. Reuse earlier gameplay evidence for unchanged behavior across commits
  and merges. Only request a game check for a specific gap that targeted tests cannot cover. See
  [Game checks](docs/agents/maintainer.md#game-checks). Data-only edits in `files/data/` merge on review and CI.
- After merge, delete the branch on the remote and locally.

## Changelog

- Never edit `CHANGELOG.md` in a PR. Add `changelog.d/<issue>-<slug>.md`: one plain sentence, under ~100 chars
  (format: toolkit `templates/changelog.d/README.md`).

## Branches

- The development branch is `next` (`[project].default_branch` in `.d2r-project.toml`). Work branches from `origin/next`
  and targets it. `main` takes only release and hotfix promotions; agents never merge into, or arm auto-merge on, a PR
  targeting `main` (promotions are owner-merged only).
- `research/*`: findings fold into `docs/research` on `next`, then delete the branch (tag `archive/research/<name>` first
  if non-doc files stay off it).
- `pd2-import`: orphan branch of raw PD2 imports (ADR 0007). Never merge, never delete.

## Mod data

- `files/data/` tables are the source (ADR 0007). Edit the table or JSON there; never add a JSON patch.
- `install.ps1 -Data .` installs it. No `generated/` folder in a worktree.
- Fix generated output at its source (generator or table) and regenerate in the same PR. `merge/` is only for a PD2 re-import,
  except the id lists: a new row in a table with a `merge/ids-*.tsv` gets its line there in the same edit (`merge/README.md`).
- Say whether an id is PD2's or PD2R's (levels: `docs/features/map-system.md`). A PR that adds or moves ids gets a test
  that reads the committed tables and fails on a collision.
- **D2R JSON keys are case-sensitive.** Key `monsters.json` by the exact monstats `Id` (`hellbovineMap`); lower-case only
  where D2R's own file does (uniques, sets).
- Glossary: `GLOSSARY.md`. Decisions: `docs/adr/`. Shared local builds and extracts: `docs/agents/local-tools.md` (check it first).

## Plugin code

- New core-rules rule = one file `plugin/core-rules/skill/<rule>.cpp`: define `Install<Rule>(context, report, reportSize)`,
  end with `PD2R_RULE(Install<Rule>, <next free multiple of 10>)`. No other file changes.
- Item rules go in `plugin/core-rules/item/` and end with `PD2R_ITEM_RULE(Install<Rule>, <order>)` (`item/registry.h`),
  missile functions in `plugin/core-rules/missile/` (shared names: the folder's `shared.h`). Do not add to
  `plugin/core-rules/skill_functions.cpp`; never read it whole:
  `grep -n` the function, then read only that range.
- Use the PluginSDK (toolkit `third_party/PluginSDK`) before any native hook; hook D2R only when no service covers it,
  and say why in the code. Byte patches go through MutationService.
- D2R addresses resolve by unique byte signature (toolkit `shared/plugin-common` scanner), never a fixed RVA:
  `d2r::sig::<Name>`, ours in `plugin/common/pd2r_signatures.inc`. `test_layout.py` fails on a fixed one.
- When an install reaches a new entry, the build's `entry_uses_check` fails: run `tools/entry_uses.py` as it says.
- Plugins keep the ADR 0004 image check: on an unknown PE stamp they load, log it, and leave every part off.
- PD2 DLL row ids: look them up by name in `pd2-data/s14-alliance` raw tables, never in merged `files/data` or `pd2-import`.
- Odd or harsh ports read from static code need live PD2 evidence or the owner's OK before merge (#1914).
- No per-event disk logging (it kills FPS): remove or hot-gate test log lines before the PR.

## Maintainer rules (owner machine, game checks, lanes)

Reverse engineering, game checks, lane and model routing, worktree removal, offline-runner gate and owner-side merge steps:
[docs/agents/maintainer.md](docs/agents/maintainer.md). Agents follow them. Contributors start at [CONTRIBUTING.md](CONTRIBUTING.md).
