"""#3795: a frog demon stays hidden only if its row lets the engine end its hidden sequence in place, on both sides."""
import unittest

import data_tables

HIDDEN = "seq_froghidden"


class FrogDemonSubmerge(unittest.TestCase):
    def test_every_hiding_frog_demon_stays_hidden(self):
        data_tables.need(self)
        rows = [r for r in data_tables.rows("monstats") if HIDDEN in (r[f"Sk{i}mode"] for i in range(1, 9))]
        self.assertGreaterEqual(len(rows), 10)
        for r in rows:
            self.assertEqual((r["BaseId"], r["SplEndGeneric"], r["SplClientEnd"]), ("frogdemon1", "1", "1"), r["Id"])


if __name__ == "__main__":
    unittest.main()
