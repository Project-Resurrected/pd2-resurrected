"""The map item types keep PD2's tier chain (#2373). Cartographer's catalogue tests retired with its data (#2377)."""
import unittest

import data_tables

class CartographerCatalogueRowsTests(unittest.TestCase):
    def test_tier_types_chain_t3m_t2m_t1m_to_cmap_and_no_map_is_always_magic(self):
        data_tables.need(self)
        types = {r["Code"]: r for r in data_tables.rows("itemtypes")}
        for c in ("cmap", "t1m", "t2m", "t3m"):
            r = types[c]
            assert (r["Magic"], r["Rare"], r["Normal"]) == ("0", "1", "0"), c
            assert c == "cmap" or (r["Equiv1"], r["Equiv2"]) == ({"t1m": "cmap", "t2m": "t1m", "t3m": "t2m"}[c], ""), c  # PD2's chain (#2373): a t1m affix also rolls on T2 and T3
