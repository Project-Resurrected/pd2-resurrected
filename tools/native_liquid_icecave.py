"""Ice cave water for Ancestral Trial, the Tombs of Kanemith and Zhar (#3662)."""
from functools import cache
from pathlib import Path
from types import SimpleNamespace

MAPS = ("frozenriver1", "frozenriver2", "frozenriver3", "tombsofkanemith", "zharice")
SOURCES = ("native_shore.py", "native_water.py")
PRESET = "hd/env/preset/expansion/icecave/riverice01.json"
MODEL = "data/hd/env/model/expansion/icecave/expansion_icecave_water_flow/riverice01.model"
TEAL = (40, 52, 52)  # interior.dt1 palette index 247
ZHAR_WATER = (50, 1)


def water_sequence(name, key):
    # Zhar's sanctuaryAdds copies 7.0 beneath both staircases. The upper
    # floor's alpha still determines which parts of that bed are exposed.
    if name == "zharice" and key == ZHAR_WATER:
        return 0
    return key[1] if key[0] == 7 else None


def paint(name, key, tile):
    import numpy as np
    from native_shore import connected

    sequence = water_sequence(name, key[1:3])
    if sequence is None:
        return np.zeros(tile.shape[:2], bool)
    solid = tile[..., 3] >= 128
    if sequence == 0:
        return solid  # verified open water, including one off-colour pixel in variant 2
    # At 1x, isolated shelf shading on 7.4-6 reaches 242 pixels. A narrow
    # shoreline can be smaller still. Check its actual neighbours below.
    return connected(solid & (tile[..., :3] == TEAL).all(2), minimum=256)


def shelves(name, floor, cells):
    """Keep small teal components only where they meet exposed water across a cell edge."""
    import numpy as np
    from scipy import ndimage as nd
    import native_shore as shore

    @cache
    def parts(i):
        tile, key = floor.tiles[i], floor.keys[i]
        main = paint(name, key, tile)
        if water_sequence(name, key[1:3]) in (None, 0):
            return main, None
        teal = (tile[..., 3] >= 128) & (tile[..., :3] == TEAL).all(2)
        # Retain the original lower bound for narrow connections, including
        # both 7.40 strips beside the planks (108 and 214 source pixels).
        small = shore.connected(teal & ~main)
        return main, nd.label(small)[0] if small.any() else None

    def edges(a):
        return a[:, 0], a[:, -1], a[0], a[-1]

    @cache
    def visible(stack):
        # Match the shared estimator on the 64-sample grid. An opaque upper
        # floor can hide either side of the contact. Do not chain small flecks.
        water = np.zeros((shore.FINE, shore.FINE), bool)
        covered = np.zeros_like(water)
        labels = {}
        for i, _ in reversed(stack):
            main, small = parts(i)
            solid = floor.tiles[i][..., 3][shore.SAMPLES] >= 128
            exposed = main[shore.SAMPLES]
            for mask in (solid, exposed):
                mask[-1, -1] |= mask[-1, -2] and mask[-2, -1]
            water |= exposed & ~covered & nd.median_filter(exposed, 3)
            if small is not None:
                sampled = small[shore.SAMPLES]
                contact = ~covered & nd.median_filter(sampled != 0, 3)
                labels[i] = edges(np.where(contact, sampled, 0))
            covered |= solid
        return edges(water), labels

    # Share one mask per installed variant and set of connected components.
    # Keep original RGBA for the shared surface builder's layer cutouts.
    masks, tiles, stacks = {}, {}, {}
    for (x, z), stack in cells.items():
        _, labels = visible(stack)
        selected = []
        for i, height in stack:
            keep = set()
            if i in labels:
                for side, (dx, dz) in enumerate(((-1, 0), (1, 0), (0, -1), (0, 1))):
                    other = cells.get((x + dx, z + dz), ())
                    edge = visible(other)[0][side ^ 1]
                    keep.update(labels[i][side][edge])
                keep.discard(0)
            variant = i, tuple(sorted(keep))
            if variant not in masks:
                main, small = parts(i)
                masks[variant] = main | np.isin(small, variant[1]) if keep else main
                tiles[variant] = floor.tiles[i]
            selected.append((variant, height))
        stacks[x, z] = tuple(selected)
    return SimpleNamespace(keys=masks, tiles=tiles), stacks


def layout(name, mod, export):
    import numpy as np
    import native_shore as shore

    floor, cells = shore.layout(name, mod, export, candidate=lambda key: water_sequence(name, key) is not None)
    for variant in range(3):
        i = floor.keys.index((0, 7, 0, variant))
        samples = floor.tiles[i][shore.SAMPLES]
        if ((samples[..., 3] >= 128) & (samples[..., :3] == TEAL).all(2)).mean() < 0.999:
            raise ValueError(f"{name}: different ice cave water in variant {variant}")
    if name == "zharice":
        copies = [i for i, key in enumerate(floor.keys) if key[1:3] == ZHAR_WATER]
        original = floor.tiles[floor.keys.index((0, 7, 0, 0))]
        if len(copies) != 1 or not np.array_equal(floor.tiles[copies[0]], original):
            raise ValueError(f"{name}: expected 50.1 to match open water 7.0 variant 0")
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
    import native_water

    floor, cells = layout(name, mod, export)
    masks, stacks = shelves(name, floor, cells)
    # Ordinary easing can cut into individual opaque pixels of the Zhar stairs.
    stairs = set()
    if name == "zharice":
        stairs = {cell for cell, stack in cells.items() if floor.keys[stack[0][0]][1:3] == ZHAR_WATER}
    # The rock beside the stairs subdivides both banks of its tile. Share
    # those vertices with the open water so displacement cannot pull it apart.
    joins = {(x + dx, z + dz) for x, z in stairs
             for dx, dz in ((0, 0), (1, 0), (-1, 0), (0, 1), (0, -1))} & stacks.keys()
    blocks, wet = native_shore.surface(masks, stacks, lambda mask, tile: mask,
                                       precise_stacks={stacks[cell] for cell in stairs}, conform_cells=joins)
    native_water.emit(name, blocks, wet, out, namespace="icecave",
                      preset=PRESET, model=MODEL, flow_suffix="/riverice01_flow.texture")


if __name__ == "__main__":
    import native_shore
    native_shore.main(MAPS, generate)
