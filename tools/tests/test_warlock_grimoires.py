"""T11 of the Warlock rebalance (#2991): grimoire sockets fit the item type, Warlock mana per level is 9."""
import unittest

from data_tables import need, rows


class WarlockGrimoires(unittest.TestCase):
    def setUp(self):
        need(self)

    def test_sockets_within_itemtype_max(self):
        grim = next(r for r in rows("itemtypes") if r["Code"] == "grim")
        top = max(int(grim[f"MaxSockets{i}"]) for i in (1, 2, 3))
        bases = [r for r in rows("armor") if r.get("type") == "grim"]
        self.assertEqual(len(bases), 15)
        for r in bases:
            self.assertLessEqual(int(r["gemsockets"]), top, r["code"])

    def test_exceptional_and_elite_have_three_sockets(self):
        for r in rows("armor"):
            if r.get("type") == "grim":
                tier = r["code"] in "wa1 wa2 wa3 wa4 wa5".split()
                self.assertEqual(r["gemsockets"], "2" if tier else "3", r["code"])

    def test_charge_suffixes_are_as_common_as_the_other_classes(self):
        # #3716: PD2 raised its charge suffixes from frequency 1 to 10; no row may stay behind
        charges = [r for r in rows("magicsuffix") if r["mod1code"] == "charged" and r["spawnable"] == "1"]
        self.assertEqual(sum(373 <= int(r["mod1param"]) <= 402 for r in charges), 8)
        self.assertEqual([(r["Name"], r["mod1param"]) for r in charges if int(r["frequency"]) < 10], [])

    def test_warlock_knife_prefixes_leave_out_throwing_knives(self):
        for r in rows("magicprefix"):
            if r["classspecific"] == "war" and "knif" in [r[f"itype{i}"] for i in range(1, 8)]:
                self.assertIn("tkni", [r[f"etype{i}"] for i in range(1, 6)], (r["Name"], r["mod1code"]))

    def test_mana_per_level(self):
        self.assertEqual([r["ManaPerLevel"] for r in rows("charstats") if r["class"] == "Warlock"], ["9"])


if __name__ == "__main__":
    unittest.main()
