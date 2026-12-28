"""#3847: `?:` binds tighter than `+` in the game's formulas, so a sum after `:` needs brackets."""
import re
import unittest

import data_tables


class DenmotherWolves(unittest.TestCase):
    def test_no_wolves_covers_the_extra_wolves(self):
        data_tables.need(self)
        seen = 0
        for r in data_tables.rows("skills"):
            if "no_wolves" in r["petmax"]:
                rest = r["petmax"].split(" : ", 1)[1]
                bare = re.sub(r"\([^()]*\)", "", re.sub(r"\([^()]*\)", "", re.sub(r"\([^()]*\)", "", rest)))
                self.assertNotRegex(bare, r"[-+*/]", (r["skill"], r["petmax"]))
                seen += 1
        self.assertEqual(seen, 2)  # Summon Spirit Wolf, Summon Fenris


if __name__ == "__main__":
    unittest.main()
