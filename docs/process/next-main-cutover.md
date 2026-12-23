# next/main cutover plan

Audit and runbook for [#2445](https://github.com/Project-Resurrected/pd2-resurrected/issues/2445) (epic [#2444](https://github.com/Project-Resurrected/pd2-resurrected/issues/2444)).
After cutover, `next` is the default development branch; `main` takes only owner-approved release and hotfix promotions.
Nothing here is live: no branch, ruleset, default-branch or publishing change is made before the owner approves #2449.

## Baseline (2026-12-01)

| Item | Value |
|---|---|
| `origin/main` head | `80d6cb3d` (#2576, 2.5D cache default) |
| Latest release | `v0.3.1-alpha` = `54d2b0b8` (Latest, published 2026-12-01); `v0.3.0-alpha` = `1804444d`; both are ancestors of main |
| CI on `80d6cb3d` | `table-diff` success; `unit` still running when recorded |
| CI on `54d2b0b8` | `table-diff`, `unit`, release `build` and `publish`: all success |
| Open PRs (all into `main`) | #2575 (this plan), #2577 (#2446 branch-aware CI), #2578 |

The cutover baseline is the main head once lanes drain, re-recorded in #2449 on the day with a green `table-diff` for its data.
`next` is created at exactly that SHA, so both branches start identical and no history is rewritten.

## Current settings (read-only inventory)

| Setting | Now | Cutover impact |
|---|---|---|
| Default branch | `main` | Flip to `next` in #2449 |
| Classic branch protection on `main` | none (404) | none |
| Ruleset `table diff` (27018002) | `~DEFAULT_BRANCH`: no deletion, no force push, required `table-diff` + `unit`; admin role bypass | **Follows the default**: after the flip it guards `next` and `main` loses its required checks. Needs an explicit `main` ruleset first |
| Ruleset `Rule` (26579812) | deletion + non-fast-forward, `include: []` | Targets no branch (inert). Delete or give it real targets |
| Merge methods | squash, merge commit **and rebase all on** (merge commit and rebase were off at the first audit; turned on during this session without a recorded owner approval: #2449 confirms with the owner) | Merge commits are what promotion needs (proposal 3 done); rebase-merge must go off (proposal 3b) |
| `delete_branch_on_merge` | on | A `next` -> `main` PR must not delete `next`: the `next` deletion rule must exist before the first promotion (`next` is also the default then, which GitHub never deletes); step 7 checks it |
| `allow_auto_merge` | on | An auto-merge armed on a `next` -> `main` PR would promote unattended: see Promotion gate |
| Collaborators | `synpoox` only, admin; lanes use this account | A ruleset `always` bypass or a required review cannot tell an agent from the owner |
| Environments | none | `LAUNCHER_FEED_TOKEN` is a repo secret: any same-repo branch's workflow can read it and publish |
| Tag rulesets | none (both rulesets target branches) | Any push can create, move or delete a `v*` tag |
| Remote branches | `main`, `pd2-import` (orphan, keep), 7 `ticket/*`, 2 `fix/*`, 2 `docs/*`, `chore/fold-0.3.1-alpha`, `ticket/2572-release-0.3.1`, `handoff/orchestrator-2026-11-30` | Unmerged ones rebase or retarget onto `next` |
| Local worktrees | ~30, many `prunable` scratch review trees | Prune via toolkit `tools/worktree_remove.ps1`; live lanes rebase onto `origin/next` |

## Audit: what assumes `main`

| File | Assumption | Change | Ticket |
|---|---|---|---|
| `gate.yml` (retired on `next` in #3248) | `push: branches: [main]`; concurrency group literal `'main'` | dev branch in both | #2446 |
| `tests.yml` (retired on `next` in #3248) | `push: branches: [main]` | add `next` | #2446 |
| `gate-control.yml` (retired on `next` in #3248) | comments name main's ruleset | wording only | #2446 |
| `.github/workflows/release.yml` | runs only from `default_branch`; `publish` reads repo secret `LAUNCHER_FEED_TOKEN` | **Before the flip**: pin to `main` and bind `publish` to the `release` environment (see Publish lockdown); add the promotion trigger | #2448 (workflow), #2449 (settings) |
| `.github/workflows/hosted.yml` | dispatch only | pull requests and dispatch, optional at the initial cutover | #2525 |
| `AGENTS.md` | research findings fold "on main" | "on the development branch" | #2446 |
| `CONTRIBUTING.md` | "branch from `main`" (2x) | `next` | #2446 |
| `docs/agents/game-slots.md`, `maintainer.md` | "main" as the integrated branch | `next` where it means development | #2446 |
| `docs/agents/game-check.md:39` | d2r-test-harness `origin/main` | none: the harness repo's own branch | - |
| `docs/process/maintainer-release.md` | PD2 import "on a ticket branch from main"; release steps on main | import from `next`; release via promotion | #2446 (import), #2447 (prep), #2448 (publish) |
| `tools/pd2_import.py` docstring (L9-10) | apply the import "on a ticket branch from main" | from `next`, as the row above | #2446 |
| `tools/prepare_release.py`, `release.toml`, `changelog.d/` fold | prepares and folds on main | release PR prepared on `next`; metadata stays on `next` | #2447 |
| `.github/ISSUE_TEMPLATE/config.yml` | `blob/main/CONTRIBUTING.md` link | keep (stable docs) or `next`: owner call | #2446 |
| `tools/pd2_merge.py` | doc comment: CI scope `main` | pd2r gate sets no scope; wording only | #2446 |
| Toolkit `hooks/stale_branch.sh` (+ test) | SessionStart warns when HEAD lacks `origin/main` | read the project's development branch; false warnings once `main` has promotion merges `next` lacks | #2446 (toolkit side) |
| Toolkit `tools/worktree_remove.ps1` | `-DeleteBranch` checks ancestry of `origin/main` | development branch (falls back to merged-PR check today, so safe but noisy) | #2446 (toolkit side) |
| Toolkit `modkit/lane.py`, `templates/d2r-project.example.toml` | `default_branch` already configurable, default `main` | PD2R sets `next` in its project config; other projects unchanged | #2446 |
| Toolkit `docs/ai-workflow.md`, `README.md` | lanes start from `origin/main`, squash into main | name "the development branch" | #2446 (toolkit side) |
| Toolkit `templates/workflows/{gate,tests,release}.yml` | `branches: [main]`, default-branch release guard | parameterize; keep `main` default | #2446 / #2448 (toolkit side) |
| Toolkit `shared/classic_import/cache.py` | CI scope regex `main\|pr-N` | allow the dev branch scope if PD2R adopts scopes | #2446 (low) |
| Toolkit `tools/check_public.py` | `origin/HEAD` first, then `origin/main` | none: follows the default | - |
| Rulesets, default branch, merge methods | as above | proposals below | #2449, #2525 |
| Launcher feed (`Project-Resurrected/resurrected-launcher`) | written by `release.yml` publish via `LAUNCHER_FEED_TOKEN` | no branch reference; only fed from `main` promotions | #2448 |

## Branch model

- Tickets: `ticket/<n>-<slug>` from `origin/next`, squash-merged into `next` (unchanged gates: `table-diff`, `unit`, review, game check).
- Release: #2447 prepares version + changelog fold as a squash PR into `next`; the release PR `next` -> `main` merges
  with a **merge commit** (no squash, no rebase), so `main` gains one merge commit whose tree equals the validated `next` SHA.
- Hotfix: `hotfix/<n>-<slug>` from `main`, PR into `main` (merge commit), then a `main` -> `next` sync PR (merge commit).
- After a promotion, `next` lacks only the promotion merge commit. That is harmless (the next promotion merges cleanly), so
  there is no fast-forward (a direct push, which the `next` PR rule refuses); the toolkit stale-branch hook must not warn about it (#2446).
- `next` allows `merge` only for `main` -> `next` sync PRs; ticket PRs stay squash by convention (agents squash-merge), not by rule.
- `pd2-import` stays an isolated orphan branch; never merged, never deleted.

## Publish lockdown (#2448 workflow, #2449 settings)

A guard `if:` lives in the dispatched ref's own `release.yml`, so it does not stop an edited copy on another branch. Fail closed:

- A `release` environment, deployment branches "Selected branches and tags": branch pattern `main`, **no** tag pattern
  (a tag pattern would let a dispatch from a tag deploy); required reviewer: the owner. Copy `LAUNCHER_FEED_TOKEN` into it,
  bind the `publish` job to `environment: release`, and delete the repo secret only after step 7 passes.
- A tag ruleset on `refs/tags/v*`: creation, update and deletion restricted. `publish` creates the tag with
  `LAUNCHER_FEED_TOKEN` (a `synpoox` PAT), so that identity must be in the bypass list (admin role or user actor, `always`).

## Promotion gate

Agents run as the same admin `synpoox` account as the owner. So the environment reviewer, the `pull_request` bypass and
any required review **cannot** tell an agent from the owner: each only adds a deliberate step that one account can take.

- The only separation today is the agent rule (AGENTS.md / orchestrator, #2446): agents never merge into `main`, never arm
  auto-merge on a PR into `main`, and never approve a `release` deployment.
- Defence in depth: `main release` ruleset with bypass mode `pull_request` (no direct push), the `release` environment
  reviewer, and `allow_auto_merge` kept on for `next` under the agent rule or turned off (owner call).
- Hard fix (owner decision): a second, non-admin identity for lanes (a machine user or GitHub App with write on the repo,
  not admin, not in any bypass list, not a `release` reviewer). Then the `main` ruleset and the environment reviewer
  really exclude agents.

## Ruleset proposals (owner applies in #2449)

Export first (step 0), stripped of read-only fields so it can be re-sent:
`gh api repos/Project-Resurrected/pd2-resurrected/rulesets/<id> --jq '{name,target,enforcement,conditions,rules,bypass_actors}' > ruleset-<id>.json`
for every ruleset, and `gh api repos/Project-Resurrected/pd2-resurrected --jq '{allow_merge_commit,allow_rebase_merge,allow_squash_merge,allow_auto_merge,delete_branch_on_merge}' > repo-settings.json`.

1. New ruleset `main release`: include `refs/heads/main`; deletion, non-fast-forward, required `table-diff` + `unit`,
   pull request required, allowed merge method `merge` only; bypass: admin role, mode `pull_request`.
2. Edit `table diff` (stays `~DEFAULT_BRANCH`, so it covers `next` after the flip): add a pull-request rule with allowed
   methods `squash` and `merge` (merge only for sync PRs).
3. Repository: merge commits on (`allow_merge_commit: true`). **Already on** (see inventory); it must stay on before 1,
   since a merge-only rule with merge commits off blocks every merge into `main`.
3b. Repository: rebase-merge off (`allow_rebase_merge: false`); no flow uses it, and it would drop promotion ancestry.
4. Delete or retarget the inert `Rule` ruleset.
5. The `release` environment, the secret move and the `v*` tag ruleset (Publish lockdown).
6. Fork-PR exact-SHA trusted validation was introduced in #2525 and superseded by hosted validation in #3248.
   The runner guard hook stays active. See [CI tiers](../agents/ci-tiers.md) for the current requirements.

## Runbook (#2449, one maintenance window)

| Step | Action | Rollback |
|---|---|---|
| 0 | Drain lanes; no PR open (or a retarget list made); record the final `origin/main` SHA and its green CI; export rulesets and the repo settings | nothing changed |
| 1 | Proposal 5: create the `release` environment, copy `LAUNCHER_FEED_TOKEN` into it (repo secret kept until step 7), add the `v*` tag ruleset. First, so nothing that names `environment: release` runs before it exists (GitHub would create it unprotected) | delete the environment; `gh api -X DELETE .../rulesets/<tag ruleset id>`; the repo secret is still there |
| 2 | Merge #2448 (`release.yml` pinned to `main`, `environment: release`; `release-auto.yml` inert while `PD2R_AUTO_PUBLISH` is unset) | revert the PRs |
| 3 | `git push origin <baseline-sha>:refs/heads/next` | `git push origin :next` (no ruleset covers `next` yet); main untouched |
| 4 | Check proposal 3 still holds, apply 3b, then 1 (`main release`), then 4 (`Rule`) | `gh api -X DELETE .../rulesets/<main release id>`; re-create `Rule` with `gh api -X POST .../rulesets --input ruleset-26579812.json` (new id); restore the merge settings from `repo-settings.json` (`gh api -X PATCH repos/Project-Resurrected/pd2-resurrected --input repo-settings.json`) |
| 5 | Set default branch to `next` (`table diff` now guards `next`); apply proposal 2; check a dry PR into `next` gets required checks | default back to `main`; `gh api -X PUT .../rulesets/27018002 --input ruleset-27018002.json`. **Cut-off**: plain rollback only before the first PR merges into `next`; after that, merge `next` -> `main` by PR first |
| 6 | Retarget open PRs: `gh pr edit <n> --base next`; lanes rebase onto `origin/next`; prune stale worktrees with `worktree_remove.ps1` | `gh pr edit <n> --base main` (same cut-off as step 5) |
| 7 | Verify: a ticket PR into `next` publishes nothing; `release.yml` from `next` cannot reach the `release` environment; `main` refuses squash and direct push; a throwaway PR from a branch under a deletion rule keeps its branch with auto-delete on; the tag ruleset lets the `LAUNCHER_FEED_TOKEN` identity create and delete a throwaway tag (`gh api -X POST repos/Project-Resurrected/pd2-resurrected/git/refs -f ref=refs/tags/v0.0.0-ruleset-check -f sha=<main sha>`, then `gh api -X DELETE .../git/refs/tags/v0.0.0-ruleset-check`, both with that token; a `release.yml` dry run never tags). Then delete the repo-level `LAUNCHER_FEED_TOKEN` | steps above (re-adding the repo secret needs a re-issued token) |
| 8 | Enable automatic publication (#2448): `PD2R_AUTO_PUBLISH=dry-run` until a promotion's dry run passes, then `1`; first real release is #2450 | off switch: delete the variable or `gh workflow disable release-auto.yml`; `release.yml`'s manual dispatch (the recovery path) stays |

No step rewrites history on `main` or `next`.

## Owner approvals needed

1. The baseline SHA on cutover day.
2. Promotion by merge commit; confirm the merge-commit and rebase-merge settings changed during this session (no recorded approval), and turning rebase-merge off.
3. Hotfix flow (merge into `main`, sync PR back to `next`).
4. Ruleset proposals 1-4 and the default-branch flip, in one maintenance window.
5. Whether the issue-form link and public docs links point at `main` (stable) or `next`.
6. Turning on automatic publication after #2448's dry runs.
7. The `release` environment (`main` only, owner reviewer), moving `LAUNCHER_FEED_TOKEN` into it, and the `v*` tag ruleset.
8. The promotion gate: `pull_request` bypass on `main`, the agent rule (no merge, auto-merge or deployment approval into `main`), and the `allow_auto_merge` policy.
9. Whether lanes move to a second, non-admin identity (the hard fix for agent/owner separation).
