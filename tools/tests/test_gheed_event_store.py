"""The map event's Gheed keeps his stock in D2R's store record of monstats `unused` (#4094, gheed_store.cpp): D2R makes one for
every row with `interact` (95032 0x502780, monstats flag bit 9), and nothing else may ever use this one."""
import re
import unittest
from pathlib import Path

import data_tables

ROOT = Path(__file__).resolve().parents[2]
SPAWNERS = ("levels", "superuniques", "monpreset", "hireling", "skills", "missiles")


class GheedEventStore(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        text = (ROOT / "plugin/core-events/maps/gheed_store.cpp").read_text(encoding="utf-8")
        row = int(re.search(r"EventStoreClass = (\d+);", text)[1])
        self.monsters = [m for m in data_tables.rows("monstats") if m["Id"] != "Expansion"]
        self.row = self.monsters[row]

    def test_it_is_an_npc_of_its_own(self):
        self.assertEqual((self.row["Id"], self.row["BaseId"], self.row["interact"]), ("unused", "gheed", "1"))
        self.assertEqual(sum(m["Id"] == "unused" for m in self.monsters), 1)

    def test_d2r_never_restocks_it(self):
        self.assertNotIn("unused", {n["npc"] for n in data_tables.rows("npc")})

    def test_nothing_spawns_it(self):
        for table in SPAWNERS:
            for row in data_tables.rows(table):
                self.assertNotIn("unused", row.values(), table)
        for monster in self.monsters:
            links = {c: v for c, v in monster.items() if v == "unused" and c not in ("Id", "NameStr")}
            self.assertFalse(links, monster["Id"])


if __name__ == "__main__":
    unittest.main()
