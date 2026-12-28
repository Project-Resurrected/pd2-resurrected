"""#3769: PD2's rows cannot name a sound only D2R has; an import that copies them over D2R's loses it."""
import unittest

import data_tables

ORGANS = {"dhn": "item_diablos_horn_hd", "bey": "item_baals_eye_hd", "mbr": "item_mephistos_brain_hd"}


class D2ROnlySounds(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        self.sounds = {r["Sound"].lower() for r in data_tables.rows("sounds")}

    def test_skeletons_have_an_idle_sound(self):
        rows = {r["Id"]: r for r in data_tables.rows("monsounds")}
        for i in ("skeleton", "sk_archer", "sk_mage", "necroskeleton"):
            self.assertEqual((rows[i]["Neutral"], rows[i]["NeuTime"]), ("skeleton_neutral1", "300"), i)
        self.assertIn("skeleton_neutral1", self.sounds)

    def test_the_uber_organs_have_their_own_sounds(self):
        rows = {r["code"]: r for r in data_tables.rows("misc")}
        for code, sound in ORGANS.items():
            self.assertEqual((rows[code]["dropsound"], rows[code]["usesound"]), (sound, sound), code)
            self.assertIn(sound, self.sounds)


if __name__ == "__main__":
    unittest.main()
