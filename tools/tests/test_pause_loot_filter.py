"""Esc > Loot Filter in every character mode (#3100). D2R's Loot Filter button is only in the RotW pause layouts
(pauselayoutgarden*); the mod's Classic/Expansion pause layouts are D2RLoader 1.4's own with that native row added, so
settings-host's PausePanelMessage:OpenLootFilter route opens the filter's panel there too. D2R opens its own screen for RotW
characters only, so the host hides that button (settings_rows::PauseLootFilterWidgets) while the filter's panel cannot open."""
import json
import re
import tomllib
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LAYOUTS = ROOT / "files/data/global/ui/layouts"
OPEN = "PausePanelMessage:OpenLootFilter"
# layouts hold // and /* */ comments and trailing commas
TOKEN = re.compile(r'"(?:\\.|[^"\\])*"|//[^\n]*|/\*.*?\*/', re.S)
# the rows each layout keeps from D2RLoader 1.4's copy, Recreate Game included
KEPT = {
    "pauselayouthd.json": ["Settings", "Exit", "RecreateGame", "ReturnToGame"],
    "controller/pauselayouthd.json": ["MessageLog", "Settings", "Help", "Exit", "RecreateGame"],
}


def load(path: Path):
    text = TOKEN.sub(lambda m: m.group(0) if m.group(0).startswith('"') else "", path.read_text("utf-8"))
    return json.loads(re.sub(r",(\s*[}\]])", r"\1", text))


def widgets(node):
    yield node
    for child in node.get("children", []):
        yield from widgets(child)


class PauseLootFilter(unittest.TestCase):
    def test_one_loot_filter_button_and_the_loader_rows_kept(self):
        for name, kept in KEPT.items():
            with self.subTest(layout=name):
                root = load(LAYOUTS / name)
                self.assertEqual(root["name"], "PauseLayout")
                buttons = {w["name"]: w.get("fields", {}) for w in widgets(root) if w.get("type") == "ButtonWidget"}
                opens = [n for n, f in buttons.items() if f.get("onClickMessage") == OPEN]
                self.assertEqual(opens, ["LootFilter"], "exactly one Loot Filter button")
                self.assertEqual(buttons["LootFilter"].get("textString"), "@d2r:LootFilter")
                for row in kept:
                    self.assertIn(row, buttons)
                self.assertEqual(buttons["RecreateGame"].get("onClickMessage"), "PausePanelMessage:RecreateGame")
                self.assertNotIn("Chronicle", buttons, "Chronicle is RotW's own row")

    def test_beams_and_glows_have_separate_focusable_toggles(self):
        defaults = tomllib.loads((ROOT / "companions/config/loot-filter.toml").read_text("utf-8"))["loot-filter"]
        panel = load(LAYOUTS / "aa-settings-host/lootfilterhd.json")
        table, = (w for w in widgets(panel) if w["name"] == "FilterTable")
        self.assertTrue(table["fields"]["generateFocusLinks"])
        rows = table["children"]
        names = [row["name"] for row in rows]
        start = names.index("Row loot-filter/loot-filter_light_beams")
        for i, key in enumerate(("light_beams", "light_glows"), start):
            self.assertIs(defaults[key], True)
            name = "loot-filter/loot-filter_" + key
            self.assertEqual(names.count("Row " + name), 1)
            label, button = rows[i]["children"]
            self.assertEqual(label["fields"]["text"], key.replace("_", " ").title())
            self.assertEqual(button["type"], "ButtonWidget")
            self.assertEqual(button["name"], name + ":off")
            self.assertEqual(button["fields"]["onClickMessage"], "PanelManager:OpenPanel:aa-settings-host/" + name)
            self.assertEqual(button["children"][0]["name"], name + ":on")

    def test_controller_focus_reaches_loot_filter(self):
        root = load(LAYOUTS / "controller/pauselayouthd.json")
        nav = {w["name"]: w.get("fields", {}).get("navigation", {}) for w in widgets(root)}
        for name, links in nav.items():
            for way, target in links.items():
                self.assertIn(target["name"], nav, f"{name} {way} goes to a missing widget")
        self.assertEqual(nav["RecreateGame"]["down"]["name"], "LootFilter")
        self.assertEqual(nav["LootFilter"]["up"], {"name": "RecreateGame"})  # down: Season Challenges (#3495)

    def test_controller_focus_lands_on_the_first_row_of_the_panel(self):
        # D2R's focus manager focuses nothing in a panel without a defaultWidget, and A presses only a focused button (#3946)
        panel = load(LAYOUTS / "aa-settings-host/lootfilterhd.json")
        table, = (w for w in widgets(panel) if w["name"] == "FilterTable")
        first = table["children"][0]["children"][1]
        self.assertEqual(first["type"], "DropdownListWidget")
        self.assertEqual(panel["fields"].get("defaultWidget"), first["name"])

    def test_rotw_and_legacy_keep_their_native_layouts(self):
        # D2R has no legacy loot filter screen
        for name in ("pauselayout.json", "pauselayoutgarden.json"):
            self.assertFalse((LAYOUTS / name).exists(), name)
        # RotW's are D2RLoader 1.4's copies with only the Season Challenges row added (#3495, one duplicate pointSize
        # dropped): the native Loot Filter and Chronicle buttons stay single
        for name in ("pauselayoutgardenhd.json", "controller/pauselayoutgardenhd.json"):
            root = load(LAYOUTS / name)
            self.assertEqual(root["name"], "PauseLayoutGarden")
            buttons = [w["name"] for w in widgets(root) if w.get("type") == "ButtonWidget"]
            self.assertEqual(buttons.count("LootFilter"), 1, name)
            self.assertEqual(buttons.count("Chronicle"), 1, name)

    def test_settings_host_routes_the_native_message(self):
        source = (ROOT / "plugin/settings-host/plugin.cpp").read_text("utf-8")
        target, command = OPEN.split(":")
        self.assertIn(f'std::strcmp(event->target, "{target}") == 0 && std::strcmp(event->command, "{command}") == 0',
                      source)

    def test_host_hides_the_classic_button_by_its_layout_names(self):
        rows = (ROOT / "plugin/settings-host/rows.h").read_text("utf-8")
        panel = re.search(r'PausePanel\[\] = "([^"]+)"', rows).group(1)
        names = re.findall(r'"([^"]+)"', re.search(r"PauseLootFilterWidgets\[\] = \{([^}]*)\}", rows).group(1))
        found = set()
        for name in KEPT:
            root = load(LAYOUTS / name)
            self.assertEqual(root["name"], panel)
            found |= {w["name"] for w in widgets(root)} & set(names)
        self.assertEqual(found, set(names), "every widget the host hides is in a shipped pause layout")
        self.assertIn("LootFilter", names)


if __name__ == "__main__":
    unittest.main()
