"""Poisoned Well's green channels, including the water between the bridge timbers (#3648)."""
from __future__ import annotations

import json
from pathlib import Path
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from native_lava_maps import Context

MAPS = ("poisonedwell", "poisonedwellv2", "poisonedwellv3")
WATER = "data/hd/env/model/act3/sewer/act3_sewer_water/water_12x12.model"
GRID = 32  # samples across a DS1 cell
BLOCK = 16  # same extent as the painted floor chunks


def build(context: Context) -> list[Path]:
    surface = context.out / "surface"
    context.run(Path(__file__).name, "--out", surface)
    return [surface]


def pages(name, export):
    """Poisoned Well has two separate atlases. The first is itself cut into bands at 4x."""
    import native_lava as nl

    first = 0
    for suffix in ("", "_x1"):
        stem = name + suffix + "_floor"
        path = export / (stem + "_atlas.json")
        table = json.loads(path.read_text("utf-8"))
        tiles = {nl.eval_key(k): v for k, v in table["tiles"].items()}
        width, height = table["size"]
        places = {k: v["atlas_xy"] for k, v in tiles.items()}
        rects = {k: v["sprite_rect"] for k, v in tiles.items()}
        band = min(height, nl.st.TEX_MAX_SIDE // 4)
        starts, numbers = nl.st.floor_bands(places, rects, height, band, nl.st.ATLAS_PAD)
        yield stem, path.with_suffix(".png"), (width, height), tiles, first, starts, numbers
        first += len(starts)


def floors(name):
    # The pinned toolkit is put on sys.path by native_lava.
    import native_lava  # noqa: F401
    from assetkit.view.mapview.ds1 import Ds1

    ds = Ds1.read(Path(__file__).resolve().parents[1] / f"files/data/global/tiles/pd2r25d/{name}.ds1")
    return ds.floors()


def fits(m, mod, export):
    """Check each installed floor triangle against its DS1 tile on the correct page and band."""
    from PIL import Image
    import native_lava as nl

    layers = floors(m)
    preset = json.loads((mod / f"hd/env/preset/pd2r25d/{m}.json").read_text("utf-8"))
    bands = {}
    for stem, path, size, tiles, first, starts, numbers in pages(m, export):
        with Image.open(path) as image:
            if image.size != size:
                return False
        width, height = size
        for index, start in enumerate(starts):
            origins = {}
            for k, tile in tiles.items():
                if numbers[k] == index:
                    ax, ay = tile["atlas_xy"]
                    u, v, _, _ = tile["sprite_rect"]
                    origins[k[1:3]] = ax - u, ay - v - start
            suffix = str(index) if len(starts) > 1 else ""
            bands[first + index] = f"{stem}{suffix}_alb.texture", (width, min(height, nl.st.TEX_MAX_SIDE // 4)), origins
    seen = set()
    for e in preset["entities"]:
        if not e["name"].startswith("mxc_"):
            continue
        transform, model = e["components"][:2]
        if "/rock_" not in model.get("filename", ""):
            continue
        _, tree = nl.tree_of((mod / nl.lod0(model["filename"])).read_bytes())
        alb = next(t["FromFileName"] for t in tree["Textures"] if t["FromFileName"].endswith("_alb.texture"))
        index = int(e["name"].rsplit("_", 1)[1])
        expected, size, origins = bands[index]
        if Path(alb).name != expected:
            return False
        seen.add(index)
        _, pos, uv, tris = nl.geometry(tree["Meshes"][0])
        p = transform["position"]
        mid = (pos[tris].mean(1) + [p["x"], p["z"]]) / nl.CELL
        # Reverse the diamond projection. A clipped triangle in the two-pixel gutter
        # can have its centre just outside the cell. UV half-floats add a texel of error.
        for (x, z), (u, v) in zip(mid, uv[tris].mean(1) * size):
            if not matches(layers, origins, x, z, u, v):
                return False
    return seen == set(bands)


def matches(layers, origins, x, z, u, v):
    from pd2_25d_stage import cell_key

    h, w = layers[0].shape
    for j in range(max(0, int(z - 0.04)), min(h, int(z + 0.04) + 1)):
        for i in range(max(0, int(x - 0.04)), min(w, int(x + 0.04) + 1)):
            ax = u - 80 * (1 + x - i - z + j)
            ay = v - 40 * (x - i + z - j)
            for f in layers:
                origin = origins.get(cell_key(int(f[j, i])))
                if origin and abs(origin[0] - ax) < 1.6 and abs(origin[1] - ay) < 1.6:
                    return True
    return False


def samples(tiles, palette, at):
    """Return coverage and water separately. An opaque board on layer two hides water on layer one."""
    import numpy as np

    for key, tile in tiles.items():
        opaque = tile[..., 3] >= 128
        rgb = tile[..., :3].astype(np.int32) @ [65536, 256, 1]
        wet = opaque & np.isin(rgb, palette)
        # Only water pictures use this ramp extensively. Dirt and timber can share scattered
        # browns (<10% of opaque pixels). Even the narrowest bridge fill has over 20%.
        if wet.sum() < opaque.sum() * 0.15:
            wet[:] = False
        yield key[1:3], (opaque[at], wet[at])


def painted(name, export):
    import numpy as np
    from PIL import Image
    import native_lava as nl

    tiles, bands = {}, {}
    for _, path, _, table, first, _, numbers in pages(name, export):
        art = np.asarray(Image.open(path).convert("RGBA"))
        for k, entry in table.items():
            bands[k[1:3]] = first + numbers[k]
            x, y = entry["atlas_xy"]
            u, v, r, b = entry["sprite_rect"]
            tile = tiles[k] = np.zeros((nl.TILE_H, nl.TILE_W, 4), np.uint8)
            tile[v:b, u:r] = art[y:y+b-v, x:x+r-u]
    # The open rivbank pool supplies the whole ramp, including the ochre scum.
    pool = tiles[0, 20, 1, 0]
    palette = np.unique(pool[pool[..., 3] >= 128, :3].astype(np.int32) @ [65536, 256, 1])
    masks = dict(samples(tiles, palette, nl.tile_pixels(GRID)))
    layers = floors(name)
    h, w = layers[0].shape
    water = np.zeros((h, GRID, w, GRID), bool)
    band = np.zeros((h, w), np.uint8)
    for layer, f in enumerate(layers):
        for j, i in np.argwhere((f != 0) & ((f & nl.st.HIDDEN) == 0)):
            key = nl.st.cell_key(int(f[j, i]))
            if key in masks:
                solid, wet = masks[key]
                if wet.any():
                    if layer:
                        raise ValueError(f"{name}: unexpected upper water tile {key}")
                    band[j, i] = bands[key]
                water[j, :, i, :] = (water[j, :, i, :] & ~solid) | wet
    return water.reshape(h * GRID, w * GRID), band


def surface(mask):
    """Coalesce solid squares in the interior. Only the shoreline needs the finest grid."""
    import numpy as np
    import native_lava as nl

    rest = mask.copy()
    pieces = []
    for side in (32, 16, 8, 4, 2, 1):
        groups = rest.reshape(len(rest) // side, side, -1, side)
        z, x = np.nonzero(groups.all((1, 3)))
        groups[z, :, x, :] = False
        corners = np.stack((x, z), axis=1)
        pieces.append(np.stack([corners + p for p in ((0, 0), (1, 0), (1, 1), (0, 1))]) * side)
    return nl.quads(np.concatenate(pieces, axis=1))


def material(mesh):
    """Keep the Well's green tint independent of scene-depth precision on the flat bed."""
    import numpy as np

    params = mesh["MaterialBindings"][0]["Material"]["ExtendedData"].obj
    # At only 0.00986 units of view depth, the shallow/deep and foam blends
    # amplify tiny depth differences into stripes and visible atlas bands.
    # Use the original linear-light mix at that depth (mean swamp mask 0.164)
    # for all three inputs. The flowing normals and Fresnel highlights remain.
    tint = (np.array([69, 97, 41], np.float32) / 255).tolist()
    for key in ("ShallowAlbedo", "DeepAlbedo", "FoamAlbedo"):
        params[key] = tint.copy()
        for axis, value in zip("XYZ", params[key]):
            params[key + axis] = value
    params["ShallowAlpha"] = params["DeepAlpha"] = float(np.float32(0.974))
    params["UseFlowTexture"] = 1
    for key, value in dict(WaterTransmissionDistanceMax=0.012,
                           ShoreFoamDepth=0.018, ShoreFoamAnimationSpeed=0.28, WaterFlowNormalSpeed=0.8,
                           SimulationDisplacementScale=0.0, WaterFlowNormalIntensity=1.45,
                           WaterFlowDirection=0, WaterFlowIntensity=2.0).items():
        params[key] = float(np.float32(value))


def current(mask, out, texture):
    """Reuse the bank-following solver. WaterMaterial reads the signed XZ pair through an sRGB view."""
    import numpy as np
    import native_lava as nl

    side = nl.SPAN * nl.T
    step = GRID // nl.T
    wet = mask.reshape(len(mask) // step, step, -1, step).mean((1, 3)) > 0.5
    flow = nl.flow(~wet)
    linear = (flow + 1) / 2
    rgba = np.full((side, side, 4), 255, np.uint8)
    rgba[..., :2] = 188
    rgba[:len(wet), :wet.shape[1], :2] = np.rint(255 * (1.055 * linear ** (1 / 2.4) - 0.055))
    nl.dt.write_bc3(out / texture, rgba, side.bit_length())


def align_sheet(mesh, floor, origin, points, tris, i, j):
    """Keep water on the painted pixels even where two floor bands have different heights."""
    import numpy as np
    import native_lava as nl

    # The floor writer rounds to the nearest short at a common 16-cell scale.
    # fill normally rounds up at each sheet's own scale, leaving different edges.
    verts = floor["PrimaryVertexData"]["Vertices"].obj
    scale = floor["ExtendedData"].obj["VertexScale"]
    w = verts[0]["Position"][3]
    unit = scale / 32767
    packed = np.rint(points * (nl.CELL / GRID) / unit).astype(int)
    if packed.max() > 32767:
        raise ValueError("water exceeds its floor band's vertex scale")
    x, z = (packed * unit).T
    nl.fill(mesh, np.column_stack((x, np.zeros_like(x), z)), (points / GRID + [i, j]) / nl.SPAN, tris)
    mesh["ExtendedData"].obj["VertexScale"] = scale
    for vertex, (px, pz) in zip(mesh["PrimaryVertexData"]["Vertices"].obj, packed.tolist(), strict=True):
        vertex["Position"] = [px, 0, pz, w]

    # stack_flat already moved the band's origin. Lift only the remaining distance
    # along the view ray, starting at the decoded bed, below the boards and skirts.
    bed = min(v["Position"][1] for v in verts) * unit
    position = dict(origin, y=origin["y"] + bed)
    nl.st.view_move(position, 0.044 - bed)
    return position


def generate(name, mod, export, out):
    import native_lava as nl

    mask, bands = painted(name, export)
    if not mask.any():
        raise ValueError(f"{name}: no painted water")
    texture = f"data/hd/env/texture/pd2r_poisoned_well/{name}/current.texture"
    current(mask, out, texture)
    preset = json.loads((mod / f"hd/env/preset/pd2r25d/{name}.json").read_text("utf-8"))
    chunks = {e["name"]: e for e in preset["entities"] if e["name"].startswith("mxc_")}
    donor = nl.stock()(nl.lod0(WATER))
    frag = {"map": name, "models": {}, "add": []}
    for i, j, band, block in blocks(mask, bands):
        chunk = f"{i // BLOCK}_{j // BLOCK}_{band}"
        like = chunks["mxc_" + chunk]
        transform, model = like["components"][:2]
        _, floor = nl.tree_of((mod / nl.lod0(model["filename"])).read_bytes())
        points, tris = surface(block)
        g, tree = nl.tree_of(donor)
        if not nl.rename(tree, "/default_water.texture", texture):
            raise ValueError("sewer water has no flow texture")
        mesh = tree["Meshes"][0]
        material(mesh)
        position = align_sheet(mesh, floor["Meshes"][0], transform["position"], points, tris, i, j)
        ident = f"water_{chunk}"
        path = f"data/hd/env/model/pd2r_poisoned_well/{name}/{ident}.model"
        nl.save(out, frag, path, WATER, g, tree)
        frag["add"].append(nl.surface_entity(like, ident, path, **position))
    frag["deps"] = {"textures": [t["FromFileName"] for t in tree["Textures"]]}
    (out / "frag.json").write_text(json.dumps(frag), "utf-8")


def blocks(mask, bands):
    """Separate water at the same chunk and band boundaries as the painted floors."""
    import numpy as np

    for j in range(0, len(bands), BLOCK):
        for i in range(0, bands.shape[1], BLOCK):
            group = bands[j:j+BLOCK, i:i+BLOCK]
            wet = mask[j*GRID:(j+BLOCK)*GRID, i*GRID:(i+BLOCK)*GRID]
            for band in np.unique(group):
                block = wet & (group == band).repeat(GRID, 0).repeat(GRID, 1)
                if block.any():
                    yield i, j, band, block


if __name__ == "__main__":
    import argparse

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--map", choices=MAPS, required=True)
    for arg in ("mod", "export", "out"):
        parser.add_argument("--" + arg, type=Path, required=True)
    args = parser.parse_args()
    generate(args.map, args.mod, args.export, args.out)
