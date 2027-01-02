"""Translate PD2's map presets past D2R's rows in out/data after modkit build (#3770, #4036, #4037).

Keep the source DS1s intact for 2.5D rendering and plugin placement checks. Classic
looks up a type-2 id in one flat table (D2Common +0x9e2c8, 150 per zero-based act).
D2R rejects negative indices and takes the class from the DS1 act's own objpreset rows.
1.13c takes a type-2 id of 150 and up as the objects.txt class id - 150 (D2Common 0x6fd5b82f), in any act.
"""
import csv
import struct
import sys
from pathlib import Path

# Stock preset counts in D2R 93847 and 95032. Act V also has four D2R-only rows.
STOCK = (113, 135, 116, 66, 154)
# The only PD2-patched slots we need. Boss gates (135-136) and event placeholders
# (140-149) are handled by core-events. These three are invisible teleport markers.
MARKERS = {137: "blocker_teleport_xy", 138: "blocker_teleport_x", 139: "blocker_teleport_y"}
# The class-id presets we need: Bitter Depths' 20 vault chests, id 773 (#4191).
CLASSES = {623: "lucionchest"}
# D2R's own DS1 reader refuses ControlObject, and the gold piles stay out (#4054). Waypoints are needed: a level with `Position` 0 puts
# arriving players at its waypoint. SkeletonSpawnHell spawns no monster: it is the burning skeleton of the lava.
SKIP = {"controlobject", "goldproxy"}
# Objects placed by map_open.cpp (#2456) and native_unique.cpp (#2479).
PLUGIN = {"lucionvault": {"consolationchest"},
          "voideventmap": {"ripple4", "waterrock1act3", "waterrockgirl2act3", "bubblesact3"}}


def object_offsets(data: bytes) -> tuple[int, range]:
    """DS1 header act (zero-based) and offsets of the 20-byte type/id/x/y/flags records."""
    ver, w, h, act, tag, files = struct.unpack_from("<6i", data)
    if ver != 18:
        raise ValueError(f"DS1 version {ver}")
    pos = 24
    for _ in range(files):
        pos = data.index(b"\0", pos) + 1
    walls, floors = struct.unpack_from("<2i", data, pos)
    pos += 8 + (walls * 2 + floors + 1 + (tag in (1, 2))) * (w + 1) * (h + 1) * 4
    count, = struct.unpack_from("<i", data, pos)
    return act, range(pos + 4, pos + 4 + count * 20, 20)


def ds1_objects(path: Path) -> tuple[int, list[tuple[int, int]]]:
    data = path.read_bytes()
    act, offsets = object_offsets(data)
    return act, [struct.unpack_from("<2i", data, pos) for pos in offsets]


def presets(excel: Path):
    classic, local = MARKERS.copy(), {}
    with (excel / "objpreset.txt").open(encoding="latin-1") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            act, index = int(row["Act"]) - 1, int(row["Index"])
            name = row["ObjectClass"].lower()
            local[act, name] = index
            # Only stock slots can be sources. PD2R additions must never fill a PD2 placeholder.
            if index < min(STOCK[act], 150) and name not in SKIP:
                classic[150 * act + index] = name
    return classic, local


def restore(data: bytearray, stem: str, classic: dict, local: dict) -> int:
    act, offsets = object_offsets(data)
    placed = PLUGIN.get(stem, ())
    changed = 0
    for pos in offsets:
        kind, index = struct.unpack_from("<2i", data, pos)
        if kind == 2 and (index < 0 or index >= 150):
            name = classic.get(150 * act + index) if index < 0 else CLASSES.get(index - 150)
            if name and name not in placed:
                struct.pack_into("<i", data, pos + 4, local[act, name])
                changed += 1
    return changed


def build(data: Path) -> int:
    classic, local = presets(data / "global/excel")
    total = 0
    for path in (data / "global/tiles/pd2r25d").glob("*.ds1"):
        contents = bytearray(path.read_bytes())
        count = restore(contents, path.stem, classic, local)
        if count:
            tmp = path.with_suffix(".ds1.tmp")
            tmp.write_bytes(contents)
            tmp.replace(path)
            total += count
    return total


if __name__ == "__main__":
    print(f"Restored {build(Path(sys.argv[1]))} native map objects")
