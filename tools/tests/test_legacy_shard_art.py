"""#3844: PD2's ground picture flpwss exists nowhere, so Legacy drew nothing for the items that named it."""
import unittest

import data_tables


class LegacyShardArt(unittest.TestCase):
    def test_pd2_shards_use_the_picture_of_d2rs_shards(self):
        data_tables.need(self)
        flippy = {r["code"]: r["flippyfile"] for r in data_tables.rows("misc")}
        self.assertNotIn("flpwss", flippy.values())
        self.assertEqual({flippy[c] for c in ("wss", "imrn", "dcho", "cwss", "iwss", "irrn")}, {flippy["xa1"]})


if __name__ == "__main__":
    unittest.main()
