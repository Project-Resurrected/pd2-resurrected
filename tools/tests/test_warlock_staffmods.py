"""#3709: the Warlock's items use D2R's own staffmod roll (plugin/core-rules/loot_rules.cpp). It walks as many skill ids as
the class has skills, from the class's first one, and never checks the class, so a helper skill in that range with a
required level of 1-30 can roll. Such a skill has no description, and D2R asserts when it draws the item's text."""
import unittest

import data_tables


class WarlockStaffmods(unittest.TestCase):
    def test_no_other_skill_can_roll_in_the_warlocks_range(self):
        data_tables.need(self)
        skills = [row for row in data_tables.rows("skills") if row["skill"] != "Expansion"]
        own = [i for i, row in enumerate(skills) if row["charclass"] == "war"]
        self.assertGreaterEqual(len(own), 30)
        rolls = {skills[i]["skill"]: skills[i]["reqlevel"] for i in range(own[0], own[0] + len(own))
                 if skills[i]["charclass"] != "war" and 1 <= int(skills[i]["reqlevel"] or 0) <= 30}
        self.assertEqual(rolls, {})


if __name__ == "__main__":
    unittest.main()
