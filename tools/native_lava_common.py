"""A 2.5D map's DS1 cells and what blocks walking on them, for the native-lava builders."""
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import pd2_25d_install as install  # noqa: E402
import pd2_table  # noqa: E402
from native_map_rooms import NO_WALK, dt1_blocks  # noqa: E402

TILES = ROOT / "files/data/global/tiles"


class Cells:
    """land, wall: bool [y, x], the cells with land floor (layer 1) or a wall. walkable(x, y): 5 x 5 bool [z, x] sub-tiles.
    d2r_tiles: a D2R extract's data/global/tiles, for the DT1s the mod does not carry."""

    def __init__(self, name: str, d2r_tiles: Path):
        sys.path.insert(0, str(pd2_table.toolkit(ROOT)))
        from assetkit.view.mapview.ds1 import Ds1
        m = next((m for m in install.maps(ROOT / "files/data") if Path(m["name"]).stem == name), None)
        if m is None:
            raise SystemExit(f"native_lava: no pd2r25d map {name}")
        self.blocks = {}
        for rel in m["dt1"]:
            own = TILES / rel
            dt1_blocks((own if own.exists() else d2r_tiles / rel.lower()).read_bytes(), self.blocks)
        self.ds = Ds1.read(TILES / m["name"])
        self.floors, self.walls = self.ds.floors()[:2], self.ds.walls()
        self.orient = [self.ds.orientation(j) for j in range(len(self.walls))]
        self.land, self.wall = self.floors[1] != 0, np.any([w != 0 for w in self.walls], 0)

    def walkable(self, x: int, y: int) -> np.ndarray:
        layers = [(0, f) for f in self.floors] + [(int(o[y, x]), w) for o, w in zip(self.orient, self.walls)]
        bits, floor = 0, False
        for orient, layer in layers:
            c = int(layer[y, x])
            if c:
                bits |= self.blocks.get((orient, c >> 20 & 0x3F, c >> 8 & 0x3F), 0)
                if orient == 0:
                    floor = True
                    bits |= (1 << 25) - 1 if c & NO_WALK else 0
        return np.array([[floor and not bits >> ((4 - sy) * 5 + sx) & 1 for sx in range(5)] for sy in range(5)])
