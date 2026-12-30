"""Phlegethon's painted lava becomes D2R's moving lava (#3644). A native-liquid module: native_lava_maps.py has the interface."""
from __future__ import annotations

from pathlib import Path
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from native_lava_maps import Context

MAPS = ("lava1", "lava3", "lava5")
SOURCES = ("native_lava_dress.py", "native_lava_common.py", "native_map_rooms.py", "pd2_blank_tiles.py")


def fits(m: str, mod: Path, export: Path) -> bool:
    """An export fits only when it shows where the lava is."""
    from native_lava import Floor
    Floor(m, mod, export).lava_cells()
    return True


def build(context: Context) -> list[Path]:
    surface, dress = context.out / "surface", context.out / "dress"
    context.run("native_lava.py", "--out", surface)
    context.run("native_lava_dress.py", "--surface", surface, "--tiles", context.tiles, "--budget", context.max_entities,
                "--out", dress)
    return [surface, dress]
