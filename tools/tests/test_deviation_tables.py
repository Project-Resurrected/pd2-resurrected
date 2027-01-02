"""docs/deviations/ (#2870): table shape (no hand-kept row counts, they collided across PRs), and the README's row rules."""
import fnmatch
import re
import unittest
from collections import Counter
from pathlib import Path

DOC = Path(__file__).resolve().parents[2] / "docs" / "deviations"
STATUSES = ("cut", "not yet", "approximated")
ISSUE = re.compile(r"/issues/\d+\)")
PATTERN = re.compile(r"[a-z0-9*]+\..+", re.I)  # table.key[.column]


def list_text() -> str:
    """The folder's sections but README.md joined in file-name order, as the gate reads them (toolkit diff.list_text)."""
    return "\n".join(f.read_text(encoding="utf-8") for f in sorted(DOC.glob("*.md")) if f.name != "README.md")


def bad_rows(text: str) -> list[str]:
    """Table rows whose cell count differs from their table's header row."""
    bad, width = [], None
    for line in text.splitlines():
        if not line.startswith("|"):
            width = None
            continue
        cells = len(line.strip().strip("|").replace("\\|", "").split("|"))
        if width is None:
            width = cells
        elif cells != width:
            bad.append(line)
    return bad


def rows(text: str) -> list[list[str]]:
    """Every table row's cells, headers and separator lines left out."""
    out = []
    for line in text.splitlines():
        if line.startswith("|") and not line.startswith(("| Deviation", "|-")):
            out.append([c.strip() for c in re.split(r"(?<!\\)\|", line.strip())[1:-1]])
    return out


def entries() -> list[tuple[str, list[str]]]:
    """(file name, cells) of every deviation row (the tables with a Status column)."""
    return [(f.name, r) for f in sorted(DOC.glob("0*.md")) for r in rows(f.read_text(encoding="utf-8"))
            if len(r) == 4 and r[1] in STATUSES]


def gate_rows() -> list[tuple[str, list[str]]]:
    """(table, cells) of every gate row: one file per table, 10-gate-<table>.md."""
    return [(f.stem.removeprefix("10-gate-"), r) for f in sorted(DOC.glob("10-gate-*.md")) for r in rows(f.read_text(encoding="utf-8"))]


def status_of(file: str) -> str | None:
    return next((s for s in STATUSES if f"-{s.replace(' ', '-')}" in file), None)


class DeviationTables(unittest.TestCase):
    def test_parser(self):
        self.assertEqual(bad_rows("| a | b |\n|---|---|\n| 1 | 2 |\n| 3 |\n"), ["| 3 |"])

    def test_rows_match_header(self):
        self.assertEqual(bad_rows(list_text()), [])

    def test_every_row_has_a_status_matching_its_file(self):
        for f in sorted(DOC.glob("0*.md")):
            want = status_of(f.name)
            if want:
                self.assertEqual([r[0] for r in rows(f.read_text(encoding="utf-8")) if r[1] != want], [], f.name)

    def test_names_are_unique(self):
        names = Counter(r[0] for _, r in entries())
        self.assertEqual([n for n, c in names.items() if c > 1], [])

    def test_not_yet_rows_link_an_issue(self):
        # offline: that the issue is still open is the README's rule, not checked here
        bad = [r[0] for _, r in entries() if r[1] == "not yet" and not ISSUE.search(r[3])]
        self.assertEqual(bad, [])

    def test_gate_rows_name_one_entry_and_a_cell_pattern(self):
        names = Counter(r[0] for _, r in entries())
        pairs = Counter()
        for table, g in gate_rows():
            pats = re.findall(r"`([^`]+)`", g[1])
            self.assertTrue(pats, g[0])
            self.assertEqual([p for p in pats if not PATTERN.match(p)], [], g[0])
            # #3590: a table's patterns sit in its own file; one that starts with a wildcard sits in any-table
            self.assertEqual([p for p in pats if p.split(".")[0].lower() != ("*" if table == "any-table" else table)], [], table)
            pairs.update((g[0], p.lower()) for p in pats)
        gates = {name for name, _ in pairs}
        self.assertGreater(len(gates), 100)
        self.assertEqual([n for n in gates if names[n] != 1], [])
        self.assertEqual([p for p, c in pairs.items() if c > 1], [])

    def test_automap_patterns_name_cells_not_level_types(self):
        # #2341: the automap patterns name PD2's differing cells, so an edit to any other automap.txt cell trips the gate
        pats = [p.lower() for p in re.findall(r"`(automap\.[^`]+)`", list_text())]
        def covered(k):
            return any(fnmatch.fnmatchcase(k, p) for p in pats)
        for key in ("automap.36#5.*", "automap.1 catacombs#95.*", "automap.2 sewer#43.cel1"):  # PD2's, kept
            self.assertTrue(covered(key), key)
        for key in ("automap.1 town.cel1", "automap.1 barracks#3.style", "automap.1 catacombs#2.cel1",
                    "automap.36.cel1", "automap.4 town#5.cel1", "automap.5 baal#10.tilename"):
            self.assertFalse(covered(key), key)

    def test_map_affix_patterns_leave_restored_rows_to_the_gate(self):
        # #4138: PD2's map affixes are back (#2374), so only the six prefixes that still differ have a pattern
        pats = [p.lower() for p in re.findall(r"`(magic(?:prefix|suffix)\.[^`]+)`", list_text())]
        def covered(k):
            return any(fnmatch.fnmatchcase(k, p) for p in pats)
        for key in ("magicprefix.magic.mod2code", "magicprefix.ascended.mod1code"):  # Cartographer's, kept
            self.assertTrue(covered(key), key)
        for key in ("magicprefix.shivering#5.mod1max", "magicprefix.champion's#6.mod1max",
                    "magicsuffix.of sturdiness.mod1max", "magicsuffix.of the smith#6.mod1max"):
            self.assertFalse(covered(key), key)


if __name__ == "__main__":
    unittest.main()
