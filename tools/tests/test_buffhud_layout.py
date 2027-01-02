"""The Buff HUD is drawn under panels, the popped belt and the skill picker (#4157). Its stock layout has priority 101, over
D2R's mouse HUD (100) and every in-game panel (0 and up), and its slots share the screen with them. The mod replaces that
layout (PluginSDK: the active mod wins over a plugin's MPQ) with one value changed."""
import hashlib
import json
import re
import unittest
from pathlib import Path

LAYOUTS = Path(__file__).resolve().parents[2] / "files/data/global/ui/layouts"
LAYOUT = LAYOUTS / "buffhud/BuffHudhd.json"
STOCK = "ed0c764352ce440ff2c3f9533c7a3202089762ec0ffdfd2f1f52ffa056e634df"  # Buff HUD 1.3.1+rev.3, BuffHudhd.json
HEIGHT, CELL = 2160, 98
PANEL_ANCHOR = 858  # $RightPanelAnchor of D2R's _profilehd.json: 0.397 of the height
# D2R's own layouts: hudpanelhd.json (mouse: priority 100, HUD at -1454, -412, belt at 1704, 278 with cells at 12, 6 and a
# padding of 27 x 15; controller: -3), controlleroverlayhd.json (-2) and skillselecthd.json (bottom at -320, 1440 wide).
MOUSE_HUD, CONTROLLER_OVERLAY, PANEL = 100, -2, 0
BELT = [(-1454 + 1704 + 12 + c * (CELL + 27), -412 + 278 + 6 - r * (CELL + 15), CELL, CELL) for r in range(4) for c in range(4)]
SKILL_PICKER = (-720, -320 - 2 * CELL, 1440, 2 * CELL)  # its lowest row, two cells high at least
TOKEN = re.compile(r'"(?:\\.|[^"\\])*"|//[^\n]*|/\*.*?\*/', re.S)


def load(path):
    text = TOKEN.sub(lambda m: m.group(0) if m.group(0).startswith('"') else "", path.read_text("utf-8-sig"))
    return json.loads(re.sub(r",(\s*[}\]])", r"\1", text))


def over(a, b):
    return a[0] < b[0] + b[2] and b[0] < a[0] + a[2] and a[1] < b[1] + b[3] and b[1] < a[1] + a[3]


class BuffHudLayout(unittest.TestCase):
    def setUp(self):
        self.root = load(LAYOUT)
        grid = self.root["children"][0]
        origin = grid["fields"]["rect"]
        rects = [c["fields"]["rect"] for c in grid["children"] if c["name"].startswith("BuffSlot")]
        # from the middle of the screen's foot, like the HUD
        self.slots = [(origin["x"] + r["x"], origin["y"] + r["y"], r["width"], r["height"]) for r in rects]

    def test_only_the_priority_differs_from_the_stock_layout(self):
        text = LAYOUT.read_bytes()
        self.assertEqual(text.count(b'"priority": -1\n'), 1)
        self.assertEqual(hashlib.sha256(text.replace(b'"priority": -1\n', b'"priority": 101\n')).hexdigest(), STOCK)
        self.assertEqual(self.root["name"], "buffhud/BuffHud")

    def test_drawn_over_the_controller_hud_and_under_the_rest(self):
        priority = self.root["fields"]["priority"]
        self.assertGreater(priority, CONTROLLER_OVERLAY)
        self.assertLess(priority, PANEL)
        self.assertLess(priority, MOUSE_HUD)

    def test_slots_share_the_screen_with_what_they_must_not_cover(self):
        self.assertEqual(len(self.slots), 21)
        potions = [any(over(slot, cell) for slot in self.slots) for cell in BELT]
        self.assertEqual(potions, [False] * 12 + [True] * 3 + [False])  # three of the four potions in the top row
        self.assertTrue(all(over(slot, SKILL_PICKER) for slot in self.slots[:7]))
        inventory = load(LAYOUTS / "playerinventoryoriginallayouthd.json")
        self.assertNotIn("priority", inventory["fields"])
        panel = inventory["fields"]["rect"]
        grid = next(c for c in inventory["children"] if c["name"] == "grid")["fields"]
        top, count = PANEL_ANCHOR + panel["y"] + grid["rect"]["y"] - HEIGHT, grid["cellCount"]
        for width, covered in ((3840, 0), (3456, 3), (2880, 3)):  # 16:9, 16:10, 4:3: inventory rows under a slot
            left = width // 2 + panel["x"] + grid["rect"]["x"]
            rows = [(left, top + r * CELL, count["x"] * CELL, CELL) for r in range(count["y"])]
            self.assertEqual(sum(any(over(slot, row) for slot in self.slots) for row in rows), covered, width)


if __name__ == "__main__":
    unittest.main()
