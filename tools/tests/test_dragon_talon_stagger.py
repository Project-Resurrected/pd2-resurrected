"""#3894: the chance that Dragon Talon's last kick staggers sits where the game reads it."""
import re
import unittest
from pathlib import Path

import data_tables

RULE = Path(__file__).resolve().parents[2] / "plugin/core-rules/skill/dragon_talon_kick.cpp"
CALC1 = 0x190  # the skill record's calc1; four bytes per calc


class DragonTalonStagger(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.row = next(r for r in data_tables.rows("skills") if r["skill"] == "Dragon Talon")

    def test_the_chances_are_pd2s(self):
        self.assertEqual([self.row[f"Param{i}"] for i in (3, 4, 5, 6)], ["25", "50", "25", "99"])
        self.assertEqual(self.row["calc3"], "dm56")  # bosses
        self.assertEqual(self.row["calc4"], "dm56")  # players and mercenaries

    def test_unique_monsters_do_not_use_the_damage(self):
        patch = re.search(r"Calc2\[\] = \{(\w+), (\w+)\}, Calc5\[\] = \{(\w+), (\w+)\}", RULE.read_text(encoding="utf-8"))
        self.assertIsNotNone(patch)
        low, high, new_low, new_high = (int(x, 16) for x in patch.groups())
        self.assertEqual((low + high * 256 - CALC1) // 4 + 1, 2)
        column = f"calc{(new_low + new_high * 256 - CALC1) // 4 + 1}"
        self.assertIn("ln12", self.row["calc2"])  # the kick's damage%
        self.assertEqual(self.row[column], "dm34")


if __name__ == "__main__":
    unittest.main()
