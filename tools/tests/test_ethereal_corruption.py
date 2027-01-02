"""#4193: an ethereal weapon or armor that a corruption turns into a rare stays ethereal, as in PD2. Each "destroyed
(rare)" row of that gear has a copy right before it that takes only ethereal items and makes an ethereal rare; the first
row that matches wins, so a plain item goes on to the row it always had."""
import unittest

import data_tables

GEAR = {"weap", "armo", "tors", "helm", "shld", "boot", "glov", "belt"}
OWN = {"description", "input 1", "output"}  # the cells in which a copy differs from its row


def tokens(cell):
    return cell.strip('"').split(",")


class EtherealCorruption(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.rows = [r for r in data_tables.rows("cubemain") if r["enabled"] == "1"]

    def corruptions(self):
        """[(index, row)] of the rows a Worldstone Shard's roll picks from."""
        return [(i, r) for i, r in enumerate(self.rows)
                if r["op"] == "16" and r["param"] == "414" and tokens(r["input 2"])[0] in ("wss", "cwss")]

    def test_each_rare_row_of_weapons_and_armor_has_an_ethereal_copy_before_it(self):
        plain = [(i, r) for i, r in self.corruptions()
                 if tokens(r["output"]) == ["usetype", "rar"] and tokens(r["input 1"])[0] in GEAR]
        self.assertEqual(len(plain), 23)
        for i, row in plain:
            copy = self.rows[i - 1]
            with self.subTest(row=row["input 1"]):
                self.assertEqual(tokens(copy["input 1"]), [*tokens(row["input 1"]), "eth"])
                self.assertEqual(tokens(copy["output"]), ["usetype", "rar", "eth"])
                self.assertEqual({k: v for k, v in copy.items() if k not in OWN}, {k: v for k, v in row.items() if k not in OWN})

    def test_only_an_ethereal_item_makes_an_ethereal_one(self):
        made = [r for _, r in self.corruptions() if "eth" in tokens(r["output"])]
        asked = [r for _, r in self.corruptions() if "eth" in tokens(r["input 1"])]
        self.assertEqual(len(made), 23)
        self.assertEqual(made, asked)


if __name__ == "__main__":
    unittest.main()
