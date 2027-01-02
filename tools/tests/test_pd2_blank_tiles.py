"""#3083/#3087: blank tiles for DS1 keys no DT1 of the level type holds."""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import pd2_blank_tiles as B  # noqa: E402


def ds1(walls, orients, floors):
    """A version 18 one-cell DS1: one wall layer, one floor layer, no files, no objects."""
    return (struct.pack("<5i", 18, 0, 0, 0, 0) + struct.pack("<i", 0) + struct.pack("<2i", 1, 1)
            + struct.pack("<4I", walls, orients, floors, 0) + struct.pack("<i", 0))


def cell(style, seq):
    return style << 20 | seq << 8


class BlankTiles(unittest.TestCase):
    def test_blank_dt1_keeps_the_base_tiles_and_adds_zero_block_ones(self):
        base = bytearray(B.blank_dt1({}))
        tile = bytearray(B.TILE)
        struct.pack_into("<i4xii", tile, 0, 3, 80, 160)
        struct.pack_into("<iiii", tile, 20, 0, 1, 2, 5)
        struct.pack_into("<iii", tile, 72, B.HEADER + B.TILE, 8, 1)
        struct.pack_into("<i", base, 0x10C, 1)
        base = bytes(base + tile + b"PIXELS!!")
        out = B.blank_dt1({(14, 40, 0): (3, 0, 0)}, base)
        self.assertEqual(B.dt1_tiles(out), {(0, 1, 2): (3, 80, 160), (14, 40, 0): (3, 0, 0)})
        bptr, blen, n = struct.unpack_from("<3i", out, B.HEADER + 72)
        self.assertEqual(out[bptr:bptr + blen], b"PIXELS!!")
        rarity, = struct.unpack_from("<i", out, B.HEADER + B.TILE + 32)
        bptr, blen, n = struct.unpack_from("<3i", out, B.HEADER + B.TILE + 72)
        self.assertEqual((rarity, blen, n, bptr), (0, 0, 0, len(out)))

    def test_ds1_cells_skip_specials_hidden_and_add_the_corner_half(self):
        self.assertEqual(set(B.ds1_cells(ds1(cell(5, 2), 3, cell(7, 1)))), {(3, 5, 2), (4, 5, 2), (0, 7, 1)})
        self.assertEqual(set(B.ds1_cells(ds1(cell(30, 11), 10, cell(30, 0)))), set())
        self.assertEqual(set(B.ds1_cells(ds1(cell(5, 2) | B.HIDDEN, 1, 0))), set())

    def test_ds1_cells_keep_the_whole_sequence_byte(self):
        # #4104: D2R looks up 2/192, not 2/0 (192 & 0x3F)
        self.assertEqual(set(B.ds1_cells(ds1(cell(1, 192), 2, cell(2, 192)))), {(2, 1, 192), (0, 2, 192)})

    def test_westmarch_loads_a_tile_for_its_cells_of_sequence_192(self):
        # #4104: no stock DT1 of its level type holds them, so they are in the blank file
        ex, tiles = B.DATA / "global" / "excel", B.DATA / "global" / "tiles"
        row = next(r for r in B.read_rows(ex / "lvltypes.txt")[2] if r["Id"] == "36")
        level = next(r for r in B.read_rows(ex / "lvlprest.txt")[2] if r["LevelId"] == "192")
        loaded = {row[f"File {i}"] for i in range(1, 33) if int(level["Dt1Mask"]) >> (i - 1) & 1}
        self.assertIn(B.BLANK % "36", loaded)
        have = B.dt1_tiles((tiles / (B.BLANK % "36")).read_bytes())
        for name in sorted({level[f"File{k}"] for k in range(1, 4)}):
            with self.subTest(name=name):
                high = {k for k in B.ds1_cells((tiles / name).read_bytes()) if k[2] >= 64}
                self.assertEqual(high, set(have))

    def test_committed_blank_files_are_named_by_their_type_and_masks_stay_31_bit(self):
        ex = B.DATA / "global" / "excel"
        _, _, types = B.read_rows(ex / "lvltypes.txt")
        named = {r[f"File {i}"]: r["Id"] for r in types for i in range(1, 33) if "pd2r_blank" in r[f"File {i}"]}
        shipped = {f"PD2assets/{p.name}" for p in (B.DATA / "global" / "tiles" / "PD2assets").glob("pd2r_blank_*.dt1")}
        self.assertEqual(set(named), shipped)
        self.assertTrue(all(f == B.BLANK % t for f, t in named.items()))
        _, _, prest = B.read_rows(ex / "lvlprest.txt")
        self.assertTrue(all(0 <= int(p["Dt1Mask"]) < 1 << 31 for p in prest if p["Dt1Mask"].isdigit()))


if __name__ == "__main__":
    unittest.main()
