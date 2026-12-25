"""Hosted gate wiring and docs-only behavior on synthetic PR merge commits."""
import contextlib
import io
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock, patch

import yaml

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import hosted_portability  # noqa: E402
import hosted_unit  # noqa: E402
import pd2_table  # noqa: E402

FILE = ROOT / ".github/workflows/hosted.yml"
WORKFLOW = yaml.load(FILE.read_text("utf-8"), Loader=yaml.BaseLoader)
JOBS = WORKFLOW["jobs"]
WORKERS = ("hosted-python", "hosted-native")


class HostedWorkflow(unittest.TestCase):
    def test_checks_always_report_on_prs_including_forks(self):
        self.assertEqual(WORKFLOW["on"], {
            "pull_request": "", "push": {"branches": ["main", "next"]}, "workflow_dispatch": "",
        })
        self.assertEqual(set(JOBS), {"hosted-table-diff", "hosted-unit", *WORKERS})
        for name, job in JOBS.items():
            with self.subTest(job=name):
                self.assertTrue({"strategy", "continue-on-error"}.isdisjoint(job))
                if name != "hosted-unit":
                    self.assertTrue({"needs", "if"}.isdisjoint(job))
                for step in job["steps"]:
                    self.assertTrue({"if", "continue-on-error"}.isdisjoint(step))

    def test_least_privilege_and_hosted_only(self):
        self.assertEqual(WORKFLOW["permissions"], {"contents": "read"})
        for name, job in JOBS.items():
            self.assertEqual(job["runs-on"], "windows-latest" if name in WORKERS else "ubuntu-latest")
        for forbidden in ("secrets", "permissions", "uses", "environment"):
            self.assertTrue(all(forbidden not in job for job in JOBS.values()))
        for name, job in JOBS.items():
            steps = job["steps"]
            actions = [step for step in steps if "uses" in step]
            self.assertTrue(all("secrets." not in str(step) for step in steps))
            if name == "hosted-unit":
                self.assertEqual(actions, [])
                continue
            self.assertEqual(len(actions), 3)
            for checkout in actions[:2]:
                self.assertRegex(checkout["uses"], r"^actions/checkout@[0-9a-f]{40}$")
                self.assertEqual(checkout["with"]["persist-credentials"], "false")
                self.assertNotIn("token", checkout["with"])
            self.assertNotIn("ref", actions[0]["with"])
            self.assertEqual(actions[1]["with"]["repository"], "Project-Resurrected/d2rAI-toolkit")
            self.assertEqual(actions[1]["with"]["ref"], "${{ steps.pin.outputs.ref }}")
            self.assertRegex(actions[2]["uses"], r"^actions/setup-python@[0-9a-f]{40}$")

    def test_fixture_verification_and_portability_precede_docs_shortcut(self):
        commands = [step.get("run") for step in JOBS["hosted-table-diff"]["steps"]]
        self.assertEqual(commands[-3:-1], [
            "python tools/hosted_portability.py",
            "python tools/upstream_reference.py verify",
        ])

    def test_python_discovery_ruff_and_native_build_run_once(self):
        commands = [step.get("run") for job in JOBS.values() for step in job["steps"]]
        for command, job in (("python tools/hosted_unit.py", "hosted-python"),
                             ("python -m ruff check tools", "hosted-python"),
                             ("./plugin/build.ps1 -Tests", "hosted-native")):
            self.assertEqual(commands.count(command), 1)
            self.assertIn(command, [step.get("run") for step in JOBS[job]["steps"]])
        wrapper = (ROOT / "plugin/build.ps1").read_text("utf-8")
        self.assertIn("$env:CTEST_NO_TESTS_ACTION = 'error'", wrapper)

    def test_native_checkout_covers_build_and_repro_inputs(self):
        checkout = JOBS["hosted-native"]["steps"][0]["with"]
        self.assertEqual(checkout["sparse-checkout-cone-mode"], "false")
        self.assertEqual(checkout["sparse-checkout"].splitlines(),
                         ["/plugin/", "/files/data/global/excel/skills.txt", "/files/data/global/excel/states.txt",
                          "/files/data/global/excel/itemstatcost.txt", "/toolkit.version", "/tools/check_plugin_repro.py",
                          "/tools/entry_uses.py", "/tools/guest_item_grid.py", "/files/data/global/excel/armor.txt",
                          "/files/data/global/excel/weapons.txt", "/files/data/global/excel/misc.txt"])
        self.assertEqual(JOBS["hosted-native"]["env"], {"CMAKE_BUILD_PARALLEL_LEVEL": "2", "PD2R_MSVC_MP": "2"})


def bash_executable():
    if os.name == "nt":
        git_exec = Path(subprocess.check_output(["git", "--exec-path"], text=True).strip())
        return git_exec.parents[2] / "bin/bash.exe"
    return shutil.which("bash")


class HostedAggregator(unittest.TestCase):
    def test_all_prerequisites_must_succeed(self):
        job = JOBS["hosted-unit"]
        self.assertEqual(job["needs"], list(WORKERS))
        self.assertEqual(job["if"], "always()")
        step, = job["steps"]
        self.assertEqual(step["env"], {
            "PYTHON_RESULT": "${{ needs.hosted-python.result }}",
            "NATIVE_RESULT": "${{ needs.hosted-native.result }}",
        })
        for python, native in (("success", "success"), ("failure", "success"), ("success", "cancelled"),
                               ("skipped", "success"), ("success", "")):
            with self.subTest(python=python, native=native):
                run = subprocess.run([bash_executable(), "-e", "-c", step["run"]],
                                     env=dict(os.environ, PYTHON_RESULT=python, NATIVE_RESULT=native),
                                     text=True, capture_output=True, timeout=30)
                self.assertEqual(run.returncode, int(python != "success" or native != "success"), run.stderr)
                if run.returncode:
                    self.assertIn(f"hosted-python={python or 'missing'}, hosted-native={native or 'missing'}", run.stdout)


class HostedTableDiff(unittest.TestCase):
    def setUp(self):
        self.bash = bash_executable()
        self.assertTrue(self.bash, "hosted workflow tests need Bash")
        tmp = self.enterContext(tempfile.TemporaryDirectory())
        self.repo = Path(tmp)
        self.git("init", "-b", "base")
        self.write("files/data/example.txt")
        self.git("add", ".")
        self.git("commit", "-m", "base")
        self.base = self.git("rev-parse", "HEAD")

    def git(self, *args):
        result = subprocess.run(["git", "-c", "user.name=CI test", "-c", "user.email=ci@example.invalid", *args],
                                cwd=self.repo, capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return result.stdout.strip()

    def write(self, path, data="change"):
        file = self.repo / path
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_text(data, "utf-8")

    def merge(self, *paths, rename=False):
        self.git("checkout", "-B", "topic", self.base)
        if rename:
            (self.repo / "docs").mkdir(exist_ok=True)
            self.git("mv", "files/data/example.txt", "docs/example.txt")
        for path in paths:
            self.write(path, "proposed change")
        self.git("add", ".")
        self.git("commit", "--allow-empty", "-m", "head")
        head = self.git("rev-parse", "HEAD")
        self.git("checkout", "--detach", self.base)
        self.git("merge", "--no-ff", "-m", "PR merge", head)
        return head

    def validate(self, *paths, event="pull_request", mismatch=False, rename=False, bad_validator=""):
        head = self.merge(*paths, rename=rename)
        env = dict(os.environ, EVENT=event, BASE_SHA=self.base, HEAD_SHA=self.base if mismatch else head,
                   BAD_VALIDATOR=bad_validator)
        script = next(step["run"] for step in JOBS["hosted-table-diff"]["steps"] if step.get("name") == "Validate tables")
        # Run the actual Actions shell block, recording the validator commands and simulating their exit codes.
        record = 'python() { printf "%s\\n" "$*"; [[ "$1" != "$BAD_VALIDATOR" ]]; }\n'
        return subprocess.run([self.bash, "--noprofile", "--norc", "-eo", "pipefail", "-c", record + script],
                              cwd=self.repo, env=env, capture_output=True, text=True, timeout=30)

    def test_verified_docs_only(self):
        run = self.validate("plugin/README.md", "docs/img/a.png", "changelog.d/1.md")
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertIn("Verified docs-only PR", run.stdout)
        self.assertNotIn("tools/pd2_", run.stdout)

    def test_gate_inputs_run_both_validators(self):
        for paths, options in (
            (("files/data/example.txt",), {}),
            (("plugin/x.cpp", "README.md"), {}),
            (("tools/x.py",), {}),
            (("docs/deviations.md",), {}),
            (("Docs/Deviations/README.MD",), {}),
            ((), {"rename": True}),
            ((), {}),
            (("README.md",), {"mismatch": True}),
            (("README.md",), {"event": "push"}),
        ):
            with self.subTest(paths=paths, options=options):
                run = self.validate(*paths, **options)
                self.assertEqual(run.returncode, 0, run.stderr)
                self.assertEqual(run.stdout.splitlines(), ["tools/hosted_parity.py", "tools/pd2_validate.py"])

    def test_either_validator_failure_fails_the_gate(self):
        for validator in ("tools/hosted_parity.py", "tools/pd2_validate.py"):
            with self.subTest(validator=validator):
                run = self.validate("files/data/example.txt", bad_validator=validator)
                self.assertEqual(run.returncode, 1, run.stdout + run.stderr)
                self.assertIn(validator, run.stdout)

    def portability_env(self, head):
        return dict(GITHUB_EVENT_NAME="pull_request", BASE_REF="next", BASE_SHA=self.base, HEAD_SHA=head)

    def test_incremental_paths_include_modified_added_and_renamed_destinations(self):
        head = self.merge("files/data/example.txt", "binary file.bin", "copy.txt", rename=True)
        env = self.portability_env(head)
        with patch.object(hosted_portability, "verified_base", return_value=True) as verify:
            paths = hosted_portability.changed_paths(self.repo, env)
        verify.assert_called_once_with(self.base, "next")
        self.assertEqual(set(paths), {"files/data/example.txt", "binary file.bin", "copy.txt", "docs/example.txt"})

    def test_incremental_skips_deleted_paths(self):
        head = self.merge(rename=True)
        with patch.object(hosted_portability, "verified_base", return_value=True):
            self.assertEqual(hosted_portability.changed_paths(self.repo, self.portability_env(head)),
                             ["docs/example.txt"])

    def test_incremental_scan_checks_binary_bytes(self):
        binary = self.repo / "fixture.bin"
        binary.write_bytes(b"\0alice@" + b"unlisted-domain.org\0")
        (self.repo / "unchanged.bin").write_bytes(binary.read_bytes())
        with (patch.object(hosted_portability, "changed_paths", return_value=[binary.name]),
              patch.object(Path, "cwd", return_value=self.repo),
              patch.object(sys, "path", sys.path.copy()),
              patch.dict(os.environ, D2R_TOOLKIT=str(pd2_table.toolkit(ROOT)),
                         D2RAI_PRIVATE_TERMS=str(self.repo / "no-terms")),
              contextlib.redirect_stdout(io.StringIO()) as stdout,
              contextlib.redirect_stderr(io.StringIO())):
            self.assertEqual(hosted_portability.main(), 1)
        self.assertIn("fixture.bin:0x1: [email]", stdout.getvalue())
        self.assertNotIn("unchanged.bin", stdout.getvalue())

    def test_scanner_input_changes_force_full_scan(self):
        for path in sorted(hosted_portability.SCANNER_INPUTS | hosted_portability.SCANNER_CONFIG_NAMES):
            with self.subTest(path=path), patch.object(hosted_portability, "verified_base") as verify:
                env = self.portability_env(self.merge(path))
                self.assertIsNone(hosted_portability.changed_paths(self.repo, env))
                verify.assert_not_called()

    def test_unverifiable_bases_and_events_force_full_scan(self):
        env = self.portability_env(self.merge("README.md"))
        with patch.object(hosted_portability, "verified_base", return_value=False) as verify:
            self.assertIsNone(hosted_portability.changed_paths(self.repo, env))
            verify.assert_called_once()
        with patch.object(hosted_portability, "verified_base", side_effect=TimeoutError):
            self.assertIsNone(hosted_portability.changed_paths(self.repo, env))
        for overrides in ({"HEAD_SHA": "a" * 40}, {"BASE_REF": "topic"}, {"GITHUB_EVENT_NAME": "push"},
                          {"GITHUB_EVENT_NAME": "workflow_dispatch"}):
            with self.subTest(overrides=overrides), patch.object(hosted_portability, "verified_base") as verify:
                self.assertIsNone(hosted_portability.changed_paths(self.repo, env | overrides))
                verify.assert_not_called()

    def test_trusted_base_requires_successful_push_from_canonical_workflow(self):
        run = dict(event="push", head_branch="next", head_sha=self.base, path=hosted_portability.WORKFLOW,
                   head_repository={"full_name": hosted_portability.REPO}, status="completed", conclusion="success")
        with patch.object(hosted_portability, "api_json", return_value={"workflow_runs": [run]}) as lookup:
            self.assertTrue(hosted_portability.verified_base(self.base, "next"))
            self.assertIn(f"head_sha={self.base}", lookup.call_args.args[0])
        for overrides in ({"event": "pull_request"}, {"head_sha": "a" * 40}, {"head_branch": "topic"},
                          {"path": ".github/workflows/other.yml"}, {"conclusion": "failure"},
                          {"head_repository": {"full_name": "fork/pd2-resurrected"}}):
            with self.subTest(overrides=overrides), patch.object(
                hosted_portability, "api_json", return_value={"workflow_runs": [run | overrides]},
            ):
                self.assertFalse(hosted_portability.verified_base(self.base, "next"))


class HostedUnitResult(unittest.TestCase):
    def test_only_known_local_input_skips_allow_success(self):
        optional = Mock()
        optional.id.return_value = "test_act5_monpreset.Act5MonPreset.test_reimport_reproduces_monpreset"
        reason = "trusted-tier: needs pd2-data and D2R's stock tables"
        result = unittest.TestResult()
        result.startTest(optional)
        result.addSkip(optional, reason)
        result.startTest(self)
        self.assertTrue(hosted_unit.required_tests_passed(result))

        for unexpected_reason in ("no built tables", "trusted-tier: missing committed fixture",
                                  "trusted-tier: no pd2-data: run tools/pd2_extract.py"):
            with self.subTest(reason=unexpected_reason), contextlib.redirect_stderr(io.StringIO()) as stderr:
                result.skipped[:] = [(optional, unexpected_reason)]
                self.assertFalse(hosted_unit.required_tests_passed(result))
                self.assertIn(unexpected_reason, stderr.getvalue())

        result.skipped[:] = [(self, reason)]
        with contextlib.redirect_stderr(io.StringIO()) as stderr:
            self.assertFalse(hosted_unit.required_tests_passed(result))
            self.assertIn(self.id(), stderr.getvalue())

    def test_empty_or_entirely_skipped_suite_fails(self):
        result = unittest.TestResult()
        self.assertFalse(hosted_unit.required_tests_passed(result))
        result.startTest(self)
        result.addSkip(self, "no toolkit")
        self.assertFalse(hosted_unit.required_tests_passed(result))


if __name__ == "__main__":
    unittest.main()
