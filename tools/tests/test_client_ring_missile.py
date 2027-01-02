"""#4134: D2R's client function 25 (95032 0x220140) asserts that the skill has a cltmissilea to draw its ring with."""
import unittest

import data_tables


class ClientRingMissile(unittest.TestCase):
    def test_every_ring_skill_has_its_missile(self):
        data_tables.need(self)
        missing = [r["skill"] for r in data_tables.rows("skills")
                   if "25" in (r["cltdofunc"], r["ItemCltEffect"]) and not r["cltmissilea"]]
        self.assertEqual(missing, [])


if __name__ == "__main__":
    unittest.main()
