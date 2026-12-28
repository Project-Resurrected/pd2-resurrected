"""#3810: monsters are not named after another monster, and Urzael's title is spelt right."""
import json
import unittest

import data_tables

COUNCIL = ("councilmember1", "councilmember2", "councilmember3")
OTHER_MONSTERS = {"Bog Creature"}


class MonsterNames(unittest.TestCase):
    def test_fallen_gardens_council_members_have_their_own_name(self):
        data_tables.need(self)
        rows = {r["Id"]: r for r in data_tables.rows("monstats")}
        self.assertEqual({rows[i]["NameStr"] for i in COUNCIL}, {"Council Member"})
        self.assertEqual(rows["councilmemberFallenGardens"]["NameStr"], "Council Member")
        council = [r for r in rows.values() if r["MonStatsEx"] in COUNCIL]
        self.assertGreater(len(council), len(COUNCIL))
        self.assertEqual([r["Id"] for r in council if r["NameStr"] in OTHER_MONSTERS], [])

    def test_urzael_is_a_harbinger(self):
        data_tables.need(self)
        for folder in ("strings", "strings-legacy"):
            path = data_tables.DATA / "local/lng" / folder / "monsters.json"
            names = [e for e in json.loads(path.read_text(encoding="utf-8-sig")) if "Urzael" in e["enUS"]]
            self.assertEqual(len(names), 1, folder)
            for lang in ("enUS", "deDE", "frFR", "zhCN"):
                self.assertEqual(names[0][lang], "\u00ffc4Urzael Harbinger of Death", f"{folder} {lang}")

    def test_the_fallen_gardens_spawn_them(self):
        data_tables.need(self)
        gardens = next(r for r in data_tables.rows("levels") if r["Name"] == "Fallen Gardens")
        self.assertIn("councilmemberFallenGardens", gardens.values())


if __name__ == "__main__":
    unittest.main()
