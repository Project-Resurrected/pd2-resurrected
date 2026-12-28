"""Compare offline parity coverage with the reviewed per-table counts in hosted_parity.json."""
import json
import sys
from pathlib import Path

import pd2_diff
from pd2_diff_reference import reference_gate

BASELINE = Path(__file__).with_suffix(".json")


def coverage_matches(results, baseline):
    expected = json.loads(baseline)
    if (not isinstance(expected, dict) or not expected
            or any(type(count) is not int or count < 0 for count in expected.values())
            or baseline != json.dumps(expected, indent=2, sort_keys=True) + "\n"):
        print("::error::Expected sorted hosted_parity.json with one nonnegative integer per table.",
              file=sys.stderr)
        return False

    actual = {result.table: result.covered for result in results}
    if len(actual) != len(results):
        print("::error::Duplicate table in parity results.", file=sys.stderr)
        return False
    for table in sorted(expected.keys() | actual.keys()):
        if expected.get(table) != actual.get(table):
            print(f"::error::{table}: expected {expected.get(table, 'missing')} covered cells, "
                  f"got {actual.get(table, 'missing')}.", file=sys.stderr)
    return actual == expected


def main():
    root = pd2_diff.ROOT
    report = reference_gate(root, "alpha")
    print(pd2_diff.D.report(report, "alpha", pd2_diff.D.commit_of(root), "PD2"))
    matches = coverage_matches(report.results, BASELINE.read_text(encoding="utf-8"))
    return 0 if report.ok and matches else 1


if __name__ == "__main__":
    sys.exit(main())