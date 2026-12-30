"""tools/native_lava.py: the flow field and its encoding, on a made-up lake (no game data)."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
try:
    import numpy as np
    import native_lava as nl
except (ImportError, ValueError) as e:   # a hosted runner may lack one of them
    raise unittest.SkipTest(f"native_lava needs numpy, scipy and the toolkit: {e}")


class FlowTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.land = np.zeros((160, 160), bool)
        cls.land[60:100, 40:120] = True      # an island with a closed pool in it
        cls.land[70:90, 60:100] = False
        cls.v = nl.flow(cls.land)

    def test_runs_along_banks_and_never_into_land(self):
        self.assertFalse(self.v[self.land].any())
        along, across = abs(self.v[58, 60:100, 0]), abs(self.v[58, 60:100, 1])
        self.assertGreater(along.min(), 0.3)
        self.assertLess(across.max(), 0.25 * along.min())

    def test_pool_circulates_and_is_still_in_the_middle(self):
        self.assertLess(self.v[72, 80, 0] * self.v[87, 80, 0], 0)
        self.assertLess(np.hypot(*self.v[80, 80]), 0.2 * np.hypot(*self.v[72, 80]))

    def test_no_divergence_and_bounded(self):
        div = np.gradient(self.v[..., 0], axis=1) + np.gradient(self.v[..., 1], axis=0)
        self.assertLess(abs(div[5:50, 5:155]).max(), 1e-3)
        self.assertLessEqual(np.hypot(self.v[..., 0], self.v[..., 1]).max(), 0.951)

    def test_pixels_give_the_shader_the_same_direction(self):
        f = nl.flow_pixels(self.v)[..., :2] / 127.5 - 1
        turned = np.dstack([-f[..., 1], f[..., 0]])     # ps_lava_p with LavaFlowDirection at a right angle
        self.assertLess(abs(turned - self.v).max(), 0.005)

    def test_lava_quads_are_found_by_uv(self):
        uv = np.array([(84, 4), (164, 44), (84, 84), (252, 4), (332, 44), (252, 84)], float)
        got = nl.lava_tris(uv, np.array([(0, 1, 2), (3, 4, 5)]), [(4, 4, 164, 83)])
        self.assertEqual(got.tolist(), [True, False])


class BankTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        z, x = np.mgrid[0:700, 0:700]
        cls.land = np.hypot(x - 350, z - 350) > 250                         # a lake 156 units wide
        cls.land |= np.hypot(x - 350, z - 350) < 60                         # with an island
        cls.land[20:60, 20:60] = cls.land[640:643, 100:600] = False         # a pool of 12.5 units and a channel of 1
        cls.shape = nl.bank_shape(cls.land, ~cls.land, 0.8)

    def test_bank_leaves_every_pool_its_lava(self):
        pos, (a, _, _) = self.shape["pos"], self.shape["steps"].T
        self.assertLessEqual(pos[..., 1].max(), -0.05)
        self.assertAlmostEqual(pos[a, 3, 1].min(), -0.8, places=5)
        lean = np.hypot(*(pos[a, 3] - pos[a, 1])[:, ::2].T)
        self.assertLessEqual(lean.max(), nl.BANK_WIDTH + 1e-6)
        again = nl.bank_shape(self.land, ~self.land, 0.8)
        self.assertTrue(all((self.shape[k] == again[k]).all() for k in again))
        old = ~self.land
        new = old & ~nl.behind(self.shape, 700)
        self.assertTrue(nl.footprint(old, new))
        self.assertLess((old & ~new).sum(), 0.04 * old.sum())
        self.assertGreater((old & ~new).sum(), 0.01 * old.sum())
        new[20:28, 20:60] = False
        self.assertFalse(nl.footprint(old, new))                            # one small pool a fifth gone

    def test_bank_goes_on_through_a_narrow_bay(self):
        z, x = np.mgrid[0:400, 0:400]
        along, across = x + z, x - z                                        # the view runs down `along`
        lake = (along > 300) & (along < 600) & (abs(across) < 150)
        bay = (along > 288) & (along <= 300) & (abs(across) < 6)            # 2.6 units wide, 2.6 deep
        shape = nl.bank_shape(~(lake | bay), lake | bay, 0.8)
        hidden = nl.behind(shape, 400) & (lake | bay)
        deep = [hidden[abs(across - k) < 1].sum() for k in range(-40, 41, 2)]
        self.assertGreater(min(deep), 0.7 * np.median(deep))                # no gap at the bay or its walls
        self.assertTrue(hidden[bay & (along < 292)].all())                  # its back has a bank of its own
        ends = [hidden[abs(across - k) < 3].sum() / 5 for k in (-147, 147)]
        self.assertLess(max(ends), 0.75 * np.median(deep))                 # and the bank runs out where the shore turns away

    def test_outline_keeps_its_teeth_and_points_out(self):
        teeth = np.zeros((100, 100), bool)
        teeth[20:80, 20:80] = True
        teeth[40:44, 80:90] = True
        line, = nl.outlines(teeth)
        self.assertGreater(line[:, 0].max(), 87)
        d = np.roll(line, -1, 0) - line
        out = np.stack([-d[:, 1], d[:, 0]], 1)
        self.assertGreater(((line - line.mean(0)) * out).sum(1).mean(), 0)

    def test_quads_face_up(self):
        points, tris = nl.quads(np.array([[(0, 0)], [(1, 0)], [(1, 1)], [(0, 1)]]))
        p = np.c_[points[:, 0], 0 * points[:, 0], points[:, 1]]
        up = np.cross(p[tris[:, 1]] - p[tris[:, 0]], p[tris[:, 2]] - p[tris[:, 0]])[:, 1]
        self.assertEqual(up.tolist(), [1, 1])


class TrimTests(unittest.TestCase):
    def test_only_lava_paint_at_open_lava_is_cut(self):
        tile = np.zeros((80, 160, 4), int)
        tile[nl.DIAMOND] = (20, 12, 8, 255)
        tile[60:] = 0                                           # open lava below
        tile[54:60][nl.DIAMOND[54:60]] = (240, 160, 30, 255)    # its painted rim
        tile[20:24, 70:90] = (240, 160, 30, 255)                # a lava crack inland
        tile[50:54][nl.DIAMOND[50:54]] = (200, 30, 10, 255)     # red-lit rock
        cell = (nl.DIAMOND & (tile[..., 3] < 128), nl.painted_lava(tile))
        solid = (np.zeros_like(nl.DIAMOND), np.zeros_like(nl.DIAMOND))
        rim = nl.shore_rim([solid] * 4 + [cell] + [solid] * 4)
        want = nl.DIAMOND & (np.arange(80)[:, None] >= 54) & (np.arange(80)[:, None] < 60)
        self.assertTrue((rim == want)[:, 45:115].all())     # farther out the rim is over RIM from open lava
        self.assertFalse((rim & ~want).any())

    def test_outline_triangles_cover_a_region_with_a_hole(self):
        keep = np.ones((40, 40), bool)
        keep[15:25, 12:30] = False
        tris = nl.outline_tris(keep, keep)
        self.assertAlmostEqual(sum(map(nl.area, tris)), keep.sum(), delta=20)
        self.assertTrue(all(nl.area(t) > 0 for t in tris))
        ragged = np.add.outer(np.arange(60), np.arange(60)) % 7 > 0     # a border of teeth around a hole
        ragged[4:56, 4:56] = True
        ragged[25:35, 20:40] = False
        tris = nl.outline_tris(ragged, ragged, 1.5)
        for x, y in np.stack(np.meshgrid(np.arange(8, 52, 0.25) + 0.01, (10.3, 15.2, 45.4)), -1).reshape(-1, 2):    # no crack
            self.assertTrue(any(min(nl.area((t[i - 1], t[i], (x, y))) for i in range(3)) >= -1e-9 for t in tris), (x, y))
        square = np.array([(0, 0), (10, 0), (10, 10), (0, 10)], float)
        self.assertEqual(len(nl.clip(np.array([(5, 5), (6, 5), (5, 6)], float), square)), 3)
        self.assertEqual(nl.clip(np.array([(15, 5), (16, 5), (15, 6)], float), square), [])


if __name__ == "__main__":
    unittest.main()
