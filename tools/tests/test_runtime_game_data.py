"""Committed data contracts formerly checked during game runs."""

import csv
import unittest

from data_tables import committed_csv_rows


def _rows(table: str, key: str) -> dict:
    return {row[key]: row for row in committed_csv_rows(table, quoting=csv.QUOTE_NONE)}


class RuntimeGameData(unittest.TestCase):
    def test_blade_fury_delay(self):
        rows = _rows("missiles", "Missile")
        self.assertEqual([name for name, row in rows.items() if row["pSrvDoFunc"] == "48"], ["bladefragment1"])
        blade = rows["bladefragment1"]
        self.assertEqual((blade["NextHit"], blade["NextDelay"], blade["HitSubMissile1"]), ("1", "2", "bladefragment1"))
        self.assertEqual(_rows("skills", "skill")["Blade Fury"]["srvmissilea"], "bladefragment1")

    def test_chilling_armor_melee_retaliation(self):
        skills = _rows("skills", "skill")
        for name in ("Chilling Armor", "Chilling Armor SelfAura"):
            with self.subTest(skill=name):
                row = skills[name]
                self.assertEqual((row["auraevent2"], row["auraeventfunc2"]), ("damagedinmelee", "3"))

    def test_combustion_ring_parameters(self):
        skill = _rows("skills", "skill")["Combustion"]
        missile = _rows("missiles", "Missile")["combustion"]
        # PD2 S14 uses calc2 = par1 = 32 and the same missile movement parameters.
        self.assertEqual((skill["calc2"], skill["Param1"]), ("par1", "32"))
        self.assertEqual(tuple(missile[col] for col in ("Vel", "MaxVel", "VelLev", "Range")), ("20", "20", "", "38"))

    def test_bolt_splash_routes_and_radii(self):
        missiles = _rows("missiles", "Missile")
        expected = {
            "firebolt": ("Fire Bolt", "3"),
            "icebolt": ("Ice Bolt", "3"),
            **{f"blizzard{i}": ("Blizzard", "4") for i in range(1, 5)},
            "chillingarmorbolt": ("Chilling Armor", "4"),
        }
        for name, (skill, radius) in expected.items():
            with self.subTest(missile=name):
                row = missiles[name]
                self.assertEqual((row["Skill"], row["pSrvHitFunc"], row["sHitPar1"]), (skill, "62", radius))

    def test_blessed_hammer_routes(self):
        row = _rows("missiles", "Missile")["blessedhammer"]
        self.assertEqual((row["pSrvDoFunc"], row["pCltDoFunc"]), ("47", "80"))

    def test_ormus_roll_inputs(self):
        robe = _rows("uniqueitems", "index")["Ormus' Robes"]
        slot, = [i for i in range(1, 13) if robe[f"prop{i}"] == "sorc-skill-rand-ctc"]
        self.assertEqual(tuple(robe[f"{key}{slot}"] for key in ("par", "min", "max")), ("2", "12", "26"))

    def test_ring_corruption_roll_and_outcome_take_a_worldstone_shard(self):
        cube = _rows("cubemain", "description")
        for name, opcode in (("add corrupt factor to ring", "18"), ("ring -> destroyed (rare) (25%)", "16")):
            with self.subTest(recipe=name):
                row = cube[name]
                self.assertEqual((row["enabled"], row["op"], row["param"]), ("1", opcode, "414"))
                self.assertEqual((row["input 1"], row["input 2"]), ("ring", "wss,qty=1"))


if __name__ == "__main__":
    unittest.main()
