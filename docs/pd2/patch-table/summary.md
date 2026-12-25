# PD2's patch table against our ports: Summary

Part of the [PD2's patch table against our ports](README.md) index.
<!-- split by docs/features/core-rules/_split.py (#2867) -->

## Summary

The status counts are not kept here: every PR that changes a row would conflict on them. The parsed range holds 1115 records, plus 1375 records of the same array outside the parsed range and the 65 records of the no-PlugY array ([Records outside the parsed range](records-outside-range-1.md#records-outside-the-parsed-range)). To count a status, count the rows in the tables below whose status column holds it (for example `grep -c "| missing |"`, adjusting for the table's column), and the records and units by summing the rows' record and unit cells.

By module: D2Game 615 records, D2Client 410, D2Common 86, D2Lang 3, D2Win 1. A few features account for most of the records:
- PD2's client sound engine: 261 D2Client records. It is a deviation: D2R's sound tables are kept.
- The character save and trade buffer raises (`0x2000` to `0x20000`, for PD2's bigger stash): about 150 D2Game records. Not needed: D2R saves its own stash.
- The 1.13c object class limit (`0x23d`): a deviation, under the row for PD2's blank `<reserved>` objects rows 573-583.

The installer writes (section [Installer table writes](installer-table-writes.md#installer-table-writes)) number 257:
- 130 are ported, named by our code or, for 23 skill entries, by function number ([#1849](https://github.com/synpoox/pd2-resurrected/issues/1849) triage);
- 37 are named only by a doc, whose verdict stands;
- 1 is a deviation (srvdo 44, [#1869](https://github.com/synpoox/pd2-resurrected/issues/1869)); [#1869](https://github.com/synpoox/pd2-resurrected/issues/1869) (think), [#1870](https://github.com/synpoox/pd2-resurrected/issues/1870), [#1871](https://github.com/synpoox/pd2-resurrected/issues/1871), [#1872](https://github.com/synpoox/pd2-resurrected/issues/1872) and [#1873](https://github.com/synpoox/pd2-resurrected/issues/1873) are ported and counted above;
- 89 were decoded by [#1849](https://github.com/synpoox/pd2-resurrected/issues/1849): 8 missing ([#2001](https://github.com/synpoox/pd2-resurrected/issues/2001)-[#2006](https://github.com/synpoox/pd2-resurrected/issues/2006)), 12 deviations, 43 not needed, 6 ported (three of them found by [#3611](https://github.com/Project-Resurrected/pd2-resurrected/issues/3611)) and 20 still unclear.

