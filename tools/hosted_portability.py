"""Run the pinned portability scanner, narrowing it only against a verified push."""
import json
import os
import re
import subprocess
import sys
from pathlib import Path
from urllib.parse import urlencode
from urllib.request import urlopen

REPO = "Project-Resurrected/pd2-resurrected"
WORKFLOW = ".github/workflows/hosted.yml"
RUNS_URL = f"https://api.github.com/repos/{REPO}/actions/workflows/hosted.yml/runs"
SCANNER_INPUTS = {
    WORKFLOW, "toolkit.version", "tools/hosted_portability.py",
}
SCANNER_CONFIG_NAMES = {"check_public.allow", "check_public.py", "private_terms.txt", ".gitattributes", ".gitmodules"}


def git(root, *args):
    return subprocess.check_output(["git", "-C", str(root), *args], stderr=subprocess.PIPE, timeout=15)


def api_json(url):
    # Public lookup works with read-only fork workflows and needs no credential.
    with urlopen(url, timeout=5) as response:
        return json.load(response)


def verified_base(base, branch):
    query = urlencode({"event": "push", "branch": branch, "head_sha": base, "status": "success", "per_page": 10})
    return any(
        run["event"] == "push" and run["head_branch"] == branch and run["head_sha"] == base
        and run["path"] == WORKFLOW and run["head_repository"]["full_name"] == REPO
        and run["status"] == "completed" and run["conclusion"] == "success"
        for run in api_json(f"{RUNS_URL}?{query}")["workflow_runs"]
    )


def changed_paths(root, env):
    """Return destination paths, or None when the checkout requires a full scan."""
    base, head = env.get("BASE_SHA", ""), env.get("HEAD_SHA", "")
    branch = env.get("BASE_REF", "")
    if (env.get("GITHUB_EVENT_NAME") != "pull_request" or branch not in {"main", "next"}
            or base == head or any(not re.fullmatch(r"[0-9a-f]{40}", sha) for sha in (base, head))):
        return None
    try:
        if git(root, "show", "-s", "--format=%P", "HEAD").split() != [base.encode(), head.encode()]:
            return None
        # Compare the actual merge tree to its verified first parent. A topic/base
        # merge-base calculation would be ambiguous with a shallow checkout.
        changes = os.fsdecode(git(root, "diff", "--name-status", "--no-renames", "-z", base, "HEAD", "--"))
        if not changes or not changes.endswith("\0"):
            return None
        fields = changes[:-1].split("\0")
        paths = []
        for status, path in zip(fields[::2], fields[1::2], strict=True):
            if (path in SCANNER_INPUTS or Path(path).name in SCANNER_CONFIG_NAMES
                    or status not in {"A", "M", "D"}):
                return None
            if status != "D":
                paths.append(path)
        # The full scan follows symlinks. Changing a target could affect the
        # scan result for an unchanged symlink path with different allow rules.
        entries = git(root, "ls-files", "--stage", "-z").split(b"\0")
        if any(entry.startswith((b"120000 ", b"160000 ")) for entry in entries):
            return None
        if verified_base(base, branch):
            return paths
    except (OSError, subprocess.SubprocessError, AttributeError, KeyError, TypeError, ValueError) as error:
        print(f"Could not verify incremental portability scan: {type(error).__name__}", flush=True)
    return None


def main():
    root = Path.cwd()
    sys.path.insert(0, str(Path(os.environ["D2R_TOOLKIT"]) / "tools"))
    import check_public

    # Local private terms could differ from the trusted hosted runner's terms.
    terms_path = check_public.terms_path(None)
    paths = None if terms_path.exists() else changed_paths(root, os.environ)
    if paths is None:
        print("Running full portability scan.", flush=True)
        return check_public.main(["--root", str(root), "--portability", "--no-history"])

    print(f"Running incremental portability scan against verified base ({len(paths)} paths).", flush=True)
    scanner = check_public.Scanner(None, check_public.Allow.load(root / check_public.ALLOW_NAME), portability=True)
    for path in paths:
        scanner.scan_name(path)
        scanner.scan_bytes(path, (root / path).read_bytes())
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(errors="replace")
    return check_public.report(scanner, terms_path, None, f"{len(paths)} file(s)", False)


if __name__ == "__main__":
    sys.exit(main())
