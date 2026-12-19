"""Writes (or checks) the Season Challenges panel layout (#3495): the frame, the summary, and the Challenges scroll view
of POOL pooled rows that plugin/core-rules/alpha/season_challenges.cpp shows, stacks and sizes. Every size below is a
layout unit (1080p shows half of it); season_challenges.cpp keeps ROW_H, LINE_H, DETAIL_TOP and LIST_H (a test checks).

    py -3 tools/season_challenges_layout.py [--check]
"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
F = ROOT / "files/data/global/ui/layouts/core-rules/SeasonChallengeshd.json"
OPEN = "PanelManager:OpenPanel:core-rules/SeasonChallenges"
POOL = 64  # Pool in season_challenges.cpp

# The stock options frame (FrontEndOptionsBG, 1950 x 1635) scaled to about 45% of a 16:9 screen, centred.
FRAME_SCALE = 0.89
FRAME_W, FRAME_H = round(1950 * FRAME_SCALE), round(1635 * FRAME_SCALE)
FRAME_TOP = 127                      # from the top of the 2160-unit screen, as the stock settings anchor
TITLE_H = 135                        # the frame's title band
PANEL_W, PANEL_Y = 1520, FRAME_TOP + TITLE_H + 3
PANEL_H = FRAME_TOP + FRAME_H - 70 - PANEL_Y
# Inside the panel: the summary lines, the section title, then the list.
SUMMARY = (("SeasonText", 5, 55, "$FontColorGold"), ("TotalText", 55, 45, "$FontColorWhite"),
           ("MilestoneText", 98, 45, "$FontColorWhite"), ("StatusText", 141, 45, "$FontColorLightGold"))
SECTION_Y, SECTION_H = 188, 62
LIST_X, LIST_Y, LIST_W = 15, 255, 1445
LIST_H = PANEL_H - LIST_Y - 10
SCROLL_X = PANEL_W - 40
# One row: divider on top, chevron, label, value / target, mark; the detail lines under it when open.
ROW_H, LINE_H, DETAIL_TOP = 100, 52, 92
CHEVRON = {"x": 8, "y": 22, "scale": 0.6}
NAME_X, COUNT_X, COUNT_W, MARK_X = 78, 1020, 270, 1300
DETAIL_W = LIST_W - NAME_X - 20
CHECK = {"x": MARK_X + 40, "y": 22, "scale": 0.85}   # the options check box, frame 4 (checked)
CROSS = {"x": MARK_X + 42, "y": 21, "scale": 0.68}   # the close button's red X, frame 0: its grey frame 2 vanishes here


def text(name, rect, color, h="center", v="center", size="$MediumFontSize", **more):
    f = {"rect": rect, "text": more.pop("text", ""), "style": {"fontColor": color, "pointSize": size,
         "alignment": {"h": h, "v": v}}}
    f.update(more)
    return {"type": "TextBoxWidget", "name": name, "fields": f}


def frame() -> list:
    return [
        {"type": "ClickCatcherWidget", "name": "catcher", "fields": {"fitToParent": True}},
        {"type": "RectangleWidget", "name": "Background", "fields": {"fitToScreen": True, "color": [0.0, 0.0, 0.0, 0.7]},
         "children": [
             {"type": "ClickCatcherWidget", "name": "catcher", "fields": {"fitToParent": True}},
             {"type": "Widget", "name": "Anchor", "fields": {
                 "anchor": {"x": 0.5, "y": 0.5},
                 "rect": {"x": -FRAME_W // 2, "y": FRAME_TOP - 1080, "width": FRAME_W, "height": FRAME_H}},
              "children": [
                  {"type": "ImageWidget", "name": "Background",
                   "fields": {"rect": {"x": 0, "y": 0, "scale": FRAME_SCALE}, "filename": "\\PANEL\\Options\\FrontEndOptionsBG"}},
                  {"type": "TextBoxWidget", "name": "Title", "fields": {
                      "rect": {"x": 0, "y": 40, "width": FRAME_W, "height": 92}, "text": "Season Challenges",
                      "style": "$StyleTitleBlock"}},
                  {"type": "ButtonWidget", "name": "CloseButton", "fields": {
                      "rect": {"x": FRAME_W - 88, "y": 8}, "filename": "PANEL\\closebtn_4x", "hoveredFrame": 3,
                      "onClickMessage": "PanelManager:TogglePanel:core-rules/SeasonChallenges", "tooltipString": "@strClose",
                      "sound": "cursor_close_window_hd", "acceptsEscKeyEverywhere": True}}]}]},
        {"type": "ImageWidget", "name": "ChallengesBackground", "fields": {
            "rect": {"x": -round(30 * FRAME_SCALE), "y": -10, "scale": FRAME_SCALE},
            "filename": "Controller/Panel/Options/Panel_Options_BG"},
         "children": [{"type": "ControllerCursorBoundsWidget", "name": "ControllerCursorBounds",
                       "fields": {"fitToParent": True}}]},
    ]


def summary() -> list:
    lines = [text(name, {"x": 0, "y": y, "width": PANEL_W, "height": h}, color) for name, y, h, color in SUMMARY]
    # Undrawn: visible as the layout builds it, hidden by the plugin's draw; seeing it shown means D2R built the panel's
    # widgets again (mouse/controller switch) or showed them all again (an open), so the plugin draws them again
    undrawn = {"type": "TextBoxWidget", "name": "Undrawn", "fields": {"rect": {"x": 0, "y": 0, "width": 1, "height": 1},
                                                                      "text": "", "visible": True}}
    return lines + [undrawn, text("ChallengesTitle", {"x": LIST_X + 10, "y": SECTION_Y, "width": LIST_W, "height": SECTION_H},
                         "$FontColorGoldYellow", h="left", size="$MediumLargeFontSize", text="Challenges")]


def row(i: int) -> dict:
    n = str(i)
    nav = {}
    if i > 0:
        nav["up"] = {"name": f"Expand{i - 1}"}
    if i + 1 < POOL:
        nav["down"] = {"name": f"Expand{i + 1}"}
    mid = {"y": 10, "height": ROW_H - 20}
    return {"type": "Widget", "name": "Challenge" + n,
            "fields": {"rect": {"x": 0, "y": i * ROW_H, "width": LIST_W, "height": ROW_H}, "visible": False},
            "children": [
        {"type": "ImageWidget", "name": "Divider" + n,
         "fields": {"rect": {"x": 0, "y": 0, "scale": round(LIST_W / 1663, 3)}, "filename": "PauseMenu\\Divider"}},
        {"type": "ButtonWidget", "name": "Expand" + n, "fields": {
            "rect": dict(CHEVRON), "filename": "PANEL\\Chronicle\\Btn_collapse",
            "normalFrame": 0, "hoveredFrame": 1, "pressedFrame": 2, "disabledFrame": 3,
            "focusIndicatorPadding": "$OptionsToggleFocusIndicatorPadding",
            "focusIndicatorFilename": "$OptionsToggleFocusIndicatorFilename",
            "onClickMessage": f"{OPEN}/Expand{i}", "sound": "cursor_menu_select_hd",
            "tooltipString": "Show or hide how to complete this challenge.", "navigation": nav, "visible": False}},
        {"type": "ImageWidget", "name": "Expanded" + n, "fields": {
            "rect": dict(CHEVRON), "filename": "PANEL\\Chronicle\\Btn_collapse", "frame": 4, "visible": False}},
        text("Name" + n, {"x": NAME_X, **mid, "width": COUNT_X - NAME_X - 10}, "$FontColorGoldYellow", h="left",
             truncateWithEllipsis=True),
        text("Count" + n, {"x": COUNT_X, **mid, "width": COUNT_W}, "$FontColorWhite", h="right"),
        text("CountPending" + n, {"x": COUNT_X, **mid, "width": COUNT_W}, "$FontColorLightBlue", h="right"),
        {"type": "ImageWidget", "name": "Check" + n, "fields": {
            "rect": dict(CHECK), "filename": "Lobby\\CreateGame\\CreateGame_AdvancedCheckbox",
            "frame": 4, "visible": False}},
        {"type": "ImageWidget", "name": "Cross" + n, "fields": {
            "rect": dict(CROSS), "filename": "PANEL\\closebtn_4x", "frame": 0,
            "visible": False}},
        text("Pending" + n, {"x": MARK_X, **mid, "width": LIST_W - MARK_X}, "$FontColorLightBlue", text="Pending",
             visible=False),
        {"type": "TextBoxWidget", "name": "Detail" + n, "fields": {
            "rect": {"x": NAME_X, "y": DETAIL_TOP, "width": DETAIL_W, "height": 1}, "text": "", "visible": False,
            "style": {"fontColor": "$FontColorBeige", "pointSize": "$MediumFontSize",
                      "alignment": {"h": "left", "v": "top"},
                      "options": {"lineWrap": False, "newlineHandling": "standard"}}}},
    ]}


def listing() -> list:
    return [
        {"type": "ScrollControllerWidget", "name": "ChallengeScroll", "fields": {
            "rect": {"x": SCROLL_X, "y": LIST_Y + 10, "width": 26, "height": LIST_H - 20},
            "upArrowFilepath": "FrontEnd\\HD\\Final\\FrontEnd_ScrollUpBtn",
            "downArrowFilepath": "FrontEnd\\HD\\Final\\FrontEnd_ScrollDownBtn",
            "barFilepath": "PauseMenu\\VerticalIndicator", "viewName": "ChallengeList",
            "wheelScrollSound": "cursor_scroll_hd", "buttonScrollSound": "cursor_scroll_hd", "visible": False}},
        {"type": "ScrollViewWidget", "name": "ChallengeList", "fields": {
            "rect": {"x": LIST_X, "y": LIST_Y, "width": LIST_W, "height": LIST_H}, "scrollControllerName": "ChallengeScroll"},
         "children": [{"type": "Widget", "name": "ChallengeContent",
                       "fields": {"rect": {"x": 0, "y": 0, "width": LIST_W, "height": ROW_H}},
                       "children": [row(i) for i in range(POOL)]}]},
    ]


HEAD = """// Generated by tools/season_challenges_layout.py (#3495): edit it, not this file.
// Esc > Season Challenges, Alpha League only: plugin/core-rules/alpha/season_challenges.cpp registers it and fills it.
// The stock options frame scaled to about 45% of the screen; a compact summary (season, totals, milestones, status), then
// the Challenges section: one native scroll view (ScrollViewWidget + ScrollControllerWidget, as the stock options and
// core-rules/CosmeticsPanel) of 64 pooled rows the plugin shows, stacks and sizes. Each row: Chronicle's chevron
// (Expand<n>, Expanded<n> the open state), the label, value / target (CountPending<n> blue while above the confirmed
// value), and the confirmed check, Pending (blue, done here but not confirmed) or the grey X; Detail<n> holds the how-to
// lines and each target of a grouped objective.
"""


def build() -> str:
    body = {"type": "Panel", "name": "core-rules/SeasonChallenges",
            "fields": {"priority": 9004, "rect": {"x": -PANEL_W // 2, "y": PANEL_Y, "width": PANEL_W, "height": PANEL_H},
                       "anchor": {"x": 0.5}, "defaultWidget": "Expand0"},
            "children": frame() + summary() + listing()}
    return HEAD + pretty(body) + "\n"


def pretty(o, ind=0):
    flat = json.dumps(o)
    if len(flat) + ind <= 118 or not isinstance(o, (dict, list)):
        return flat
    pad, inner = " " * ind, " " * (ind + 2)
    if isinstance(o, list):
        return "[\n" + ",\n".join(inner + pretty(v, ind + 2) for v in o) + "\n" + pad + "]"
    return "{\n" + ",\n".join(f"{inner}{json.dumps(k)}: {pretty(v, ind + 2)}" for k, v in o.items()) + "\n" + pad + "}"


def main(argv: list[str]) -> int:
    want = build()
    if "--check" in argv:
        have = F.read_bytes().decode("utf-8").replace("\r\n", "\n") if F.exists() else ""
        print("layout is up to date" if have == want else "out of date, run tools/season_challenges_layout.py")
        return 0 if have == want else 1
    F.write_bytes(want.encode("utf-8"))
    print("wrote", F.relative_to(ROOT))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
