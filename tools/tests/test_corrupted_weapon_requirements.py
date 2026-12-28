"""#3911: an item saves a stat as value + `Save Add` in `Save Bits` bits, and a sum below 0 is saved as the highest number,
not the lowest. A corruption adds its roll to the value the item already has, so the two together must fit."""
import unittest

import data_tables

STAT, PROPERTY = "item_req_percent", "ease"
AFFECTED = {"Spellsteel", "Pus Spiter", "The Reedeemer"}


class CorruptedWeaponRequirements(unittest.TestCase):
    def rolls(self, quality, sockets, item=None):
        """The lowest requirement roll of each corruption outcome: the first row that takes the item wins a value."""
        won = {}
        for row in data_tables.rows("cubemain"):
            kind, *flags = row["input 1"].strip('"').split(",")
            if row["enabled"] == "1" and row["op"] == "16" and (kind == "weap" or (quality == "uni" and kind == item)) and set(flags) <= {quality, sockets}:
                won.setdefault(row["value"], row)
        return [min(int(row[f"mod {n} min"]), int(row[f"mod {n} max"]))
                for row in won.values() for n in range(1, 6) if row[f"mod {n}"] == PROPERTY]

    def test_unique_and_set_weapons_stay_in_the_range_an_item_saves(self):
        data_tables.need(self)
        stat = next(r for r in data_tables.rows("itemstatcost") if r["Stat"] == STAT)
        lowest = -int(stat["Save Add"])
        weapons = {r["code"] for r in data_tables.rows("weapons")}
        bad, seen = [], 0
        for quality, table, base in (("uni", "uniqueitems", "code"), ("set", "setitems", "item")):
            for item in data_tables.rows(table):
                own = sum(int(item[f"min{n}"]) for n in range(1, 13) if item.get(f"prop{n}") == PROPERTY)
                if item[base] not in weapons or not own:
                    continue
                for sockets in ("nos", "sock"):
                    rolls = self.rolls(quality, sockets, item["index"])
                    self.assertTrue(rolls, (quality, sockets))
                    seen += 1
                    if own + min(rolls) < lowest:
                        bad.append((item["index"], sockets, own, min(rolls)))
        self.assertGreater(seen, 0)
        self.assertEqual(bad, [])

    def test_named_overrides_are_exact_and_first(self):
        data_tables.need(self)
        rows = data_tables.rows("cubemain")
        found = set()
        for i, row in enumerate(rows):
            kind, *flags = row["input 1"].strip('"').split(",")
            if row["enabled"] != "1" or row["op"] != "16" or kind not in AFFECTED or row["mod 3"] != PROPERTY:
                continue
            self.assertEqual(len(flags), 1)
            sockets = flags[0]
            self.assertIn(sockets, {"nos", "sock"})
            self.assertNotIn((kind, sockets), found)
            found.add((kind, sockets))
            generic = "weap,nos" if sockets == "nos" else "weap,sock,uni"
            expected = next(r for r in rows[i+1:] if r["enabled"] == "1" and r["op"] == "16"
                            and r["input 1"].strip('"') == generic and r["mod 3"] == PROPERTY)
            self.assertEqual(row["value"], expected["value"])
            self.assertEqual(row["output"], expected["output"])
            self.assertEqual((row["mod 3 min"], row["mod 3 max"]), ("-25", "-40"))
            self.assertEqual((expected["mod 3 min"], expected["mod 3 max"]), ("-25", "-50"))
            self.assertEqual(self.rolls("uni", sockets, kind), [-40])
        self.assertEqual(found, {(name, sockets) for name in AFFECTED for sockets in ("nos", "sock")})

    def test_other_weapons_keep_pd2s_roll(self):
        data_tables.need(self)
        for quality, sockets in (("nor", "nos"), ("mag", "nos"), ("rar", "sock"), ("set", "sock"), ("crf", "sock")):
            self.assertEqual(self.rolls(quality, sockets), [-50], (quality, sockets))
        for row in data_tables.rows("uniqueitems"):
            name = row["index"]
            if name and name not in AFFECTED:
                for sockets in ("nos", "sock"):
                    self.assertEqual(self.rolls("uni", sockets, name), [-50], (name, sockets))


if __name__ == "__main__":
    unittest.main()
