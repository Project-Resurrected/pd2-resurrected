"""Run the full offline parity comparison and verify its baseline coverage."""
import sys

import pd2_diff
from pd2_diff_reference import reference_gate


def main():
    root = pd2_diff.ROOT
    report = reference_gate(root, "alpha")
    print(pd2_diff.D.report(report, "alpha", pd2_diff.D.commit_of(root), "PD2"))
    tables = len(report.results)
    covered = sum(result.covered for result in report.results)
    if (tables, covered) != (93, 15275):
        print(f"::error::Expected 93 parity tables and 15275 covered cells, got {tables} and {covered}.",
              file=sys.stderr)
        return 1
    return 0 if report.ok else 1


if __name__ == "__main__":
    sys.exit(main())
