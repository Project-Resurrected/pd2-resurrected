"""Travincal blood in River of Blood and the Temple of the Triune moat (#3652)."""
from pathlib import Path

MAPS = ("riverofblood", "riverofblood2", "riverofblood3", "riverofblood4", "lucionvault")
SOURCES = ("native_shore.py", "native_water.py")
PRESET = "hd/env/preset/act3/travincal/mephcomp.json"
MODEL = "data/hd/env/model/act3/travincal/act3_travincal_blood_planes/blood_plane_large01.model"

# Travincal Floors.dt1. The intervening stair treads also have red streaks.
TERRACES = {0, 1, 2, 3, 4, 6, 8, 9, 11, 18, 19, 20, 21, 22, 23, 24, 25, 26}


def extra_inputs(name):
    return [Path(__file__).resolve().parents[1] / f"files/data/global/tiles/pd2r25d/{name}.ds1"]


def build(context):
    out = context.out / "blood"
    context.run(Path(__file__).name, "--out", out)
    return [out]


def paint(name, key, tile):
    import numpy as np
    from scipy import ndimage as nd
    from native_shore import connected

    style, seq = key[1:3]
    opaque = tile[..., 3] >= 128
    if style == 46 and seq in (0, 30, 31):
        return opaque  # bare pool, including the lighter ripples
    r, g, b = tile[..., :3].transpose(2, 0, 1)
    if (style, seq) == (46, 1):
        # The six variants have different skeletons. Protect the bright bone,
        # its dark outline and one classic pixel around both in the 2:1 art.
        bones = opaque & ((r > 56) | (g > 40) | (b > 28) | (r < 8))
        return opaque & ~nd.maximum_filter(bones, size=(3, 5))
    if (style == 48 and seq in TERRACES) or (style == 46 and seq in (12, 13, 14, 15)):
        # On the circular steps, stains form islands of up to 225 pixels
        # inside the platform. The adjacent moat patches exceed 2,000.
        minimum = 512 if style == 48 and seq in (18, 22) else 96
        return connected(opaque & (r >= 16) & (r <= 44) & (g <= 16) & (b <= 8) & (r >= 2 * g), minimum)
    return np.zeros_like(opaque)  # including 46.16 and 46.18-20, gore on dry paving


def layout(name, mod, export):
    import native_shore

    floor, cells = native_shore.layout(name, mod, export)
    tile = floor.tiles[floor.keys.index((0, 46, 0, 0))]
    fill = (tile[..., :3] == (16, 4, 0)).all(2) & (tile[..., 3] >= 128)
    if fill[native_shore.SAMPLES].mean() < 0.4:
        raise ValueError(f"{name}: unrecognised Travincal pool")
    return floor, cells


def fits(name, mod, export):
    layout(name, mod, export)
    return True


def generate(name, mod, export, out):
    import native_shore

    native_shore.emit(name, mod, export, out, layout, paint, namespace="blood",
                      preset=PRESET, model=MODEL, flow_suffix=None)


if __name__ == "__main__":
    import native_shore
    native_shore.main(MAPS, generate)
