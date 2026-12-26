"""Guide sheets for the map remaster (#2842, HR-05 #2922): a frozen plan puts every unique tile on one guide sheet of one
batch; `guide` writes each sheet's request (guide, mask, layout, prompt) into a request cache; a Codex lane paints each
guide with the built-in image tool and `import` files the result. Runbook: docs/process/art-generation.md.

  py -3 tools/pd2_art_gen.py scan --map frozenriver1 [--map ...] --out TILES.tsv
  py -3 tools/pd2_art_gen.py plan --spec SPEC.json --tiles TILES.tsv --out PLAN.json
  py -3 tools/pd2_art_gen.py guide --plan PLAN.json --batch NAME [--first N] [--max N]
  py -3 tools/pd2_art_gen.py call --request DIR [--session ID] [--generated DIR]      (just before each image tool call)
  py -3 tools/pd2_art_gen.py import --request DIR --image PNG [--session ID]
  py -3 tools/pd2_art_gen.py ledger --event start|end|note [--limit TEXT] [--session ID] [--note TEXT]

A tile is one picture of a map's 1x export atlas (CACHE/maps/<key>/out/export, written by pd2_25d_stage.py --export);
its key is tile_sha(): sha256 of its size, alpha and opaque RGB, so a picture shared by many maps is painted once.
A guide is the pilot's sheet (1536x1024, 3x2 slots of 512, each tile Lanczos-fitted into 448 on grey 104): the tile's
4x Real-ESRGAN pixels (the upscale entry whose upscale.json names the export png) under the 1x alpha. A request's key is
sha256 of the guide's and mask's pixels and the prompt, so a sheet already in the cache is never generated again and
re-running the same command resumes. The store (PD2R_ART_STORE, else the `art` folder next to the 2.5D cache) holds
requests/<2 hex>/<key>/ (guide.png, mask.png, prompt.txt, request.json, result.json once imported), raw sheets as
objects/sha256/<2 hex>/<sha> (toolkit assetkit.store), ledger.jsonl and plans/<plan>/<batch>/status.json. No network.
"""
from __future__ import annotations

import argparse
import datetime
import hashlib
import json
import os
import shutil
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SHEET, GRID, SLOT, FIT, GREY = (1536, 1024), (3, 2), 512, 448, (104, 104, 104)
GROUPS = ("floor", "wall", "tree", "roof")   # one sheet holds one group; props and lower walls go with walls
PER_SHEET = GRID[0] * GRID[1]


def store_root() -> Path:
    from pd2_25d_art import store_root as root   # the build's rule, so both find one store
    return root()


def cache_root() -> Path:
    from pd2_25d_install import default_cache
    return Path(default_cache())


def tile_sha(rgba) -> str:
    """The art key of one tile picture (h, w, 4) uint8: the register's, which the build's manifest rows are keyed by (#2924)."""
    from pd2_art_register import tile_sha as key
    return key(rgba)


def kind_of(atlas: str, name: str) -> str:
    """floor, or the tile name's first word without its variant: 'wallv1_1_0_3' -> wall (MXL sprite_scene.tile_name)."""
    if atlas.endswith("_floor"):
        return "floor"
    word = name.split("_")[0].rstrip("0123456789")
    return word[:-1] if word.endswith("v") else word


def group_of(kind: str) -> str:
    return kind if kind in GROUPS else "wall"


def exports_of(cache: Path, m: str) -> list:
    """The finished stage-1x exports that have map m's floor atlas, newest first."""
    hits = [d for d in (cache / "maps").glob(f"*/out/export/{m}_floor_atlas.json") if (d.parents[2] / ".done").exists()]
    return [p.parent for p in sorted(hits, key=lambda p: ((p.parents[2] / ".done").stat().st_mtime, str(p)), reverse=True)]


def export_of(cache: Path, m: str) -> Path:
    """The newest finished stage-1x export that has map m's floor atlas.
    shortcut: newest by .done time, not the current build's key; upgrade if a stale entry is ever newer."""
    hits = exports_of(cache, m)
    if not hits:
        raise SystemExit(f"pd2_art_gen: no finished export of {m} in {cache / 'maps'} (install the map once)")
    return hits[0]


def tiles_of(export: Path):
    """-> [(sha, kind, w, h, 'atlas/tile', png, atlas_xy)] of every tile in one export folder."""
    import numpy as np
    from PIL import Image
    out = []
    for js in sorted(export.glob("*_atlas.json")):
        t = json.loads(js.read_text("utf-8"))
        png = js.with_name(t["atlas"] + "_atlas.png")
        with Image.open(png) as im:
            px = np.asarray(im.convert("RGBA"))
        for name, v in sorted(t["tiles"].items()):
            (x, y), (x0, y0, x1, y1) = v["atlas_xy"], v["sprite_rect"]
            w, h = x1 - x0, y1 - y0
            out.append((tile_sha(px[y:y + h, x:x + w]), kind_of(t["atlas"], name), w, h, f"{t['atlas']}/{name}", png, (x, y)))
    return out


def scan(maps, cache: Path) -> list:
    """-> TSV rows (tile, kind, w, h, name, maps) of every unique tile the maps draw, sorted by tile."""
    rows = {}
    for m in maps:
        export = export_of(cache, m)
        print(f"{m}: {export.parents[1].name}", file=sys.stderr)
        for sha, kind, w, h, name, _png, _xy in tiles_of(export):
            r = rows.setdefault(sha, {"kind": kind, "w": w, "h": h, "name": name, "maps": set()})
            r["name"] = min(r["name"], name)
            r["maps"].add(m)
    return [(s, r["kind"], r["w"], r["h"], r["name"], ",".join(sorted(r["maps"]))) for s, r in sorted(rows.items())]


def read_tiles(path: Path) -> list:
    lines = path.read_text("utf-8").splitlines()
    assert lines[0] == "tile\tkind\tw\th\tname\tmaps", f"{path}: unexpected header"
    return [dict(zip(("tile", "kind", "w", "h", "name", "maps"), ln.split("\t"))) for ln in lines[1:] if ln]


def plan(spec: dict, tiles: list) -> dict:
    """Each tile goes to the first batch (spec order) whose maps draw it, then onto 6-slot sheets per group, sorted by
    name so a sheet holds neighbours from one tileset. Pure function of its inputs: the same files give the same bytes."""
    done, batches = set(), []
    for b in spec["batches"]:
        mine = [t for t in tiles if t["tile"] not in done and set(t["maps"].split(",")) & set(b["maps"])]
        done |= {t["tile"] for t in mine}
        sheets = []
        for g in GROUPS:
            ts = sorted((t for t in mine if group_of(t["kind"]) == g), key=lambda t: (t["name"], t["tile"]))
            if ts and g not in b["prompt"]:
                raise SystemExit(f"pd2_art_gen: batch {b['name']} has {g} tiles but no {g} prompt")
            sheets += [{"id": f"{b['name']}-{g}-{i // PER_SHEET + 1:03d}", "group": g,
                        "tiles": [t["tile"] for t in ts[i:i + PER_SHEET]]} for i in range(0, len(ts), PER_SHEET)]
        prompts = {g: (b["prompt"]["prefix"] + " " + b["prompt"][g]).strip() for g in GROUPS if g in b["prompt"]}
        batches.append({"name": b["name"], "maps": b["maps"], "prompts": prompts, "sheets": sheets})
    left = [t["tile"] for t in tiles if t["tile"] not in done]
    if left:
        raise SystemExit(f"pd2_art_gen: {len(left)} tiles are drawn by no batch's maps (first {left[0]})")
    return {"plan": spec["name"], "format": 1,
            "sheet": {"size": list(SHEET), "grid": list(GRID), "slot": SLOT, "fit": FIT, "background": list(GREY)},
            "batches": batches}


def plan_bytes(p: dict) -> bytes:
    return (json.dumps(p, indent=1, sort_keys=True, ensure_ascii=True) + "\n").encode("utf-8")


class Pixels:
    """4x pixels of tiles found by sha in the maps' exports: the upscale entry that names the export png's sha."""

    def __init__(self, cache: Path, maps):
        self.where, self.exports = {}, []   # exports: the maps/ entry names the tiles were read from (the ledger's, #3017)
        for m in maps:
            self.exports.append(export_of(cache, m).parents[1].name)
            for sha, kind, w, h, _name, png, xy in tiles_of(export_of(cache, m)):
                self.where.setdefault(sha, (png, xy, w, h))
        self.up = {}
        for uj in (cache / "maps").glob("*/out/upscale.json"):
            if (uj.parents[1] / ".done").exists() and not (uj.parent / "art.json").exists():   # an art step's copy holds painted tiles, not the stock 4x
                for atlas, info in json.loads(uj.read_text("utf-8")).get("atlases", {}).items():
                    self.up.setdefault(info.get("in_png"), uj.with_name(atlas + "_atlas.png"))
        self.open = {}

    def image(self, path: Path):
        from PIL import Image
        if path not in self.open:
            with Image.open(path) as im:
                self.open[path] = im.convert("RGBA")
        return self.open[path]

    def tile(self, sha: str):
        """-> RGBA image: the 4x RGB under the 1x alpha (nearest), so the silhouette is the pipeline's own."""
        from PIL import Image
        if sha not in self.where:
            raise SystemExit(f"pd2_art_gen: tile {sha} is in no current export of the batch's maps (rescan and re-plan)")
        png, (x, y), w, h = self.where[sha]
        up = self.up.get(hashlib.sha256(png.read_bytes()).hexdigest())
        if not up or not up.exists():
            raise SystemExit(f"pd2_art_gen: no finished upscale of {png} (install the map once)")
        small, big = self.image(png), self.image(up)
        s = big.width // small.width
        tile = big.crop((x * s, y * s, (x + w) * s, (y + h) * s))
        tile.putalpha(small.crop((x, y, x + w, y + h)).getchannel("A").resize(tile.size, Image.Resampling.NEAREST))
        return tile


def pixel_sha(im) -> str:
    return hashlib.sha256(f"{im.mode} {im.width}x{im.height}\n".encode() + im.tobytes()).hexdigest()


def make_sheet(tiles) -> tuple:
    """-> (guide RGB, mask L, slots) of up to six RGBA tiles, as the pilot's map-pilot/export.py laid them."""
    from PIL import Image
    guide, mask, slots = Image.new("RGB", SHEET, GREY), Image.new("L", SHEET), []
    for j, (sha, tile) in enumerate(tiles):
        scale = min(FIT / tile.width, FIT / tile.height)
        fit = tile.resize((max(1, round(tile.width * scale)), max(1, round(tile.height * scale))), Image.Resampling.LANCZOS)
        x = j % GRID[0] * SLOT + (SLOT - fit.width) // 2
        y = j // GRID[0] * SLOT + (SLOT - fit.height) // 2
        guide.paste(fit, (x, y), fit)
        mask.paste(fit.getchannel("A"), (x, y))
        slots.append({"tile": sha, "source_size": [tile.width, tile.height], "guide_box": [x, y, x + fit.width, y + fit.height]})
    return guide, mask, slots


def request_key(guide, mask, prompt: str) -> str:
    return hashlib.sha256(json.dumps({"guide": pixel_sha(guide), "mask": pixel_sha(mask), "prompt": prompt},
                                     sort_keys=True).encode("utf-8")).hexdigest()


def request_dir(store: Path, key: str) -> Path:
    return store / "requests" / key[:2] / key


def write_request(store: Path, key: str, guide, mask, prompt: str, meta: dict) -> Path:
    """The request folder, written once through a temporary copy (an existing one is never changed)."""
    d = request_dir(store, key)
    if (d / "request.json").exists():
        return d
    tmp = d.with_name(f"{key}.{os.getpid()}.tmp")
    shutil.rmtree(tmp, ignore_errors=True)
    tmp.mkdir(parents=True)
    guide.save(tmp / "guide.png")
    mask.save(tmp / "mask.png")
    (tmp / "prompt.txt").write_text(prompt + "\n", encoding="utf-8", newline="\n")
    (tmp / "request.json").write_text(json.dumps({**meta, "key": key, "guide": pixel_sha(guide), "mask": pixel_sha(mask),
                                                  "prompt": prompt}, indent=1, sort_keys=True) + "\n", encoding="utf-8")
    try:
        tmp.rename(d)
    except OSError:   # another run wrote it first
        shutil.rmtree(tmp, ignore_errors=True)
    return d


def now() -> str:
    return datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def log(store: Path, **row) -> None:
    store.mkdir(parents=True, exist_ok=True)
    with open(store / "ledger.jsonl", "a", encoding="utf-8", newline="\n") as f:
        f.write(json.dumps({"time": now(), **row}, sort_keys=True) + "\n")


GENERATED = Path.home() / ".codex" / "generated_images"   # where the Codex image tool saves its pictures


def output_id(generated: Path) -> str:
    # Bind snapshots to their folder without recording a local profile path in the ledger.
    return hashlib.sha256(os.fsencode(os.path.normcase(generated.resolve()))).hexdigest()


def session_pngs(generated: Path, session: str) -> list[Path]:
    """A missing folder is normal before the first image. An unreadable one is not an empty snapshot."""
    if not session:
        return []
    if session in (".", "..") or Path(session).name != session:
        raise SystemExit("pd2_art_gen: --session must be a session id")
    folder = generated / session
    try:
        return sorted(f for f in folder.iterdir() if f.match("*.png") and f.is_file())
    except FileNotFoundError:
        return []


def call_window(generated: Path, current: dict, following: dict | None) -> list[Path]:
    """The image tool creates a fresh exec-<id>.png. Compare names at each boundary independently
    so Windows file clock granularity cannot hide a new picture. Older rows have only timestamps."""
    session = current.get("session", "")
    if not session:
        return []
    if "pngs" in current and current["output_id"] != output_id(generated):
        raise SystemExit(f"pd2_art_gen: use the same --generated folder as the call for {current['sheet']}")
    files = session_pngs(generated, session)
    if "pngs" in current:
        before = set(current["pngs"][session])
        files = [f for f in files if f.name not in before]
    else:
        files = [f for f in files if f.stat().st_mtime >= current["t"]]
    if following:
        if "pngs" in following and "pngs" in current:
            if following["output_id"] != current["output_id"] or session not in following["pngs"]:
                raise SystemExit(f"pd2_art_gen: missing closing snapshot for {current['sheet']}, import by hand")
            at_end = set(following["pngs"][session])
            files = [f for f in files if f.name in at_end]
        else:
            files = [f for f in files if f.stat().st_mtime < following["t"]]
    return files


def recover(store: Path, generated: Path, plan: str | None = None, batch: str | None = None) -> list:
    """Import what a stopped session left behind: a request with a `call` line and no result gets the one PNG the
    image tool saved in the caller's own folder, `generated`/<call's session id>, between that call and the next; other
    sessions' pictures are never looked at, and a call with no session is not recovered. Several such PNGs stop the run.
    With `plan` and `batch` only that batch's calls are recovered (a lane never files or trips over another batch's
    in-flight sheet); the other batches' calls still end each window. -> the recovered sheets."""
    led = store / "ledger.jsonl"
    rows = [json.loads(x) for x in led.read_text("utf-8").splitlines()] if led.exists() else []
    # Snapshots close the preceding ledger entry even if the wall clock moved backwards.
    calls = [r for r in rows if r.get("event") == "call"]
    if not any("pngs" in r for r in calls):
        calls.sort(key=lambda r: r["t"])
    used = {r["raw"] for r in rows if r.get("event") == "import"}
    out = []
    for i, c in enumerate(calls):
        d = request_dir(store, c["request"])
        if (d / "result.json").exists() or (batch and (c.get("plan"), c.get("batch")) != (plan, batch)):
            continue
        following = calls[i + 1] if i + 1 < len(calls) else None
        hits = [f for f in call_window(generated, c, following)
                if hashlib.sha256(f.read_bytes()).hexdigest() not in used]
        if len(hits) > 1:
            raise SystemExit(f"pd2_art_gen: {len(hits)} unimported pictures after the call for {c['sheet']}: "
                             f"import the right one by hand ({', '.join(map(str, hits))})")
        if hits:
            used.add(import_sheet(store, d, hits[0], c.get("session", ""))["raw"])
            out.append(c["sheet"])
            print(f"{c['sheet']}: recovered {hits[0]}", file=sys.stderr)
    return out


def call(store: Path, request: Path, session: str, generated: Path | None = None) -> None:
    """Note that the image tool is about to be called for a request, so a resume can find its picture (recover)."""
    req = json.loads((request / "request.json").read_text("utf-8"))
    if (request / "result.json").exists():
        raise SystemExit(f"pd2_art_gen: {req['sheet']} already has a result; do not call the image tool for it")
    try:   # the export entries the batch's last guide read: prune_25d_cache keeps them (#3017); absent before that guide
        exports = json.loads((store / "plans" / req["plan"] / req["batch"] / "status.json").read_text("utf-8")).get("exports", [])
    except (OSError, ValueError):
        exports = []
    # Each call also ends the previous window, even when a different batch or session starts.
    ledger = store / "ledger.jsonl"
    rows = reversed(ledger.read_text("utf-8").splitlines()) if ledger.exists() else ()
    previous = next((r for r in map(json.loads, rows) if r.get("event") == "call"), {})
    generated = generated or GENERATED
    root_id = output_id(generated)
    prior_session = previous.get("session")
    if prior_session and "pngs" in previous and previous["output_id"] != root_id:
        if not (request_dir(store, previous["request"]) / "result.json").exists():
            raise SystemExit(f"pd2_art_gen: use the same --generated folder until {previous['sheet']} is resolved")
        prior_session = None
    pngs = {sid: [f.name for f in session_pngs(generated, sid)]
            for sid in dict.fromkeys((prior_session, session)) if sid}
    log(store, event="call", pngs=pngs, output_id=root_id,
        plan=req["plan"], batch=req["batch"], sheet=req["sheet"], request=req["key"],
        session=session, t=time.time(), **({"exports": exports} if exports else {}))


def guide(plan_path: Path, batch: str, store: Path, cache: Path, first: int | None, most: int,
          generated: Path = GENERATED) -> list:
    """Write the request of each of the batch's first `first` sheets (all by default) -> its pending ones, at most `most`."""
    p = json.loads(plan_path.read_text("utf-8"))
    b = next((x for x in p["batches"] if x["name"] == batch), None)
    if b is None:
        raise SystemExit(f"pd2_art_gen: no batch {batch} in {plan_path}")
    recover(store, generated, p["plan"], batch)   # before listing: a picture saved but not imported is never asked for again
    px, status, pending = Pixels(cache, b["maps"]), {}, []
    sheets = b["sheets"][:first] if first is not None else b["sheets"]
    for s in sheets:
        g, m, slots = make_sheet([(t, px.tile(t)) for t in s["tiles"]])
        prompt = b["prompts"][s["group"]]
        key = request_key(g, m, prompt)
        d = write_request(store, key, g, m, prompt, {"plan": p["plan"], "batch": batch, "sheet": s["id"], "slots": slots})
        done = (d / "result.json").exists()
        status[s["id"]] = {"request": key, "done": done}
        if not done:
            pending.append({"sheet": s["id"], "request": str(d), "guide": str(d / "guide.png"), "prompt": str(d / "prompt.txt")})
    out = store / "plans" / p["plan"] / batch / "status.json"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps({"plan": p["plan"], "batch": batch, "sheets": len(b["sheets"]), "considered": len(sheets),
                               "done": sum(v["done"] for v in status.values()), "status": status,
                               "exports": sorted(set(px.exports))}, indent=1, sort_keys=True)
                   + "\n", encoding="utf-8")
    print(f"{batch}: {len(sheets)} of {len(b['sheets'])} sheets, {len(sheets) - len(pending)} done, {len(pending)} pending,"
          f" listing {min(len(pending), most)}", file=sys.stderr)
    return pending[:most]


def import_sheet(store: Path, request: Path, image: Path, session: str) -> dict:
    """File a generated sheet as the request's result: the raw PNG goes into the store as is; registration (HR-04) reads it."""
    from PIL import Image
    req = json.loads((request / "request.json").read_text("utf-8"))
    raw = hashlib.sha256(image.read_bytes()).hexdigest()
    res = request / "result.json"
    if res.exists():
        old = json.loads(res.read_text("utf-8"))
        if old["raw"] == raw:
            return old
        raise SystemExit(f"pd2_art_gen: {req['sheet']} already has result {old['raw'][:12]}; a new attempt needs a new prompt")
    with Image.open(image) as im:
        if im.format != "PNG":
            raise SystemExit(f"pd2_art_gen: {image} is {im.format}, not PNG")
        size = im.size
    if abs(size[0] * SHEET[1] - size[1] * SHEET[0]) > SHEET[0] * size[1] // 100:
        raise SystemExit(f"pd2_art_gen: {image} is {size[0]}x{size[1]}, not the guide's 3:2 (wrong file?)")
    led = store / "ledger.jsonl"
    for ln in led.read_text("utf-8").splitlines() if led.exists() else []:
        r = json.loads(ln)
        if r.get("event") == "import" and r.get("raw") == raw:
            raise SystemExit(f"pd2_art_gen: {image} is already the result of {r['sheet']} (wrong file?)")
    sys.path.insert(0, str(__import__("pd2_table").toolkit(ROOT)))
    from assetkit import store as hstore
    obj = hstore.put(image, store, keep=True)
    out = {"raw": raw, "size": list(size), "object": str(Path(obj["object"]).relative_to(store)).replace("\\", "/"),
           "source": str(image), "imported": now(), "session": session}
    res.write_text(json.dumps(out, indent=1, sort_keys=True) + "\n", encoding="utf-8")
    log(store, event="import", plan=req["plan"], batch=req["batch"], sheet=req["sheet"], request=req["key"], raw=raw,
        session=session)
    return out


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    a = sub.add_parser("scan", help="unique tiles of maps -> TSV")
    a.add_argument("--map", action="append", required=True)
    a.add_argument("--out", required=True)
    a = sub.add_parser("plan", help="spec + tiles -> frozen plan JSON")
    a.add_argument("--spec", required=True)
    a.add_argument("--tiles", required=True)
    a.add_argument("--out", required=True)
    a = sub.add_parser("guide", help="write the batch's requests, print pending ones as JSON lines")
    a.add_argument("--plan", required=True)
    a.add_argument("--batch", required=True)
    a.add_argument("--first", type=int, help="only the batch's first N sheets (plan order)")
    a.add_argument("--max", type=int, default=60, help="print at most N pending (default 60, one session's cap)")
    a.add_argument("--generated", default=str(GENERATED), help="the image tool's output folder (recovery)")
    a = sub.add_parser("call", help="record an image tool call for a request (just before it)")
    a.add_argument("--request", required=True)
    a.add_argument("--session", default="")
    a.add_argument("--generated", default=str(GENERATED), help="same image output folder as guide")
    a = sub.add_parser("import", help="file a generated sheet as a request's result")
    a.add_argument("--request", required=True)
    a.add_argument("--image", required=True)
    a.add_argument("--session", default="")
    a = sub.add_parser("ledger", help="append a ledger line (limit readings)")
    a.add_argument("--event", required=True, choices=("start", "end", "note"))
    a.add_argument("--limit", default="")
    a.add_argument("--session", default="")
    a.add_argument("--note", default="")
    o = ap.parse_args(argv)
    if o.cmd == "scan":
        rows = scan(o.map, cache_root())
        Path(o.out).write_text("tile\tkind\tw\th\tname\tmaps\n" + "".join("\t".join(map(str, r)) + "\n" for r in rows),
                               encoding="utf-8", newline="\n")
        print(f"{len(rows)} tiles", file=sys.stderr)
    elif o.cmd == "plan":
        p = plan(json.loads(Path(o.spec).read_text("utf-8")), read_tiles(Path(o.tiles)))
        Path(o.out).write_bytes(plan_bytes(p))
        print(", ".join(f"{b['name']}: {len(b['sheets'])} sheets" for b in p["batches"]), file=sys.stderr)
    elif o.cmd == "guide":
        for r in guide(Path(o.plan), o.batch, store_root(), cache_root(), o.first, o.max, Path(o.generated)):
            print(json.dumps(r))
    elif o.cmd == "call":
        call(store_root(), Path(o.request), o.session, Path(o.generated))
    elif o.cmd == "import":
        print(json.dumps(import_sheet(store_root(), Path(o.request), Path(o.image), o.session)))
    else:
        log(store_root(), event=o.event, limit=o.limit, session=o.session, note=o.note)
    return 0


if __name__ == "__main__":
    sys.exit(main())
