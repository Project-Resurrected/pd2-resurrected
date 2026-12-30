"""Act III sewer water in the Sewers of Harrogath (#3653)."""
from pathlib import Path

MAPS = ("sewermap1", "sewermap2", "sewermap3")
SOURCES = ("native_shore.py", "native_water.py")
PRESET = "hd/env/preset/act3/sewer/sewerew.json"
MODEL = "data/hd/env/model/act3/sewer/act3_sewer_water_flow/sewerEW.model"
FLOW = "/sewerew_flow.texture"
WATER = (4, 4, 0)


def extra_inputs(name):
    return [Path(__file__).resolve().parents[1] / f"files/data/global/tiles/pd2r25d/{name}.ds1"]


def build(context):
    out = context.out / "sewers"
    context.run(Path(__file__).name, "--out", out)
    return [out]


def paint(name, key, tile):
    import numpy as np
    from scipy import ndimage as nd
    from native_shore import connected

    style, seq = key[1:3]
    opaque = tile[..., 3] >= 128
    # The two arches have shadows of exactly the same colour. Style 35 boats
    # are dry upper layers, including the debris that extends beyond a hull.
    if style != 45 or seq in (1, 3):
        return np.zeros_like(opaque)
    if seq == 16:
        # The four basin variants have no paving. Flow over their dark
        # underwater shadows, keeping the highlighted weeds above water.
        wet = opaque & (tile[..., :3].max(2) < 28)
    else:
        wet = opaque & (tile[..., :3] == WATER).all(2)
    # Leave a margin around masonry and floating algae before easing the contour.
    dry = nd.maximum_filter(opaque & ~wet, size=(3, 5))
    if seq == 16:
        # Three of the four basin variants contain scattered weeds. Join their
        # shadows into cutouts in the 2:1 art to keep 64-cell blocks below 64K vertices.
        dry = nd.minimum_filter(nd.maximum_filter(dry, size=(7, 13)), size=(7, 13))
    return connected(wet & ~dry)


def layout(name, mod, export):
    import native_shore
    from scipy import ndimage as nd

    floor, cells = native_shore.layout(name, mod, export)
    i = floor.keys.index((0, 45, 16, 0))
    tile = floor.tiles[i]
    fill = (tile[..., :3] == WATER).all(2) & (tile[..., 3] >= 128)
    if fill[native_shore.SAMPLES].mean() < 0.99:
        raise ValueError(f"{name}: unrecognised sewer basin")
    # Two samples of outline easing can reach the hull through the cutout.
    # Grow only the in-memory occlusion mask in the 2:1 source art.
    for i, key in enumerate(floor.keys):
        if key[1] == 35:
            alpha = floor.tiles[i][..., 3]
            alpha[:] = nd.maximum_filter(alpha, size=(7, 11))
    return floor, cells


def fits(name, mod, export):
    layout(name, mod, export)
    return True


def generate(name, mod, export, out):
    import native_shore

    native_shore.emit(name, mod, export, out, layout, paint, namespace="sewers",
                      preset=PRESET, model=MODEL, flow_suffix=FLOW, foam=0.06, ease=2)


if __name__ == "__main__":
    import native_shore
    native_shore.main(MAPS, generate)
