"""D2R's unique roll skips a unique whose level is above the item's, so every unique an uber boss's death names must be
dropped at its own level or higher (#3791)."""
import re
import unittest
from pathlib import Path

import data_tables

EVENTS = Path(__file__).resolve().parents[2] / "plugin/core-events"


class UberUniqueLevels(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.uniques = [r for r in data_tables.rows("uniqueitems") if r["index"] != "Expansion"]

    def check(self, code, row, level):
        unique = self.uniques[row]
        with self.subTest(unique["index"]):
            self.assertEqual(unique["code"], code)
            self.assertLessEqual(int(unique["lvl"]), level)

    def test_rathma(self):
        text = (EVENTS / "rathma.cpp").read_text("utf-8")
        rows = re.findall(r'MakeItemCode\("(\w+)"\), (\d+)\}', text)
        self.assertEqual(len(rows), 3)
        name = re.search(r"Drop\(game, monster, u\.code, QualityUnique, u\.row(?:, (\w+))?\);", text).group(1) or "DropLevel"
        level = int(re.search(rf"\b{name} = (\d+)", text).group(1))
        for code, row in rows:
            self.check(code, int(row), level)

    def test_diablo_clone(self):
        text = (EVENTS / "uber_drops.cpp").read_text("utf-8")
        rows = re.findall(r'\{D2RL::Items::MakeItemCode\("(\w+)"\), (\d+), (\d+)\}', text)
        self.assertEqual(len(rows), 6)
        for code, row, level in rows:
            self.check(code, int(row), int(level))


if __name__ == "__main__":
    unittest.main()
