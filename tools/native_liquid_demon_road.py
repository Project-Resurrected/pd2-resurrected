"""Demon Road (#3647). borq1.dt1 uses the same lava floor keys as the River of Flame."""
from __future__ import annotations

from pathlib import Path
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from native_lava_maps import Context

MAPS = ("demonroad1", "demonroad2", "demonroad3", "demonroad4")
SOURCES = ("native_lava_dress.py", "native_lava_common.py", "native_map_rooms.py", "pd2_blank_tiles.py")
SHORE_SAMPLES = 56  # first multiple of the terrain rate (8) that keeps the bridge slots open


def fits(m: str, mod: Path, export: Path) -> bool:
    """Match the entire underlay, including lava beneath the walkable bridges on the second layer."""
    import numpy as np
    from native_lava import Floor, STYLE
    from native_lava_common import TILES
    from assetkit.view.mapview.ds1 import Ds1

    if any(export.glob(f"{m}_x*_floor_atlas.json")):
        return False
    base = Ds1.read(TILES / "pd2r25d" / f"{m}.ds1").floors()[0]
    expected = np.argwhere(((base >> 20) & 63).T == STYLE)
    return np.array_equal(Floor(m, mod, export).lava_cells(), expected)


def build(context: Context) -> list[Path]:
    surface, dress = context.out / "surface", context.out / "dress"
    context.run("native_liquid_demon_road.py", "--out", surface)
    context.run("native_lava_dress.py", "--surface", surface, "--tiles", context.tiles,
                "--budget", context.max_entities, "--out", dress)
    return [surface, dress]


if __name__ == "__main__":
    import native_lava

    # Only in this map's subprocess. Keep the large chunks in a lava directory so the viewer checks
    # their full bounds. At 32 samples per cell the terrain closes the slots between bridge planks.
    native_lava.PRIVATE = "data/hd/env/%s/pd2r_demon_road/lava/%s/%s"
    native_lava.FINE = SHORE_SAMPLES
    raise SystemExit(native_lava.main())
