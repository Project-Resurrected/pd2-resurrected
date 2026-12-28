"""D2R's world event Diablo Clone is off (docs/features/d2r-only-content.md, #3873): a sold item with a `diablocloneweight`
starts it, so no item may have one."""
import unittest

import data_tables as D


class CloneEventOff(unittest.TestCase):
    def test_no_item_has_a_clone_weight(self):
        D.need(self)
        for table in ("uniqueitems", "setitems", "weapons", "armor", "misc"):
            with self.subTest(table=table):
                rows = D.rows(table)
                self.assertIn("diablocloneweight", rows[0])
                self.assertEqual([next(iter(r.values())) for r in rows if r["diablocloneweight"] not in ("", "0")], [])


if __name__ == "__main__":
    unittest.main()
