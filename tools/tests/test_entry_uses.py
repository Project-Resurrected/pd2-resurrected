"""tools/entry_uses.py on a hand-made object: the walk from a registrar to every entry, and the table round trip."""
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import entry_uses as eu  # noqa: E402


def coff(sections, symbols):
    """A COFF object: sections [(name, flags, data, [(offset, symbol)])], symbols [(name, value, section, storage)]."""
    header, body, at = b"", b"", 20 + 40 * len(sections)
    for name, flags, data, relocs in sections:
        raw = at + len(body)
        body += data
        header += struct.pack("<8sIIIIIIHHI", name, 0, 0, len(data), raw, at + len(body), 0, len(relocs), 0, flags)
        body += b"".join(struct.pack("<IIH", offset, symbol, 4) for offset, symbol in relocs)
    strings, table = b"", b""
    for name, value, section, storage in symbols:
        table += struct.pack("<IIIhHBB", 0, 4 + len(strings), value, section, 0, storage, 0)
        strings += name.encode() + b"\0"
    head = struct.pack("<HHIIIHH", 0x8664, len(sections), 0, at + len(body), len(symbols), 0, 0)
    return head + header + body + table + struct.pack("<I", 4 + len(strings)) + strings


CODE, DATA = 0x60000020, 0x40000040


def build(registrar, constructor):
    return coff(
        [(b".text", CODE, bytes(16), [(0, 2), (4, 3), (8, 4)]),  # the registrar: PartReg's constructor, its word, the install
         (b".text", CODE, bytes(4) + struct.pack("<i", 8) + bytes(8), [(0, 5), (4, 6), (8, 8)]),  # the install function
         (b".rdata", DATA, b"altar\0\0\0", []),
         (b".rdata", DATA, bytes(16), [(0, 5), (8, 7)])],  # two arrays in one section: only the second is reached
        [(registrar, 0, 1, 3), (".rdata", 0, 4, 3), (constructor, 0, 0, 2), ("??_C@_05altar@", 0, 3, 2),
         ("?Install@@YAXXZ", 0, 2, 3), ("?UnitStat@sig@d2r@@3UEntry@sigscan@@A", 0, 0, 2), (eu.API, 0, 0, 2),
         ("?FindUnit@sig@d2r@@3UEntry@sigscan@@A", 0, 0, 2), ("Second", 8, 4, 3), ("First", 0, 4, 3)])


OBJECT = build("??__Eg_part@@YAXXZ", "??0PartReg@parts@@QEAA@X")


class EntryUses(unittest.TestCase):
    def uses(self, built=OBJECT):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "a.obj"
            path.write_bytes(built)
            api = eu.api_fields("struct Api {\n\tAFn getSkillRecord;\n\tBFn evalSkillCalc;\n};")
            return eu.Program({"a.obj": eu.read_object(path)}, api).uses()

    def test_a_part_reaches_its_calls_its_api_pointers_and_its_tables(self):
        self.assertEqual(self.uses(), {("part", "altar"): {"UnitStat", "EvalSkillCalc", "FindUnit"}})

    def test_a_rule_counts_whether_or_not_its_constructor_was_inlined(self):
        for constructor in ("??0RuleRegistrar@pd2r@@QEAA@X", "?RuleList@pd2r@@3PEAURuleEntry@1@EA"):
            with self.subTest(constructor):
                built = build("??__Epd2rRegistrar_InstallAltar@@YAXXZ", constructor)
                self.assertEqual(list(self.uses(built)), [("rule", "altar")])

    def test_an_unknown_registrar_is_an_error(self):
        for names in ("??0RuleRegistrar@pd2r@@QEAA@X", "??0SlotRegistrar@skills@pd2r@@QEAA@X", "?Rules@pd2r@@YAX",
                      "?rules@?1??Rules@pd2r@@YAAEAV?$vector@URuleEntry@pd2r@@V?$allocator@URuleEntry@pd2r@@@std@@@std@@XZ@4V34@A"):
            with self.subTest(names), self.assertRaisesRegex(ValueError, "not named by a PD2R_"):
                self.uses(build("??__Eother@@YAXXZ", names))

    def test_the_check_names_what_the_table_lacks(self):
        uses = self.uses()
        self.assertEqual(eu.parse(eu.render(uses)), uses)
        self.assertEqual(eu.missing(uses, eu.parse(eu.render(uses))), {})
        table = {("part", "altar"): {"UnitStat", "FindUnit", "Stale"}}
        self.assertEqual(eu.missing(uses, table), {("part", "altar"): ["EvalSkillCalc"]})


if __name__ == "__main__":
    unittest.main()
