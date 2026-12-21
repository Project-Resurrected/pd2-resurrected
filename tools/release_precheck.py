"""Run before the toolkit's release/stage.py: refuse an out/data that still holds the retired converter's output (#965),
and a pack release (schema 4) before a launcher that reads it is out (#2427).

    python tools/release_precheck.py [--root DIR] [--config dist/release-stage.toml]

The release stages from out/data. `modkit build` deletes out/ and refills it from files/data, then generated/data, so
a normal build carries no stale folder. The converter's folders still reach the 7z from an out/data staged without
a fresh build, or from an old generated/data that the build copies over files/data. With --config in pack mode (packs.fallback
set) the launcher's latest release (catalog.feed_repo, releases/latest) must be at least catalog.min_launcher_version:
older launchers only say "update the launcher" for a schema-4 product. Off: prepare_release.py --no-packs. A release with
catalog.loader_series (#2688) needs launcher 0.2.1 in either mode.

--cosmetics DIR (repeatable; off unless given) checks a built or staged package's cosmetics against files/data (#3543):
DIR is out/data or a staged mod folder (its <name>.mpq/data). Pass the Standard and the League folder to check both
modes against the one source; see cosmetics_art.package_problems.
"""
import argparse
import json
import re
import sys
import tomllib
import urllib.request
from pathlib import Path

import pd2_merge

FIRST_PACK_LAUNCHER = "0.2.0"   # the first launcher that reads schema 4 (resurrected-launcher #295)
FIRST_SERIES_LAUNCHER = "0.2.1"   # the first launcher that reads catalog.loader_series (resurrected-launcher #313)

def version(text: str) -> tuple:
    m = re.search(r"(\d+)\.(\d+)\.(\d+)$", text)
    if not m:
        raise ValueError(f"no MAJOR.MINOR.PATCH at the end of {text!r}")
    return tuple(int(x) for x in m.groups())


def latest_launcher(repo: str) -> str:
    """The tag of `repo`'s latest (public, non-pre-release) release, e.g. launcher-v0.1.9. No token: the launcher repo is public."""
    req = urllib.request.Request(f"https://api.github.com/repos/{repo}/releases/latest",
                                 headers={"Accept": "application/vnd.github+json", "User-Agent": "pd2r-release-precheck"})
    with urllib.request.urlopen(req, timeout=60) as r:
        return json.loads(r.read())["tag_name"]


def launcher_problem(cfg: dict, latest=latest_launcher) -> str:
    """Why a release with this staging config would reach launchers that cannot install it ("" when fine)."""
    cat = cfg["catalog"]
    packs, series = bool(cfg.get("packs", {}).get("fallback")), bool(cat.get("loader_series"))
    if not (packs or series):
        return ""
    firsts = [v for v, on in ((FIRST_PACK_LAUNCHER, packs), (FIRST_SERIES_LAUNCHER, series)) if on]
    need = max(cat["min_launcher_version"], *firsts, key=version)   # never below the first reader
    tag = latest(cat["feed_repo"])
    if version(tag) < version(need):
        if series:   # every manifest carries it, so packs off does not help
            return f"catalog.loader_series needs launcher {need}, the latest released is {tag}: wait for it"
        return (f"pack mode needs launcher {need}, the latest released is {tag}: "
                "wait for it, or run the release with packs off (prepare_release.py --no-packs)")
    return ""


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--root", type=Path, default=pd2_merge.ROOT)
    ap.add_argument("--config", type=Path, help="the staging config (prepare_release.py's dist/release-stage.toml)")
    ap.add_argument("--cosmetics", type=Path, action="append", default=[], metavar="DIR",
                    help="a package's out/data or staged mod folder whose cosmetics must match files/data")
    a = ap.parse_args(argv)
    if a.cosmetics:
        import cosmetics_art
        failed = False
        for folder in a.cosmetics:
            mpq = list(folder.glob("*.mpq/data"))
            data = mpq[0] if len(mpq) == 1 else folder
            for problem in cosmetics_art.package_problems(data, a.root / "files" / "data"):
                print(f"release: cosmetics in {data}: {problem}", file=sys.stderr)
                failed = True
        if failed:
            return 1
    if old := pd2_merge.legacy_output(a.root / "out" / "data"):
        print(f"release: out/data holds the retired converter's output {old}: rebuild from a clean out/ and generated/",
              file=sys.stderr)
        return 1
    if a.config and (why := launcher_problem(tomllib.loads(a.config.read_text("utf-8")))):
        print(f"release: {why}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
