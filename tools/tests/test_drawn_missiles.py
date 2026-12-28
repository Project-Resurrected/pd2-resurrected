"""#3921: the missile the client draws flies as far, and burns as long, as the server's missile that hits."""
import unittest

import data_tables

FLIGHT = ("Vel", "MaxVel", "VelLev", "Accel", "Range", "SHitCalc1", "CHitCalc1")


class DrawnMissiles(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.skills = {r["skill"]: r for r in data_tables.rows("skills")}
        self.missiles = {r["Missile"].lower(): r for r in data_tables.rows("missiles")}

    def flight(self, name):
        return {c: self.missiles[name.lower()][c] or "0" for c in FLIGHT}

    def test_the_client_draws_the_flight_of_the_servers_missile(self):
        for skill, column in (("Strafe", "missilea"), ("Strafe", "missileb"), ("DoppleZonStrafe", "missilea"),
                              ("MephFrostNova", "missilea"), ("PrimeBolt", "missilea"), ("BloodRavenImmo", "missile"),
                              ("Frost Nova", "missilea"), ("Immolation Arrow", "missile")):
            row = self.skills[skill]
            drawn, real = row["clt" + column], row["srv" + column]
            self.assertEqual(self.flight(drawn), self.flight(real), (skill, drawn, real))
            self.assertEqual(self.missiles[drawn.lower()]["CelFile"], self.missiles[real.lower()]["CelFile"], skill)


if __name__ == "__main__":
    unittest.main()
