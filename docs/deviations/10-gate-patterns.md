# Deviation list: Gate patterns

Part of the [deviation list](README.md) index.
<!-- split by docs/deviations/_split.py (#2870) -->

## Gate patterns

The rows sit in one file per table, `10-gate-<table>.md`; a pattern for every table (`*.`) goes in `10-gate-any-table.md`.
A table without a file gets one: copy the head of another. A deviation that covers several tables has a row in each file.
Keep a line under 2,000 bytes: go on in a further row with the same name.

`tools/pd2_diff.py` reads the **Status** of every row in files 01 to 09, and in the table files the **Gate** patterns each row covers: each
backticked `table.row.column` pattern (fnmatch, any case; `*` also spans dots) covers the table-diff gate's deviations
it matches. **Deviation** must name a row of files 01 to 09, word for word; the gate fails otherwise. The gate compares the excel
tables only; rows without a pattern (strings, engine rules, features) are checked by hand or by the game check. A work
item that merges a table removes or narrows its row there and in files 01 to 09; the gate fails while a whole-table pattern
(`table.*`) still covers a merged table.

The gate's report counts two things. **Entries** are the rows of files 01 to 09, by status: "not yet" entries are the work still to
do. **Table cells** are every cell difference those rows cover. One row can cover a whole table (the sounds table alone
is thousands of cells), so the cell count shows breadth, not work left.
