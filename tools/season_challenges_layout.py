"""Writes (or checks) the Season Challenges panel layout (#3495): its summary, and the Challenges scroll view of POOL
pooled rows that plugin/core-rules/alpha/season_challenges.cpp shows, stacks and sizes. The frame (catchers, background,
title, close button) is kept as the file has it.

    py -3 tools/season_challenges_layout.py [--check]
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
F = ROOT / "files/data/global/ui/layouts/core-rules/SeasonChallengeshd.json"
POOL, OPEN = 64, "PanelManager:OpenPanel:core-rules/SeasonChallenges"  # POOL: Pool in season_challenges.cpp

def text(name, rect, color, h="center", v="center", size="$MediumFontSize", **more):
    f = {"rect": rect, "text": more.pop("text", ""), "style": {"fontColor": color, "pointSize": size,
         "alignment": {"h": h, "v": v}}}
    f.update(more)
    return {"type": "TextBoxWidget", "name": name, "fields": f}

summary = [
    text("SeasonText", {"x": 0, "y": 10, "width": 1730, "height": 60}, "$FontColorGold"),
    text("TotalText", {"x": 0, "y": 65, "width": 1730, "height": 50}, "$FontColorWhite"),
    text("MilestoneText", {"x": 0, "y": 110, "width": 1730, "height": 50}, "$FontColorWhite"),
    text("StatusText", {"x": 0, "y": 155, "width": 1730, "height": 50}, "$FontColorLightGold"),
    text("ChallengesTitle", {"x": 40, "y": 210, "width": 1600, "height": 70}, "$FontColorGoldYellow", h="left",
         size="$MediumLargeFontSize", text="Challenges"),
]

def row(i):
    n = str(i)
    nav = {}
    if i > 0: nav["up"] = {"name": f"Expand{i - 1}"}
    if i + 1 < POOL: nav["down"] = {"name": f"Expand{i + 1}"}
    chevron = {"x": 12, "y": 22, "scale": 0.6}
    return {"type": "Widget", "name": "Challenge" + n,
            "fields": {"rect": {"x": 0, "y": i * 100, "width": 1650, "height": 100}, "visible": False},
            "children": [
        {"type": "ImageWidget", "name": "Divider" + n,
         "fields": {"rect": {"x": 0, "y": 0, "scale": 0.99}, "filename": "PauseMenu\\Divider"}},
        {"type": "ButtonWidget", "name": "Expand" + n, "fields": {
            "rect": dict(chevron), "filename": "PANEL\\Chronicle\\Btn_collapse",
            "normalFrame": 0, "hoveredFrame": 1, "pressedFrame": 2, "disabledFrame": 3,
            "focusIndicatorPadding": "$OptionsToggleFocusIndicatorPadding",
            "focusIndicatorFilename": "$OptionsToggleFocusIndicatorFilename",
            "onClickMessage": f"{OPEN}/Expand{i}", "sound": "cursor_menu_select_hd",
            "tooltipString": "Show or hide how to complete this challenge.", "navigation": nav, "visible": False}},
        {"type": "ImageWidget", "name": "Expanded" + n, "fields": {
            "rect": dict(chevron), "filename": "PANEL\\Chronicle\\Btn_collapse", "frame": 4, "visible": False}},
        text("Name" + n, {"x": 90, "y": 10, "width": 1110, "height": 80}, "$FontColorGoldYellow", h="left",
             truncateWithEllipsis=True),
        text("Count" + n, {"x": 1210, "y": 10, "width": 290, "height": 80}, "$FontColorWhite", h="right"),
        text("CountPending" + n, {"x": 1210, "y": 10, "width": 290, "height": 80}, "$FontColorLightBlue", h="right"),
        {"type": "ImageWidget", "name": "Check" + n, "fields": {
            "rect": {"x": 1545, "y": 22, "scale": 0.85}, "filename": "Lobby\\CreateGame\\CreateGame_AdvancedCheckbox",
            "frame": 4, "visible": False}},
        {"type": "ImageWidget", "name": "Cross" + n, "fields": {
            "rect": {"x": 1547, "y": 21, "scale": 0.68}, "filename": "PANEL\\closebtn_4x", "frame": 2, "visible": False}},
        text("Pending" + n, {"x": 1505, "y": 10, "width": 145, "height": 80}, "$FontColorLightBlue", text="Pending",
             visible=False),
        {"type": "TextBoxWidget", "name": "Detail" + n, "fields": {
            "rect": {"x": 90, "y": 92, "width": 1540, "height": 1}, "text": "", "visible": False,
            "style": {"fontColor": "$FontColorLightGray", "pointSize": "$MediumFontSize",
                      "alignment": {"h": "left", "v": "top"},
                      "options": {"lineWrap": False, "newlineHandling": "standard"}}}},
    ]}

def build(body: dict) -> str:
    keep = [c for c in body["children"] if c["name"] in ("catcher", "Background", "ChallengesBackground")]
    assert len(keep) == 3, "the panel frame is missing"
    body["fields"]["defaultWidget"] = "Expand0"
    body["children"] = keep + summary + listing
    return HEAD + pretty(body) + "\n"


listing = [
    {"type": "ScrollControllerWidget", "name": "ChallengeScroll", "fields": {
        "rect": {"x": 1684, "y": 295, "width": 26, "height": 1090},
        "upArrowFilepath": "FrontEnd\\HD\\Final\\FrontEnd_ScrollUpBtn",
        "downArrowFilepath": "FrontEnd\\HD\\Final\\FrontEnd_ScrollDownBtn",
        "barFilepath": "PauseMenu\\VerticalIndicator", "viewName": "ChallengeList",
        "wheelScrollSound": "cursor_scroll_hd", "buttonScrollSound": "cursor_scroll_hd", "visible": False}},
    {"type": "ScrollViewWidget", "name": "ChallengeList", "fields": {
        "rect": {"x": 20, "y": 285, "width": 1650, "height": 1110}, "scrollControllerName": "ChallengeScroll"},
     "children": [{"type": "Widget", "name": "ChallengeContent",
                   "fields": {"rect": {"x": 0, "y": 0, "width": 1650, "height": 100}},
                   "children": [row(i) for i in range(POOL)]}]},
]
HEAD = """// Esc > Season Challenges (#3495), Alpha League only: plugin/core-rules/alpha/season_challenges.cpp registers it and
// fills it. A compact summary (season, totals, milestones, status), then the Challenges section: one native scroll view
// (ScrollViewWidget + ScrollControllerWidget, as the stock options and core-rules/CosmeticsPanel) of 64 pooled rows the
// plugin shows, stacks and sizes. Each row: Chronicle's chevron (Expand<n>, Expanded<n> the open state), the label,
// value / target (CountPending<n> blue while above the confirmed value), and the confirmed check, Pending (blue, done here
// but not confirmed) or the grey X; Detail<n> is the how-to and each target of a grouped objective. Frame as
// aa-settings-host/lootfilterhd.json.
"""
def pretty(o, ind=0):
    flat = json.dumps(o)
    if len(flat) + ind <= 118 or not isinstance(o, (dict, list)):
        return flat
    pad, inner = " " * ind, " " * (ind + 2)
    if isinstance(o, list):
        return "[\n" + ",\n".join(inner + pretty(v, ind + 2) for v in o) + "\n" + pad + "]"
    return "{\n" + ",\n".join(f"{inner}{json.dumps(k)}: {pretty(v, ind + 2)}" for k, v in o.items()) + "\n" + pad + "}"


def main(argv: list[str]) -> int:
    text = F.read_bytes().decode("utf-8").replace("\r\n", "\n")
    want = build(json.loads(re.sub(r"^\s*//.*$", "", text, flags=re.M)))
    if "--check" in argv:
        print("layout is up to date" if text == want else "out of date, run tools/season_challenges_layout.py")
        return 0 if text == want else 1
    F.write_bytes(want.encode("utf-8"))
    print("wrote", F.relative_to(ROOT))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
