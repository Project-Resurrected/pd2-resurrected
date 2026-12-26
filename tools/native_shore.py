"""Fit native_water.emit inputs to a single-page floor atlas, including stacked cutouts."""
from pathlib import Path

import numpy as np
from scipy import ndimage as nd

import native_lava as liquid
from assetkit.view.mapview.ds1 import Ds1

FINE = 64
SAMPLES = liquid.tile_pixels(FINE)


def layout(name, mod, export, *, blank=(), candidate=None):
    """Read a single-page floor and verify its cells before fitting or generating."""
    if any(export.glob(f"{name}_x*_floor_atlas.json")):
        raise ValueError(f"{name}: expected a single floor atlas")
    floor = liquid.Floor(name, mod, export)
    return floor, stacks(floor, blank, candidate=candidate)


def main(maps, generate):
    """Parse the map arguments supplied by native_lava_maps.Context.run."""
    import argparse

    parser = argparse.ArgumentParser()
    parser.add_argument("--map", choices=maps, required=True)
    for key in ("mod", "export", "out"):
        parser.add_argument(f"--{key}", type=Path, required=True)
    args = parser.parse_args()
    generate(args.map, args.mod, args.export, args.out)


def emit(name, mod, export, out, layout, paint, *, namespace, ease=0.75, **material):
    """Use the same checked layout for the build as for the driver's atlas probe."""
    import native_water

    floor, cells = layout(name, mod, export)
    blocks, wet = surface(floor, cells, lambda k, a: paint(name, k, a), ease=ease)
    native_water.emit(name, blocks, wet, out, namespace=namespace, **material)


def stacks(floor, blank=(), *, candidate=None):
    """Cell -> (installed tile index, entity height) pairs in visible DS1 order, bottom first.

    Verify the actual UV variants against the layout. Only explicitly blank DT1 keys may
    lack geometry. Floor.ground omits style 20, which is ordinary paving outside Act IV.
    Optional candidate((style, sequence)) filters whole cells after verifying their keys.
    """
    heights = {e["name"]: e["components"][0]["position"]["y"] for e in floor.preset["entities"]
               if e["name"].startswith("mxc_")}
    installed = {}
    for chunk in floor.chunks:
        height = heights[chunk["entity"]]
        for cell, i, tri in zip(chunk["cell"].tolist(), chunk["key"].tolist(), chunk["pos"], strict=True):
            if i < 0 or abs(liquid.area(tri)) <= 0.05:
                continue
            keys = installed.setdefault(tuple(cell), {})
            key = floor.keys[i][1:3]
            if keys.setdefault(key, (i, height)) != (i, height):
                keys[key] = None

    rel = f"pd2r25d/{floor.name}.ds1"
    layers = Ds1.read(Path(__file__).resolve().parents[1] / "files/data/global/tiles" / rel).floors()
    seq = 255 if rel in liquid.st.SEQUENCE_BYTE_MAPS else 63
    result = {}
    for z, x in zip(*np.nonzero(np.any(layers, axis=0))):
        cell = int(x), int(z)
        order = []
        for layer in layers:
            word = int(layer[z, x])
            if not word or word & liquid.st.HIDDEN or liquid.st.hidden_floor(word):
                continue
            style, n = liquid.st.cell_key(word)
            key = style, n & seq
            if key not in blank:
                order.append(key)
        keys = installed.pop(cell, {})
        if set(order) != keys.keys():
            raise ValueError(f"{floor.name}: different floor at {cell}")
        # Stacked dry paving can use two variants of the same key (market2).
        # UV centres alone cannot recover their order. Never guess at a crossing.
        if not order or candidate is not None and not any(map(candidate, order)):
            continue
        if None in keys.values():
            raise ValueError(f"{floor.name}: ambiguous floor variant at {cell}")
        result[cell] = tuple(keys[k] for k in order)
    if installed:
        raise ValueError(f"{floor.name}: unexpected floor at {next(iter(installed))}")
    return result


def connected(paint, minimum=32):
    """Keep contiguous patches of a palette colour, dropping isolated shadow pixels."""
    labels, _ = nd.label(paint)
    return paint & (np.bincount(labels.ravel())[labels] >= minimum)


def surface(floor, cells, paint, *, ease=0.75):
    """Return blocks and wet for native_water.emit. paint(key, rgba) selects wet source pixels.

    Sample once per variant and triangulate once per distinct stack. An opaque upper
    pixel always hides the lower layer, even when the upper layer is entirely dry.
    """
    t = liquid.T
    wet = np.zeros((liquid.SPAN * t,) * 2, bool)
    blocks, samples, shapes = {}, {}, {}

    def sample(i):
        tile = floor.tiles[i]
        opaque = tile[..., 3] >= 128
        water = (opaque & paint(floor.keys[i], tile))[SAMPLES]
        solid = opaque[SAMPLES]
        # Full atlas diamonds end at row 78 of 80. Extend only a supported bottom tip.
        for mask in (water, solid):
            mask[-1, -1] |= mask[-1, -2] and mask[-2, -1]
        return solid, nd.median_filter(water.astype("uint8"), size=3).astype(bool) & water

    def shape(stack):
        visible = {}
        cover = np.zeros((FINE, FINE), bool)
        for i, height in reversed(stack):
            if i not in samples:
                samples[i] = sample(i)
            solid, water = samples[i]
            if water.any():
                if height not in visible:
                    visible[height] = np.zeros_like(cover)
                visible[height] |= water & ~cover
            cover |= solid
            if cover.all():
                break
        flow = np.zeros_like(cover)
        pieces = {}
        for height, mask in visible.items():
            if mask.any():
                pieces[height] = liquid.outline_tris(mask, mask, ease)[:, ::-1] / FINE
                flow |= mask
        return pieces, flow.reshape(t, FINE // t, t, FINE // t).mean((1, 3)) > 0.5

    for (x, z), stack in cells.items():
        if stack not in shapes:
            shapes[stack] = shape(stack)
        pieces, flow = shapes[stack]
        for height, triangles in pieces.items():
            block = x // liquid.BLOCK, z // liquid.BLOCK, height
            blocks.setdefault(block, []).append(triangles + (x, z))
        wet[z * t:(z + 1) * t, x * t:(x + 1) * t] = flow
    return blocks, wet
