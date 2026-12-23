"""Which signature entries (d2r::sig, #1080) each part, rule and slot of a plugin can reach, read from the built objects.

Writes plugin/<plugin>/entry_uses.inc, the gate plugin/common/entry_uses.h applies before an install: a missing address turns
that install off by name instead of being called through null. An entry counts when code or a table reachable from the
registrar names it, in any file, or reads the d2r::api pointer bound from it.

  py -3 tools/entry_uses.py [--check] [--build plugin/build]   after plugin/build.ps1; the build's CTest runs --check
--check: exit 1 when a reachable entry is not in the table (an entry too many is harmless and drops out on the next write).
"""
import argparse
import re
import struct
import sys
from bisect import bisect_right
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PLUGINS = ("core-rules", "core-events", "core-ui")
ENTRY = re.compile(r"^\?(\w+)@sig@d2r@@3UEntry@sigscan@@A$")
API = "?api@d2r@@3UApi@1@A"
SKIP = re.compile(r"^\?((Shared|Pd2r)@sig@d2r@@|EntriesOk@pd2r@@)")  # the resolver's whole lists, and the gate that holds these tables
# The registrar a static initializer builds (the PD2R_* macros name them) -> the kind of install. By its own name: the compiler
# inlines the constructor in some files and calls it in others.
KINDS = {"pd2rRegistrar_": "rule", "pd2rItemRule_": "item", "pd2rSlot_": "slot", "pd2rRoute_": "route"}
REGISTRAR = re.compile(r"^\?\?__E(%s)" % "|".join(KINDS))
# What any other registrar names: the constructor when it is called, the list it appends to when it is inlined
UNNAMED = re.compile(r"Registrar@(\w+@)?pd2r@@|^\?(Rules|ItemRules)@pd2r@@|^\?(Slots|Routes)@skills@pd2r@@")


def read_object(path):
    """(sections, symbols) of a COFF object: section -> (data, [(offset, symbol index)], is code); symbol -> (name, section, value,
    external)."""
    d = path.read_bytes()
    machine, count = struct.unpack_from("<HH", d, 0)
    big = machine == 0 and count == 0xFFFF
    if big:  # /bigobj
        count, symbols_at, symbol_count = struct.unpack_from("<III", d, 44)
        header, step, fields = 56, 20, "<IiHBB"
    else:
        symbols_at, symbol_count = struct.unpack_from("<II", d, 8)
        header, step, fields = 20, 18, "<IhHBB"
    strings = symbols_at + symbol_count * step
    symbols, i = {}, 0
    while i < symbol_count:
        at = symbols_at + i * step
        name = d[at:at + 8]
        if name[:4] == b"\0\0\0\0":
            start = strings + struct.unpack_from("<I", name, 4)[0]
            name = d[start:d.index(b"\0", start)]
        value, section, _, storage, aux = struct.unpack_from(fields, d, at + 8)
        symbols[i] = (name.rstrip(b"\0").decode("latin1"), section, value, storage == 2)
        i += 1 + aux
    sections = {}
    for k in range(count):
        at = header + 40 * k
        if d[at:at + 8].startswith((b".debug", b".pdata", b".xdata", b".chks")):
            continue
        size, raw, relocs, _, n, _, flags = struct.unpack_from("<IIIIHHI", d, at + 16)
        if flags & 0x01000000 and n == 0xFFFF:  # the real count is in the first record
            n = struct.unpack_from("<I", d, relocs)[0] - 1
            relocs += 10
        sections[k + 1] = (d[raw:raw + size] if raw else b"",
                           [struct.unpack_from("<II", d, relocs + 10 * r) for r in range(n)], bool(flags & 0x20))
    return sections, symbols


def api_fields(header):
    """The entry behind each pointer of d2r.h's `struct Api`, in order: getSkillRecord is bound from GetSkillRecord."""
    body = re.search(r"struct Api \{(.*?)\n\};", header, re.S).group(1)
    return [n[0].upper() + n[1:] for n in re.findall(r"\w+Fn (\w+);", body)]


class Program:
    def __init__(self, objects, api):
        self.refs, self.data, self.name, self.defined = {}, {}, {}, {}
        for key, (sections, symbols) in objects.items():
            # A function has its own section (/Gy). A data section holds many objects: each symbol starts a part of it.
            starts = defaultdict(set)
            for name, section, value, _ in symbols.values():
                if section > 0 and not name.startswith(".") and section in sections and not sections[section][2]:
                    starts[section].add(value)
            for name, section, value, external in symbols.values():
                if section > 0 and not name.startswith("."):
                    node = (key, section, value if section in starts else 0)
                    self.name.setdefault(node, name)
                    if external:
                        self.defined.setdefault(name, node)
            for section, (data, relocs, _) in sections.items():
                begins = sorted(starts.get(section, set()) | {0})
                parts = {s: set() for s in begins}
                for at, index in relocs:
                    name, target, value, external = symbols[index]
                    out = parts[begins[bisect_right(begins, at) - 1]]
                    if name == API:
                        out.add(("entry", api[struct.unpack_from("<i", data, at)[0] // 8]))
                    elif m := ENTRY.match(name):
                        out.add(("entry", m[1]))
                    elif external or target <= 0:
                        if not SKIP.match(name):
                            out.add(name)
                    elif name.startswith("."):  # the section itself plus an offset: any part of it
                        out |= {(key, target, s) for s in sorted(starts.get(target, set()) | {0})}
                    else:
                        out.add((key, target, value if target in starts else 0))
                for start, out in parts.items():
                    self.refs[key, section, start] = out
                    self.data[key, section, start] = data[start:]

    def node(self, ref):
        return self.defined.get(ref) if isinstance(ref, str) else ref

    def reach(self, root):
        """The entries every section reachable from `root` names."""
        seen, todo, entries = set(), [root], set()
        while todo:
            node = todo.pop()
            if node is None or node in seen:
                continue
            seen.add(node)
            for ref in self.refs.get(node, ()):
                if ref[0] == "entry":
                    entries.add(ref[1])
                else:
                    todo.append(self.node(ref))
        return entries

    def uses(self):
        """{(kind, name): entries}. A name used twice (two slots of one rule) gets both sets."""
        out = defaultdict(set)
        for node, name in self.name.items():
            if name.startswith("?StatusCommand@"):
                out["command", "status"] |= self.reach(node)
            if not name.startswith("??__E"):
                continue
            names = [r if isinstance(r, str) else self.name.get(r, "") for r in self.refs[node] if r[0] != "entry"]
            if m := REGISTRAR.match(name):
                kind = KINDS[m[1]]
            elif any("??0PartReg@parts@@" in n for n in names):
                kind = "part"
            elif any(UNNAMED.search(n) for n in names):
                raise ValueError(f"{name}: a registrar not named by a PD2R_* macro")
            else:
                continue
            texts = [self.data[self.node(n)].split(b"\0")[0].decode() for n in names if n.startswith("??_C@")]
            if kind == "route":  # a route has no name: the router installs them all
                kind, texts = "rule", ["InstallRouter"]
            if len(texts) != 1:
                raise ValueError(f"{name}: expected one name, found {texts}")
            out[kind, texts[0]] |= self.reach(node)
        return {k: v for k, v in out.items() if v}


ROW = re.compile(r'^PD2R_USES\("(\w+)", "([^"]*)", ([^)]*)\)$', re.M)


def render(uses):
    rows = (f'PD2R_USES("{kind}", "{name}", {", ".join("&sig::" + e for e in sorted(entries))})'
            for (kind, name), entries in sorted(uses.items()))
    return "// Generated by tools/entry_uses.py from the built objects; do not edit.\n" + "\n".join(rows) + "\n"


def parse(text):
    return {(m[1], m[2]): set(re.findall(r"&sig::(\w+)", m[3])) for m in ROW.finditer(text)}


def missing(uses, table):
    """What the build reaches and the table lacks."""
    return {k: sorted(v - table.get(k, set())) for k, v in uses.items() if v - table.get(k, set())}


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--build", type=Path, default=ROOT / "plugin" / "build")
    ap.add_argument("--api", type=Path, required=True, help="the pinned toolkit's shared/plugin-common/src/d2r.h")
    ap.add_argument("--check", action="store_true")
    args = ap.parse_args()
    api = api_fields(args.api.read_text(encoding="utf-8"))
    bad = 0
    for plugin in PLUGINS:
        folder = args.build / f"plugin_{plugin.replace('-', '_')}.dir" / "Release"
        paths = sorted(folder.rglob("*.obj"))
        if not paths:
            sys.exit(f"no objects in {folder}: run plugin/build.ps1 first")
        uses = Program({str(p.relative_to(folder)): read_object(p) for p in paths}, api).uses()
        table = ROOT / "plugin" / plugin / "entry_uses.inc"
        if args.check:
            lacks = missing(uses, parse(table.read_text(encoding="utf-8")))
            for (kind, name), entries in sorted(lacks.items()):
                print(f"{plugin}: {kind} {name} reaches {', '.join(entries)}: not in {table.name}")
            bad += len(lacks)
        else:
            table.write_text(render(uses), encoding="utf-8", newline="\n")
        print(f"{plugin}: {len(uses)} installs, {len(set().union(*uses.values()))} entries")
    if bad:
        print("run `py -3 tools/entry_uses.py --api <toolkit>/shared/plugin-common/src/d2r.h`, commit the tables and build again")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
