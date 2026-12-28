"""#3806: a flame is heard through TravelSound; the client does not collide the trap's flames, so HitSound stays silent."""
import unittest

import data_tables


class InfernoSentrySound(unittest.TestCase):
    def test_the_flames_sound_like_infernos(self):
        data_tables.need(self)
        rows = {r["Missile"]: r for r in data_tables.rows("missiles")}
        inferno = rows["infernoflame1"]["TravelSound"]
        self.assertEqual(inferno, "sorceress_inferno")
        for name in ("inferno sentry 1", "inferno sentry 2"):
            row = rows[name]
            self.assertEqual((row["TravelSound"], row["HitSound"], row["ClientCol"]), (inferno, "", ""), name)


if __name__ == "__main__":
    unittest.main()
