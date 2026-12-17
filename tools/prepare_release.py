"""Release preparation (#2108, #2447). Never tags, publishes or touches the launcher feed.

    python tools/prepare_release.py [--no-packs]       # dist/release-stage.toml for the release workflow (#2108)
    python tools/prepare_release.py --bump patch|minor|major|X.Y.Z[-suffix] [--dry-run] [--no-packs] [--date YYYY-MM-DD]
    python tools/prepare_release.py --detect BASE [--head REF]

--bump edits the working tree for a release PR: the version at every site in SITES, the changelog.d fragments folded
into CHANGELOG.md under `### <version> (<date>)` (the fragments deleted), and a draft of the player notes (stage.notes,
release/notes/<version>.md, written only when missing) without issue numbers or links. A keyword bumps the last published
version; while mod.json's version is not yet published (no tag v<version> on origin) it is kept, so a rerun folds the
new fragments into the same section. --dry-run prints the plan and changes nothing but dist/.

--detect prints the version when HEAD (or --head) is a release against BASE (docs/process/maintainer-release.md,
"Release PR shape"); else it says why on stderr and exits 1.
"""
from datetime import date
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import tomllib


LEGACY_MIN_LAUNCHER = "0.1.9"   # schema 3, one 7z: the launcher before packs (#2427)
SERIES_MIN_LAUNCHER = "0.2.1"   # catalog.loader_series (#2688): no schema-3 launcher before it reads the field
# fragments only true of a pack release: a --no-packs release leaves them for the first pack release
PACK_FRAGMENTS = {"2427-content-packs.md"}
VERSION = r"(\d+)\.(\d+)\.(\d+)(-[0-9A-Za-z.]+)?"
CORE = r"\d+\.\d+\.\d+"
# every place the version lives (the 0.3.1-alpha prepare, #2573): file, pattern (group 1 = the version), count,
# full version (else MAJOR.MINOR.PATCH)
SITES = [
    ("mod.json", r'"version": "([^"]+)"', 1, True),
    ("mod.json", rf'"description": "Alpha ({CORE}) ', 1, False),   # shortcut: says "Alpha"; reword it at 1.0
    ("README.md", rf"(?:Release: alpha |release-alpha%20)({CORE})", 2, False),   # the badge: alt text and URL
    ("plugin/CMakeLists.txt", rf'_VERSION "({CORE})"', 4, False),
    *((f"plugin/{p}/plugin.cpp", rf'#define MODKIT_PLUGIN_VERSION "({CORE})"', 1, False)
      for p in ("core-rules", "core-events", "core-ui", "settings-host")),
]
NOTES_LEAK = re.compile(r"#\d|https?://|\]\(")   # player notes carry no issue numbers or links


def with_heading(changelog: str, version: str, day: str) -> str:
    """The changelog with a `### <version> (<day>)` section above the newest one, unless it has one."""
    if re.search(rf"^### {re.escape(version)} \(", changelog, re.M):
        return changelog
    start = changelog.index("### ")
    return changelog[:start] + f"### {version} ({day})\n\n" + changelog[start:]


FILTER_SOURCE = "plugin/loot-filter/loot-filter.dll"
FILTER_TARGET = "d2rloader/plugins/loot-filter.dll"
FILTER_PARTICLES = {
    "data/hd/vfx/particles/pd2r_private/beam.particles":
        "8d1652818037d38dc10aa023b48d882a4464ec3cc427391bf8ac9306a9db2f9e",
    "data/hd/vfx/particles/pd2r_private/aura_fanatic_fade.particles":
        "4bd7e4304fe40be7fa370125f7efa8db11faa013ee754e12008ca5c2d0182884",
}


RECAP_SOURCE = "plugin/death-recap/death-recap.dll"
RECAP_TARGET = "d2rloader/plugins/zz-death-recap.dll"
RECAP_LAYOUT = "data/global/ui/layouts/youdiedmodalhd.json"


def verify_recap(root: Path, manifest: dict) -> None:
    files = manifest["project_files"]
    targets = [dst.casefold() for dst in files.values()]
    targets.extend(dst.casefold() for c in manifest["companions"] for dst in c["files"].values())
    if (files.get(RECAP_SOURCE) != RECAP_TARGET or targets.count(RECAP_TARGET) != 1
            or "d2rloader/plugins/death-recap.dll" in targets):
        raise ValueError("expected a single project Death Recap after gameplay plugins")
    for name, key in ((RECAP_SOURCE, "death_recap_sha256"), ("files/" + RECAP_LAYOUT, "death_recap_layout_sha256")):
        path = root / name
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != manifest.get(key):
            raise ValueError(f"missing or mismatched Death Recap file: {name}")


def verify_filter(root: Path, manifest: dict) -> None:
    sources = [src for src, dst in manifest["project_files"].items() if dst.casefold() == FILTER_TARGET]
    upstream = any(dst.casefold() == FILTER_TARGET for c in manifest["companions"] for dst in c["files"].values())
    if upstream or sources != [FILTER_SOURCE]:
        raise ValueError("expected exactly one project loot filter")
    dll = root / FILTER_SOURCE
    if not dll.is_file() or hashlib.sha256(dll.read_bytes()).hexdigest() != manifest.get("loot_filter_sha256"):
        raise ValueError("missing or mismatched loot filter")
    for rel, digest in FILTER_PARTICLES.items():
        graph = root / "files" / rel
        if not graph.is_file() or hashlib.sha256(graph.read_bytes()).hexdigest() != digest:
            raise ValueError(f"missing or mismatched loot filter particle graph: files/{rel}")


def filter_lookups(manifest: dict) -> dict[str, str]:
    """Release-only project_files. The filter reads the filesystem even when D2R loads the MPQ."""
    targets = {path.casefold() for c in manifest["companions"] for path in c.get("files", {}).values()}
    targets.update(path.casefold() for path in manifest.get("project_files", {}).values())
    if targets & {"d2rloader/plugins/pyre-lootfilter.dll", "d2rloader/plugins/unhoarder.dll"}:
        raise ValueError("legacy filter conflicts with loot-filter.dll")
    paths = {}
    for table in manifest["loot_filter_tables"]:
        rel = f"data/global/excel/{table}.txt"
        paths[f"out/{rel}"] = rel
    # All 16 project sounds are selectable by custom filters.
    for number in range(1, 17):
        rel = f"data/hd/global/sfx/item/Filter{number:02}.flac"
        paths[f"out/{rel}"] = rel
    for rel in FILTER_PARTICLES:
        paths[f"out/{rel}"] = rel
    return paths


def prepare(root: Path, packs: bool = True) -> Path:
    version = json.loads((root / "mod.json").read_text("utf-8"))["version"]
    config = (root / "release.toml").read_text("utf-8")
    if not packs:   # until the first pack release ships: schema 3, which every launcher since 0.1.9 installs
        # the whole [packs] table: the toolkit refuses groups without a fallback
        config, n = re.subn(r"^\[packs\]\n.*?(?=^\[|\Z)", "", config, flags=re.M | re.S)
        legacy = SERIES_MIN_LAUNCHER if tomllib.loads(config)["catalog"].get("loader_series") else LEGACY_MIN_LAUNCHER
        config, m = re.subn(r'^min_launcher_version = "[^"]*"', f'min_launcher_version = "{legacy}"', config, flags=re.M)
        if (n, m) != (1, 1):
            raise ValueError("release.toml must have one [packs] table and one catalog.min_launcher_version")
    settings = tomllib.loads(config)
    repos = settings["repos"]
    changelog = with_heading((root / repos["changelog"]).read_text("utf-8"), version, date.today().isoformat())
    output = root / "dist"
    output.mkdir(exist_ok=True)
    if settings["stage"].get("companions"):
        # Stage the very same build inputs twice, before either distribution is hashed.
        manifest = json.loads((root / "companions/manifest.json").read_text("utf-8"))
        verify_filter(root, manifest)
        verify_recap(root, manifest)
        manifest["project_files"].update(filter_lookups(manifest))
        (output / "release-companions.json").write_text(json.dumps(manifest, indent=2), "utf-8")
    (output / "release-changelog.md").write_text(changelog, "utf-8", newline="\n")
    old = f'changelog = "{repos["changelog"]}"'
    if config.count(old) != 1:
        raise ValueError("release.toml must name one changelog")
    config = config.replace(old, 'changelog = "dist/release-changelog.md"')
    fragments = Path(tempfile.mkdtemp(prefix="release-fragments-", dir=output))
    for source in (root / repos["fragments"]).glob("*.md"):
        if not packs and source.name in PACK_FRAGMENTS:
            continue
        shutil.copy2(source, fragments / source.name)
    old = f'fragments = "{repos["fragments"]}"'
    if config.count(old) != 1:
        raise ValueError("release.toml must name one fragments folder")
    config = config.replace(old, f'fragments = "{fragments.relative_to(root).as_posix()}"')
    path = output / "release-stage.toml"
    path.write_text(config, "utf-8", newline="\n")
    return path


def next_version(current: str, bump: str) -> str:
    if re.fullmatch(VERSION, bump):
        return bump
    m = re.fullmatch(VERSION, current)
    if not m or bump not in ("major", "minor", "patch"):
        raise ValueError(f"cannot bump {current!r} by {bump!r}: give major, minor, patch or X.Y.Z[-suffix]")
    major, minor, patch = (int(x) for x in m.groups()[:3])
    major, minor, patch = {"major": (major + 1, 0, 0), "minor": (major, minor + 1, 0),
                           "patch": (major, minor, patch + 1)}[bump]
    return f"{major}.{minor}.{patch}{m[4] or ''}"


def site_versions(read) -> dict[str, set[str]]:
    """Each site file's version(s): read(path) gives its text. ValueError when a site is missing or repeated."""
    found: dict[str, set[str]] = {}
    for path, pattern, count, _ in SITES:
        hits = re.findall(pattern, read(path))
        if len(hits) != count:
            raise ValueError(f"{path}: {len(hits)} matches of {pattern!r}, expected {count}")
        found.setdefault(path, set()).update(hits)
    return found


def set_version(root: Path, version: str) -> dict[str, str]:
    """{path: new text} for each site file that changes (nothing written)."""
    core = version.split("-")[0]
    texts: dict[str, str] = {}
    for path, pattern, count, full in SITES:
        text = texts.get(path) or (root / path).read_bytes().decode("utf-8")   # bytes: keep the file's line endings
        value = version if full else core
        text, n = re.subn(pattern, lambda m: m[0][:m.start(1) - m.start()] + value + m[0][m.end(1) - m.start():], text)
        if n != count:
            raise ValueError(f"{path}: {n} matches of {pattern!r}, expected {count}")
        texts[path] = text
    return {p: t for p, t in texts.items() if t != (root / p).read_bytes().decode("utf-8")}


def player_notes(section: str) -> str:
    """A draft of the player notes from the changelog section: links keep their text, issue numbers go."""
    out = []
    for line in section.splitlines():
        line = re.sub(r"\[([^\]]+)\]\([^)]*\)", r"\1", line)
        line = re.sub(r"\s*\((?:#\d+[,; ]*)+\)", "", line)
        line = re.sub(r"\s*(?:https?://\S+|#\d+\b)", "", line)
        out.append("## " + line[5:] if line.startswith("#### ") else line.rstrip())
    return re.sub(r"\n{3,}", "\n\n", "\n".join(out)).strip() + "\n"


def published(version: str, root: Path = Path(__file__).resolve().parents[1]) -> bool:
    """Whether origin has the tag v<version> (the release workflow's tag)."""
    r = subprocess.run(["git", "ls-remote", "--exit-code", "--tags", "origin", f"refs/tags/v{version}"],
                       cwd=root, capture_output=True, text=True)
    if r.returncode not in (0, 2):
        raise RuntimeError(f"git ls-remote failed: {r.stderr.strip()}")
    return r.returncode == 0


def toolkit_changelog(root: Path):
    """The pinned toolkit's release/changelog.py (fold, fragment_files, notes_section), by path."""
    import importlib.util
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from pd2_table import toolkit
    spec = importlib.util.spec_from_file_location("toolkit_changelog", toolkit(root) / "release" / "changelog.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def prepare_pr(root: Path, bump: str, day: str, packs: bool = True, dry_run: bool = False,
               is_published=None) -> dict:
    """Bump, fold and draft the notes in the working tree (see the module doc); the plan, also for a dry run."""
    is_published = is_published or (lambda v: published(v, root))
    current = json.loads((root / "mod.json").read_text("utf-8"))["version"]
    if not is_published(current):   # an unpublished candidate: a rerun keeps it
        if bump not in ("major", "minor", "patch", current):
            raise ValueError(f"mod.json's {current} is prepared but not published: pass {current} or publish it first")
        version = current
    else:
        version = next_version(current, bump)
        if is_published(version):
            raise ValueError(f"v{version} is already published")
    cl = toolkit_changelog(root)
    config = tomllib.loads((root / "release.toml").read_text("utf-8"))
    repos, notes = config["repos"], config["stage"]["notes"].replace("{version}", version)
    files = [f for f in cl.fragment_files(root, repos["fragments"], repos["changelog"])
             if packs or f.name not in PACK_FRAGMENTS]
    text = with_heading((root / repos["changelog"]).read_text("utf-8"), version, day)
    if files:
        text = cl.fold(text, version, [f.read_text("utf-8") for f in files])
    section = cl.notes_section(text, version)
    if not section:
        raise ValueError(f"no changelog entries for {version}: nothing to release")
    writes = set_version(root, version) | {repos["changelog"]: text}
    draft = player_notes(section)
    if not (root / notes).is_file():
        if NOTES_LEAK.search(draft):   # a reference the draft could not strip, such as a bare "#12b"
            raise ValueError(f"the drafted {notes} still has an issue number or link: fix the fragment")
        writes[notes] = draft
    elif NOTES_LEAK.search((root / notes).read_text("utf-8")):
        raise ValueError(f"{notes} has an issue number or link: player notes carry neither")
    if not dry_run:
        for path, content in writes.items():
            (root / path).parent.mkdir(parents=True, exist_ok=True)
            (root / path).write_bytes(content.encode("utf-8"))
        for f in files:
            f.unlink()
    prepare(root, packs)   # the package inputs still stage (dist/ only)
    return {"version": version, "files": sorted(writes), "folded": [f.name for f in files], "section": section}


def git_show(ref: str, path: str, root: Path) -> str | None:
    r = subprocess.run(["git", "show", f"{ref}:{path}"], cwd=root, capture_output=True)
    return r.stdout.decode("utf-8") if r.returncode == 0 else None


def release_version(root: Path, base: str, head: str = "HEAD", is_published=None) -> str:
    """The version head releases against base; ValueError saying why it is not a release (also when origin already
    has its tag v<version>)."""
    def read(path):
        text = git_show(head, path, root)
        if text is None:
            raise ValueError(f"{head} has no {path}")
        return text
    version = json.loads(read("mod.json"))["version"]
    old = git_show(base, "mod.json", root)
    if old is None:
        raise ValueError(f"{base} has no mod.json")
    if json.loads(old)["version"] == version:
        raise ValueError(f"mod.json's version {version} is the same on {base}")
    if (is_published or (lambda v: published(v, root)))(version):
        raise ValueError(f"v{version} is already published")
    for path, found in site_versions(read).items():
        if found - {version, version.split("-")[0]}:
            raise ValueError(f"{path} has version {sorted(found)}, not {version}")
    config = tomllib.loads(read("release.toml"))
    repos = config["repos"]
    if not re.search(rf"^### {re.escape(version)} \(", read(repos["changelog"]), re.M):
        raise ValueError(f"{repos['changelog']} has no '### {version} (<date>)' section")
    tree = subprocess.run(["git", "ls-tree", "--name-only", f"{head}:{repos['fragments']}"], cwd=root,
                          capture_output=True, text=True).stdout.split()
    left = [n for n in tree if n.endswith(".md") and n.lower() != "readme.md"]
    if left:   # merged after the preparation: prepare again
        raise ValueError(f"unreleased fragments in {repos['fragments']}/: {', '.join(left)}")
    notes = config["stage"]["notes"].replace("{version}", version)
    if NOTES_LEAK.search(read(notes)):
        raise ValueError(f"{notes} has an issue number or link")
    return version


def main(argv: list[str]) -> int:
    import argparse
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--no-packs", action="store_true")
    ap.add_argument("--bump", metavar="BUMP")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--date", default=date.today().isoformat())
    ap.add_argument("--detect", metavar="BASE")
    ap.add_argument("--head", default="HEAD")
    a = ap.parse_args(argv)
    root = Path(__file__).resolve().parents[1]
    try:
        if a.detect:
            print(release_version(root, a.detect, a.head))
        elif a.bump:
            plan = prepare_pr(root, a.bump, a.date, packs=not a.no_packs, dry_run=a.dry_run)
            print(f"version: {plan['version']}")
            print(f"{'would change' if a.dry_run else 'changed'}: {', '.join(plan['files'])}")
            print(f"folded: {', '.join(plan['folded']) or 'none'}")
            print(f"\n### {plan['version']}\n\n{plan['section']}")
        else:
            print(prepare(root, packs=not a.no_packs))
    except ValueError as e:
        print(f"prepare_release: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
