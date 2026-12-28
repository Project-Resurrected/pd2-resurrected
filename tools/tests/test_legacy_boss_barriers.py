"""#3949: PD2's barrier art (#b, #c) is not in D2R, so Legacy drew nothing where the dungeons' boss barriers stand."""
import unittest

import data_tables


class LegacyBossBarriers(unittest.TestCase):
    def test_barriers_use_the_art_and_frames_of_d2rs_iron_gate(self):
        data_tables.need(self)
        rows = {r["Class"]: r for r in data_tables.rows("objects")}
        # the closed gate stands still; FrameCnt1 stays PD2's, because the plugin times the opening by it
        columns = ["Token", "CycleAnim0", "TR", "TotalPieces"] + [f"FrameCnt{i}" for i in range(8) if i != 1]
        for barrier, gate in (("bossblocker_x", "DoorGateLeft"), ("bossblocker_y", "DoorGateRight")):
            for name in (barrier, barrier + "_warp"):
                with self.subTest(name=name):
                    self.assertEqual([rows[name][c] for c in columns], [rows[gate][c] for c in columns])


if __name__ == "__main__":
    unittest.main()
