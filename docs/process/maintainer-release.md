# Maintainer build, import and release

Moved out of `CONTRIBUTING.md` (#2526; the pin note is condensed): these steps need the owner's PD2 install, self-hosted runner, tokens or launcher feed. Contributors do not need them; see [CONTRIBUTING.md](../../CONTRIBUTING.md).

## Toolkit pin

Bump the pin on purpose, in a commit named `chore: pin d2rAI-toolkit to <sha>`. `D2R_TOOLKIT_STRICT=1` makes a toolkit HEAD that differs from the pin an error (otherwise a warning).

## Updating D2RLoader

Before accepting any loader bump (including a patch within the supported series), compare the pause layouts PD2R
ships with the new loader's copies. The mod overrides these entire files, so upstream changes would otherwise be
masked (#3114).

1. Extract `data/global/ui/layouts/pauselayouthd.json` and
   `data/global/ui/layouts/controller/pauselayouthd.json` from the **new** loader's `d2rloader.mpq` into a scratch
   folder outside the repository. Keep the prior loader's extracted copies for an upstream-to-upstream diff.
2. Diff both new copies against the prior loader's copies and against the matching files under
   `files/data/global/ui/layouts/`. Review all loader-owned fields and widgets, including Recreate Game, background
   art, positions and controller navigation. If the prior copies are unavailable, review the full new-loader-to-mod diff.
3. If either upstream layout changed, re-derive that mod layout from the new loader's copy, then reapply only the
   Loot Filter integration from #3100: the `LootFilter` button with `PausePanelMessage:OpenLootFilter`, its placement
   and controller focus links. Preserve the new loader's other rows, artwork and behavior. Keep extracted loader
   assets out of Git; commit only the resulting mod layouts.
4. Run `python -m unittest discover -s tools/tests -p test_pause_loot_filter.py -v`. These focused checks cover the
   Loot Filter row, retained loader rows and controller focus; they do not compare against the new MPQ.
5. Record the loader version, MPQ SHA-256 and the comparison result for **each** layout in the bump PR, including
   unchanged results and any re-derived changes. Do not accept the bump until both comparisons are reviewed.

## Importing a new PD2 version

Only when PD2 releases a version; the PD2 install in `pd2-baseline.json` is needed. A PD2 frame with no HD art in
`merge/art/` needs [Real-ESRGAN](https://github.com/xinntao/Real-ESRGAN/releases) (`realesrgan-ncnn-vulkan`) in the
sibling `..\realesrgan-ncnn-vulkan` or named by `REALESRGAN`, and numpy and Pillow for skill icons.

1. Update `pd2-baseline.json`.
2. From the ticket-branch checkout (the `pd2-import` branch has no `tools/`), run `python tools/pd2_import.py --out <a worktree of the kept pd2-import branch>`, and commit it there. New `merge/art/` PNGs the run writes are committed on the ticket branch.
3. On a ticket branch from the development branch (`default_branch` in `.d2r-project.toml`), run `git diff --binary pd2-import~1 pd2-import | git apply --3way`.
4. Resolve the conflicts and run the gate. The PR diff is the import.

## Release PR

A release starts as a PR that only prepares it (#2447). Nothing in it tags, publishes or writes the launcher feed.

```bash
python tools/prepare_release.py --bump patch|minor|major|X.Y.Z[-suffix] [--no-packs] --dry-run   # the plan only
python tools/prepare_release.py --bump patch [--no-packs]                                           # edit the tree
```

It sets the version at every site (`mod.json` version and description, README status, the four
plugin versions in `plugin/CMakeLists.txt` and each `plugin.cpp`), folds `changelog.d/` into `CHANGELOG.md` under
`### <version> (<date>)` with the toolkit's fold (the fragments are deleted; the changelog keeps issue numbers), and
drafts the player notes `release/notes/<version>.md` (the only notes copy) without issue numbers or
links. Edit the draft in the PR: a rerun never overwrites them, and refuses launcher notes that carry `#<n>` or a link.
A keyword bumps the last published version (tag `v<version>` on origin); while `mod.json`'s version is still
unpublished, a rerun keeps it and folds newer fragments into the same section, so reruns are safe. A version that is
already tagged is refused. It also stages `dist/release-stage.toml` to check the package inputs.

The `release-pr` workflow (Actions > release-pr > Run workflow; `dry_run` is on by default) plans it in a read-only
job, then (not on a dry run) runs it on a `release/<version>` branch from `base` (default
`next`) and opens the PR. A rerun while that branch exists merges `base` into it and folds only the new fragments, so
edits made on the branch stay; it never force-pushes. A PR opened by the default `GITHUB_TOKEN` starts no CI: set the `RELEASE_PR_TOKEN` secret (a fine-grained token,
Contents and Pull requests: write on this repository) or close and reopen the PR. Add the release issue to its body.

**Release PR shape** (what #2448 detects): the release commit changes `mod.json`'s version to one with no tag yet, all
version sites agree with it, `CHANGELOG.md` has its `### <version> (` section, `changelog.d/` holds no fragment, and
`release/notes/<version>.md` exists without issue numbers or links. Its title is `chore(release): prepare PD2R
<version>` and the commit carries a `Release-Version: <version>` trailer, but detection reads the tree, not the
message: `python tools/prepare_release.py --detect <base> [--head <ref>]` prints the version or says why it is not a
release (exit 1), also when origin already has the tag `v<version>`. #2448 runs it only on `main` pushes, as
`--detect HEAD^1` on the promotion merge (checkout `fetch-depth: 2`, so the first parent is there; the tag check needs
`origin`). Its arguments and exit code stay as they are. A ticket merged after the preparation
leaves a fragment, so the promotion stops being a release until the PR is prepared again.

**Promotion (after the cutover).** The release PR squash-merges into `next`; the promotion PR `next` -> `main` merges
with a **merge commit** (never squash or rebase), so `main`'s first parent is the last release and the second is the
exact validated `next` commit. Its head SHA is the release candidate: a push to `next` changes it, and `--detect`
refuses it while fragments are pending. After the merge `next` fast-forwards to `main` (or a sync PR), which brings the
release metadata back. Repository settings and rulesets are #2449's; nothing here changes them.

## Release

The toolkit's `release/stage.py` packages the built mod (the whole build above, plus the plugins below) with
the toolkit's `release/package_release.py` and `release.toml`: `dist/PD2Resurrected-<version>.7z`, release notes with the changelog
section and the deviation list, and `SHA256SUMS`. It needs 7-Zip, and a `### <version> (<date>)` section in
`CHANGELOG.md` for mod.json's version: rename `### Unreleased` on release day.

```bash
python tools/prepare_release.py [--no-packs]   # dist/release-stage.toml (and the changelog seed)
python tools/release_precheck.py --config dist/release-stage.toml   # retired converter output; packs before launcher 0.2.0
python tools/release_precheck.py --cosmetics out/data   # cosmetics (#3543): or each staged mod folder, Standard and League
# --game: D2RLoader.exe there must be [d2rloader] version, its bytes are pinned in the manifest (#3119)
python <toolkit>/release/stage.py --config dist/release-stage.toml --game DIR --previous-manifest <last release's release-manifest.json URL> [--dry-run]
python <toolkit>/release/release_validate.py dist   # packs only: the launcher's validate-release (RESURRECTED_VALIDATE_RELEASE) on the whole set; github_release.py --assets runs it again at publish
```

**Packs (#2427).** `release.toml` `[packs]` splits the release into content-addressed packs (manifest schema 4,
toolkit `docs/release.md` "Content-addressed packs"): `core` (tables, strings, companion plugins, loader config: everything no
group matches), `filter-lookups` (the loot filter's tables and sounds), `layouts` (2.5D DS1s, presets, biome and vis JSON), `pd2-tiles` (PD2 DT1s), `shared-art`
(`model_lod_desc.bin` and the textures every 2.5D map uses), one `art-<act>-<tileset>` group per D2R tileset,
`art-pd2assets`, `art-floors` (per-map floors), `art-other` (a tileset not listed yet), `hd-ui`, `release-meta` (`d2rloader/metadata.json`, which carries the
version) and `plugins` (the four DLLs this repo builds, byte-reproducible: `tools/check_plugin_repro.py`, #2537). A group over 1 GiB
unpacked splits into `.1`, `.2`, ... A release uploads only the packs whose files changed; the others stay on the
release that first published them, so **never delete a published release**. Packs are content-addressed: a pack's URL
may be on any earlier release, and the launcher fetches only the packs that hold files it is missing or that changed,
so a player who skipped versions still downloads only what differs. `--dry-run` prints each pack, its size and
whether it is new or reused. `catalog.loader_versions` (#3119) pins the one supported D2RLoader build
(`release-rehearsal.md`, Loader). Packs need launcher 0.2.0 (`min_launcher_version`, never below 0.2.0 in the precheck);
until it is released the precheck refuses pack mode: run the workflow with `packs` off (`prepare_release.py --no-packs`
drops `[packs]`), which makes the old single 7z (schema 3, launcher 0.1.9) exactly as before #2427. A packs-off
release leaves `changelog.d/2427-content-packs.md` out of its notes and in the folder for the first pack release.
`complete_archive = true` in `[packs]` (owner choice) makes every pack release also ship the complete
`PD2Resurrected-<version>.7z` that the README's manual install unpacks: one more ~1.3 GB upload per release, which the
launcher never downloads. A manifest over 8 MiB is allowed (launcher 0.2.0 reads up to 64 MiB); the toolkit's packaging
only warns, since launchers 0.1.9 and older then show a refresh error for every product until they self-update.

**Before the first pack release (owner):** set the repository variable `RESURRECTED_VALIDATE_RELEASE` to the
launcher's validator. Build it from launcher tag `launcher-v0.2.1` or later (an older build refuses schema-4
manifests), in that checkout's `src-tauri` with `cargo build --locked --release --example validate-release`, and point
the variable at `src-tauri/target/release/examples/validate-release.exe` in that checkout. Keep the checkout: use the
exe where it was built rather than a copy, unless the launcher documents it as relocatable. With packs on, the build job (the toolkit's `release/release_validate.py`) and the publish job
(`github_release.py --assets`) both run it; packs-off runs do not use it.

**Death Summary (#3452).** Ship the reviewed binary from [d2r-tools #619](https://github.com/Project-Resurrected/d2r-tools/pull/619)
and its matching HD layout together. The tested build at `e63ea0b9` has the same tree as the upstream squash
`034bbab4`. Check both SHA-256 values in `companions/manifest.json` against the installed files and the packed
layout. Keep the DLL under `d2rloader/plugins/zz-death-recap.dll` after gameplay plugins, with both notices in
`licenses/death-recap/`. The old release ZIP shares a version string but contains a different DLL.

**Loot filter (#3446).** Check the reviewed project DLL against the manifest digest. The only installed
filter must be `d2rloader/plugins/loot-filter.dll` under the mod. Check both plugin folders. The filter reads
six tables and all sixteen project sound files under `data/`. Verify each managed copy against the packed
member before publication. The loader defaults travel with the project-maintained DPS Counter manifest entry.

Exercise both fresh install and upgrade on a disposable packed player build. Keep the disabled state, selected
profile, edited presets, custom JSON and sound preferences. Check manual rollback, native labels, both
inputs, pickup and restart. Require direct pickup of the indicated item before shipping.

**Launcher migration is a release blocker.** The development installer migrates the previous filter
settings. The launcher preserve list alone cannot rename a file or its TOML section. Before publishing,
verify Update and Repair from a previous installation with a nondefault profile and sound disabled.
Confirm the new filter reads those choices after restart and that exactly one filter loads.
Use the existing attribution and confirm permission independently for every asset.

**Packed MPQ size and standalone package (#3237).** After `stage.py`, the build job runs
`tools/standalone_package.py` on the complete 7z and `release-manifest.json`. It checks every file against the manifest,
packs `PD2Resurrected.mpq/` as one MPQ v1 (zlib, listfile, attributes), reads it back, and prints its exact size. At
3.75 GiB (4,026,531,840 bytes) or more the job fails, so nothing is published; v1 ends at 4 GiB. It writes
`dist/standalone/`: the manual and Nexus `PD2Resurrected-<version>-standalone.7z` with
[the install guide](../manual-install.md) inside as `INSTALL.md`, and its `SHA256SUMS`. The 7z's size is printed
separately. It is a workflow artifact only (`standalone`, 14 days), never a GitHub release asset: at full size it is
over GitHub's 2 GiB asset limit. Uploading it anywhere is a separate owner step. The runner needs StormLib at pin
`44ebfbfc109d` ([local tools](../agents/local-tools.md)); set the repository variable `PD2R_STORMLIB` when the DLL is
not under the runner user's profile. The packed layout needs plugins that read from the archive (#3235): do not hand
out the standalone 7z from a build without them.

The `release` workflow (Actions > release > Run workflow, from `main` only; untick `dry_run`, on by default, to
publish) runs the whole build and this script, then publishes a GitHub
release `v<version>` with the 7z, the notes and `SHA256SUMS`, marked Latest (a pre-release would not show on the
repository page). It fails if that version already has a release. It needs the PD2 install and D2R, so it runs
only on a self-hosted Windows runner with the labels `self-hosted, windows, pd2r` (Settings > Actions > Runners > New self-hosted runner;
add the `pd2r` label when `config.cmd` asks). That machine needs the PD2 install `pd2-baseline.json` pins, Python
3.13 with `py`, CMake and Visual Studio, and 7-Zip. Set these repository variables (Settings > Secrets and variables >
Actions > Variables): `PD2R_PD2_INSTALL`, the PD2 folder the gate extracts from; `PD2R_CACHE`, the runner's cache folder (the gate's extracts and the toolkit worktrees; unset, the runner's tool cache is used); `D2R_TOOLKIT`, the d2rAI-toolkit checkout (its `d2r-data/` cache is reused; each job runs against the commit `toolkit.version` pins, in its own worktree under `<PD2R_CACHE>\toolkit`, made by the toolkit `tools/ci_toolkit_pin.ps1` (run from the pinned commit by `.github/actions/pin-toolkit`), so the checkout itself is only fetched, never moved; the toolkit tests and the gate, `tests` and `release` workflows all run on this runner), and `D2R_GAME`, the
D2R folder. The repository is public, so Settings > Actions > General > "Fork pull request workflows from outside
collaborators" must stay on "Require approval for all external contributors": a fork's PR could otherwise edit a
workflow to run on this runner. Read a fork PR's workflow changes before approving its run. Each runner also needs the
job-started hook, the toolkit's `tools/ci_runner_guard.ps1` (set in its `.env`; install, refresh and verify: [Runner hook install and verify](../agents/fork-validation.md#runner-hook-install-and-verify)), which refuses fork PRs and any other untrusted run before
a step starts. See [fork validation](../agents/fork-validation.md) for the hook and workflow approval procedure and
[CI tiers](../agents/ci-tiers.md) for the remaining self-hosted consumers.


The release workflow also updates the shared launcher feed (Project-Resurrected/resurrected-launcher, release `catalog`): add the repository secret `LAUNCHER_FEED_TOKEN` (Settings > Secrets and variables > Actions > Secrets), a fine-grained token with Contents: read and write on this repository and on Project-Resurrected/resurrected-launcher. The release job uses it for both the release and the feed; if the feed step fails, the release is already public: rerun `github_release.py <version> --feed <dist>` (toolkit `docs/release.md`, Shared catalog feed).

`D2R_GAME_EXTRA_EXE`: a D2R.exe of the other supported build (3.4 if D2R_GAME is 3.3); the launcher manifest lists both (#1796). The release builds the 2.5D maps against whichever of the two is 3.4, because the shared cache is keyed on 3.4 (#2503).

## Automatic publication

`release-auto.yml` (#2448) publishes a promotion without a click: on a push to `refs/heads/main` (named, not the
default branch, so `next` as default cannot release) its `detect` job (GitHub-hosted, read-only) passes only when

- the pushed commit is a two-parent merge (a ticket squash merge or direct push is green and publishes nothing),
- `prepare_release.py --detect HEAD^1` accepts it (Release PR shape above; a merge into `main` that is not a release fails red),
- its tree equals its second parent's (exactly the validated `next` commit, nothing added by the merge),
- the version is newer than `HEAD^1`'s (a higher `MAJOR.MINOR.PATCH`, or the same one dropping its `-suffix`), or the same one
  when its release failed before the tag existed,
- tag `v<version>` does not exist on origin (a failed lookup refuses too), and
- `hosted-table-diff` and `hosted-unit` (GitHub Actions app 15368) both concluded `success` on the second parent, the
  promotion PR's exact head. Verify both jobs on its push to `next` before promoting the updated workflow. Until this
  workflow reaches `main`, automatic release detection there still reads `table-diff` and `unit`.

Then it calls `release.yml` on that exact commit (`github.sha` of the push): build, package and validate, and only if
all pass the `publish` job tags, releases (draft, verify, public) and merges the launcher feed last. `publish` runs in
the `release` environment and runs only for a manual dispatch or a call from `release-auto.yml` on `main`; `build`
never sees `LAUNCHER_FEED_TOKEN`. `publish` refuses an existing tag again on its own (only a 404 counts as no tag).
Both workflows share the `release` concurrency group, so one release runs at a time. GitHub keeps only the newest
*pending* run per group: if two promotions land while a release runs, the older pending one is cancelled. Promotions
are owner-merged one at a time, so this should not happen; if it does, publish the cancelled version by hand.

**Switch** (repository variable `AUTO_PUBLISH`, Settings > Secrets and variables > Actions > Variables):
unset or any other value, nothing runs (as shipped); `dry-run`, detect, build, package and validate a real promotion
but never publish; `1`, publish. **Off:** delete the variable (or set it to `dry-run`), or
`gh workflow disable release-auto.yml`. Either leaves `release.yml`'s manual dispatch as the recovery path.

**Activation (owner, #2449; nothing here changes settings):**

1. Create the `release` environment before this workflow first runs (a job naming a missing environment makes an
   unprotected one): deployment branches "Selected branches and tags", branch `main`, no tag pattern; required reviewer
   the owner, with "prevent self-review" off (one account runs and approves). Copy `LAUNCHER_FEED_TOKEN` into it.
2. Dispatch `release` by hand from `main` with `dry_run` on: build and package pass, `publish` is skipped. Dispatch it
   from `next`: `build` is skipped.
3. Set `AUTO_PUBLISH=dry-run`; on the next promotion merge the run detects the version and builds, `publish` is
   skipped. A squash merge into `main` (before the `main release` ruleset) shows `detect` green with "nothing to publish".
4. Set `AUTO_PUBLISH=1` for the first real promotion (#2450), then delete the repo-level secret per the cutover plan.

**Retry and partial publication.** Nothing is tagged before `build` passes, so a failed build or validation is rerun
with "Re-run all jobs". A failed `publish` before the release is public leaves a draft and no tag: "Re-run failed jobs"
reuses the draft. When a fix is needed, merge it into `next`, prepare again if it brought a fragment (the version stays) and
promote again; a draft left by the earlier commit stops that publication, so delete it. Once public, the tag exists and every rerun refuses it; if only the feed merge failed, run
`github_release.py <version> --feed <dist>` (Release, above). Never rerun with a bumped version to get past a refused tag.
