# CI tiers

`.github/workflows/hosted.yml` runs two checks on standard pull-request events, pushes to `next` or `main`, and manual
dispatch. The worker jobs use GitHub-hosted runners, a read-only token, the committed checkout and the public
`Project-Resurrected/d2rAI-toolkit` checkout at `toolkit.version`. GitHub's fork workflow approval policy applies to external
contributors. Independent review still applies, including review of changes to workflows, tests and reference fixtures.

| Check | Runner | Coverage |
|---|---|---|
| `hosted-table-diff` | Ubuntu | Portability scan, fixture verification, 93-table PD2 alpha parity and an offline build with stock D2R validation |
| `hosted-unit` | Ubuntu | Always reports and requires success from both Windows jobs |
| `hosted-python` | Windows | Python discovery and Ruff |
| `hosted-native` | Windows | Pinned PluginSDK, Release builds of every plugin and all CTests |

| Event or change | `hosted-table-diff` | `hosted-unit` |
|---|---|---|
| Code, data, plugin, tools or deviations | Scan portability, verify fixtures and run both validators | Both Windows jobs |
| Verified docs-only PR | Scan portability, verify fixtures and report explicit success | Both Windows jobs |
| Missing or invalid prerequisites | Fail on setup, fixture verification or validator error | Fail on setup, test or native error |
| External fork PR | Same PR merge-commit checks after GitHub workflow approval | Both Windows jobs |
| Push, dispatch, empty or ambiguous PR diff | Scan the full tree, verify fixtures and run both validators | Both Windows jobs |

A docs-only diff contains only Markdown, files under `docs/` or files under `changelog.d/`. Both
`docs/deviations.md` and the entire `docs/deviations/` directory are gate inputs. The shortcut verifies both parents
of the checked-out merge commit and examines both sides of any rename.

Portability scans use the pinned toolkit on every run. A PR with both expected merge parents can scan the changes
between the first parent and the checked-out merge tree when the canonical `hosted.yml` workflow succeeded on a push of
that exact base SHA to `next` or `main`. The lookup uses the public Actions API. The scan reads destination names and
full file contents, including binaries, so renames and copies are evaluated at their new paths. A missing or unavailable
successful run, scanner input changes, or ambiguous checkout details trigger a full scan. The same fallback applies
to pushes and manual dispatch. Fixture checks still run on every event.

The Windows jobs run independently. The `hosted-unit` check uses `always()` and fails if either result is anything
other than success, including a missing, cancelled or skipped job. The native job checks out `plugin/`,
`toolkit.version` and the few tools and tables the build and checks read (`sparse-checkout` in `hosted.yml`). The native
executables also use the pinned toolkit, SDK and source downloads. Two more CTests run Python tools:
`plugin_repro_check` checks every Release DLL for the `/Brepro` marker and embedded checkout paths, and
`entry_uses_check` checks each plugin's `entry_uses.inc`. The build allows two concurrent build projects and caps
MSVC at two processes per project. An empty CTest suite fails the build.

## Cutover in #3248

The active `next` ruleset (27018002) requires exactly **`hosted-table-diff`** and **`hosted-unit`** from GitHub Actions
(integration ID 15368). The legacy `gate.yml`, `tests.yml` and `gate-control.yml` workflows are retired on `next`, along
with the contributor-import and trusted-dispatch procedures.

### External fork trial for #3248

[PR #3240](https://github.com/Project-Resurrected/pd2-resurrected/pull/3240) from `RuffDood/pd2-resurrected` passed the
[hosted run](https://github.com/Project-Resurrected/pd2-resurrected/actions/runs/48913811978/attempts/2) in 7m 53s after approval.
The updated fork head was `968e90dd8047ef1b6ecb108def3f907d2fa90890`. Both jobs checked out merge commit
`c4bd7852e5078f13641a45d6fbbeef09183795b3` against base `7d5bc04d3a11144b889b5ca70f4992de7983429e`.

| Job | Conclusion | Elapsed | UTC on 2026-12-12 |
|---|---|---|---|
| [hosted-table-diff](https://github.com/Project-Resurrected/pd2-resurrected/actions/runs/48913811978/job/150435729487) | Success | 2m 52s | 01:35:50–01:38:42 |
| [hosted-unit](https://github.com/Project-Resurrected/pd2-resurrected/actions/runs/48913811978/job/150435729779) | Success | 7m 48s | 01:35:50–01:43:38 |

After the switch, GitHub reported both successes as required directly on the fork PR, without an import or trusted
dispatch. Only the `hosted` run was approved. PR #3240 stayed open with `mergeStateStatus: BLOCKED`,
`reviewDecision: CHANGES_REQUESTED` and three unresolved review threads.

### Next promotion to main

The `main` ruleset (28514209) still requires `table-diff` and `unit`. During the next promotion from `next` to `main`,
the owner switches that ruleset to the two hosted contexts after verifying both successful checks from app 15368
on the promotion PR and its exact `next` head. This also supplies the checks that `release-auto.yml` reads from the
promotion merge's second parent. Complete the promotion with the new requirements active. Keep the main-only
deployment policy and owner review for the `release` environment.

## Local and privileged checks

- Release preparation is manual, automatic release detection starts on pushes to `main`, and publish requires the
  protected release environment. The self-hosted runner's separate job-started hook rejects fork PR events.
- The hosted Python suite uses committed fixtures and inputs. Only the individual optional PD2-extract and local 2.5D
  cases listed by the hosted test runner may skip for their local-input reasons. Unexpected skips and a suite that runs
  no tests fail `hosted-unit`. See [Game checks](maintainer.md#game-checks) for gaps that require a game run.
- Locally, run only the affected test cases, files or build targets.
  See the [tool index](../../tools/README.md) for the offline reference and validator commands.

## Self-hosted runner consumers

| Workflow | Self-hosted jobs | Entry point |
|---|---|---|
| `release.yml` | `build` and `publish` on `self-hosted, windows, pd2r` | Manual `main` dispatch or reusable call from `release-auto.yml`. `build` validates and packages using installed game data and the pinned toolkit. `publish` uses the protected `release` environment and is skipped in a dry run. |
| `release-auto.yml` | Calls the same `build` and `publish` jobs in `release.yml` | Push to `main` with automatic publication enabled. The detection job is GitHub-hosted. |

`release-pr.yml` runs on GitHub-hosted runners. Keep the self-hosted runner service running for the release jobs
pending explicit owner approval of any future retirement. Keep fork workflow approval, the runner's job-started
guard and the `main`-only release environment with owner review.

## Migration verification

The [#3243 audit](https://github.com/Project-Resurrected/pd2-resurrected/issues/3243#issuecomment-7637908673) measured
`d039fcff` on Windows with Python 3.13.6 and toolkit `1d5a6a6`. The after column uses that toolkit pin and the
hosted [#3253 run](https://github.com/Project-Resurrected/pd2-resurrected/actions/runs/48910064215). Counts are collected / executed /
passed / failed / skipped. Suite times are runner times. Job times exclude the queue and include setup and cleanup.

| Measurement | #3243 baseline | Hosted migration |
|---|---|---|
| Windows PR Python | Trusted 776 / 760 / 760 / 0 / 16 in 68.471 s. Hosted 776 / 748 / 748 / 0 / 28 in 80.239 s. | 796 / 780 / 780 / 0 / 16 in 126.966 s. The strict skip guard adds two cases in #3248. |
| Ubuntu PR Python | 776 / 711 / 711 / 0 / 65 in 34.649 s. The extra 37 skips required Windows. | Windows is the single full discovery target. Ubuntu still runs portability, fixture verification and the two data validators. |
| Native CTest | 49 / 49 / 49 / 0 / 0. Trusted PR 10.85 s, hosted PR 9.42 s. | 49 / 49 / 49 / 0 / 0 in 9.30 s on Hosted Windows. Local pinned build plus tests took 185.31 s, including 11.71 s in CTest, versus 154.79 s including 11.82 s in the audit's matching-toolkit run. |
| Parity job | Trusted PR example 47 s workflow elapsed. Median 47 s across 27 successful PR runs. | `hosted-table-diff` 130 s, including 87 s for portability and 10 s for parity plus stock validation. Both checkouts and fixture verification also ran. |
| Unit job and workflow critical path | Trusted PR example 241 s workflow elapsed, median 259 s across 21 runs. The separate old hosted workflow took 364 s on the audit PR. | `hosted-unit` 449 s. Both hosted jobs completed within 453 s of workflow creation. This sample is slower than the audit PR. After retirement, one Python discovery and one native build replace the duplicated PR jobs. |
| Runtime registry | 97 registrations and 2,228 lines, zero game runs in the audit. | 15 registrations and 260 lines including the 45-line shared helper, verified by discovery. Game execution stays separate. |
| Reference and dependencies | Parity needed a stamped PD2 archive extract. Trusted unit and modkit needed D2R stock inputs and local caches. | Four committed compressed fixtures totaling 4,396,970 bytes plus a 2,774-byte manifest. GitHub runners fetch the public toolkit and PluginSDK pins and the pinned Python packages. The hosted PR jobs run without installed games, a private checkout, secrets or a persistent runner. |

The 16 hosted skips comprise five optional PD2-extract cases, six MXL lighting cases, three 2.5D stage cases, one S14
DS1 case and one Real-ESRGAN determinism case. Eleven of those also skip on the standard owner-machine run. The
previous 12 additional hosted skips now run against committed projections, including the HD chain and generator
comparisons, panel outputs, map tiles and art provenance. The [fixture coverage and refresh procedure](../process/upstream-reference-fixtures.md)
lists each case and explains how maintainers regenerate and reproduce the metadata from pinned local sources. Regular
PRs verify both checksums and inventories and compare the mod directly. Alpha still covers 93 tables with 0 open and
15,266 listed cells. The stock validation result remains 79 mod tables, 0 errors, 324 plugin findings and 204 warnings.

[The static consolidation](https://github.com/Project-Resurrected/pd2-resurrected/pull/3252) preserves missile key and trail checks,
teleport and rune contracts, map icons, stage and installer cases, and isolates the fake MXL import. Its expanded run
passed the previously failing LOD merge and sidecar assertions. [The runtime audit](https://github.com/Project-Resurrected/pd2-resurrected/pull/3249)
maps each retired registration to retained static or live evidence, or identifies the remaining observation gap. Eight
data contracts run in Python discovery. The remaining live checks use current probes and counters. For example, the
client missile count is observable while the server count remains outside that check. Native registration and plugin
reproducibility coverage remain in CTest.

For #3253, both jobs checked out merge commit `a7e8ef2` with PR head
`109e666b62e87ac16ef286804d119c64e5d2da62` and base `71b2de11061f1fe6ee52fdf7774fa3ed1c858dda`.
GitHub Actions app 15368 reported [hosted-table-diff](https://github.com/Project-Resurrected/pd2-resurrected/actions/runs/48910064215/job/150422838695)
and [hosted-unit](https://github.com/Project-Resurrected/pd2-resurrected/actions/runs/48910064215/job/150422839076) as successful.
Both hosted checks passed on the [push to `next` at `b6c511c7`](https://github.com/Project-Resurrected/pd2-resurrected/actions/runs/48911236143).
Verify both checks on the exact future promotion head before promoting it.

The table gate compares all 93 parity tables with [the per-table baseline](../../tools/hosted_parity.json).
For an intentional coverage change, check the named cells against the deviation list and update only the affected
table counts. Keep the keys sorted and include tables with zero covered cells. Run `python tools/hosted_parity.py`
to verify the counts. An uncovered difference still fails even when every count matches. The Python mutation cases
run the parity CLI with only the `skills` table selected. Negative checks exercise the real offline validators with
a changed Fire Bolt mana cell, an unresolved base monster
string, missing stock tables or banks, and missing, corrupt or stale-checksum fixtures. The hosted workflow tests also
exercise either validator exiting nonzero and ambiguous changes taking the full path. The unit result tests reject
unexpected skips and empty or entirely skipped discovery. CTest is configured to fail when no tests are registered.
