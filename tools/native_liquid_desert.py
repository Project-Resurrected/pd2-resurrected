"""Act II canals and oasis ponds in the desert layouts (#3657, #3658)."""
from pathlib import Path

CALDEUM = ("caldeum", "caldeum2", "caldeum3")
# The packed upper floor sits at .04884 and the pier mist at .05372 in all
# three layouts. Lift from .04 to their midpoint along the emitter's view ray.
# The blended mist doesn't write depth. Let it show through the shallow
# layer and retain visible ripple highlights from the native flow normals.
CALDEUM_WATER = {"lift": 0.0113, "shallow_rgba": (0.32, 0.38, 0.20, 0.0),
                 "transmission": 1.0, "normal_intensity": 4.0}
DJINN = ("djinnsdomain", "djinnsdomainred")
MAPS = (*CALDEUM, "market2", "ruinedcistern", "ruinedcisternv2", "ruinedcisternv3",
        "darktemple", "darktemplev2", "darktemplev3", *DJINN)
SOURCES = ("native_shore.py", "native_water.py")
ENTITY_LIMITS = {"market2": 6200}  # 6,136 painted entities before adding water

CANAL = (28, 36, 20)
OASIS = (8, 4, 4)
# The open canal diamond has reflections in four other colours. Leave them on the
# bed under one unbroken sheet. On mixed tiles those colours also occur on masonry.
REFLECTIONS = ((24, 24, 24), (40, 36, 28), (20, 20, 20), (20, 36, 24))
# Only these aer_canal quays have water. The intervening keys include plank decks
# and walkable paving with small flecks of the same green.
QUAYS = {2, 3, 4, 5, 6, 7, 10, 11, 12, 14, 15, 16, 17, 18, 19, 20, 21, 22, 25}


def blank(name):
    if name in CALDEUM:
        return {(40, i) for i in range(59, 63)}  # aer_palace
    if name in DJINN:
        keys = {(40, i) for i in range(59, 62)}  # aer_palace2
        if name == "djinnsdomainred":
            keys.update((42, i) for i in (1, 3, 4, 5, 7, 8, 10, 11, 13, 14, 16, 25))  # pd2r_blank_42
        return keys
    return set()


def colour(name, key):
    """Resolve by layout first. Style 39 is a quay in Caldeum and Oasis in the market."""
    style, sequence = key
    if name in CALDEUM or name == "market2":
        if style in (7, 8, 9, 10):
            return CANAL
    if name in CALDEUM:
        return CANAL if style == 39 and sequence in QUAYS else None
    # The Djinn layouts use 40 for palace floors. Leave Cistern's walkable 52 dry.
    if style in (38, 39) or (style == 40 and name not in DJINN):
        return OASIS
    return None


def paint(name, key, tile):
    import numpy as np
    from native_shore import connected

    rgb = colour(name, key[1:3])
    if rgb is None:
        return np.zeros(tile.shape[:2], bool)
    pixels = tile[..., :3]
    wet = (pixels == rgb).all(2)
    if key[1:3] == (8, 24):
        for tint in REFLECTIONS:
            wet |= (pixels == tint).all(2)
    return connected(wet & (tile[..., 3] >= 128))


def layout(name, mod, export):
    import native_shore as shore

    floor, cells = shore.layout(name, mod, export, blank=blank(name), candidate=lambda key: colour(name, key))
    # Require both independent fills in the market. Check the main pigment before
    # including canal reflections so that stone cannot pass the fit check.
    for key, rgb, minimum in (((8, 24), CANAL, 0.88), ((39, 50), OASIS, 0.99)):
        if colour(name, key) != rgb:
            continue
        i = floor.keys.index((0, *key, 0))
        samples = floor.tiles[i][shore.SAMPLES]
        if ((samples[..., 3] >= 128) & (samples[..., :3] == rgb).all(2)).mean() < minimum:
            raise ValueError(f"{name}: unrecognised water paint at {key}")
    return floor, cells


def fits(m, mod, export):
    layout(m, mod, export)
    return True


def build(context):
    out = context.out / "water"
    context.run(Path(__file__).name, "--out", out)
    return [out]


def generate(name, mod, export, out):
    import native_shore as shore
    options = CALDEUM_WATER if name in CALDEUM else {}
    shore.emit(name, mod, export, out, layout, paint, namespace="desert", ease=1.0, **options)


if __name__ == "__main__":
    import native_shore
    native_shore.main(MAPS, generate)
