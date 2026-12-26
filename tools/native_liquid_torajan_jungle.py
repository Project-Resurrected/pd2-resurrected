"""Fit Act III's river material to Torajan Jungle's painted water (#3649)."""
from __future__ import annotations

import json
from pathlib import Path
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from native_lava_maps import Context

MAPS = ("jungle1", "jungle2", "jungle3")
# The painted preset already has 6,151 entities. Keep every fading canopy piece (#2846).
ENTITY_LIMITS = {"jungle1": 6200}
RIVER = "data/hd/env/model/act3/jungle/act3_jungle_water_flow/rive.model"
PRESET = "hd/env/preset/act3/jungle/rive.json"
FINE = 64  # samples across a cell, before simplifying each distinct bank outline


def build(context: Context) -> list[Path]:
    out = context.out / "river"
    context.run(Path(__file__).name, "--out", out)
    return [out]


def surface_tiles(floor):
    """Match every occupied cell in the installed mesh to the DS1, taking the uppermost floor at crossings."""
    import numpy as np
    from assetkit.view.mapview.ds1 import Ds1

    ds = Ds1.read(Path(__file__).resolve().parents[1] / f"files/data/global/tiles/pd2r25d/{floor.name}.ds1")
    layers = ds.floors()
    if np.count_nonzero(np.any(layers, axis=0)) != len(floor.ground):
        raise ValueError("different DS1 and installed floor coverage")
    top = {}
    for (x, z), indices in floor.ground.items():
        stack = [(int(f[z, x] >> 20 & 63), int(f[z, x] >> 8 & 63)) for f in layers if f[z, x]]
        keys = {floor.keys[i][1:3]: i for i in indices}
        if set(stack) != keys.keys():
            raise ValueError(f"{floor.name}: different floor at {x},{z}")
        top[x, z] = keys[stack[-1]]
    return top


def fits(m, mod, export):
    import native_lava as liquid

    if any(export.glob(f"{m}_x*_floor_atlas.json")):
        return False
    floor = liquid.Floor(m, mod, export)
    surface_tiles(floor)
    return water(floor.tiles[floor.keys.index((0, 10, 0, 0))]).mean() > 0.99


def water(tile):
    """The flat Act III water colour also occurs as isolated shadow pixels. Keep only connected paint."""
    import numpy as np
    from scipy import ndimage as nd
    import native_lava as liquid

    paint = (tile[..., 3] >= 128) & (tile[..., :3] == (8, 4, 4)).all(2)
    labels, _ = nd.label(paint)
    wet = paint & (np.bincount(labels.ravel())[labels] >= 32)
    # The atlas stops one pixel short of the bottom tip of a diamond. Avoid a pinhole
    # there and smooth single-pixel noise along the contours.
    mask = wet[liquid.tile_pixels(FINE)]
    mask[-1, -1] = mask[-1, -2] and mask[-2, -1]
    return nd.median_filter(mask.astype("uint8"), size=3).astype(bool)


def river(floor):
    """Triangulate each river tile once. The same masks drive the current."""
    import numpy as np
    import native_lava as liquid

    shapes, blocks = {}, {}
    # The two bands of the atlas are drawn at different heights (pd2_25d_stage.stack_flat).
    heights = {e["name"]: e["components"][0]["position"]["y"] for e in floor.preset["entities"]
               if e["name"].startswith("mxc_")}
    bands = {}
    for chunk in floor.chunks:
        y = heights[chunk["entity"]]
        for i in np.unique(chunk["key"]):
            if i >= 0 and bands.setdefault(i, y) != y:
                raise ValueError(f"{floor.name}: floor tile {i} appears at different band heights")
    t = liquid.T
    wet = np.zeros((liquid.SPAN * t,) * 2, bool)
    for (x, z), i in surface_tiles(floor).items():
        if i not in shapes:
            mask = water(floor.tiles[i])
            # Keep the wood, roots and stones within a river tile, including holes in the water.
            tris = liquid.outline_tris(mask, mask)[:, ::-1] / FINE
            shapes[i] = tris, mask.reshape(t, FINE // t, t, FINE // t).mean((1, 3)) > 0.5
        tris, flow = shapes[i]
        if len(tris):
            blocks.setdefault((x // liquid.BLOCK, z // liquid.BLOCK, bands[i]), []).append(tris + (x, z))
            wet[z * t:(z + 1) * t, x * t:(x + 1) * t] = flow
    return blocks, wet


def generate(name, mod, export, out):
    import native_lava as liquid

    floor = liquid.Floor(name, mod, export)
    blocks, wet = river(floor)
    emit(name, blocks, wet, out)


def emit(name, blocks, wet, out):
    """Write one Act III water sheet per occupied block and floor height, sharing a layout-wide current."""
    import numpy as np
    import native_lava as liquid

    read = liquid.stock()
    preset = json.loads(read(PRESET))
    like = next(e for e in preset["entities"] if any(c.get("filename", "").lower() == RIVER for c in e["components"]))
    donor = read(liquid.lod0(RIVER))
    frag = {"map": name, "add": [], "models": {}}
    texture = f"data/hd/env/texture/pd2r_torajan_jungle/{name}/river_flow.texture"
    pixels = liquid.flow_pixels(liquid.flow(~wet))
    side = len(wet)
    levels = liquid.dt._dds_levels(pixels, side.bit_length(), "DXT1", "RGB")
    liquid.dt.write_texture(out / texture, liquid.FMT_BC1_LIN, side, side, levels)
    for (bx, bz, band), pieces in blocks.items():
        points, at = np.unique(np.concatenate(pieces).reshape(-1, 2), axis=0, return_inverse=True)
        gr2, tree = liquid.tree_of(donor)
        mat = tree["Materials"][0]
        constants = mat["ExtendedData"].obj
        # flow_pixels encodes a quarter turn. Scale the stock depth response to the painted bed.
        constants["WaterFlowDirection"] = float(np.float32(np.pi / 2))
        constants["WaterTransmissionDistanceMax"] = float(np.float32(0.05))
        constants["ShoreFoamDepth"] = float(np.float32(0.08))
        if liquid.rename(tree, "/rive_flow.texture", texture) != 1:
            raise ValueError("expected one river flow map")
        paths = [m["Map"]["Texture"]["FromFileName"] for m in mat["Maps"]]
        for t, path in zip(tree["Textures"], paths, strict=True):  # replace the exporter's .tga placeholders
            t["FromFileName"] = path
        frag["deps"] = {"textures": paths}
        # Keep the sheet between the floor layers (.04/.05) and the tree skirts (.06).
        # Set y on the entity: a mesh 640 units wide rounds its heights to steps of .02.
        # Move along the 30-degree view ray so the surface covers the painted pixels.
        lift = 0.015 + band
        origin = np.array([bx, bz]) * liquid.BLOCK
        x, z = ((points - origin) * liquid.CELL).T
        mesh = tree["Meshes"][0]
        liquid.fill(mesh, np.stack([x, np.zeros_like(x), z], 1), points / liquid.SPAN, at.reshape(-1, 3))
        # Bound the stored positions, including the rounding to signed shorts in fill().
        ext = mesh["ExtendedData"].obj
        pos = np.array([v["Position"][:3] for v in mesh["PrimaryVertexData"]["Vertices"].obj])
        for end, bound in (("Min", np.min), ("Max", np.max)):
            coords = np.float32(bound(pos, axis=0) * ext["VertexScale"] / 32767).tolist()
            ext["bb" + end] = mesh["BoneBindings"][0]["OBB" + end] = coords
        suffix = f"{bx}_{bz}_{round(band * 100)}"
        path = f"data/hd/env/model/pd2r_torajan_jungle/{name}/water_{suffix}.model"
        liquid.save(out, frag, path, RIVER, gr2, tree)
        ox, oz = origin * liquid.CELL + lift * liquid.VIEW / np.sqrt(2)
        frag["add"].append(liquid.surface_entity(like, f"torajan_water_{suffix}", path, ox, 0.04 + lift, oz))
    (out / "frag.json").write_text(json.dumps(frag), "utf-8")


if __name__ == "__main__":
    import argparse

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--map", choices=MAPS, required=True)
    for key in ("mod", "export", "out"):
        parser.add_argument(f"--{key}", type=Path, required=True)
    args = parser.parse_args()
    generate(args.map, args.mod, args.export, args.out)
