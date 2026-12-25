"""PD2 combat-table parity (#3607). Expected values are PD2 S14's, written here so CI checks them without a PD2 extract."""
import re
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import data_tables  # noqa: E402

# missile: (PD2 Range, PD2 LevRange). sentrylightningbolt_pd2 is PD2's sentrylightningbolt (merge/ids-missiles.tsv).
LIFETIMES = {
    "blaze": (90, 25), "firewallmaker": (7, 2), "firesmall": (90, 25), "firemedium": (90, 25), "monblizcenter": (25, 15),
    "redlightmissile": (10, 10), "greenlightmissile": (10, 10), "bluelightmissile": (10, 10),
    "whitelightmissile": (10, 10), "bonewallmaker": (7, 2), "grimwardscare": (24, 12),
    "mephistoflyingrocksbig": (10, 3), "mephistoflyingrockssmall": (5, 3), "towermistfade": (128, 1),
    "countessfirewall": (1000, 1), "towerchestspawner": (400, 1), "throwingstar": (100, 50), "acidspray": (6, 2),
    "blade creeper": (10, 5), "distraction fog": (10, 5), "catapult meteor fire": (90, 25),
    "healing vortex": (100, 25), "moltenboulder": (85, -1), "firestormmaker": (20, 1), "sentryspikeonground": (180, 60),
    "phoenixtrail": (90, 25), "rabiesplague": (30, 5), "baal taunt lightning": (10, 2),
    "blade shield attachment": (500, 100), "sentrylightningbolt2": (10, 2), "sentrylightningbolt_pd2": (10, 2),
}
# PD2's NoShldBlock monsters: D2R's own 18, then the 27 PD2 adds
BLOCK_WITHOUT_SHIELD = set("""unraveler1 unraveler2 unraveler3 unraveler4 unraveler5 andariel duriel mephisto diablo
doomknight1 diabloclone baalcrab baalclone ubermephisto uberdiablo uberandariel uberduriel uberbaal
unravelerboss unravelermap doomknightmap uberdiablonew unraveler3Spider rathmaBone rathmaPoison rathmaBoneClone
rathmaPoisonClone treasurefallenMap doomknight1Frozen unraveler3Market unraveler3Rat unraveler3Rat2 doomknight1Arcane
unraveler2Zhar2 doomknight1Warlord2 Rakanoth Lucion diabloMap baalcrabMap mephistoMap durielMap andarielMap
unraveler1DemonRoad unraveler2Ureh TombEventBoss""".split())


class CombatTableParity(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)

    def by(self, table, key):
        return {r[key]: r for r in data_tables.rows(table) if r[key] not in ("", "Expansion")}

    def test_missile_lifetime_scales_with_level(self):
        missiles = self.by("missiles", "Missile")
        for name, (base, per_level) in LIFETIMES.items():
            calc = missiles[name]["Range"]
            self.assertRegex(calc, r"^\d+ [+-] (lvl|\(lvl \* \d+\))$", name)
            for lvl in (1, 20):
                self.assertEqual(eval(calc, {"lvl": lvl}), base + per_level * lvl, f"{name} at level {lvl}")
        # D2R's id 526 carries PD2's sentrychainlightningbolt, which has no level term
        self.assertEqual(missiles["sentrylightningbolt"]["Range"], "25")

    def test_prime_evils_against_mercenaries_and_pets(self):
        rows = data_tables.rows("difficultylevels")
        self.assertEqual([(r["PrimeEvilDamagePercentVSMercenary"], r["PrimeEvilDamagePercentVSPet"]) for r in rows],
                         [("100", "300")] * 3)

    def test_cold_mastery_is_not_cut_to_a_fifth(self):
        self.assertEqual(self.by("states", "state")["coldmastery"]["sunder-res-reduce"], "")

    def test_monsters_that_block_without_a_shield(self):
        got = {name for name, r in self.by("monstats", "Id").items() if r["ShieldBlockOverride"] == "1"}
        self.assertEqual(got, BLOCK_WITHOUT_SHIELD)

    def test_no_minimum_casting_delay(self):
        classes = self.by("charstats", "class")
        self.assertEqual({r["MinimumCastingDelay"] for r in classes.values()}, {"0"})

    def test_tooltip_damage_line_names_the_skill_element(self):
        element = {"fire": "StrSkill5", "cold": "StrSkill6"}
        skills, descs = self.by("skills", "skill"), self.by("skilldesc", "skilldesc")
        for skill, column in (("Death Sentry", "desctexta2"), ("Ice Barrage", "desctexta3")):
            row = next(r for n, r in skills.items() if re.fullmatch(skill, n, re.I))
            self.assertEqual(descs[row["skilldesc"]][column], element[row["EType"]], skill)

    def test_raise_skeleton_shield_chance(self):
        row = self.by("skills", "skill")["Raise Skeleton"]
        self.assertEqual((row["calc2"], row["Param1"]), ("par1", "5"))


if __name__ == "__main__":
    unittest.main()
