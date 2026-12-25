"""Esc > Season Challenges (#3495). The pause row ships hidden in every HD pause layout and the plugin shows it only on the
Alpha opt-in, so Standard keeps a stock menu; the panel layout has every widget season_challenges.cpp fills."""
import re
import sys
import unittest

from test_pause_loot_filter import LAYOUTS, ROOT, load, widgets

sys.path.insert(0, str(ROOT / "tools"))
import season_challenges_layout as gen  # noqa: E402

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
        pool = int(const("constexpr size_t Pool"))
        for name in ("TotalText", "StatusText", "ProgressFill", "ChallengeContent", "ChallengeScroll"):
            self.assertIn(name, found)
            self.assertIn(f'"{name}', SOURCE)
        for n in range(pool):
            for part in ("Challenge", "Expand", "Expanded", "Name", "Count", "CountPending", "CountDone", "Detail"):
                self.assertIn(f"{part}{n}", found)
                self.assertIn(f'"{part}"', SOURCE)
            self.assertEqual(found[f"Expand{n}"]["fields"]["onClickMessage"], f"{OPEN}/Expand{n}")
            self.assertIs(found[f"Challenge{n}"]["fields"]["visible"], False, "the plugin shows the catalog's rows")
        self.assertNotIn(f"Challenge{pool}", found)
        self.assertEqual(found["CloseButton"]["fields"]["onClickMessage"], f"PanelManager:TogglePanel:{const('Panel')}")
        # confirmed and pending draw differently: a confirmed count is green, a pending one blue, the rest white
        self.assertEqual(found["CountDone0"]["fields"]["style"]["fontColor"], "$FontColorGreen")
        self.assertEqual(found["CountPending0"]["fields"]["style"]["fontColor"], "$FontColorLightBlue")
        self.assertNotEqual(found["Count0"]["fields"]["style"]["fontColor"], found["CountPending0"]["fields"]["style"]["fontColor"])

    def test_one_scrolling_page_no_pages(self):
        panel = load(LAYOUTS / "core-rules/SeasonChallengeshd.json")
        found = {w["name"]: w for w in widgets(panel)}
        self.assertNotIn("NextPage", found)
        self.assertNotIn("NextPage", SOURCE)
        view, bar = found["ChallengeList"], found["ChallengeScroll"]
        self.assertEqual(view["type"], "ScrollViewWidget")
        self.assertEqual(view["fields"]["scrollControllerName"], "ChallengeScroll")
        self.assertEqual((bar["type"], bar["fields"]["viewName"]), ("ScrollControllerWidget", "ChallengeList"))
        self.assertEqual(view["fields"]["rect"]["height"], int(re.search(r"ListHeight = (\d+)", SOURCE).group(1)))
        self.assertEqual([c["name"] for c in view["children"]], ["ChallengeContent"])

    def test_plugin_sizes_match_the_layout_tokens(self):
        for cpp, token in (("RowHeight", gen.ROW_H), ("LineHeight", gen.LINE_H), ("DetailTop", gen.DETAIL_TOP),
                           ("ListHeight", gen.LIST_H), ("FillWidth", gen.FILL_W),
                           ("CardGap", gen.CARD_GAP)):
            self.assertEqual(int(re.search(rf"{cpp} = (\d+)", SOURCE).group(1)), token, cpp)
        # the reference's tall card: about 674 x 874 px at 1080p (1080p shows half a layout unit), centred, on screen
        self.assertTrue(660 <= gen.FRAME_W / 2 <= 700 and 840 <= gen.FRAME_H / 2 <= 880, (gen.FRAME_W, gen.FRAME_H))
        self.assertAlmostEqual(gen.FRAME_W / gen.FRAME_H, 0.78, delta=0.015)
        self.assertEqual(gen.FRAME_TOP * 2 + gen.FRAME_H, 2160)
        # detail lines wrap so a line fits DETAIL_W at about 9.4 px a character (Exocet at the medium size)
        chars = int(re.search(r"DetailChars = (\d+)", SOURCE).group(1))
        self.assertLessEqual(chars * 9.4, gen.DETAIL_W / 2)

    def test_controller_focus_walks_the_chevrons(self):
        panel = load(LAYOUTS / "core-rules/SeasonChallengeshd.json")
        self.assertEqual(panel["fields"]["defaultWidget"], "Expand0")
        found = {w["name"]: w for w in widgets(panel)}
        pool = int(const("constexpr size_t Pool"))
        for n in range(pool):
            nav = found[f"Expand{n}"]["fields"]["navigation"]
            self.assertEqual(nav.get("up"), {"name": f"Expand{n - 1}"} if n else None)
            self.assertEqual(nav.get("down"), {"name": f"Expand{n + 1}"} if n + 1 < pool else None)

    def test_a_shown_container_of_controls_stays_enabled(self):
        # #3520: Show() without `true` disables the widget; a disabled row or scroll bar ate every click and focus
        panel = load(LAYOUTS / "core-rules/SeasonChallengeshd.json")
        found = {w["name"]: w for w in widgets(panel)}
        interactive = {"ButtonWidget", "ScrollControllerWidget", "ToggleButtonWidget"}
        calls = re.findall(r'Show\(panel, "(\w+)"( \+ n)?, ([^;]*)\);', SOURCE)
        self.assertTrue(calls)
        for name, pooled, args in calls:
            target = found[name + "0" if pooled else name]
            has_controls = any(w.get("type") in interactive for w in widgets(target)) or target["type"] in interactive
            if has_controls:
                self.assertTrue(args.rstrip().endswith(", true"), f"{name}: shown disabled, its controls go dead")
        self.assertIn("Challenge", [c[0] for c in calls])
        self.assertIn("ChallengeScroll", [c[0] for c in calls])

    def test_a_rebuilt_panel_is_drawn_again_and_takes_focus(self):
        # #3520: a mouse/controller switch rebuilds the widgets from the layout (blank rows, A reached the game)
        found = {w["name"]: w for w in widgets(load(LAYOUTS / "core-rules/SeasonChallengeshd.json"))}
        self.assertIs(found["Undrawn"]["fields"]["visible"], True, "visible as built, so a rebuild shows it")
        self.assertIn('Show(panel, "Undrawn", false);', SOURCE)
        self.assertRegex(SOURCE, r"if \(Rebuilt\(panel\)\) \{\s*g_dirty = true;\s*if \(pad::g_sigs\) pad::g_step = 0;\s*else g_focusTries = \d+;")
        self.assertIn('Find(panel, g_firstChevron, w)', SOURCE)
        self.assertIn("g_widgets->focusWidget(g_context, w)", SOURCE)

    def test_header_is_the_title_one_confirmed_bar_and_a_status_only_when_needed(self):
        found = {w["name"]: w for w in widgets(load(LAYOUTS / "core-rules/SeasonChallengeshd.json"))}
        self.assertEqual(found["Title"]["fields"]["text"], "Challenges")
        self.assertEqual(found["Anchor"]["children"][0]["fields"]["filename"], "PANEL\\PANEL_BG")  # the stock tall frame
        for gone in ("SeasonText", "MilestoneText", "ChallengesTitle"):
            self.assertNotIn(gone, found)
            self.assertNotIn(f'"{gone}"', SOURCE)
        self.assertIs(found["ProgressFill"]["fields"]["clipChildrenDraw"], True)
        self.assertIn("confirmed = view.confirmedDone;", SOURCE, "the bar never counts pending progress")
        for rel in ("pauselayouthd.json", "pauselayoutgardenhd.json", "controller/pauselayouthd.json",
                    "controller/pauselayoutgardenhd.json"):
            text = (LAYOUTS / rel).read_text("utf-8")
            self.assertIn('"textString": "Challenges"', text, rel)
            self.assertNotIn('"textString": "Season Challenges"', text, rel)

    def test_each_row_is_its_own_dark_card_with_no_gold_line(self):
        layout = (LAYOUTS / "core-rules/SeasonChallengeshd.json").read_text("utf-8")
        for gold in ("Divider", "Slot_List_Long", "TooltipBorder"):  # the old divider and hinge card, the gold tooltip frame
            self.assertNotIn(gold, layout)
        found = {w["name"]: w for w in widgets(load(LAYOUTS / "core-rules/SeasonChallengeshd.json"))}
        card = found["Card0"]
        self.assertEqual(card["type"], "NineTileImageWidget")  # scalable art, never focusable or clickable
        self.assertEqual(card["fields"]["filename"], "PANEL\\AdvancedCharacterSheet\\AdvancedCharacterSheet_Cell")
        self.assertEqual(card["fields"]["rect"]["width"], gen.LIST_W)
        self.assertNotIn("onClickMessage", card["fields"])
        self.assertEqual(found["Challenge0"]["children"][0]["name"], "Card0", "drawn first, under the row's text")
        # the plugin grows it over the open how-to and leaves the gap to the next card
        self.assertIn('Place(panel, "Card" + n, 0, height - CardGap);', SOURCE)
        self.assertLess(gen.DETAIL_TOP, gen.CARD_H)

    def test_open_rows_hold_every_detail_line_inside_a_clipped_list(self):
        # #3520 qa 42/44: a fallback font's taller lines ran the last line into the next card. The plugin sizes an open
        # row from LINE_H (Exocet's measured pitch) and strips the colour codes that forced the fallback font.
        found = {w["name"]: w for w in widgets(load(LAYOUTS / "core-rules/SeasonChallengeshd.json"))}
        self.assertIs(found["ChallengeList"]["fields"]["clipChildrenDraw"], True)
        self.assertEqual(gen.LINE_H, 40)
        self.assertIn("return alpha::PlainText(text);", SOURCE)
        grow = re.search(r"const int32_t height = RowHeight \+ \(open \? lines \* LineHeight \+ (\d+) : 0\);", SOURCE)
        self.assertTrue(grow)
        for lines in (1, 2, 12, 40):
            card = gen.ROW_H + lines * gen.LINE_H + int(grow.group(1)) - gen.CARD_GAP
            self.assertLessEqual(gen.DETAIL_TOP + lines * gen.LINE_H, card - 8, lines)
        # no chevron tooltip: D2R drew it over the list (qa 42/44)
        self.assertNotIn("tooltipString", found["Expand0"]["fields"])

    def test_the_pad_open_reuses_the_altars_checked_steps(self):
        # #3520: openPanel skips the controller UI switcher, so D-pad and A reached the game. The altar's fix (#1456,
        # checked in game) is repeated: both panels take the shared entries, no fixed RVA, and its overlay frame call left out.
        altar = (ROOT / "plugin/core-events/altar_panel.cpp").read_text("utf-8")
        shared = (ROOT / "plugin/common/pad_panel.h").read_text("utf-8")
        entries = set(re.findall(r'^inline sigscan::Entry (\w+) \{"\w+", "pad-panel", sigscan::Kind::Code, 0, 0,', shared, re.M))
        self.assertEqual(entries, {"FocusPanel", "FetchPanel", "ResetInput", "PadMode", "ClearFocus", "FocusManager", "OverlayB",
                                   "OverlayC", "FocusWidget", "FindChild", "MessageHandled", "MarkHandled"})
        for source, extra in ((SOURCE, set()), (altar, {"OverlayA"})):  # each resolves all of them, and none has its own copy
            listed = re.search(r"sigscan::Entry\* const (?:Focus)?Sigs\[\] = \{([^}]+)\};", source).group(1)
            self.assertEqual(set(re.findall(r"&(\w+)", listed)), entries | extra)
            self.assertEqual(set(re.findall(r"^sigscan::Entry (\w+) \{", source, re.M)), extra)
        self.assertNotIn("OverlayA", SOURCE, "the overlay's two-panel frame would draw over this panel's own")
        self.assertNotRegex(SOURCE, r"exeBase \+ 0x|rva::")  # signatures only
        self.assertIn("pad::Cleanup();", SOURCE)
        self.assertIn("g_panels->closePanel(g_context, g_handle);", SOURCE)  # B, through the panel's own vtable copy

    def test_owner_spec_no_mark_no_tooltip_green_targets_and_a_close_count(self):
        found = {w["name"]: w for w in widgets(load(LAYOUTS / "core-rules/SeasonChallengeshd.json"))}
        pool = int(const("constexpr size_t Pool"))
        # (1) no hover tooltip on any chevron
        for n in range(pool):
            self.assertNotIn("tooltipString", found[f"Expand{n}"]["fields"], n)
        # (3) no completion icon on a row and no column for one: the count, green once confirmed complete, sits at the
        # card's right edge with padding, clear of the scroll bar
        for gone in ("Cross0", "Pending0", "Check0"):
            self.assertNotIn(gone, found)
        self.assertNotRegex(SOURCE, r'"Cross"|"Pending"|"Check"')
        self.assertIn('Text(panel, "CountDone" + n, complete ? row->count : "");', SOURCE)
        self.assertIn("const bool complete = row->mark == Mark::Confirmed;", SOURCE)
        count = found["Count0"]["fields"]["rect"]
        self.assertEqual(count["x"] + count["width"], gen.LIST_W - gen.COUNT_PAD)
        self.assertLess(gen.LIST_X + count["x"] + count["width"], gen.SCROLL_X)
        self.assertEqual(found["Name0"]["fields"]["rect"]["width"], count["x"] - gen.NAME_X - 10)
        # (2) no target icons: a target confirmed done is green text on its own line, the rest neutral
        self.assertNotIn("TargetDone0", found)
        self.assertEqual(found["DetailDone0"]["fields"]["style"]["fontColor"], "$FontColorGreen")
        self.assertEqual(found["DetailDone0"]["fields"]["rect"], found["Detail0"]["fields"]["rect"])
        self.assertNotRegex(SOURCE + (ROOT / "plugin/core-rules/alpha/challenge_panel.h").read_text("utf-8"), r'": (done|not yet)"')
        # only an each goal with several targets shows its chevron and opens; pad focus starts on the first of them
        self.assertIn('Show(panel, "Expand" + n, row != nullptr && row->expandable, true);', SOURCE)
        self.assertIn("const bool open = row->expandable && g_expanded.contains(i);", SOURCE)
        self.assertIn("FindChild)(panel, g_firstChevron.c_str())", SOURCE)
        # (4) the count sits about 14 px after the bar's end cap, vertically centred on the bar
        self.assertEqual(found["TotalText"]["fields"]["rect"]["x"] - gen.BAR_END, 28)
        self.assertEqual(found["TotalText"]["fields"]["style"]["alignment"], {"h": "left", "v": "center"})
        self.assertEqual(found["TotalText"]["fields"]["rect"]["height"], round(29 * gen.BAR_SCALE))
        self.assertLessEqual(found["TotalText"]["fields"]["rect"]["x"] + gen.TOTAL_W, gen.PANEL_W - 20)
        # bar and count share one midline, centred between the title band (the panel's top, y 0) and the first card
        bar, total = found["ProgressBg"]["fields"]["rect"], found["TotalText"]["fields"]["rect"]
        self.assertEqual(total["y"], bar["y"])
        self.assertLessEqual(abs((bar["y"] + total["height"] / 2) - gen.LIST_Y / 2), 1)
        self.assertGreaterEqual(found["StatusText"]["fields"]["rect"]["y"], bar["y"] + total["height"])

    def test_layout_matches_its_generator(self):
        self.assertEqual(gen.main(["--check"]), 0)
        self.assertEqual(gen.POOL, int(const("constexpr size_t Pool")))

if __name__ == "__main__":
    unittest.main()
