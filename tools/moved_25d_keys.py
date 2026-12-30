"""Remake tools/data/pd2_25d_moved_keys.json: the 2.5D cache entries an edit of the key code must not build again (#3629).

    py -3 tools/moved_25d_keys.py old --checkout BASE --game D2R_DIR --toolkit DIR --out OLD.json
    py -3 tools/moved_25d_keys.py pair OLD.json --game D2R_DIR --toolkit DIR [--kind KIND ...]
    py -3 tools/moved_25d_keys.py drop KIND ...

The pairs come in four kinds, each checked and remade alone: `stage` and `light` (a map's steps), `tree` (the installed
images) and `bin` (the tree's model_lod_desc.bin digest). The file also holds probe(): the keys of a made-up map.
test_moved_25d_keys fails for a kind whose probe moved while it has pairs (stale() says what to do), so none goes unseen.

An edit moved keys but not what the steps make: `old`, then `pair` for the kinds that moved. BASE is a checkout whose maps
are all cached. `old` runs BASE's own key code; it hashes each stage step's output once (tens of GB on the first run) and
keeps the sums in the cache as an install does. `pair` runs this checkout's key code on BASE's files/data and hashes no
cache entry. It refuses a kind whose step code, lamps, gains, art manifest, pins or D2R build differ between the two
(inputs()). Not checked: install's own image code (IMAGE_CODE), so pair `tree` only when that edit changed no image.
An edit changed what a step makes: `drop` its kind (and `tree`), so old output is never taken for new. No command builds a map.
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
KINDS = {"stage": "every map's stage steps", "light": "every map's light step, not its stage steps",
         "tree": "the installed images from the cached steps, no map step", "bin": "nothing, but an install stops at the bin check"}


def tree_key(inst, data: Path, build_info: bytes) -> str:
    return inst.cache_key({".build.info": inst.sha_bytes(build_info)}, data, inst.MXL_REV, json.dumps(inst.U.PINS, sort_keys=True),
                       inst.maps(data))


def inputs(inst, build_info: bytes) -> dict:
    """{kind: {what its keys read from the checkout or the game rather than from files/data: its sum}}."""
    def sha(v):
        return inst.sha_bytes(json.dumps(v, sort_keys=True).encode("utf-8"))

    def text(f):
        return f.read_bytes().replace(b"\r\n", b"\n").decode("utf-8")
    code = {n: sha(inst.code_of(n)) for n in inst.STEP_TOOLS}
    both = {"D2R build": inst.sha_bytes(build_info), "pins": sha([inst.MXL_REV, inst.U.PINS])}
    light = {**both, "pd2_25d_light.py": code["pd2_25d_light.py"], "light gains": sha(inst.L.read_overrides()),
             "lamps": sha({f.name: text(f) for f in inst.LAMPS.glob("*.txt")})}
    return {"stage": {**both, "pd2_25d_stage.py": code["pd2_25d_stage.py"]}, "light": light,
            "tree": {**light, **code, "art manifest": sha(text(inst.A.MANIFEST))}, "bin": {}}


def old_keys(inst, data: Path, d2r: dict, env: dict, build_info: bytes, cache: Path) -> dict:
    """The names the maps of DATA are cached under by INST (BASE's pd2_25d_install); a map with a step missing stops it."""
    def out(name, step, key):
        if not (cache / "maps" / key / ".done").exists():
            raise SystemExit(f"moved_25d_keys: {name}: the {step} step {key} is not cached; name a checkout whose maps are")
        return cache / "maps" / key / "out"
    tree, rows = tree_key(inst, data, build_info), {}
    checked = json.loads((cache / "installed" / tree / inst.MANIFEST).read_text("utf-8"))["checked"]
    for m in inst.maps(data):
        name, k1 = m["name"], inst.map_key(m, data, d2r, env)
        s1 = out(name, "stage 1x", k1)
        up = out(name, "upscale", inst.upscale_key(s1, env))
        ka = inst.art_key(name, s1 / "export", inst.kept_sha(s1, "export"), inst.kept_sha(up), env)
        up = out(name, "art", ka) if ka else up
        s4 = inst.kept_sha(out(name, "stage 4x", inst.step_key(step="stage 4x", stage1=k1, out1=inst.kept_sha(s1, "1x"),
                                                        atlas=inst.kept_sha(up))))
        light = inst.light_key(m, data, d2r, s4, env)
        out(name, "light", light)
        rows[name] = {"stage": k1, "stage 4x sha": s4, "light": light}
    return {"data": str(data), "inputs": inputs(inst, build_info), "tree": tree, "checked": checked, "maps": rows}


def pairs(inst, old: dict, d2r: dict, env: dict, build_info: bytes, kinds=tuple(KINDS)) -> dict:
    """{kind: {key by INST (this checkout's pd2_25d_install): OLD's name for the same inputs}}, those that differ."""
    now = inputs(inst, build_info)
    for kind in kinds:
        diff = [k for k, v in now[kind].items() if old["inputs"][kind].get(k) != v]
        if diff:
            raise SystemExit(f"moved_25d_keys: {kind}: not the same inputs as the cached maps ({', '.join(diff)}); a pair would "
                             f"take old output for new. Drop the kind: tools/moved_25d_keys.py drop {kind}")
    data, got = Path(old["data"]), {kind: {} for kind in kinds}
    with mock.patch.object(inst, "MOVED", {}):
        if "tree" in got:
            got["tree"][tree_key(inst, data, build_info)] = old["tree"]
        if "bin" in got:
            got["bin"][inst.git_digests(data, old["checked"])[inst.S.LOD_DESC]] = old["checked"][inst.S.LOD_DESC]
        for m in inst.maps(data):
            row = old["maps"][m["name"]]
            if "stage" in got:
                got["stage"][inst.map_key(m, data, d2r, env)] = row["stage"]
            if "light" in got:
                got["light"][inst.light_key(m, data, d2r, row["stage 4x sha"], env)] = row["light"]
    return {kind: {k: v for k, v in rows.items() if k != v} for kind, rows in got.items()}


def stale(inst, rec: dict) -> dict:
    """{kind: what to do} of REC's kinds whose pairs no longer fit the key code. A kind without pairs is never stale."""
    now = probe(inst)
    return {kind: f"The {kind} keys moved, so an install would now build {KINDS[kind]}. Same output as before: remake only these "
                  f"pairs, `tools/moved_25d_keys.py pair OLD.json --kind {kind}`. New output: `tools/moved_25d_keys.py drop {kind}`. "
                  "Leave the other kinds' pairs in the file: they still hold."
            for kind, rows in rec["keys"].items() if rows and rec["probe"].get(kind) != now[kind]}


def ds1(*objects, act=3) -> bytes:
    """An empty 1x1 version 18 DS1 of header act ACT (0-based) with OBJECTS: (type, id)."""
    return struct.pack("<8i", 18, 0, 0, act, 0, 0, 1, 1) + bytes(16) + struct.pack("<i", len(objects)) + \
        b"".join(struct.pack("<5i", t, i, 0, 0, 0) for t, i in objects) + bytes(4)


def probe(inst) -> dict:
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
             lod: b'"data/hd/a.model"', inst.S.LOD_DESC: struct.pack("<2iI28x3I", 1, 4, inst.R.fnv1a("data/hd/a.model"), 0, 0, 1),
             "lamps/monstats.txt": table(("Id", "hcIdx", "MonStatsEx"), ("m", "5", "x")),
             "lamps/monstats2.txt": table(("Id", "Light"), ("x", "9")), "lamps/objects.txt": table(("Id", "Lit0"), ("50", "9")),
             "lamps/art.json": b"{}", "lamps/gain.tsv": b"map\tgain\n"}
    d2r = {"data/global/tiles/act4/lava/LavaY.dt1": "1", "data/global/excel/objpreset.txt": "2", inst.OBJECT_IDS: {"4 7": "50"}}
    with tempfile.TemporaryDirectory() as tmp, mock.patch.object(inst, "MOVED", {}), mock.patch.object(inst, "STOCK_LIKE", {}), \
            mock.patch.object(inst, "LAMPS", Path(tmp) / "lamps"), mock.patch.object(inst.A, "MANIFEST", Path(tmp) / "lamps/art.json"), \
            mock.patch.object(inst.L, "OVERRIDES", Path(tmp) / "lamps/gain.tsv"):
        data = Path(tmp)
        for rel, blob in files.items():
            (data / rel).parent.mkdir(parents=True, exist_ok=True)
            (data / rel).write_bytes(blob)
        m, = inst.maps(data)
        return {"stage": inst.map_key(m, data, d2r, {}), "light": inst.light_key(m, data, d2r, "", {}),
                "tree": tree_key(inst, data, b""), "bin": inst.git_digests(data, [lod, inst.S.LOD_DESC])[inst.S.LOD_DESC]}


def write(inst, keys: dict, file: Path = FILE):
    """Put KEYS' kinds, with their probes, into FILE; its other kinds stay as they are."""
    rec, now = json.loads(file.read_text("utf-8")), probe(inst)
    rec["keys"].update(keys)
    rec["probe"].update({kind: now[kind] for kind in keys})
    file.write_text(json.dumps(rec, indent=0, sort_keys=True) + "\n", "utf-8", newline="\n")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    o, p = sub.add_parser("old"), sub.add_parser("pair")
    o.add_argument("--checkout", required=True, type=Path)
    o.add_argument("--out", required=True, type=Path)
    p.add_argument("old", type=Path)
    p.add_argument("--kind", action="append", choices=tuple(KINDS), help="only this kind (repeat; default: all four)")
    sub.add_parser("drop").add_argument("kind", nargs="+", choices=tuple(KINDS))
    for x in (o, p):
        x.add_argument("--game", required=True, type=Path, help="the D2R folder BASE's maps were built on (read only)")
        x.add_argument("--toolkit", required=True, type=Path)
    a = ap.parse_args(argv)
    sys.path.insert(0, str((a.checkout.resolve() / "tools") if a.cmd == "old" else TOOLS))
    import pd2_25d_install as inst
    if not inst.FINE_KEYS:
        ap.error("unset PD2R_25D_FINE_KEYS: the pairs are for the fine keys")
    if a.cmd == "drop":
        write(inst, {kind: {} for kind in a.kind})
        return 0
    old = json.loads(a.old.read_text("utf-8")) if a.cmd == "pair" else None
    data, cache = Path(old["data"]) if old else a.checkout.resolve() / "files" / "data", Path(inst.default_cache())
    with tempfile.TemporaryDirectory(prefix="moved_25d_") as tmp:
        d2r = inst.d2r_extract(a.game, a.toolkit, Path(tmp), inst.d2r_files(inst.maps(data)))
    env = inst.map_env(cache / f"pd2r25d-{inst.MXL_REV[:12]}", inst.Devices(cache))
    info = (a.game / ".build.info").read_bytes()
    if old:
        keys = pairs(inst, old, d2r, env, info, a.kind or tuple(KINDS))
        write(inst, keys)
        print(f"{({k: len(v) for k, v in keys.items()})} pairs -> {FILE}")
    else:
        a.out.write_text(json.dumps(old_keys(inst, data, d2r, env, info, cache), indent=1), "utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
