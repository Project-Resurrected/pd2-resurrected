"""Ice cave water for Ancestral Trial, the Tombs of Kanemith and Zhar (#3662)."""
from pathlib import Path

MAPS = ("frozenriver1", "frozenriver2", "frozenriver3", "tombsofkanemith", "zharice")
SOURCES = ("native_shore.py", "native_water.py")
PRESET = "hd/env/preset/expansion/icecave/riverice01.json"
MODEL = "data/hd/env/model/expansion/icecave/expansion_icecave_water_flow/riverice01.model"
TEAL = (40, 52, 52)  # interior.dt1 palette index 247


def paint(name, key, tile):
    import numpy as np
    from native_shore import connected

    # Style 7 includes floes, ledges and planks. Leave Kanemith 60, Zhar 50
    # and walkable ice alone even where their shadows share the water colour.
    if key[1] != 7:
        return np.zeros(tile.shape[:2], bool)
    solid = tile[..., 3] >= 128
    if key[2] == 0:
        return solid  # verified open water, including one off-colour pixel in variant 2
    return connected(solid & (tile[..., :3] == TEAL).all(2))


def layout(name, mod, export):
    import native_shore as shore

    floor, cells = shore.layout(name, mod, export, candidate=lambda key: key[0] == 7)
    for variant in range(3):
        i = floor.keys.index((0, 7, 0, variant))
        samples = floor.tiles[i][shore.SAMPLES]
        if ((samples[..., 3] >= 128) & (samples[..., :3] == TEAL).all(2)).mean() < 0.999:
            raise ValueError(f"{name}: different ice cave water in variant {variant}")
    return floor, cells


def fits(m, mod, export):
    layout(m, mod, export)
    return True


def build(context):
    out = context.out / "water"
    context.run(Path(__file__).name, "--out", out)
    return [out]


def generate(name, mod, export, out):
    import native_shore
    native_shore.emit(name, mod, export, out, layout, paint, namespace="icecave",
                      preset=PRESET, model=MODEL, flow_suffix="/riverice01_flow.texture")


if __name__ == "__main__":
    import native_shore
    native_shore.main(MAPS, generate)
