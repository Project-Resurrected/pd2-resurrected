"""Split Throw's weapons fly back to the thrower: the server and each client start the same row (#4011)."""
import csv
import unittest

from data_tables import committed_csv_rows


class SplitThrowReturns(unittest.TestCase):
    def test_both_halves_start_the_same_return(self):
        rows = {row["Missile"]: row for row in committed_csv_rows("missiles", quoting=csv.QUOTE_NONE)}
        for weapon in ("axe", "knife", "jav", "glaive", "pilum"):
            with self.subTest(weapon=weapon):
                thrown, back = rows[f"splitthrow{weapon}"], rows[f"splitthrow{weapon}return"]
                self.assertEqual((thrown["pSrvHitFunc"], thrown["HitSubMissile1"]), ("65", back["Missile"]))
                self.assertEqual((thrown["pCltHitFunc"], thrown["CltHitSubMissile1"]), ("73", back["Missile"]))
                self.assertEqual(thrown["pCltDoFunc"], "82")
                self.assertEqual((back["pSrvDoFunc"], back["pCltDoFunc"]), ("46", "78"))


if __name__ == "__main__":
    unittest.main()
