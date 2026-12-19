"""Esc > Season Challenges (#3495). The pause row ships hidden in every HD pause layout and the plugin shows it only on the
Alpha opt-in, so Standard keeps a stock menu; the panel layout has every widget season_challenges.cpp fills."""
import re
import unittest
from pathlib import Path

from test_pause_loot_filter import LAYOUTS, ROOT, load, widgets

OPEN = "PanelManager:OpenPanel:core-rules/SeasonChallenges"
SOURCE = (ROOT / "plugin/core-rules/alpha/season_challenges.cpp").read_text("utf-8")
# layout -> the button the row sits after
PAUSE = {
    "pauselayoutgardenhd.json": "Chronicle",
    "controller/pauselayoutgardenhd.json": "Chronicle",
    "pauselayouthd.json": "LootFilter",
    "controller/pauselayouthd.json": "LootFilter",
}


def const(name: str) -> str:
    return re.search(rf'{name}(?:\[\])? = "?([^";]+)"?;', SOURCE).group(1)


class SeasonChallengesPanel(unittest.TestCase):
    def test_pause_row_is_hidden_after_its_neighbour(self):
        for name, above in PAUSE.items():
            with self.subTest(layout=name):
                buttons = [w for w in widgets(load(LAYOUTS / name)) if w.get("type") == "ButtonWidget"]
                names = [w["name"] for w in buttons]
                rows = [w for w in buttons if w["fields"].get("onClickMessage") == OPEN]
                self.assertEqual([w["name"] for w in rows], [const("PauseButton")])
                self.assertIs(rows[0]["fields"]["visible"], False, "Standard: hidden until the plugin shows it")
                self.assertEqual(names.index(const("PauseButton")), names.index(above) + 1)

    def test_controller_focus_reaches_the_row(self):
        for name, above in PAUSE.items():
            if not name.startswith("controller/"):
                continue
            nav = {w["name"]: w.get("fields", {}).get("navigation", {}) for w in widgets(load(LAYOUTS / name))}
            for widget, links in nav.items():
                for way, target in links.items():
                    self.assertIn(target["name"], nav, f"{name}: {widget} {way} goes to a missing widget")
            self.assertEqual(nav[above]["down"], {"name": "SeasonChallenges"})
            self.assertEqual(nav["SeasonChallenges"], {"up": {"name": above}})

    def test_plugin_shows_the_row_only_on_the_alpha_opt_in(self):
        self.assertIn("const bool on = persistence::ChallengeFactsOn();", SOURCE)
        self.assertIn("Show(pause, PauseButton, on, true);", SOURCE)
        layouts = re.search(r"PauseLayouts\[\] = \{([^}]*)\}", SOURCE).group(1)
        self.assertEqual(set(re.findall(r'"([^"]+)"', layouts)),
                         {load(LAYOUTS / name)["name"] for name in PAUSE})
        # the panel only reads: Standard writes no challenge file, and the facts writer stays player_persistence's
        self.assertNotRegex(SOURCE, r"ofstream|WriteFile|MoveFileEx")

    def test_panel_has_every_widget_the_plugin_fills(self):
        panel = load(LAYOUTS / "core-rules/SeasonChallengeshd.json")
        self.assertEqual(panel["name"], const("Panel"))
        self.assertEqual(panel["name"], "core-rules/" + const("PanelId"))
        found = {w["name"]: w for w in widgets(panel)}
        rows = int(const("constexpr size_t Rows"))
        for n in range(rows):
            for part in ("Line", "Done", "Pending", "Expand", "Expanded"):
                self.assertIn(f"{part}{n}", found)
            self.assertEqual(found[f"Expand{n}"]["fields"]["onClickMessage"], f"{OPEN}/Expand{n}")
            self.assertIs(found[f"Expand{n}"]["fields"]["visible"], False)
        self.assertNotIn(f"Line{rows}", found)
        for name in ("SeasonText", "TotalText", "StatusText", "PageText", "NextPage"):
            self.assertIn(name, found)
            self.assertIn(f'"{name}', SOURCE)
        self.assertEqual(found["NextPage"]["fields"]["onClickMessage"], f"{OPEN}/NextPage")
        table = found["ChallengeTable"]["fields"]
        self.assertTrue(table["generateFocusLinks"], "the D-pad moves between the rows")
        self.assertEqual(found["CloseButton"]["fields"]["onClickMessage"], f"PanelManager:TogglePanel:{const('Panel')}")
        # confirmed and pending draw in different colours
        self.assertNotEqual(found["Done0"]["fields"]["style"]["fontColor"], found["Pending0"]["fields"]["style"]["fontColor"])


if __name__ == "__main__":
    unittest.main()
