# Fork PR validation

The `next` ruleset (27018002) requires `hosted-table-diff` and `hosted-unit` from GitHub Actions (integration ID 15368).
Both jobs run on GitHub-hosted runners against the fork PR's merge commit. See the [#3248 external fork trial](ci-tiers.md#external-fork-trial-for-3248).

## Direct validation and merge

1. Record the fork PR's current head SHA and get independent review of that SHA. Read the full changes to workflows,
   scripts and other files the workflow runs, including tests and the toolkit pin, before approving the run. Verify
   that both named jobs still perform the required validation with read-only permissions on GitHub-hosted runners.
2. Approve the `hosted` PR run if GitHub requests approval. Verify both checks conclude `success` from GitHub Actions.
   Check the checkout log against the PR's current merge commit and its base and head parents. Each new fork head
   requires fresh review and any new GitHub workflow approval.
3. Wait for GitHub to allow the merge. Squash-merge the reviewed head with
   `gh pr merge <n> --repo Project-Resurrected/pd2-resurrected --squash --match-head-commit <sha>` and preserve contributor credit.
   The original fork PR carries the checks and the merge.

## Release runner isolation

Fork workflows use the PR's definition. Maintainers review any change that could redirect a job to a different
runner or publish a successful check under a required name. The runner's job-started hook independently refuses
fork PR events before any step. It lives outside the checkout on the owner's machine. Release jobs use
`release.yml` on the self-hosted runner, manually or via the main-only `release-auto.yml` workflow.
The job-started hook and the protected `release` environment stay in place.

## Owner settings

| Setting | Active policy |
|---|---|
| External contributor workflow approval | Require approval for all external contributors (`all_external_contributors`). Verify with `gh api repos/Project-Resurrected/pd2-resurrected/actions/permissions/fork-pr-contributor-approval`. |
| Runner job-started hook | Each runner sets `ACTIONS_RUNNER_HOOK_JOB_STARTED` outside its checkout. The hook allows the configured repository's push, workflow dispatch and same-repository PR events and fails closed for unreadable payloads or fork PRs. |
| Default workflow permissions | Read-only (`read`), with Actions PR creation and approval disabled (`false`). Verify with `gh api repos/Project-Resurrected/pd2-resurrected/actions/permissions/workflow`. |
| Required checks | Ruleset 27018002 requires both hosted jobs on `next`. The owner switches `main` ruleset 28514209 during the next promotion. See [CI tiers](ci-tiers.md#next-promotion-to-main). |

The runner hook deployed on 2026-12-01 was the original repository copy. It guards release runs. The pinned toolkit
copy also rejects a non-string head repository name. Refresh the deployed hook using the owner procedure below.

### Runner hook install and verify

Owner only, on each runner machine; no PR or agent changes the deployed hook. The hook is the toolkit's `tools/ci_runner_guard.ps1`
at the `toolkit.version` pin, with this repository as its only allowed repository.

Install or refresh, in Git Bash from a checkout of `next`, with `TK` a d2rAI-toolkit checkout that has fetched the pin.
The hook is written byte for byte from the pinned commit, and nothing is replaced unless every step succeeds:

```
pin=$(grep -xE '[0-9a-f]{40}' toolkit.version) && git -C "$TK" show "$pin:./tools/ci_runner_guard.ps1" > /c/pd2r-runner-hook/ci_runner_guard.ps1.new &&
  test -s /c/pd2r-runner-hook/ci_runner_guard.ps1.new && printf 'Project-Resurrected/pd2-resurrected\n' > /c/pd2r-runner-hook/ci_runner_guard.repos &&
  mv -f /c/pd2r-runner-hook/ci_runner_guard.ps1.new /c/pd2r-runner-hook/ci_runner_guard.ps1 &&
  git -C "$TK" show "$pin:./tools/ci_runner_guard.ps1" | cmp - /c/pd2r-runner-hook/ci_runner_guard.ps1 && echo "hook installed at $pin"
```

`ci_runner_guard.repos` is required: the runner starts the hook without arguments, and without the file the hook
refuses every job. A first install also adds `ACTIONS_RUNNER_HOOK_JOB_STARTED=C:\pd2r-runner-hook\ci_runner_guard.ps1`
to each runner's `.env` and restarts its service; a refresh needs neither.

Verify locally, in PowerShell on the runner machine. Trusted runs must print `exit 0`, everything else `exit 1`:

```
$hook = 'C:\pd2r-runner-hook\ci_runner_guard.ps1'; $ev = Join-Path $env:TEMP 'guard-event.json'
function Test-Hook([string]$eventName, [string]$head, [string]$repo = 'Project-Resurrected/pd2-resurrected') {
    Remove-Item -LiteralPath $ev -ErrorAction SilentlyContinue
    if ($head) { @{ pull_request = @{ head = @{ repo = @{ full_name = $head } } } } | ConvertTo-Json -Depth 5 | Set-Content -Encoding UTF8 $ev }
    $env:GITHUB_REPOSITORY = $repo; $env:GITHUB_EVENT_NAME = $eventName; $env:GITHUB_EVENT_PATH = $ev
    powershell -NoProfile -ExecutionPolicy Bypass -File $hook | Out-Null
    "{0,-20} {1,-26} {2,-26} exit {3}" -f $eventName, $head, $repo, $LASTEXITCODE
}
Test-Hook push; Test-Hook workflow_dispatch; Test-Hook pull_request Project-Resurrected/pd2-resurrected            # exit 0
Test-Hook pull_request someone/pd2-resurrected; Test-Hook pull_request; Test-Hook pull_request_target Project-Resurrected/pd2-resurrected
Test-Hook workflow_run; Test-Hook push '' someone/pd2-resurrected                                       # exit 1
```

Verify the hook in the "Set up runner" step of an authorized `release.yml` dry run from `main`. The runner's
`_diag\Worker_*.log` records it too.
