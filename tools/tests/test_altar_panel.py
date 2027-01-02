"""The Sacrifice Altar's panel layout (#1192) matches the names in plugin/core-events/altar_panel.cpp."""
import json
import re
import unittest
from pathlib import Path

from data_tables import committed_rows

ROOT = Path(__file__).resolve().parents[2]
SOURCE = (ROOT / "plugin/core-events/altar_panel.cpp").read_text("utf-8")
LAYOUT = ROOT / "files/data/global/ui/layouts/core-maps/SacrificeAltarhd.json"
LEGACY = LAYOUT.with_name("SacrificeAltar.json")  # #1410: legacy (G key) loads the non-hd layout; without it the panel fails to open
CONTROLLER = ROOT / "files/data/global/ui/layouts/controller/core-maps/SacrificeAltarhd.json"


def constant(name):
    return re.search(rf'constexpr char {name}\[\] = "([^"]+)";', SOURCE).group(1)


class AltarPanel(unittest.TestCase):
    def test_layout_matches_plugin(self):
        for layout in (LAYOUT, LEGACY):
            with self.subTest(layout.name):
                self.check_layout(json.loads(layout.read_text("utf-8")))  # strict: a plugin layout allows no trailing commas

    def check_layout(self, root):
        self.assertEqual(root["type"], "Panel")
        self.assertEqual(root["name"], "core-maps/" + constant("PanelId"))
        kids = {c["name"]: c for c in root["children"]}
        grid = kids[constant("SlotName")]
        self.assertEqual(grid["type"], "InventoryGridWidget")
        self.assertEqual(grid["fields"]["cellCount"], {"x": 1, "y": 1})
        self.assertEqual(kids["confirm"]["fields"]["onClickMessage"], "PanelManager:OpenPanel:" + constant("ConfirmText"))
        for name in ("close",):
            self.assertEqual(kids[name]["fields"]["onClickMessage"], "PanelManager:TogglePanel:" + root["name"])

    def test_amulet_slot_in_cube_square(self):  # #1398: cube panel, stone square (art), bordered amulet slot centred in it, no inner X
        kids = {c["name"]: c for c in json.loads(LAYOUT.read_text("utf-8"))["children"]}
        self.assertNotIn("cancel", kids)
        self.assertEqual(kids["background"]["fields"]["filename"], r"PANEL\pd2r\altar_bg")
        self.assertTrue((ROOT / "files/data/hd/global/ui/panel/pd2r/altar_bg.lowend.sprite").is_file())
        self.assertTrue((ROOT / "files/data/global/ui/panel/pd2r_altar.dc6").is_file())  # #1413: the legacy panel art
        self.assertEqual(kids["slot_bg"]["fields"]["filename"], r"PANEL\Inventory\Inventory_Paperdoll_Amulet")
        self.assertEqual(kids["slot_bg"]["fields"]["rect"], kids[constant("SlotName")]["fields"]["rect"])
        cell, button = 98, 117  # $ItemCellSize, TransmuteButton frame
        # altar_bg's slot frame is baked around the cell at (529, 683): the square's opening is x 385-769, y 540-924
        self.assertEqual(kids["slot_bg"]["fields"]["rect"], {"x": 529, "y": 683})
        self.assertAlmostEqual(kids["confirm"]["fields"]["rect"]["x"] + button / 2, 529 + cell / 2, delta=0.5)  # 117 is odd
        centre = 1162 / 2  # $LeftPanelRect width, _profilehd.json
        prompt = kids["prompt"]["fields"]["rect"]
        self.assertEqual(prompt["x"] + prompt["width"] / 2, centre)

    def test_sacrifice_tooltip(self):
        for layout, folder in ((LAYOUT, "strings"), (CONTROLLER, "strings"), (LEGACY, "strings-legacy")):
            with self.subTest(layout.relative_to(ROOT).as_posix()):
                panel = json.loads(layout.read_text("utf-8"))
                button = next(child for child in panel["children"] if child["name"] == "confirm")
                tooltip = button["fields"]["tooltipString"]
                strings = ROOT / "files/data/local/lng" / folder / "ui.json"
                labels = {f'@{row["Key"]}': row["enUS"] for row in json.loads(strings.read_text("utf-8-sig"))}
                self.assertEqual(labels[tooltip], "Sacrifice")

    def test_every_amulet_comes_back(self):  # #3825: the slot takes item type amul, so the panel must know each of its codes
        types = {row["Code"]: row for row in committed_rows("itemtypes")}

        def is_amulet(code):
            return code == "amul" or any(is_amulet(types[code][column]) for column in ("Equiv1", "Equiv2") if types[code][column])

        items = [row for table in ("misc", "armor", "weapons") for row in committed_rows(table) if row["code"]]
        taken = {row["code"] for row in items if any(row[column] and is_amulet(row[column]) for column in ("type", "type2"))}
        session = (ROOT / "plugin/core-events/ubers/altar_session.h").read_text("utf-8")
        known = re.findall(r'MakeItemCode\("(\w+)"\)', session.split("auto TakesCode", 1)[1].split("}", 1)[0])
        self.assertIn("vip", taken)
        self.assertEqual(taken, set(known))

    def test_a_filled_socket_does_not_stop_the_brick(self):  # #3825: The Third Eye can hold a rune; a lost roll must replace it too
        brick = (ROOT / "plugin/core-events/lucion.cpp").read_text("utf-8").split("auto BrickAmulet(", 1)[1].split("executeTransaction", 1)[0]
        self.assertIn("SocketedItemPolicy::DestroyContents", brick)

    def test_no_cube_desecration(self):
        self.assertNotIn("Desecrate", (ROOT / "plugin/core-events/cube_ops.cpp").read_text("utf-8"))

    def test_altar_once_per_game(self):  # #1357: stage 9 (set by the attempt) keeps the panel shut
        lucion = (ROOT / "plugin/core-events/lucion.cpp").read_text("utf-8")
        body = lucion.split("auto OperateSacrificeAltar", 1)[1].split("auto InstallLucion", 1)[0]
        self.assertRegex(body, r"LucionStageKey\) != AttemptedStage")
        self.assertLess(body.index("AttemptedStage"), body.index("OpenAltarPanel"))


if __name__ == "__main__":
    unittest.main()
