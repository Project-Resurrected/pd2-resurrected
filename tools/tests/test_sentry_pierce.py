"""Sentry pierce parity uses the actual shipped monster and stat rows (#3364)."""
import re
import unittest
from pathlib import Path

import data_tables as d


SRC = Path(__file__).resolve().parents[2] / "plugin/core-rules/skill/sentry_pierce.cpp"
NAMES = {
    "TrapWakeOfFire": "wakeofdestruction",
    "TrapChargedBolt": "chargeboltsentry",
    "TrapLightning": "lightningsentry",
    "TrapWakeOfInferno": "infernosentry",
    "TrapDeath": "deathsentry",
    "TrapChainLightning": "chainlightningsentry",
}


class SentryPierce(unittest.TestCase):
    def test_sentry_ids_match_summons(self):
        d.need(self)
        source = SRC.read_text(encoding="utf-8")
        ids = [row["Id"] for row in d.rows("monstats") if row["Id"] != "Expansion"]
        constants = dict(re.findall(r"(Trap\w+) = (\d+)", source))
        self.assertEqual({key: ids[int(value)] for key, value in constants.items()}, NAMES)
        self.assertEqual(
            {row["summon"] for row in d.rows("skills") if row["srvdofunc"] == "45"
             and row["charclass"] == "ass"}, set(NAMES.values()),
        )

    def test_filter_only_matches_elemental_pierce_stats(self):
        d.need(self)
        source = SRC.read_text(encoding="utf-8")
        match = re.search(r"stat >= (\d+) && stat <= (\d+)", source)
        self.assertIsNotNone(match)
        first, last = map(int, match.groups())
        stats = {int(row["*ID"]): row["Stat"] for row in d.rows("itemstatcost") if row["*ID"].isdigit()}
        self.assertEqual(
            {stats[i] for i in range(first, last + 1)},
            {f"passive_{kind}_pierce" for kind in ("fire", "ltng", "cold", "pois")},
        )


if __name__ == "__main__":
    unittest.main()
