"""plugin/core-events/maps/native_area.h's map bosses (#2421): each swap's monstats row is PD2's boss for that level.
A row id counts the data rows without the `Expansion` divider, as the game loads them (baalcrab's *hcIdx 544)."""
import re
import unittest
from pathlib import Path

import data_tables

ROOT = Path(__file__).resolve().parents[2]
HEADER = (ROOT / "plugin/core-events/maps/native_area.h").read_text("utf-8")
SETS = (ROOT / "plugin/common/boss_sets.h").read_text("utf-8")
IMPERIAL = int(re.search(r"ImperialBossRoom = (\d+);", HEADER).group(1))
# (native level, placeholder): PD2's boss there, named from PD2 s14-alliance's raw MonStats (the PD2 row its swap
# branch spawns), never from the header's own comments
BOSSES = {
    (171, "PlaceholderA"): "lernaeanhydra2",
    (172, "PlaceholderA"): "SiegeBoss",
    (173, "PlaceholderA"): "SewerBoss",
    (174, "PlaceholderA"): "ArcaneBoss",
    (175, "PlaceholderA"): "unravelerboss",
    (176, "PlaceholderA"): "baalminionboss",
    (176, "PlaceholderB"): "griswoldmap",
    (177, "PlaceholderA"): "megademonboss",
    (178, "PlaceholderA"): "IceBoss",
    (179, "PlaceholderA"): "MarketBoss",
    (180, "PlaceholderA"): "torajanBoss",
    (181, "PlaceholderA"): "BastionBoss",
    (182, "PlaceholderA"): "ThroneBoss",
    (183, "PlaceholderA"): "TombBoss",
    (184, "PlaceholderA"): "CowBoss",
    (185, "PlaceholderA"): "act2hireTraitorBoss",
    (186, "PlaceholderA"): "archerBoss",
    (187, "PlaceholderA"): "spiderboss",
    (188, "PlaceholderA"): "CanyonBoss",
    (190, "PlaceholderA"): "fingermageboss",
    (191, "PlaceholderA"): "doomknight3LibraryBoss",
    (192, "PlaceholderA"): "westmarchMapBoss",
    (193, "PlaceholderA"): "leoricMapBoss",
    (195, "PlaceholderA"): "siegebeastMapBoss",
    (196, "PlaceholderA"): "AshenBoss",
    (197, "PlaceholderA"): "ZharTheMad",
    (198, "PlaceholderA"): "ZharMiniBossBaboon",
    (199, "PlaceholderA"): "ZharMiniBossCantor",
    (200, "PlaceholderA"): "ZharMiniBossBigHead",
    (202, "PlaceholderA"): "WarlordMiniBossShaman",
    (203, "PlaceholderA"): "WarlordOfBlood",
    (203, "PlaceholderB"): "demonpillar",
    (203, "PlaceholderC"): "WarlordMiniBossDefiler",
    (204, "PlaceholderA"): "Rakanoth",
    (205, "PlaceholderA"): "Iskatu",
    (207, "PlaceholderA"): "KanemithBoss",
    (210, "PlaceholderA"): "ImperialPalaceMiniBoss",
    (211, "PlaceholderA"): "TortureHallsBoss",
    (213, "PlaceholderA"): "UrehHydra",
    (213, "PlaceholderB"): "UrehRanger",
    (213, "PlaceholderC"): "CityofUrehMiniBoss",
    (214, "PlaceholderA"): "CityofUrehBoss",
    (215, "PlaceholderA"): "DjinnLightBoss",
    (216, "PlaceholderA"): "DjinnDarkBoss",
    (217, "PlaceholderA"): "DjinnLightBoss",
    (218, "PlaceholderA"): "NaKrulBoss",
    (219, "PlaceholderA"): "KyovoshadBoss",
    (220, "PlaceholderA"): "TombEventBoss",
    (221, "PlaceholderA"): "PoisonedWellBoss",
    (222, "PlaceholderA"): "DarkTempleBoss",
    (223, "PlaceholderA"): "DescentBoss",
    (IMPERIAL, "PlaceholderA"): "ImperialPalaceBossJerhyn",
    (IMPERIAL, "PlaceholderB"): "ImperialPalaceBoss",
    (IMPERIAL, "PlaceholderC"): "ImperialPalaceBossMinion",
    (IMPERIAL, "PlaceholderMon"): "ImperialPalaceBossMinion",
}


def boss_set(name):
    return [int(i) for i in re.search(rf"\b{name}\[\] = \{{([^}}]+)\}};", SETS).group(1).split(",")]


def monstats_ids():
    return [r["Id"] for r in data_tables.rows("monstats") if r["Id"] != "Expansion"]


class NativeMapBosses(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.ids = monstats_ids()

    def test_row_ids_skip_the_expansion_divider(self):
        self.assertEqual(self.ids.index("baalcrab"), 544)

    def test_every_swap_boss_is_pd2s_boss(self):
        got = {}
        for level, ph, row in re.findall(r"\{(\w+), (\w+), (\d+)\},", HEADER):
            got[(IMPERIAL if level == "ImperialBossRoom" else int(level), ph)] = int(row)
        self.assertEqual(set(got), set(BOSSES))
        for key, name in BOSSES.items():
            with self.subTest(key):
                self.assertEqual(self.ids[got[key]], name)

    def test_essence_boss_sets_by_pd2_monstats_name(self):
        # ProjectDiablo.dll initializers 0x10199350, 0x10199430, 0x10199510, and 0x101995d0.
        expected = (
            ("megademonboss", "unravelerboss", "IceBoss", "TombBoss", "torajanBoss",
             "act2hireTraitorBoss", "spiderboss", "westmarchMapBoss", "doomknight3LibraryBoss", "PoisonedWellBoss"),
            ("ArcaneBoss", "ThroneBoss", "SewerBoss", "archerBoss", "CanyonBoss", "AshenBoss",
             "lernaeanhydra2", "TortureHallsBoss", "DarkTempleBoss", "DescentBoss"),
            ("baalminionboss", "BastionBoss", "CowBoss", "SiegeBoss", "MarketBoss", "leoricMapBoss",
             "DemonRoadBoss", "SkovosBoss"),
            ("fingermageboss", "siegebeastMapBoss", "KanemithBoss"),
        )
        for group, names in zip("ABCD", expected, strict=True):
            with self.subTest(group=group):
                self.assertEqual(tuple(self.ids[i] for i in boss_set(f"MaterialBosses{group}")), names)

    def test_other_boss_sets_by_pd2_monstats_name(self):
        # ProjectDiablo.dll initializers 0x10199630 and 0x10199710 (#3609)
        self.assertEqual({self.ids[i] for i in boss_set("DungeonMidBosses")},
                         {"willowispboss", "RadamentBoss", "SharpToothBoss"})
        self.assertEqual({self.ids[i] for i in boss_set("UniqueMapBosses")},
                         {"ZharTheMad", "ZharMiniBossBigHead", "ZharMiniBossBaboon", "ZharMiniBossCantor",
                          "WarlordOfBlood", "Rakanoth", "Iskatu", "ImperialPalaceMiniBoss", "ImperialPalaceBoss",
                          "ImperialPalaceBossMinion", "CityofUrehMiniBoss", "CityofUrehBoss"})

    def test_shower_and_unique_bosses_by_pd2_monstats_name(self):
        # ProjectDiablo.dll 0x10378c30 and 0x10378c80 (#3622): PD2 rows 1195, 1196, 1241 and 1194
        const = {k: int(v) for k, v in re.findall(r"\b(TombEventBoss|NaKrul) = (\d+);", HEADER)}
        djinns = [int(i) for i in re.search(r"DjinnBosses\[\] = \{([^}]+)\};", HEADER).group(1).split(",")]
        self.assertEqual([self.ids[i] for i in djinns], ["DjinnLightBoss", "DjinnDarkBoss"])
        self.assertEqual({k: self.ids[i] for k, i in const.items()},
                         {"TombEventBoss": "TombEventBoss", "NaKrul": "NaKrulBoss"})
        # Each showers its own Hell TC, which the header names
        hell = {r["Id"]: r["TreasureClass(H)"] for r in data_tables.rows("monstats")}
        named = dict(re.findall(r'(DjinnBosses|TombEventBoss)\b[^"]*?\{"([^"]+)", 60\}', HEADER.split("ShowerOf(", 1)[1], re.S))
        self.assertEqual({hell["DjinnLightBoss"], hell["DjinnDarkBoss"]}, {named["DjinnBosses"]})
        self.assertEqual(hell["TombEventBoss"], named["TombEventBoss"])

    def test_shower_treasure_classes_exist(self):
        listed = {r["Treasure Class"] for r in data_tables.rows("treasureclassex")}
        tcs = set(re.findall(r'\{"([^"]+)", [36]0\}', HEADER))
        self.assertEqual(tcs, {"T4FinalMapBoss", "T4MidMapBoss", "Map Boss T2", "Map Boss T3"})
        self.assertLessEqual(tcs, listed)
        self.assertIn("scrb", {r["code"] for r in data_tables.rows("misc")})

    def test_every_map_boss_is_a_prime_evil(self):
        # Crushing Blow asks for the map boss only on a prime evil
        prime = {r["Id"] for r in data_tables.rows("monstats") if r["primeevil"] == "1"}
        for name in [f"MaterialBosses{g}" for g in "ABCD"] + ["DungeonMidBosses", "UniqueMapBosses"]:
            self.assertLessEqual({self.ids[i] for i in boss_set(name)}, prime, name)

    def test_every_tiered_maps_boss_is_a_map_boss(self):
        listed = {self.ids[i] for g in "ABC" for i in boss_set(f"MaterialBosses{g}")}
        maps = {int(r["len"]) for r in data_tables.rows("misc") if r["type"] in ("t1m", "t2m", "t3m") and r["len"]}
        bosses = {level: {n for (lv, _), n in BOSSES.items() if lv == level} for level in maps}
        # Their DS1s place these two by name
        bosses[208], bosses[209] = {"SkovosBoss"}, {"DemonRoadBoss"}
        self.assertEqual(len(maps), 29)
        # PD2's sets hold neither KyovoshadBoss (1192) nor River of Blood's second boss
        self.assertEqual({n for names in bosses.values() for n in names} - listed, {"KyovoshadBoss", "griswoldmap"})
        self.assertEqual({lv for lv, names in bosses.items() if not names & listed}, {219})

    def test_extra_drop_levels_by_name(self):
        # PD2's level set 0x105dea8c without the Monastery Map pair, which no map item opens, and Djinn's Domain (#3609)
        listed = re.search(r"ExtraDropLevels\[\] = \{([^}]+)\};", HEADER).group(1)
        names = {int(r["Id"]): r["Name"] for r in data_tables.rows("levels") if r["Id"].isdigit()}
        self.assertEqual([names[int(i)] for i in listed.split(",")], [
            "Realm of Terror", "Hole of Terror", "Sanctuary Of Sin Map", "Black Abyss Map", "Kanemith Outside",
            "Kanemith Dungeon", "Djinns Domain Map", "Djinns Domain Red Map", "Djinns Domain Boss Map"])
        monastery = next(i for i, n in names.items() if n == "Monastery Map")
        self.assertNotIn(str(monastery), {r["len"] for r in data_tables.rows("misc")})

    def test_placeholders_and_hydra(self):
        consts = dict(re.findall(r"\b(Placeholder\w|PlaceholderMon|LernaeanHydra1) = (\d+)", HEADER + SETS))
        want = {"PlaceholderA": "lesserhydra1", "PlaceholderB": "lesserhydra2", "PlaceholderC": "lesserhydra3",
                "PlaceholderMon": "monhydra1", "LernaeanHydra1": "lernaeanhydra1"}
        self.assertEqual(set(consts), set(want))
        for k, name in want.items():
            with self.subTest(k):
                self.assertEqual(self.ids[int(consts[k])], name)


if __name__ == "__main__":
    unittest.main()
