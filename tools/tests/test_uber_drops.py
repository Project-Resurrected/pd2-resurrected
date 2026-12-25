"""Regression checks for the Uber material treasure classes and Outer Void rewards."""
import re
import unittest
from pathlib import Path

import data_tables as dt


def tcs():
    return {r["Treasure Class"]: r for r in dt.rows("treasureclassex")}


def items(tc):
    return {tc[f"Item{i}"]: int(tc[f"Prob{i}"]) for i in range(1, 11) if tc.get(f"Item{i}")}


def chance(tc, code):
    """Odds the TC drops `code` at least once, in one kill (picks > 0, NoDrop counted)."""
    it = items(tc)
    total = sum(it.values()) + int(tc["NoDrop"] or 0)
    return 1 - (1 - it[code] / total) ** int(tc["Picks"])


class UberDrops(unittest.TestCase):
    def setUp(self):
        dt.need(self)
        self.t = tcs()

    def test_dcso_on_hell_primes(self):
        for name, odds in (("Diablo", 21), ("Baal", 13)):
            for row in (f"{name} (H)", f"{name}q (H)"):
                self.assertAlmostEqual(1 / chance(self.t[row], "dcso"), odds, delta=0.7, msg=row)
            self.assertNotIn("dcso", items(self.t[name]))
            self.assertNotIn("dcso", items(self.t[f"{name} (N)"]))

    def test_dcso_on_hell_desecrated(self):
        for name, odds in (("Diablo", 26), ("Baal", 13)):
            rows = [r for k, r in self.t.items() if k.startswith(f"{name} Item (H) Desecrated")]
            self.assertTrue(rows)
            for row in rows:
                self.assertAlmostEqual(1 / chance(row, "dcso"), odds, delta=0.7, msg=row["Treasure Class"])

    def test_dcso_on_hell_mephisto_is_the_plugin_roll_alone(self):
        # PD2 0x10377b90: 1 in 56 (#3623), Desecrated or not
        self.assertFalse([k for k, r in self.t.items() if k.startswith("Mephisto") and "dcso" in items(r)])
        ids = [r["Id"] for r in dt.rows("monstats") if r["Id"] != "Expansion"]
        listener = (Path(__file__).resolve().parents[2] / "plugin/core-events/key_drops.cpp").read_text(encoding="utf-8")
        self.assertIn(f"Mephisto = {ids.index('mephisto')}, SoulItemLevel = 130;", listener)
        self.assertIn("SoulOdds = 56;", listener)
        self.assertRegex(listener, r"== Mephisto && difficulty == 2 && d2r::RandomBelow\(seed, SoulOdds\) == 0\) \{\s+"
                                   r'DropUniqueAt\(game, monster, D2RL::Items::MakeItemCode\("dcso"\), -1, SoulItemLevel, QualityNormal\);')

    def test_no_treasure_class_also_drops_essence(self):
        self.assertFalse(any(row.get(f"Item{i}") == "dcbl" for row in self.t.values() for i in range(1, 11)))
        self.assertFalse(any(name.endswith(" Blood") and name.startswith("Map Boss ") for name in self.t))


class OuterVoidRewards(unittest.TestCase):
    def test_death_listener_preserves_the_dll_reward_order(self):
        root = Path(__file__).resolve().parents[2]
        listener = (root / "plugin/core-events/key_drops.cpp").read_text(encoding="utf-8")
        calls = [listener.index(call) for call in (
            "native_unique::UniqueMapDeath(game, monster)",
            "native_area::MapBossEssenceDrop(death)",
            "native_area::MapBossShower(death)",
            "native_area::FortifiedXp(death)",
            "UberDeathLate(death)",
            "native_area::MapDeathDrops(death)",
        )]
        self.assertEqual(calls, sorted(calls))

    def test_exact_crt_selection(self):
        root = Path(__file__).resolve().parents[2]
        unique = (root / "plugin/core-events/maps/native_unique.cpp").read_text(encoding="utf-8")
        initializer = re.search(r"StepDrops\[\] = \{([^}]+)\};", unique).group(1)
        codes = re.findall(r'MakeItemCode\("(....)"\)', initializer)
        self.assertEqual(codes, ["lucb", "lucc", "lucd", "cm2f", "dcbl", "dcho", "rtmo", "dcso", "rtmv"])
        self.assertIn("StepDrops[static_cast<size_t>(RollRand()) % std::size(StepDrops)]", unique)
        self.assertEqual(sum(codes[roll % len(codes)] == "dcbl" for roll in range(32768)), 3641)

    def test_stat_211_is_the_map_marker_and_does_not_trigger_a_drop(self):
        root = Path(__file__).resolve().parents[2]
        dt.need(self)
        marker = next(r for r in dt.rows("itemstatcost") if r["Stat"] == "map_glob_boss_dropubermats")
        self.assertEqual(marker["*ID"], "387")
        item = next(r for r in dt.rows("uniqueitems") if r["index"] == "Outer Void Map")
        prop = next(i for i in range(1, 13) if item[f"prop{i}"] == "map-glob-boss-dropubermats")
        self.assertEqual((item[f"min{prop}"], item[f"max{prop}"]), ("1", "1"))
        maps = root / "plugin/core-events/maps"
        routes = (maps / "native_stats.h").read_text(encoding="utf-8")
        area = (maps / "native_area.cpp").read_text(encoding="utf-8").split("void MapBossEssenceDrop(", 1)[1]
        unique = (maps / "native_unique.cpp").read_text(encoding="utf-8").split("auto OuterVoidStep(", 1)[1]
        self.assertIn("{387, Route::Area, 9}", routes)
        for body in (area.split("\n}", 1)[0], unique.split("\n}", 1)[0]):
            self.assertNotRegex(body, r"AreaSlot|AreaEntries|\b(?:211|387)\b|UnitStat")


if __name__ == "__main__":
    unittest.main()
