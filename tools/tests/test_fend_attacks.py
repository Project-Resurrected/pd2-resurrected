"""#4118: Fend's client start draws as many attacks as its server start makes."""
import unittest

import data_tables

# D2R's pairs of multi-attack starts. Server 37 (0x5582a0) and client 53 (0x2af700) take calc1 attacks; server 9 (0x5583d0)
# and client 14 (0x2af8b0) take calc1 or the enemies in reach, whichever is less.
STARTS = {"37": "53", "9": "14"}


class FendAttacks(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.skills = {r["skill"]: r for r in data_tables.rows("skills")}

    def test_client_and_server_start_count_attacks_alike(self):
        for skill in ("Fend", "Zeal", "Fury"):
            row = self.skills[skill]
            self.assertEqual((row["srvdofunc"], row["cltdofunc"]), ("13", "21"), skill)
            self.assertEqual(row["cltstfunc"], STARTS[row["srvstfunc"]], skill)


if __name__ == "__main__":
    unittest.main()
