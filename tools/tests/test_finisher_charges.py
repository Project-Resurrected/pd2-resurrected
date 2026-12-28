"""#3960: Attack and the four dragon finishing moves use up every charge, as in PD2 (its release, 1.13c D2Game
+0x91b70, frees the charge state for these five skills). Left Hand Swing is not in PD2's set (0x10190ae0), so it uses none.
D2R's release (0x56c3e0, build 93847) takes prgchargesconsumed charges and keeps the rest, and its own rows hold 1."""
import unittest

import data_tables

CHARGES_USED = {"Attack": "3", "Left Hand Swing": "0", "Dragon Talon": "3", "Dragon Claw": "3", "Dragon Tail": "3",
                "Dragon Flight": "3"}


class FinisherCharges(unittest.TestCase):
    def test_a_finisher_uses_every_charge_and_the_off_hand_none(self):
        data_tables.need(self)
        used = {row["skill"]: row["prgchargesconsumed"] for row in data_tables.rows("skills")}
        self.assertEqual({skill: used[skill] for skill in CHARGES_USED}, CHARGES_USED)


if __name__ == "__main__":
    unittest.main()
