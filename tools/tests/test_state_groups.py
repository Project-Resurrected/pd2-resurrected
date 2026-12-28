"""#3837: two states of one states.txt group cannot be on a unit together, so PD2's groups and D2R's must not share a number."""
import unittest
from collections import defaultdict

import data_tables

SHARE = [{"holyshield", "holysword"}, {"bonearmor"}, {"markbear"}, {"markwolf"}]


class StateGroups(unittest.TestCase):
    def test_the_marks_of_metamorphosis_push_nothing_off(self):
        data_tables.need(self)
        groups = defaultdict(set)
        for r in data_tables.rows("states"):
            if r["group"] not in ("", "0"):
                groups[r["group"]].add(r["state"])
        for states in SHARE:
            self.assertIn(states, list(groups.values()))


if __name__ == "__main__":
    unittest.main()
