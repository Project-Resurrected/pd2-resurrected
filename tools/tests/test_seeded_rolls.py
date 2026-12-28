"""The C runtime's rand() starts at seed 1 on every thread, so a bare std::rand() gives the same rolls after each start
of the game (#3821). In core-events only the helpers that seed the thread first may call it."""
import re
import unittest
from pathlib import Path

EVENTS = Path(__file__).resolve().parents[2] / "plugin/core-events"


class SeededRolls(unittest.TestCase):
    def test_rand_is_called_only_where_it_is_seeded(self):
        helpers = 0
        for path in sorted(EVENTS.rglob("*.cpp")):
            text = re.sub(r"//[^\n]*", "", path.read_text("utf-8"))
            for function in re.split(r"^}", text, flags=re.M):
                if "std::rand()" in function:
                    with self.subTest(path.relative_to(EVENTS).as_posix()):
                        self.assertIn("std::srand(", function)
                    helpers += 1
        self.assertGreater(helpers, 0)


if __name__ == "__main__":
    unittest.main()
