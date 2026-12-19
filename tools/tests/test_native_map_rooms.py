"""#3504: rooms a player can make in a native map level."""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import native_map_rooms as N  # noqa: E402
import pd2_blank_tiles as B  # noqa: E402

OPEN, WALL = (0, 1, 0), (0, 1, 1)   # floor keys: walkable, every sub-tile blocked


def dt1() -> dict:
    data = bytearray(B.blank_dt1({OPEN: (3, 0, 0), WALL: (3, 0, 0)}))
    data[B.HEADER + B.TILE + 40:B.HEADER + B.TILE + 65] = bytes([1] * 25)   # WALL sorts second
    blocks = {}
    N.dt1_blocks(bytes(data), blocks)
    return blocks


def ds1(width: int, height: int, floor: dict, no_walk=()) -> bytes:
    """A version 18 DS1 of one wall and one floor layer; floor {(x, y): (style, sequence)}, no files or objects."""
    n = width * height
    cells = [0] * n
    for (x, y), (style, seq) in floor.items():
        cells[y * width + x] = style << 20 | seq << 8 | 1 | (N.NO_WALK if (x, y) in no_walk else 0)
    return (struct.pack("<5i", 18, width - 1, height - 1, 0, 0) + struct.pack("<i", 0) + struct.pack("<2i", 1, 1)
            + bytes(8 * n) + struct.pack(f"<{n}I", *cells) + bytes(4 * n) + struct.pack("<i", 0))


class NativeMapRooms(unittest.TestCase):
    def test_only_rooms_holding_a_walkable_area_count(self):
        blocks = dt1()
        self.assertEqual(blocks[WALL], (1 << 25) - 1)
        # 4 x 1 rooms; the first all walkable floor
        walk = {(x, y): OPEN[1:] for x in range(8) for y in range(8)}
        self.assertEqual(N.ds1_rooms(ds1(32, 8, walk), blocks), (4, 1, {(0, 0)}))
        # fully blocked floor: none; a stray walkable cell beside a room-sized area is dropped
        self.assertEqual(N.ds1_rooms(ds1(32, 8, {k: WALL[1:] for k in walk}), blocks), (4, 1, set()))
        self.assertEqual(N.ds1_rooms(ds1(32, 8, {**walk, (31, 0): OPEN[1:]}), blocks), (4, 1, {(0, 0)}))
        # a walkable tile on a cell with the DS1 no-walk bit (Phlegethon's lava) is not walkable
        lava = {(x, y): OPEN[1:] for x in range(8, 32) for y in range(8)}
        self.assertEqual(N.ds1_rooms(ds1(32, 8, {**walk, **lava}, no_walk=set(lava)), blocks), (4, 1, {(0, 0)}))

    def test_a_small_map_keeps_its_largest_area(self):
        self.assertEqual(N.ds1_rooms(ds1(32, 8, {(0, 0): OPEN[1:]}), dt1()), (4, 1, {(0, 0)}))

    def test_header_has_a_bit_set_per_file(self):
        text = N.header({177: (4, [(32, 32, {(0, 0), (1, 1)}), (32, 32, set())])}).decode()
        self.assertIn("constexpr uint64_t Rooms177_0[] = {0x200000001, " + ", ".join(["0x0"] * 15) + "};", text)
        self.assertIn("\t{177, 4, 0, 32, 32, 2, Rooms177_0},", text)
        self.assertIn("\t{177, 4, 1, 32, 32, 0, Rooms177_1},", text)


if __name__ == "__main__":
    unittest.main()
