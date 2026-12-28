"""The hosted gate checks table identity and unexplained differences independently of counts."""
import contextlib
import io
import sys
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import hosted_parity as gate  # noqa: E402

Result = gate.pd2_diff.D.Result


class HostedParity(unittest.TestCase):
    def run_gate(self, rows):
        with (patch.object(gate, "reference_gate", return_value=gate.pd2_diff.D.Report(rows)) as compare,
              patch.object(gate.reference_data, "manifest", return_value={"pd2_tables": ["armor", "skills"]}),
              contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO())):
            status = gate.main()
            compare.assert_called_once_with(gate.pd2_diff.ROOT, "alpha")
            return status

    def test_independent_changes_to_same_table_can_combine(self):
        for count in (0, 2, 3, 5):
            with self.subTest(covered=count):
                self.assertEqual(self.run_gate([Result("skills", covered=count), Result("armor")]), 0)

    def test_missing_extra_substituted_and_duplicate_tables_fail(self):
        armor, skills, extra = Result("armor"), Result("skills"), Result("extra")
        for rows in ([], [armor], [armor, skills, extra], [armor, extra], [armor, skills, skills], [armor, armor]):
            with self.subTest(tables=[row.table for row in rows]):
                self.assertEqual(self.run_gate(rows), 1)

    def test_uncovered_deviation_still_fails(self):
        skills = Result("skills", [("skills.Fire Bolt.mana", "2", "3")], covered=5)
        self.assertEqual(self.run_gate([Result("armor"), skills]), 1)