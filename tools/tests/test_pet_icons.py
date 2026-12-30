"""#3839: a pet icon name that no file has leaves the pet's entry without a picture."""
import subprocess
import unittest
from pathlib import PurePosixPath

import data_tables

# D2R's own pictures in hd/global/ui/hireables, lower case
D2R_ICONS = {
    "act2hireableicon", "act3hireableicon", "barbhirable_icon", "bear", "binddemon", "bloodgolumicon", "cycleoflife",
    "defiler", "earthgolumicon", "firegolumicon", "heartofwolverine", "khazra", "metalgolumicon", "oaksage",
    "plaguepoppy", "raven", "revivedicon", "rogueicon", "shadowassassin", "skeletonicon", "skeletonmageicon",
    "spiritofbarbs", "tainted", "valkarieicon", "vines", "wolf",
}
NO_STAND_IN = {"traplightningicon", "trapfireicon"}  # the Assassin's traps: D2R has no picture that fits


class PetIcons(unittest.TestCase):
    def test_every_pet_icon_has_a_picture(self):
        data_tables.need(self)
        files = subprocess.check_output(["git", "ls-files", "files/data/hd/global/ui/hireables"], cwd=data_tables.ROOT, text=True)
        own = {PurePosixPath(f).stem.lower() for f in files.splitlines()}
        named = {r[c].lower() for r in data_tables.rows("pettype") for c in ("baseicon", "micon1", "micon2", "micon3", "micon4") if r[c]}
        self.assertEqual(named - own - D2R_ICONS - NO_STAND_IN, set())


if __name__ == "__main__":
    unittest.main()
