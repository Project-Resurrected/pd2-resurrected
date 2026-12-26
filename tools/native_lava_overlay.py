"""Merge native-environment fragments into one map's overlay, measure its size. native_lava_maps.py lays it.

    py -3 tools/native_lava_overlay.py merge --map lava1 --frag DIR [--frag DIR ...] --mod MOD_DATA --out DIR
    py -3 tools/native_lava_overlay.py size --overlay DIR --mod MOD_DATA

A fragment is DIR/data/hd/... (new files only) plus DIR/frag.json: map, add, replace_model, remove, terrain (the preset's
one terrain entity), models ({new model: donor of its LOD entry}), deps. MOD_DATA is an installed mod's data folder and is
only read. The overlay holds the new files, the changed preset, hd/model_lod_desc.bin and the loader's model records
(model_lod_records.py). `merge` needs the game's CASC (toolkit assetkit config) to prove stock references.
"""
import argparse
import json
import shutil
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import model_lod_records as rec  # noqa: E402
import pd2_table  # noqa: E402
import standalone_package as sp  # noqa: E402
from pd2_25d_stage import LOD_DESC, lod_entries  # noqa: E402

TOOLKIT = pd2_table.toolkit(Path(__file__).resolve().parent.parent)
HEADROOM = 505_249_114   # MAX_MPQ minus release 0.10.0's packed MPQ


class OverlayError(Exception):
    pass


def need(ok, why: str) -> None:
    if not ok:
        raise OverlayError(why)


def rel_of(path: str) -> str:
    """A game path (data/hd/..., any case or slash) as a path below the data folder."""
    p = path.replace("\\", "/").lower()
    return p[5:] if p.startswith("data/") else p


def lod_file(rel: str) -> str:
    return rel[:-6] + "_lod0.model" if rel.endswith(".model") else rel


def paths_in(node) -> list:
    """Every game file an entity names, at any depth (model, particles, physics shape)."""
    if isinstance(node, dict):
        return [p for v in node.values() for p in paths_in(v)]
    if isinstance(node, list):
        return [p for v in node for p in paths_in(v)]
    return [node] if isinstance(node, str) and node.replace("\\", "/").lower().startswith("data/hd/") else []


def is_terrain(entity: dict) -> bool:
    return any(c["type"] == "TerrainDefinitionComponent" for c in entity["components"])


def files_of(root: Path) -> list:
    return sorted(p.relative_to(root).as_posix() for p in root.rglob("*") if p.is_file())


def formats():
    if str(TOOLKIT) not in sys.path:
        sys.path.insert(0, str(TOOLKIT))
    from assetkit.formats import d2r_model, model_lod_desc
    return d2r_model, model_lod_desc


def read_model(path: Path):
    """(texture paths, [(bbMin, bbMax) per mesh]) of one model file."""
    dm, _ = formats()
    tree = dm.parse_tree(dm.Gr2File.read(path.read_bytes()))
    boxes = [m["ExtendedData"].obj for m in tree["Meshes"]]
    return [t["FromFileName"] for t in tree["Textures"]], [(b["bbMin"], b["bbMax"]) for b in boxes]


def merge_preset(preset: dict, frags: list) -> dict:
    """`preset` with the fragments applied: replace and remove first (both name what the installed preset has), then add."""
    ents, deps = preset["entities"], preset["dependencies"]
    was = {rel_of(p) for p in paths_in([preset["terrain"], ents])}
    swap, gone = {}, set()
    grounds = [f["terrain"] for f in frags if f.get("terrain")]
    need(len(grounds) < 2, "two fragments set the terrain")
    for f in frags:
        for old, new in f.get("replace_model", {}).items():
            need(rel_of(old) in was, f"replace target is not in the preset: {old}")
            need(swap.setdefault(rel_of(old), new) == new, f"two replacements of {old}")
        for name in f.get("remove", []):
            need(any(e["name"] == name for e in ents), f"remove target is not in the preset: {name}")
            gone.add(name)
    ents[:] = [e for e in ents if e["name"] not in gone]
    for e in ents:
        for c in e["components"]:
            if "filename" in c:
                c["filename"] = swap.get(rel_of(c["filename"]), c["filename"])
    if grounds:   # D2R reads the terrain from `entities` only; stock presets keep the same entity under `terrain` too
        ents[:] = [e for e in ents if not is_terrain(e)] + grounds
        preset["terrain"] = grounds[0]
    for f in frags:
        ents.extend(f.get("add", []))
    count = sum(map(is_terrain, ents))
    need(count == 1 if grounds else count < 2, f"the preset would have {count} terrain entities")
    for key in ("id", "name"):
        seen = set()
        for e in ents:
            need(e[key] not in seen, f"duplicate entity {key}: {e[key]}")
            seen.add(e[key])
    used = {}
    for p in paths_in([preset["terrain"], ents]):
        used.setdefault(rel_of(p), p)
    for kind, ext in (("models", ".model"), ("textures", ".texture"), ("particles", ".particles"), ("physics", ".physics")):
        paths = {rel_of(d["path"]): d["path"] for d in deps[kind]}
        paths = {k: v for k, v in paths.items() if k not in was or k in used}   # drop what no entity draws any more
        for p in [v for k, v in used.items() if k.endswith(ext)] + [p for f in frags for p in f.get("deps", {}).get(kind, [])]:
            paths.setdefault(rel_of(p), p)
        deps[kind] = [{"path": p} for p in paths.values()]
    return preset


def merge(mapname: str, frag_dirs: list, mod: Path, out: Path, stock) -> dict:
    """Write the overlay; `stock(rel)` says whether the game itself has a file. OUT may hold other maps' overlays: they share the bin
    and the records. -> a small report."""
    scene = f"hd/env/preset/pd2r25d/{mapname}.json"
    need(not (out / scene).exists(), f"{out} already has {mapname}")
    frags, donors, new_files = [], {}, set()
    for d in frag_dirs:
        f = json.loads((d / "frag.json").read_text("utf-8"))
        need(f["map"] == mapname, f"{d}: made for {f['map']}, not {mapname}")
        frags.append(f)
        for p, donor in f.get("models", {}).items():
            need(donors.setdefault(p, donor) == donor, f"two LOD donors for {p}")
        for rel in files_of(d / "data") if (d / "data").is_dir() else []:
            need(not (mod / rel).exists(), f"{d}: {rel} is already in the mod")
            need(not (out / rel).exists(), f"{d}: {rel} is in two fragments")
            (out / rel).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(d / "data" / rel, out / rel)
            new_files.add(rel.lower())

    def exists(path):
        rel = lod_file(rel_of(path))
        return rel in new_files or (mod / rel).is_file() or stock(rel)

    preset = merge_preset(json.loads((mod / scene).read_text("utf-8")), frags)
    refs = {d["path"] for kind in preset["dependencies"].values() for d in kind}
    refs |= set(paths_in([preset["terrain"], preset["entities"]]))
    own, models = {}, {f for f in new_files if f.endswith("_lod0.model")}
    need(models == {lod_file(rel_of(p)) for p in donors},
         f"model files and frag.json models differ: {sorted(models ^ {lod_file(rel_of(p)) for p in donors})[:5]}")
    for p in donors:
        stem = rel_of(p)[:-6]
        lods = [read_model(out / f"{stem}_lod{k}.model") for k in range(5) if f"{stem}_lod{k}.model" in new_files]
        need(len(lods) == sum(f.startswith(stem + "_lod") for f in new_files), f"{p}: LOD files are not lod0..lod4")
        need(all(f"{stem}_lod{k}.model" in new_files for k in range(len(lods))), f"{p}: a LOD is missing in between")
        refs.update(t for textures, _ in lods for t in textures if t)
        own[p] = [boxes for _, boxes in lods]
    lost = sorted(r for r in refs if not exists(r))
    need(not lost, f"{len(lost)} referenced files are nowhere: {lost[:5]}")

    raw = (out if (out / LOD_DESC).exists() else mod).joinpath(LOD_DESC).read_bytes()
    bounds = {p: [[f(b[i][a] for lod in lods for b in lod) for a in range(3)] for i, f in ((0, min), (1, max))]
              for p, lods in own.items()}
    table = formats()[1].add(raw, donors, bounds, own) if donors else raw
    before, after = lod_entries(raw), lod_entries(table)
    need(all(after.get(k) == v for k, v in before.items()) and len(after) == len(before) + len(donors),
         "a LOD entry was lost or changed")
    bare = sorted(r for r in refs if r.lower().endswith(".model") and rec.fnv1a(r.replace("\\", "/")) not in after)
    need(not bare, f"{len(bare)} models have no LOD entry: {bare[:5]}")

    (out / scene).parent.mkdir(parents=True, exist_ok=True)
    (out / scene).write_text(json.dumps(preset, separators=(",", ":")), "utf-8", newline="\n")
    if donors:
        (out / LOD_DESC).write_bytes(table)
        fresh = rec.records(out)
        need({r["path"] for r in fresh} >= {"data/" + rel_of(p) for p in donors}, "a new model got no loader record")
        (out / rec.RECORDS).write_text(
            rec.text(json.loads((mod / rec.RECORDS).read_text("utf-8"))["models"] + fresh), "utf-8", newline="\n")
    return {"entities": len(preset["entities"]), "new_models": len(donors), "files": len(files_of(out))}


def size(overlay: Path, mod: Path, stormlib: Path) -> dict:
    """Packed bytes of the changed files as the mod has them now and as the overlay has them."""
    storm, files = sp.load_stormlib(stormlib), files_of(overlay)
    with tempfile.TemporaryDirectory() as tmp:
        got = {}
        for label, root in (("old", mod), ("new", overlay)):
            members = [f for f in files if (root / f).is_file()]
            mpq = Path(tmp) / f"{label}.mpq"
            sp.build_mpq(storm, root, members, mpq)
            got[label] = mpq.stat().st_size
    delta = got["new"] - got["old"]
    return {**got, "delta": delta, "headroom_share": round(delta / HEADROOM, 5),
            "raw_new_files": sum((overlay / f).stat().st_size for f in files if not (mod / f).exists())}


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    m = sub.add_parser("merge")
    m.add_argument("--map", required=True)
    m.add_argument("--frag", type=Path, action="append", required=True)
    m.add_argument("--out", type=Path, required=True)
    m.add_argument("--mod", type=Path, required=True)
    s = sub.add_parser("size")
    s.add_argument("--overlay", type=Path, required=True)
    s.add_argument("--mod", type=Path, required=True)
    s.add_argument("--stormlib", type=Path, default=sp.default_stormlib())
    a = ap.parse_args(argv)
    try:
        if a.cmd == "merge":
            formats()
            from assetkit.view import casc
            game = casc.from_site()
            print(json.dumps(merge(a.map, a.frag, a.mod, a.out, lambda rel: game.find(rel) is not None)))
        else:
            print(json.dumps(size(a.overlay, a.mod, a.stormlib)))
    except (OverlayError, sp.PackageError, OSError, ValueError, KeyError) as e:
        print(f"native_lava_overlay: {e!r}" if isinstance(e, KeyError) else f"native_lava_overlay: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
