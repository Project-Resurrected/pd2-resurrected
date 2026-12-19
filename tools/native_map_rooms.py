"""Rooms a player can make in each native map level, for the Monsters Remaining coverage check (#3504).

D2R splits a preset level's DS1 into rooms of 8 x 8 cells and its monster region counts every one (region +0x0c, D2Common
1.13c 0x6fd7e1a0: the level's rooms without flag 0x800000). A room is made (+0x04) only when a player comes near it: the
room the player stands in and the 8 around it (9 made on entry). A map whose walkable part fills a fraction of its DS1
never reaches 90% of that total: Phlegethon's 250 x 250 DS1 is 1,024 rooms, of which 261 lie within one room of its
walkable area (#3504: 50+ after a full clear).

This writes, per level of a pd2r25d preset, the rooms within one room of a walkable cell (a drawn floor with a sub-tile
that no floor or wall tile of that cell blocks: DT1 sub-tile flag bit 0, or a floor whose DS1 cell has NO_WALK), the least over the level's DS1 files.
Levels whose every room is coverable are left out. core-ui reads the table (plugin/common/native_map_rooms.h).

    py -3 tools/native_map_rooms.py --d2r D2R_EXTRACT [--check]

D2R_EXTRACT: a D2R extract holding data/global/tiles (docs/agents/local-tools.md: d2r-extract). --check writes nothing
and exits 1 when the header is out of date.
"""
import argparse
import struct
import sys
from pathlib import Path

from pd2_25d_stage import hidden_floor
from pd2_blank_tiles import DATA, HIDDEN, ROOT, TILE, read_rows

OUT = ROOT / "plugin" / "common" / "native_map_rooms.h"
ROOM = 8   # cells per room side in a preset level
NO_WALK = 0x20000   # a DS1 floor cell bit (prop3 0x02) that blocks walking: Phlegethon's lava, walkable by its DT1 flags
MIN_AREA = ROOM * ROOM * 25   # sub-tiles of one room
CRLF = chr(13) + chr(10)


def dt1_blocks(data: bytes, out: dict) -> None:
    """Adds {(orientation, style, sequence): walk-blocked sub-tile bits} of a .dt1; variants of one key OR together, so
    a sub-tile counts as walkable only when no variant blocks it."""
    count, ptr = struct.unpack_from("<ii", data, 0x10C)
    for i in range(count if ptr + count * TILE <= len(data) else 0):
        at = ptr + i * TILE
        key = struct.unpack_from("<iii", data, at + 20)
        bits = sum(1 << s for s, f in enumerate(data[at + 40:at + 65]) if f & 1)
        out[key] = out.get(key, 0) | bits


def ds1_rooms(data: bytes, blocks: dict) -> tuple:
    """(rooms, coverable rooms) of a .ds1: every 8 x 8 room, and those within one room of a walkable cell."""
    o = 0

    def i32():
        nonlocal o
        o += 4
        return struct.unpack_from("<i", data, o - 4)[0]

    version, width, height = i32(), i32() + 1, i32() + 1
    if version >= 8:
        i32()
    if version >= 10:
        i32()
    if version >= 3:
        for _ in range(i32()):
            o = data.index(b"\0", o) + 1
    if 9 <= version <= 13:
        o += 8
    walls = i32() if version >= 4 else 1
    floors = i32() if version >= 16 else 1
    n = width * height

    def layer(i):
        return struct.unpack_from(f"<{n}I", data, o + i * n * 4)

    floor, blocked = [False] * n, [0] * n
    for j in range(walls):
        for i, (c, oc) in enumerate(zip(layer(2 * j), layer(2 * j + 1))):
            if c and not c & HIDDEN:
                blocked[i] |= blocks.get((oc & 0xFF, (c >> 20) & 0x3F, (c >> 8) & 0x3F), 0)
    for j in range(floors):
        for i, c in enumerate(layer(2 * walls + j)):
            if c and not c & HIDDEN and not hidden_floor(c):
                key = (0, (c >> 20) & 0x3F, (c >> 8) & 0x3F)
                floor[i] = floor[i] or key in blocks
                blocked[i] |= blocks.get(key, 0) | ((1 << 25) - 1 if c & NO_WALK else 0)
    rw, rh = -(-width // ROOM), -(-height // ROOM)
    sw = width * 5   # sub-tiles: 5 x 5 per cell, flag byte (4 - sy) * 5 + sx
    free = bytearray(sw * height * 5)
    for i in range(n):
        if floor[i]:
            cx, cy = i % width, i // width
            for s in range(25):
                if not blocked[i] >> s & 1:
                    free[(cy * 5 + 4 - s // 5) * sw + cx * 5 + s % 5] = 1
    # 4-connected walkable areas of a room's size or more (the largest one on a smaller map): the map a player walks,
    # stray walkable cells in the void and closed pockets left out
    areas, seen = [], bytearray(len(free))
    for start in range(len(free)):
        if not free[start] or seen[start]:
            continue
        seen[start], area, todo = 1, [start], [start]
        while todo:
            at = todo.pop()
            x = at % sw
            for nb in (at - sw, at + sw, at - 1 if x else -1, at + 1 if x + 1 < sw else -1):
                if 0 <= nb < len(free) and free[nb] and not seen[nb]:
                    seen[nb] = 1
                    area.append(nb)
                    todo.append(nb)
        areas.append(area)
    least = min(MIN_AREA, max(map(len, areas), default=0))
    walk = {(at % sw // (5 * ROOM), at // sw // (5 * ROOM)) for area in areas if len(area) >= least for at in area}
    cover = {(x + dx, y + dy) for x, y in walk for dx in (-1, 0, 1) for dy in (-1, 0, 1)}
    return rw * rh, sum(1 for x, y in cover if 0 <= x < rw and 0 <= y < rh)


def table(d2r: Path) -> dict:
    """{level id: (rooms, coverable rooms)} of every pd2r25d preset level whose coverable rooms are fewer than its rooms."""
    ex, tiles = DATA / "global" / "excel", DATA / "global" / "tiles"
    _, _, levels = read_rows(ex / "levels.txt")
    _, _, types = read_rows(ex / "lvltypes.txt")
    _, _, prest = read_rows(ex / "lvlprest.txt")
    level_type = {r["Id"]: r["LevelType"] for r in levels}
    types = {r["Id"]: r for r in types}
    stock = {p.relative_to(d2r / "data" / "global" / "tiles").as_posix().lower(): p
             for p in (d2r / "data" / "global" / "tiles").rglob("*.dt1")}
    mod = {p.relative_to(tiles).as_posix().lower(): p for p in tiles.rglob("*.dt1")}
    out = {}
    for pr in prest:
        ds1s = [f for f in (pr.get(f"File{k}", "") for k in range(1, 7))
                if f.lower().startswith("pd2r25d/") and (tiles / f).is_file()]
        if not pr["LevelId"].isdigit() or not ds1s:
            continue
        row, mask, blocks = types[level_type[pr["LevelId"]]], int(pr["Dt1Mask"]), {}
        for i in range(1, 33):
            f = row[f"File {i}"].replace("\\", "/").lower()
            p = mask >> (i - 1) & 1 and f not in ("0", "") and (stock.get(f) or mod.get(f))   # D2R reads CASC first
            if p:
                dt1_blocks(p.read_bytes(), blocks)
        for f in ds1s:
            rooms, cover = ds1_rooms((tiles / f).read_bytes(), blocks)
            level = int(pr["LevelId"])
            if level not in out or cover < out[level][1]:
                out[level] = (rooms, cover)
    return {k: v for k, v in sorted(out.items()) if v[1] < v[0]}


def header(rows: dict) -> bytes:
    lines = [
        "// core-ui: generated by tools/native_map_rooms.py (#3504), do not edit. Per native map level, the rooms a player can make",
        "// (within one room of a walkable cell, the least over the level's DS1 files) where that is fewer than the rooms",
        "// D2R counts in its monster region (+0x0c).",
        "#pragma once",
        "",
        "#include <cstdint>",
        "",
        "namespace pd2::nativemaprooms {",
        "",
        "struct Entry {",
        "\tint32_t level;",
        "\tint32_t rooms;  // D2R's count",
        "\tint32_t coverable;",
        "};",
        "",
        "constexpr Entry Table[] = {",
        *(f"\t{{{level}, {rooms}, {cover}}}," for level, (rooms, cover) in rows.items()),
        "};",
        "",
        "// The level's coverable rooms, 0 when D2R's own count holds",
        "constexpr auto Coverable(int32_t level) noexcept -> int32_t {",
        "\tfor (const Entry& e : Table) {",
        "\t\tif (e.level == level) {",
        "\t\t\treturn e.coverable;",
        "\t\t}",
        "\t}",
        "\treturn 0;",
        "}",
        "",
        "}  // namespace pd2::nativemaprooms",
        "",
    ]
    return CRLF.join(lines).encode()


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--d2r", type=Path, required=True)
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args(argv)
    rows = table(a.d2r)
    for level, (rooms, cover) in rows.items():
        print(f"level {level}: {cover} of {rooms} rooms coverable")
    data = header(rows)
    stale = not OUT.is_file() or OUT.read_bytes() != data
    if a.check:
        if stale:
            print("out of date:", OUT.relative_to(ROOT))
        return 1 if stale else 0
    if stale:
        OUT.write_bytes(data)
    return 0


if __name__ == "__main__":
    sys.exit(main())
