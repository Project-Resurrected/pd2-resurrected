"""#3959: D2R lets go of a held mouse button when the monster under it dies, unless the skill in use has
KeepCursorStateOnKill (client 0x1a4150, build 93847). PD2 has no such column, so the attack skills it adds need the value
D2R gives its own skill of the same kind."""
import unittest

import data_tables

# PD2's skill: D2R's skill of the same kind
ATTACKS = {"Ice Barrage": "Ice Bolt", "Combustion": "Nova", "Holy Light": "Holy Bolt", "Holy Nova": "Nova",
           "Split Throw": "Double Throw"}


class HeldButtonSkills(unittest.TestCase):
    def test_pd2s_attack_skills_keep_the_button_held(self):
        data_tables.need(self)
        keep = {row["skill"]: row["KeepCursorStateOnKill"] for row in data_tables.rows("skills")}
        for skill, twin in ATTACKS.items():
            with self.subTest(skill=skill):
                self.assertEqual((keep[twin], keep[skill]), ("1", "1"))


if __name__ == "__main__":
    unittest.main()
