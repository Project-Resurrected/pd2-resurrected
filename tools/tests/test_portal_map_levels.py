"""core-rules' red portal quest check (skill/portal_travel.cpp IsMapLevel) covers every map level that asks for a quest."""
import re
import unittest
from pathlib import Path

from data_tables import committed_csv_rows as rows

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "plugin" / "core-rules" / "skill" / "portal_travel.cpp"


class PortalMapLevels(unittest.TestCase):
    def test_every_map_with_a_quest_flag_is_checked(self):
        # #3726: the range was in PD2's ids, so 21 of our maps let a guest in without Rite of Passage
        body = re.search(r"auto IsMapLevel\(int32_t level\) noexcept -> bool \{\s*return ([^;]+);", SOURCE.read_text("utf-8"))
        self.assertIsNotNone(body)
        expression = body.group(1).replace("&&", "and").replace("||", "or")
        self.assertRegex(expression, r"^(level|and|or|[<>=() \d])+$")
        checked = {level for level in range(256) if eval(expression, {"level": level})}
        # D2R's own levels end at 137 (Colossal Summit); their quest flags are for the act portals
        ids = [int(r["Id"]) for r in rows("levels") if r["Id"].isdigit()]
        flagged = {int(r["Id"]) for r in rows("levels") if r["Id"].isdigit() and int(r["Id"]) > 137
                   and int(r["QuestFlagEx"] or 0)}
        self.assertTrue(flagged)
        self.assertEqual(sorted(flagged - checked), [])
        # and no more than the shipped PD2 block (docs/features/map-system.md)
        self.assertEqual(checked, set(range(170, max(ids) + 1)))


if __name__ == "__main__":
    unittest.main()
