"""#4135: an item's Combustion is drawn as the server makes it.

ItemEffect 1 keeps srvdofunc: calc2 flames around the caster (novas.cpp). ItemCltEffect 10 is D2R's client half of an item nova
(95032 0x2b2840), 64 missiles around the target, and belongs to ItemEffect 187 alone.
"""
import unittest

import data_tables


class ItemCombustionDrawn(unittest.TestCase):
    def test_the_client_draws_the_servers_ring(self):
        data_tables.need(self)
        row = next(r for r in data_tables.rows("skills") if r["skill"] == "Combustion")
        self.assertEqual((row["srvdofunc"], row["ItemEffect"]), ("190", "1"))
        self.assertEqual((row["cltdofunc"], row["ItemCltEffect"]), ("120", ""))


if __name__ == "__main__":
    unittest.main()
