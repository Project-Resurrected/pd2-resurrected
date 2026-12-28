"""plugin/common/pd2_engine.h ItemTypesWithAmmo (#3732): items whose quantity is ammunition count as one item in the Cube."""
import re
import unittest
from pathlib import Path

import data_tables

ROOT = Path(__file__).resolve().parents[2]


class ItemTypesWithAmmo(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.types = [r for r in data_tables.rows("itemtypes") if r["ItemType"] != "Expansion"]
        source = (ROOT / "plugin/common/pd2_engine.h").read_text("utf-8")
        found = re.search(r"ItemTypesWithAmmo\[\] = \{([\d, ]+)\}", source)
        self.assertIsNotNone(found)
        self.codes = [self.types[int(n)]["Code"] for n in found.group(1).split(",")]

    def closure(self, code):
        """The type and every type above it, as D2R's item type test sees them."""
        by_code, out, todo = {r["Code"]: r for r in self.types}, set(), [code]
        while todo:
            if (c := todo.pop()) and c in by_code and c not in out:
                out.add(c)
                todo += [by_code[c]["Equiv1"], by_code[c]["Equiv2"]]
        return out

    def test_the_rows_are_the_four_types(self):
        self.assertEqual(self.codes, ["tkni", "taxe", "jave", "misl"])

    def test_they_hold_every_quiver_and_throwing_weapon_and_no_real_stack(self):
        ammo, stacks = set(), set()
        for table in ("weapons", "misc"):
            for r in data_tables.rows(table):
                if r["code"] and r["stackable"] == "1":
                    types = self.closure(r["type"]) | self.closure(r.get("type2", ""))
                    (ammo if types & set(self.codes) else stacks).add((r["code"], r["type"]))
        self.assertEqual({t for _, t in ammo}, {"tkni", "taxe", "jave", "ajav", "bowq", "xboq"})
        self.assertLessEqual({"aqv", "cqv", "aqv3", "cqv3", "jav", "tkf", "tax"}, {c for c, _ in ammo})
        # runes, gems, maps, orbs, shards and throwing potions stay counted by quantity
        self.assertLessEqual({"r01", "gpw", "m01", "imma", "wss", "tbk"}, {c for c, _ in stacks})

    def test_no_recipe_asks_for_ammunition(self):
        """A `qty` on these types means whole quivers: "2 arrows -> bolts" is the only pair of rows that has one."""
        rows = [r["description"] for r in data_tables.rows("cubemain") if r["enabled"] == "1" for k in range(1, 8)
                if (m := re.match(r'"?(\w+)[^"]*,qty=(\d+)', r[f"input {k}"])) and int(m[2]) > 1 and self.is_ammo(m[1])]
        self.assertEqual(set(rows), {"2 arrows -> bolts", "2 bolts -> arrows"})

    def is_ammo(self, code):
        types = {r["code"]: r["type"] for t in ("weapons", "misc") for r in data_tables.rows(t)}
        return bool(self.closure(types.get(code, code)) & set(self.codes))


if __name__ == "__main__":
    unittest.main()
