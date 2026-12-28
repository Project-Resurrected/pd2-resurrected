"""#3960: Attack and the four dragon finishing moves use up every charge, as in PD2 (its release, 1.13c D2Game
+0x91b70, frees the charge state for these five skills). D2R's release (0x56c3e0, build 93847) takes prgchargesconsumed
charges and keeps the rest, and its own rows hold 1."""
import unittest

import data_tables

FINISHERS = ("Attack", "Dragon Talon", "Dragon Claw", "Dragon Tail", "Dragon Flight")
MAX_CHARGES = 3


class FinisherCharges(unittest.TestCase):
    def test_a_finisher_uses_every_charge(self):
        data_tables.need(self)
        used = {row["skill"]: row["prgchargesconsumed"] for row in data_tables.rows("skills")}
        for skill in FINISHERS:
            with self.subTest(skill=skill):
                self.assertGreaterEqual(int(used[skill] or 0), MAX_CHARGES)


if __name__ == "__main__":
    unittest.main()
