"""#4119: the character screen counts Javelin and Spear Mastery for thrown javelins (plugin/core-ui/descdam_lines.cpp). D2R's
lines for thrown weapons add a mastery only to a unit in state 78, which only the Barbarian's mastery sets."""
import re
import unittest
from pathlib import Path

import data_tables

ROOT = Path(__file__).resolve().parents[2]
STATE_IN_D2R = 78  # mov edx,4Eh before the state test in both of D2R's throw fills (0x28e140, 0x281290)
THROW_LINES = {"3", "4", "21", "22"}


class ThrowMasteryLine(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)

    def test_the_javelin_mastery_sits_on_a_state_d2r_does_not_test(self):
        states = {row["state"]: number for number, row in enumerate(data_tables.rows("states"))}
        givers = {row["skill"]: states[row["passivestate"]] for row in data_tables.rows("skills")
                  if "passive_mastery_throw_dmg" in [row[f"passivestat{i}"] for i in range(1, 15) if f"passivestat{i}" in row]}
        self.assertEqual(givers["Throwing Mastery"], STATE_IN_D2R)
        self.assertNotEqual(givers["Impale"], STATE_IN_D2R)

    def test_every_thrown_javelin_skill_uses_a_patched_line(self):
        lines = {row["skilldesc"]: row["descdam"] for row in data_tables.rows("skilldesc")}
        javelins = [row["skilldesc"] for row in data_tables.rows("skills")
                    if row["charclass"] == "ama" and row["itypea1"] == "jave" and row["range"] == "rng"]
        self.assertEqual(len(javelins), 4)
        for skill in javelins:
            self.assertIn(lines[skill], THROW_LINES, skill)

    def test_core_ui_removes_both_state_tests(self):
        source = (ROOT / "plugin" / "core-ui" / "descdam_lines.cpp").read_text(encoding="utf-8")
        gates = re.findall(r'"(ba 4e 00 00 00 [^"]* 74 1[68])", (\d+), \{0x74, 0x1[68]\}', source)
        self.assertEqual(len(gates), 2)
        for pattern, jump in gates:
            self.assertEqual(pattern.split()[int(jump)], "74")
        self.assertIn("const bool masteries = CountThrowMasteries(context);", source)


if __name__ == "__main__":
    unittest.main()
