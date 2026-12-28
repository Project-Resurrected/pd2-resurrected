"""#3702: a Hydra's end effect goes by its base (plugin/core-rules/skill/hydra_end.cpp): overlay = base row - 173."""
import unittest

import data_tables

FIRST_OVERLAY = 173  # D2R's client subtracts this from the monster's row number


class HydraEnd(unittest.TestCase):
    def test_every_hydra_base_gives_a_hydra_end_overlay(self):
        data_tables.need(self)
        # both tables count rows as D2R does: an Expansion row has no number
        monsters = [row for row in data_tables.rows("monstats") if row["Id"] != "Expansion"]
        overlays = [row["overlay"] for row in data_tables.rows("overlay") if row["overlay"] != "Expansion"]
        number = {row["Id"]: i for i, row in enumerate(monsters)}
        ends = {row["Id"]: overlays[number[row["BaseId"]] - FIRST_OVERLAY] for row in monsters
                if row["BaseId"] in ("hydra1", "hydra2", "hydra3")}
        self.assertEqual(ends, {"hydra1": "hydra_end1", "hydra2": "hydra_end2", "hydra3": "hydra_end3",
                                "monhydra1": "hydra_end1", "monhydra2": "hydra_end2", "monhydra3": "hydra_end3"})


if __name__ == "__main__":
    unittest.main()
