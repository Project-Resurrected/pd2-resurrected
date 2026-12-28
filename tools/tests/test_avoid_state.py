"""#3701: an avoided hit reads Dodge's state (plugin/core-rules/skill/avoid_state.cpp), because PD2's Dodge gives both chances."""
import unittest

import data_tables

STATE_BY_HIT_RESULT = {65: "dodge", 66: "avoid", 68: "evade"}  # D2R's hit handler has these row numbers in its code


class AvoidState(unittest.TestCase):
    def setUp(self):
        data_tables.need(self)

    def test_states_keep_the_row_numbers_the_hit_handler_uses(self):
        states = data_tables.rows("states")
        self.assertEqual({row: states[row]["state"] for row in STATE_BY_HIT_RESULT}, STATE_BY_HIT_RESULT)

    def test_only_dodge_gives_an_avoid_chance(self):
        shown = {row["skilldesc"] for row in data_tables.rows("skilldesc") if row["SkillPage"] not in ("", "0")}
        givers = {(row["skill"], row["passivestate"]) for row in data_tables.rows("skills")
                  if row["skilldesc"] in shown
                  and "passive_avoid" in [row[f"passivestat{i}"] for i in range(1, 15) if f"passivestat{i}" in row]}
        self.assertEqual(givers, {("Dodge", "dodge")})


if __name__ == "__main__":
    unittest.main()
