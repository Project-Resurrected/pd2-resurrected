"""Replace the painted liquids of 2.5D maps by D2R's own moving ones, in finished mod data (#3644, #3646).

    py -3 tools/native_lava_maps.py MOD_DATA --game D2R [--toolkit T] [--require]

Runs after the 2.5D images are linked or laid, for install.ps1 and release.yml alike. A map opts in with one file,
tools/native_liquid_<slug>.py (native_liquid_lava.py is the example):

    MAPS = ("name", ...)   # export names, as in hd/env/preset/pd2r25d/<name>.json; no map in two modules
    ENTITY_LIMITS = {"name": 6200}   # optional, only for painted layouts already over 6000 entities
    def build(context: Context) -> list[Path]: ...   # once per map on a cache miss, maps run in parallel
    def fits(m: str, mod: Path, export: Path) -> bool: ...   # optional, replaces the single-page Floor check
    def extra_inputs(m: str) -> list[Path]: ...   # optional, additional files read by fits or build, e.g. the original DS1

build returns fragment folders below context.out, in merge order (format: native_lava_overlay.py). Every new file of a
fragment goes below hd/env/model/pd2r_<slug>/ or hd/env/texture/pd2r_<slug>/. Each map ships at least one file.
List extra scripts and helpers from tools/ in SOURCES for the fragment cache key. The module itself and SHARED are
always included. A sibling inventory outside MOD_DATA lets link_maps.py undo even a retired module or an interrupted copy.
The driver keys every <map>[_xN]_floor_atlas JSON/PNG pair. For multiple pages supply fits to check all pages against the
installed geometry. Return False for a mismatch. The driver tries older candidates before falling back to painted art.

The result is made from the game's own files, so it is never committed: fragments and the merged overlay are kept in
PD2R_CACHE\\native-lava (else .cache\\native-lava) by their inputs, and an unchanged install only copies. MOD_DATA's map images
may be hard links or junctions into the shared 2.5D cache: a file is replaced by a rename, never written through. Without the
game's files or a module's 1x exports its maps keep the painted liquid (--require, for a release: an error).
"""
import argparse
import contextlib
import hashlib
import importlib.util
import itertools
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from collections.abc import Callable
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
from pathlib import Path
from types import ModuleType

sys.dont_write_bytecode = True
TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import model_lod_records as rec  # noqa: E402

DATA = TOOLS.parent / "files/data"
# the code every module's key covers; a module's own file is added to it
SHARED = ("native_lava_maps.py", "native_lava.py", "native_lava_overlay.py", "model_lod_records.py", "pd2_25d_stage.py")
CACHE = Path(os.environ["PD2R_CACHE"]) / "native-lava" if os.environ.get("PD2R_CACHE") else TOOLS.parent / ".cache/native-lava"
MOST_ENTITIES, MOST_BYTES = 6000, 7_000_000   # per preset; pd2_25d_stage.scene_budget measured 8,620 / 7,999,943 in the game


class Missing(Exception):
    """An input this machine does not have."""


@dataclass(frozen=True)
class Context:
    """What build() gets for one map."""
    map: str
    mod: Path           # the installed mod's data folder, painted; only read
    export: Path        # the map's 1x floor atlas export the installed floor models were cut from
    tiles: Path         # DT1s the repo lacks, from the game, by their lower-case data/global/tiles path
    out: Path           # this map's own folder: write the fragments here
    max_entities: int   # most entities the finished preset may have
    max_bytes: int      # largest finished preset in bytes
    run: Callable[..., None]   # run(script, *args): tools/<script> with these args and --map, --mod, --export


def modules() -> dict[str, ModuleType]:
    """{slug: module} of tools/native_liquid_*.py, by slug."""
    out, taken = {}, set()
    for f in sorted(TOOLS.glob("native_liquid_*.py")):
        slug = f.stem.removeprefix("native_liquid_")
        if not re.fullmatch(r"[a-z0-9_]+", slug):
            raise ValueError(f"{f.name}: invalid liquid slug")
        spec = importlib.util.spec_from_file_location(f.stem, f)
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        names = getattr(mod, "MAPS", None)
        if not (isinstance(names, tuple) and names and all(isinstance(n, str) and re.fullmatch(r"[a-z0-9_]+", n) for n in names)):
            raise ValueError(f"{f.name}: MAPS must be a tuple of export names")
        if not callable(getattr(mod, "build", None)):
            raise ValueError(f"{f.name}: missing build(context)")
        for m, limit in getattr(mod, "ENTITY_LIMITS", {}).items():
            if m not in names or not isinstance(limit, int) or not MOST_ENTITIES < limit <= 6200:
                raise ValueError(f"{f.name}: ENTITY_LIMITS must name an opted-in map and a limit from 6001 to 6200")
        if len(set(names)) != len(names) or taken & set(names):
            raise ValueError(f"{f.name}: a map is named twice")
        taken |= set(names)
        out[slug] = mod
    return out


def preset(m: str) -> str:
    return f"hd/env/preset/pd2r25d/{m}.json"


def entity_limit(module, m: str, mod: Path) -> int:
    """Only an already oversized painted scene can opt in to more room for its existing art (#2846)."""
    limit = getattr(module, "ENTITY_LIMITS", {}).get(m)
    if limit is not None and len(json.loads((mod / preset(m)).read_text("utf-8"))["entities"]) > MOST_ENTITIES:
        return limit
    return MOST_ENTITIES


def own(slug: str) -> tuple[str, str]:
    """The folders only this module writes."""
    return f"hd/env/model/pd2r_{slug}", f"hd/env/texture/pd2r_{slug}"


def put(src: Path, root: Path, rel: str) -> None:
    """root/rel becomes a copy of src. The old file is renamed over, so a hard link's other names keep their bytes; a folder
    that leads out of root (a junction into the shared cache) is refused."""
    dst = root / rel
    if dst.parent.resolve() != (root.resolve() / rel).parent:
        raise ValueError(f"{rel} would be written outside {root}")
    dst.parent.mkdir(parents=True, exist_ok=True)
    tmp = dst.with_name(f"{dst.name}.{os.getpid()}.tmp")
    try:
        shutil.copyfile(src, tmp)
        os.replace(tmp, dst)
    finally:
        tmp.unlink(missing_ok=True)


def inventory(mod: Path) -> Path:
    """Beside the data tree so this never becomes a packed game file."""
    return mod.with_name(f".{mod.name}.native-liquids.json")


def digest(path: Path) -> str:
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def assets(mod: Path, applied: dict, files) -> set[str]:
    """Validate the entire inventory before touching anything. Never follow a replaced parent into a shared cache."""
    if not applied or not all(re.fullmatch(r"[a-z0-9_]+", name) for slug, maps in applied.items() for name in (slug, *maps)):
        raise ValueError("invalid native liquid inventory")
    shared = {rec.LOD_DESC, rec.RECORDS, *(preset(m) for maps in applied.values() for m in maps)}
    prefixes = tuple(d + "/" for slug in applied for d in own(slug))
    root = mod.resolve()
    for rel in files:
        if (rel not in shared and not rel.startswith(prefixes) or ".." in Path(rel).parts or ":" in rel
                or Path(rel).as_posix() != rel or (mod / rel).resolve() != root / rel):
            raise ValueError(f"unsafe native liquid output: {rel}")
    return set(files) - shared


def remember(mod: Path, applied: dict, root: Path, files) -> dict:
    """Commit the complete write plan before the first replacement. Restore can run again after any interruption."""
    plan = {"modules": applied, "files": {rel: digest(root / rel) for rel in files}}
    with tempfile.NamedTemporaryFile(dir=mod.parent, delete=False, mode="w", encoding="utf-8") as tmp:
        json.dump(plan, tmp)
    os.replace(tmp.name, inventory(mod))
    return plan


def legacy(mod: Path, source: Path) -> dict | None:
    """#3645 wrote assets, the LOD table and records before any scenes. Verify ownership even between those scene writes."""
    models, textures = own("lava")
    if not (mod / models).is_dir() or not (mod / rec.RECORDS).is_file():
        return None
    records = {r["path"]: r for r in json.loads((mod / rec.RECORDS).read_text("utf-8"))["models"]}
    maps, files, added = [], [rec.LOD_DESC, rec.RECORDS], set()
    interrupted = False
    for m in ("lava1", "lava3", "lava5"):
        scene = mod / preset(m)
        prefix = f"data/{models}/{m}/"
        pattern = re.compile(prefix + r"(terrain|rock_\d+_\d+_\d+|(?:bank|lava)_\d+_\d+)\.model")
        registered = {path for path in records if pattern.fullmatch(path)}
        raw = scene.read_bytes() if scene.is_file() else None
        if raw and b"pd2r_lava_" in raw:
            refs = {d["path"] for d in json.loads(raw)["dependencies"]["models"] if pattern.fullmatch(d["path"])}
            files.append(preset(m))
        elif registered:
            # No scene evidence yet. Require unchanged paint, matching models and an exact LOD-table delta below.
            if raw != (source / preset(m)).read_bytes():
                raise ValueError(f"unrecognized legacy lava preset: {m}")
            interrupted = True
            refs = registered
        else:
            continue
        if prefix + "terrain.model" not in refs or not refs <= registered:
            raise ValueError(f"incomplete legacy lava records: {m}")
        maps.append(m)
        flow = f"{textures}/{m}/lava_flow.texture"
        for path in refs:
            rel = path[5:-6] + "_lod0.model"
            lod = records[path]["lods"][0]
            if rec.size_crc(mod / rel) != (lod["file_size"], lod["file_crc"]):
                raise ValueError(f"modified legacy lava model: {rel}")
            added.add(rec.fnv1a(path))
            files.append(rel)
            if flow not in files and (mod / rel).name.startswith("lava_") and ("data/" + flow).encode() in (mod / rel).read_bytes():
                files.append(flow)
        if flow not in files:
            raise ValueError(f"no verified legacy lava flow reference: {m}")
    if not maps:
        return None
    applied = {"lava": maps}
    assets(mod, applied, files)
    if interrupted:
        before = rec.lod_entries((source / rec.LOD_DESC).read_bytes())
        after = rec.lod_entries((mod / rec.LOD_DESC).read_bytes())
        if after.keys() - before.keys() != added or any(after.get(k) != v for k, v in before.items()):
            raise ValueError("legacy lava records do not explain the installed LOD table")
    return remember(mod, applied, mod, files)


def restore(mod: Path, source: Path = DATA) -> bool:
    """Restore exactly the previous run, even after a module drops a layout or disappears."""
    journal = inventory(mod)
    plan = json.loads(journal.read_text("utf-8")) if journal.is_file() else legacy(mod, source)
    if not plan:
        return False
    files = plan["files"]
    added = assets(mod, plan["modules"], files)
    # A base install or a previous restore may have put some originals back. Check the entire set before
    # removing any model or texture: even a whitespace edit can leave a scene pointing at those assets.
    ours = {rel for rel in files if (mod / rel).is_file() and digest(mod / rel) == files[rel]}
    shared = {preset(m) for maps in plan["modules"].values() for m in maps}
    if rec.LOD_DESC in files:
        shared.add(rec.LOD_DESC)
    for rel in shared - ours:
        if (mod / rel).exists() and digest(mod / rel) != digest(source / rel):
            raise ValueError(f"cannot restore a modified native liquid file: {rel}")
    models = {"data/" + rel.removesuffix("_lod0.model") + ".model" for rel in added if rel.endswith("_lod0.model")}
    restored_records = None
    if models and (mod / rec.RECORDS).is_file():
        records = json.loads((mod / rec.RECORDS).read_text("utf-8"))["models"]
        kept = [r for r in records if r["path"] not in models]
        if rec.RECORDS in ours:
            restored_records = rec.text(kept)
        elif len(kept) != len(records):
            raise ValueError("modified loader records still reference native liquid models")
    for rel in ours - added - {rec.RECORDS}:
        put(source / rel, mod, rel)
    if restored_records is not None:
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "r").write_text(restored_records, "utf-8", newline="\n")
            put(Path(tmp) / "r", mod, rec.RECORDS)
    for rel in ours & added:
        (mod / rel).unlink()
    for rel in added:
        folder = (mod / rel).parent
        while len(folder.relative_to(mod).parts) >= 4:   # stop after pd2r_<slug>, and at any other file
            try:
                folder.rmdir()
            except OSError:
                break
            folder = folder.parent
    journal.unlink()
    return True


def lay(overlay: Path, mod: Path, liquids=None) -> int:
    """Copy the overlay into MOD, the presets last: until then the painted map stays whole."""
    files = [f.relative_to(overlay).as_posix() for f in overlay.rglob("*") if f.is_file() and f != overlay / "done"]
    if inventory(mod).exists():
        raise ValueError("restore the previous native liquids before applying another overlay")
    if liquids is None:
        liquids = modules()
    applied = {slug: [m for m in module.MAPS if preset(m) in files] for slug, module in liquids.items()}
    applied = {slug: maps for slug, maps in applied.items() if maps}
    for rel in assets(mod, applied, files):
        if os.path.lexists(mod / rel):
            raise ValueError(f"native liquid output already exists: {rel}")
    remember(mod, applied, overlay, files)
    for rel in sorted(files, key=lambda f: (f.startswith("hd/env/preset/"), f in (rec.LOD_DESC, rec.RECORDS), f)):
        put(overlay / rel, mod, rel)
    return len(files)


def inputs(mod: Path, maps: tuple) -> tuple[dict, dict]:
    """({map: its row of pd2_25d_install.maps}, {map: {1x export folder: digest}}, newest first, one per content). Missing when one is not
    here. The shared cache also holds other branches' exports, so the newest need not be the installed map's."""
    try:
        import scipy  # noqa: F401  (the lava tools need it)
    except ImportError:
        raise Missing("Python has no scipy") from None
    import pd2_25d_install as install
    import pd2_art_gen
    rows = {Path(m["name"]).stem: m for m in install.maps(DATA)}
    exports = {}
    for m in maps:
        if m not in rows or not (mod / preset(m)).is_file():
            raise Missing(f"no installed 2.5D map {m}")
        found = {}
        for export in pd2_art_gen.exports_of(Path(install.default_cache()), m):
            try:
                found.setdefault(atlas(export, m), export)
            except FileNotFoundError:   # incomplete pair, or pruned while we looked
                continue
        if not found:
            raise Missing(f"the 2.5D cache has no finished export of {m}")
        exports[m] = {folder: digest for digest, folder in found.items()}
    if not all((mod / d).is_dir() for d in install.IMAGES):
        raise Missing(f"{mod} has no 2.5D map images")
    return {m: rows[m] for m in maps}, exports


def atlas(export: Path, m: str) -> str:
    """Every floor page by name and content, including the split atlases of Poisoned Well."""
    import cosmetics_art as art
    pages = {f"{m}_floor_atlas"}
    pages.update(f.stem for f in export.glob(f"{m}_x*_floor_atlas.*") if re.fullmatch(rf"{m}_x\d+_floor_atlas", f.stem))
    return art.digest([export / (page + ext) for page in pages for ext in (".json", ".png")], base=export)


def fitting(mod: Path, exports: dict, fits=None, proven=None) -> dict:
    """{map: the newest export whose atlas the installed floor models were cut from}."""
    def matches(m, export):
        if proven and export == proven[m]:
            return True
        try:
            if fits is not None:
                return fits(m, mod, export)
            import native_lava
            if any(export.glob(f"{m}_x*_floor_atlas.json")):
                return False   # only a map-specific check can verify split pages
            native_lava.Floor(m, mod, export)
        except (AssertionError, LookupError, ValueError, FileNotFoundError, SystemExit):
            return False
        return True

    out = {m: next((e for e in found if matches(m, e)), None) for m, found in exports.items()}
    if lost := [m for m, e in out.items() if e is None]:
        raise Missing(f"no finished export in the 2.5D cache fits the installed {', '.join(lost)}")
    return out


def floor_headers(mod: Path, files: list[Path]):
    """Floor uses the installed albedo dimensions to locate bands. Follow the model's actual (possibly shared) atlas."""
    from pd2_25d_stage import _texture_refs
    textures = {ref for f in files if f.name.startswith("rock_") for ref in _texture_refs(f.read_bytes())
                if ref.endswith(b"_alb.texture")}
    for ref in sorted(textures):
        path = mod / ref.decode().removeprefix("data/")
        with path.open("rb") as f:
            header = f.read(16)
        if len(header) < 16 or not all(int.from_bytes(header[i:i+4], "little") for i in (8, 12)):
            raise Missing(f"invalid floor texture header: {path}")
        yield ref
        yield header


def key_of(mod: Path, game: Path, toolkit: Path, module: ModuleType, rows: dict) -> str:
    """The digest of everything a module's fragments follow from but the exports."""
    import cosmetics_art as art
    import numpy
    import scipy
    from pd2_25d_install import IMAGES
    sources = [Path(module.__file__), *(TOOLS / f for f in (*SHARED, *getattr(module, "SOURCES", ())))]
    root = art.digest(sources, art.renderer(game, toolkit), numpy.__version__.encode(), scipy.__version__.encode(), base=TOOLS)
    files = [mod / preset(m) for m in rows]
    for m in rows:
        for d in json.loads((mod / preset(m)).read_text("utf-8"))["dependencies"]["models"]:
            f = mod / d["path"][len("data/"):].replace(".model", "_lod0.model")
            if d["path"].startswith("data/" + IMAGES[0]):
                files.append(f)
    parts = [json.dumps(rows, sort_keys=True).encode()]
    parts += [(DATA / "global/tiles" / r).read_bytes() for m in rows for r in (rows[m]["name"], *rows[m]["dt1"])
              if (DATA / "global/tiles" / r).is_file()]
    try:
        files = list(dict.fromkeys(files))
        parts.extend(floor_headers(mod, files))
        if hasattr(module, "extra_inputs"):
            for m in rows:
                for path in module.extra_inputs(m):
                    parts.extend((m.encode(), path.name.encode(), path.read_bytes()))
        return art.digest(files, root.encode(), *parts, base=mod)
    except FileNotFoundError as e:
        raise Missing(f"missing geometry input: {e}") from e


def casclib() -> None:
    dll = Path(os.environ["MODKIT_CASCLIB"])
    if not dll.is_file():
        raise Missing(f"no CascLib at {dll} (toolkit tools/build_casclib.ps1, or set MODKIT_CASCLIB)")


def assetkit_env(tmp: Path, game: Path) -> dict:
    # its own AssetKit config: a machine's own one may wait for a game slot's lock, which the running install holds
    (tmp / "site.toml").write_text(f"[paths]\nwork = {json.dumps((tmp / 'casc').as_posix())}\n", "utf-8")
    return {"ASSETKIT_CONFIG": str(tmp / "site.toml"), "ASSETKIT_CASC_GAME": str(game)}


def fragments_of(mod: Path, game: Path, toolkit: Path, slug: str, module) -> Path:
    """A module's finished fragments from the cache, built when they are not there."""
    import cosmetics_art as art
    maps = module.MAPS
    rows, exports = inputs(mod, maps)
    base = key_of(mod, game, toolkit, module, rows).encode()

    def key(chosen):
        return art.digest([], base, *(exports[m][chosen[m]].encode() for m in maps), base=mod)

    # A hit proves that combination fits, but each layout may also have a newer fitting export.
    proven = None
    for combo in itertools.product(*(exports[m] for m in maps)):
        candidate = dict(zip(maps, combo))
        if (CACHE / f"frag-{slug}-{key(candidate)}" / "done").is_file():
            proven = candidate
            break
    chosen = fitting(mod, exports, getattr(module, "fits", None), proven)

    def make(out):
        casclib()
        build(out, mod, game, slug, module, rows, chosen)

    return art.cached(f"frag-{slug}", key(chosen), make, CACHE)


def build(out: Path, mod: Path, game: Path, slug: str, module, rows: dict, exports: dict) -> None:
    """Save each map's fragment order and effective entity limit for the final merge."""
    from modkit.casc import Storage
    with tempfile.TemporaryDirectory(prefix="native-liquid-") as tmp:
        tmp = Path(tmp)
        (tmp / "tiles").mkdir()
        storage = Storage(game)
        try:
            for rel in sorted({r for m in rows for r in rows[m]["dt1"] if not (DATA / "global/tiles" / r).is_file()}):
                (tmp / "tiles" / rel.lower()).parent.mkdir(parents=True, exist_ok=True)
                (tmp / "tiles" / rel.lower()).write_bytes(storage.read("data:data/global/tiles/" + rel.lower()))
        finally:
            storage.close()
        env = {**os.environ, **assetkit_env(tmp, game)}

        def fragments(m):
            def run(script, *args):
                r = subprocess.run([sys.executable, str(TOOLS / script), *map(str, args), "--map", m, "--mod", str(mod),
                                    "--export", str(exports[m])],
                                   env=env, cwd=TOOLS.parent, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
                if r.returncode:
                    raise RuntimeError(f"{script} failed for {m}:\n{r.stdout[-3000:]}")

            (out / m).mkdir()
            limit = entity_limit(module, m, mod)
            made = module.build(Context(m, mod, exports[m], tmp / "tiles", out / m, limit, MOST_BYTES, run))
            if any(not d.resolve().is_relative_to((out / m).resolve()) for d in made):
                raise RuntimeError(f"native_liquid_{slug}: {m}'s fragments must be below context.out")
            prefixes = tuple(d + "/" for d in own(slug))
            files = [f.relative_to(d / "data").as_posix() for d in made for f in (d / "data").rglob("*") if f.is_file()]
            if not files or not all(f.startswith(prefixes) for f in files):
                raise RuntimeError(f"native_liquid_{slug}: {m}'s new files must be below {' or '.join(own(slug))}, at least one")
            return {"dirs": [d.relative_to(out).as_posix() for d in made], "limit": limit}

        with ThreadPoolExecutor(len(rows)) as pool:
            made = dict(zip(rows, pool.map(fragments, rows)))
        (out / "fragments.json").write_text(json.dumps(made), "utf-8")


def overlay_of(mod: Path, game: Path, done: list[Path]) -> Path:
    """The merged overlay of the modules' finished fragments `done` for MOD, from the cache."""
    import cosmetics_art as art
    frags = {m: ([d / f for f in entry["dirs"]], entry["limit"]) for d in done
             for m, entry in json.loads((d / "fragments.json").read_text("utf-8")).items()}
    # a fragments folder is named by its inputs; the merge reads MOD's bin, records and presets besides
    key = art.digest([mod / f for f in (rec.LOD_DESC, rec.RECORDS, *map(preset, frags))],
                     *(d.name.encode() for d in done), base=mod)
    return art.cached("liquids", key, lambda out: merge(out, mod, game, frags), CACHE)


def merge(out: Path, mod: Path, game: Path, frags: dict) -> None:
    casclib()
    with tempfile.TemporaryDirectory(prefix="native-liquid-") as tmp:
        os.environ.update(assetkit_env(Path(tmp), game))
        import native_lava_overlay as overlay
        from assetkit.view import casc
        stock = casc.from_site()
        for m, (dirs, limit) in frags.items():
            report = overlay.merge(m, dirs, mod, out, lambda r: stock.find(r) is not None)
            size = (out / preset(m)).stat().st_size
            print(f"native liquid: {m}: {report['entities']} entities, {size:,} bytes, {report['new_models']} new models")
            if report["entities"] > limit or size > MOST_BYTES:
                raise RuntimeError(f"{m}'s preset is over {limit} entities or {MOST_BYTES} bytes")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("mod", type=Path, help="the finished mod data: <mod>.mpq/data, or out/data for a release")
    ap.add_argument("--game", required=True, type=Path, help="the D2R folder whose CASC holds the stock files")
    ap.add_argument("--toolkit", type=Path)
    ap.add_argument("--require", action="store_true", help="fail when an input is missing (a release)")
    a = ap.parse_args(argv)
    started = time.monotonic()
    if a.toolkit:
        os.environ["D2R_TOOLKIT"] = str(a.toolkit.resolve())   # pd2_table looks for a toolkit as soon as it is imported
    import pd2_table
    toolkit = pd2_table.toolkit(TOOLS.parent).resolve()
    if str(toolkit) not in sys.path:
        sys.path.insert(0, str(toolkit))
    os.environ["D2R_TOOLKIT"] = str(toolkit)   # for the lava tools
    os.environ.setdefault("MODKIT_CASCLIB", str(toolkit / "build/CascLib/Release/CascLib.dll"))
    game = a.game.resolve()

    def missing(e, maps):
        print(f"native liquid: {e}; " + ("a release needs it" if a.require else f"{', '.join(maps)}: the painted liquid stays"),
              file=sys.stderr if a.require else sys.stdout)

    found = modules()
    everything = [m for module in found.values() for m in module.MAPS]
    try:
        restore(a.mod)
        if not (game / ".build.info").is_file():
            raise Missing(f"no D2R game files in {game}")
        done = []
        for slug, module in found.items():
            try:
                done.append(fragments_of(a.mod, game, toolkit, slug, module))
            except Missing as e:   # this module's maps only; the others still get theirs
                missing(e, module.MAPS)
                if a.require:
                    return 1
        if not done:
            return 0
        overlay = overlay_of(a.mod, game, done)
    except Missing as e:
        missing(e, everything)
        return 1 if a.require else 0
    print(f"native liquid: {lay(overlay, a.mod, found)} files from {overlay} in {time.monotonic() - started:.0f} s")
    import cosmetics_art as art
    with contextlib.suppress(OSError):   # another install may prune the same entries
        art.prune(CACHE)
    return 0


if __name__ == "__main__":
    sys.exit(main())
