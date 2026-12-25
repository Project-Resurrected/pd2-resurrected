"""Build the 2.5D maps' floor and wall images at install (#2418), from the player's D2R files and the PD2 tiles in git.

    py -3 tools/pd2_25d_install.py --game D2R_DIR [--data PROJECT] [--cache DIR] [--link MOD_DATA]
    py -3 tools/pd2_25d_install.py --unlink MOD_DATA

Git keeps each 2.5D map's DS1, preset, biome and light files, the PD2 tile files and model_lod_desc.bin. The models and
textures they draw with (files/data/hd/env/model/pd2r25d/ and texture/pd2r25d/, gitignored) are built here, the way MXL2012-D2R
builds its maps (docs/maps-hd.md there): from the D2R install's own files, read through CascLib (read only), never
committed. It runs before modkit build in dev installs (tools/install.ps1 -Data) and in the release workflow, which
packs the images into the release 7z: players get them from the package and never run this or Real-ESRGAN. The install never starts Real-ESRGAN: an upscale-step cache miss or a missing devices.json stops it with an error (#2970). Per map of MAPS, PD2R_25D_JOBS maps at once (default: every core but two), each onto the
mod's own model_lod_desc.bin: pd2_25d_stage.py builds the 1x
scene and exports its atlases, pd2_25d_upscale.py makes them 4x (pinned Real-ESRGAN, its own content cache),
pd2_25d_stage.py builds the 4x scene, pd2_25d_light.py gives it the level's classic light (with its key-light floor
check) and verifies the overlay. The maps' files are then laid in map order and their LOD entries merged in map order,
which gives the table a serial chain of them writes (#2463). The DS1 is read, never edited.

Every output that git also holds must come out equal to git's copy (model_lod_desc.bin: every entry resolves the same),
so the images on the player's machine are the ones built from the tested scene; else nothing is copied and it fails.
The checked images go once per build key (the code that makes them, the pins, the D2R build, the maps' files in git) into
CACHE/installed/<key>, read only (#2489; the newest KEEP_INSTALLED stay, and any a slot's junction points into, #2757),
and a tree is reused only while it holds every file its manifest lists and git's scene files are the ones it was checked
against (#2621). The release lays a copy
of them in files/data (files there that the build did not write go); a dev install (--link, tools/install.ps1) points
the mod's image folders at that tree with directory junctions instead, so a repeat install writes nothing. --unlink
removes those junctions (never what they point at) before modkit's sync, which would walk into them. A new key reuses
each map step whose own inputs are unchanged (stage 1x, stage 4x, light) from CACHE/maps/<key>, and only the steps of
new or changed maps run (#2459, #2463). A key holds what can change a map's image or light and nothing else (#3629): no
whole table of files/data. Each step is keyed by the code it can run (code_used), not its whole files
(#2505); PD2R_25D_FINE_KEYS=0 keys whole files again, as before #2505 (a rollback). The stage writes the albedo atlases
as BC1 (#2507), and the build keeps one file per distinct atlas (dup_atlases), its models re-pointed at it.

Tools come from the cache: MXL2012-D2R at MXL_REV (PD2R_MXL: a checkout instead) and Real-ESRGAN (PD2R_ESRGAN: its exe
instead), downloaded once. MXL2012-D2R (https://github.com/Nugwa628/mxl2012-d2r, MIT, see NOTICE.md) does the drawing.
"""
import argparse
import ast
import functools
import hashlib
import io
import json
import os
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request
import zipfile
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor
from pathlib import Path

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[1]
TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import pd2_25d_stage as S  # noqa: E402
import pd2_25d_upscale as U  # noqa: E402
import pd2_25d_art as A  # noqa: E402
import pd2_25d_light as L  # noqa: E402
import model_lod_records as R  # noqa: E402

MXL_REV = "71a840313da4530f2bc4bf92b6513706fcf2364d"
MXL_ZIP = "https://codeload.github.com/Nugwa628/mxl2012-d2r/zip/" + MXL_REV
ESRGAN_ZIP = ("https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/"
              "realesrgan-ncnn-vulkan-20220424-windows.zip", 45474481)   # U.PINS checks the files inside
# PD2's own lamp columns (s14 MonStats/MonStats2/Objects, the rows MXL scenery_lights / object_lights keep): the merged
# files/data tables carry D2R's column names and some of D2R's lamp values, so the classic light reads these
LAMPS = TOOLS / "data" / "pd2_25d_lamps"
# {key as computed now: the key its unchanged content is cached under} (#3629): narrowing the keys built nothing again.
# Made by tools/moved_25d_keys.py on the shared cache's 581c8b56 tree; its test fails once the key code moves on.
MOVED = {new: old for kind in json.loads((TOOLS / "data" / "pd2_25d_moved_keys.json").read_text("utf-8"))["keys"].values()
         for new, old in kind.items()}


def default_cache() -> str:
    """PD2R_25D_CACHE, else <PD2R_CACHE>\\25d (the shared cache, #2521: one Real-ESRGAN pass per atlas for every
    checkout), else this checkout's own gitignored .cache\\25d (the shared cache is opt-in)."""
    if os.environ.get("PD2R_25D_CACHE"):
        return os.environ["PD2R_25D_CACHE"]
    if os.environ.get("PD2R_CACHE"):
        return os.path.join(os.environ["PD2R_CACHE"], "25d")
    return str(ROOT / ".cache" / "25d")


KEEP_INSTALLED = 4   # CACHE/installed/<key> trees, ~22 GiB each
IMAGES = ("hd/env/model/pd2r25d", "hd/env/texture/pd2r25d")   # below files/data: built here, gitignored
# Regular tiered PD2 maps built here (#2329): every level whose lvlprest File1-File6 DS1 is shipped in
# files/data/global/tiles/pd2r25d/, its DT1s from the lvltypes row by the preset's Dt1Mask, in that order. Per level
# type: D2R's biome (MXL maps_hd.BIOME_BY_LEVELTYPE) and the type's lowest stock level (the stock light the map's is
# scaled to). A new map of a known type needs only files/data.
BIOME = {1: "act1_outdoors", 2: "act1_outdoors", 3: "act1_caves", 4: "act1_crypt", 5: "act1_outdoors", 6: "act1_court",
         7: "act1_barracks", 8: "act1_barracks", 9: "act1_cathedral", 10: "act1_catacombs", 11: "act1_tristram",
         12: "act2_town", 13: "act2_sewer", 14: "act2_palace", 15: "act2_palace_cells", 16: "act2_outdoors",
         17: "act2_tomb", 18: "act2_maggot", 19: "act2_arcane", 20: "act3_kurast", 21: "act3_jungle", 22: "act3_kurast",
         23: "act3_spider", 24: "act3_jungle_dungeon", 25: "act3_sewer", 26: "act4_fort", 27: "act4_mesa",
         28: "act4_lava", 29: "expansion_town", 30: "expansion_siege", 31: "expansion_mountaintop",
         32: "expansion_wildtemple", 33: "expansion_icecave", 34: "expansion_baallair", 35: "act4_lava",
         37: "expansion_mountaintop", 38: "act4_lava", 39: "expansion_siege", 41: "expansion_baallair", 42: "act2_palace", 43: "expansion_baallair", 45: "act3_sewer", 46: "expansion_baallair", 47: "expansion_town", 36: "expansion_town", 40: "expansion_baallair", 44: "act4_mesa"}   # PD2-only types (#2330)
STOCK_LIKE = {36: 29, 40: 34, 44: 27, 45: 25, 47: 29, 37: 31, 46: 34, 38: 28, 39: 30, 41: 34, 42: 14, 43: 34}   # a PD2-only type has no stock level: take the stock type it looks like
STOCK_OVERRIDE = {15: 50}   # D2R's Cellar levels 52-54 (type 15) follow the day cycle (#2364); level 50 is fixed
FIRST_MOD_LEVEL = 170       # levels.txt rows from this one are ours, not D2R's (170: the Dclone fortress, #2369)


def read_table(path: Path) -> list:
    lines = path.read_text(encoding="utf-8-sig").splitlines()
    head = lines[0].split(chr(9))
    return [dict(zip(head, ln.split(chr(9)))) for ln in lines[1:] if ln]


def maps(data: Path) -> list:
    """The maps to build, from files/data's tables: one per DS1 shipped in tiles/pd2r25d/ (a shared DS1 once)."""
    ex = data / "global/excel"
    levels = {r["Id"]: r for r in read_table(ex / "levels.txt")}
    prest = {r["LevelId"]: r for r in read_table(ex / "lvlprest.txt") if r["LevelId"].isdigit()}
    types = {r["Id"]: r for r in read_table(ex / "lvltypes.txt")}
    stock = {}
    for r in read_table(ex / "levels.txt"):
        if r["Id"].isdigit() and int(r["Id"]) < FIRST_MOD_LEVEL and r["LevelType"].isdigit():
            stock.setdefault(int(r["LevelType"]), int(r["Id"]))
    stock.update(STOCK_OVERRIDE)
    stock.update({t: stock[like] for t, like in STOCK_LIKE.items()})
    out = []
    for pr in sorted(prest.values(), key=lambda r: int(r["LevelId"])):
        lv = int(pr["LevelId"])
        shipped = [f for f in dict.fromkeys(pr[f"File{k}"] for k in range(1, int(pr["Files"] or 0) + 1))
                   if f.lower().startswith("pd2r25d/") and (data / "global/tiles" / f).is_file()]
        if lv < FIRST_MOD_LEVEL or not shipped:
            continue
        lr = levels[str(lv)]
        t = int(lr["LevelType"])
        if t not in BIOME:
            raise InstallError(f"level {lv}: level type {t} has no biome in BIOME (a PD2-only type needs a choice)")
        row, mask = types[str(t)], int(pr["Dt1Mask"])
        dt1 = [row[f"File {i + 1}"].replace("\\", "/") for i in range(32) if mask >> i & 1]
        for ds1 in shipped:
            if any(m["name"] == ds1 for m in out):
                continue
            out.append(dict(name=ds1, dt1=dt1, act=int(lr["Pal"]) + 1, biome=BIOME[t], level=lv, stock_level=stock[t]))
    return out


def d2r_files(maps_: list) -> tuple:
    """The D2R files the maps read: LOD table and donor, each act's palette, each biome's lights, each stock DT1."""
    files = ["data/hd/model_lod_desc.bin", *(f"{d}_lod{n}.model" for d in (S.DONOR, S.FOG_DONOR) for n in range(5)), S.FOG_DCC]
    # MXL map_tint / floor_biomes read these for any map with new floor tiles (its fxpaths.CACHED_FILES)
    files += ["data/hd/env/tilemasks/tile_masks.json", *(f"data/hd/env/{k}/{b}.json" for k, b in (("biome", "act3_docktown"),
              ("biome", "act4_fort"), ("biome", "act4_mesa"), ("vis", "act3_docktown_day"), ("vis", "act4_fort_day"), ("vis", "act4_mesa_day"),
              ("vis", "expansion_baallair_throneroom_day")))]   # walls_hd reads it for the type-41/43 Baal-lair maps (#2462)
    for m in maps_:
        files += [f"data/hd/env/biome/{m['biome']}.json", f"data/hd/env/vis/{m['biome']}_day.json",
                  f"data/hd/env/vis/{m['biome']}_night.json", f"data/global/palette/act{m['act']}/pal.dat",
                  *(f"data/global/tiles/{r}" for r in m["dt1"] if not r.lower().startswith("pd2assets/"))]
    return tuple(dict.fromkeys(files))


class InstallError(SystemExit):
    def __init__(self, msg):
        super().__init__("pd2_25d_install: " + msg)


def sha_bytes(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()


def fetch_zip(url: str, dest: Path, size: int = 0) -> Path:
    """Unpack url's zip into dest once (its single top folder stripped); dest/.done marks a complete unpack."""
    if (dest / ".done").exists():
        return dest
    print(f"downloading {url}")
    req = urllib.request.Request(url, headers={"User-Agent": "pd2r-installer"})
    with urllib.request.urlopen(req, timeout=300) as r:
        blob = r.read()
    if size and len(blob) != size:
        raise InstallError(f"{url}: {len(blob)} bytes, expected {size}")
    shutil.rmtree(dest, ignore_errors=True)
    with zipfile.ZipFile(io.BytesIO(blob)) as z:
        tops = {n.split("/")[0] for n in z.namelist()}
        strip = len(tops) == 1
        for info in z.infolist():
            rel = info.filename.split("/", 1)[1] if strip else info.filename
            if not rel or info.is_dir():
                continue
            out = dest / rel
            if dest.resolve() not in out.resolve().parents:
                raise InstallError(f"{url}: {info.filename} leaves the folder")
            out.parent.mkdir(parents=True, exist_ok=True)
            out.write_bytes(z.read(info))
    (dest / ".done").write_text(url + "\n", encoding="utf-8")
    return dest


# MXL's drawing code names its outputs mxl/... and mxl2012_classic_...; the maps are ours, so they get our names: the
# build runs from a copy of the checkout with these paths renamed (the atlases and their upscale cache keys do not
# change: the renamed strings are in none of the files the cache key hashes).
RENAMES = (("hd/env/model/mxl/", "hd/env/model/pd2r25d/"), ("hd/env/texture/mxl/", "hd/env/texture/pd2r25d/"),
           ("/mxl/wallsprite/", "/pd2r25d/wallsprite/"), ("/mxl/flat/", "/pd2r25d/flat/"),
           ("mxl2012_classic_", "pd2r25d_"))


def renamed(data: bytes) -> bytes:
    for a, b in RENAMES:
        data = data.replace(a.encode(), b.encode())
    return data


def pd2r_names(mxl: Path, dest: Path) -> Path:
    """A copy of the MXL checkout at DEST (made once) whose tools write our output names. -> DEST. The copy has no .git,
    so DEST/S.REV_FILE records MXL's commit for the stage manifests (#2623); a copy made before it gets one once its
    tools are MXL's, renamed."""
    rev = S.mxl_rev(mxl)
    if (dest / ".done").exists():
        if rev != "unknown" and not (dest / S.REV_FILE).exists() and all(
                (dest / f.relative_to(mxl)).is_file() and (dest / f.relative_to(mxl)).read_bytes() == renamed(f.read_bytes())
                for f in (mxl / "tools").rglob("*.py")):
            tmp = dest / f"{S.REV_FILE}.{os.getpid()}.tmp"
            tmp.write_text(rev, encoding="utf-8")
            os.replace(tmp, dest / S.REV_FILE)
        return dest
    shutil.rmtree(dest, ignore_errors=True)
    shutil.copytree(mxl, dest, ignore=shutil.ignore_patterns(".git", "docs", "work", "downloader-repo", "__pycache__"))
    for f in (dest / "tools").rglob("*.py"):
        data = f.read_bytes()
        if renamed(data) != data:
            f.write_bytes(renamed(data))
    if rev != "unknown":
        (dest / S.REV_FILE).write_text(rev, encoding="utf-8")
    (dest / ".done").write_text("renamed", encoding="utf-8")
    return dest


def d2r_extract(game: Path, toolkit: Path | None, dest: Path, D2R_FILES: tuple) -> dict:
    """The D2R files the build reads (every excel table, D2R_FILES) and filelist.txt (every CASC name, lower case, as
    pd2_25d_stage.py filelist writes it) -> {rel: sha256}."""
    if toolkit:
        sys.path.insert(0, str(toolkit))
    from modkit.casc import Storage   # the toolkit's CascLib reader (MODKIT_CASCLIB), as modkit install uses
    st = Storage(game)
    try:
        names = sorted({n.replace("\\", "/").lower() for n, _s, _ok in st.files("*")})
        want = [n.split(":", 1)[1] for n in names
                if n.startswith("data:data/global/excel/") and n.endswith(".txt")]
        want += [r.lower() for r in D2R_FILES if "data:" + r.lower() in names]   # check_inputs names what is missing
        got = {}
        for rel in sorted(set(want)):
            data = st.read("data:" + rel)
            # the exact case of D2R_FILES (MXL reads tiles by their lvltypes case); the excel tables are lower case
            case = next((r for r in D2R_FILES if r.lower() == rel), rel)
            (dest / case).parent.mkdir(parents=True, exist_ok=True)
            (dest / case).write_bytes(data)
            got[case] = sha_bytes(data)
    finally:
        st.close()
    text = "\n".join(names) + "\n"
    (dest / "filelist.txt").write_text(text, encoding="utf-8")
    got["filelist.txt"] = sha_bytes(text.encode("utf-8"))
    objects, preset = (dest / "data/global/excel" / n for n in ("objects.txt", "objpreset.txt"))
    if objects.is_file() and preset.is_file():   # as MXL sprite_scene.object_lights joins them
        ids = {(r.get("Class") or "").lower(): r.get("Id", r.get("*ID")) for r in read_table(objects)}
        got[OBJECT_IDS] = {f"{r.get('Act')} {r.get('Index')}": ids.get((r.get("ObjectClass") or "").lower())
                           for r in read_table(preset)}
    return got


OBJECT_IDS = "object ids"   # in d2r_extract's answer: {"<act> <a DS1's object id>": the objects.txt Id}
LEVEL_LIGHT = ("Intensity", "Red", "Green", "Blue")   # the levels.txt columns MXL level_ambient reads


def ambients(data: Path, levels) -> dict:
    """{Id: its LEVEL_LIGHT} of LEVELS' levels.txt rows."""
    want = {str(n) for n in levels}
    return {r["Id"]: [r.get(c) for c in LEVEL_LIGHT] for r in read_table(data / "global/excel/levels.txt") if r["Id"] in want}


def lamp_rows(ds1: Path, d2r: dict) -> list:
    """The LAMPS rows a DS1's own monsters and objects take their light from (MXL light_monsters, lit_objects)."""
    from map_immunities import ds1_objects   # here: only keys read it
    act, objects = ds1_objects(ds1)
    placed, lit = {str(i) for t, i in objects if t == 1}, {d2r[OBJECT_IDS].get(f"{act + 1} {i}") for t, i in objects if t == 2}
    monsters = [r for r in read_table(LAMPS / "monstats.txt") if r["hcIdx"] in placed]
    ex = {r["MonStatsEx"] for r in monsters}
    return [monsters, [r for r in read_table(LAMPS / "monstats2.txt") if r["Id"] in ex],
            [r for r in read_table(LAMPS / "objects.txt") if r["Id"] in lit]]


def d2r_used(m: dict, d2r: dict, *tables) -> dict:
    """{path: sha} of the D2R files map M reads and of TABLES, in lower case: d2r_extract stores a file in the spelling of
    the first map that names it."""
    mine = {f.lower() for f in (*d2r_files([m]), *(f"data/global/excel/{t}.txt" for t in tables))}
    return {k.lower(): v for k, v in d2r.items() if k.lower() in mine}


def pd2_tiles(m: dict, data: Path) -> dict:
    """{path in lower case: sha} of map M's PD2 tile files."""
    return {r.lower(): sha_bytes((data / "global/tiles" / r).read_bytes()) for r in m["dt1"] if r.lower().startswith("pd2assets/")}


def cache_key(d2r: dict, data: Path, mxl_rev: str, esrgan: str, MAPS: list) -> str:
    """The installed tree's key. files/data's tables count only as the MAPS they give and those levels' light; its
    model_lod_desc.bin is checked, not keyed (git_digests)."""
    repo = {}
    for m in MAPS:
        repo[m["name"].lower()] = sha_bytes((data / "global/tiles" / m["name"]).read_bytes())
        repo.update(pd2_tiles({"dt1": [r for r in m["dt1"] if r.lower() not in repo]}, data))   # each shared file once
    for f in (*LAMPS.glob("*.txt"), A.MANIFEST, L.OVERRIDES):   # text: the same on an LF and a CRLF checkout
        repo[f"{f.parent.name}/{f.name}"] = sha_bytes(f.read_bytes().replace(b"\r\n", b"\n"))
    code = {f.name: sha_bytes(f.read_bytes()) for f in sorted(TOOLS.glob("pd2_25d_*.py"))}
    if FINE_KEYS:   # the steps' code and install's own that writes images, not every pd2_25d_* file
        code = {k: v for n in STEP_TOOLS for k, v in code_used(n).items()}
        code.update(code_used("pd2_25d_install.py", IMAGE_CODE, NOT_IMAGE_CODE))
    blob = json.dumps({"d2r": d2r, "repo": repo, "code": code, "mxl": mxl_rev, "esrgan": esrgan, "maps": MAPS,
                       "light": ambients(data, [m["level"] for m in MAPS])}, sort_keys=True)
    key = sha_bytes(blob.encode("utf-8"))[:24]
    return MOVED.get(key, key)


def map_env(mxl: Path, dev: "Devices") -> dict:
    """What every map_key shares beyond the files: the MXL drawing code as run (PD2R_MXL may point at any checkout),
    the upscale runtime and the Vulkan devices (dev's stored probe), as pd2_25d_upscale keys its own cache."""
    return {"mxl_code": {f.relative_to(mxl).as_posix(): sha_bytes(f.read_bytes()) for f in sorted((mxl / "tools").rglob("*.py"))},
            "runtime": U.runtime(), "devices": dev.stored()}


class Devices:
    """The Vulkan devices CACHE/devices.json stores per pins and runtime (written by the upscale tooling). The stored answer
    keys the steps; the install never probes (#2970): a missing or stale file is an error, not a Real-ESRGAN start."""
    def __init__(self, cache: Path):
        self.file = cache / "devices.json"
        self.of = {"esrgan": U.PINS, "runtime": U.runtime()}

    def stored(self) -> list:
        try:
            rec = json.loads(self.file.read_text("utf-8"))
            if rec["of"] == self.of:
                return rec["devices"]
        except (OSError, ValueError, KeyError, TypeError):
            pass
        raise InstallError(f"{self.file} is missing or for other pins/runtime; the install never probes the devices "
                           "(upscaling needs the owner's direct approval; run the upscale tool separately)")


def map_key(m: dict, data: Path, d2r: dict, env: dict) -> str:
    """The key of one map's stage 1x step (#2459): the map's own files and pd2_25d_stage's code. Every map builds onto
    D2R's own model_lod_desc.bin (in `d2r`), never the mod's, which each build rewrites (#2463).
    No table of files/data is in it (#3629): MXL loads S.EXCEL_READ, but a DS1 file's build (sprite_scene.handles_for ->
    MapHandle.from_file) takes only the tile files from them; maps() already turned the map's rows into M. Of D2R's
    tables pd2_25d_stage.fog_ids reads objpreset.txt; filelist.txt only feeds a name check and maps_hd.plan."""
    blob = json.dumps({
        "map": m, "ds1": sha_bytes((data / "global/tiles" / m["name"]).read_bytes()),
        "dt1": pd2_tiles(m, data),
        "d2r": d2r_used(m, d2r, "objpreset"),   # stock DT1s, palette, biome, LOD table and donor
        "code": code_of("pd2_25d_stage.py"), "mxl": MXL_REV, "esrgan": U.PINS, "env": env}, sort_keys=True)
    key = sha_bytes(blob.encode("utf-8"))[:24]
    return MOVED.get(key, key)


FINE_KEYS = os.environ.get("PD2R_25D_FINE_KEYS") != "0"   # #2505: the default; =0 is the rollback to whole-file keys
STEP_TOOLS = ("pd2_25d_stage.py", "pd2_25d_upscale.py", "pd2_25d_light.py", "pd2_25d_art.py")   # what the map steps run
# The installed tree's key follows install's code from IMAGE_CODE, but not into NOT_IMAGE_CODE: what picks, checks or prunes
# cache entries cannot change an image. A new helper build() calls is keyed until it is listed here.
IMAGE_CODE = ("maps", "d2r_files", "d2r_extract", "pd2r_names", "build")
NOT_IMAGE_CODE = (None, "map_key", "light_key", "art_key", "upscale_key", "step_key", "kept_sha", "cached_step", "map_env",
                  "Devices", "jobs", "prune_maps", "check_references", "upscale_miss")


def code_of(name: str) -> dict:
    """The tool file a step runs and every pd2_25d_* module it imports, transitively (#2463): an edit elsewhere,
    install's own orchestration included, re-keys nothing. With FINE_KEYS: code_used(name)."""
    if FINE_KEYS:
        return code_used(name)
    out, todo = {}, [name]
    while todo:
        n = todo.pop()
        if n in out:
            continue
        src = (TOOLS / n).read_bytes()
        out[n] = sha_bytes(src)
        for node in ast.walk(ast.parse(src)):
            mods = [a.name for a in node.names] if isinstance(node, ast.Import) else                 [node.module] if isinstance(node, ast.ImportFrom) and node.module and not node.level else []
            todo += [f"{m}.py" for m in mods if m.startswith("pd2_25d_") and (TOOLS / f"{m}.py").exists()]
    return out


def _tool(module: str | None) -> str | None:
    """tools/<module>.py, when the import names one (absolute, one level)."""
    return f"{module}.py" if module and "." not in module and (TOOLS / f"{module}.py").is_file() else None


def _parse(name: str) -> dict:
    """tools/NAME -> {bound name: (sha, what it may reach)}, with None for the top-level statements that bind no def,
    class or assigned name (imports among them: they all run on import). Docstrings are dropped."""
    return _graph(str(TOOLS), name, (TOOLS / name).read_bytes())


@functools.lru_cache(maxsize=None)   # 132 maps key the same few files: parse each source once per process
def _graph(tools: str, name: str, src: bytes) -> dict:
    tree = ast.parse(src)
    aliases = {}
    for n in ast.walk(tree):
        body = getattr(n, "body", None)
        if isinstance(n, (ast.Module, ast.ClassDef, ast.FunctionDef, ast.AsyncFunctionDef)) and body and \
                isinstance(body[0], ast.Expr) and isinstance(body[0].value, ast.Constant) and isinstance(body[0].value.value, str):
            n.body = body[1:] or [ast.Pass()]
        if isinstance(n, ast.Import):
            for a in n.names:
                if _tool(a.name):
                    aliases[a.asname or a.name] = _tool(a.name)
    top = {}
    for st in tree.body:
        if isinstance(st, (ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef)):
            bound = [st.name]
        elif isinstance(st, (ast.Assign, ast.AnnAssign, ast.AugAssign)):
            bound = [n.id for t in (st.targets if isinstance(st, ast.Assign) else [st.target])
                     for n in ast.walk(t) if isinstance(n, ast.Name) and isinstance(n.ctx, ast.Store)]
        elif isinstance(st, ast.If) and ast.unparse(st.test) in ("__name__ == '__main__'", "'__main__' == __name__"):
            bound = ["__main__"]   # runs in the entry file only
        else:
            bound = []
        for b in bound or [None]:
            top.setdefault(b, []).append(st)
    return {b: (sha_bytes("\n".join(ast.dump(st) for st in nodes).encode("utf-8")), tuple(_refs(nodes, name, aliases)))
            for b, nodes in top.items()}


def _refs(nodes: list, name: str, aliases: dict):
    """(tool file, top-level name) pairs NODES may reach: a bare name of NAME, ALIAS.attr, a whole module named bare
    ("*"), and an import's module top level (None) and names."""
    bases = {id(n.value) for st in nodes for n in ast.walk(st) if isinstance(n, ast.Attribute)}
    for st in nodes:
        for n in ast.walk(st):
            if isinstance(n, ast.Attribute) and isinstance(n.value, ast.Name) and n.value.id in aliases:
                yield aliases[n.value.id], n.attr
            elif isinstance(n, ast.Name):
                if n.id in aliases and id(n) not in bases:
                    yield aliases[n.id], "*"
                yield name, n.id
            elif isinstance(n, ast.Import):
                yield from ((_tool(a.name), None) for a in n.names if _tool(a.name))
            elif isinstance(n, ast.ImportFrom) and not n.level and _tool(n.module):
                yield _tool(n.module), None
                yield from ((_tool(n.module), "*" if a.name == "*" else a.name) for a in n.names)


# A rewrite whose output is byte-identical whenever it returns keeps the replaced definition's hash, so no cached step
# reruns for it: {"file:name": (the new definition's hash, the old one's)}, each with its test. Only that exact new
# hash is mapped: a later edit moves the key.
SAME_CODE = {
    "pd2_25d_art.py:mxl_bleed": ("f0d62141d0b7d86696a4675b97d680818d28e435d29a03fa405eece921800aeb",   # #3090: MXL's bleed,
                                 "a0aa22246c567e504551557512414cd0bc545c3427cf786f9111c0c62bc2bb0f"),   # bit for bit (test_pd2_25d_art)
    # #3090: a tile-cache miss and the device probe raise unless PD2R_ESRGAN_OWNER_RUN=1; else unchanged (test_pd2_25d_upscale)
    "pd2_25d_upscale.py:tile_cache": ("0ec681b3511453e74351cf14b808b72923a23e8caf5f96c1337095cc0734422a",
                                      "e16890bb809a997ae0b708fa109c7f99d5b0d41736345eb566e979ba75be5aa5"),
    "pd2_25d_upscale.py:devices": ("35f798383bab83619e776b36a719894133659992ddd4884a34214b5c97696d53",
                                   "5158df52c5ecbf744527212e3084a3f1ef8f874b42373c679dc89ec98b940533"),
}


def code_used(name: str, roots: tuple = (None, "__main__"), skip: tuple = ()) -> dict:
    """#2505: the code a step can run, not whole files: from NAME's top level (its `if __name__` call of main), each
    top-level def, class or assignment of a tools/ module that reached code names, transitively, hashed as its AST, so
    a comment, a docstring or a function no reached code names re-keys nothing. -> {"file:name": sha}, "file:" for a
    reached module's import-time statements, and "python": the interpreter's minor version, as ast.dump's output differs
between them. ROOTS: start at these names of NAME instead; SKIP: names of NAME left out. Not keyed: a name read by
string (getattr(module, "x")), and a top-level assignment no reached code names even when its right side has side effects (it runs on import, but only its name decides whether it is reached)."""
    graphs, out, todo = {}, {}, [(name, r) for r in roots]
    while todo:
        mod, sym = todo.pop()
        if mod not in graphs:
            graphs[mod] = _parse(mod)
            todo.append((mod, None))
        g = graphs[mod]
        for s in (g if sym == "*" else [sym]):
            key = f"{mod}:{s or ''}"
            if s not in g or key in out or mod == name and s in skip:
                continue   # a builtin, a local or an import's name: nothing of its own to hash
            out[key], refs = g[s]
            if SAME_CODE.get(key, ("",))[0] == out[key]:   # this exact definition only: a later edit moves the key
                out[key] = SAME_CODE[key][1]
            todo += refs
    return {**out, "python": "%d.%d" % sys.version_info[:2]}


def tree_sha(root: Path) -> str:
    return sha_bytes(json.dumps({f.relative_to(root).as_posix(): sha_bytes(f.read_bytes())
                                 for f in sorted(root.rglob("*")) if f.is_file()}, sort_keys=True).encode("utf-8"))


def kept_sha(out: Path, sub: str = "") -> str:
    """tree_sha(OUT/SUB) of a step's output; a finished cache entry (CACHE/maps/<key>/out) keeps it in .sha[-SUB] once
    hashed, as its files never change: hashing every cached map's 40 GB again took ~40 s of a new key's install (#2500)."""
    if not (out.parent / ".done").exists():
        return tree_sha(out / sub)
    kept = out.parent / (f".sha-{sub}" if sub else ".sha")
    try:
        return kept.read_text("utf-8").strip()
    except OSError:
        pass
    sha = tree_sha(out / sub)
    tmp = kept.with_name(f"{kept.name}.{os.getpid()}.{threading.get_ident()}.tmp")
    tmp.write_text(sha, "utf-8")
    os.replace(tmp, kept)   # another lane may write the same sha: whole or not at all
    return sha


def step_key(**parts) -> str:
    return sha_bytes(json.dumps(parts, sort_keys=True).encode("utf-8"))[:24]


ART_USED = set()   # the manifest's tiles some map of this build lays (art_key), for build()'s stale-row count


def art_key(name: str, export: Path, export_sha: str, up_sha: str, env: dict) -> str | None:
    """The key of one map's art step (#2920): the upscale output, the export it was made from, the art each of the map's
    tiles takes and pd2_25d_art.py; None when no manifest row for map `name` names one of its tiles (the step is skipped,
    no key moves)."""
    art = A.art_for(export, name)
    ART_USED.update(art)
    return step_key(step="art", export=export_sha, atlas=up_sha, art=art, code=code_of("pd2_25d_art.py"), mxl=MXL_REV,
                    env=env) if art else None


def light_key(m: dict, data: Path, d2r: dict, stage_sha: str, env: dict) -> str:
    """The key of one map's light + verify step: the 4x stage's output, the light of the map's levels.txt row, the lamps its
    DS1 places, the D2R files it reads and pd2_25d_light.py (verify is the same file, so a cached light output is a verified
    one); the map's gain override (#2944) only when it has one, so a map without a row keeps its key."""
    ds1 = data / "global/tiles" / m["name"]
    gain = L.read_overrides().get(Path(m["name"]).stem)
    key = step_key(step="light", map=m, stage=stage_sha, level=ambients(data, [m["level"]]), ds1=sha_bytes(ds1.read_bytes()),
                   lamps=lamp_rows(ds1, d2r), d2r=d2r_used(m, d2r, "levels", "objects", "objpreset"),
                   code=code_of("pd2_25d_light.py"), mxl=MXL_REV, esrgan=U.PINS, env=env,
                   **({} if gain is None else {"gain": gain}))
    return MOVED.get(key, key)


def link_or_copy(src, dst):
    """copytree's copy function: a hard link to the cached file when the volume allows (nothing is written), else a
    copy. A file already at dst is unlinked first, so a write never goes through a link into the cache."""
    if os.path.lexists(dst):
        os.unlink(dst)
    try:
        os.link(src, dst)
    except OSError:
        shutil.copy2(src, dst)


def run(*cmd):
    r = subprocess.run([sys.executable, *map(str, cmd)], capture_output=True, text=True)
    if r.returncode:
        raise InstallError(f"{Path(str(cmd[0])).name} {cmd[1]} failed:\n" + (r.stdout + r.stderr)[-4000:])


def prune_maps(store: Path, now: float = None):
    """Drop the leftovers of CACHE/maps: <entry>.del (a lane's half-done removal) and a .tmp (a copy in progress) once it
    is an hour old (its lane died). Finished entries stay: a subset build must not drop the other maps' (#2463)."""
    now = time.time() if now is None else now
    for o in store.iterdir():
        if o.suffix == ".del" or o.suffix == ".tmp" and now - o.stat().st_mtime > 3600:
            shutil.rmtree(o, ignore_errors=True)


def jobs() -> int:
    """Maps built at once: PD2R_25D_JOBS, else every core but two."""
    return max(1, int(os.environ.get("PD2R_25D_JOBS") or (os.cpu_count() or 3) - 2))


def merge_lod(base: bytes, adds: list, add) -> bytes:
    """One model_lod_desc.bin: each map's recorded add() arguments ([entries, own], pd2_25d_stage LOD_ADD) replayed onto
    the table before it, in map order, so the table is the one a serial chain of the maps writes (#2463)."""
    for entries, own in adds:
        base = add(base, {p: d for p, d, _b in entries}, {p: b for p, _d, b in entries}, own)
    return base


def cached_step(store: Path, key: str, out: Path, make, hits: list, miss=None) -> Path:
    """CACHE/maps/<key>/out: one map step's output folder (#2463); make(out) builds it on a miss, after miss().
    -> the folder to read."""
    hit = store / key
    if (hit / ".done").exists():
        hits.append(out.name)
        return hit / "out"
    if miss:
        miss()
    make(out)
    tmp = store / f"{key}.{os.getpid()}.{threading.get_ident()}.tmp"   # another lane may build the same key: only a whole copy gets .done
    shutil.rmtree(tmp, ignore_errors=True)
    shutil.copytree(out, tmp / "out")
    (tmp / ".done").write_text(key + "\n", encoding="utf-8")
    try:
        tmp.rename(hit)
    except OSError:
        shutil.rmtree(tmp, ignore_errors=True)
    return out


def upscale_miss(name: str, key: str):
    """An upscale step's miss (#2970): the install never starts Real-ESRGAN, under any flag."""
    raise InstallError(f"{name}: upscale step missed the cache (key {key}); upscaling needs the owner's direct approval; "
                       "run the upscale tool separately")


def upscale_key(s1: Path, env: dict) -> str:
    """The key of a map's upscale step, from its stage 1x output folder."""
    return step_key(step="upscale", export=kept_sha(s1, "export"), code=code_of("pd2_25d_upscale.py"), mxl=MXL_REV,
                    esrgan=U.PINS, env=env)


def preflight(data: Path, d2r: Path, d2r_sha: dict, mxl: Path, cache: Path, MAPS: list, stage1: bool) -> int:
    """--preflight (#3090): is every map's upscale step in CACHE? Never part of a build, never Real-ESRGAN. A map whose
    stage 1x entry is missing has no upscale key yet: --stage1 builds those (CPU, cached for the build), else they
    count as unknown. -> the exit code: 0 only when every map's upscale entry is there."""
    store, env = cache / "maps", map_env(mxl, Devices(cache))
    store.mkdir(parents=True, exist_ok=True)
    if stage1:
        with tempfile.TemporaryDirectory(prefix="pd2_25d_preflight_") as tmp, ThreadPoolExecutor(jobs()) as pool:
            list(pool.map(lambda i: build_map(i, MAPS[i], data, d2r, d2r_sha, mxl, None, cache, Path(tmp), env, True),
                          range(len(MAPS))))
    missing, unknown = [], []
    for m in MAPS:
        k1 = map_key(m, data, d2r_sha, env)
        if not (store / k1 / ".done").exists():
            unknown.append(m["name"])
        elif not (store / upscale_key(store / k1 / "out", env) / ".done").exists():
            missing.append(m["name"])
    print(json.dumps({"maps": len(MAPS), "upscale_hits": len(MAPS) - len(missing) - len(unknown),
                      "upscale_misses": len(missing), "no_stage1_yet": len(unknown), "misses": missing,
                      "no_stage1": unknown}, indent=1))
    return 1 if missing or unknown else 0


def build_map(i: int, m: dict, data: Path, d2r: Path, d2r_sha: dict, mxl: Path, esrgan: Path, cache: Path, work: Path,
              env: dict, stage1_only: bool = False) -> Path:
    """One map through stage 1x, upscale, stage 4x, light + verify, onto D2R's LOD table, each step cached by its own
    key in CACHE/maps/ -> the lit folder (its data/ and LOD_ADD)."""
    store, w = cache / "maps", work / str(i)
    ds1 = data / "global/tiles" / m["name"]
    common = ["--mxl", mxl, "--ds1", ds1, "--palette", d2r / f"data/global/palette/act{m['act']}/pal.dat",
              "--act", m["act"], "--biome", m["biome"], "--name", m["name"], "--excel", data / "global/excel",
              "--d2r", d2r, "--lod-base", d2r / "data" / S.LOD_DESC]   # D2R's: the add() it records needs no other
    for rel in m["dt1"]:
        src = data / "global/tiles" / rel if rel.lower().startswith("pd2assets/") else d2r / "data/global/tiles" / rel
        common += ["--dt1", f"{rel.lower()}={src}"]
    stage, light = TOOLS / "pd2_25d_stage.py", TOOLS / "pd2_25d_light.py"
    k1 = map_key(m, data, d2r_sha, env)
    hits, miss = [], None
    s1 = cached_step(store, k1, w / "s1", lambda o: run(stage, "build", *common, "--out", o / "1x", "--export", o / "export"), hits, miss)
    if stage1_only:
        return s1
    ku = upscale_key(s1, env)
    up = cached_step(store, ku, w / "4x", lambda o: upscale_miss(m["name"], ku), hits, miss)   # a hit skips the upscale's GPU lock
    ka = art_key(m["name"], s1 / "export", kept_sha(s1, "export"), kept_sha(up), env)
    if ka:   # stored repaint art for some of its tiles (#2920)
        up = cached_step(store, ka, w / "art", lambda o, u=up: run(TOOLS / "pd2_25d_art.py", "apply", "--map", m["name"], "--mxl", mxl,
                         "--export", s1 / "export", "--up", u, "--out", o), hits, miss)
    k4 = step_key(step="stage 4x", stage1=k1, out1=kept_sha(s1, "1x"), atlas=kept_sha(up))
    s4 = cached_step(store, k4, w / "stage", lambda o: run(stage, "build", *common, "--albedo", up, "--out", o), hits, miss)

    def lit(o):
        run(light, "light", "--mxl", mxl, "--stage", s4, "--ds1", ds1, "--levels", data / "global/excel/levels.txt",
            "--level", m["level"], "--stock-level", m["stock_level"], "--excel", LAMPS, "--d2r", d2r, "--out", o)
        run(light, "verify", "--mxl", mxl, "--d2r", d2r, o)
    out = cached_step(store, light_key(m, data, d2r_sha, kept_sha(s4), env), w / "lit", lit, hits, miss)
    print(f"{m['name']}: cached {hits or 'none'}", flush=True)   # s1 = stage 1x, stage = stage 4x, lit = light
    return out


WALL_GROUPS = "/pd2r25d/wallsprite/t/"   # MXL's shared wall atlas groups: t/<group>/*.model and t/<group>[-b<n>]_alb.texture


def own_group(rel: str, stem: str) -> str:
    """`rel` (a path below data/ or a game path) with its wall atlas group t/<group> renamed t/<group>-<stem> (#2494)."""
    i = rel.find(WALL_GROUPS)
    if i < 0:
        return rel
    j = i + len(WALL_GROUPS)
    seg, sep, rest = rel[j:].partition("/")
    if sep:
        return f"{rel[:j]}{seg}-{stem}/{rest}"
    if not seg.endswith("_alb.texture"):
        raise InstallError(f"{rel}: a wall atlas file of no kind this install renames")
    return f"{rel[:j]}{seg[:-len('_alb.texture')]}-{stem}_alb.texture"


def own_groups_text(text: str, stem: str) -> str:
    """Every quoted wall group path in a JSON text through own_group."""
    return re.sub(r'[^"]*' + re.escape(WALL_GROUPS) + r'[^"]*', lambda m: own_group(m.group(0), stem), text)


def retexture(blob: bytes, stem: str | None, dm, alias: dict = None) -> bytes:
    """A .model with each wall atlas texture it names through own_group (STEM None: not renamed), then through ALIAS
    (dup_atlases' {game path: kept game path}), written by MXL's own GR2 writer (d2r_model `dm`; it rebuilds the file
    byte for byte, so only the names change)."""
    alias = alias or {}
    gr2 = dm.Gr2File.read(blob)
    tree = dm.parse_tree(gr2)
    texs = list(tree["Textures"]) + [m["Texture"] for m in tree["Materials"] if m.get("Texture") is not None]
    for tex in {id(t): t for t in texs}.values():   # a material's texture is often one of tree["Textures"]: rename once
        name = own_group(tex["FromFileName"], stem) if stem else tex["FromFileName"]
        tex["FromFileName"] = alias.get(name.lower(), name)
    out = dm.Writer(gr2).build(tree).write()
    kept = {v.encode() for v in alias.values()}
    left = [r for r in S._texture_refs(out) if r.decode().lower() in alias or stem and WALL_GROUPS.encode() in r
            and not r.endswith(f"-{stem}_alb.texture".encode()) and r not in kept]
    if left:
        raise InstallError(f"a {stem or 'map'} model still names {left[0].decode()}")
    return out


_ALIAS = {}   # dup_atlases' map in an own_model worker, set once per process (not pickled again for each model)


def _set_alias(alias: dict):
    global _ALIAS
    _ALIAS = alias


def own_model(src: Path, out: Path, stem: str | None, mxl: Path):
    """One wall .model renamed (or, STEM None, only re-pointed at _ALIAS) through retexture into OUT, in a worker
    process: 16k models were one core's 77 s (#2500)."""
    sys.path.insert(0, str(mxl / "tools"))
    import d2r_model   # the GR2 reader and writer sprite_scene wrote the models with
    blob = retexture(src.read_bytes(), stem, d2r_model, _ALIAS)
    if os.path.lexists(out):
        os.unlink(out)   # never write through a link into the cache
    out.write_bytes(blob)


def lay_map(src: Path, dest: Path, stem: str, models: list, laid: dict) -> list:
    """One built map (its data/ and LOD_ADD) into DEST with its wall atlas groups as its own (own_group): each map builds
    alone, so MXL's shared groups held a different atlas per map at one path, and the last map laid won (#2494). Renamed
    files are new files at DEST; the rest are link_or_copy's links. A renamed .model goes on MODELS as own_model's
    (src, out, stem): its path names its map, so no other map lays it. laid: {rel: map} of the files laid so far; two
    maps may lay one file only when it is the same. -> the map's LOD_ADD, renamed."""
    for f in sorted(p for p in (src / "data").rglob("*") if p.is_file()):
        rel = f.relative_to(src / "data").as_posix()
        new = own_group(rel, stem)
        out = dest / new
        out.parent.mkdir(parents=True, exist_ok=True)
        if new != rel and rel.endswith(".model"):
            if new in laid:   # its path names its map: only two maps of one stem get here
                raise InstallError(f"{new}: {laid[new]} and {stem} built different files at one path")
            models.append((f, out, stem))
            laid.setdefault(new, stem)
            continue
        elif rel.endswith(".json") and WALL_GROUPS.encode() in f.read_bytes():
            blob = own_groups_text(f.read_text("utf-8"), stem).encode("utf-8")
        else:
            blob = None
        if rel != S.LOD_DESC and new in laid and out.read_bytes() != (f.read_bytes() if blob is None else blob):
            raise InstallError(f"{new}: {laid[new]} and {stem} built different files at one path")
        laid.setdefault(new, stem)
        if blob is None:
            link_or_copy(f, out)
        else:
            if os.path.lexists(out):
                os.unlink(out)   # never write through a link into the cache
            out.write_bytes(blob)
    return json.loads(own_groups_text((src / S.LOD_ADD).read_text("utf-8"), stem))


ATLASES = "hd/env/texture/pd2r25d/wallsprite"   # the albedo atlases: ATLASES/t/*_alb.texture, ATLASES/m/*_alb.texture


def dup_atlases(out_data: Path) -> dict:
    """Exact-duplicate albedo atlases of OUT_DATA (the v2/v3 variants of a level, a tileset in sibling maps) dropped, so
    one file per distinct atlas ships (#2507): -> {dropped game path: kept game path}, the kept one the first of its
    group by path, so a rerun keeps the same. Only the names at OUT_DATA go (links into the cache stay whole)."""
    files = sorted((out_data / ATLASES).glob("*/*_alb.texture"))
    by_size = {}
    for f in files:
        by_size.setdefault(f.stat().st_size, []).append(f)
    same = [f for g in by_size.values() if len(g) > 1 for f in g]
    with ThreadPoolExecutor(jobs()) as pool:   # hashlib frees the GIL: ~10 GB of atlases
        digest = dict(zip(same, pool.map(lambda f: sha_bytes(f.read_bytes()), same)))
    groups = {}
    for f in same:
        groups.setdefault(digest[f], []).append(f)
    alias = {}
    for g in groups.values():
        keep, *rest = sorted(g, key=lambda f: f.relative_to(out_data).as_posix())
        for f in rest:
            alias["data/" + f.relative_to(out_data).as_posix().lower()] = "data/" + keep.relative_to(out_data).as_posix()
            os.unlink(f)
    return alias


def build(data: Path, d2r: Path, mxl: Path, esrgan: Path, cache: Path, work: Path, MAPS: list, d2r_sha: dict) -> Path:
    """Every map of MAPS built at once (jobs() workers, each map on the mod's own LOD table) -> WORK/all/data: the maps
    laid in order and their LOD entries merged in order, as a serial chain of them lays it (#2463)."""
    merged, store = work / "all", cache / "maps"
    store.mkdir(parents=True, exist_ok=True)
    dev = Devices(cache)
    env = map_env(mxl, dev) if MAPS else {}
    # the biggest DS1 first (#3090), so no large map starts last and runs alone; the results stay in map order
    order = sorted(range(len(MAPS)), key=lambda i: -(data / "global/tiles" / MAPS[i]["name"]).stat().st_size)
    with ThreadPoolExecutor(jobs()) as pool:   # each step is its own process: threads only wait on them
        runs = {i: pool.submit(build_map, i, MAPS[i], data, d2r, d2r_sha, mxl, esrgan, cache, work, env) for i in order}
        built = [runs[i].result() for i in range(len(MAPS))]
    stale = A.unused(ART_USED)
    if stale:   # art for a tile no map lays now (repacked or dropped): drawn by nothing, so fix or drop the row
        print(f"art: {len(stale)} manifest rows match no tile of any map: {', '.join(t[:12] for t in stale[:20])}", flush=True)
    adds, laid, models = [], {}, []
    for m, src in zip(MAPS, built):
        adds.append(lay_map(src, merged / "data", Path(m["name"]).stem, models, laid))
    if MAPS:
        alias = dup_atlases(merged / "data")
        if alias:   # the laid models (not renamed) that name a dropped atlas: re-pointed like the renamed ones
            for f in sorted((merged / "data/hd/env/model/pd2r25d").rglob("*.model")):
                if any(r.decode().lower() in alias for r in S._texture_refs(f.read_bytes())):
                    models.append((f, f, None))
            print(f"atlases: {len(alias)} exact copies dropped", flush=True)
        sys.path.insert(0, str(mxl / "tools"))
        from model_lod_desc import add   # the add() sprite_scene ran
        with ProcessPoolExecutor(jobs(), initializer=_set_alias, initargs=(alias,)) as pool:   # the models in workers
            done = pool.map(own_model, *zip(*models), [mxl] * len(models), chunksize=64) if models else ()
            (merged / "data" / S.LOD_DESC).unlink()   # a link to a map's cached table: write a new file
            (merged / "data" / S.LOD_DESC).write_bytes(merge_lod((data / S.LOD_DESC).read_bytes(), adds, add))
            list(done)   # a worker's error raises here
    prune_maps(store)
    check_references(merged / "data", d2r, data / S.LOD_DESC, mxl, MAPS)
    return merged / "data"


def check_references(out_data: Path, d2r: Path, lod_base: Path, mxl: Path, MAPS: list):
    """Every path a map's preset, its .model files and model_lod_desc.bin name exists in the build output (or in D2R's
    own files), and the base table's entries are unchanged."""
    problems, models, textures = [], 0, 0
    scenes = [out_data / "hd/env/preset" / (m["name"][:-len(".ds1")] + ".json") for m in MAPS]
    sys.path.insert(0, str(Path(mxl) / "tools"))
    from model_lod_desc import fnv
    rebuilt = {fnv(p) for s in scenes for p in S.scene_models(s)}   # a populated base holds their older entries
    n = len(MAPS)
    # Every audit's base check is this one (each scene's models are in rebuilt), and stage's lost_entries rebuilds its
    # key set per base entry: 132 maps took 290 s (#2500). Stage's code keys its steps, so install runs it once here.
    base, merged = (S.lod_entries(Path(lod_base).read_bytes()), S.lod_entries((out_data / S.LOD_DESC).read_bytes())) \
        if n else ({}, {})   # no map: no table was built
    problems += [f"model_lod_desc entry of the base changed or dropped: {k:08x}"
                 for k, v in sorted(base.items()) if k not in rebuilt and merged.get(k) != v]
    with tempfile.TemporaryDirectory() as tmp, ProcessPoolExecutor(jobs()) as pool:   # pure Python: a map per worker (#2489)
        none = Path(tmp) / "none.bin"
        none.write_bytes(bytes(8))   # an empty base table: the audits check the rest
        audits = list(pool.map(S.audit, [out_data] * n, [d2r] * n, scenes, [none] * n, [mxl] * n, [rebuilt] * n))
    for m, scene, r in zip(MAPS, scenes, audits):
        models += r["models"]
        textures += r["textures"]
        problems += [f"{m['name']}: {x}" for x in r["problems"]]
        for dep in json.loads(scene.read_text("utf-8-sig")).get("dependencies", {}).get("models", ()):
            rel = dep["path"][len("data/"):-len(".model")] + "_lod0.model"   # a .model path names its LOD files
            if not (out_data / rel).exists() and not (d2r / "data" / rel).exists():
                problems.append(f"{m['name']}: dependency {dep['path']} does not exist")
    if problems:
        raise InstallError("a map names files the build does not have:" + "".join(chr(10) + "  " + x for x in problems[:40]))
    print(f"references ok: {len(MAPS)} maps, {models} models, {textures} textures, all present")


def is_image(rel: str) -> bool:
    return any(rel.startswith(p + "/") for p in IMAGES)


def check_against_git(built: Path, data: Path, keep: Path) -> list:
    """Every built file outside IMAGES equals its copy in files/data (a differing one is kept in KEEP to compare);
    -> the image rels."""
    problems, images = [], []
    for f in sorted(p for p in built.rglob("*") if p.is_file()):
        rel = f.relative_to(built).as_posix()
        if is_image(rel):
            images.append(rel)
            continue
        mine = data / rel
        if not mine.exists():
            problems.append(f"{rel}: built, but not in files/data")
        elif (S.lod_entries(f.read_bytes()) != S.lod_entries(mine.read_bytes()) if rel == S.LOD_DESC
              else f.read_bytes() != mine.read_bytes()):
            problems.append(f"{rel}: differs from files/data's")
            (keep / rel).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(f, keep / rel)
    if problems:
        raise InstallError("the build does not match the tested maps in git (a D2R patch or a changed table?); the "
                           f"built copies are in {keep}:\n  " + "\n  ".join(problems[:40]))
    return images


MANIFEST = ".manifest.json"   # in CACHE/installed/<key>: its image files and the git files it was checked against (#2621)


def git_digests(data: Path, rels) -> dict:
    """{rel: digest} of files/data's copies, compared as check_against_git compares them (model_lod_desc.bin by its
    entries: with scenes in RELS only those of their models, so a monster's new entry leaves the maps' tree valid, #3629);
    None: absent."""
    out, models = {}, set()
    for f in (data / r for r in rels if r.startswith("hd/env/preset/")):
        models |= set(re.findall(rb'"(data/[^"]+\.model)"', f.read_bytes().lower())) if f.is_file() else set()
    for rel in sorted(rels):
        f = data / rel
        if not f.is_file():
            out[rel] = None
        elif rel == S.LOD_DESC:
            entries = S.lod_entries(f.read_bytes())
            if models:
                entries = {k: entries.get(k) for k in (R.fnv1a(m.decode("utf-8")) for m in models)}
            digest = sha_bytes(repr(sorted(entries.items())).encode("utf-8"))
            out[rel] = MOVED.get(digest, digest)
        else:
            out[rel] = sha_bytes(f.read_bytes())
    return out


def check_mod_bin(data: Path, mod: Path):
    """--link pairs MOD's own tables with images built for files/data's: MOD's model_lod_desc.bin must resolve every
    entry as files/data's does, else the loader prepares the gap at startup and asserts (#3043)."""
    ours, theirs = data / S.LOD_DESC, mod / S.LOD_DESC
    if ours.is_file() and theirs.is_file() and ours.read_bytes() == theirs.read_bytes():
        git_digests(mod, [S.LOD_DESC])   # still parsed once: a corrupt bin fails here, before any link
        return   # the usual install copied it: equal bytes resolve equally, so the second parse is saved
    if git_digests(mod, [S.LOD_DESC]) != git_digests(data, [S.LOD_DESC]):
        raise InstallError(f"{mod / S.LOD_DESC} differs from {data / S.LOD_DESC}: the mod data is older than the "
                           "2.5D images; install the full mod data first (tools/install.ps1 -Data .)")


def inventory(tree: Path) -> dict:
    """{rel: size} of the files below TREE's IMAGES."""
    return {f.relative_to(tree).as_posix(): f.stat().st_size
            for top in IMAGES if (tree / top).is_dir() for f in (tree / top).rglob("*") if f.is_file()}


def scene_rels(MAPS: list) -> list:
    """The files besides images a build of MAPS writes, which check_against_git holds to git's."""
    rels = [S.LOD_DESC] if MAPS else []
    for m in MAPS:
        stem = Path(m["name"]).stem
        rels += [f"global/tiles/{m['name']}", f"hd/env/preset/{m['name'][:-len('.ds1')]}.json",
                 f"hd/env/biome/pd2r25d_{stem}.json", f"hd/env/vis/pd2r25d_{stem}.json"]
    return rels


def write_manifest(tree: Path, images: dict, checked: dict):
    tmp = tree / f"{MANIFEST}.{os.getpid()}.tmp"
    tmp.write_text(json.dumps({"images": images, "checked": checked}, sort_keys=True), "utf-8")
    os.replace(tmp, tree / MANIFEST)   # another lane may write the same: whole or not at all


def verify_installed(shared: Path, data: Path, MAPS: list):
    """Whether CACHE/installed/<key> may be reused (#2621): its key leaves out the scene, biome and vis files the cold
    path checks against git. -> None: no tree; False: incomplete (build it again); True: reuse. A tree checked against
    other git files fails as the cold build's check_against_git would. A tree from before MANIFEST must hold every model
    the committed scenes name, and then gets a manifest of what it holds, against today's git files."""
    if not shared.is_dir():
        return None
    have = inventory(shared)
    try:
        rec = json.loads((shared / MANIFEST).read_text("utf-8"))
    except FileNotFoundError:
        rec = None
    except (OSError, ValueError):
        return False
    if rec is None:
        need = set()
        for m in MAPS:
            scene = data / "hd/env/preset" / (m["name"][:-len(".ds1")] + ".json")
            if not scene.is_file():
                return False
            for dep in json.loads(scene.read_text("utf-8-sig")).get("dependencies", {}).get("models", ()):
                rel = dep["path"][len("data/"):-len(".model")] + "_lod0.model"   # as check_references reads it
                need |= {rel} if is_image(rel) else set()
        if any(not any(r.startswith(top + "/") for r in have) for top in IMAGES) or need - have.keys():
            return False
        write_manifest(shared, have, git_digests(data, scene_rels(MAPS)))
        return True
    if not isinstance(rec, dict) or rec.get("images") != have or not isinstance(rec.get("checked"), dict):
        return False
    now = git_digests(data, rec["checked"])
    changed = [r for r, d in sorted(rec["checked"].items()) if now[r] != d]
    if changed:
        raise InstallError(f"the cached images ({shared.name}) were checked against other map files than files/data's "
                           "(a changed scene?); a build of this key fails the same check:\n  " + "\n  ".join(changed[:40]))
    return True


def lay(out: Path, data: Path) -> tuple:
    """Copy CACHE/out/<key> into files/data's IMAGES; drop what the build did not write. -> (copied, kept, removed)."""
    want = set(inventory(out))
    copied = kept = removed = 0
    for top in IMAGES:
        for f in sorted((data / top).rglob("*")) if (data / top).exists() else ():
            if f.is_file() and f.relative_to(data).as_posix() not in want:
                f.unlink()
                removed += 1
    for rel in sorted(want):
        src, dest = out / rel, data / rel
        if dest.exists() and dest.stat().st_size == src.stat().st_size and dest.read_bytes() == src.read_bytes():
            kept += 1
            continue
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dest)
        copied += 1
    return copied, kept, removed


def unlink(folder: Path):
    """Remove FOLDER: a junction as a link only (never what it points at), a real folder (an older copied install) whole."""
    if folder.is_junction():
        os.rmdir(folder)
    elif folder.exists():
        shutil.rmtree(folder, onexc=writable)   # a junction inside is unlinked, not entered; read-only copies (#2552) cleared


ASIDE = ".old"   # <IMAGES folder>.old: a folder point() replaces, kept until every junction is made (#2622)


def point(shared: Path, mod_data: Path) -> int:
    """Each IMAGES folder of MOD_DATA a directory junction to SHARED's (#2489), all or none (#2622): the folders it
    replaces are renamed aside first and come back if any junction fails, so the model and texture roots never point at
    two trees. -> the junctions made (0: all current)."""
    todo = [(mod_data / top, shared / top) for top in IMAGES
            if not ((mod_data / top).is_junction() and os.path.realpath(mod_data / top) == os.path.realpath(shared / top))]
    aside, made = [], []
    try:
        for j, target in todo:
            old = j.with_name(j.name + ASIDE)
            unlink(old)   # a leftover of a run that died
            if os.path.lexists(j):
                j.rename(old)
                aside.append((old, j))
            j.parent.mkdir(parents=True, exist_ok=True)
            r = subprocess.run(["cmd", "/c", "mklink", "/J", str(j), str(target)], capture_output=True, text=True)
            if r.returncode:
                raise InstallError(f"mklink /J {j} failed: {r.stdout}{r.stderr}")
            made.append(j)
    except BaseException:
        for j in made:
            unlink(j)
        for old, j in aside:
            if not os.path.lexists(j):
                old.rename(j)
        raise
    for old, _j in aside:
        unlink(old)
    return len(made)


def writable(_f, path, _e):
    os.chmod(path, stat.S_IWRITE)
    os.unlink(path)


def publish(built: Path, images: list, shared: Path, data: Path, replace: bool = False):
    """The checked images into SHARED, whole or not at all (another lane may publish the same key), with their MANIFEST.
    Copies, not links into CACHE/maps, and read only: an older install's sync, which walks into a junction, fails
    instead of writing. REPLACE: SHARED is an incomplete tree, swapped out (to <key>.<pid>.del, pruned) only now."""
    tmp = shared.with_name(f"{shared.name}.{os.getpid()}.tmp")
    shutil.rmtree(tmp, onexc=writable) if tmp.exists() else None
    for top in IMAGES:
        (tmp / top).mkdir(parents=True)
    for rel in images:
        (tmp / rel).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(built / rel, tmp / rel)
        os.chmod(tmp / rel, stat.S_IREAD)
    checked = [f.relative_to(built).as_posix() for f in built.rglob("*") if f.is_file()]
    write_manifest(tmp, inventory(tmp), git_digests(data, [r for r in checked if not is_image(r)]))
    if replace and shared.is_dir():
        try:
            shared.rename(shared.with_name(f"{shared.name}.{os.getpid()}.del"))
        except OSError as e:
            shutil.rmtree(tmp, onexc=writable)
            raise InstallError(f"{shared} is incomplete and cannot be replaced (a game holds it open?): {e}")
    try:
        tmp.rename(shared)
    except OSError:
        if not shared.is_dir():
            raise
        shutil.rmtree(tmp, onexc=writable)


def pid_running(pid: int) -> bool:
    """Whether process PID runs (never signals it: os.kill on Windows terminates)."""
    import ctypes
    k = ctypes.WinDLL("kernel32", use_last_error=True)
    h = k.OpenProcess(0x1000, False, pid)   # PROCESS_QUERY_LIMITED_INFORMATION
    if not h:
        return ctypes.get_last_error() == 5   # access denied: it runs, as another user
    code = ctypes.c_ulong()
    k.GetExitCodeProcess(h, ctypes.byref(code))
    k.CloseHandle(h)
    return code.value == 259   # STILL_ACTIVE


def linked_trees(cache: Path, game: Path, toolkit: Path | None, link: str | None) -> set:
    """prune_25d_cache's junction targets inside CACHE, from PD2R_SLOTS_DIR's Slot*/mods, GAME's mods, the testing
    config's slots and LINK (#2757)."""
    import prune_25d_cache as P   # here: it imports this module
    slots = Path(os.environ["PD2R_SLOTS_DIR"]).glob("Slot*/mods") if os.environ.get("PD2R_SLOTS_DIR") else []
    config = P.config_slots(toolkit)
    if os.environ.get("MODKIT_TESTING_CONFIG") and not config:
        print(f"warning: MODKIT_TESTING_CONFIG is set but names no slot (--toolkit {toolkit}): its slots' trees are not "
              "protected from the prune")
    roots = [*slots, game / "mods", *(d / "mods" for d in config), *([Path(link)] if link else [])]
    return P.junction_targets(roots, cache)


def prune_installed(root: Path, keep: str, linked: set = frozenset()):
    """Keep KEEP, every tree a junction in LINKED (resolved, normcased paths) points into, and the newest others of
    CACHE/installed (a use touches its tree); an older tree goes by rename first, so a tree a running game holds open
    stays whole. A slot whose junction is not in LINKED is re-pointed at its next install."""
    def used(o):
        p = os.path.normcase(os.path.realpath(o))
        return any(t == p or t.startswith(p + os.sep) for t in linked)
    trees = sorted((o for o in root.iterdir() if "." not in o.name and o.name != keep and not used(o)),
                   key=lambda o: o.stat().st_mtime)
    for old in trees[:max(0, len(trees) + 1 - KEEP_INSTALLED)] + [o for o in root.iterdir() if o.suffix == ".del"]:
        try:
            gone = old if old.suffix == ".del" else old.rename(old.with_name(old.name + ".del"))
        except OSError:
            continue
        try:
            shutil.rmtree(gone, onexc=writable)
        except OSError:
            pass   # a file still open: the next prune takes the rest
    for tmp in root.glob("*.*.tmp"):   # <key>.<pid>.tmp of a publish whose process died
        if tmp.name.split(".")[1].isdigit() and not pid_running(int(tmp.name.split(".")[1])):
            try:
                shutil.rmtree(tmp, onexc=writable)
            except OSError:
                pass


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--game", help="the D2R folder whose CASC is read (never written)")
    ap.add_argument("--data", default=str(ROOT), help="the project (its files/data gets the images)")
    ap.add_argument("--cache", default=default_cache())
    ap.add_argument("--toolkit", help="the toolkit checkout with modkit (default: modkit importable)")
    ap.add_argument("--link", metavar="MOD_DATA", help="junction MOD_DATA's image folders to the shared tree instead")
    ap.add_argument("--unlink", metavar="MOD_DATA", help="only remove the image folders of MOD_DATA (junctions: the link) and files/data")
    ap.add_argument("--preflight", action="store_true", help="only report whether every map's upscale step is cached (exit 1 if not)")
    ap.add_argument("--stage1", action="store_true", help="with --preflight: build the missing stage 1x steps (CPU) to key them")
    a = ap.parse_args(argv)
    data = Path(a.data).resolve() / "files" / "data"
    if a.unlink:   # files/data's older copies would reach the mod through modkit build too
        for top in IMAGES:
            unlink(Path(a.unlink) / top)
            unlink(Path(a.unlink) / (top + ASIDE))   # point()'s, had it died mid-switch
            unlink(data / top)
        return 0
    if not a.game:
        ap.error("--game is required")
    if a.link:
        check_mod_bin(data, Path(a.link))   # before any build or junction
    cache, game = Path(a.cache), Path(a.game)
    cache.mkdir(parents=True, exist_ok=True)
    todo = maps(data)
    if a.preflight:
        mxl = Path(os.environ["PD2R_MXL"]) if os.environ.get("PD2R_MXL") else fetch_zip(MXL_ZIP, cache / f"mxl-{MXL_REV[:12]}")
        mxl = pd2r_names(mxl, cache / f"pd2r25d-{MXL_REV[:12]}")
        with tempfile.TemporaryDirectory(prefix="pd2_25d_install_") as tmp:
            d2r = Path(tmp) / "d2r"
            d2r_sha = d2r_extract(game, Path(a.toolkit) if a.toolkit else None, d2r, d2r_files(todo))
            return preflight(data, d2r, d2r_sha, mxl, cache, todo, a.stage1)
    # the D2R build stands for its files, so a current key reads no CASC; the map steps key the files themselves
    key = cache_key({".build.info": sha_bytes((game / ".build.info").read_bytes())}, data, MXL_REV,
                    json.dumps(U.PINS, sort_keys=True), todo)
    shared = cache / "installed" / key
    reuse = verify_installed(shared, data, todo)
    if reuse:
        print(f"2.5D images cached ({key})")
    else:
        if reuse is False:
            print(f"2.5D images cached ({key}) are incomplete: building them again", flush=True)
        mxl = Path(os.environ["PD2R_MXL"]) if os.environ.get("PD2R_MXL") else fetch_zip(MXL_ZIP, cache / f"mxl-{MXL_REV[:12]}")
        mxl = pd2r_names(mxl, cache / f"pd2r25d-{MXL_REV[:12]}")
        if os.environ.get("PD2R_ESRGAN"):
            esrgan = Path(os.environ["PD2R_ESRGAN"])
        else:
            esrgan = fetch_zip(ESRGAN_ZIP[0], cache / "realesrgan-v0.2.5.0", ESRGAN_ZIP[1]) / "realesrgan-ncnn-vulkan.exe"
        with tempfile.TemporaryDirectory(prefix="pd2_25d_install_") as tmp:
            d2r = Path(tmp) / "d2r"
            d2r_sha = d2r_extract(game, Path(a.toolkit) if a.toolkit else None, d2r, d2r_files(todo))
            built = build(data, d2r, mxl, esrgan, cache, Path(tmp) / "work", todo, d2r_sha)
            publish(built, check_against_git(built, data, cache / "mismatch"), shared, data, replace=reuse is False)
    os.utime(shared)
    prune_installed(shared.parent, key, linked_trees(cache, game, Path(a.toolkit) if a.toolkit else None, a.link))
    if a.link:
        made = point(shared, Path(a.link))
        print(f"2.5D images: {f'{made} junctions made' if made else 'junctions current'} -> {shared}")
        print(f"model records: {R.write(Path(a.link), linked=IMAGES[:1])} -> {Path(a.link) / R.RECORDS}")   # #2732
        return 0
    copied, kept, removed = lay(shared, data)
    print(f"2.5D images: {copied} copied, {kept} unchanged, {removed} removed -> {data}")
    print(f"model records: {R.write(data, linked=IMAGES[:1])} -> {data / R.RECORDS}")   # #2732: modkit build ships it in the mod
    return 0


if __name__ == "__main__":
    sys.exit(main())
