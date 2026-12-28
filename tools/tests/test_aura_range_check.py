"""#3707: plugin/core-rules/skill/aura_range_check.cpp skips D2R's distance scale for the damage auras D2R does not list, so
none of them may have one (Param6)."""
import unittest

import data_tables

LISTED = {102, 114, 118, 119, 365, 368, 369}  # the skill ids in D2R's code (3.4 0x560fe1)


class AuraRangeCheck(unittest.TestCase):
    def test_an_aura_d2r_does_not_list_has_no_distance_scale(self):
        data_tables.need(self)
        skills = [row for row in data_tables.rows("skills") if row["skill"] != "Expansion"]
        others = {row["skill"]: row["Param6"] for i, row in enumerate(skills)
                  if row["srvdofunc"] in ("66", "81") and row["EMin"] not in ("", "0") and i not in LISTED}
        self.assertIn("Holy Fire Fire Golem", others)
        self.assertEqual({name: scale for name, scale in others.items() if scale not in ("", "0")}, {})


if __name__ == "__main__":
    unittest.main()
