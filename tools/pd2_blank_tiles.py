"""Blank tiles for the DS1 cells no DT1 of their level type holds (#3083, #3087).

PD2's map DS1s place tile keys (orientation, style, sequence) that no DT1 of their lvltypes row has; PD2 loads none for
them either, and classic draws nothing there, but D2R's legacy view draws a green diamond per cell. For each level type
of a shipped pd2r25d DS1 this writes files/data/global/tiles/PD2assets/pd2r_blank_<type>.dt1: one zero-block, flag-free
tile of rarity 0 per such key (stock DT1s hold the same kind, e.g. act1/town/trees.dt1 13/2/14), and names it in a free File column
of the lvltypes row, setting its bit in the Dt1Mask of the pd2r25d presets that need it (stock presets keep theirs).
A key another File of the row holds widens the preset's mask to that File instead (see plan). A stock DT1 path cannot carry them: D2R reads a
CASC path before the mod's (MXL2012-D2R ds1_paths.py). Specials (orientation 10, 11) and the floors D2Common hides
(pd2_25d_stage.hidden_floor) are never drawn, so they get none.

    py -3 tools/pd2_blank_tiles.py --d2r D2R_EXTRACT [--check]

D2R_EXTRACT: a D2R extract holding data/global/tiles (docs/agents/local-tools.md: d2r-extract). --check writes nothing
and exits 1 when the files/data output is out of date.
"""
import argparse
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "files" / "data"
BLANK = "PD2assets/pd2r_blank_%s.dt1"
# A row with no free File column up to 31 (Dt1Mask bit 31 is unused by every stock and PD2 preset): its blank file is
# this stock DT1 plus the blanks, in that DT1's column, so every preset that loaded the stock file gets the same tiles.
CARRIER = {"31": "Expansion/town/waypt.dt1"}
SPECIAL = (10, 11)
HIDDEN = 1 << 31
TAB, CRLF = chr(9), chr(13) + chr(10)
HEADER, TILE = 276, 96   # DT1 v7.6 file header (count and table pointer at 0x10C), tile header


def ds1_cells(data: bytes):
    """(orientation, style, sequence) of every drawn floor and wall cell of a .ds1 (version 3..18; MXL ds1_remap.Ds1).
    The sequence is the whole byte 8-15, as D2R reads it (#4104)."""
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

    for j in range(walls):
        for c, oc in zip(layer(2 * j), layer(2 * j + 1)):
            if c and not c & HIDDEN and (oc & 0xFF) not in SPECIAL:
                yield oc & 0xFF, (c >> 20) & 0x3F, (c >> 8) & 0xFF
                if oc & 0xFF == 3:   # a north-west corner draws its orientation 4 half too
                    yield 4, (c >> 20) & 0x3F, (c >> 8) & 0xFF
    for j in range(floors):
        for c in layer(2 * walls + j):
            style, seq = (c >> 20) & 0x3F, (c >> 8) & 0xFF
            if c and not c & HIDDEN and not (style == 30 and seq in (0, 1)):   # pd2_25d_stage.hidden_floor
                yield 0, style, seq


def dt1_tiles(data: bytes) -> dict:
    """{(orientation, style, sequence): (direction, height, width)} of a .dt1, the first tile of each key."""
    count, ptr = struct.unpack_from("<ii", data, 0x10C)
    out = {}
    for i in range(count if ptr + count * TILE <= len(data) else 0):
        d, h, w = struct.unpack_from("<i4xii", data, ptr + i * TILE)
        out.setdefault(struct.unpack_from("<iii", data, ptr + i * TILE + 20), (d, h, w))
    return out


def blank_dt1(tiles: dict, base: bytes = b"") -> bytes:
    """A DT1 of base's tiles (headers and pixel data as they are) and a zero-block tile per key of tiles:
    {(orientation, style, sequence): (direction, height, width)}, keys sorted."""
    old = []
    if base:
        count, ptr = struct.unpack_from("<ii", base, 0x10C)
        old = [base[ptr + i * TILE:ptr + (i + 1) * TILE] for i in range(count)]
    at = HEADER + TILE * (len(old) + len(tiles))
    head = bytearray(base[:HEADER] or struct.pack("<ii", 7, 6) + bytes(HEADER - 8))
    struct.pack_into("<ii", head, 0x10C, len(old) + len(tiles), HEADER)
    table, body = bytearray(), bytearray()
    for h in old:
        h = bytearray(h)
        bptr, blen = struct.unpack_from("<ii", h, 72)
        struct.pack_into("<i", h, 72, at + len(body))   # block offsets are relative to it, so they hold
        body += base[bptr:bptr + blen]
        table += h
    for (orient, main, sub), (d, h, w) in sorted(tiles.items()):
        t = bytearray(TILE)
        struct.pack_into("<i4xiii", t, 0, d, h, w, 0)
        struct.pack_into("<iiii", t, 20, orient, main, sub, 0)   # rarity 0, as stock blanks: never drawn over a real variant
        struct.pack_into("<iii", t, 72, at + len(body), 0, 0)    # no blocks: nothing drawn, every sub-tile walkable
        table += t
    return bytes(head + table + body)


def read_rows(path: Path):
    lines = path.read_bytes().decode("latin1").split("\r\n")
    head = lines[0].split("\t")
    return lines, head, [dict(zip(head, ln.split("\t"))) for ln in lines[1:] if ln]


def plan(d2r: Path):
    """-> ({type id: {key: template}}, {type id: File column}, {pd2r25d preset LevelId: new Dt1Mask}). A key a File of
    the row holds but the preset's mask skips (market2: CliffMesa's mesa floors) gets that File's bit, not a blank: a
    blank would race the real tile in every preset that loads both."""
    ex = DATA / "global" / "excel"
    _, _, levels = read_rows(ex / "levels.txt")
    _, _, types = read_rows(ex / "lvltypes.txt")
    _, _, prest = read_rows(ex / "lvlprest.txt")
    level_type = {r["Id"]: r["LevelType"] for r in levels}
    types = {r["Id"]: r for r in types}
    mod = {p.relative_to(DATA / "global" / "tiles").as_posix().lower(): p for p in (DATA / "global" / "tiles").rglob("*.dt1")}
    stock = {p.relative_to(d2r / "data" / "global" / "tiles").as_posix().lower(): p
             for p in (d2r / "data" / "global" / "tiles").rglob("*.dt1")}
    rows = {}   # type id: ({File column: {key: template}}, blank File column or None)

    def row(t):
        if t not in rows:
            r, own = types[t], (BLANK % t).lower()
            files = {i: r[f"File {i}"].replace("\\", "/") for i in range(1, 33) if r[f"File {i}"] not in ("0", "")}
            tiles = {}
            for i, f in files.items():
                if f.lower() == own:
                    f = CARRIER.get(t)
                p = f and (stock.get(f.lower()) or mod.get(f.lower()))
                if f and p is None:
                    raise SystemExit(f"type {t}: File {i} {f} is in neither files/data nor {d2r}")
                if p:
                    tiles[i] = dt1_tiles(p.read_bytes())
            col = next((i for i, f in files.items() if f.lower() == own), None) or next(
                (i for i in range(1, 32) if i not in files), None) or next(
                (i for i, f in files.items() if f.lower() == CARRIER.get(t, "").lower()), None)
            rows[t] = tiles, col
        return rows[t]

    blanks, cols, masks = {}, {}, {}
    for pr in prest:
        ds1s = [f for f in (pr.get(f"File{k}", "") for k in range(1, 7))
                if f.lower().startswith("pd2r25d/") and (DATA / "global" / "tiles" / f).is_file()]
        if not pr["LevelId"].isdigit() or not ds1s:
            continue
        t, mask = level_type[pr["LevelId"]], int(pr["Dt1Mask"])
        tiles, col = row(t)
        keys = set().union(*(ds1_cells((DATA / "global" / "tiles" / f).read_bytes()) for f in ds1s))
        # the HD map art looks most maps up by 6 bits of the sequence (pd2_25d_stage.SEQUENCE_BYTE_MAPS): blanks for those too
        keys |= {(o, style, seq & 0x3F) for o, style, seq in keys}
        have = {k for i in tiles if mask >> (i - 1) & 1 for k in tiles[i]}
        for k in sorted(keys - have):
            # a File that also holds keys the DS1 already resolves would mix its variants in (FallenGardens' floor and
            # town/ground.dt1): such a key takes a blank instead
            held = [i for i in sorted(tiles) if k in tiles[i] and not set(tiles[i]) & have & keys]
            if held:
                mask |= 1 << (held[0] - 1)
                continue
            if col is None:
                raise SystemExit(f"type {t}: no free File column for its blank tiles")
            tpl = next((v for i in sorted(tiles) for kk, v in tiles[i].items() if kk[0] == k[0]), (3, 0, 0))
            blanks.setdefault(t, {})[k] = tpl
            cols[t] = col
            mask |= 1 << (col - 1)
        if mask != int(pr["Dt1Mask"]):
            masks[pr["LevelId"]] = mask
    return blanks, cols, masks


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--d2r", type=Path, required=True)
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args(argv)
    need, cols, masks = plan(a.d2r)
    writes = {}

    def edit(name, change):
        path = DATA / "global" / "excel" / name
        lines, head, _ = read_rows(path)
        for i, ln in enumerate(lines[1:], 1):
            cells = ln.split(TAB)
            if len(cells) > 1 and change(dict(zip(head, cells)), cells, head):
                lines[i] = TAB.join(cells)
        writes[path] = CRLF.join(lines).encode("latin1")

    def mask(r, cells, head):
        if r["LevelId"] in masks:
            cells[head.index("Dt1Mask")] = str(masks[r["LevelId"]])
            return True

    def file_col(r, cells, head):
        if r["Id"] in cols:
            cells[head.index(f"File {cols[r['Id']]}")] = BLANK % r["Id"]
            return True

    edit("lvlprest.txt", mask)
    edit("lvltypes.txt", file_col)
    for t, tiles in need.items():
        writes[DATA / "global" / "tiles" / (BLANK % t)] = blank_dt1(
            tiles, (a.d2r / "data" / "global" / "tiles" / CARRIER[t].lower()).read_bytes() if t in CARRIER else b"")
        print(f"type {t}: {len(tiles)} blank tiles, File {cols[t]}")
    stale = [p for p, b in writes.items() if not p.is_file() or p.read_bytes() != b]
    stale += [p for p in (DATA / "global" / "tiles" / "PD2assets").glob("pd2r_blank_*.dt1") if p not in writes]
    if a.check:
        for p in stale:
            print("out of date:", p.relative_to(ROOT))
        return 1 if stale else 0
    for p in stale:
        if p in writes:
            p.write_bytes(writes[p])
        else:
            p.unlink()
    return 0


if __name__ == "__main__":
    sys.exit(main())
