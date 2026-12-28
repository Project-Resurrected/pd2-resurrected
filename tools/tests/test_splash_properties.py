"""#3809: a splash property without its skill shows its line but never splashes."""
import unittest

import data_tables


class SplashProperties(unittest.TestCase):
    def test_every_splash_property_names_the_splash_skill(self):
        """Param is the skill id, min the chance, max the splash level (properties func 11)."""
        data_tables.need(self)
        skill = next(r["*Id"] for r in data_tables.rows("skills") if r["skill"] == "proc_SplashDamage")
        slots = [("uniqueitems", "prop%s", "par%s", "min%s", "max%s", range(1, 13)),
                 ("setitems", "prop%s", "par%s", "min%s", "max%s", range(1, 10)),
                 ("setitems", "aprop%s", "apar%s", "amin%s", "amax%s", [f"{n}{x}" for n in range(1, 6) for x in "ab"]),
                 ("automagic", "mod%scode", "mod%sparam", "mod%smin", "mod%smax", range(1, 4))]
        found, wrong = 0, []
        for table, code, par, low, high, numbers in slots:
            for r in data_tables.rows(table):
                for n in numbers:
                    if r[code % n] not in ("splash", "map-mon-splash"):
                        continue
                    found += 1
                    if r[par % n] != skill or int(r[low % n]) < 100 or int(r[high % n]) < 1:
                        wrong.append((table, r.get("index") or r["Name"], code % n, r[par % n], r[low % n], r[high % n]))
        self.assertGreater(found, 200)
        self.assertEqual(wrong, [])


if __name__ == "__main__":
    unittest.main()
