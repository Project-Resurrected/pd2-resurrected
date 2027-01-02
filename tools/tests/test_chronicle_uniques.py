"""#3758: every unique the Chronicle counts can be found, else its Uniques category, and the Backlight, never completes.
#4125: and every unique that drops is counted, else D2R neither lists it nor marks it as found."""
import unittest

import data_tables


class ChronicleUniques(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.uniques = data_tables.rows("uniqueitems")
        self.counted = [r for r in self.uniques if r["code"] and r["disableChronicle"] != "1"]

    def named(self):
        """Every unique a treasure class or an enabled recipe's output names."""
        cells = [r[f"Item{i}"] for r in data_tables.rows("treasureclassex") for i in range(1, 11)]
        cells += [r[c] for r in data_tables.rows("cubemain") if r["enabled"] == "1" for c in ("output", "output b", "output c")]
        return {c.strip('"').split(",")[0].lower() for c in cells if c}

    def test_a_counted_unique_can_be_found(self):
        named = self.named()
        # Rolled from its base (spawnable, with a rarity), named by a drop or a recipe, or made by a plugin or the game itself
        made = {"annihilus", "hellfire torch"}
        lost = [r["index"] for r in self.counted
                if r["spawnable"] != "1" and r["index"].lower() not in named and r["index"].lower() not in made]
        self.assertEqual(lost, [])

    def test_a_unique_that_drops_is_counted(self):
        # D2R turns these off because it never finished them. PD2 did, and they drop.
        hidden = [r["index"] for r in self.uniques if r["code"] and r["disableChronicle"] == "1"
                  and r["disabled"] != "1" and r["spawnable"] == "1" and r["rarity"] not in ("", "0")]
        self.assertEqual(hidden, [])


if __name__ == "__main__":
    unittest.main()
