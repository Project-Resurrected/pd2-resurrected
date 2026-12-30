"""#2375: PD2's map recipes (188 of its 191 rows) on the native mXX maps, with PD2R's stat ids and the #1400 fortify rule."""
import re
import unittest

import data_tables

OPEN_TYPES = {"useitem", "usetype"}
STATS = {"414", "511", "402"}  # corruptor, heroic, treacherous (PD2 361, 458, 276)


class MapRecipeTests(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)
        rows = data_tables.rows("cubemain")
        i = next(k for k, r in enumerate(rows) if r["description"] == "t1 map upgrade mag to rare")
        self.block = rows[i:]
        self.rows = [r for r in self.block if r["output"] and r["input 1"]]
        known = {r["code"] for r in data_tables.rows("misc")} | {r["Code"] for r in data_tables.rows("itemtypes")}
        self.known = known | OPEN_TYPES
        self.props = {r["code"] for r in data_tables.rows("properties")}

    def desc(self, part):
        return [r for r in self.rows if part in r["description"]]

    def test_the_block_is_pd2s_rows_minus_the_three_fortify_refusals(self):
        assert len(self.block) == 187  # the 3-gem refusal stands before the generic rerolls (#3608)
        assert len([r for r in self.block if r["op"] == "30"]) == 21  # PD2's 25 less it and the three fortify refusals

    def test_inputs_and_outputs_are_valid_codes(self):
        for r in self.rows:
            for k in range(1, 8):
                c = r[f"input {k}"].strip('"').split(",")[0]
                assert not c or c in self.known, (r["description"], c)
            assert r["output"].strip('"').split(",")[0] in self.known, r["description"]
            for k in range(1, 6):
                m = r[f"mod {k}"]
                assert not m or m in self.props, (r["description"], m)

    def test_no_pd2_t_code_is_left_and_uniques_use_the_m_codes(self):
        for r in self.block:
            for k in ("input 1", "input 2", "input 3", "output"):
                assert not re.match(r'"?t5[1-8],', r[k]), (r["description"], r[k])
        outs = sorted(r["output"] for r in self.block if r["description"].startswith(("t1 > ", "t2 > ", "t3 > ")))
        assert sorted(set(outs)) == [f'"m{n},uni"' for n in range(33, 41)]

    def test_a_corrupted_map_from_a_low_area_can_become_the_unique_map(self):  # #3883: D2R skips a unique above the item's level
        levels = {r["code"]: int(r["lvl"]) for r in data_tables.rows("uniqueitems") if re.fullmatch(r"m\d\d", r["code"])}
        outs = [r for r in self.block if r["output"].endswith(',uni"')]
        assert len(outs) == 24
        for r in outs:  # `lvl` makes the map at that level; `ilvl` alone copies the old map's, 67 and up in Hell's Act 1
            assert int(r["lvl"] or 0) >= levels[r["output"].strip('"').split(",")[0]], r["description"]

    def test_stat_ids_are_pd2rs(self):
        ops = [r for r in self.block if r["op"] in ("16", "18")]
        assert len(ops) == 121 and {r["param"] for r in ops} == STATS
        assert {r["param"] for r in ops if "heroed" in r["description"]} == {"511"}
        assert {r["param"] for r in ops if "ear" in r["description"]} == {"402"}

    def test_numinputs_is_the_summed_qty(self):
        for r in self.rows:
            if r["op"] == "30":
                continue
            ins = [r[f"input {k}"].strip('"') for k in range(1, 8) if r[f"input {k}"]]
            want = sum(int(m.group(1)) if (m := re.search(r"qty=(\d+)", i)) else 1 for i in ins)
            assert int(r["numinputs"]) == want, r["description"]

    def test_any_map_recipes_reach_every_map(self):  # #3738: `cmap` holds the T1-T3 types only, so they skipped T4 and T5
        types = {r["Code"]: r for r in data_tables.rows("itemtypes") if r["Code"]}

        def parents(code):
            row = types.get(code)
            return {code} | parents(row["Equiv1"]) | parents(row["Equiv2"]) if row else set()

        maps = [r for r in data_tables.rows("misc") if re.fullmatch(r"m\d\d", r["code"])]
        assert len(maps) == 40
        for r in maps:
            assert "map" in parents(r["type"]) | parents(r["type2"]), r["code"]
        first = [r["input 1"].strip('"').split(",")[0] for r in self.block]
        assert "cmap" not in first and first.count("map") == 31  # PD2's word; the 32nd, the 3-gem refusal, stands above the block

    def test_a_dungeon_map_rolls_before_its_corruption_outcomes(self):  # #3738: else the first outcome row takes every map
        shard = [r for r in self.rows if r["input 2"] == '"wss,qty=1"' and r["op"] in ("16", "18")]
        roll = next(i for i, r in enumerate(shard) if r["op"] == "18")
        outcomes = [i for i, r in enumerate(shard) if r["op"] == "16" and r["input 1"].strip('"') == "t4me"]
        assert shard[roll]["input 1"] == "map" and len(outcomes) == 10 and roll < min(outcomes)

    def inputs(self, row):
        return [row[f"input {k}"].strip('"') for k in range(1, 8) if row[f"input {k}"]]

    def test_the_orbs_make_reroll_and_upgrade_magic_maps_as_in_pd2(self):  # #4046
        rows = [r for r in self.rows if r["enabled"] == "1" and r["op"] != "30"]
        for t in (1, 2, 3):
            got = {frozenset(self.inputs(r)): r["output"].strip('"') for r in rows}
            nor, mag = f"t{t}me,nor,qty=1", f"t{t}me,mag"
            want = {frozenset({nor, "jewg,qty=1", "imma,qty=1"}): "usetype,mag", frozenset({nor, "irma,qty=1"}): "usetype,mag",
                    frozenset({f"{mag},qty=1", "imma,qty=1"}): "usetype,mag", frozenset({f"{mag},qty=1", "irma,qty=1"}): "usetype,mag",
                    frozenset({mag, "upma,qty=1", "rune,qty=1", "ggm4,qty=1"}): "usetype,rar",
                    frozenset({mag, "urma,qty=1"}): "usetype,rar"}
            self.assertEqual({k: got.get(k) for k in want}, want, f"tier {t}")

    def test_no_recipe_needs_the_same_input_on_two_lines(self):
        # #3730: core-rules' matcher gives every matching item to the first line, so such a row never matches
        # (docs/features/map-recipes.md). PD2's own spares are fine beside a `qty=N` row with the same output.
        rows = [r for r in self.rows if r["enabled"] == "1" and r["op"] != "30"]

        def kind(i):
            return i.split(",qty=")[0].split(",")[0]

        whole = {(r["output"], tuple(sorted({kind(i) for i in self.inputs(r)}))) for r in rows
                 if len({kind(i) for i in self.inputs(r)}) == len(self.inputs(r))}
        for r in rows:
            kinds = [kind(i) for i in self.inputs(r)]
            if len(set(kinds)) < len(kinds):
                self.assertIn((r["output"], tuple(sorted(set(kinds)))), whole, r["description"])

    def test_three_to_one_keeps_the_quality(self):  # #3730: three rare T1 maps made one normal map
        for t in (1, 2, 3):
            three = {self.inputs(r)[0]: r["output"].strip('"') for r in self.rows
                     if r["enabled"] == "1" and len(self.inputs(r)) == 1 and self.inputs(r)[0].startswith(f"t{t}me")}
            self.assertEqual(three, {f"t{t}me,nor,qty=3": f"t{t}me,nor", f"t{t}me,mag,qty=3": f"t{t}me,mag",
                                     f"t{t}me,rar,qty=3": f"t{t}me,rar"})

    def test_the_ear_refusals_stand_directly_before_their_recipe(self):
        for i, r in enumerate(self.block):
            if r["description"].startswith("map norm + ear"):
                u, real = self.block[i + 1], self.block[i + 2]
                assert (u["op"], real["op"]) == ("30", "18") and u["input 2"] == real["input 2"] == r["input 2"], r["description"]

    def test_anya_sells_upmp_and_fort_like_pd2(self):
        misc = {r["code"]: r for r in data_tables.rows("misc")}
        for code, price in (("upmp", "200000"), ("fort", "15000")):
            r = misc[code]
            assert (r["AnyaMin"], r["AnyaMax"], r["cost"], r["spawnable"]) == ("1", "1", price, "1"), code

    def test_fortify_takes_one_map_of_any_quality(self):  # #1400
        rows = [r for r in self.rows if r["description"].startswith("fortify")]
        assert not [r for r in rows if r["op"] == "30"]
        assert [r["input 1"] for r in rows] == ['"t1me,qty=1"', '"t2me,qty=1"', '"t3me,qty=1"', '"t5me"']
