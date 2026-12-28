"""PD2's maker of a named unique (0x103841d0) ignores the game's dropped-uniques mask; D2R's unique roll does not (#3820).
The map event's Gheed and Iskatu's facet use that maker, so both hold the row's bit off while D2R makes the item.
DroppedUniqueHold itself: plugin/tests/dropped_unique_check.cpp."""
import re
import unittest
from pathlib import Path

MAPS = Path(__file__).resolve().parents[2] / "plugin/core-events/maps"


class DroppedUniques(unittest.TestCase):
    def test_gheeds_stock(self):
        text = (MAPS / "gheed_store.cpp").read_text("utf-8")
        body = re.search(r"^auto MakeUnique\(.*?^}", text, re.M | re.S).group(0)
        self.assertRegex(body, r"DroppedUniqueHold hold \{game, row\};[\s\S]*g_maker\(")

    def test_iskatus_facet(self):
        text = (MAPS / "native_unique.cpp").read_text("utf-8")
        branch = re.search(r"if \(monsterClass == Iskatu\) \{.*?\} else", text, re.S).group(0)
        self.assertRegex(branch, r"DroppedUniqueHold hold \{game, facet\};[\s\S]*Drop\(game, monster, Jewel, QualityUnique, facet\);")


if __name__ == "__main__":
    unittest.main()
