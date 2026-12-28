"""Focused checks for the hosted parity coverage gate."""
import contextlib
import io
import sys
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import hosted_parity as gate  # noqa: E402

Result = gate.pd2_diff.D.Result
BASELINE = '{\n  "armor": 2,\n  "skills": 0\n}\n'


class HostedParity(unittest.TestCase):
    def test_table_order_does_not_matter(self):
        self.assertTrue(gate.coverage_matches([Result("skills"), Result("armor", covered=2)], BASELINE))

    def test_equal_total_cannot_hide_changes(self):
        with contextlib.redirect_stderr(io.StringIO()) as errors:
            self.assertFalse(gate.coverage_matches([Result("armor", covered=1), Result("skills", covered=1)], BASELINE))
        self.assertIn("armor: expected 2 covered cells, got 1", errors.getvalue())
        self.assertIn("skills: expected 0 covered cells, got 1", errors.getvalue())

    def test_exact_inventory_including_zero_and_duplicates(self):
        armor = Result("armor", covered=2)
        skills = Result("skills")
        with contextlib.redirect_stderr(io.StringIO()):
            for rows in ([armor], [armor, Result("other")], [armor, skills, Result("extra")], [armor, skills, skills]):
                self.assertFalse(gate.coverage_matches(rows, BASELINE))

    def test_invalid_baselines_fail(self):
        with contextlib.redirect_stderr(io.StringIO()):
            for bad in ('false', '0.0', '0,\n  "skills": 0'):
                self.assertFalse(gate.coverage_matches([Result("armor", covered=2), Result("skills")],
                                                       BASELINE.replace("0", bad)))

    def test_uncovered_deviation_still_fails(self):
        report = gate.pd2_diff.D.Report([Result("armor", [("armor.row.col", "old", "new")], covered=2),
                                        Result("skills")])
        with patch.object(gate, "reference_gate", return_value=report), patch.object(gate, "BASELINE") as baseline, \
                contextlib.redirect_stdout(io.StringIO()):
            baseline.read_text.return_value = BASELINE
            self.assertEqual(gate.main(), 1)