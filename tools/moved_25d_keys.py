"""Remake tools/data/pd2_25d_moved_keys.json: the 2.5D cache entries an edit of the key code must not build again (#3629).

    py -3 tools/moved_25d_keys.py old --checkout BASE --game D2R_DIR --toolkit DIR --out OLD.json
    py -3 tools/moved_25d_keys.py pair OLD.json --game D2R_DIR --toolkit DIR

Use it when an edit moves keys but not what the steps make. BASE is a checkout whose maps are all cached. `old` runs BASE's
own key code: it hashes each stage step's output once (tens of GB on the first run) and keeps the sums in the cache as an
install does. `pair` runs this checkout's key code on BASE's files/data, so a pair always names equal inputs; it hashes no
cache entry. Neither builds a map. The file also holds probe(): the keys of a made-up map. test_moved_25d_keys fails when
they move, so stale pairs never pass unseen. After an edit that does change the maps, empty the file's "keys" instead.
"""
import argparse
import json
import struct
import sys
import tempfile
from pathlib import Path
from unittest import mock

sys.dont_write_bytecode = True
TOOLS = Path(__file__).resolve().parent
FILE = TOOLS / "data" / "pd2_25d_moved_keys.json"


def tree_key(I, data: Path, build_info: bytes) -> str:
    return I.cache_key({".build.info": I.sha_bytes(build_info)}, data, I.MXL_REV, json.dumps(I.U.PINS, sort_keys=True),
                       I.maps(data))


def old_keys(I, data: Path, d2r: dict, env: dict, build_info: bytes, cache: Path) -> dict:
    """The names the maps of DATA are cached under by I (BASE's pd2_25d_install); a map with a step missing stops it."""
    def out(name, step, key):
        if not (cache / "maps" / key / ".done").exists():
            raise SystemExit(f"moved_25d_keys: {name}: the {step} step {key} is not cached; name a checkout whose maps are")
        return cache / "maps" / key / "out"
    tree, rows = tree_key(I, data, build_info), {}
    checked = json.loads((cache / "installed" / tree / I.MANIFEST).read_text("utf-8"))["checked"]
    for m in I.maps(data):
        name, k1 = m["name"], I.map_key(m, data, d2r, env)
        s1 = out(name, "stage 1x", k1)
        up = out(name, "upscale", I.upscale_key(s1, env))
        ka = I.art_key(name, s1 / "export", I.kept_sha(s1, "export"), I.kept_sha(up), env)
        up = out(name, "art", ka) if ka else up
        s4 = I.kept_sha(out(name, "stage 4x", I.step_key(step="stage 4x", stage1=k1, out1=I.kept_sha(s1, "1x"),
                                                        atlas=I.kept_sha(up))))
        light = I.light_key(m, data, d2r, s4, env)
        out(name, "light", light)
        rows[name] = {"stage": k1, "stage 4x sha": s4, "light": light}
    return {"data": str(data), "tree": tree, "checked": checked, "maps": rows}


def pairs(I, old: dict, d2r: dict, env: dict, build_info: bytes) -> dict:
    """{key by I (this checkout's pd2_25d_install): OLD's name for the same inputs}, those that differ."""
    data = Path(old["data"])
    with mock.patch.object(I, "MOVED", {}):
        got = {tree_key(I, data, build_info): old["tree"],
               I.git_digests(data, old["checked"])[I.S.LOD_DESC]: old["checked"][I.S.LOD_DESC]}
        for m in I.maps(data):
            row = old["maps"][m["name"]]
            got[I.map_key(m, data, d2r, env)] = row["stage"]
            got[I.light_key(m, data, d2r, row["stage 4x sha"], env)] = row["light"]
    return {k: v for k, v in got.items() if k != v}


def ds1(*objects, act=3) -> bytes:
    """An empty 1x1 version 18 DS1 of header act ACT (0-based) with OBJECTS: (type, id)."""
    return struct.pack("<8i", 18, 0, 0, act, 0, 0, 1, 1) + bytes(16) + struct.pack("<i", len(objects)) + \
        b"".join(struct.pack("<5i", t, i, 0, 0, 0) for t, i in objects) + bytes(4)


def probe(I) -> dict:
    """The keys of one made-up map: they move only with the key code, the steps' code or the pins, not with any game or
    map file."""
    def table(*rows):
        return "".join("\t".join(r) + "\n" for r in rows).encode()
    lod = "hd/env/preset/pd2r25d/probe.json"
    files = {"global/tiles/pd2r25d/probe.ds1": ds1((2, 7), (1, 5)), "global/tiles/PD2assets/Sub/p.dt1": b"p",
             "global/excel/levels.txt": table(("Id", "Pal", "LevelType", "Intensity", "Red", "Green", "Blue"),
                                              ("104", "3", "28", "9", "9", "9", "9"), ("300", "3", "28", "9", "9", "9", "9")),
             "global/excel/lvlprest.txt": table(("LevelId", "Files", "File1", "Dt1Mask"), ("300", "1", "pd2r25d/probe.ds1", "3")),
             "global/excel/lvltypes.txt": table(("Id", "File 1", "File 2"), ("28", "ACT4/Lava/lavay.dt1", "PD2assets/Sub/p.dt1")),
             lod: b'"data/hd/a.model"', I.S.LOD_DESC: struct.pack("<2iI28x3I", 1, 4, I.R.fnv1a("data/hd/a.model"), 0, 0, 1),
             "lamps/monstats.txt": table(("Id", "hcIdx", "MonStatsEx"), ("m", "5", "x")),
             "lamps/monstats2.txt": table(("Id", "Light"), ("x", "9")), "lamps/objects.txt": table(("Id", "Lit0"), ("50", "9")),
             "lamps/art.json": b"{}", "lamps/gain.tsv": b"map\tgain\n"}
    d2r = {"data/global/tiles/act4/lava/LavaY.dt1": "1", "data/global/excel/objpreset.txt": "2", I.OBJECT_IDS: {"4 7": "50"}}
    with tempfile.TemporaryDirectory() as tmp, mock.patch.object(I, "MOVED", {}), mock.patch.object(I, "STOCK_LIKE", {}), \
            mock.patch.object(I, "LAMPS", Path(tmp) / "lamps"), mock.patch.object(I.A, "MANIFEST", Path(tmp) / "lamps/art.json"), \
            mock.patch.object(I.L, "OVERRIDES", Path(tmp) / "lamps/gain.tsv"):
        data = Path(tmp)
        for rel, blob in files.items():
            (data / rel).parent.mkdir(parents=True, exist_ok=True)
            (data / rel).write_bytes(blob)
        m, = I.maps(data)
        return {"stage": I.map_key(m, data, d2r, {}), "light": I.light_key(m, data, d2r, "", {}),
                "tree": tree_key(I, data, b""), "bin": I.git_digests(data, [lod, I.S.LOD_DESC])[I.S.LOD_DESC]}


def write(I, keys: dict, file: Path = FILE):
    file.write_text(json.dumps({"probe": probe(I), "keys": keys}, indent=0, sort_keys=True) + "\n", "utf-8", newline="\n")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    o, p = sub.add_parser("old"), sub.add_parser("pair")
    o.add_argument("--checkout", required=True, type=Path)
    o.add_argument("--out", required=True, type=Path)
    p.add_argument("old", type=Path)
    for x in (o, p):
        x.add_argument("--game", required=True, type=Path, help="the D2R folder BASE's maps were built on (read only)")
        x.add_argument("--toolkit", required=True, type=Path)
    a = ap.parse_args(argv)
    sys.path.insert(0, str((a.checkout.resolve() / "tools") if a.cmd == "old" else TOOLS))
    import pd2_25d_install as I
    old = json.loads(a.old.read_text("utf-8")) if a.cmd == "pair" else None
    data, cache = Path(old["data"]) if old else a.checkout.resolve() / "files" / "data", Path(I.default_cache())
    with tempfile.TemporaryDirectory(prefix="moved_25d_") as tmp:
        d2r = I.d2r_extract(a.game, a.toolkit, Path(tmp), I.d2r_files(I.maps(data)))
    env = I.map_env(cache / f"pd2r25d-{I.MXL_REV[:12]}", I.Devices(cache))
    info = (a.game / ".build.info").read_bytes()
    if old:
        keys = pairs(I, old, d2r, env, info)
        write(I, keys)
        print(f"{len(keys)} pairs -> {FILE}")
    else:
        a.out.write_text(json.dumps(old_keys(I, data, d2r, env, info, cache), indent=1), "utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
