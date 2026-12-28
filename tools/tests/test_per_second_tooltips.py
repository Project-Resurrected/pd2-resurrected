"""#3934: Shock Web's and Fists of Fire's tooltips show what a second of standing in the lightning or the fire does."""
import json
import unittest

import data_tables as dt


def damage(row, level, low, high):
    """A row's elemental damage in 256ths, without synergies. low and high name its five per-level columns."""
    def grow(base, prefix):
        steps = [int(row[f"{prefix}{i}"] or 0) for i in range(1, 6)]
        return (int(row[base] or 0) + sum(steps[sum(n > edge for edge in (8, 16, 22, 28))] for n in range(2, level + 1))) << int(row["HitShift"])
    return grow("EMin", low), grow("EMax", high)


class PerSecondTooltips(unittest.TestCase):
    def setUp(self):
        dt.need(self)
        self.desc = {r["skilldesc"].lower(): r for r in dt.committed_rows("skilldesc")}
        self.skills = {r["skill"]: r for r in dt.rows("skills")}
        self.missiles = {r["Missile"].lower(): r for r in dt.rows("missiles")}
        self.texts = {e["Key"]: e["enUS"] for f in sorted((dt.DATA / "local/lng/strings").glob("*.json"))
                      for e in json.loads(f.read_text(encoding="utf-8-sig"))}

    def shown(self, row, line, names):
        cells = [self.desc[row][f"desccalc{x}{line}"] for x in "ab"]
        return tuple(eval(c.replace("/", "//"), {}, names) for c in cells)

    def test_shock_web_counts_the_frames_its_spikes_hit(self):
        spike, skill = self.missiles["shock field on ground"], self.skills["Shock Field"]
        self.assertEqual((spike["Skill"], spike["NextHit"] or "0", spike["NextDelay"] or "0"), ("Shock Field", "0", "0"))  # every frame
        self.assertIn("per second", self.texts[self.desc["shock field"]["desctexta2"]])
        for level, expected in ((1, (3, 7)), (20, (57, 276))):
            low, high = damage(skill, level, "EMinLev", "EMaxLev")
            got = self.shown("shock field", 2, {"edmn": low >> 8, "edmx": high >> 8, "enms": low, "exms": high})
            self.assertEqual(got, (low * 25 >> 8, high * 25 >> 8), level)
            self.assertEqual(got, expected, level)

    def test_fists_of_fire_shows_the_hit_and_the_burning_ground(self):
        row, skill = self.desc["fists of fire"], self.skills["Fists of Fire"]
        self.assertEqual(skill["srvprgfunc1"], "186")  # core-rules: D2R's 38 (one hit around the target), then 39 (the flames)
        self.assertEqual(row["descmissile1"], skill["srvmissilea"])
        self.assertEqual([row[c] for c in ("descline6", "desccalca6", "desccalcb6")], ["75", "enma", "exma"])
        self.assertEqual(self.texts[row["desctexta6"]], "Charge 1 - Fire Damage: %d-%d")
        self.assertEqual(self.texts[row["desctexta5"]], "Average Fire Damage: %d-%d per second")
        flame = damage(self.missiles[row["descmissile1"]], 20, "MinELev", "MaxELev")
        self.assertEqual(self.shown("fists of fire", 5, {"m1eo": flame[0], "m1ey": flame[1], "mael": 0}), (56, 76))


if __name__ == "__main__":
    unittest.main()
