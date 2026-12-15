"""#951: uber keys run through core-events' own item spell, and only finished uber areas open."""
import unittest
import re
from pathlib import Path

import data_tables

ROOT = Path(__file__).resolve().parents[2]
BINDINGS = re.compile(r'\{"(\w+)", (\d+), (\d+), Source::(\w+), (true|false), (true|false)\}')


def bindings():
    out = {}
    for f in (ROOT / "plugin/placements").glob("*.cpp"):
        for enc, level, target, src, uber, nowp in BINDINGS.findall(f.read_text(encoding="utf-8")):
            out[enc] = (int(level), int(target), src, uber == "true", nowp == "true")
    return out


class UberAccessTests(unittest.TestCase):
    def test_keys_use_the_core_events_item_spell(self):
        data_tables.need(self)
        misc = {r["name"]: r for r in data_tables.rows("misc")}
        keys = {n: misc[n] for n in ("Uber Map", "Rathma Map", "Lucion Map")}
        assert all(r["pSpell"] == "19" for r in keys.values())
        assert keys["Uber Map"]["len"] == "145"  # Diablo Clone's arena 145 (#958); 170 only at runtime (#2328)
        assert keys["Rathma Map"]["len"] == "224"  # Rathma's first stage, native 224 (PD2 161, #2369)
        assert keys["Lucion Map"]["len"] == "227"  # Lucion's arena, native 227 (PD2 188, #2369)
        src = (ROOT / "plugin/core-events/uber_entry.cpp").read_text(encoding="utf-8")
        assert "UberKeySpell = 19" in src and "IsUberLevel" in src

    def test_dclone_key_falls_back_to_145_without_the_fort_ds1(self):
        """#2328: a plain install (no level 170 DS1) keeps the key on 145; the probe names lvlprest 170's own DS1."""
        data_tables.need(self)
        src = (ROOT / "plugin/core-events/uber_entry.cpp").read_text(encoding="utf-8")
        tail = re.search(r'FortDs1\[\] = "([^"]+)"', src).group(1)
        fort = [r for r in data_tables.rows("lvlprest") if r["LevelId"] == "170"]
        assert len(fort) == 1 and tail == "data/global/tiles/" + fort[0]["File1"].lower(), tail
        # the decision: 145 -> 170 only when the DS1 is there, and 170 -> 145 when it is not
        assert "KeyDestination(10, 10, 20, false) == 10" in src and "KeyDestination(10, 10, 20, true) == 20" in src
        assert "KeyDestination(20, 10, 20, false) == 10" in src
        parts = (ROOT / "plugin/core-events/ubers/parts.cpp").read_text(encoding="utf-8")
        assert '"dclonefort", InstallDcloneFort' in parts

    def test_organs_open_stock_tristram_portal(self):
        data_tables.need(self)
        misc = {r["code"]: r for r in data_tables.rows("misc")}
        for code in ("rtmf", "uba", "ubaa", "ubab", "ubac", "ubtm"):
            assert misc[code]["spawnable"] == misc[code]["useable"] == "0"
            assert not misc[code]["pSpell"]
        recipes = [r for r in data_tables.rows("cubemain") if r["enabled"] == "1"]
        portals = [r for r in recipes if r["output"] == "Pandemonium Finale Portal"]
        assert len(portals) == 1
        portal = portals[0]
        assert portal["op"] == "28"
        assert [portal[f"input {i}"] for i in (1, 2, 3)] == ["dhn", "bey", "mbr"]
        assert not any(r["output"].split(",")[0] == "ubtm" for r in recipes)


    def test_stock_areas_are_not_ubers_and_tristram_is_the_d2r_uber(self):
        b = bindings()
        for n in ("miniuber1", "miniuber2", "miniuber3"):
            assert b[n][2] == "Vanilla" and not b[n][3], n
        assert b["tristram"][2] == "D2RTristram" and b["tristram"][3] and b["tristram"][1] == 136


    def test_every_uber_level_is_a_known_destination(self):
        for enc, (level, target, src, uber, _nw) in bindings().items():
            if uber:
                assert src in ("Private", "D2RTristram") or level in (170, 224, 227), enc  # native (#2328, #2369)
                assert target >= 145 or src == "D2RTristram", enc


    def test_tristram_binding_is_d2r_136(self):
        src = (ROOT / "plugin/placements/miniubers.cpp").read_text()
        assert '{"tristram", 136, 136, Source::D2RTristram, true, true}' in src
