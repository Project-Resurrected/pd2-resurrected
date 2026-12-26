"""Swap a 2.5D map's painted lava floor for D2R's animated LavaMaterial surface: a fragment for native_lava_overlay.py.

    py -3 tools/native_lava.py probe|surface --map lava1 --mod MOD_DATA --export ATLAS_EXPORT_DIR --out DIR

MOD_DATA is an installed mod's data folder, ATLAS_EXPORT_DIR the map's 1x floor atlas (<map>_floor_atlas.json/.png);
both are only read. Stock files come from the game's CASC (toolkit assetkit config).
"""
import argparse
import copy
import json
import re
import shutil
import sys
import zlib
from pathlib import Path

import numpy as np
from scipy import ndimage as nd

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import pd2_25d_stage as st  # noqa: E402
import pd2_table  # noqa: E402

sys.path.insert(0, str(pd2_table.toolkit(Path(__file__).resolve().parent.parent)))
from assetkit.formats import d2r_model as dm, d2r_texture as dt  # noqa: E402

STYLE = 20          # Act4/Lava/Floor.dt1's animated lava: floor key (0, 20, n)
CELL = 10           # world units per DS1 cell
ROOM = 250          # stock lava surface: one 250-unit mesh, UV 0..1
STOCK = "data/hd/env/model/act4/lava/act4_lava_river_flow/lava_lavansew.model"
STOCK_PRESET = "hd/env/preset/act4/lava/lavansew.json"
SPAN = 256          # cells one flow map covers: a cell is 1/256 of its UV, exact in a half float
T = 4               # flow texels per cell; `flow` and FLOW_REACH count in them
BLOCK = 64          # cells one surface mesh covers
FLOW_REACH = 10.0   # texels (25 units) over which the bank current fades into the open lake's drift
FMT_BC1_LIN = 57    # DXGI BC1_UNORM: stock flow maps
FINE = 32           # texels per cell of the painted lava's outline (0.31 units, 6 pixels at 1080p)
STOCK_TERRAIN = "data/hd/env/preset/act4/lava/lavaNSEW/terrain.model"
STOCK_ROCK = "data/hd/env/model/global/prop/act4/lava/act4_lava_lava_kits/lava01_dim.model"     # rock with heat in its cracks
ROCK = "lava01_dim_02"      # the one of its materials that is rock all over
REPEAT = 18.0       # units one rock texture covers, as on the kit's own meshes
BANK_BLOCK = 32     # cells one bank mesh covers
BANK_WIDTH = 0.6    # units a bank leans out over the lava at most
BANK_SHARE = 0.11   # of the local channel width that a bank may hide from the camera
AWAY, TAPER = 14, 8     # outline texels: a shore turned away for 4 units ends the bank, which gets low over 2.5 units before it
VIEW = 1 / np.tan(np.radians(30))       # a point d under the floor is seen where the floor d * VIEW nearer to the camera is
PIXELS = 1080 / 53.03                   # per unit across the view, at 1080p
BUILT = range(35, 40)       # floor styles of Floornew.dt1 and Bridge.dt1: the platforms and bridges
RIM = 14            # classic pixels from the lava within which lava painted on the land art is cut off (it is 6 to 7 wide)
BANK_BLOCK = 32     # cells one bank mesh covers
REPEAT = 14         # shoreline texels (17.5 units) one rock texture covers; the edge kit's median is 18
TILE_W, TILE_H = 160, 80
_y, _x = np.mgrid[0:TILE_H, 0:TILE_W] + 0.5
DIAMOND = abs(_x - TILE_W / 2) / (TILE_W / 2) + abs(_y - TILE_H / 2) / (TILE_H / 2) <= 1
PRIVATE = "data/hd/env/%s/pd2r_lava/%s/%s"


def lod0(path: str) -> str:
    return path[len("data/"):-len(".model")] + "_lod0.model"


def tree_of(data: bytes):
    g = dm.Gr2File.read(data)
    return g, dm.parse_tree(g)


def ints(items) -> np.ndarray:
    return np.array([i["Int16"] if isinstance(i, dm.Obj) else i for i in items])


def geometry(mesh):
    """(vertex objects, world x/z, uv, triangles) of a mesh."""
    v = mesh["PrimaryVertexData"]["Vertices"].obj
    pos = np.array([p["Position"][:3:2] for p in v]) * mesh["ExtendedData"].obj["VertexScale"] / 32767
    uv = np.array([ints(p["TextureCoordinates0"]) for p in v]).astype("u2").view("f2").astype(float)
    return v, pos, uv, ints(mesh["PrimaryTopology"]["Indices16"]).reshape(-1, 3) & 0xFFFF


def lava_tris(uv, tris, rects) -> np.ndarray:
    """Per triangle: its UV centre (1x atlas pixels) is in one of the lava tiles' rects."""
    c = uv[tris].mean(1)
    return np.any([(c[:, 0] > x0) & (c[:, 0] < x1) & (c[:, 1] > y0) & (c[:, 1] < y1) for x0, y0, x1, y1 in rects] or
                  [np.zeros(len(tris), bool)], axis=0)


def cut(mesh, drop) -> None:
    """Drop triangles and the vertices only they used; every other vertex keeps its bytes and order."""
    v, _, _, tris = geometry(mesh)
    dead = np.zeros(len(v), bool)
    dead[tris[drop]] = True
    dead[tris[~drop]] = False
    at = np.cumsum(~dead) - 1
    mesh["PrimaryVertexData"]["Vertices"].obj[:] = [p for p, d in zip(v, dead) if not d]
    topo = mesh["PrimaryTopology"]
    index = topo["Indices16"][: 3 * int((~drop).sum())]
    for o, i in zip(index, at[tris[~drop]].ravel()):
        o["Int16"] = int(i)
    topo["Indices16"] = index
    assert len(topo["Groups"]) == 1
    topo["Groups"][0]["TriCount"] = len(index) // 3


class Floor:
    """The map's floor chunks: which quads are lava, and where."""

    def __init__(self, name: str, mod: Path, export: Path):
        self.name, self.mod = name, mod
        table = json.loads((export / f"{name}_floor_atlas.json").read_text("utf-8"))
        self.png = export / f"{name}_floor_atlas.png"
        places = {eval_key(k): t["atlas_xy"] for k, t in table["tiles"].items()}
        rects = {eval_key(k): t["sprite_rect"] for k, t in table["tiles"].items()}
        self.width, self.height = table["size"]
        self.preset = json.loads((mod / f"hd/env/preset/pd2r25d/{name}.json").read_text("utf-8"))
        self.chunks = []
        for e in self.preset["entities"]:
            t, m = (e["components"] + [{}, {}])[:2]
            if not e["name"].startswith("mxc_") or "/rock_" not in m.get("filename", ""):
                continue   # the maps' lights and fog sheets carry the same name
            path = m["filename"]
            g, tree = tree_of((mod / lod0(path)).read_bytes())
            assert len(tree["Meshes"]) == 1, path
            alb = next(x["FromFileName"] for x in tree["Textures"] if x["FromFileName"].endswith("_alb.texture"))
            with open(mod / alb[len("data/"):], "rb") as f:
                w, h = np.frombuffer(f.read(16), "<u4")[2:]
            band = int(h) * self.width // int(w)     # 1x rows of this chunk's atlas texture
            i = int(re.search(r"_floor(\d*)_alb", alb)[1] or 0)
            y0 = st.floor_bands(places, rects, self.height, band, st.ATLAS_PAD)[0][i] if band < self.height else 0
            _, pos, uv, tris = geometry(tree["Meshes"][0])
            uv = uv * [self.width, band] + [0, y0]
            box = {k: (*places[k], places[k][0] + rects[k][2] - rects[k][0], places[k][1] + rects[k][3] - rects[k][1]) for k in places}
            lava = lava_tris(uv, tris, [b for k, b in box.items() if k[1] == STYLE])
            keys, middle = list(box), uv[tris].mean(1)[:, None]
            b = np.array(list(box.values())) + (-2, -2, 2, 2)       # a clipped floor reaches past its picture
            in_box = ((middle > b[:, :2]) & (middle < b[:, 2:])).all(2)
            key = np.where(in_box.any(1), len(keys) - 1 - in_box[:, ::-1].argmax(1), -1)
            assert all(abs(area(t)) < 1 for t in uv[tris][key < 0]), f"{path}: a floor triangle has no tile"
            p = t["position"]
            self.chunks.append(dict(entity=e["name"], path=path, gr2=g, tree=tree, lava=lava, uv=uv[tris], key=key, y0=y0, band=band,
                                    pos=pos[tris] + [p["x"], p["z"]], origin=np.array([p["x"], p["z"]])))
        self.keys, self.places, self.rects, self.cut, self.paint = keys, places, rects, {}, {}
        from PIL import Image
        art = np.asarray(Image.open(self.png).convert("RGBA")).astype(int)
        self.tiles = {}
        for i, k in enumerate(keys):
            (ax, ay), (x0, y0, x1, y1) = places[k], rects[k]
            t = self.tiles[i] = np.zeros((TILE_H, TILE_W, 4), int)
            t[y0:y1, x0:x1] = art[ay:ay + y1 - y0, ax:ax + x1 - x0]
        ground = {}         # cell -> numbers of its land tiles' keys; a cell can hold two layers of land
        for c in self.chunks:
            c["cell"] = np.floor(c["pos"].mean(1) / CELL).astype(int)
            for p, k, t in zip(c["cell"].tolist(), c["key"].tolist(), c["pos"]):
                if k >= 0 and keys[k][1] != STYLE and abs(area(t)) > 0.05:
                    ground.setdefault(tuple(p), set()).add(k)
        self.ground = {p: tuple(sorted(k)) for p, k in ground.items()}

    def lava_cells(self) -> np.ndarray:
        """(n, 2) cells of the lava quads, two triangles each."""
        c = np.concatenate([np.floor(q["pos"][q["lava"]].mean(1) / CELL).astype(int) for q in self.chunks])
        cells, n = np.unique(c, axis=0, return_counts=True)
        if not len(cells):
            raise SystemExit(f"native_lava: {self.name} has no painted lava (is an overlay laid over {self.mod}?)")
        assert (n == 2).all(), "a lava cell is not one quad"
        return cells

    def land(self, T: int = T, styles=None) -> np.ndarray:
        """(SPAN * T, SPAN * T) bool, z by x, T texels a cell: the art's alpha of the land (of these styles), as trimmed so far."""
        out, solid = np.zeros((SPAN * T, SPAN * T), bool), {i: DIAMOND & (t[..., 3] >= 128) for i, t in self.tiles.items()}
        at = tile_pixels(T)
        for (x, y), keys in self.ground.items():
            for k in keys:
                if not styles or self.keys[k][1] in styles:
                    m = solid[k] & ~self.cut[x, y, k] if (x, y, k) in self.cut else solid[k]
                    out[y * T:(y + 1) * T, x * T:(x + 1) * T] |= m[at]
        return out

    def painted(self, T: int, cells: np.ndarray) -> np.ndarray:
        """Like land: where the player saw painted lava before, the underlay past the art and the rim painted on it."""
        out, foot, solid = ~self.land(T), np.zeros((SPAN, SPAN), bool), {}
        for i, t in self.tiles.items():
            solid[i] = DIAMOND & (t[..., 3] >= 128)
        at = tile_pixels(T)
        for x, y in {k[:2] for k in self.cut}:
            art = np.logical_or.reduce([solid[k] & ~self.paint.get((x, y, k), np.bool_(0)) for k in self.ground[x, y]])
            out[y * T:(y + 1) * T, x * T:(x + 1) * T] = ~art[at]
        foot[cells[:, 1], cells[:, 0]] = True
        return out & foot.repeat(T, 0).repeat(T, 1)

    def trim(self) -> dict:
        """Cut the lava painted on the shore's art out of the land triangles. -> {(cell x, y, key's number): pixels cut}"""
        tiles = {i: (DIAMOND & (t[..., 3] < 128), painted_lava(t), (t[..., 0] >= 85) & (t[..., 0] - t[..., 2] >= 50))
                 for i, t in self.tiles.items()}
        ground = self.ground
        stack = {k: (np.logical_and.reduce([tiles[i][0] for i in k]), np.logical_or.reduce([tiles[i][1] for i in k]))
                 for k in set(ground.values())}
        shapes, done = {}, {}
        for c in self.chunks:
            c["cut"], c["new"] = np.zeros(len(c["lava"]), bool), []
            for *cell, key in sorted({(*p, k) for p, k in zip(c["cell"][~c["lava"]].tolist(), c["key"][~c["lava"]].tolist())}):
                here = ground.get(tuple(cell), ())
                if key not in here or not stack[here][1].any():
                    continue
                around = tuple(ground.get((cell[0] + dx, cell[1] + dy)) for dx in (-1, 0, 1) for dy in (-1, 0, 1))
                if (around, key) not in shapes:
                    rim = shore_rim([stack.get(k) for k in around])
                    opaque, paint = DIAMOND & ~tiles[key][0], rim
                    rim = rim | nd.binary_dilation(rim, iterations=2) & opaque & tiles[key][2]     # its upscaled fringe, where it glows
                    lab, _ = nd.label(opaque & ~rim)        # crumbs of a few pixels in the lava go with it
                    crumb = np.isin(lab, np.flatnonzero(np.bincount(lab.ravel()) < 20)) & nd.binary_dilation(rim, iterations=2)
                    rim = rim | crumb
                    # the empty side goes too, or easing the outline would leave specks of the rim there
                    drop = np.pad(rim, 2) | nd.binary_dilation(np.pad(rim, 2), iterations=4) & ~np.pad(opaque, 2)
                    # half a pixel deeper than the paint, but not into dark rock: the upscaled texture blends it that far
                    two = np.ones((2, 2), bool)
                    dark = np.pad(opaque & (self.tiles[key][..., 0] < 60), 2)
                    keep = ~nd.binary_dilation(np.kron(drop, two)) | np.kron(dark & ~drop, two)
                    tris = outline_tris(keep, np.kron(np.pad(opaque & ~rim, 2), two), 1.5) / 2 - 2 if (rim & opaque).any() else None
                    shapes[around, key] = (opaque & ~inside(tris) if tris is not None else None, paint, tris)
                rim, paint, tris = shapes[around, key]
                if tris is None:
                    continue
                mine = ~c["lava"] & (c["cell"] == cell).all(1) & (c["key"] == key)
                shift = np.array(self.places[self.keys[key]]) - self.rects[self.keys[key]][:2]
                old = c["uv"][mine] - shift                 # tile pixels
                whole = hull(old.reshape(-1, 2))
                whole = whole.mean(0) + (whole - whole.mean(0)) * 1.004     # laps 0.02 units over its neighbours: no hairline
                solid = max(range(len(old)), key=lambda i: abs(area(old[i])))
                to_pos = np.linalg.solve(np.c_[old[solid], np.ones(3)], c["pos"][mine][solid])
                for t in tris:
                    poly = clip(t, whole)
                    c["new"] += [(np.c_[f, np.ones(3)] @ to_pos, f + shift, key) for f in
                                 (np.array([poly[0], poly[i], poly[i + 1]]) for i in range(1, len(poly) - 1)) if abs(area(f)) > 0.02]
                c["cut"] |= mine
                done[*cell, key], self.paint[*cell, key] = rim, paint
            if c["new"]:
                pos, uv, key = (np.array(v) for v in zip(*c["new"]))
                n = len(key)
                c["pos"], c["uv"] = np.concatenate([c["pos"][~c["cut"]], pos]), np.concatenate([c["uv"][~c["cut"]], uv])
                c["key"] = np.r_[c["key"][~c["cut"]], key]
            else:
                n = 0
                c["pos"], c["uv"], c["key"] = (c[k][~c["cut"]] for k in ("pos", "uv", "key"))
            c["drop"] = c["lava"] | c["cut"]
            c["lava"] = np.r_[c["lava"][~c["cut"]], np.zeros(n, bool)]
        self.cut = done
        return done


def tile_pixels(T: int) -> tuple:
    """(rows, columns) of the tile pixels under T x T points of a cell, z by x."""
    s = (np.arange(T) + 0.5) / T
    x, z = np.meshgrid(s, s)
    return ((x + z) * TILE_H / 2).astype(int), ((1 + x - z) * TILE_W / 2).astype(int)


def inside(tris: np.ndarray) -> np.ndarray:
    """Tile pixels whose centre lies in one of the triangles."""
    out = np.zeros((TILE_H, TILE_W), bool)
    for t in tris:
        (x0, y0), (x1, y1) = np.floor(t.min(0)).astype(int).clip(0), np.ceil(t.max(0)).astype(int).clip(0)
        at = np.s_[y0:y1, x0:x1]
        out[at] |= np.logical_and.reduce([area((t[i - 1], t[i], (_x[at], _y[at]))) >= -1e-6 for i in range(3)])
    return out


def painted_lava(t: np.ndarray) -> np.ndarray:
    """Lava-coloured pixels: bright orange to yellow, and the dimmer orange within two pixels of it. Red-lit rock is not."""
    r, g, b, a = np.moveaxis(t, -1, 0)
    bright = (a >= 128) & (r >= 130) & (g >= 0.3 * r) & (r - b >= 80)
    dim = (a >= 128) & (r >= 85) & (g >= 0.28 * r) & (r - b >= 50)
    return bright | dim & nd.binary_dilation(bright, np.ones((3, 3)), 2)


def shore_rim(around: list) -> np.ndarray:
    """Painted lava of the middle one of 3 x 3 cells ((-1, -1), (-1, 0), ... in x, y) that touches open lava, up to RIM pixels in.
    A cell is (its diamond's pixels without art, its lava-coloured pixels), or None without land."""
    m = RIM + 2
    gap, hot = (np.zeros((TILE_H + 2 * m, TILE_W + 2 * m), bool) for _ in "gh")
    for i, cell in enumerate(around):
        dx, dy = i // 3 - 1, i % 3 - 1
        x, y = m + (dx - dy) * TILE_W // 2, m + (dx + dy) * TILE_H // 2
        x0, y0, x1, y1 = max(x, 0), max(y, 0), min(x + TILE_W, gap.shape[1]), min(y + TILE_H, gap.shape[0])
        if x0 < x1 and y0 < y1:
            at, part = np.s_[y0:y1, x0:x1], np.s_[y0 - y:y1 - y, x0 - x:x1 - x]
            gap[at] |= (DIAMOND if cell is None else cell[0])[part]
            if cell is not None:
                hot[at] |= cell[1][part]
    if not gap.any():
        return np.zeros((TILE_H, TILE_W), bool)
    lab, _ = nd.label(hot, np.ones((3, 3)))
    size = np.bincount(lab.ravel())
    touch = np.unique(lab[nd.binary_dilation(gap, np.ones((3, 3))) & hot])
    rim = np.isin(lab, [i for i in touch if i and size[i] >= 5]) & (nd.distance_transform_edt(~gap) <= RIM)
    return rim[m:-m, m:-m] & DIAMOND


def area(t) -> float:
    return ((t[1][0] - t[0][0]) * (t[2][1] - t[0][1]) - (t[1][1] - t[0][1]) * (t[2][0] - t[0][0])) / 2


def hull(points: np.ndarray) -> np.ndarray:
    """Corners of a convex polygon given in any order, by angle (area > 0)."""
    p = np.unique(np.round(points, 3), axis=0)
    d = p - p.mean(0)
    return p[np.argsort(np.arctan2(d[:, 1], d[:, 0]))]


def clip(poly, convex) -> list:
    """`poly` cut to the inside of a convex polygon of positive area."""
    for i in range(len(convex)):
        a, b = convex[i - 1], convex[i]
        side = [area((a, b, p)) for p in poly]
        out = []
        for j, p in enumerate(poly):
            q, s, t = poly[j - 1], side[j - 1], side[j]
            if (s >= 0) != (t >= 0):
                out.append(q + (p - q) * (s / (s - t)))
            if t >= 0:
                out.append(p)
        poly = out
        if not poly:
            break
    return poly


def loop_of(mask: np.ndarray) -> np.ndarray:
    """The border of one 4-connected region without holes, as pixel corners (x, y), area > 0."""
    m = np.pad(mask, 1)
    after = {}
    for a, b, way in (((0, 0), (1, 0), (-1, 0)), ((1, 0), (1, 1), (0, 1)), ((1, 1), (0, 1), (1, 0)), ((0, 1), (0, 0), (0, -1))):
        y, x = np.nonzero(m & ~np.roll(m, (-way[0], -way[1]), (0, 1)))
        for p, q in zip(zip((x + a[0]).tolist(), (y + a[1]).tolist()), zip((x + b[0]).tolist(), (y + b[1]).tolist())):
            after.setdefault(p, []).append(q)
    at = start = min(after)
    way, out = None, []
    while True:
        out.append(at)
        ways = after[at]
        # where two pixels only touch at a corner, turn to the pixel we came along
        b = ways[0] if len(ways) == 1 or way is None else next(w for w in ways if (w[0] - at[0], w[1] - at[1]) == (-way[1], way[0]))
        way, at = (b[0] - at[0], b[1] - at[1]), b
        if at == start:
            return np.array(out, float) - 1


def simple(p: np.ndarray, off: float, first: int = 0) -> list:
    """Douglas-Peucker on an open line: numbers of the points kept, from `first` on, without the last one."""
    if len(p) > 2:
        v = p[-1] - p[0]
        d = abs(v[0] * (p[:, 1] - p[0, 1]) - v[1] * (p[:, 0] - p[0, 0])) / max(np.hypot(*v), 1e-9) if v.any() else np.hypot(*(p - p[0]).T)
        i = int(d.argmax())
        if d[i] > off:
            return simple(p[:i + 1], off, first) + simple(p[i:], off, first + i)
    return [first]


def ears(p: list) -> list:
    """Triangles of a simple polygon of positive area."""
    p, out = list(p), []
    while len(p) > 3:
        for i in range(len(p)):
            a, b, c = p[i - 1], p[i], p[(i + 1) % len(p)]
            t = area((a, b, c))
            if t > 1e-9 and not any(area((a, b, q)) >= 0 and area((b, c, q)) >= 0 and area((c, a, q)) >= 0
                                    for q in p if not any(q is k for k in (a, b, c)) and not any((q == k).all() for k in (a, b, c))):
                out.append((a, b, c))
                break
            if abs(t) <= 1e-9:
                break
        else:
            raise ValueError("not a simple polygon")
        del p[i]
    return out + [tuple(p)] if len(p) == 3 and area(p) > 1e-9 else out


def outline_tris(keep: np.ndarray, art: np.ndarray, ease: float = 0.75) -> np.ndarray:
    """(n, 3, 2) triangles over the regions of `keep` that hold a pixel of `art`, their outlines eased by at most `ease` pixels."""
    out, cuts = [], []
    lab, n = nd.label(keep)
    todo = [lab == i for i in range(1, n + 1)]
    while todo:
        m = todo.pop()
        if not (m & art).any():
            continue
        holes = nd.binary_fill_holes(m) & ~m
        if holes.any():             # cut the region in two through its first hole
            x = int(np.argwhere(holes)[:, 1].mean())
            cuts.append(x + 1)
            for half in (np.arange(m.shape[1]) <= x, np.arange(m.shape[1]) > x):
                lab, n = nd.label(m & half)
                todo += [lab == i for i in range(1, n + 1)]
            continue
        p = loop_of(m)
        # the ends of a cut stay, or easing would open a crack between the two parts
        x = p[:, 0]
        ends = np.isin(x, cuts) & ((np.roll(x, 1) != x) | (np.roll(x, -1) != x))
        stops = np.unique(np.r_[0, np.hypot(*(p - p[0]).T).argmax(), np.flatnonzero(ends), len(p)])
        ring = np.r_[p, p[:1]]
        for off in (ease, ease / 2, 0):
            q = ring[[i for a, b in zip(stops[:-1], stops[1:]) for i in simple(ring[a:b + 1], off, a)]]
            try:
                t = ears(q)
            except ValueError:
                continue
            if abs(sum(map(area, t)) - m.sum()) < ease * len(p):
                break
        else:
            raise ValueError("an outline has no triangles")
        out += t
    return np.array(out).reshape(-1, 3, 2)


def eval_key(k: str) -> tuple:
    return tuple(int(n) for n in re.findall(r"-?\d+", k))


def stock():
    from assetkit.view import casc
    root = casc.from_site()

    def read(path: str) -> bytes:
        f = root.find(path)
        if f is None:
            raise SystemExit(f"native_lava: not in the game: {path}")
        return f.read_bytes()
    return read


def write(out: Path, path: str, data: bytes) -> None:
    f = out / "data" / (lod0(path) if path.endswith(".model") else path[len("data/"):])
    f.parent.mkdir(parents=True, exist_ok=True)
    f.write_bytes(data)


def land_only(floor: Floor, out: Path, frag: dict) -> int:
    """Floor chunks without their lava quads, and with the trimmed shore cells -> number of lava quads dropped."""
    quads = 0
    for c in floor.chunks:
        drop, new = c.get("drop", c["lava"]), c.get("new", [])
        quads += int(c["lava"].sum()) // 2
        if drop.all() and not new:
            frag["remove"].append(c["entity"])
        elif drop.any():
            mesh = c["tree"]["Meshes"][0]
            old, index = land_quads(mesh, ~drop), mesh["PrimaryTopology"]["Indices16"][0].td
            cut(mesh, drop)
            if new:
                add_tris(mesh, index, np.array([p for p, _, _ in new]) - c["origin"],
                         (np.array([u for _, u, _ in new]) - [0, c["y0"]]) / [floor.width, c["band"]])
            data = dm.Writer(c["gr2"]).build(c["tree"]).write()
            _, check = tree_of(data)
            assert land_quads(check["Meshes"][0])[:len(old)] == old, f"{c['path']}: a land quad changed"
            path = PRIVATE % ("model", floor.name, c["path"].rsplit("/", 1)[1])
            write(out, path, data)
            frag["replace_model"][c["path"]] = path
            frag["models"][path] = c["path"]
    return quads


def add_tris(mesh, index: dm.TypeDef, pos: np.ndarray, uv: np.ndarray) -> None:
    """Append flat triangles ((n, 3, 2) x z and uv) to a floor chunk; height, normal and tangent are its first vertex's."""
    v, topo = mesh["PrimaryVertexData"]["Vertices"].obj, mesh["PrimaryTopology"]
    xz = np.rint(pos.reshape(-1, 2) / mesh["ExtendedData"].obj["VertexScale"] * 32767).astype(int)
    half = uv.reshape(-1, 2).astype(np.float16).view("i2").astype(int)
    points, at = np.unique(np.c_[xz.clip(0, 32767), half], axis=0, return_inverse=True)
    one, n = v[0], len(v)
    assert n + len(points) < 65536
    v += [dm.Obj(one.td, {**one.f, "Position": [x, one["Position"][1], z, one["Position"][3]], "TextureCoordinates0": [a, b]})
          for x, z, a, b in points.tolist()]
    # tile pixels run x right, y down: a positive area there faces up in the world, as (x, z, y) corners
    a, b, c = (xz[k::3] for k in range(3))
    up = (b[:, 1] - a[:, 1]) * (c[:, 0] - a[:, 0]) - (b[:, 0] - a[:, 0]) * (c[:, 1] - a[:, 1])
    at = np.where((up > 0)[:, None], at.reshape(-1, 3), at.reshape(-1, 3)[:, ::-1])[up != 0]
    topo["Indices16"] = topo["Indices16"] + [dm.Obj(index, {"Int16": i}) for i in (at.ravel() + n).astype(np.uint16).view("i2").tolist()]
    topo["Groups"][0]["TriCount"] = len(topo["Indices16"]) // 3


def land_quads(mesh, keep=slice(None)) -> list:
    v, _, _, tris = geometry(mesh)
    raw = [json.dumps({k: ints(x).tolist() for k, x in p.f.items()}) for p in v]
    return [[raw[i] for i in t] for t in tris[keep]]


def solve(b: np.ndarray, open_: np.ndarray, x: np.ndarray) -> np.ndarray:
    """Conjugate gradients for psi - FLOW_REACH^2 * laplace(psi) = b on the open texels, psi = 0 on the others; the
    grid's own edge is free (no gradient across it)."""
    k = np.float32(FLOW_REACH ** 2)

    def a(p):
        out = p.copy()
        d = k * (p[1:] - p[:-1])
        out[1:] += d
        out[:-1] -= d
        d = k * (p[:, 1:] - p[:, :-1])
        out[:, 1:] += d
        out[:, :-1] -= d
        return out * open_
    x = x * open_
    r = b * open_ - a(x)
    p, rr = r.copy(), float((r * r).sum())
    stop = rr * 1e-10
    for _ in range(2000):
        if rr <= stop:
            break
        ap = a(p)
        step = rr / float((p * ap).sum())
        x += step * p
        r -= step * ap
        rr, was = float((r * r).sum()), rr
        p = r + rr / was * p
    return x


def flow(land: np.ndarray, speed: float = 0.95) -> np.ndarray:
    """(z, x, 2) velocity (vx, vz) of the lava, at most `speed` long. It is the curl of one stream function that is constant
    on land, so it has no divergence and runs along every bank. The current hugs the banks, turns round in a closed pool
    (still in its middle) and drifts in room-sized gyres on the open lake."""
    n, m = land.shape
    z, x = np.mgrid[0:n, 0:m].astype(np.float32) / (T * ROOM / CELL) * 2 * np.pi
    drift = 1 + 0.6 * np.sin(x + 0.7 * np.sin(z / 3)) * np.sin(z + 0.7 * np.sin(x / 3))
    psi = solve(drift.astype(np.float32), ~land, drift.astype(np.float32))
    dz, dx = np.gradient(psi)
    v = np.dstack([dz, -dx])
    v[land] = 0
    size = np.hypot(v[..., 0], v[..., 1])
    top = np.percentile(size[size > 0], 99)     # corners of the banks run faster still: held at `speed`
    return v * (speed / np.maximum(size, top))[..., None]


def flow_pixels(v: np.ndarray) -> np.ndarray:
    """RGB of a flow map. ps_lava_p reads f = 2 * rg - 1 and turns it by LavaFlowDirection (stock 1.57, a right angle): the
    layers move along world (x, z) = (-f.g, f.r). Blue is not read."""
    rgb = np.dstack([1 + v[..., 1], 1 - v[..., 0], np.ones(v.shape[:2])]) * 127.5
    return np.rint(rgb).astype(np.uint8)


def fill(mesh, pos: np.ndarray, uv: np.ndarray, tris: np.ndarray, normal=(0, 1, 0), tangent=(1, 0, 0, -1)) -> None:
    """Put a sheet of our own into a stock mesh: positions (x and z from 0 up), UVs, triangles, unit normals and tangents."""
    assert len(pos) < 65536 and pos[:, ::2].min() >= 0
    one, tri = mesh["PrimaryVertexData"]["Vertices"].obj[0], mesh["PrimaryTopology"]["Indices16"][0]
    # the vertex shaders scale a position by 2^(13 * w)
    w = int(np.ceil(np.log2(abs(pos).max()) / 13 * 32767))
    scale = float(np.float32(2 ** (13 * w / 32767)))
    raw = pos / scale * 32767
    # x and z rounded up: a block's far edge overlaps the next block by a hair and never leaves a gap
    raw = np.stack([np.ceil(raw[:, 0]), np.rint(raw[:, 1]), np.ceil(raw[:, 2])], 1).clip(-32767, 32767).astype(int).tolist()
    half = uv.astype(np.float16).view("i2").tolist()
    n, t = (np.rint(np.broadcast_to(v, (len(pos), len(np.atleast_2d(v)[0]))) * 127).astype(int).tolist() for v in (normal, tangent))
    mesh["PrimaryVertexData"]["Vertices"].obj[:] = [
        dm.Obj(one.td, {"Position": [*p, w], "Normal": [*a, 0], "Tangent": b, "TextureCoordinates0": c})
        for p, a, b, c in zip(raw, n, t, half)]
    topo = mesh["PrimaryTopology"]
    short = tris.astype(np.uint16).ravel().view("i2").tolist()
    topo["Indices16"] = [dm.Obj(tri.td, {"Int16": i}) for i in short] if isinstance(tri, dm.Obj) else short
    topo["Groups"] = topo["Groups"][:1]
    topo["Groups"][0]["MaterialIndex"], topo["Groups"][0]["TriFirst"], topo["Groups"][0]["TriCount"] = 0, 0, len(tris)
    ext = mesh["ExtendedData"].obj
    lo, hi = (np.float32(f(pos, 0)).tolist() for f in (np.min, np.max))
    ext["VertexScale"], ext["bbMin"], ext["bbMax"] = scale, lo, hi
    for plane in ext["ReflectivePlanes"][:1]:
        plane["Position"], plane["Size"] = [(a + b) / 2 for a, b in zip(lo, hi)], [hi[0] - lo[0], 0.0, hi[2] - lo[2]]
        plane["Position"], plane["Size"] = np.float32(plane["Position"]).tolist(), np.float32(plane["Size"]).tolist()
    del ext["ReflectivePlanes"][1:]
    bone = mesh["BoneBindings"][0]
    bone["OBBMin"], bone["OBBMax"] = list(lo), list(hi)


def quads(corners: np.ndarray) -> tuple:
    """(4, n, k) integer corners in the order (0, 0), (1, 0), (1, 1), (0, 1) -> (unique points, triangles facing up)."""
    points, at = np.unique(np.concatenate(corners), axis=0, return_inverse=True)
    a, b, c, d = at.reshape(4, -1)
    return points, np.stack([a, d, c, a, c, b], 1).reshape(-1, 3)


def rename(o, old: str, new: str, seen=None) -> int:
    """Set every string of a model tree that names the file `old` to `new` -> how many."""
    seen = set() if seen is None else seen
    if id(o) in seen or not isinstance(o, (dm.Obj, dm.Variant, list)):
        return 0
    seen.add(id(o))
    if isinstance(o, dm.Variant):
        return rename(o.obj, old, new, seen)
    items = list(o.f.items() if isinstance(o, dm.Obj) else enumerate(o))
    n = 0
    for k, v in items:
        if isinstance(v, str) and v.lower().endswith(old):
            o[k] = new
            n += 1
        else:
            n += rename(v, old, new, seen)
    return n


def save(out: Path, frag: dict, path: str, donor: str, gr2, tree) -> None:
    data = dm.Writer(gr2).build(tree).write()
    diff = dm.tree_equal(tree, tree_of(data)[1])
    assert diff is None, f"{path}: {diff}"
    write(out, path, data)
    frag["models"][path] = donor


def terrain(floor: Floor, land: np.ndarray, preset: dict, read, out: Path, frag: dict) -> np.ndarray:
    """D2R's flat ground at y 0 under the land only -> where, 2 * T texels a cell. Without a terrain of its own a preset gets one
    over everything, lava too. It ends up to one texel (1.25 units) inside the land's outline, where the bank's hidden strip
    takes over: no lava glints through hairlines between two tiles. Seen along the camera ray it lies 0.07 units from the art
    0.04 above it, so its edge never shows."""
    n = 2 * T
    solid = land.reshape(SPAN * n, FINE // n, SPAN * n, FINE // n).all((1, 3))
    # farther in, gaps of two shoreline texels are closed too; near the shore those can be notches of the lava
    inner = nd.binary_closing(land, np.ones((3, 3))).reshape(SPAN * T, FINE // T, SPAN * T, FINE // T).all((1, 3))
    solid |= nd.binary_erosion(inner, np.ones((3, 3))).repeat(2, 0).repeat(2, 1)
    rects, open_ = [], {}
    for z in range(solid.shape[0] + 1):     # runs of a row, joined with equal runs of the rows above
        row = np.flatnonzero(np.diff(np.r_[0, solid[z], 0])) if z < solid.shape[0] else np.array([], int)
        runs = set(zip(row[::2].tolist(), row[1::2].tolist()))
        rects += [(x0, z0, x1, z) for (x0, x1), z0 in open_.items() if (x0, x1) not in runs]
        open_ = {r: open_.get(r, z) for r in runs}
    r = np.array(sorted(rects))
    points, tris = quads(np.stack([r[:, [0, 1]], r[:, [2, 1]], r[:, [2, 3]], r[:, [0, 3]]]))
    g, tree = tree_of(read(lod0(STOCK_TERRAIN)))
    assert rename(tree, "/act4_lava.json", floor.preset["biomeFilename"])
    xz = points * CELL / n
    fill(tree["Meshes"][0], np.stack([xz[:, 0], 0 * xz[:, 0], xz[:, 1]], 1), points / (SPAN * n), tris)
    path = PRIVATE % ("model", floor.name, "terrain.model")
    save(out, frag, path, STOCK_TERRAIN, g, tree)
    e = copy.deepcopy(preset["terrain"])
    e["components"] = [c for c in e["components"] if c["type"] != "PhysicsBodyDefinitionComponent"]
    next(c for c in e["components"] if "filename" in c)["filename"] = path
    frag["terrain"] = e
    return solid


def outlines(land: np.ndarray) -> list:
    """Closed outlines of a mask (z by x), (n, 2) points x, z in texels: marching squares, the mask on the left of (dx, dz)
    turned by (-dz, dx), so that this is the way out of it. Stairs of one texel are smoothed out."""
    f = nd.gaussian_filter(np.pad(land, 2).astype(np.float32), 0.7) - 0.5
    n = f.shape[1]
    s = f > 0
    z, x = np.nonzero((s[:-1, :-1] != s[1:, 1:]) | (s[:-1, 1:] != s[1:, :-1]) | (s[:-1, :-1] != s[:-1, 1:]))
    v = np.stack([f[z, x], f[z, x + 1], f[z + 1, x + 1], f[z + 1, x]])
    base = np.stack([z * n + x, z * n + x + 1, (z + 1) * n + x, z * n + x]) * 2 + [[0], [1], [0], [1]]   # numbers of a square's sides
    i, after, points = v > 0, {}, {}
    ends = np.array([(0, 0), (1, 0), (1, 1), (0, 1)])
    for k in range(4):
        a, b = v[k], v[(k + 1) % 4]
        for j in range(1, 4):       # the outline comes in on side k and leaves on side k + j
            use = ~i[k] & np.logical_and.reduce([i[(k + m) % 4] for m in range(1, j + 1)]) & ~i[(k + j + 1) % 4]
            t = (a[use] / (a[use] - b[use]))[:, None]
            here = np.stack([x[use], z[use]], 1) + ends[k] * (1 - t) + ends[(k + 1) % 4] * t - 1.5
            after.update(zip(base[k][use].tolist(), base[(k + j) % 4][use].tolist()))
            points.update(zip(base[k][use].tolist(), here))
    out = []
    while after:
        at, line = next(iter(after)), []
        while at in after:
            line.append(points[at])
            at = after.pop(at)
        out.append(np.array(line))
    return out


def bank_shape(land: np.ndarray, lava: np.ndarray, drop: float) -> dict:
    """The rock face from the land's outline down to the lava, `drop` under it: a strip of five rows of points along every
    outline. Of the lava's length along the view a bank hides at most BANK_SHARE: it is nearly upright, and at a narrow channel
    only a low ledge, under which the lava goes on. Its height runs on evenly through small bays, and down to nothing where the
    shore turns away from the camera for good. -> points (n, 5, 3), normals, tangents, distance
    along the outline, v; steps (from, to, UV repeat) between points; and which of a step's four quads there are."""
    step = CELL / FINE
    out = {k: [] for k in ("pos", "normal", "tangent", "s", "v", "steps", "quads")}
    count = 0

    def run(p, way):        # units of open lava from p on
        at = (p[:, None] + way[:, None] * (np.arange(1, 58)[:, None])).round().astype(int).clip(0, len(lava) - 1)
        return np.logical_and.accumulate(lava[at[..., 1], at[..., 0]], 1).sum(1) * step
    for seed, p in enumerate(outlines(land)):
        d = np.roll(p, -2, 0) - np.roll(p, 2, 0)
        arc = np.r_[0, np.cumsum(np.hypot(*(np.roll(p, -1, 0) - p).T))] * step
        if arc[-1] < 5:
            continue
        way = np.stack([-d[:, 1], d[:, 0]], 1) / np.maximum(np.hypot(*d.T), 1e-6)[:, None]
        ahead = nd.gaussian_filter1d(way.sum(1) * np.sqrt(0.5), 2, mode="wrap")     # 1: the shore faces the camera
        long = run(p, np.full(p.shape, np.sqrt(0.5)))
        width = nd.gaussian_filter1d(nd.minimum_filter1d(np.minimum(long, run(p, way)), 5, mode="wrap"), 3, mode="wrap")
        # a small bay's own walls end the view early: a dip shorter than AWAY is filled
        long = nd.gaussian_filter1d(nd.grey_closing(np.where(ahead > 0.1, long, 0), AWAY, mode="wrap"), 3, mode="wrap")
        turned = nd.binary_opening(np.tile(ahead < 0.2, 3), np.ones(AWAY))
        edge = nd.distance_transform_edt(~turned)[len(p):2 * len(p)] if turned.any() else np.full(len(p), np.inf)
        long = long * (edge / TAPER).clip(0, 1)
        if ((p - p.mean(0)) * way).sum() < 0:       # a pool, not an island: a small one has room for a thin ledge only
            long = long * min(arc[-1] / 40, 1)
        noise = nd.gaussian_filter1d(np.random.default_rng(seed).standard_normal((2, len(p))), 2, mode="wrap") * 1.5
        lean = np.where(width < 4, 0, np.minimum(BANK_WIDTH, 0.04 * width)) * (0.75 + 0.25 * noise[0].clip(-1, 1))
        high = ((BANK_SHARE * long - lean) / VIEW).clip(0, drop)
        whole = high > drop - 0.01
        y = np.stack([0 * high, 0 * high, high * (0.5 + 0.12 * noise[1].clip(-1, 1)), high, high + 0.6 * whole], 1)
        far = np.stack([0 * lean - 0.6, 0 * lean, lean * (0.5 + 0.4 * noise[1].clip(-1, 1)), lean, lean + 0.15 * whole], 1)
        xz = (p[:, None] + 0.5) * step + way[:, None] * far[..., None]
        pos = np.stack([xz[..., 0], -np.maximum(y, 0.05), xz[..., 1]], 2)       # never over y -0.05: the land art lies at 0.04
        along, down = (np.roll(pos, -1, 0) - np.roll(pos, 1, 0)), np.gradient(pos, axis=1)
        down[:, 1] = pos[:, 2] - pos[:, 1]      # a sharp upper edge
        normal = np.cross(down, along)
        normal /= np.maximum(np.linalg.norm(normal, axis=2, keepdims=True), 1e-9)
        along -= normal * (along * normal).sum(2, keepdims=True)
        along /= np.maximum(np.linalg.norm(along, axis=2, keepdims=True), 1e-9)
        first = lambda a: np.concatenate([a, a[:1]])        # noqa: E731    the line's end is its first point again
        p, high, whole = first(p), first(high), first(whole)
        stops = np.unique(np.r_[np.arange(0, len(p) - 1, 8), np.searchsorted(arc, np.arange(REPEAT, arc[-1], REPEAT)), len(p) - 1])
        keep = np.array([i for a, b in zip(stops[:-1], stops[1:]) for i in simple(p[a:b + 1], 0.06 / step, a)] + [len(p) - 1])
        a, b = keep[:-1], keep[1:]
        seen = np.minimum(high[a], high[b]) > 0.08
        out["steps"].append(np.stack([a + count, b + count, (arc[a] / REPEAT + 1e-6).astype(int)], 1)[seen])
        out["quads"].append(np.stack([seen, seen, seen, whole[a] & whole[b]], 1)[seen])
        v = np.random.default_rng(seed).uniform(0.1, 0.8) + np.c_[0 * high, 0 * high + 0.6, high / 2 + 0.6, high + 0.6, high + 1.2] / REPEAT
        for k, x in (("pos", first(pos)), ("normal", first(normal)), ("tangent", first(along)), ("s", arc), ("v", v)):
            out[k].append(x)
        count += len(p)
    return {k: np.concatenate(v) for k, v in out.items()}


def bank(floor: Floor, shape: dict, read, out: Path, frag: dict) -> int:
    """The bank's meshes, one per BANK_BLOCK -> number of triangles."""
    g, tree = tree_of(read(lod0(STOCK_ROCK)))
    mesh, total = tree["Meshes"][0], 0
    tree["Materials"] = [m for m in tree["Materials"] if m["Name"] == ROCK]
    mesh["MaterialBindings"] = [b for b in mesh["MaterialBindings"] if b["Material"]["Name"] == ROCK]
    used = {m["Map"]["Texture"]["FromFileName"] for m in tree["Materials"][0]["Maps"] if m["Map"].get("Texture")}
    tree["Textures"] = [x for x in tree["Textures"] if x["FromFileName"] in used]
    assert (len(tree["Materials"]), len(mesh["MaterialBindings"]), len(tree["Textures"])) == (1, 1, 3)
    block = shape["pos"][shape["steps"][:, 0], 1][:, ::2] // (BANK_BLOCK * CELL)
    for bx, bz in np.unique(block.astype(int), axis=0):
        mine = (block == (bx, bz)).all(1)
        i, row = np.nonzero(shape["quads"][mine])
        a, b, tile = shape["steps"][mine][i].T
        points, tris = quads(np.stack([np.stack([c, row + r, tile], 1) for c, r in ((a, 0), (b, 0), (b, 1), (a, 1))]))
        at, row, tile = points.T
        pos, odd = shape["pos"][at, row], tile % 2 == 1        # every other repeat is mirrored: the rock does not tile
        origin = np.floor(pos.min(0)) * [1, 0, 1]
        u = (shape["s"][at] / REPEAT - tile).clip(0, 1)
        n, t = shape["normal"][at, row], np.where(odd, -1, 1)[:, None] * shape["tangent"][at, row]
        fill(mesh, pos - origin, np.stack([np.where(odd, 1 - u, u), shape["v"][at, row]], 1), tris, n, np.c_[t, np.where(odd, 1, -1)])
        path = PRIVATE % ("model", floor.name, f"bank_{bx}_{bz}.model")
        save(out, frag, path, STOCK_ROCK, g, tree)
        e = surface_entity(floor.like, f"pd2r_bank_{bx}_{bz}", path, origin[0], 0, origin[2])
        e["components"][1].update(floorModel=True, terrainBlendMode=0)      # as the stock edge kit, but no act 4 ground to blend with
        frag["add"].append(e)
        total += len(tris)
    return total


def covered(tris: np.ndarray, size: int) -> np.ndarray:
    """(size, size) bool, z by x: texels whose centre lies in one of the small (n, 3, 2) triangles, in texels."""
    out = np.zeros((size, size), bool)
    lo = np.floor(tris.min(1)).astype(int)
    k = int((np.ceil(tris.max(1)) - lo).max()) if len(tris) else 0
    grid = np.stack(np.meshgrid(np.arange(k), np.arange(k)), -1).reshape(-1, 2)
    for i in range(0, len(tris), 20000):
        t, at = tris[i:i + 20000], lo[i:i + 20000, None] + grid
        side = np.stack([(b[:, None, 0] - a[:, None, 0]) * (at[..., 1] + 0.5 - a[:, None, 1])
                         - (b[:, None, 1] - a[:, None, 1]) * (at[..., 0] + 0.5 - a[:, None, 0])
                         for a, b in ((t[:, 0], t[:, 1]), (t[:, 1], t[:, 2]), (t[:, 2], t[:, 0]))])
        x, z = at[(side >= 0).all(0) | (side <= 0).all(0)].clip(0, size - 1).T
        out[z, x] = True
    return out


def footprint(old: np.ndarray, new: np.ndarray, limit=(0.08, 0.15)) -> bool:
    """Compare the painted lava's mask with the visible lava's (floor texels, FINE a cell) and print it. -> within the limits:
    the share of the old lava that is gone, on the whole map and of any connected pool or channel over 2 units^2."""
    from scipy.spatial import cKDTree
    gone = old & ~new
    lab, n = nd.label(old)
    size, lost = np.bincount(lab.ravel(), minlength=n + 1), np.bincount(lab[gone], minlength=n + 1)
    share = np.where(size * (CELL / FINE) ** 2 >= 2, lost / np.maximum(size, 1), 0)
    share[0] = 0
    whole = gone.sum() / max(old.sum(), 1)
    worst = np.argsort(-share, kind="stable")[:10]
    boxes = nd.find_objects(lab)
    print(f"footprint: {whole:.2%} of the painted lava is covered (limit {limit[0]:.0%}), {(new & ~old).sum() / max(old.sum(), 1):.2%} is new; "
          f"{(share > limit[1]).sum()} of {(size[1:] * (CELL / FINE) ** 2 >= 2).sum()} pools over {limit[1]:.0%}; the worst:")
    for i in worst:
        if i:
            z, x = ((b.start + b.stop) / 2 / FINE for b in boxes[i - 1])
            print(f"  cell ({x:.1f}, {z:.1f}): {share[i]:.1%} of {size[i] * (CELL / FINE) ** 2:.0f} units^2")

    side = 10 * FINE        # about one screen
    was, off = (nd.uniform_filter(m[::4, ::4].astype(np.float32), side // 4) for m in (old, gone))
    part = np.where(was > 0.2, off / np.maximum(was, 1e-6), 0)
    z, x = np.unravel_index(part.argmax(), part.shape)
    print(f"worst 10 x 10 cells: {part.max():.1%} covered, about cell ({x * 4 / FINE:.0f}, {z * 4 / FINE:.0f})")

    def edge(m):        # its border on the screen, in 1080p pixels
        z, x = np.nonzero(m & ~nd.binary_erosion(m))
        return np.stack([x - z, (x + z) / 2], 1) / np.sqrt(2) * CELL / FINE * PIXELS
    a, b = edge(old), edge(new)
    print("outline: 95% of the new one within {:.1f} pixels of the old one, 95% of the old one within {:.1f} of the new (1080p)".format(
        *(np.percentile(cKDTree(q).query(p, workers=-1)[0], 95) for p, q in ((b, a), (a, b)))))
    return bool(whole <= limit[0] and share.max() <= limit[1])


def behind(shape: dict, size: int) -> np.ndarray:
    """(size, size) floor texels that the bank hides from the camera."""
    a, b, _ = shape["steps"].T
    p = shape["pos"][:, :4]      # the last row is under the lava
    g = (p[..., ::2] - p[..., 1:2] * VIEW / np.sqrt(2)) * FINE / CELL
    return covered(np.concatenate([np.stack([g[i, r + k] for i, k in c], 1) for r in range(3)
                                   for c in (((a, 0), (b, 0), (b, 1)), ((a, 0), (b, 1), (a, 1)))]), size)


def tune(material, settings: list) -> None:
    """NAME=VALUE of LavaConstants, or N.NAME=VALUE of layer N."""
    ext = material["ExtendedData"].obj
    for s in settings:
        key, value = s.split("=")
        layer, _, name = key.rpartition(".")
        block = ext["LavaLayerConstants"][int(layer)] if layer else ext["LavaConstants"]
        if name not in block.f:
            raise SystemExit(f"native_lava: no lava constant {key}")
        block[name] = int(value) if isinstance(block[name], int) else float(np.float32(value))


def fitted(floor: Floor, cells, like: dict, stock_model: bytes, out: Path, frag: dict, drop: float, settings: list) -> np.ndarray:
    """The map's own surface: one flow map, one sheet per BLOCK. -> the velocity field."""
    texture = PRIVATE % ("texture", floor.name, "lava_flow.texture")
    v = flow(floor.land())
    side = SPAN * T
    levels = dt._dds_levels(flow_pixels(v), side.bit_length(), "DXT1", "RGB")
    dt.write_texture(out / texture, FMT_BC1_LIN, side, side, levels)
    # The camera looks down 30 degrees along (-1, -1): a point `drop` under the floor is seen where the floor
    # drop / tan(30) nearer to it is. Moved back by that much, the surface covers the painted lava's own pixels.
    shift = drop / np.tan(np.radians(30)) / np.sqrt(2)
    for bx, bz in np.unique(cells // BLOCK, axis=0):
        x0, z0 = int(bx) * BLOCK, int(bz) * BLOCK
        g, tree = tree_of(stock_model)
        lava = tree["Materials"][0]["ExtendedData"].obj["LavaConstants"]
        for name in ("LavaShorelineThresholdHard", "LavaShorelineThresholdSoft"):       # stock's crust is for a lake 2 deep
            lava[name] = float(np.float32(lava[name] * (drop / 2) ** 2))
        tune(tree["Materials"][0], settings)
        assert rename(tree, "/lava_lavansew_flow.texture", texture) == 1
        used = {m["Usage"]: m["Map"]["Texture"]["FromFileName"] for m in tree["Materials"][0]["Maps"]}
        for t in tree["Textures"]:      # the stock file lists its exporter's placeholder .tga files here
            kind = re.search(r"placeholder_(alb|nrm|orm)", t["FromFileName"])[1]
            t["FromFileName"] = used[{"alb": "AlbedoTexture", "nrm": "NormalTexture", "orm": "ORMTexture"}[kind]]
        mine = cells[(cells // BLOCK == (bx, bz)).all(1)]
        points, tris = quads(np.stack([mine + c for c in ((0, 0), (1, 0), (1, 1), (0, 1))]))
        x, z = ((points - (x0, z0)) * CELL).T
        fill(tree["Meshes"][0], np.stack([x, np.full(len(x), -drop), z], 1), points / SPAN, tris)
        path = PRIVATE % ("model", floor.name, f"lava_{bx}_{bz}.model")
        save(out, frag, path, STOCK, g, tree)
        frag["add"].append(surface_entity(like, f"pd2r_lava_{bx}_{bz}", path, x0 * CELL - shift, 0, z0 * CELL - shift))
    return v


def surface_entity(like: dict, name: str, model: str, x: float, y: float, z: float) -> dict:
    """The stock room's lava entity at another place. Its physics body stays behind: 2.5D maps have no HD physics."""
    e = copy.deepcopy(like)
    e["name"], e["id"] = name, zlib.crc32(name.encode()) & 0x7FFFFFFF
    e["components"] = [c for c in e["components"] if c["type"] in ("TransformDefinitionComponent", "ModelDefinitionComponent")]
    for c in e["components"]:
        c["name"] = f"{name}_{c['type']}"
    t, m = e["components"]
    t["position"] = {"x": float(x), "y": float(y), "z": float(z)}
    m["filename"] = model
    return e


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("what", choices=("probe", "surface"))
    ap.add_argument("--map", required=True)
    ap.add_argument("--mod", type=Path, required=True)
    ap.add_argument("--export", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--drop", type=float, default=0.8, help="surface: units below the floor (stock 2)")
    ap.add_argument("--set", action="append", default=[], metavar="[LAYER.]NAME=VALUE",
                    help="surface: a LavaConstants value, or a LavaLayerConstants one of layer 0-2 (default: stock's)")
    ap.add_argument("--flow", type=Path, help="surface: also save the velocity field and land mask here (.npz)")
    a = ap.parse_args(argv)
    if (a.out / "data").exists():
        shutil.rmtree(a.out / "data")
    a.out.mkdir(parents=True, exist_ok=True)
    floor, read = Floor(a.map, a.mod, a.export), stock()
    frag = {"map": a.map, "add": [], "replace_model": {}, "remove": [], "models": {},
            "deps": {"models": [], "textures": [], "particles": []}}
    cells = floor.lava_cells()
    if a.what == "surface":
        trimmed = floor.trim()
        print("shore quads trimmed:", len(trimmed))
    quads = land_only(floor, a.out, frag)
    assert quads == len(cells)
    preset = json.loads(read(STOCK_PRESET))
    like = next(e for e in preset["entities"] if any(c.get("filename", "").lower() == STOCK for c in e["components"]))
    floor.like = like
    if a.what == "probe":
        for x, z in np.unique(cells * CELL // ROOM, axis=0):
            frag["add"].append(surface_entity(like, f"pd2r_lava_{x}_{z}", STOCK, x * ROOM, 0, z * ROOM))
        frag["deps"]["models"].append(STOCK)
    else:
        v = fitted(floor, cells, like, read(lod0(STOCK)), a.out, frag, a.drop, a.set)
        foot = np.zeros((SPAN, SPAN), bool)
        foot[cells[:, 1], cells[:, 0]] = True
        art = floor.land(FINE)
        ground = terrain(floor, art, preset, read, a.out, frag).repeat(FINE // (2 * T), 0).repeat(FINE // (2 * T), 1)
        lava = foot.repeat(FINE, 0).repeat(FINE, 1)
        # the bank follows the art itself: a closed notch would leave a spot of lava above the bank
        shape = bank_shape(art, lava & ~art, a.drop)
        print("bank triangles:", bank(floor, shape, read, a.out, frag))
        old, new = floor.painted(FINE, cells), lava & ~art & ~ground & ~behind(shape, SPAN * FINE)
        if a.flow:
            np.savez_compressed(a.flow, v=v.astype(np.float32), land=floor.land(), cells=cells, fine=floor.land(FINE), old=old, new=new,
                                trimmed=np.array(list(trimmed)), rims=np.array(list(trimmed.values())))
        if not footprint(old, new):
            raise SystemExit("native_lava: the bank hides too much of the painted lava: no fragment written")
    listed = {d["path"].lower() for d in preset["dependencies"]["textures"]}
    _, tree = tree_of(read(lod0(STOCK)))
    frag["deps"]["textures"] = [t for t in (x["FromFileName"] for x in tree["Textures"]) if t.lower() in listed]
    (a.out / "frag.json").write_text(json.dumps(frag, indent=1) + "\n", "utf-8", newline="\n")
    size = sum(f.stat().st_size for f in (a.out / "data").rglob("*") if f.is_file())
    print(f"{a.map}: {quads} lava quads dropped, {len(frag['models'])} new models, {len(frag['remove'])} chunks removed, "
          f"{len(frag['add'])} surfaces, {size:,} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
