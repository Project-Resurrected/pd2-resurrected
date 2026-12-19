"""Writes (or checks) the Season Challenges panel layout (#3495): the frame, the summary, and the Challenges scroll view
of POOL pooled rows that plugin/core-rules/alpha/season_challenges.cpp shows, stacks and sizes. Every size below is a
layout unit (1080p shows half of it); season_challenges.cpp keeps ROW_H, LINE_H, DETAIL_TOP and LIST_H (a test checks).

    py -3 tools/season_challenges_layout.py [--check]
"""
import json
import math
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
F = ROOT / "files/data/global/ui/layouts/core-rules/SeasonChallengeshd.json"
OPEN = "PanelManager:OpenPanel:core-rules/SeasonChallenges"
POOL = 64  # Pool in season_challenges.cpp

# The stock tall panel frame (PANEL_BG, 1162 x 1507, the party and quest panels' plain one), centred: about 674 x 874
# pixels at 1080p, the reference's tall card (width:height 0.77). Its title band and inner body as measured on the art.
FRAME_SCALE = 1.16
FRAME_W, FRAME_H = round(1162 * FRAME_SCALE), round(1507 * FRAME_SCALE)
FRAME_TOP = (2160 - FRAME_H) // 2
TITLE = {"x": round(96 * FRAME_SCALE), "y": round(64 * FRAME_SCALE), "width": round(972 * FRAME_SCALE),
         "height": round(71 * FRAME_SCALE)}                          # the party panel's title rect
BODY_X, BODY_Y = round(51 * FRAME_SCALE), round(141 * FRAME_SCALE)
PANEL_W, PANEL_H = round(1056 * FRAME_SCALE), round(1309 * FRAME_SCALE)
PANEL_Y = FRAME_TOP + BODY_Y
# Under the title: Chronicle's completion bar (ProgressBar_Small_2, its fill clipped to confirmed / total), the X / Y
# count beside it, and a status line only when one applies. Then the one scrolling list.
# The count has a compact slot of its own (TOTAL_W, "100 / 100" fits) TOTAL_GAP after the bar's end cap (14 px at 1080p);
# the bar is scaled to reach it.
# Bar and count share one midline, centred in the gap between the title band (the panel's top) and the first card
# (LIST_Y); the status line, when one applies, sits under them.
TOTAL_W, TOTAL_GAP = 200, 28
LIST_X, LIST_Y, LIST_W = 15, 150, 1170
BAR_X = 20
BAR_SCALE = math.floor((PANEL_W - 20 - TOTAL_W - TOTAL_GAP - BAR_X) / 408 * 100) / 100  # down: the slot stays inside
BAR_Y = (LIST_Y - round(29 * BAR_SCALE)) // 2
BAR = {"x": BAR_X, "y": BAR_Y, "scale": BAR_SCALE}
BAR_END = BAR_X + round(408 * BAR_SCALE)
FILL_X, FILL_Y = BAR["x"] + round(15 * BAR_SCALE), BAR["y"] + round(9 * BAR_SCALE)   # Chronicle's fill offset
FILL_W, FILL_H = round(381 * BAR_SCALE), round(11 * BAR_SCALE)
TOTAL_X, TOTAL_Y, TOTAL_H = BAR_END + TOTAL_GAP, BAR_Y, round(29 * BAR_SCALE)
STATUS_Y = BAR_Y + TOTAL_H + 2
STATUS_H = LIST_Y - STATUS_Y
LIST_H = PANEL_H - LIST_Y - 20
SCROLL_X = PANEL_W - 36
# One row: a dark bevelled card, the advanced stats panel's nine-tile cell (AdvancedCharacterSheet_Cell, sized by the
# plugin as that panel sizes it), with the chevron, the label, value / target and the mark on its top line; when open the
# card grows over the how-to lines under them. CARD_GAP of the list shows between two cards.
CARD_H, CARD_GAP = 100, 10
# LINE_H: Exocet's line pitch at $MediumFontSize, 20 px at 1080p as measured in game (#3520 qa 41); the plugin sizes an
# open card by it, so a taller pitch would run the last line into the next card
ROW_H, LINE_H, DETAIL_TOP = CARD_H + CARD_GAP, 40, CARD_H - 8
CHEVRON = {"x": 18, "y": 22, "scale": 0.6}
# value / target right-aligned to the card's right edge less COUNT_PAD (the scroll bar is outside the list); green
# (CountDone) only once the row is confirmed complete, blue (CountPending) above the confirmed value, else white.
# No completion icon and no column for one.
COUNT_W, COUNT_PAD = 210, 30
NAME_X, COUNT_X = 84, LIST_W - COUNT_PAD - COUNT_W
DETAIL_X = NAME_X                      # the how-to lines under the label, inside the card
DETAIL_W = LIST_W - DETAIL_X - 30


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
                   "fields": {"rect": {"x": 0, "y": 0, "scale": FRAME_SCALE}, "filename": "PANEL\\PANEL_BG"}},
                  {"type": "TextBoxWidget", "name": "Title", "fields": {
                      "rect": dict(TITLE), "text": "Challenges", "style": "$StyleTitleBlock"}},
                  {"type": "ButtonWidget", "name": "CloseButton", "fields": {
                      "rect": {"x": FRAME_W - 87, "y": 9}, "filename": "PANEL\\closebtn_4x", "hoveredFrame": 3,
                      "onClickMessage": "PanelManager:TogglePanel:core-rules/SeasonChallenges", "tooltipString": "@strClose",
                      "sound": "cursor_close_window_hd", "acceptsEscKeyEverywhere": True}},
                  {"type": "ControllerCursorBoundsWidget", "name": "ControllerCursorBounds",
                   "fields": {"fitToParent": True}}]}]},
    ]


def summary() -> list:
    # the fill sits in a clipping view the plugin narrows to confirmed / total (no widget call sets a bar's value)
    bar = [
        {"type": "ImageWidget", "name": "ProgressBg", "fields": {"rect": dict(BAR), "filename": "PANEL\\Chronicle\\ProgressBar_Small_2"}},
        {"type": "ScrollViewWidget", "name": "ProgressFill", "fields": {
            "rect": {"x": FILL_X, "y": FILL_Y, "width": 0, "height": FILL_H}, "clipChildrenDraw": True},
         "children": [{"type": "ImageWidget", "name": "ProgressFillImage", "fields": {
             "rect": {"x": 0, "y": 0, "scale": BAR_SCALE}, "filename": "PANEL\\Chronicle\\ProgressBar_Small_2_FILL"}}]},
        text("TotalText", {"x": TOTAL_X, "y": TOTAL_Y, "width": TOTAL_W, "height": TOTAL_H}, "$FontColorWhite", h="left"),
        text("StatusText", {"x": 20, "y": STATUS_Y, "width": PANEL_W - 40, "height": STATUS_H}, "$FontColorLightGold",
             size="$SmallFontSize"),
    ]
    # Undrawn: visible as the layout builds it, hidden by the plugin's draw; seeing it shown means D2R built the panel's
    # widgets again (mouse/controller switch) or showed them all again (an open), so the plugin draws them again
    undrawn = {"type": "TextBoxWidget", "name": "Undrawn", "fields": {"rect": {"x": 0, "y": 0, "width": 1, "height": 1},
                                                                      "text": "", "visible": True}}
    return bar + [undrawn]


def row(i: int) -> dict:
    n = str(i)
    nav = {}
    if i > 0:
        nav["up"] = {"name": f"Expand{i - 1}"}
    if i + 1 < POOL:
        nav["down"] = {"name": f"Expand{i + 1}"}
    mid = {"y": 0, "height": CARD_H}
    return {"type": "Widget", "name": "Challenge" + n,
            "fields": {"rect": {"x": 0, "y": i * ROW_H, "width": LIST_W, "height": ROW_H}, "visible": False},
            "children": [
        {"type": "NineTileImageWidget", "name": "Card" + n, "fields": {
            "rect": {"x": 0, "y": 0, "width": LIST_W, "height": CARD_H},
            "filename": "PANEL\\AdvancedCharacterSheet\\AdvancedCharacterSheet_Cell", "tileScale": 1.0,
            "allowScissorResizing": False}},
        {"type": "ButtonWidget", "name": "Expand" + n, "fields": {
            "rect": dict(CHEVRON), "filename": "PANEL\\Chronicle\\Btn_collapse",
            "normalFrame": 0, "hoveredFrame": 1, "pressedFrame": 2, "disabledFrame": 3,
            "focusIndicatorPadding": "$OptionsToggleFocusIndicatorPadding",
            "focusIndicatorFilename": "$OptionsToggleFocusIndicatorFilename",
            "onClickMessage": f"{OPEN}/Expand{i}", "sound": "cursor_menu_select_hd", "navigation": nav, "visible": False}},
        {"type": "ImageWidget", "name": "Expanded" + n, "fields": {
            "rect": dict(CHEVRON), "filename": "PANEL\\Chronicle\\Btn_collapse", "frame": 4, "visible": False}},
        text("Name" + n, {"x": NAME_X, **mid, "width": COUNT_X - NAME_X - 10}, "$FontColorGoldYellow", h="left",
             truncateWithEllipsis=True),
        text("Count" + n, {"x": COUNT_X, **mid, "width": COUNT_W}, "$FontColorWhite", h="right"),
        text("CountPending" + n, {"x": COUNT_X, **mid, "width": COUNT_W}, "$FontColorLightBlue", h="right"),
        text("CountDone" + n, {"x": COUNT_X, **mid, "width": COUNT_W}, "$FontColorGreen", h="right"),
        # the how-to and target names; DetailDone<n> over it holds the targets confirmed done, in green, on the same lines
        *[{"type": "TextBoxWidget", "name": name + n, "fields": {
            "rect": {"x": DETAIL_X, "y": DETAIL_TOP, "width": DETAIL_W, "height": 1}, "text": "", "visible": False,
            "style": {"fontColor": color, "pointSize": "$MediumFontSize",
                      "alignment": {"h": "left", "v": "top"},
                      "options": {"lineWrap": False, "newlineHandling": "standard"}}}}
          for name, color in (("Detail", "$FontColorBeige"), ("DetailDone", "$FontColorGreen"))],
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
            "rect": {"x": LIST_X, "y": LIST_Y, "width": LIST_W, "height": LIST_H}, "scrollControllerName": "ChallengeScroll",
            "clipChildrenDraw": True},
         "children": [{"type": "Widget", "name": "ChallengeContent",
                       "fields": {"rect": {"x": 0, "y": 0, "width": LIST_W, "height": ROW_H}},
                       "children": [row(i) for i in range(POOL)]}]},
    ]


HEAD = """// Generated by tools/season_challenges_layout.py (#3495): edit it, not this file.
// Esc > Challenges, Alpha League only: plugin/core-rules/alpha/season_challenges.cpp registers it and fills it.
// The stock tall panel frame (PANEL_BG) centred, titled Challenges; Chronicle's completion bar (confirmed / total) with
// X / Y, a status line only when one applies, then one native scroll view (ScrollViewWidget + ScrollControllerWidget,
// as the stock options and core-rules/CosmeticsPanel) of 64 pooled rows the plugin shows, stacks and sizes. Each row is
// a dark bevelled nine-tile card (the advanced stats cell, no gold) that grows over its open how-to: the chevron
// (Expand<n>, Expanded<n> the open state), the label, value / target (CountPending<n> blue while above the confirmed
// value; CountDone<n> green once confirmed complete), and no completion mark. Only an each goal with several
// targets has its chevron shown and opens: Detail<n> in the card under them holds its how-to and target names,
// DetailDone<n> the targets confirmed done, in green, on the same lines.
"""


def build() -> str:
    body = {"type": "Panel", "name": "core-rules/SeasonChallenges",
            "fields": {"priority": 9004,
                       "rect": {"x": -FRAME_W // 2 + BODY_X, "y": PANEL_Y, "width": PANEL_W, "height": PANEL_H},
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
