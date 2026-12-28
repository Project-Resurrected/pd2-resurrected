"""#3976: Iron Golem returns a flat amount (item_attackertakesdamage); its tooltip called it a percentage."""
import json
import unittest

import data_tables as dt


class IronGolemTooltip(unittest.TestCase):
    def test_returned_damage_is_shown_as_the_stat_the_golem_gets(self):
        dt.need(self)
        skill = next(r for r in dt.committed_rows("skills") if r["skill"] == "IronGolem")
        stat = next(r for r in dt.committed_rows("itemstatcost") if r["Stat"] == skill["aurastat1"])
        row = next(r for r in dt.committed_rows("skilldesc") if r["skilldesc"] == skill["skilldesc"])
        shown = [(row[f"desctexta{i}"], row[f"desccalca{i}"]) for i in range(1, 7) if row[f"descline{i}"] == "74"]
        self.assertEqual(stat["Stat"], "item_attackertakesdamage")
        self.assertIn((stat["descstrpos"], skill["aurastatcalc1"]), shown)
        used = {row[f"{p}texta{i}"] for p, n in (("desc", 6), ("dsc2", 5)) for i in range(1, n + 1)}
        self.assertFalse(used & {"StrSkill55", "StrSkill112"})  # "%d%% damage returned", "Thorns damage"
        for folder in ("strings", "strings-legacy"):
            texts = {e["Key"]: e for e in json.loads((dt.DATA / f"local/lng/{folder}/item-modifiers.json").read_text(encoding="utf-8-sig"))}
            for lang, text in texts[stat["descstrpos"]].items():
                if lang not in ("id", "Key"):
                    self.assertEqual((text.count("%d"), text.count("%")), (1, 1), (folder, lang))


if __name__ == "__main__":
    unittest.main()
