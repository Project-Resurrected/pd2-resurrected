"""core-events map darkness (#3457): the HD TaintedSun post site's signature and the offsets read from it agree."""
import re
import unittest
from pathlib import Path

SRC = (Path(__file__).resolve().parents[2] / "plugin" / "core-events" / "level_fx.cpp").read_text(encoding="utf-8")


class MapDarkness(unittest.TestCase):
    def test_signature_offsets(self):
        site = re.search(r'VisPostSite\[\] = "([^"]+)"', SRC).group(1).split()
        signal = int(re.search(r"TaintedSunSignal = (0x[0-9a-f]+)", SRC).group(1), 16)
        for name in ("VisBus", "VisTaintedSun"):
            at, nxt = map(int, re.search(name + r' \{"\w+", "levelfx", sigscan::Kind::Rip, (\d+), (\d+), VisPostSite\}', SRC).groups())
            self.assertEqual(site[at - 1], "e8", name + ": `at` is not a call's rel32")
            self.assertEqual(nxt, at + 4, name + ": `next` is not the call's end")
            self.assertEqual(site[at:nxt], ["??"] * 4, name)
        # lea rcx, [rax + signal] sits just before the post call
        lea = site[-12:-5]
        self.assertEqual(lea[:3], ["48", "8d", "88"])
        self.assertEqual(int("".join(reversed(lea[3:])), 16), signal)


if __name__ == "__main__":
    unittest.main()
