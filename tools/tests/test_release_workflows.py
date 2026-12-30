"""Static guards of the publishing workflows (#2448): only a validated promotion merge on main may publish."""
import re
import unittest
from pathlib import Path

WORKFLOWS = Path(__file__).resolve().parents[2] / ".github" / "workflows"
# by hand, or called by release-auto.yml on main (workflow_ref names the caller): no other trigger may build or publish
EVENTS = ("(github.event_name == 'workflow_dispatch' || (github.event_name == 'push' && github.workflow_ref == "
          "format('{0}/.github/workflows/release-auto.yml@refs/heads/main', github.repository)))")


def job(text: str, name: str) -> str:
    """The lines of one job (2-space key under jobs:) up to the next job."""
    m = re.search(rf"^  {name}:\n(.*?)(?=^  [\w-]+:\n|\Z)", text.split("\njobs:\n", 1)[1], re.M | re.S)
    if not m:
        raise AssertionError(f"no job {name}")
    return m.group(1)


def triggers(text: str) -> str:
    return text.split("\non:\n", 1)[1].split("\npermissions:", 1)[0]


class ReleaseWorkflowTests(unittest.TestCase):
    release = (WORKFLOWS / "release.yml").read_text(encoding="utf-8")
    auto = (WORKFLOWS / "release-auto.yml").read_text(encoding="utf-8")

    def test_release_runs_by_hand_or_call_only_from_main_by_name(self):
        self.assertEqual(re.findall(r"^  (\w+):", triggers(self.release), re.M), ["workflow_dispatch", "workflow_call"])
        build = job(self.release, "build")
        self.assertIn(f"if: github.ref == 'refs/heads/main' && {EVENTS}\n", build)
        self.assertNotIn("default_branch", self.release)

    def test_dry_run_defaults_on_and_skips_the_whole_publish_job(self):
        for kind in ("workflow_dispatch", "workflow_call"):
            block = triggers(self.release).split(f"  {kind}:", 1)[1]
            self.assertRegex(block, r"dry_run:\n(?:\s+\w+: .*\n)*?\s+default: true")
        publish = job(self.release, "publish")
        self.assertIn(f"if: ${{{{ !inputs.dry_run && github.ref == 'refs/heads/main' && {EVENTS} }}}}\n", publish)
        self.assertRegex(publish, r"^    needs: build\n")
        self.assertIn("environment: release", publish)
        # only publish reads a secret; build has a read-only token
        self.assertEqual(self.release.count("secrets."), publish.count("secrets."))
        self.assertIn("secrets.LAUNCHER_FEED_TOKEN", publish)
        self.assertIn("contents: read", job(self.release, "build"))
        self.assertIn("permissions:\n  contents: read\n", self.release)

    def test_the_packed_size_check_gates_the_build_and_publish_never_sees_its_archive(self):
        build, publish = job(self.release, "build"), job(self.release, "publish")
        self.assertLess(build.index("tools/standalone_package.py"), build.index("name: release\n"))
        self.assertNotIn("standalone", publish)

    def test_publish_refuses_an_existing_tag_and_a_failed_lookup(self):
        publish = job(self.release, "publish")
        self.assertIn("if ($code -eq 0) { throw", publish)
        self.assertIn("if ($out -notmatch 'HTTP 404') { throw", publish)
        self.assertLess(publish.index("if ($draft -and $draft -ne $env:GITHUB_SHA) { throw"),
                        publish.index("release\\github_release.py"))
        # the refusal points to the doc's recovery path, never to a version bump (#2589)
        refusal = re.search(r'if \(\$code -eq 0\) \{ throw "([^"]*)"', publish).group(1)
        self.assertIn("never bump", refusal)
        self.assertIn("docs/process/maintainer-release.md, Retry and partial publication", refusal)
        doc = (WORKFLOWS.parents[1] / "docs" / "process" / "maintainer-release.md").read_text(encoding="utf-8")
        self.assertIn("**Retry and partial publication.**", doc)
        self.assertIn("Never rerun with a bumped version to get past a refused tag.", doc)

    def test_release_pr_base_defaults_to_next(self):
        text = (WORKFLOWS / "release-pr.yml").read_text(encoding="utf-8")
        self.assertEqual(re.findall(r"^  (\w+):", triggers(text), re.M), ["workflow_dispatch"])
        self.assertRegex(triggers(text), r"\n      base:\n(?:        \w+: .*\n)*?        default: next\n")

    def test_auto_publish_is_push_to_main_only_and_off_until_the_variable(self):
        self.assertEqual(triggers(self.auto).strip(), "push:\n    branches: [main]")
        detect = job(self.auto, "detect")
        self.assertIn("if: github.event_name == 'push' && github.ref == 'refs/heads/main' && "
                      "(vars.AUTO_PUBLISH == '1' || vars.AUTO_PUBLISH == 'dry-run')", detect)
        call = job(self.auto, "release")
        self.assertIn("if: needs.detect.outputs.release == 'true'", call)
        self.assertIn("uses: ./.github/workflows/release.yml", call)
        # anything but exactly "1" is a dry run
        self.assertIn("dry_run: ${{ vars.AUTO_PUBLISH != '1' }}", call)
        self.assertNotIn("workflow_dispatch", self.auto)   # the manual path stays in release.yml
        self.assertIn("\npermissions:\n  contents: read\n", self.auto)
        self.assertNotIn("write", detect)
        # secrets reach only the called release workflow (where only publish reads them)
        self.assertEqual(self.auto.count("secrets"), 1)
        self.assertIn("secrets: inherit", call)

    def test_detect_requires_a_validated_two_parent_promotion(self):
        detect = job(self.auto, "detect")
        for guard in ('[ "$(git rev-parse HEAD)" = "$GITHUB_SHA" ]',
                      '"$(git rev-list --parents -n 1 HEAD | wc -w)" -ne 3',
                      "python tools/prepare_release.py --detect HEAD^1) || fail",
                      "\"$(git rev-parse 'HEAD^{tree}')\" = \"$(git rev-parse 'HEAD^2^{tree}')\" ] || fail",
                      "sys.exit(key(\"HEAD\") < key(\"HEAD^1\"))' || fail",
                      'rc=0; git ls-remote --exit-code --tags origin "refs/tags/v$v" > /dev/null || rc=$?',
                      '[ "$rc" -eq 2 ] || fail',
                      "for check in hosted-table-diff hosted-unit; do",
                      "commits/$head2/check-runs?check_name=$check&app_id=15368",
                      'select(.app.slug == "github-actions")',
                      'length > 0 and all(. == "success")',
                      '[ "$ok" = true ] || fail'):
            self.assertIn(guard, detect)
        # only a validated release sets release=true, at the very end
        self.assertEqual(detect.count("release=true"), 1)
        self.assertLess(detect.index("check_name=$check"), detect.index("release=true"))


if __name__ == "__main__":
    unittest.main()
