"""#3931: gear keeps D2R's item category, so the Chronicle lists its uniques on the category pages."""
import unittest

import data_tables


class ItemUiCategories(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.types = {r["Code"]: r for r in data_tables.rows("itemtypes") if r["Code"]}

    def category(self, base):
        # D2R: the base's own UICatOverride, else the UICategory of its type column (type2 is not read)
        return base["UICatOverride"] or self.types[base["type"]]["UICategory"]

    def test_weapons_and_armor_have_a_category(self):
        lost = [r["code"] for t in ("weapons", "armor") for r in data_tables.rows(t) if r["code"] and not self.category(r)]
        self.assertEqual(lost, [])

    def test_pd2_types_match_their_family(self):
        for code, family in (("sc9", "pole"), ("2hcs", "swor"), ("bels", "belt"), ("amus", "amul")):
            self.assertEqual(self.types[code]["UICategory"], self.types[family]["UICategory"], code)


if __name__ == "__main__":
    unittest.main()
