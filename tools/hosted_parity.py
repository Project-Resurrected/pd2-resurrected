"""Require a complete offline comparison with no unexplained PD2 differences."""
import sys

import pd2_diff
import reference_data
from pd2_diff_reference import reference_gate


def main():
    root = pd2_diff.ROOT
    report = reference_gate(root, "alpha")
    print(pd2_diff.D.report(report, "alpha", pd2_diff.D.commit_of(root), "PD2"))

    # The fixture covers the pinned inventory. Check that the scope actually ran each table once.
    expected = reference_data.manifest(root)["pd2_tables"]
    actual = sorted(result.table for result in report.results)
    if actual != expected:
        print("::error::Parity results must include every pinned PD2 table exactly once.", file=sys.stderr)
        return 1
    return 0 if report.ok else 1


if __name__ == "__main__":
    sys.exit(main())