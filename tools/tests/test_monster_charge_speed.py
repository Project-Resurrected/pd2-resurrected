"""#3803: D2R's charge start adds calc2 to the run speed; its client adds Param1. They must be the same number."""
import unittest

import data_tables

CHARGE_START = "31"  # srvstfunc


class MonsterChargeSpeed(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.skills = {r["skill"]: r for r in data_tables.rows("skills")}

    def test_the_server_charges_as_fast_as_the_client_draws(self):
        rows = [r for r in self.skills.values() if r["srvstfunc"] == CHARGE_START and r["skill"] != "SerpentCharge"]
        self.assertGreaterEqual(len(rows), 3)  # SerpentCharge: D2R's own row has calc2 0
        for r in rows:
            self.assertEqual((r["Param1"], r["calc2"]), ("150", "par1"), r["skill"])

    def test_duriel_uses_such_a_charge(self):
        duriel = next(r for r in data_tables.rows("monstats") if r["Id"] == "duriel")
        used = [duriel[f"Skill{i}"] for i in range(1, 9)]
        self.assertTrue(any(self.skills[s]["srvstfunc"] == CHARGE_START for s in used if s), used)


if __name__ == "__main__":
    unittest.main()
