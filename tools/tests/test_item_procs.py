"""#3796: D2R's item cast does nothing for a skill without ItemEffect, so such a "chance to cast" line would be empty."""
import unittest

import data_tables

EVENTS = {"att-skill", "hit-skill", "gethit-skill", "kill-skill", "death-skill", "levelup-skill", "block-skill", "cast-skill"}
SLOTS = [("uniqueitems", "index", "prop%s", "par%s", range(1, 13)),
         ("setitems", "index", "prop%s", "par%s", range(1, 10)),
         ("setitems", "index", "aprop%s", "apar%s", [f"{n}{x}" for n in range(1, 6) for x in "ab"]),
         ("runes", "Name", "T1Code%s", "T1Param%s", range(1, 8)),
         ("magicprefix", "Name", "mod%scode", "mod%sparam", range(1, 4)),
         ("magicsuffix", "Name", "mod%scode", "mod%sparam", range(1, 4)),
         ("automagic", "Name", "mod%scode", "mod%sparam", range(1, 4))]


class ItemProcs(unittest.TestCase):
    def test_every_skill_an_item_casts_has_an_item_effect(self):
        data_tables.need(self)
        skills = [r for r in data_tables.rows("skills") if r["skill"] != "Expansion"]
        by_key = {str(i): r for i, r in enumerate(skills)} | {r["skill"].lower(): r for r in skills}
        found, dead = set(), []
        for table, name, code, par, numbers in SLOTS:
            for r in data_tables.rows(table):
                if table == "uniqueitems" and r["spawnable"] != "1" or table == "runes" and r["complete"] != "1":
                    continue
                for n in numbers:
                    if r[code % n].lower() in EVENTS:
                        skill = by_key[r[par % n].lower()]
                        found.add(skill["skill"])
                        if skill["ItemEffect"] in ("", "0"):
                            dead.append((table, r[name], skill["skill"]))
        self.assertGreater(len(found), 50)
        self.assertEqual(dead, [])


if __name__ == "__main__":
    unittest.main()
