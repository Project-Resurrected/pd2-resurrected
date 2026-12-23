"""Stage the Alpha League profile (PD2RLeague) from a verified PD2R release, locally only (#3473).

    py -3 tools/alpha_stage.py --manifest release-manifest.json --manifest-sha256 HEX \
        --tree <Standard mod folder> --loader <D2R folder>/D2RLoader.exe --out DIR

Inputs are read, never written:
  --manifest   the published Standard release-manifest.json; its bytes must hash to --manifest-sha256 (the feed's or
               SHA256SUMS' value), product pd2r, install_root mods/PD2Resurrected, the one pinned loader build.
  --tree       a mod folder holding exactly that release: every file listed, with its size and SHA-256, nothing else, no
               link or junction (an unpacked complete archive, a stage folder or an untouched launcher install).
  --loader     the official D2RLoader 1.4.0-beta D2RLoader.exe, checked by size and SHA-256 (LOADER).
DIR must be new or empty, outside this repository, the tree and any game folder. It gets:
  PD2RLeague/                 the same files, PD2Resurrected.mpq/ renamed PD2RLeague.mpq/, both modinfo.json naming
                              PD2RLeague with savepath PD2RLeague/; every other byte identical (data, plugins, patches)
  PD2RLeague-<version>.7z     the toolkit's 7z of that folder (package_release.write_7z)
  release-manifest.json       schema 3, product pd2r-alpha, same version, game builds and loader; d2rloader.toml managed
Nothing is published, tagged, added to a feed or installed: the archive URL uses the reserved .invalid domain, which the
launcher's local fixture server replaces (Project-Resurrected/resurrected-launcher#330).
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import sys
import tomllib
from pathlib import Path

import pd2_table

ROOT = Path(__file__).resolve().parents[1]
STANDARD, ALPHA = "PD2Resurrected", "PD2RLeague"
STANDARD_PRODUCT, ALPHA_PRODUCT = "pd2r", "pd2r-alpha"
# The official D2RLoader-1.4.0-beta.zip's exe (docs/research/loader-1.4.0/lanes/a2-binary.md; the 0.8.x manifests pin it).
LOADER = {"version": "1.4.0-beta", "file": "D2RLoader.exe", "size": 22834520,
          "sha256": "ebca4731f2a9e0115b50efe397b0c4028c40d1f0da9f4d75905c0350ce2d12a5"}
LOADER_TOML = "d2rloader/config/d2rloader.toml"
MODINFO = ("modinfo.json", f"{STANDARD}.mpq/modinfo.json")
ARCHIVE_URL = "https://pd2r-alpha.invalid/{}"  # RFC 2606 reserved: never resolves, so nothing can be fetched or published
# The mod's own d2rloader.toml: only these d2rloader keys (what the installer merges); no debug or trust switch anywhere.
LOADER_KEYS = {"advanced": {"entity_pool_mb"}}
UNSAFE_WORDS = ("debug", "console", "cheat", "trust", "allow_")


class StageError(Exception):
    pass


def toolkit_release():
    """The pinned toolkit's release/package_release.py: catalog_problems, write_7z, sha256."""
    sys.path.insert(0, str(pd2_table.toolkit(ROOT) / "release"))
    import package_release
    return package_release


def modinfo(name: str) -> bytes:
    return json.dumps({"name": name, "savepath": f"{name}/"}, indent=2).encode()  # toolkit stage.py's layout


def modinfo_problem(data: bytes, name: str) -> str | None:
    """Why `data` is not {"name": name, "savepath": "<name>/"}. Compares the parsed JSON, so line endings and
    whitespace do not matter (the published v0.8.1-alpha files are CRLF); duplicate or extra keys and wrong types do."""
    def pairs(items):
        keys = [k for k, _ in items]
        if len(keys) != len(set(keys)):
            raise ValueError(f"duplicate keys {sorted(k for k in set(keys) if keys.count(k) > 1)}")
        return dict(items)
    try:
        doc = json.loads(data.decode("utf-8-sig"), object_pairs_hook=pairs)
    except (UnicodeDecodeError, ValueError) as e:
        return f"unreadable JSON: {e}"
    if doc != {"name": name, "savepath": f"{name}/"}:
        return f"not {{name: {name!r}, savepath: {name + '/'!r}}}: {doc!r}"[:300]
    return None


def alpha_path(rel: str) -> str:
    head, sep, rest = rel.partition("/")
    return f"{ALPHA}.mpq/{rest}" if sep and head == f"{STANDARD}.mpq" else rel


def is_link(p: Path) -> bool:
    return p.is_symlink() or p.is_junction()


def read_standard(path: Path, sha: str, pr) -> dict:
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != sha.lower():
        raise StageError(f"{path.name}: not the bytes of --manifest-sha256")
    man = json.loads(data)
    bad = pr.catalog_problems(man)
    c, saves = man.get("compatibility") or {}, man.get("saves") or {}
    if man.get("product_id") != STANDARD_PRODUCT or man.get("install_root") != f"mods/{STANDARD}" or \
            saves.get("folder") != STANDARD:
        bad.append(f"not a Standard PD2R manifest (product {STANDARD_PRODUCT}, mods/{STANDARD}, saves {STANDARD})")
    if c.get("loader_versions") != [LOADER["version"]] or c.get("loader_builds") != [LOADER]:
        bad.append(f"the manifest does not pin exactly the official D2RLoader {LOADER['version']}")
    files = {f["path"]: f for f in man.get("files") or []}
    for rel in MODINFO:
        if rel not in files:
            bad.append(f"{rel} is not listed")
    if files.get(LOADER_TOML, {}).get("ownership") != "shipped_default":
        bad.append(f"{LOADER_TOML} is not a shipped_default file")
    bad += [f"{p} is not managed" for p, f in files.items()
            if p.startswith(("d2rloader/plugins/", "d2rloader/patches/")) and f["ownership"] != "managed"]
    if bad:
        raise StageError("Standard manifest refused:\n  " + "\n  ".join(bad))
    return man


def tree_problems(tree: Path, man: dict, pr) -> list:
    """Why `tree` is not exactly `man`'s files and empty folders (extra, missing, changed, links). [] = exact."""
    if is_link(tree) or not tree.is_dir():
        return [f"{tree} is not a real folder"]
    files = {f["path"]: f for f in man["files"]}
    dirs = set(man.get("empty_dirs") or []) | {p.rsplit("/", i)[0] for p in files for i in range(1, p.count("/") + 1)}
    bad, seen = [], set()
    for here, subdirs, names in os.walk(tree):
        for n in subdirs + names:
            p = Path(here) / n
            rel = p.relative_to(tree).as_posix()
            if is_link(p):
                bad.append(f"{rel}: link or junction")
            elif p.is_dir():
                if rel not in dirs:
                    bad.append(f"{rel}/: unexpected folder")
            elif rel not in files:
                bad.append(f"{rel}: unexpected file")
            else:
                seen.add(rel)
                if p.stat().st_size != files[rel]["size"] or pr.sha256(p) != files[rel]["sha256"]:
                    bad.append(f"{rel}: size or SHA-256 differs from the manifest")
        subdirs[:] = [d for d in subdirs if not is_link(Path(here) / d)]
    bad += [f"{rel}: missing" for rel in files if rel not in seen]
    return bad


def toml_problems(data: bytes, required: list) -> list:
    """Why this d2rloader.toml is not safe to manage for Alpha. `required`: [(dotted key, value)] it must set."""
    try:
        doc = tomllib.loads(data.decode("utf-8"))
    except (UnicodeDecodeError, tomllib.TOMLDecodeError) as e:
        return [f"{LOADER_TOML}: unreadable: {e}"]
    bad = [f"{LOADER_TOML}: table [{k}] is not d2rcore or d2rloader" for k in doc if k not in ("d2rcore", "d2rloader")]
    for k, v in (doc.get("d2rloader") or {}).items():
        if k not in LOADER_KEYS or not isinstance(v, dict) or set(v) - LOADER_KEYS[k]:
            bad.append(f"{LOADER_TOML}: d2rloader.{k} is not allowed in Alpha's mod config")

    def walk(v, where):
        if isinstance(v, dict):
            for k, sub in v.items():
                if any(w in k.lower() for w in UNSAFE_WORDS):
                    bad.append(f"{LOADER_TOML}: {where}{k} is a debug or trust setting")
                walk(sub, f"{where}{k}.")
        elif isinstance(v, list):
            for sub in v:
                walk(sub, where)
        elif isinstance(v, str) and any(w in v.lower() for w in UNSAFE_WORDS):
            bad.append(f"{LOADER_TOML}: {where.rstrip('.')} = {v!r} names a debug or trust setting")
    walk(doc, "")
    for key, value in required:
        node = doc
        for part in key.split("."):
            node = node.get(part) if isinstance(node, dict) else None
        if node != value:
            bad.append(f"{LOADER_TOML}: {key} is {node!r}, not {value!r}")
    return bad


def check_out(out: Path, tree: Path) -> None:
    out, tree = out.resolve(), tree.resolve()
    for inside, place in ((ROOT, "this repository"), (tree, "--tree")):
        if out == inside or inside in out.parents:
            raise StageError(f"--out must be outside {place}")
    if out in tree.parents:
        raise StageError("--out must not contain --tree")
    for p in (out, *out.parents):
        if (p / "D2R.exe").exists() or (p / "D2RLoader.exe").exists():
            raise StageError(f"--out is inside a game folder ({p}): stage to a scratch folder")
    if out.exists() and (is_link(out) or not out.is_dir() or any(out.iterdir())):
        raise StageError(f"{out} is not a new or empty folder")


def derive(standard: dict, files: list, archive: Path, pr) -> dict:
    s = standard
    # A new profile has no earlier saves to break, so Standard's save-break warning stays with Standard.
    saves = {"save_breaking": False, "incompatibility_notice": None,
             **{k: s["saves"][k] for k in ("save_format_version",) if k in s["saves"]}}
    return {
        "schema_version": pr.CATALOG_SCHEMA,
        "product_id": ALPHA_PRODUCT,
        "release_id": f"{ALPHA_PRODUCT}-{s['display_version']}",
        **{k: s[k] for k in ("display_version", "release_date", "status", "release_notes", "min_launcher_version")},
        "install_root": f"mods/{ALPHA}",
        "archive": {"url": ARCHIVE_URL.format(archive.name), "format": "7z", "size": archive.stat().st_size,
                    "sha256": pr.sha256(archive), "file_count": len(files), "total_size": sum(f["size"] for f in files)},
        "files": files,
        "empty_dirs": [alpha_path(d) for d in s.get("empty_dirs") or []],
        # The managed d2rloader.toml carries the save format (toml_problems), so no player setting is required.
        "compatibility": {"game_builds": s["compatibility"]["game_builds"], "loader_versions": [LOADER["version"]],
                          "loader_builds": [LOADER], "required_settings": []},
        "saves": {"folder": ALPHA, **saves},
        **({"release_notes_header_image": s["release_notes_header_image"]} if "release_notes_header_image" in s else {}),
    }


def alpha_problems(alpha: dict, standard: dict) -> list:
    """The Alpha manifest against the Standard one it came from: same build, only the profile files differ."""
    bad = []
    same = ("display_version", "release_date", "status", "min_launcher_version")
    bad += [f"{k} differs from Standard" for k in same if alpha.get(k) != standard.get(k)]
    if alpha["compatibility"]["game_builds"] != standard["compatibility"]["game_builds"]:
        bad.append("game builds differ from Standard")
    if (alpha["product_id"], alpha["install_root"], alpha["saves"]["folder"]) != (ALPHA_PRODUCT, f"mods/{ALPHA}", ALPHA):
        bad.append("not the PD2RLeague profile")
    a = {f["path"]: f for f in alpha["files"]}
    s = {alpha_path(f["path"]): f for f in standard["files"]}
    if set(a) != set(s):
        bad.append(f"file sets differ: {sorted(set(a) ^ set(s))[:5]}")
    for p in set(a) & set(s):
        if p in {alpha_path(m) for m in MODINFO}:
            if (a[p]["size"], a[p]["sha256"]) != (len(modinfo(ALPHA)), hashlib.sha256(modinfo(ALPHA)).hexdigest()):
                bad.append(f"{p} is not the PD2RLeague modinfo")
        elif (a[p]["size"], a[p]["sha256"]) != (s[p]["size"], s[p]["sha256"]):
            bad.append(f"{p}: bytes differ from Standard")
        want = "managed" if p == LOADER_TOML else s[p]["ownership"]
        if a[p]["ownership"] != want:
            bad.append(f"{p}: ownership {a[p]['ownership']}, not {want}")
    return bad


def stage(manifest: Path, manifest_sha: str, tree: Path, loader: Path, out: Path) -> Path:
    """Verify every input, then write out/ (see the module docstring). Returns the Alpha manifest's path."""
    pr = toolkit_release()
    check_out(out, tree)
    standard = read_standard(manifest, manifest_sha, pr)
    if loader.stat().st_size != LOADER["size"] or pr.sha256(loader) != LOADER["sha256"]:
        raise StageError(f"{loader.name} is not the official D2RLoader {LOADER['version']} (size or SHA-256)")
    bad = tree_problems(tree, standard, pr)
    if bad:
        raise StageError(f"{tree} is not exactly the release:\n  " + "\n  ".join(bad[:20]))
    required = [(r["key"], r["value"]) for r in standard["compatibility"]["required_settings"] if r["file"] == LOADER_TOML]
    bad = toml_problems((tree / LOADER_TOML).read_bytes(), required)
    for rel in MODINFO:
        why = modinfo_problem((tree / rel).read_bytes(), STANDARD)
        if why:
            bad.append(f"{rel} is not the Standard modinfo: {why}")
    if bad:
        raise StageError("\n".join(bad))

    created = not out.exists()
    out.mkdir(parents=True, exist_ok=True)
    try:
        mod = out / ALPHA
        files = []
        for f in standard["files"]:
            rel = alpha_path(f["path"])
            dest = mod / rel
            dest.parent.mkdir(parents=True, exist_ok=True)
            if f["path"] in MODINFO:
                dest.write_bytes(modinfo(ALPHA))
                f = {"path": rel, "size": dest.stat().st_size, "sha256": pr.sha256(dest), "ownership": f["ownership"]}
            else:
                shutil.copyfile(tree / f["path"], dest)
                f = {"path": rel, "size": f["size"], "sha256": f["sha256"],
                     "ownership": "managed" if rel == LOADER_TOML else f["ownership"],
                     **({"previous_default_sha256": f["previous_default_sha256"]}
                        if "previous_default_sha256" in f and rel != LOADER_TOML else {})}
            files.append(f)
        for d in standard.get("empty_dirs") or []:
            (mod / alpha_path(d)).mkdir(parents=True, exist_ok=True)
        archive = out / f"{ALPHA}-{standard['display_version']}.7z"
        pr.write_7z(mod, archive)
        alpha = derive(standard, files, archive, pr)
        data = pr.json_bytes(alpha, compact=True)
        if len(data) > pr.MAX_SCHEMA3_MANIFEST:  # catalog_problems checks it too; refuse here whatever it does
            raise StageError(f"the Alpha manifest is {len(data)} B, over the launcher's schema 3 cap "
                             f"{pr.MAX_SCHEMA3_MANIFEST} B")
        bad = tree_problems(mod, alpha, pr) + alpha_problems(alpha, standard) + \
            pr.catalog_problems(alpha, man_bytes=data, archive=archive)
        if bad:
            raise StageError("staged Alpha refused:\n  " + "\n  ".join(bad[:20]))
        path = out / "release-manifest.json"
        path.write_bytes(data)
        return path
    except BaseException:
        if created:
            shutil.rmtree(out, ignore_errors=True)
        else:
            for p in out.iterdir():
                shutil.rmtree(p) if p.is_dir() else p.unlink()
        raise


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--manifest", type=Path, required=True)
    ap.add_argument("--manifest-sha256", required=True)
    ap.add_argument("--tree", type=Path, required=True)
    ap.add_argument("--loader", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    a = ap.parse_args(argv)
    try:
        path = stage(a.manifest, a.manifest_sha256, a.tree, a.loader, a.out)
    except (StageError, OSError, ValueError, RuntimeError) as e:
        print(f"alpha_stage: {e}", file=sys.stderr)
        return 1
    alpha = json.loads(path.read_bytes())
    print(f"{alpha['release_id']}: {len(alpha['files'])} files, {alpha['archive']['size']:,} B archive, "
          f"manifest sha256 {hashlib.sha256(path.read_bytes()).hexdigest()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
