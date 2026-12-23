# Deviation list

Every deviation from the PD2 baseline, and why (see [GLOSSARY.md](../../GLOSSARY.md)). D2R-only content is not a
deviation. The [Warlock feature log](../features/warlock.md#changes-from-d2rs-warlock) tracks the D2R class against
its own baseline, including the [omitted synergy proposal](../features/warlock.md#proposals-omitted-from-the-promotion).
Differences in shared PD2 rules, such as the Warlock rolls on Hellfire Torch and Spirit Ward, still belong here.
PD2's own bugs that we fixed are listed in [pd2-origin-bugs.md](../pd2/origin-bugs.md).

Each row has a status:

- **cut**: left out on purpose, including a PD2 behaviour or value the owner chose not to follow (a deliberate keep). A row
  that is mostly ported stays approximated even if part of it was the owner's call.
- **not yet**: still to build; **Work item** links the open issue that builds or decides it.
- **approximated**: in the port, but it works or looks different from PD2.

Rules (`tools/tests/test_deviation_tables.py` checks all but the last two):

- A row sits in the file its status names.
- A deviation's name is unique across the files; the [gate patterns](10-gate-patterns.md#gate-patterns) name it word for word.
- A **not yet** row's Work item has an issue link. Closing that issue means updating or deleting the row in the same PR.
- A Gate row names one entry and lists at least one `table.key.column` pattern of its file's table (`10-gate-<table>.md`). Drop a
  pattern that matches no cell.
- One deviation, one row: merge rows that describe the same difference. PD2 bugs we fixed go to
  [origin-bugs](../pd2/origin-bugs.md), not here.

Contents: [Features and data](01-features-cut.md#features-and-data), [Engine rules](05-engine-cut.md#engine-rules), [Data rows](09-data-rows.md#data-rows),
[Gate patterns](10-gate-patterns.md#gate-patterns) (for `tools/pd2_diff.py`).

<!-- split by docs/deviations/_split.py (#2870) -->
## Sections

- [Features and data, cut](01-features-cut.md)
- [Features and data, not yet](02-features-not-yet.md)
- [Features and data, approximated, part 1 of 2](03-features-approximated-1.md)
- [Features and data, approximated, part 2 of 2](04-features-approximated-2.md)
- [Engine rules, cut](05-engine-cut.md)
- [Engine rules, not yet](06-engine-not-yet.md)
- [Engine rules, approximated, part 1 of 2](07-engine-approximated-1.md)
- [Engine rules, approximated, part 2 of 2](08-engine-approximated-2.md)
- [Data rows](09-data-rows.md)
- [Gate patterns](10-gate-patterns.md): the rules; the rows are in `10-gate-<table>.md`
