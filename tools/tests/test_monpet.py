"""monpet.txt (#3013): Bind Demon / Consume target rows. D2R-only table, keyed by the exact monstats Id (case-sensitive)."""
import unittest
from collections import Counter

import data_tables as dt


# D2R's 22 stock superunique rows are keyed by superunique name, not a monstats Id. #2992 drops them all (bosses).
SUPERUNIQUES = (
    "Bishibosh",
    "Coldcrow",
    "Rakanishu",
    "Pitspawn Fouldog",
    "The Smith",
    "Witch Doctor Endugu",
    "Sarina the Battlemaid",
    "Ismail Vilehand",
    "Geleb Flamefinger",
    "Bremm Sparkfist",
    "Toorc Icefist",
    "Wyand Voidfinger",
    "Maffer Dragonhand",
    "Winged Death",
    "Infector of Souls",
    "The Feature Creep",
    "Siege Boss",
    "Dac Farren",
    "Sharp Tooth Sayer",
    "Baal Subject 1",
    "Baal Subject 4",
    "Baal Subject 5"
)


# #2992: owner-approved bind exclusions. 17 boss rows, 3 boss-fight summons, 12 event spawns.
EXCLUDED = SUPERUNIQUES + (
    "ArcaneBoss",
    "IceBoss",
    "SewerBoss",
    "MarketBoss",
    "fallenMarketBoss",
    "spiderboss",
    "siegebeastMapBoss",
    "siegebeastMapBossFallen",
    "ZharMiniBossBigHead",
    "GuardianOfFate",
    "WarlordMiniBossShaman",
    "WarlordMiniBossDefiler",
    "ImperialPalaceMiniBoss",
    "ImperialPalaceBossMinion",
    "ImperialPalaceBoss",
    "DjinnDarkBoss",
    "DescentBoss",
    "painworm1DemonRoadBoss",
    "fallen5ImperialMiniBoss",
    "GuardianOfFateClone",
    "treasurefallenMap",
    "voidBeast",
    "voidBeastUniqueMap",
    "baalminionmap",
    "baalminion3Ice",
    "baalminionTomb",
    "baalminion3Imperial",
    "baalminion3MapMod",
    "corruptrogue2BitterDepths",
    "cr_lancer2BitterDepths",
    "cr_archer2BitterDepths",
    "overseer2BitterDepths",
)

D2R_MONSTERS = 752  # D2R's own monstats rows; PD2's follow them
LUCION_SPAWNS = ("LucionSpawn", "LucionSpawnRanged", "LucionSpawnTank")  # his fight's own monsters (mechanics.md G11)


class Monpet(unittest.TestCase):
    def setUp(self):
        dt.need(self)

    def test_keys_exist_and_are_unique(self):
        keys = [r["monster"] for r in dt.rows("monpet")]
        ids = {r["Id"] for r in dt.rows("monstats")}
        supers = set(SUPERUNIQUES)
        self.assertEqual([k for k, n in Counter(keys).items() if n > 1], [])
        self.assertEqual([k for k in keys if k not in ids and k not in supers], [])

    def test_excluded_rows_not_bindable(self):
        # No monpet row, no bind (mechanics.md G11): bosses, boss-fight summons, event spawns (#2992).
        keys = {r["monster"] for r in dt.rows("monpet")}
        self.assertEqual(sorted(k for k in EXCLUDED if k in keys), [])

    def test_ships_pd2_demons(self):
        self.assertIn("goatmanmap", {r["monster"] for r in dt.rows("monpet")})

    def test_every_pd2_demon_is_listed_or_excluded(self):
        # #3710: a family whose base D2R does not list (fetishblow1, fetishshaman1, minion1) was skipped as a whole
        monsters = [r for r in dt.rows("monstats") if r["Id"] != "Expansion"]
        keys = {r["monster"] for r in dt.rows("monpet")}
        demons = {r["Id"] for r in monsters[D2R_MONSTERS:] if r["demon"] == "1" and r["boss"] != "1" and not r["Align"]}
        self.assertIn("fetishblow2ruins", demons)
        self.assertEqual(sorted(demons - keys - set(EXCLUDED) - set(LUCION_SPAWNS)), [])


if __name__ == "__main__":
    unittest.main()
