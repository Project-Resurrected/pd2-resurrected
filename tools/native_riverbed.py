"""Source-pixel masks shared by the Act I river and its recoloured mountain copies."""
import numpy as np
from scipy import ndimage as nd

import native_shore as shore


def cobbles(rgb):
    # The river bed is a mix of dark neutral greys. Wood, grass, snow and
    # protruding boulders use other hues or lighter values.
    return (np.ptp(rgb, axis=2) == 0) & (rgb[..., 0] >= 4) & (rgb[..., 0] <= 28)


def layout(name, mod, export, kind, anchors):
    """Check every variant of each open-water key before treating it as a continuous bed."""
    floor, cells = shore.layout(name, mod, export, candidate=lambda key: kind(name, key))
    for anchor in anchors:
        variants = [i for i, k in enumerate(floor.keys) if k[1:3] == anchor]
        if not variants:
            raise ValueError(f"{name}: missing river fill {anchor}")
        for i in variants:
            art = floor.tiles[i][shore.SAMPLES]
            if (cobbles(art[..., :3]) & (art[..., 3] >= 128)).mean() < 0.90:
                raise ValueError(f"{name}: different river bed at {floor.keys[i]}")
    return floor, cells


def paint(kind, tile):
    """Keep the original pebbles beneath the water. Trace mixed banks by local palette density."""
    opaque = tile[..., 3] >= 128
    if kind is None:
        return np.zeros_like(opaque)
    if kind == "fill":
        return opaque
    rgb = tile[..., :3]
    if kind == "pond":
        # Dark, slightly brown pools in both the green and the ochre pond tiles.
        paint = (rgb.max(2) <= 12) & (rgb.min(2) >= 4)
    else:
        paint = cobbles(rgb)
    # A few individual stones and shadows also occur on dry ground. Require
    # a local majority, normalised at the edge of the exported diamond.
    count = nd.uniform_filter((paint & opaque).astype("float32"), 5)
    total = nd.uniform_filter(opaque.astype("float32"), 5)
    return shore.connected(opaque & (count >= 0.58 * total), minimum=40)
