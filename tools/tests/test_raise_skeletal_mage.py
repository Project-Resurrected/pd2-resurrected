"""#3764: at skill level 0 the summon code takes the mage's missile away, so its formula may never give 0."""
import unittest

import data_tables


class RaiseSkeletalMage(unittest.TestCase):
    def test_the_missile_is_at_least_level_1(self):
        data_tables.need(self)
        row = next(r for r in data_tables.rows("skills") if r["skill"] == "Raise Skeletal Mage")
        self.assertEqual(row["sumskill1"], "NecromageMissile")
        self.assertRegex(row["sumsk1calc"], r"^max\(.*,1\)$")


if __name__ == "__main__":
    unittest.main()
