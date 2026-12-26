"""Moving lava below the broken rock in Stygian Caverns and Stronghold of Acheron (#3651)."""
from __future__ import annotations

from pathlib import Path
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from native_lava_maps import Context

MAPS = ("hellcaves", "hellcavefortress")
TILES = Path(__file__).resolve().parents[1] / "files/data/global/tiles/pd2r25d"
FLOOR_LIFT = 0.04  # between the lower walls (0.034) and the broken rock (0.05), as in pd2_25d_stage


def fits(m: str, mod: Path, export: Path) -> bool:
    """Match the underlay and the overhanging rock to the two DS1 layers, including the outside row and column."""
    import native_lava as lava
    from assetkit.view.mapview.ds1 import Ds1

    if any(export.glob(f"{m}_x*_floor_atlas.json")):
        return False
    base, upper = Ds1.read(TILES / f"{m}.ds1").floors()
    floor = lava.Floor(m, mod, export)
    return matches(floor, base, upper)


def matches(floor, base, upper) -> bool:
    import numpy as np

    visible = (base & 255 != 0) & (base >> 31 == 0)
    expected = np.argwhere((visible & ((base >> 20 & 63) == 20)).T)
    if not np.array_equal(floor.lava_cells(), expected):
        return False
    for chunk in floor.chunks:
        wet = chunk["lava"]
        for (x, z), key in zip(chunk["cell"][wet], chunk["key"][wet]):
            if key < 0 or floor.keys[key][1:3] != (20, int(base[z, x]) >> 8 & 63):
                return False
    for x, z in expected:
        tile = int(upper[z, x])
        rock = [(48, tile >> 8 & 63)] if tile & 255 and not tile >> 31 else []
        if rock and (tile >> 20 & 63) != 48:
            return False
        if [floor.keys[i][1:3] for i in floor.ground.get((x, z), ())] != rock:
            return False
    return True


def build(context: Context) -> list[Path]:
    surface = context.out / "surface"
    context.run("native_liquid_hellcaves.py", "--out", surface)
    return [surface]


def cave_floor(lava):
    """Specialize the shared surface builder without loading the renderer during module discovery."""
    import numpy as np

    class CaveFloor(lava.Floor):
        def __init__(self, *args):
            super().__init__(*args)
            # Keep the painted lower triangles under solid 48.30 rock. Partial overhangs still
            # need the whole lava quad below them, with the original upper alpha as the cutout.
            at = lava.tile_pixels(lava.FINE)
            solid = {i for i, tile in self.tiles.items() if (tile[..., 3][at] >= 128).all()}
            covered = {p for p, keys in self.ground.items() if solid.intersection(keys)}
            for chunk in self.chunks:
                for i in np.flatnonzero(chunk["lava"]):
                    if tuple(chunk["cell"][i]) in covered:
                        chunk["lava"][i] = False

        def land(self, T=lava.T, styles=None):
            mask = super().land(T, styles)
            if T == lava.T:
                # For the flow solver the empty space beyond the DS1 and between caverns is dry too.
                dry = np.ones((lava.SPAN, lava.SPAN), bool)
                x, z = self.lava_cells().T
                dry[z, x] = False
                mask |= dry.repeat(T, 0).repeat(T, 1)
            return mask

    return CaveFloor


def surface(name: str, mod: Path, export: Path, out: Path) -> None:
    import json
    import native_lava as lava

    # The shared builder runs in a separate process per layout.
    lava.PRIVATE = "data/hd/env/%s/pd2r_hellcaves/lava/%s/%s"
    floor = cave_floor(lava)(name, mod, export)
    cells = floor.lava_cells()
    frag = {"map": name, "add": [], "replace_model": {}, "remove": [], "models": {}}
    # No shore trim: the warm pixels on hellcaves_base are rock.
    count = lava.land_only(floor, out, frag)
    assert count == len(cells)
    read = lava.stock()
    preset = json.loads(read(lava.STOCK_PRESET))
    like = next(e for e in preset["entities"] if any(c.get("filename", "").lower() == lava.STOCK for c in e["components"]))
    model = read(lava.lod0(lava.STOCK))
    # Sinking the sheet exposes the bottoms of lower walls through the lava. Keep it at the
    # painted floor's height by translating the entity, since vertex quantization can exceed
    # the gap between layers. With zero drop keep a nonzero shoreline divisor for the shader.
    lava.fitted(floor, cells, like, model, out, frag, 0, ["LavaShorelineThresholdSoft=0.001"])
    for entity in frag["add"]:
        entity["components"][0]["position"]["y"] = FLOOR_LIFT
    listed = {d["path"].lower() for d in preset["dependencies"]["textures"]}
    _, tree = lava.tree_of(model)
    frag["deps"] = {"textures": [t["FromFileName"] for t in tree["Textures"] if t["FromFileName"].lower() in listed]}
    (out / "frag.json").write_text(json.dumps(frag, indent=1) + "\n", "utf-8", newline="\n")


if __name__ == "__main__":
    import argparse

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--map", choices=MAPS, required=True)
    for arg in ("mod", "export", "out"):
        parser.add_argument("--" + arg, type=Path, required=True)
    args = parser.parse_args()
    surface(args.map, args.mod, args.export, args.out)
