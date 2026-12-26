"""Replace the painted lava of the Phlegethon maps by D2R's own moving lava, in finished mod data (#3644).

    py -3 tools/native_lava_maps.py MOD_DATA --game D2R [--toolkit T] [--require]

Runs native_lava.py, native_lava_dress.py and native_lava_overlay.py's merge for each map in MAPS, after the 2.5D images are linked or
laid. The result is made from the game's own files, so it is never committed: it is kept in PD2R_CACHE\\native-lava (else
.cache\\native-lava) by its inputs, and an unchanged install only copies it. MOD_DATA's map images may be hard links or junctions
into the shared 2.5D cache: a file is replaced by a rename, never written through. Without the game's files or the maps' 1x exports the
painted lava stays (--require, for a release: an error).
"""
import argparse
import contextlib
import itertools
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.dont_write_bytecode = True
TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import model_lod_records as rec  # noqa: E402

DATA = TOOLS.parent / "files/data"
MAPS = ("lava1", "lava3", "lava5")
PRESETS = [f"hd/env/preset/pd2r25d/{m}.json" for m in MAPS]
OWN = ("hd/env/model/pd2r_lava", "hd/env/texture/pd2r_lava")   # only this step writes here
CACHE = Path(os.environ["PD2R_CACHE"]) / "native-lava" if os.environ.get("PD2R_CACHE") else TOOLS.parent / ".cache/native-lava"
MOST_ENTITIES, MOST_BYTES = 6000, 7_000_000   # per preset; pd2_25d_stage.scene_budget measured 8,620 / 7,999,943 in the game


class Missing(Exception):
    """An input this machine does not have."""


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


def restore(mod: Path, source: Path = DATA) -> bool:
    """Take a former run's lava off MOD: the painted presets, the bin and the records as before it. link_maps.py compares them."""
    if not any((mod / d).exists() for d in OWN):
        return False
    for rel in [*PRESETS, rec.LOD_DESC]:
        put(source / rel, mod, rel)
    records = mod / rec.RECORDS
    if records.is_file():
        kept = [r for r in json.loads(records.read_text("utf-8"))["models"] if "/pd2r_lava/" not in r["path"]]
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "r").write_text(rec.text(kept), "utf-8", newline="\n")
            put(Path(tmp) / "r", mod, rec.RECORDS)
    for d in OWN:
        if (mod / d).exists():
            shutil.rmtree(mod / d)
    return True


def lay(overlay: Path, mod: Path) -> int:
    """Copy the overlay into MOD, the presets last: until then the painted map stays whole."""
    files = [f.relative_to(overlay).as_posix() for f in overlay.rglob("*") if f.is_file() and f != overlay / "done"]
    for rel in sorted(files, key=lambda f: (f in PRESETS, f in (rec.LOD_DESC, rec.RECORDS), f)):
        put(overlay / rel, mod, rel)
    return len(files)


def inputs(mod: Path) -> tuple[dict, dict]:
    """({map: its row of pd2_25d_install.maps}, {map: its 1x export folders, newest first, one per content}); Missing when one is not
    here. The shared cache also holds other branches' exports, so the newest need not be the installed map's."""
    try:
        import scipy  # noqa: F401  (the lava tools need it)
    except ImportError:
        raise Missing("Python has no scipy") from None
    import pd2_25d_install as install
    import pd2_art_gen
    rows = {Path(m["name"]).stem: m for m in install.maps(DATA)}
    exports = {}
    for m in MAPS:
        found = {}
        for export in pd2_art_gen.exports_of(Path(install.default_cache()), m):
            found.setdefault(atlas(export, m), export)
        if not found:
            raise Missing(f"the 2.5D cache has no finished export of {m}")
        exports[m] = list(found.values())
    if not all((mod / d).is_dir() for d in install.IMAGES):
        raise Missing(f"{mod} has no 2.5D map images")
    return {m: rows[m] for m in MAPS}, exports


def atlas(export: Path, m: str) -> tuple:
    return tuple((export / f"{m}_floor_atlas{x}").read_bytes() for x in (".json", ".png"))


def fitting(mod: Path, exports: dict) -> dict:
    """{map: the newest export whose atlas the installed floor models were cut from}."""
    import native_lava

    def fits(m, export):
        try:
            native_lava.Floor(m, mod, export).lava_cells()
        except (AssertionError, LookupError, ValueError, SystemExit):   # triangles without a tile, a tile it lacks, no lava
            return False
        return True

    out = {m: next((e for e in found if fits(m, e)), None) for m, found in exports.items()}
    if lost := [m for m, e in out.items() if e is None]:
        raise Missing(f"no finished export in the 2.5D cache fits the installed {', '.join(lost)}")
    return out


def key_of(mod: Path, game: Path, toolkit: Path, rows: dict) -> str:
    """The digest of everything the result follows from but the exports."""
    import cosmetics_art as art
    import numpy
    import scipy
    from pd2_25d_install import IMAGES
    root = art.digest([*TOOLS.glob("native_*.py"), *(TOOLS / f for f in ("model_lod_records.py", "pd2_25d_stage.py", "pd2_blank_tiles.py"))],
                      art.renderer(game, toolkit), numpy.__version__.encode(), scipy.__version__.encode(), base=TOOLS)
    files = [mod / f for f in (*PRESETS, rec.LOD_DESC, rec.RECORDS)]
    for rel in PRESETS:
        for d in json.loads((mod / rel).read_text("utf-8"))["dependencies"]["models"]:
            f = mod / d["path"][len("data/"):].replace(".model", "_lod0.model")
            if d["path"].startswith("data/" + IMAGES[0]):
                files.append(f)
    parts = [json.dumps(rows, sort_keys=True).encode()]
    parts += [(DATA / "global/tiles" / r).read_bytes() for m in MAPS for r in (rows[m]["name"], *rows[m]["dt1"])
              if (DATA / "global/tiles" / r).is_file()]
    return art.digest(list(dict.fromkeys(files)), root.encode(), *parts, base=mod)


def overlay_of(mod: Path, game: Path, toolkit: Path) -> Path:
    """The finished overlay for MOD from the cache, built when it is not there."""
    import cosmetics_art as art
    rows, exports = inputs(mod)
    base = key_of(mod, game, toolkit, rows).encode()

    def key(chosen):   # the floor textures are the exports' pictures upscaled: their bytes follow from the export
        return art.digest([], base, *(part for m in MAPS for part in atlas(chosen[m], m)), base=mod)

    for combo in itertools.product(*(exports[m] for m in MAPS)):   # a finished overlay proves that its exports fit
        done = CACHE / f"lava-{key(dict(zip(MAPS, combo)))}"
        if (done / "done").is_file():
            os.utime(done / "done")   # last used, for prune
            return done
    dll = Path(os.environ["MODKIT_CASCLIB"])
    if not dll.is_file():
        raise Missing(f"no CascLib at {dll} (toolkit tools/build_casclib.ps1, or set MODKIT_CASCLIB)")
    chosen = fitting(mod, exports)
    return art.cached("lava", key(chosen), lambda out: build(out, mod, game, toolkit, rows, chosen), CACHE)


def build(out: Path, mod: Path, game: Path, toolkit: Path, rows: dict, exports: dict) -> None:
    from modkit.casc import Storage
    with tempfile.TemporaryDirectory(prefix="native-lava-") as tmp:
        tmp = Path(tmp)
        storage = Storage(game)
        try:
            for rel in sorted({r for m in MAPS for r in rows[m]["dt1"] if not (DATA / "global/tiles" / r).is_file()}):
                (tmp / "tiles" / rel.lower()).parent.mkdir(parents=True, exist_ok=True)
                (tmp / "tiles" / rel.lower()).write_bytes(storage.read("data:data/global/tiles/" + rel.lower()))
        finally:
            storage.close()
        # its own AssetKit config: a machine's own one may wait for a game slot's lock, which the running install holds
        (tmp / "site.toml").write_text(f"[paths]\nwork = {json.dumps((tmp / 'casc').as_posix())}\n", "utf-8")
        env = {**os.environ, "ASSETKIT_CONFIG": str(tmp / "site.toml"), "ASSETKIT_CASC_GAME": str(game)}

        def tool(script, m, *args):
            r = subprocess.run([sys.executable, str(TOOLS / script), *args, "--map", m, "--mod", str(mod), "--export", str(exports[m])],
                               env=env, cwd=TOOLS.parent, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            if r.returncode:
                raise RuntimeError(f"{script} failed for {m}:\n{r.stdout[-3000:]}")

        def fragments(m):
            surface, dress = tmp / m / "surface", tmp / m / "dress"
            tool("native_lava.py", m, "--out", str(surface))
            tool("native_lava_dress.py", m, "--surface", str(surface), "--tiles", str(tmp / "tiles"), "--budget", str(MOST_ENTITIES),
                 "--out", str(dress))
            return [surface, dress]

        with ThreadPoolExecutor(len(MAPS)) as pool:
            frags = dict(zip(MAPS, pool.map(fragments, MAPS)))
        os.environ.update({k: env[k] for k in ("ASSETKIT_CONFIG", "ASSETKIT_CASC_GAME")})
        import native_lava_overlay as overlay
        from assetkit.view import casc
        stock = casc.from_site()
        for m, rel in zip(MAPS, PRESETS):
            report = overlay.merge(m, frags[m], mod, out, lambda r: stock.find(r) is not None)
            size = (out / rel).stat().st_size
            print(f"native lava: {m}: {report['entities']} entities, {size:,} bytes, {report['new_models']} new models")
            if report["entities"] > MOST_ENTITIES or size > MOST_BYTES:
                raise RuntimeError(f"{m}'s preset is over {MOST_ENTITIES} entities or {MOST_BYTES} bytes")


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
    try:
        restore(a.mod)
        if not (game / ".build.info").is_file():
            raise Missing(f"no D2R game files in {game}")
        done = overlay_of(a.mod, game, toolkit)
    except Missing as e:
        print(f"native lava: {e}; " + ("a release needs it" if a.require else "the Phlegethon maps keep their painted lava"),
              file=sys.stderr if a.require else sys.stdout)
        return 1 if a.require else 0
    print(f"native lava: {lay(done, a.mod)} files from {done} in {time.monotonic() - started:.0f} s")
    import cosmetics_art as art
    with contextlib.suppress(OSError):   # another install may prune the same entries
        art.prune(CACHE)
    return 0


if __name__ == "__main__":
    sys.exit(main())
