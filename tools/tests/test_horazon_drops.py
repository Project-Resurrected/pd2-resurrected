"""Horazon drops six maps from PD2's Map Tier pools by tier and opens a native portal (#959, #2362)."""
import unittest
from pathlib import Path

TEXT = (Path(__file__).resolve().parents[2] / "plugin" / "core-events" / "horazon.cpp").read_text(encoding="utf-8")


class HorazonDrops(unittest.TestCase):
    def test_six_rolls_from_the_tier_pools(self):  # PD2 0x377ca0: T1 3/2/1, T2 1/3/2, T3 1/2/3
        self.assertIn('MapPools[] = {"Map Tier 1", "Map Tier 2", "Map Tier 3"}', TEXT)
        self.assertIn("PoolPicks[3][3] = {{3, 2, 1}, {1, 3, 2}, {1, 2, 3}};", TEXT)
        self.assertNotIn("Cartographer Maps", TEXT)

    def test_no_old_paths(self):  # Cartographer's open-extra is retired (#2367)
        for old in ("DropUniqueMap", "map_stats.h", "cartographer_open_extra_v1.h", "openExtra("):
            self.assertNotIn(old, TEXT)

    def test_missile_and_pet_kills_roll_for_their_owner(self):  # #3580; PlayerOwner itself: invader_owner_check
        owner = TEXT.index("Unit* killer = pd2::lan::PlayerOwner(game, event->killer);")
        self.assertLess(owner, TEXT.index("killer = killer != nullptr || client == nullptr ? killer"))  # then the first client

    def test_native_portal_on_native_levels(self):
        self.assertIn("native_map::IsNativeMapLevel(level)", TEXT)
        self.assertIn("native_open::HorazonLevel(", TEXT)
        self.assertIn("native_open::LevelBuilt)", TEXT)
        self.assertIn("OpenEventPortal(", TEXT)


if __name__ == "__main__":
    unittest.main()
