"""The plugins' ItemStatCostRows (common/pd2_engine.h) is the row count of itemstatcost.txt: the map stack compare reads stats 0..rows-1 (#1326)."""
import re
import unittest
from pathlib import Path

import data_tables

ROOT = Path(__file__).resolve().parents[2]


class ItemStatCostRows(unittest.TestCase):
    def test_noexp_is_an_append_only_character_save_bit(self):
        data_tables.need(self)
        rows = data_tables.rows("itemstatcost")
        source = (ROOT / "plugin/core-rules/skill/noexp.cpp").read_text(encoding="utf-8")
        stat = int(re.search(r"NoExpStat\s*=\s*(\d+)", source).group(1))
        self.assertEqual([i for i, row in enumerate(rows) if row["Stat"] == "pd2r_noexp"], [stat])
        self.assertEqual([row["Stat"] for row in rows if row["*ID"] == str(stat)], ["pd2r_noexp"])
        self.assertEqual((rows[stat]["Saved"], rows[stat]["CSvBits"]), ("1", "1"))

    def test_unique_items_show_their_pierce_and_mastery_stats(self):  # #3747: the magic resistance one had no text
        data_tables.need(self)
        stats = {r["Stat"]: r for r in data_tables.rows("itemstatcost")}
        given = {r["code"]: r["stat1"] for r in data_tables.rows("properties")}
        used = {given.get(r[f"prop{i}"], "") for r in data_tables.rows("uniqueitems") if r["spawnable"] == "1" for i in range(1, 13)}
        shown = sorted(s for s in used if re.fullmatch(r"passive_\w+_(pierce|mastery)", s))
        self.assertIn("passive_mag_pierce", shown)
        self.assertEqual([s for s in shown if not (stats[s]["descfunc"] and stats[s]["descstrpos"])], [])

    def test_constant_matches_table(self):
        data_tables.need(self)
        header = (ROOT / "plugin/common/pd2_engine.h").read_text(encoding="utf-8")
        constant = int(re.search(r"ItemStatCostRows\s*=\s*(\d+)", header).group(1))
        self.assertEqual(constant, len(data_tables.rows("itemstatcost")))


if __name__ == "__main__":
    unittest.main()
