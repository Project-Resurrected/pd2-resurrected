"""Fit Act III's river material to Torajan Jungle's painted water (#3649)."""
from __future__ import annotations

from pathlib import Path
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from native_lava_maps import Context

MAPS = ("jungle1", "jungle2", "jungle3")
SOURCES = ("native_water.py",)
# The painted preset already has 6,151 entities. Keep every fading canopy piece (#2846).
ENTITY_LIMITS = {"jungle1": 6200}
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
    top = surface_tiles(floor)
    for i in set(top.values()):
        mask = water(floor.tiles[i])
        # Keep the wood, roots and stones within a river tile, including holes in the water.
        tris = liquid.outline_tris(mask, mask)[:, ::-1] / FINE
        if len(tris):
            shapes[i] = tris, mask.reshape(t, FINE // t, t, FINE // t).mean((1, 3)) > 0.5
    for (x, z), i in top.items():
        if i not in shapes:
            continue
        tris, flow = shapes[i]
        # Each band's mesh rounds up at its own scale. Lap a wet join by one worst-case
        # position step (64 / 32767 cells). At a block boundary the next mesh starts at zero.
        scale = [1., 1.]
        for axis, neighbour in enumerate(((x + 1, z), (x, z + 1))):
            j = top.get(neighbour)
            if j in shapes and bands[j] != bands[i] and neighbour[axis] % liquid.BLOCK:
                scale[axis] += liquid.BLOCK / 32767
        blocks.setdefault((x // liquid.BLOCK, z // liquid.BLOCK, bands[i]), []).append(tris * scale + (x, z))
        wet[z * t:(z + 1) * t, x * t:(x + 1) * t] = flow
    return blocks, wet


def generate(name, mod, export, out):
    import native_lava as liquid
    import native_water

    blocks, wet = river(liquid.Floor(name, mod, export))
    native_water.emit(name, blocks, wet, out, namespace="torajan_jungle")


if __name__ == "__main__":
    import argparse

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--map", choices=MAPS, required=True)
    for key in ("mod", "export", "out"):
        parser.add_argument(f"--{key}", type=Path, required=True)
    args = parser.parse_args()
    generate(args.map, args.mod, args.export, args.out)
