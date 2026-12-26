"""Act III water on the Kurast, Fallen Gardens and Rathma layouts (#3655, #3656)."""
from pathlib import Path

MAPS = ("kurastopenwide", "kurastopenwide2", "kurastopenwide3", "zharkurast", "urehcity",
        "fallengardens", "necropolis_2", "necropolis_1")
SOURCES = ("native_shore.py", "native_water.py")

# Styles refer to the DT1s selected by these layouts only. In particular the same
# dark colour occurs in dry terrace shadows, the boats on layer two (35) and stairs.
KURAST = {4, 15, 29, 32}
RATHMA = {4, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16}
STYLES = {
    "zharkurast": KURAST | {5, 6, 7, 8, 9, 51},
    "urehcity": KURAST | {2},
    "fallengardens": {4, 9, 15},
    "necropolis_2": RATHMA,
    "necropolis_1": RATHMA,
}
# Deliberately empty floors from pd2r_blank_34 and pd2r_blank_24 have no atlas art.
BLANK = {
    "fallengardens": {(11, 37)},
    "necropolis_2": {(29, 11)} | {(4, i) for i in range(26, 45)} | {(17, i) for i in range(64)},
}


def build(context):
    out = context.out / "water"
    context.run(Path(__file__).name, "--out", out)
    return [out]


def paint(name, key, tile):
    import numpy as np
    from native_shore import connected

    if key[1] not in STYLES.get(name, KURAST):
        return np.zeros(tile.shape[:2], bool)
    return connected((tile[..., 3] >= 128) & (tile[..., :3] == (8, 4, 4)).all(2))


def layout(name, mod, export):
    import native_lava as liquid
    import native_shore

    if any(export.glob(f"{name}_x*_floor_atlas.json")):
        raise ValueError(f"{name}: expected a single floor atlas")
    floor = liquid.Floor(name, mod, export)
    cells = native_shore.stacks(floor, BLANK.get(name, ()))
    # Garden water has a strip of masonry in every diamond. The other anchors are solid fill.
    anchor, minimum = (29, 12), 0.99
    if name.startswith("necropolis_"):
        anchor = (10, 0)
    elif name == "fallengardens":
        anchor, minimum = (9, 0), 0.65
    i = floor.keys.index((0, *anchor, 0))
    if paint(name, floor.keys[i], floor.tiles[i])[native_shore.SAMPLES].mean() < minimum:
        raise ValueError(f"{name}: unrecognised water paint")
    return floor, cells


def fits(m, mod, export):
    layout(m, mod, export)
    return True


def generate(name, mod, export, out):
    import native_shore
    import native_water

    floor, cells = layout(name, mod, export)
    # Ease the repeating garden masonry by at most one sample to fit 16-bit block indices.
    blocks, wet = native_shore.surface(floor, cells, lambda k, tile: paint(name, k, tile),
                                       ease=1.0 if name == "fallengardens" else 0.75)
    native_water.emit(name, blocks, wet, out, namespace="waterways")


if __name__ == "__main__":
    import argparse

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--map", choices=MAPS, required=True)
    for key in ("mod", "export", "out"):
        parser.add_argument(f"--{key}", type=Path, required=True)
    args = parser.parse_args()
    generate(args.map, args.mod, args.export, args.out)
