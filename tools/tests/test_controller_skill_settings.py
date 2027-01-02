"""#4126: controllerskillsettings.json is D2R's own file, keyed by skill id. A skill without an entry aims at no unit on a
controller and lands 2 tiles in front of the character, so every skill of the mod needs its own."""
import json
import unittest
from collections import Counter
from pathlib import Path

import data_tables

SETTINGS = Path(__file__).resolve().parents[2] / "files/data/hd/global/excel/controllerskillsettings.json"
ENEMIES, CORPSES = 0, 1  # rows of targetGroupData in D2R's controllersettings.json
ENGORGE = "Engorge"  # D2R's own row and entry: takes a corpse and aims at enemies


class ControllerSkillSettings(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.entries = json.loads(SETTINGS.read_text(encoding="utf-8"))["controllerskilldata"]
        self.by_id = {e["id"]: e for e in self.entries}
        pages = {r["skilldesc"]: r["SkillPage"] for r in data_tables.rows("skilldesc")}
        # A skill's id is its row; the "Expansion" line is not a row
        skills = [r for r in data_tables.rows("skills") if r["skill"] != "Expansion"]
        self.ids = {r["skill"]: i for i, r in enumerate(skills)}
        self.cast = [r for r in skills if r["charclass"] and r["passive"] != "1" and pages.get(r["skilldesc"]) not in ("", "0", None)]

    def test_ids_are_unique_skills(self):
        self.assertEqual([i for i, n in Counter(e["id"] for e in self.entries).items() if n > 1], [])
        self.assertLess(max(self.by_id), len(self.ids))

    def test_every_class_skill_has_an_entry(self):
        self.assertGreater(len(self.cast), 180)
        self.assertEqual([r["skill"] for r in self.cast if self.ids[r["skill"]] not in self.by_id], [])

    def test_skills_that_use_a_corpse_aim_at_corpses(self):
        for r in self.cast:
            if r["skill"] != ENGORGE:
                group = self.by_id[self.ids[r["skill"]]]["targetGroup"]
                self.assertEqual(group == CORPSES, r["TargetCorpse"] == "1", r["skill"])

    def test_new_skills_aim_as_their_closest_d2r_skill(self):
        for skill, like in (("Lightning Sentry_pd2", "Lightning Sentry"), ("Blood Warp", "Teleport"), ("Gust", "Teleport"),
                            ("Lesser Hydra", "Hydra"), ("Infernal Descent", "Meteor"), ("Dark Pact", "Amplify Damage"),
                            ("Joust", "Dragon Flight"), ("Blade Dance", "Whirlwind"), ("Summon Resist", "Raise Skeleton"),
                            ("Hunger", "Find Item"), ("Holy Light", "Holy Bolt"), ("Split Throw", "Throw")):
            mine, stock = (self.by_id[self.ids[s]] for s in (skill, like))
            for key in ("usageType", "targetGroup", "defaultTargetDistance", "alwaysIgnoreTarget", "skillUsesDocking"):
                self.assertEqual(mine[key], stock[key], (skill, key))


if __name__ == "__main__":
    unittest.main()
