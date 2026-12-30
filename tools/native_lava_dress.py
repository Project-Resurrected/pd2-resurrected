"""Dresses a native map's lava shore with D2R's own act 4 lava effects and lights, as a preset fragment.

    py -3 tools/native_lava_dress.py --map lava1 --surface FRAG --mod MOD_DATA --export ATLAS_EXPORT_DIR
        --tiles D2R_EXTRACT/data/global/tiles --out DIR

Lava no player can get on screen from walkable land stays bare. If the finished preset (installed preset + native_lava.py's
fragment + this one) would hold more than --budget entities, one factor k thins the whole map alike: glows and lights, the least
visible, to 1/k^2, splashes to 1/k. The bank itself is native_lava.py's: stock edge pieces, low enough to stay under walkable art, vanish behind it. Stock's rock kits
are left out: the point lights a pd2r25d map needs for its flat land art reach every shore and turn them bright orange. No
collision is added. Same inputs give the same bytes. World: 10 units a cell; stock lava and its effects lie at y -2, a map's own where
native_lava.py put it.
"""
import argparse
import copy
import json
import math
import random
import sys
from pathlib import Path

import numpy as np
from scipy import ndimage as nd

sys.path.insert(0, str(Path(__file__).resolve().parent))
from native_lava import Floor, lod0  # noqa: E402
from native_lava_common import Cells  # noqa: E402
from native_lava_overlay import merge_preset  # noqa: E402

C = 0.5             # grid step, units
N = int(10 / C)     # grid steps a cell
PAD = 5             # cells read around the section
REACH_CELLS = 1.5   # a light this many cells past its radius from land lights no land
GLOW, SPLASH, SPOT, POINT = 307, 353, 2900, 900   # lava units^2 per piece, medians of 35 stock rooms; POINT: more, close to the rock, for stock's torches
FX = "data/hd/vfx/particles/env/Act4/Expansion/FX_Act4Expansion_%s.particles"
SCREEN = 7          # cells from the player to a screen edge, sideways and up: 5.6 (19:9) and 5.3 at default zoom, and 1.5 for half a glow
POND = 250          # units^2: a smaller pool stays bare, a glow card is 900
BYTES = 7_000_000   # of the finished preset; the largest scene measured in game had 7,999,943
ID = 0x72000000     # above every id of the pd2r25d presets


def ground(cells: Cells, floor: Floor, box: tuple) -> dict:
    """Boolean grids [z, x] of the cells `box` and PAD more on each side, nothing past the map's edge: land art, walkable, wall
    cells, lava: painted, and on screen from somewhere walkable."""
    x0, y0, x1, y1 = box
    rows, cols = cells.land.shape
    walk = np.block([[cells.walkable(x, y) for x in range(cols)] for y in range(rows)])
    painted = np.zeros((rows, cols), bool)
    painted[tuple(floor.lava_cells().T[::-1])] = True
    painted &= on_screen(walk.reshape(rows, 5, cols, 5).any((1, 3)))

    def crop(a, step):
        part = np.pad(a, PAD * step)[y0 * step:(y1 + 2 * PAD) * step, x0 * step:(x1 + 2 * PAD) * step]
        return part.repeat(N // step, 0).repeat(N // step, 1)

    return {"land": crop(floor.land(N), N), "walk": crop(walk, 5), "wall": crop(cells.wall, 1), "lava": crop(painted, 1)}


def on_screen(walk: np.ndarray) -> np.ndarray:
    """The cells a player on `walk` can have on screen: the camera looks along -x -z, so a screen is a diamond on the grid."""
    n = math.ceil(SCREEN * math.sqrt(2))
    z, x = np.mgrid[-n:n + 1, -n:n + 1]
    return nd.binary_dilation(walk, np.maximum(abs(x - z), abs(x + z)) <= SCREEN * math.sqrt(2))


def thinning(full: dict, room: int) -> float:
    """k >= 1 that brings `full` pieces, soft / k^2 + splash / k, down to `room`."""
    if full["soft"] + full["splash"] <= room:
        return 1.
    if room < 1:
        raise SystemExit("native_lava: the map is over its budget before any effect")
    return float((full["splash"] + math.sqrt(full["splash"] ** 2 + 4 * room * full["soft"])) / (2 * room))


def distance(land: np.ndarray) -> np.ndarray:
    """Signed distance in units to the land's edge, positive over lava."""
    return (nd.distance_transform_edt(~land) - nd.distance_transform_edt(land)) * C


def smooth(land: np.ndarray) -> np.ndarray:
    """The land without the art's crumbs and hair cracks: what a 3D bank can follow."""
    soft = nd.gaussian_filter(land.astype(float), 1.5 / C) > .5
    for flip in (False, True):
        lab, n = nd.label(soft ^ flip)
        small = np.flatnonzero(np.bincount(lab.ravel(), minlength=n + 1) * C * C < 60)
        soft ^= np.isin(lab, small[small > 0])
    return soft


def lava_level(surface: Path) -> float:
    """y of the lava sheets of native_lava.py's fragment."""
    from assetkit.view import gr2
    frag = json.loads((surface / "frag.json").read_text("utf-8"))
    for e in frag["add"]:
        c = {x["type"]: x for x in e["components"]}
        path = c.get("ModelDefinitionComponent", {}).get("filename", "")
        if "/lava_" in path:
            ms = gr2.load_meshes((surface / "data" / lod0(path)).read_bytes())
            ms = ms[0] if isinstance(ms, tuple) else ms
            return round(float(ms[0].pos[:, 1].mean() + c["TransformDefinitionComponent"]["position"]["y"]), 3)
    raise SystemExit(f"native_lava: no lava surface in {surface}")


def take(grid: np.ndarray, p: np.ndarray, away):
    """Grid values at x z points, `away` outside."""
    i = np.floor(p / C).astype(int)
    ok = (i >= 0).all(-1) & (i[..., 1] < grid.shape[0]) & (i[..., 0] < grid.shape[1])
    return np.where(ok, grid[i[..., 1].clip(0, grid.shape[0] - 1), i[..., 0].clip(0, grid.shape[1] - 1)], away)


def entity(name: str, ident: int, comp: dict, pos, quat=(0., 0., 0., 1.), scale: float = 1.) -> dict:
    def r(v):
        return round(float(v), 4)

    return {"type": "Entity", "name": name, "id": ident, "components": [
        {"type": "TransformDefinitionComponent", "name": name + "_t", "position": dict(zip("xyz", map(r, pos))),
         "orientation": dict(zip("xyzw", (round(float(q), 6) for q in quat))),
         "scale": dict.fromkeys("xyz", r(scale)), "inheritOnlyPosition": False}, {**comp, "name": name + "_c"}]}


def scatter(rng, spots: np.ndarray, count: float, gap: float) -> list:
    """Up to `count` of the x z `spots`, `gap` apart."""
    out, order, near = [], list(range(len(spots))), {}
    rng.shuffle(order)
    for i in order:
        if len(out) >= int(count):
            break
        x, z = map(float, spots[i])
        a, b = int(x // gap), int(z // gap)
        if all(math.dist((x, z), o) >= gap for u in (a - 1, a, a + 1) for v in (b - 1, b, b + 1) for o in near.get((u, v), ())):
            out.append((x, z))
            near.setdefault((a, b), []).append((x, z))
    return out


def idle_lights(cells: Cells, preset: dict) -> list:
    """Names of the preset's point lights that reach no land or wall cell: they only tinted the painted lava. Only entities that
    are nothing but a light count; REACH_CELLS more than the light's radius away is out of reach."""
    rows, cols = cells.land.shape
    away = nd.distance_transform_edt(~np.pad(cells.land | cells.wall, 1))
    out = []
    for e in preset["entities"]:
        c = {x["type"]: x for x in e["components"]}
        if set(c) == {"TransformDefinitionComponent", "PointLightDefinitionComponent"}:
            p = c["TransformDefinitionComponent"]["position"]
            x, z = (min(max(int(p[a] // 10), -1), n) + 1 for a, n in (("x", cols), ("z", rows)))
            if away[z, x] > c["PointLightDefinitionComponent"]["radius"] / 10 + REACH_CELLS:
                out.append(e["name"])
    return out


def dress(name: str, cells, budget: int, out: Path, surface: Path, mod: Path, export: Path, tiles: Path) -> dict:
    floor, tiles_of = Floor(name, mod, export), Cells(name, tiles)
    rows, cols = tiles_of.land.shape
    box = cells or (0, 0, cols, rows)
    if not (0 <= box[0] < box[2] <= cols and 0 <= box[1] < box[3] <= rows):
        raise SystemExit(f"native_lava: {name} has cells 0,0,{cols},{rows}")
    lo, hi = (np.array(box[:2]) - PAD - 1) * 10, (np.array(box[2:]) + PAD + 1) * 10
    floor.chunks = [c for c in floor.chunks if (c["pos"].min((0, 1)) < hi).all() and (c["pos"].max((0, 1)) > lo).all()]
    floor.trim()        # the outline surface leaves: without the lava painted on the shore's art
    g = ground(tiles_of, floor, box)
    lights = idle_lights(tiles_of, floor.preset)
    inside = np.zeros_like(g["land"])
    inside[PAD * N:-PAD * N, PAD * N:-PAD * N] = True
    land = smooth(g["land"])
    level = lava_level(surface)
    d = distance(land)
    origin, add, groups = (np.array(box[:2]) - PAD) * 10., [], {}

    def put(group, comp, p, y, **kw):
        n = "lavadress_%s_%03d" % (group, len(groups.setdefault(group, [])))
        groups[group].append(n)
        add.append(entity(n, ID + len(add), comp, (p[0] + origin[0], y, p[1] + origin[1]), **kw))

    rng = random.Random(name)
    pool, n = nd.label(~g["land"])
    big = np.bincount(pool.ravel(), minlength=n + 1) * C * C >= POND
    open_lava = big[pool] & g["lava"] & ~land & ~g["land"] & ~g["walk"] & ~g["wall"] & inside
    area = open_lava.sum() * C * C
    surf = json.loads((surface / "frag.json").read_text("utf-8"))
    frag = {"map": name, "add": add, "replace_model": {}, "remove": lights, "models": {}}

    def final():     # as native_lava_overlay.py merge writes it
        return merge_preset(copy.deepcopy(floor.preset), [surf, frag])

    def spots(lo, hi):
        return (np.argwhere(open_lava & (d > lo) & (d < hi))[::7, ::-1] + .5) * C

    def vfx(n):
        return {"type": "VfxDefinitionComponent", "name": "", "filename": FX % n, "hardKillOnDestroy": False}

    k = thinning({"soft": area / GLOW + area / POINT + area / SPOT, "splash": area / SPLASH}, budget - len(final()["entities"]))
    soft = k * k
    dots = max(area / GLOW / soft, area / SPLASH / k)
    dots = scatter(rng, spots(2, 1e9), round(dots), 11 * math.sqrt(area / GLOW / dots))
    for p in dots[:round(area / GLOW / soft)]:
        put("fx", vfx("lavaglow_30x30"), p, level)
    for p in dots[:round(area / SPLASH / k)]:
        a = rng.uniform(0, 2 * math.pi)
        q = np.array(p) + 4.6 * np.array([math.cos(a), math.sin(a)])
        put("fx", vfx("lavasplash"), q if take(open_lava, q, False) else p, level)
    glow = {"color": {"x": 1.0, "y": 0.1294118, "z": 0.0}, "lightMask": 1, "isLocalLight": False, "diffuseContribution": 1.0,
            "specularContribution": 1.0}        # stock's lava fill lights
    spot = {"type": "SpotLightDefinitionComponent", "name": "", "power": 50000.0, "angle": 120.0, "distance": 45.0,
            "attenuation": 4.0, "shadowCaster": False, **glow}
    point = {"type": "PointLightDefinitionComponent", "name": "", "power": 5000.0, "radius": 35.0, "attenuation": 2.0, **glow}
    gz, gx = np.gradient(nd.gaussian_filter(d, 2 / C))
    front = spots(4, 8)
    front = front[take(gx + gz, front, 0.) > .5 * C]     # lava before a shore whose face the camera sees
    for p in scatter(rng, front, round(area / POINT / soft), 14 * k):
        put("lights", point, p, level + 9)
    for p in scatter(rng, spots(4, 20), round(area / SPOT / soft), 30 * k):   # stock: under the lava, turned up at the bank
        i = tuple(int(c / C) for c in p[::-1])
        gz, gx = (d[min(i[0] + 4, d.shape[0] - 1), i[1]] - d[i[0] - 4, i[1]], d[i[0], min(i[1] + 4, d.shape[1] - 1)] - d[i[0], i[1] - 4])
        yaw, pitch = math.atan2(-gx, -gz), -math.pi / 6
        put("lights", spot, p, -15, quat=(math.sin(pitch / 2) * math.cos(yaw / 2), math.cos(pitch / 2) * math.sin(yaw / 2),
                                         -math.sin(pitch / 2) * math.sin(yaw / 2), math.cos(pitch / 2) * math.cos(yaw / 2)))
    files = sorted({c["filename"] for e in add for c in e["components"] if "filename" in c})
    frag["deps"] = {"models": [], "textures": [], "particles": files}
    done = final()
    size = len(json.dumps(done, separators=(",", ":")).encode())
    if len(done["entities"]) > budget or size > BYTES:
        raise SystemExit(f"native_lava: {name} would have {len(done['entities'])} entities / {size} bytes against {budget} / {BYTES}")
    out.mkdir(parents=True, exist_ok=True)
    for file, data in (("frag.json", frag), ("groups.json", groups)):
        (out / file).write_text(json.dumps(data, indent=1) + "\n", encoding="utf-8", newline="\n")
    return {"entities": len(done["entities"]), "bytes": size, "thinned": round(k, 2), "pieces": len(add), "lights_removed": len(lights), **{k: len(v) for k, v in groups.items()}, "lava_u2": round(area),
            "lava_y": level}


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--map", required=True)
    ap.add_argument("--cells", type=lambda s: tuple(map(int, s.split(","))), help="x0,y0,x1,y1; default: the whole map")
    ap.add_argument("--budget", type=int, default=6000, help="most entities in the finished preset")
    ap.add_argument("--out", required=True, type=Path)
    ap.add_argument("--surface", required=True, type=Path, help="native_lava.py's fragment, for the height of its lava and the budget")
    ap.add_argument("--mod", required=True, type=Path, help="an installed mod's data folder, only read")
    ap.add_argument("--export", required=True, type=Path, help="the map's 1x floor atlas folder, as native_lava.py takes it")
    ap.add_argument("--tiles", required=True, type=Path, help="data/global/tiles of a D2R extract")
    a = ap.parse_args()
    print(dress(a.map, a.cells, a.budget, a.out, a.surface, a.mod, a.export, a.tiles))
