"""Quivers and shields are Second Hand items (#3799): D2R's Shift + Left Click and controller Equip put those in the left hand."""
import unittest

from data_tables import committed_rows

TYPES = {row["Code"]: row for row in committed_rows("itemtypes") if row["Code"]}


def ancestors(code):
    found = set()
    pending = [code]
    while pending:
        code = pending.pop()
        if code in TYPES and code not in found:
            found.add(code)
            pending += [TYPES[code]["Equiv1"], TYPES[code]["Equiv2"]]
    return found


class QuiverOffHand(unittest.TestCase):
    def test_quivers_and_shields_are_second_hand_items(self):
        quivers = [code for code, row in TYPES.items() if row["Quiver"]]
        self.assertEqual(sorted(quivers), ["bowq", "mboq", "mxbq", "xboq"])
        for code in [*quivers, "shie", "head", "ashd", "grim"]:
            self.assertIn("seco", ancestors(code), code)

    def test_weapons_are_not(self):
        for code in ("bow", "xbow", "abow", "swor", "jave", "h2h"):
            self.assertNotIn("seco", ancestors(code), code)

    def test_nothing_else_reads_the_type(self):
        for table in ("magicprefix", "magicsuffix", "automagic", "rareprefix", "raresuffix", "runes", "skills", "cubemain"):
            for row in committed_rows(table):
                self.assertNotIn("seco", row.values(), table)


if __name__ == "__main__":
    unittest.main()
