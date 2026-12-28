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

    def test_shock_web_counts_the_frames_its_spikes_hit(self):
        spike, skill = self.missiles["shock field on ground"], self.skills["Shock Field"]
        self.assertEqual((spike["Skill"], spike["NextHit"] or "0", spike["NextDelay"] or "0"), ("Shock Field", "0", "0"))  # every frame
        row = self.desc["shock field"]
        self.assertIn("per second", self.texts[row["desctexta2"]])
        self.assertEqual((row["desccalca2"], row["desccalcb2"]), ("enms*25/256", "exms*25/256"))  # enms, exms: a hit in 256ths
        for level, expected in ((1, (3, 7)), (20, (57, 276))):
            low, high = damage(skill, level, "EMinLev", "EMaxLev")
            self.assertEqual((low * 25 // 256, high * 25 // 256), expected, level)

    def test_inferno_and_arctic_blast_count_25_frames(self):
        """#3982: PD2's line is function 26, 25 frames of damage. x12 is D2R's own number, for its own Inferno."""
        expected = {"Inferno": ((1, (6, 9)), (20, (287, 387))), "Arctic Blast": ((1, (12, 18)), (20, (606, 731)))}
        for name, levels in expected.items():
            row, skill = self.desc[name.lower()], self.skills[name]
            self.assertEqual(skill["srvdofunc"], "182", name)  # core-rules: a line of flames at the start and at the action
            self.assertIn("per second", self.texts[row["desctexta5"]])
            self.assertEqual((row["desccalca5"], row["desccalcb5"]), ("enms*25/256", "exms*25/256"), name)
            for level, numbers in levels:
                low, high = damage(skill, level, "EMinLev", "EMaxLev")
                self.assertEqual((low * 25 // 256, high * 25 // 256), numbers, (name, level))

    def test_fists_of_fire_shows_the_hit_and_the_burning_ground(self):
        row, skill = self.desc["fists of fire"], self.skills["Fists of Fire"]
        self.assertEqual(skill["srvprgfunc1"], "186")  # core-rules: D2R's 38 (one hit around the target), then 39 (the flames)
        self.assertEqual(row["descmissile1"], skill["srvmissilea"])
        self.assertEqual([row[c] for c in ("descline6", "desccalca6", "desccalcb6")], ["75", "enma", "exma"])
        self.assertEqual(self.texts[row["desctexta6"]], "Charge 1 - Fire Damage: %d-%d")
        self.assertEqual(self.texts[row["desctexta5"]], "Average Fire Damage: %d-%d per second")
        # m1eo, m1ey: the flames' damage in 256ths, mael: the fire skill damage bonus
        self.assertEqual((row["desccalca5"], row["desccalcb5"]), ("m1eo*50*(mael+100)/100/256", "m1ey*50*(mael+100)/100/256"))
        low, high = damage(self.missiles[row["descmissile1"]], 20, "MinELev", "MaxELev")
        self.assertEqual((low * 50 * 100 // 100 // 256, high * 50 * 100 // 100 // 256), (56, 76))  # without that bonus


if __name__ == "__main__":
    unittest.main()
