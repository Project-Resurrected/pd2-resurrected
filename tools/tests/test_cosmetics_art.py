"""The inventory Cosmetics tab: the shipped options table (files/data/global/excel/d2rloader/core-rules/cosmetics.txt),
the local-only art, and the art tool's pure steps (tools/cosmetics_art.py)."""
import csv
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile
from unittest.mock import Mock, patch
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import angelic_footsteps  # noqa: E402
import angelic_wings  # noqa: E402
import cosmetics_art  # noqa: E402
import genesis_footsteps  # noqa: E402

COLUMNS = ["Category", "Choice", "Name", "Note", "Requirement", "Preview", "Effect", "Unit", "Attr", "Milestone"]


def table(path):
    with path.open(encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


MISSING_GAME = "trusted-tier: set PD2R_GAME to a D2R 3.3 or 3.4 folder (read only)"


class OptionsTable(unittest.TestCase):
    def test_shipped_rows_are_the_real_choices(self):
        text = cosmetics_art.TABLE.read_bytes()
        self.assertTrue(text.endswith(b"\n") and b"\r" not in text, "the loader's table needs LF lines")
        rows = table(cosmetics_art.TABLE)
        self.assertEqual(list(rows[0]), COLUMNS)
        store = (ROOT / "plugin/common/player_store.h").read_text(encoding="utf-8")
        aura = dict(re.findall(r"(MaxLevel|None|Chronicle) = (\d+)", store.split("struct AuraChoice")[1].split("};")[0]))
        portal = dict(re.findall(r"(Follow|Chronicle|Retired|Blue|Invader|Wake) = (\d+)", store.split("struct PortalChoice")[1].split("};")[0]))
        bosses = re.findall(r"\{(\d+), \d+, \"(\w+)\"\}", (ROOT / "plugin/common/cosmetic_aura.h").read_text())
        # None first and never locked; then D2R's own reward, the level 99 aura and the three boss rewards. No filler.
        self.assertEqual([(r["Choice"], r["Requirement"] == "") for r in rows if r["Category"] == "aura" and not r["Milestone"]],
                         [(aura["None"], True), (aura["Chronicle"], False), (aura["MaxLevel"], False)] +
                         [(c, False) for c, _ in bosses])
        self.assertEqual([(r["Choice"], r["Requirement"] == "") for r in rows if r["Category"] == "portal" and not r["Milestone"]],
                         [(portal["Blue"], True), (portal["Chronicle"], False), (portal["Wake"], False)])
        # #3541: Archangel's Wake is an account look with its own effect, never a milestone reward
        wake, = [r for r in rows if r["Category"] == "portal" and r["Choice"] == portal["Wake"]]
        self.assertEqual((wake["Name"], wake["Preview"], wake["Unit"], wake["Attr"]),
                         ("Archangel's Wake", "portal_wake", "data/hd/objects/vfx_only/town_portal.json", "ObjectState=1"))
        self.assertEqual(wake["Effect"], "data/hd/vfx/particles/objects/vfx_only/town_portal/vfx_town_portal.particles")
        # #3537: the retired Angelic Portal has no row; its stored value is never offered again
        self.assertNotIn(portal["Retired"], [r["Choice"] for r in rows if r["Category"] == "portal"])
        reward, = [r for r in rows if r["Milestone"]]
        self.assertEqual((reward["Milestone"], reward["Category"], reward["Choice"], reward["Preview"]),
                         ("milestone-6", "portal", portal["Invader"], "portal_invader"))
        self.assertTrue(reward["Effect"].endswith("/vfx_invader_portal_black.particles"))
        for r in rows:
            effect = r["Effect"]
            self.assertTrue(effect.startswith("data/hd/vfx/particles/") or effect.startswith("data:data/hd/global/ui/panel/chronicle/rewardanims/")
                            or ((r["Name"] == "None" or r["Milestone"]) and not effect), r)
            self.assertEqual(effect.startswith("data:"), r["Preview"].startswith("chronicle_"), r)
            self.assertLess(len(r["Category"]), 16, r)
            self.assertLess(max(len(r["Name"]), len(r["Preview"]) + 1), 40, r)
            self.assertLess(max(len(r["Note"]), len(r["Requirement"])), 64, r)
            self.assertTrue(all(32 <= ord(ch) < 127 for v in r.values() for ch in v), r)


    def test_genesis_is_a_separate_display_only_trail(self):
        steps = [r for r in table(cosmetics_art.TABLE) if r["Category"] == "footsteps"]
        self.assertEqual([(r["Choice"], r["Name"]) for r in steps],
                         [("1", "None"), ("2", "Chronicle Footsteps"), ("3", "Genesis Footsteps"), ("4", "Angelic Footprints")])
        genesis = steps[2]
        self.assertEqual(genesis["Requirement"], "Save a character in Genesis")
        self.assertFalse(genesis["Milestone"])
        self.assertEqual(genesis["Preview"], "footsteps_silver")
        data = ROOT / "files/data"
        for filename, field, name, header, symbol in (
                ("states", "state", "genesisfootsteps", "common/cosmetic_aura.h", "GenesisState"),
                ("missiles", "Missile", "genesisfootprint", "core-rules/cosmetics/chronicle.h", "GenesisPrint")):
            rows = table(data / f"global/excel/{filename}.txt")
            source = (ROOT / "plugin" / header).read_text()
            index = int(re.search(rf"{symbol} = (\d+);", source)[1])
            self.assertEqual([i for i, r in enumerate(rows) if r[field] == name or r["*ID"] == str(index)], [index])
            self.assertEqual((rows[index][field], rows[index]["*ID"]), (name, str(index)))
        self.assertFalse(any(rows[index][key] for key in ("pSrvDoFunc", "pSrvHitFunc", "CollideType", "Skill")))
        folder = data / "hd/missiles"
        models = json.loads((folder / "missiles.json").read_bytes())
        self.assertEqual(models["footprint"], "footsteps_01")
        unit = json.loads((folder / (models["genesisfootprint"] + ".json")).read_bytes())
        self.assertEqual(unit["dependencies"]["particles"], [{"path": genesis["Effect"]}])
        self.assertEqual([c["filename"] for e in unit["entities"] for c in e["components"]
                          if c["type"] == "VfxDefinitionComponent"], [genesis["Effect"]])

    def test_footprints_have_the_stationary_client_do(self):
        # A blank pCltDoFunc calls the null slot 0 of the client do table when the print updates (#3538):
        # both use core-rules' 81, which steps a print this client drew as 1 does and ends any other (#3603), still with
        # no server do, hit, collision or skill.
        source = (ROOT / "plugin/core-rules/cosmetics/chronicle.h").read_text()
        own = re.search(r"PrintDo = (\d+);", source)[1]
        rows = {r["Missile"]: r for r in table(ROOT / "files/data/global/excel/missiles.txt")}
        trail = rows["bonespeartrail"]
        self.assertEqual((trail["pCltDoFunc"], trail["pSrvDoFunc"], trail["Vel"]), ("1", "", ""))
        prints = ["genesisfootprint", "angelicfootprint"]
        self.assertEqual([name for name, row in rows.items() if row["pCltDoFunc"] == own], prints)
        for name in prints:
            row = rows[name]
            self.assertEqual((row["pCltDoFunc"], row["pCltHitFunc"], row["Vel"], row["ClientSend"]), (own, "", "", ""))
            self.assertEqual(row["Town"], "1")  # else the client removes it at its first step in a town
            self.assertFalse(any(row[key] for key in ("pSrvDoFunc", "pSrvHitFunc", "pSrvDmgFunc", "CollideType", "Skill")))
            # The effect must end with its missile, or a print the client removes plays on. Sparks are born for 1 s and
            # live up to 1 s, so a print that ends by itself must outlast that; the plugin must know it for longer still.
            unit = json.loads((ROOT / f"files/data/hd/missiles/{name.replace('footprint', '_footprint')}.json").read_bytes())
            self.assertEqual([c["hardKillOnDestroy"] for e in unit["entities"] for c in e["components"]
                              if c["type"] == "VfxDefinitionComponent"], [True])
            life = int(row["Range"]) * 40
            self.assertGreater(life, 2000 + 40)
            self.assertLess(life, int(re.search(r"LifeMs = (\d+);", source)[1]))


class ChatBadges(unittest.TestCase):
    def test_chat_row_keeps_stock_text_and_hides_the_prefix(self):
        layout = json.loads((cosmetics_art.DATA / "global/ui/layouts/hudmessagepanelhd.json").read_text())

        def child(parent, name):
            item, = [c for c in parent["children"] if c["name"] == name]
            return item

        chat = child(layout, "GlobalChatListContainer")
        self.assertEqual(chat["fields"]["chatDataSource"], "ChatNotificationMessages")
        row = child(chat, "ChatEntryTemplate")
        stock = child(row, "MessageText")
        self.assertEqual(stock["type"], "TextBoxWithLinksWidget")
        self.assertTrue(stock["fields"]["fitToParent"])
        group = child(row, "PD2RChatPrefix")
        self.assertFalse(group["fields"]["visible"])
        body = child(group, "PrefixBody")
        self.assertEqual(child(body, "MessageText"), stock)
        title = child(group, "PrefixTitle")["fields"]
        self.assertFalse(title["visible"])
        self.assertEqual(title["text"], "[Genesis Founder]")
        rect = body["fields"]["rect"]
        self.assertEqual(title["rect"]["x"] + title["rect"]["width"], rect["x"])
        self.assertEqual(rect["x"] + rect["width"], row["fields"]["rect"]["width"])
        for i in (1, 2, 3):
            badge = child(group, f"Badge{i}")["fields"]
            self.assertFalse(badge["visible"])
            self.assertEqual(badge["filename"], f"PANEL\\pd2r\\member_{i}")
            self.assertEqual(badge["rect"]["scale"] * 128, 40)

    def test_full_canvases_and_low_texture_twins(self):
        from modkit import images

        panel = cosmetics_art.DATA / cosmetics_art.PANEL
        # The apparent size is part of each badge. A tight crop would erase the differences.
        for index, bounds in enumerate(((29, 28, 100, 100), (24, 14, 107, 115), (0, 1, 127, 128)), 1):
            with self.subTest(index=index):
                image, width, frames = images.read_sprite(panel / f"member_{index}.sprite")
                self.assertEqual((*image[:2], width, frames), (128, 128, 128, 1))
                alpha = np.frombuffer(image[2], dtype=np.uint8).reshape(128, 128, 4)[:, :, 3]
                y, x = np.nonzero(alpha)
                self.assertEqual((x.min(), y.min(), x.max() + 1, y.max() + 1), bounds)
                self.assertEqual(images.read_sprite(panel / f"member_{index}.lowend.sprite"),
                                 (images.scale(image, 64, 64), 64, 1))


class GeneratedArt(unittest.TestCase):
    def test_angelic_is_its_own_display_only_trail(self):
        angelic = [r for r in table(cosmetics_art.TABLE) if r["Category"] == "footsteps"][3]
        self.assertEqual((angelic["Preview"], angelic["Effect"]), ("footsteps_angelic", angelic_footsteps.TARGET))
        self.assertTrue(angelic["Requirement"])
        store = (ROOT / "plugin/common/player_store.h").read_text()
        self.assertEqual(int(re.search(r"Angelic = (\d+);", store)[1]), int(angelic["Choice"]))
        data = ROOT / "files/data"
        ids = {}
        for filename, field, name, header, symbol in (
                ("states", "state", "angelicfootsteps", "common/cosmetic_aura.h", "AngelicState"),
                ("missiles", "Missile", "angelicfootprint", "core-rules/cosmetics/chronicle.h", "AngelicPrint")):
            rows = table(data / f"global/excel/{filename}.txt")
            index = int(re.search(rf"{symbol} = (\d+);", (ROOT / "plugin" / header).read_text())[1])
            # a new PD2R id: no other row claims its name or number
            self.assertEqual([i for i, r in enumerate(rows) if r[field] == name or r["*ID"] == str(index)], [index])
            self.assertEqual(len({r["*ID"] for r in rows}), len(rows))
            ids[filename] = rows[index]
        self.assertEqual((ids["states"]["*ID"], ids["missiles"]["*ID"]), ("292", "1129"))
        self.assertFalse(any(ids["missiles"][key] for key in ("pSrvDoFunc", "pSrvHitFunc", "CollideType", "Skill")))
        folder = data / "hd/missiles"
        model = json.loads((folder / "missiles.json").read_bytes())["angelicfootprint"]
        unit = json.loads((folder / f"{model}.json").read_bytes())
        self.assertEqual(unit["dependencies"]["particles"], [{"path": angelic["Effect"]}])
        self.assertEqual([c["filename"] for e in unit["entities"] for c in e["components"]
                          if c["type"] == "VfxDefinitionComponent"], [angelic["Effect"]])

    def test_angelic_rejects_unrecognized_source_or_modified_output(self):
        self.assertEqual(set(angelic_footsteps.OUTPUTS), set(genesis_footsteps.OUTPUTS))  # the same reviewed builds
        storage = Mock()
        storage.read.return_value = b"unrecognized"
        with tempfile.TemporaryDirectory() as folder:
            data = Path(folder)
            with self.assertRaisesRegex(ValueError, "Unreviewed Chronicle"):
                angelic_footsteps.build(storage, data)
            outputs = {hashlib.sha256(b"new").hexdigest(): hashlib.sha256(b"good").hexdigest()}
            with patch.object(angelic_footsteps, "OUTPUTS", outputs), patch.object(angelic_footsteps, "_white_gold") as render:
                storage.read.return_value = b"new"
                render.return_value = b"bad"
                with self.assertRaisesRegex(ValueError, "Unexpected Angelic"):
                    angelic_footsteps.build(storage, data)
                self.assertEqual(list(data.iterdir()), [])
                render.return_value = b"good"
                angelic_footsteps.build(storage, data)
                self.assertEqual((data / angelic_footsteps.TARGET.removeprefix("data/")).read_bytes(), b"good")

    def test_genesis_rejects_unrecognized_source_or_modified_output(self):
        storage = Mock()
        storage.read.return_value = b"unrecognized"
        with tempfile.TemporaryDirectory() as folder:
            data = Path(folder)
            with self.assertRaisesRegex(ValueError, "Unreviewed Chronicle"):
                genesis_footsteps.build(storage, data)
            outputs = {hashlib.sha256(src).hexdigest(): hashlib.sha256(dst).hexdigest()
                       for src, dst in ((b"old", b"first"), (b"new", b"second"))}
            with patch.object(genesis_footsteps, "OUTPUTS", outputs), patch.object(genesis_footsteps, "_silver_smoke") as render:
                storage.read.return_value = b"new"
                render.return_value = b"first"
                with self.assertRaisesRegex(ValueError, "Unexpected Genesis"):
                    genesis_footsteps.build(storage, data)
                self.assertEqual(list(data.iterdir()), [])
                render.return_value = b"second"
                genesis_footsteps.build(storage, data)
                self.assertEqual((data / genesis_footsteps.TARGET.removeprefix("data/")).read_bytes(), b"second")

    def test_generated_art_requires_effects_and_both_previews(self):
        with tempfile.TemporaryDirectory() as folder:
            data = Path(folder)
            paths = []
            for preview, generator in (("footsteps_silver", genesis_footsteps), ("footsteps_angelic", angelic_footsteps),
                                       ("back_wings", angelic_wings)):
                paths.append(data / generator.TARGET.removeprefix("data/"))
                for suffix in ("", "_locked"):
                    name = f"cosmetics_preview_{preview}{suffix}"
                    paths += [data / cosmetics_art.PANEL / f"{name}.sprite",
                              data / cosmetics_art.LEGACY / "pd2r" / f"{name}.dc6"]
            for path in paths:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"asset")
            cosmetics_art.verify_generated_art(data)
            for path in paths:
                with self.subTest(asset=path.name):
                    path.write_bytes(b"")
                    with self.assertRaisesRegex(FileNotFoundError, "Missing or empty generated"):
                        cosmetics_art.verify_generated_art(data)
                    path.write_bytes(b"asset")

    def test_wings_reject_unrecognized_source_or_modified_output(self):
        storage = Mock()
        storage.read.return_value = b"unrecognized"
        with tempfile.TemporaryDirectory() as folder:
            data = Path(folder)
            with self.assertRaisesRegex(ValueError, "Unreviewed Chronicle backlight"):
                angelic_wings.build(storage, data)
            with self.assertRaisesRegex(ValueError, "Unreviewed Chronicle backlight"):
                angelic_wings.preview(storage, data)  # the tile preview needs a reviewed source too
            outputs = {hashlib.sha256(b"stock").hexdigest(): hashlib.sha256(b"reviewed").hexdigest()}
            with patch.object(angelic_wings, "OUTPUTS", outputs), patch.object(angelic_wings, "_wings") as render:
                storage.read.return_value = b"stock"
                render.return_value = b"changed"
                with self.assertRaisesRegex(ValueError, "Unexpected Angelic Wings"):
                    angelic_wings.build(storage, data)
                self.assertEqual(list(data.iterdir()), [])
                render.return_value = b"reviewed"
                angelic_wings.build(storage, data)
                self.assertEqual((data / angelic_wings.TARGET.removeprefix("data/")).read_bytes(), b"reviewed")
                angelic_wings.preview(storage, data / "preview")  # its own facing, never the installed file
                with patch.object(angelic_wings, "EVOLVE_SOURCE", "float3 face = self._6;\n"):
                    with self.assertRaisesRegex(ValueError, "preview facing no longer matches"):
                        angelic_wings._evolve(angelic_wings.PREVIEW_FACE)
                self.assertEqual(render.call_args.args, (b"stock", angelic_wings.PREVIEW_FACE))
                self.assertEqual((data / angelic_wings.TARGET.removeprefix("data/")).read_bytes(), b"reviewed")

    def test_every_dev_install_takes_the_current_art(self):
        installer = (ROOT / "tools/install.ps1").read_text()
        self.assertIn('"tools\\cosmetics_art.py") --game $Game --out $modData --toolkit $Toolkit', installer)
        self.assertNotIn("$missingArt", installer)  # art already in the mod may be from older inputs

    def test_derived_art_is_gitignored(self):
        # derived from Blizzard art: rendered for the release package, never committed
        names = [f"files/data/{cosmetics_art.PANEL}/cosmetics_{n}.sprite" for n in ("backdrop", "tab", "preview_aura_rathma")]
        names += ["files/" + genesis_footsteps.TARGET, "files/" + angelic_footsteps.TARGET, "files/" + angelic_wings.TARGET,
                  "files/data/global/ui/panel/pd2r/cosmetics_card.dc6",
                  "files/data/global/ui/panel/chronicle/rewardanims/chroniclereward_footsteps_a.dc6"]
        out = subprocess.run(["git", "check-ignore", *names], cwd=ROOT, capture_output=True, text=True).stdout.split()
        self.assertEqual(sorted(out), sorted(names))

    def test_the_release_renders_it(self):
        self.assertIn("tools/cosmetics_art.py", (ROOT / ".github/workflows/release.yml").read_text(encoding="utf-8"))


class SharedArt(unittest.TestCase):
    """The finished art and the renders are shared by their inputs, never by a folder's path (#3499)."""

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.data = self.root / "data"
        for rel in ("hd/vfx/a.particles", "hd/vfx/b.particles", "hd/vfx/t.texture"):
            self.put(self.data / rel, rel.encode())
        self.put(self.root / "kit/assetkit/fx/vm.py", b"code")
        self.rendered = []
        for patcher in (patch.object(cosmetics_art, "DATA", self.data),
                        patch.object(cosmetics_art.subprocess, "run", self.run_assetkit)):
            patcher.start()
            self.addCleanup(patcher.stop)

    def put(self, path, content):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(content)

    def run_assetkit(self, args, **_):
        self.rendered.append(args[4])
        for i in range(cosmetics_art.FRAMES + cosmetics_art.BLEND):
            Image.new("RGB", (4, 4)).save(Path(args[args.index("--out") + 1]) / f"x_t{i:03}.png")

    def render(self, name="a", slot="one", build=b"3.4"):
        self.put(self.root / slot / ".build.info", build)
        row = {"Preview": name, "Effect": f"data/hd/vfx/{name}.particles"}
        before = len(self.rendered)
        kit = self.root / "kit"
        cosmetics_art.render(row, self.root / slot, kit, self.root / "cache", data=self.data,
                             code=cosmetics_art.renderer(self.root / slot, kit))
        return len(self.rendered) > before

    def test_another_path_reuses_and_a_changed_input_renders(self):
        self.assertTrue(self.render())
        self.assertFalse(self.render())
        self.assertFalse(self.render(slot="another slot"))
        self.assertTrue(self.render("b"))
        self.put(self.data / "hd/vfx/b.particles", b"changed")
        self.assertFalse(self.render())  # another effect's file is not its input
        self.assertTrue(self.render("b"))
        self.put(self.data / "hd/vfx/t.texture", b"changed")
        self.assertTrue(self.render())
        self.put(self.root / "kit/assetkit/fx/vm.py", b"changed")
        self.assertTrue(self.render())
        self.assertTrue(self.render(build=b"3.5"))
        self.assertFalse(self.render(build=b"3.4"))

    def test_generated_effects_are_not_inputs(self):
        # the release writes them into files/data itself: its next run must find the same key
        before = cosmetics_art.effect_files(self.data)
        for generator in cosmetics_art.GENERATED.values():
            self.put(self.data / generator.TARGET.removeprefix("data/"), b"generated")
        self.assertEqual(cosmetics_art.effect_files(self.data), before)

    def test_a_failed_run_leaves_nothing_behind(self):
        cache = self.root / "cache"
        def fail(folder):
            (folder / "half").touch()
            raise RuntimeError("stopped")
        with self.assertRaises(RuntimeError):
            cosmetics_art.cached("panel", "0" * 16, fail, cache)
        self.assertEqual(list(cache.iterdir()), [])

    def test_an_entry_half_removed_by_prune_is_made_again(self):
        cache, key = self.root / "cache", "0" * 16
        def make(folder):
            (folder / "art").write_bytes(b"art")
        cosmetics_art.cached("panel", key, make, cache)
        with patch.object(cosmetics_art.shutil, "rmtree"):  # a file in use, or a killed run: nothing is removed
            cosmetics_art.prune(cache, keep=0)
        self.assertEqual((cosmetics_art.cached("panel", key, make, cache) / "art").read_bytes(), b"art")
        for left in cache.glob("tmp.*"):
            os.utime(left, (0, 0))
        cosmetics_art.prune(cache)
        self.assertEqual([p.name for p in cache.iterdir()], [f"panel-{key}"])

    def test_prune_keeps_the_last_used_of_each_name(self):
        cache = self.root / "cache"
        for age in range(5):
            for name in ("panel", "portal_wake"):
                self.put(cache / f"{name}-{age:016x}/done", b"")
                os.utime(cache / f"{name}-{age:016x}/done", (1000 - age, 1000 - age))
        cosmetics_art.cached("panel", f"{4:016x}", None, cache)  # reused, so the last used now
        self.put(cache / "wings-preview/x", b"")
        (cache / "tmp.running").mkdir()
        cosmetics_art.prune(cache, keep=2)
        self.assertEqual({p.name for p in cache.iterdir()}, {"wings-preview", "tmp.running"} | {
            f"{n}-{a:016x}" for n, a in (("panel", 4), ("panel", 0), ("portal_wake", 0), ("portal_wake", 1))})


class AngelicWings(unittest.TestCase):
    def test_back_is_its_own_category_and_state(self):
        back = [r for r in table(cosmetics_art.TABLE) if r["Category"] == "back"]
        store = (ROOT / "plugin/common/player_store.h").read_text()
        choice = dict(re.findall(r"(None|Wings) = (\d+)", store.split("struct BackChoice")[1].split("};")[0]))
        self.assertEqual([(r["Choice"], r["Requirement"] == "") for r in back], [(choice["None"], True), (choice["Wings"], False)])
        self.assertEqual((back[1]["Preview"], back[1]["Effect"]), ("back_wings", angelic_wings.TARGET))
        rows = table(ROOT / "files/data/global/excel/states.txt")
        index = int(re.search(r"WingsState = (\d+);", (ROOT / "plugin/common/cosmetic_aura.h").read_text())[1])
        # a new PD2R id: no other row claims its name or number, and it follows #3548's 292
        self.assertEqual([i for i, r in enumerate(rows) if r["state"] == "angelicwings" or r["*ID"] == str(index)], [index])
        self.assertEqual(rows[index]["*ID"], "293")
        self.assertEqual(len({r["*ID"] for r in rows}), len(rows))

    def test_marker_states_draw_nothing_by_themselves(self):
        # the host sets PD2R's states 291-293 on a player; each client draws the look only for one it verified (#3603)
        header = (ROOT / "plugin/common/cosmetic_aura.h").read_text()
        rows = table(ROOT / "files/data/global/excel/states.txt")
        for name in ("GenesisState", "AngelicState", "WingsState"):
            row = rows[int(re.search(rf"{name} = (\d+);", header)[1])]
            drawn = {k: v for k, v in row.items() if k not in ("state", "*ID", "*eol") and v not in ("", None)}
            self.assertEqual(drawn, {}, name)
        # so no table row may name PD2R's wings overlay either: the plugin adds it by row number
        overlays = [r["overlay"] for r in table(ROOT / "files/data/global/excel/overlay.txt") if r["overlay"] != "Expansion"]
        index = int(re.search(r"WingsOverlay = (\d+);", header)[1])
        self.assertEqual([i for i, name in enumerate(overlays) if name.lower() == "angelic_wings"], [index])
        for path in (ROOT / "files/data/global/excel").glob("*.txt"):
            if path.name != "overlay.txt":
                self.assertNotIn("angelic_wings", path.read_text(encoding="latin-1").lower().replace("\n", "\t").split("\t"), path.name)

    def test_overlay_row_and_world_space_definition(self):
        rows = table(ROOT / "files/data/global/excel/overlay.txt")
        wings = [r for r in rows if r["overlay"].lower() == "angelic_wings"]
        self.assertEqual(len(wings), 1)
        self.assertEqual((wings[0]["Filename"], wings[0]["Character"]), ("null", "common"))
        unit = json.loads((ROOT / "files/data/hd/overlays/common/angelic_wings.json").read_text("utf-8"))
        self.assertEqual((unit["type"], unit["name"]), ("OverlayDefinition", "angelic_wings"))
        self.assertEqual(unit["dependencies"]["particles"], [{"path": angelic_wings.TARGET}])
        components = {c["type"]: c for e in unit["entities"] for c in e["components"]}
        self.assertEqual(components["VfxDefinitionComponent"]["filename"], angelic_wings.TARGET)
        # its particles never age out: taking the overlay off or tearing it down must remove them at once
        self.assertIs(components["VfxDefinitionComponent"]["hardKillOnDestroy"], True)
        # No overlay in the game attaches to a bone; the root-bone try drew a broken frame in game (#3539)
        self.assertNotIn("EntityAttachmentDefinitionComponent", components)
        self.assertFalse(components["TransformDefinitionComponent"]["inheritOnlyPosition"])

    def check_wings_payload(self, data):
        # AssetKit evaluates values in separate numpy arrays. Check the actual VM storage too.
        from assetkit.formats.hd_particles import ParticleFile
        from assetkit.fx import cbvm, gamekinds, graph
        from assetkit.fx.lang.isa import C, reg_cls, reg_idx

        effect = graph.load(data)
        # Check both event directions. Renderer flags alone leave the light calls and Body Glow axis live.
        for platform in effect.platforms:
            graph_variant = graph.load(data, platform=platform)
            for layer in graph_variant.layers:
                if layer.name == "Body Glow" or any(r.kind == "light" for r in layer.renderers):
                    self.assertFalse(layer.inputs, platform)
                    self.assertFalse(any(layer.slot in e.targets for e in graph_variant.events), platform)
        renderers = [r for layer in effect.layers for r in layer.renderers if r.enabled]
        self.assertEqual([(r.index, r.kind, r.inputs["input0"]) for r in renderers],
                         [(angelic_wings.RENDERER, "billboard", "E")])
        renderer, = renderers
        self.assertTrue(gamekinds.drawn_by_game(renderer.kind, renderer.material))
        self.assertEqual([renderer.inputs[f"input{i}"] for i in (1, 2, 4)], ["F", "12", "10"])
        ids = {*angelic_wings.EMITTER, angelic_wings.SPAWN, *angelic_wings.EVOLVE}
        scripts = {s.obj + 1: s for s in cbvm.scripts(ParticleFile(data)) if s.obj + 1 in ids}
        self.assertEqual(scripts.keys(), ids)
        for number, sc in scripts.items():
            with self.subTest(script=number):
                self.assertEqual(sc.ext_names[-2:], [None, "EffectID"])
                self.assertEqual(sc.ext_names.count(None), 1)
                if number in angelic_wings.EVOLVE:
                    # Transform the complete point as stock does, in addition to measuring the origin.
                    calls = [sc.fn_names[i.imm[2]] for i in sc.code if i.name == "call"]
                    self.assertEqual(calls.count("xform_l2w_f_masked_float3_int_pCtxS"), 2)
                for ins in sc.code:
                    for r in ins.regs + [r for _, r in ins.args]:
                        if r != cbvm.NONE and reg_cls(r) != C:
                            self.assertLess(reg_idx(r), sc.head[5 + reg_cls(r)])
                    if ins.name in ("st", "stz"):
                        self.assertTrue(sc.ext_desc[ins.imm[0]][4] & 2, "store into a read-only stream")
                    if ins.name in ("mul", "madd"):
                        self.assertNotEqual(reg_cls(ins.regs[1]), C, "constant first multiplier")
                    if ins.name not in ("call", "vct", "dup", "sel") or ins.regs[0] == cbvm.NONE:
                        continue
                    dst = ins.regs[0]
                    inputs = ins.regs[1:] + [r for _, r in ins.args]
                    self.assertNotIn((reg_cls(dst), reg_idx(dst)), [(reg_cls(r), reg_idx(r)) for r in inputs],
                                     cbvm.ins_text(ins, sc))

    def check_wings_tight_turn(self, data):
        from assetkit.fx import sim

        run = sim.Sim(data, seed=1)
        origin = run.ctx.transform[:3, 3]
        origin[:] = [1400, 24, -900]
        run.step(2.0)
        layer = next(x for x in run.layers if x.slot.name == angelic_wings.LAYER)
        # Sample every core and streamer at uniform intervals, with no random mantle width.
        n = 129
        side, rib, stream, u = np.meshgrid([-1, 1], range(4), [0, 1], np.linspace(0, 1, n), indexing="ij")
        self.assertGreaterEqual(layer.n, u.size)
        layer.streams["B"][:u.size] = np.stack([side, rib, u], axis=-1).reshape(-1, 3)
        layer.streams["C"][:u.size, 0] = 0
        layer.streams["C"][:u.size, 1] = stream.ravel()

        def step(velocity):
            origin[:] += np.asarray(velocity, np.float32) / 30
            run.step(1 / 30)

        # Change course, stop while the tips are still turning, then nearly reverse. Previously
        # adjacent samples chose opposite directions and left detached sections for over a second.
        for velocity, frames in [((0, 0, 12), 15), ((12, 0, 0), 24), ((0, 0, 0), 22)]:
            for _ in range(frames):
                step(velocity)
        for frame in range(38):
            step((-12, 0, -0.54) if frame < 24 else (0, 0, 0))
            points = layer.streams["E"][:u.size].reshape(-1, n, 3)
            chord = np.diff(points, axis=1)
            lengths = np.linalg.norm(chord, axis=2)
            self.assertLess(lengths.max(), 0.25, f"detached strand at frame {frame}")
            # In the first quarter of each strand, neighbouring tangents should turn gently.
            tangent = chord[:, :32] / lengths[:, :32, None]
            alignment = (tangent[:, 1:] * tangent[:, :-1]).sum(axis=2)
            self.assertGreater(alignment.min(), np.cos(np.deg2rad(8)), f"root kink at frame {frame}")

    @unittest.skipUnless(os.environ.get("PD2R_GAME"), MISSING_GAME)
    def test_wings_follow_the_walking_direction_and_keep_it_at_rest(self):
        import pd2_strings
        import pd2_table
        pd2_strings.modkit()
        toolkit = pd2_table.toolkit(ROOT)
        sys.path.insert(0, str(toolkit))
        os.environ.setdefault("MODKIT_CASCLIB", str(toolkit / "build/CascLib/Release/CascLib.dll"))
        from assetkit.fx import sim
        from modkit import casc
        storage = casc.Storage(Path(os.environ["PD2R_GAME"]))
        try:
            stock = storage.read("data:" + angelic_wings.SOURCE)
            with tempfile.TemporaryDirectory() as folder:
                angelic_wings.preview(storage, Path(folder))
                preview = (Path(folder) / angelic_wings.TARGET.removeprefix("data/")).read_bytes()
        finally:
            storage.close()
        data = angelic_wings.generate(stock)
        self.check_wings_payload(data)
        self.check_wings_payload(preview)
        self.check_wings_tight_turn(data)
        # A persisted Back choice can create the overlay before the first step at a nonzero map position.
        run, pos = sim.Sim(data, seed=1), np.array([1400, 24, -900], np.float32)

        def walk(velocity, seconds, dt=1 / 30):
            nonlocal pos
            for _ in range(round(seconds / dt)):
                pos = pos + np.float32(dt) * np.asarray(velocity, np.float32)
                frame = np.eye(4, dtype=np.float32)
                frame[:3, 3] = pos  # an overlay: the unit's position, never its facing
                run.ctx.transform = frame
                run.step(dt)
            layer = next(x for x in run.layers if x.slot.name == angelic_wings.LAYER)
            alpha = np.asarray(layer.streams["11"][:layer.n]).reshape(layer.n, -1)[:, 0]
            shown = (alpha > 0) & (np.asarray(layer.streams["F"][:layer.n]).reshape(-1) > 0)
            return layer.n, np.asarray(layer.streams["E"][:layer.n])[shown] - pos

        count, shown = walk((0, 0, 0), 2.0)
        self.assertGreater(count, 2000)
        self.assertEqual(len(shown), 0, "no facing seen yet: nothing guessed")
        # Include disabled billboards. At a nonzero map position an unbound HeadPosition used to
        # stretch the Body Glow axis thousands of units even before the first step.
        for layer in run.layers:
            for renderer in layer.slot.renderers:
                if layer.n and renderer.kind == "billboard" and "input4" in renderer.inputs:
                    axis = layer.streams[renderer.inputs["input4"]][:layer.n]
                    self.assertLess(np.linalg.norm(axis, axis=1).max(), 10.0, layer.slot.name)
        for velocity, rest, behind in (((6, 0, 0), 3.0, 0), ((0, 0, -6), 40.0, 2)):
            sign = -np.sign(sum(velocity))
            count, running = walk(velocity, 0.5)
            if behind == 2:  # mid-turn from +x to -z: the roots have turned, the tips still follow through
                self.assertTrue(0.05 < (sign * running[:, behind] <= 0.3).mean() < 0.9, "the tips lag the turn")
            count, shown = walk((0, 0, 0), rest)  # standing: the turn settles and the facing stays
            self.assertGreater(len(shown), count * 0.95)
            back = sign * shown[:, behind]
            self.assertTrue((back > 0.3).all(), "every point sits behind the walking unit")
            self.assertGreater(shown[:, 1].min(), 0.7, "off the ground")
            self.assertTrue(10.0 < shown[:, 1].max() < 12.5, "crest above the head")
            across = shown[:, 2 - behind]
            self.assertGreater(min((across < -1).sum(), (across > 1).sum()), count // 4, "both wings")
            self.assertTrue(12.0 < np.ptp(across) < 14.0, "settled span at 65% shoulder-relative scale")
            if behind == 0:  # running sweeps the ribbons back; at rest they spread again
                self.assertGreater(np.median(-running[:, 0]), np.median(back) + 0.1)
        # A reversal has zero cross product. A normalized linear blend can stick facing the old way forever.
        walk((0, 0, 6), 0.5)
        count, shown = walk((0, 0, 0), 6.0)
        self.assertGreater(len(shown), count * 0.95)
        self.assertTrue((shown[:, 2] < -0.3).all(), "both wings settle after a 180 degree turn")
        # Walk toward the camera, then measure the actual start of every ribbon against the torso.
        walk((4, 0, 4), 0.5)
        layer = next(x for x in run.layers if x.slot.name == angelic_wings.LAYER)
        layer.streams["B"][:layer.n, 2] = 0.0
        count, roots = walk((0, 0, 0), 0.5)
        self.assertGreater(len(roots), count * 0.95)
        x, y, z = roots.T
        depth = -(x + z) / np.sqrt(2)
        self.assertTrue((abs(x - z) / np.sqrt(2) < 0.45).all(), "roots inside shoulder width")
        self.assertTrue((depth > 0.3).all(), "behind the torso")
        self.assertTrue((y * np.cos(np.pi / 6) + depth * 0.5 < 4.6).all(), "below head at 30 degrees")
        self.assertFalse(run.state().lights)
        run.stop()  # the state is cleared: none of the never-ageing particles may stay
        run.step(1 / 30)
        self.assertEqual(next(x for x in run.layers if x.slot.name == angelic_wings.LAYER).n, 0)
        self.assertFalse([k for k, v in run.stats["calls"].items() if "Light" in k and v])
        # the tile preview's copy: visible at rest, both wings spread towards the game camera (azimuth 45)
        tile = sim.Sim(preview, seed=1)
        tile.ctx.transform = np.eye(4, dtype=np.float32)
        tile.step(2.0)
        self.assertFalse(tile.state().lights)
        self.assertFalse([k for k, v in tile.stats["calls"].items() if "Light" in k and v])
        layer = next(x for x in tile.layers if x.slot.name == angelic_wings.LAYER)
        points = np.asarray(layer.streams["E"][:layer.n])
        self.assertGreater(layer.n, 2000)
        self.assertGreater((np.asarray(layer.streams["11"][:layer.n]).reshape(layer.n, -1)[:, 0] > 0).mean(), 0.95)
        self.assertTrue(((points[:, 0] + points[:, 2]) / np.sqrt(2) > 0.3).all(), "behind a unit facing away")
        self.assertTrue((points[:, 1] > 0.7).all() and 10.0 < points[:, 1].max() < 12.5)
        # Let delayed spawns finish, then sample the same crest at three points in the next pulse.
        tile.step(1.65)
        # Light peaks at the root, middle and tip in order,
        # while the tip moves relative to the root even though the preview transform never changes.
        side, ribbon, u = np.asarray(layer.streams["B"][:layer.n]).T
        crest = (side > 0) & (ribbon == 0)
        bands = [crest & (abs(u - center) < 0.07) for center in (0.15, 0.42, 0.69)]
        brightness, reach = [], []
        for frame in range(3):
            if frame:
                tile.step(0.5)
            alpha = np.asarray(layer.streams["11"][:layer.n]).reshape(layer.n, -1)[:, 0]
            brightness.append([alpha[band].mean() for band in bands])
            y = np.asarray(layer.streams["E"][:layer.n])[:, 1]
            reach.append(y[crest & (u > 0.85)].mean() - y[crest & (u < 0.1)].mean())
        np.testing.assert_array_equal(np.argmax(brightness, axis=0), [0, 1, 2])
        self.assertGreater(np.ptp(reach), 0.25)

        # Random samples rarely hit the endpoint. Evaluate the compiled curve at u=0 on both shoulders.
        layer.streams["B"][:layer.n, 2] = 0.0
        tile.step(1 / 30)
        x, y, z = np.asarray(layer.streams["E"][:layer.n]).T
        np.testing.assert_allclose((z - x) / np.sqrt(2), side * 0.36, atol=1e-5)
        np.testing.assert_allclose((x + z) / np.sqrt(2), 0.56, atol=1e-5)
        np.testing.assert_allclose(y, 4.80 - 0.06 * ribbon, atol=1e-5)


class PackageCheck(unittest.TestCase):
    """cosmetics_art.package_problems on a package data folder (#3543): synthetic files, the real options table."""

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.source, self.data = Path(folder.name) / "source", Path(folder.name) / "data"
        table_rel = cosmetics_art.TABLE.relative_to(cosmetics_art.DATA).as_posix()
        files = {p.replace("*", "x"): b"tracked " + p.encode() for p in cosmetics_art.SHIPPED}
        files[table_rel] = cosmetics_art.TABLE.read_bytes()
        for rel, content in files.items():
            (self.source / rel).parent.mkdir(parents=True, exist_ok=True)
            (self.source / rel).write_bytes(content)
        for rel in files:
            self.put(rel, (self.source / rel).read_bytes())
        for rel in cosmetics_art.package_art(cosmetics_art.rows()) | {
                g.TARGET.removeprefix("data/") for g in cosmetics_art.GENERATED.values()}:
            self.put(rel, b"art")
        tables = {}
        for name, column, key, index in cosmetics_art.INDEXED:
            lines = tables.setdefault(name, [f"{column}\t*ID"] + [f"filler{i}\t{i}" for i in range(1200)])
            lines[1 + index] = f"{key}\t{index}"
        for bank in ("global/excel", "global/excel/base"):
            for name, lines in tables.items():
                self.put(f"{bank}/{name}.txt", ("\n".join(lines) + "\n").encode())

    def put(self, rel, content):
        (self.data / rel).parent.mkdir(parents=True, exist_ok=True)
        (self.data / rel).write_bytes(content)

    def problems(self):
        return cosmetics_art.package_problems(self.data, self.source)

    def test_fixed_picker_assets_match_each_renderer(self):
        # Check the fixed controls independently of the generated package fixture.
        self.assertEqual(cosmetics_art.package_art([]), {
            f"{cosmetics_art.PANEL}/cosmetics_tab.sprite",
            f"{cosmetics_art.PANEL}/cosmetics_tab.lowend.sprite",
            f"{cosmetics_art.PANEL}/cosmetics_track.sprite",
            f"{cosmetics_art.PANEL}/cosmetics_track.lowend.sprite",
            f"{cosmetics_art.PANEL}/cosmetics_backdrop.sprite",
            f"{cosmetics_art.PANEL}/cosmetics_backdrop.lowend.sprite",
            f"{cosmetics_art.LEGACY}/pd2r/cosmetics_backdrop.dc6",
            f"{cosmetics_art.LEGACY}/pd2r/cosmetics_card.dc6",
            f"{cosmetics_art.LEGACY}/pd2r/cosmetics_toggle.dc6",
        })

    def test_shipped_patterns_match_the_tracked_source(self):
        for pattern in cosmetics_art.SHIPPED:
            self.assertTrue(list(cosmetics_art.DATA.glob(pattern)), pattern)
        art = cosmetics_art.package_art(cosmetics_art.rows())
        for rel in (f"{cosmetics_art.PANEL}/cosmetics_preview_portal_wake.sprite",
                    f"{cosmetics_art.PANEL}/cosmetics_preview_portal_wake_locked.sprite",
                    f"{cosmetics_art.PANEL}/cosmetics_preview_back_wings_locked.sprite",
                    f"{cosmetics_art.PANEL}/cosmetics_preview_chronicle_footsteps_a_locked.sprite",
                    f"{cosmetics_art.LEGACY}/chronicle/rewardanims/chroniclereward_footsteps_w.dc6",
                    f"{cosmetics_art.LEGACY}/pd2r/cosmetics_preview_footsteps_angelic_locked.dc6"):
            self.assertIn(rel, art)
        self.assertNotIn(f"{cosmetics_art.PANEL}/cosmetics_preview_portal_default_locked.sprite", art)

    def test_indexes_match_the_plugin(self):
        source = "".join((ROOT / "plugin" / h).read_text() for h in ("common/cosmetic_aura.h", "core-rules/cosmetics/chronicle.h"))
        values = {int(v) for v in re.findall(r"(?:GenesisState|AngelicState|WingsState|WingsOverlay|GenesisPrint|AngelicPrint) = (\d+);", source)}
        self.assertEqual(values, {i for *_, i in cosmetics_art.INDEXED})
        store = (ROOT / "plugin/common/player_store.h").read_text()
        self.assertEqual(cosmetics_art.RETIRED, {("portal", re.search(r"Retired = (\d+)", store)[1])})

    def test_complete_package_passes(self):
        self.assertEqual(self.problems(), [])

    def test_low_texture_preview_is_required_only_for_a_current_row(self):
        preview = f"{cosmetics_art.PANEL}/cosmetics_preview_back_wings_locked.lowend.sprite"
        stale = f"{cosmetics_art.PANEL}/cosmetics_preview_portal_old.lowend.sprite"
        self.put(preview, b"low texture")
        self.assertEqual(self.problems(), [])
        (self.data / preview).unlink()
        self.put(stale, b"old")
        self.assertEqual(self.problems(), [
            f"missing or empty: {preview}",
            f"stale picker art without a row: {stale}"])

    def test_missing_shadowed_or_empty_assets_fail(self):
        badge = f"{cosmetics_art.PANEL}/member_x.sprite"
        (self.data / badge).unlink()
        self.put("hd/vfx/textures/archangels_wake/x.texture", b"stale generated/data copy")
        self.put(f"{cosmetics_art.PANEL}/cosmetics_preview_back_wings_locked.sprite", b"")
        (self.data / angelic_wings.TARGET.removeprefix("data/")).unlink()
        self.assertEqual(self.problems(), [
            f"missing or different from the source: {badge}",
            "missing or different from the source: hd/vfx/textures/archangels_wake/x.texture",
            f"missing or empty: {cosmetics_art.PANEL}/cosmetics_preview_back_wings_locked.sprite",
            f"missing or empty: {angelic_wings.TARGET.removeprefix('data/')}"])

    def test_conflicting_ids_retired_choice_and_stale_art_fail(self):
        table = self.data / cosmetics_art.TABLE.relative_to(cosmetics_art.DATA)
        text = table.read_text()
        text += "portal\t5\tCopy\t\tx\tportal_wake\t\t\t\t\nportal\t2\tAngelic Portal\t\tx\tportal_angelic\t\t\t\t\n"
        table.write_bytes(text.encode())
        self.source.joinpath(table.relative_to(self.data)).write_bytes(text.encode())  # a source that also has them
        self.put(f"{cosmetics_art.PANEL}/cosmetics_preview_portal_old.sprite", b"art")
        states = self.data / "global/excel/base/states.txt"
        states.write_text(states.read_text() + "angelicwings\t1300\n")
        missiles = self.data / "global/excel/missiles.txt"
        missiles.write_text(missiles.read_text().replace("angelicfootprint\t1129", "filler1129\t1129"))
        problems = self.problems()
        for expected in ("duplicate choice ('portal', '5')", "duplicate preview portal_wake",
                         "retired choice offered again: ('portal', '2')",
                         f"stale picker art without a row: {cosmetics_art.PANEL}/cosmetics_preview_portal_old.sprite",
                         "global/excel/base/states.txt: angelicwings is not the one row 293",
                         "global/excel/missiles.txt: angelicfootprint is not the one row 1129"):
            self.assertIn(expected, problems)

    def test_precheck_checks_each_mode_folder(self):
        import release_precheck
        root = self.source.parent / "root"
        (root / "files").mkdir(parents=True)
        self.source.rename(root / "files/data")
        standard, league = root / "stage/PD2Resurrected/PD2Resurrected.mpq", root / "stage/PD2RLeague/PD2RLeague.mpq"
        standard.mkdir(parents=True)
        self.data.rename(standard / "data")
        import shutil
        shutil.copytree(standard / "data", league / "data")
        args = ["--root", str(root), "--cosmetics", str(standard.parent), "--cosmetics", str(league.parent)]
        self.assertEqual(release_precheck.main(args), 0)
        (league / "data" / f"{cosmetics_art.PANEL}/member_x.sprite").write_bytes(b"other")
        self.assertEqual(release_precheck.main(args), 1)


class Art(unittest.TestCase):
    def test_wake_picker_has_clearance_without_changing_other_previews(self):
        rows = {r["Preview"]: r for r in cosmetics_art.rows()}
        with tempfile.TemporaryDirectory() as tmp:
            for preview, expected in (("portal_wake", "896x800"), ("portal_invader", "700x800")):
                with patch.object(subprocess, "run", side_effect=subprocess.CalledProcessError(1, "fx")) as render:
                    with self.assertRaises(subprocess.CalledProcessError):
                        cosmetics_art.render(rows[preview], ROOT, ROOT, Path(tmp), code=b"")
                args = render.call_args.args[0]
                self.assertEqual(args[args.index("--size") + 1], expected)
                self.assertEqual(args[args.index("--frames") + 1], "60")
        # The leftmost motes extend past the old 350 px half-width.
        effect = np.zeros((*cosmetics_art.WAKE_RENDER[::-1], 3))
        cx = effect.shape[1] // 2
        effect[400, [cx - 359, cx + 347]] = 255
        tile = cosmetics_art.frame_effect(effect)
        self.assertEqual(tile.shape, (296, 210, 4))

    def test_inset_frame_keeps_the_border_and_opens_the_centre(self):
        panel = np.full((300, 200, 4), 255.0)
        panel[10:-10, 10:-10, :3] = 5  # a light border round a dark inside
        frame = cosmetics_art.inset_frame(panel, (500, 400), c=30)
        self.assertEqual(frame.shape, (400, 500, 4))
        inside = cosmetics_art.opening(frame)
        self.assertTrue(inside[200, 250] and inside[11, 11] and not inside[5, 5] and not inside[395, 495])

    def test_silver_preview_preserves_dark_smoke_and_bright_sparks(self):
        contrast = np.zeros((90, 90, 3))
        contrast[10:40, 20:70] = 80
        contrast[50:80, 20:70] = -90
        tile, = cosmetics_art.frame_effects([contrast], dark=True)
        delta = tile[..., :3] - cosmetics_art.slate()
        self.assertLess(delta.min(), -30)
        self.assertGreater(delta.max(), 80)

    def test_black_portal_darkens_a_lit_tile(self):
        opacity = np.zeros((100, 100, 3))
        opacity[25:75, 25:75] = 255
        tile, = cosmetics_art.frame_effects([opacity], dark=True)
        self.assertGreater(cosmetics_art.slate().std(axis=(0, 1)).min(), 3)
        np.testing.assert_array_equal(cosmetics_art.slate(), cosmetics_art.slate())
        self.assertLess(tile[148, 105, :3].max(), 1)
        self.assertGreater(tile[148, 5, :3].min(), 10)
        self.assertGreater(cosmetics_art.locked(tile)[..., 0].max(), 100)

    def test_whole_effect_fits_the_slot_and_locked_is_grey(self):
        effect = np.zeros((800, 700, 3))
        effect[200:300, 100:600] = [200, 40, 40]  # wider than the slot's shape: shrunk to fit, not cropped
        out = cosmetics_art.frame_effect(effect)
        self.assertEqual(out.shape, (296, 210, 4))
        ys, xs = np.nonzero(out[..., 0] > 100)
        self.assertAlmostEqual((xs.max() - xs.min() + 1) / 210, 0.88, delta=0.02)
        self.assertTrue(xs.min() > 8 and xs.max() < 202)
        grey = cosmetics_art.locked(out)
        self.assertTrue(np.allclose(grey[..., 0], grey[..., 2]))
        self.assertGreater(grey[..., 0].max() - grey[..., 0].min(), 150)


class NoEffect(unittest.TestCase):
    def test_none_tile_is_a_readable_no_sign(self):
        tile = cosmetics_art.nothing()
        self.assertEqual(tile.shape, (296, 210, 4))
        self.assertGreater(tile[148, 105, 0], 120)          # the slash crosses the centre
        self.assertGreater(tile[148, 105 + 52, 0], 120)     # the ring
        self.assertLess(tile[148 + 30, 105 - 30, 0], 60)    # dark inside, off the slash


class Loop(unittest.TestCase):
    def test_loop_ends_where_it_starts(self):
        frames = [np.full((2, 2, 3), float(i)) for i in range(60)]
        out = cosmetics_art.loop(frames, 48, 12)
        self.assertEqual(len(out), 48)
        self.assertEqual(out[0][0, 0, 0], 48)    # frame 48 continues frame 47
        self.assertEqual(out[47][0, 0, 0], 47)
        self.assertEqual(out[12][0, 0, 0], 12)


if __name__ == "__main__":
    unittest.main()
