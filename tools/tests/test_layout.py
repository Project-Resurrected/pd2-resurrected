"""Layout ratchet (#2863, plan W3): repository rules that fail only on new drift.

layout_baseline.json beside this file records today's violations. A new one fails; a fixed one fails until it is
dropped from the baseline. `py -3 tools/tests/test_layout.py --prune` drops fixed entries only; a new entry is added
to the JSON by hand, so the diff shows it on its own. Fixed D2R addresses have no baseline: none is allowed (#1080).
Rules: docs/research/architecture/assessment-2026-12/plan.md section 2 (3, 4, 6, 7, 10, 11, 13).
"""
import hashlib
import json
import posixpath
import re
import sys
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import pd2_table  # noqa: E402

sys.path.insert(0, str(pd2_table.toolkit(ROOT) / "tools"))
from layout_ratchet import compare, markdown_links  # noqa: E402
import layout_ratchet  # noqa: E402


BASELINE = Path(__file__).with_name("layout_baseline.json")
MD_MAX_BYTES = 60_000  # Git blob bytes: one read stays under roughly 15k tokens
MD_MAX_LINE = 2_000
SIZE_EXEMPT = {"CHANGELOG.md"}
ROOT_FOLDERS = ("tools", "plugin", "docs", "merge", "tests", "companions", "release", "art", ".github", "files")
# A path in another repo is tied to it: the repo just before it ("toolkit `x`", "the toolkit's own finder (x"), the next
# item of a list that starts so ("d2r-tools: `x` and `y`"), or a repo#issue after it before the next path ("x (harness#4)").
REPOS = r"d2rAI-toolkit|\btoolkit|\bMXL2012-D2R|\bMXL\w*|d2r-tools|d2r-test-harness"
PLACEHOLDER = re.compile(r"[A-Z][A-Z_]*")  # tools/NAME, tests/curse/AI: words, not paths
ALLOWED_MISSING = ("plugin/build", "tests/game/fixtures")  # build output and fixtures made at test time
SKIP_SOURCES = ("files/", "docs/research/", "docs/release-notes/", "release/notes/", "tools/tests/", "plugin/tests/")
TEXT = (".md", ".py", ".ps1", ".yml", ".toml", ".cpp", ".h")
DLL = r"(?:aa-)?(?:core-rules|core-events|core-ui|settings-host)(?:\.dll)?"
OWNER = re.compile(rf"\s*(?://|/\*|--)\s*{DLL}(?:\s*(?:,|and)\s*{DLL})*\s*:")  # "// core-ui: ..." or "// core-rules, core-ui: ..."
SCRIPT = r"[^/`\s]+\.(?:py|ps1)"
# The target roots plugin/CMakeLists.txt globs (#2866); settings-host keeps its hand list, so rule 6 skips it.
TARGET_ROOTS = ("plugin/core-rules", "plugin/core-events", "plugin/core-ui")
# Engine<Fn>(argument) whose argument is not spelled sig::<Name>, and its name if bare; Fn may hold one level of nested <>.
FIXED_CALL = re.compile(r"\bEngine<(?:[^<>;]|<[^<>;]*>)*>\((?!\s*(?:\w+::)*sig::)(?:\s*(\w+)\b(?!::))?")
# A bare name the file shows to be found by signature: declared as a sigscan::Entry, its .state read (only an entry has
# one), or its address taken for an entry list or a scan's result.
SIGNATURE_NAME = re.compile(r"\bsigscan::Entry\s*&?\s*(\w+)\s*[{=),]|(?<![\w:.>])(\w+)\.state\b|&(\w+)\b(?!::)")

# Buff HUD's loader bridge slots are no lookup: the slot is decoded from the live thunk, these only bound how far it may move.
BRIDGE_SLOTS = ("GetUnitStatBridgeSlotRva", "PostStatListBridgeSlotRva")


def tracked():
    return layout_ratchet.tracked(ROOT)


def read(f):
    return layout_ratchet.read_blob(ROOT, f)


def oversized_markdown(files, read):
    return layout_ratchet.oversized_markdown(
        files, read, max_bytes=MD_MAX_BYTES, skip_prefixes=("files/",), exempt=SIZE_EXEMPT,
    )


def long_markdown_lines(files, read):
    return layout_ratchet.long_markdown_lines(
        files, read, max_line=MD_MAX_LINE, skip_prefixes=("files/",), exempt=SIZE_EXEMPT,
    )


def dangling_paths(files, read):
    return layout_ratchet.dangling_paths(
        files, read, root_folders=ROOT_FOLDERS, foreign_repos=REPOS, allowed_missing=ALLOWED_MISSING,
        skip_sources=SKIP_SOURCES, skip_files=("CHANGELOG.md", "plugin/CMakeLists.txt"), text_exts=TEXT,
        relative_prefixes=("plugin/",), placeholder=PLACEHOLDER,
    )


def unindexed_docs(files, read):
    return layout_ratchet.unindexed_docs(
        files, read, index_path="docs/README.md", docs_dir="docs/",
        # docs/deviations/10-gate-<table>.md: the name is the index (10-gate-patterns.md, #3590)
        skip_prefixes=("docs/research/", "docs/release-notes/", "docs/adr/", "docs/deviations/10-gate-"),
    )


def common_without_owner(files, read):
    """Rule 7 (D5): every plugin/common file's first comment line starts with the DLL or DLLs that use it."""
    out = []
    for f in files:
        if f.startswith("plugin/common/"):
            first = next((s for s in read(f).decode("utf-8", "replace").split("\n")
                          if s.lstrip().startswith(("//", "/*", "--"))), "")
            if not OWNER.match(first):
                out.append(f)
    return out


def target_root_sources(files, read):
    """Rule 6: a globbed plugin target root takes no new source; new code goes in plugin/<target>/<feature>/."""
    return sorted(f for f in files if f.endswith((".cpp", ".h")) and posixpath.dirname(f) in TARGET_ROOTS)


RULES = {r.__name__: r for r in (oversized_markdown, long_markdown_lines, dangling_paths, unindexed_docs,
                                 common_without_owner, target_root_sources)}


def fixed_addresses(files, read):
    """Every use of a fixed D2R address in plugin/, as "file: text" (#1080): addresses are signature entries."""
    rows = read("plugin/common/loader140_cache.inc").decode("utf-8")
    shared = "|".join(re.findall(r"^R\((\w+),", rows, re.M)) + "|ItemSpellTable|NpcMenus|NpcMenuCount"  # these three have no row
    use = re.compile(rf"\brva::(?:{shared})\b"  # the toolkit's fixed value beside the entry of the same name
                     rf"|(?:Base \+|InstallInlineHook\(|PatchWrite\w+\(|\.rva =)\s*(?:0x[0-9a-fA-F]+|(?:{shared})\b(?!\.))"
                     r"|\buint(?:64|ptr)_t\s+(\w+)\s*=\s*0x(?!\w*0000\b)[0-9a-fA-F]{5,8}\b")
    out = []
    for f in files:
        if f.startswith("plugin/") and not f.startswith(("plugin/tests/", "plugin/buffhud/tests/")) and f.endswith((".cpp", ".h", ".hpp", ".inc", ".inl")):
            text = re.sub(r"//[^\n]*", "", read(f).decode("utf-8", "replace"))
            signatures = {name for names in SIGNATURE_NAME.findall(text) for name in names if name}
            out += [f"{f}: {m[0]}" for m in FIXED_CALL.finditer(text) if m[1] not in signatures]
            out += [f"{f}: {m[0]}" for m in use.finditer(text) if m[1] not in BRIDGE_SLOTS]
    return out


def scan():
    return layout_ratchet.scan(ROOT, RULES)


def index_problems(scripts, index, tests):
    """Rules 10 and 11 over tools/README.md: (unlisted, listed but gone, .py with no test and no reason)."""
    lines = {m.group(1): m.group(0) for m in re.finditer(rf"^- `({SCRIPT})`.*$", index, re.M)}
    untested = [s for s in scripts if s.endswith(".py") and not re.search(rf"\b{re.escape(s[:-3])}\b", tests)
                and not re.search(r"No test:\s*\w", lines.get(s, ""))]
    return sorted(set(scripts) - set(lines)), sorted(set(lines) - set(scripts)), untested


class LayoutRatchet(unittest.TestCase):
    def test_tree_matches_baseline(self):
        new, fixed = compare(scan(), json.loads(BASELINE.read_text(encoding="utf-8")))
        self.assertEqual(new, {}, "new layout violations: fix them (rules in this file's docstring)")
        self.assertEqual(fixed, {}, "fixed entries: drop them with `py -3 tools/tests/test_layout.py --prune`")

    def test_no_fixed_addresses(self):
        self.assertEqual(fixed_addresses(tracked(), read), [], "a fixed D2R address: resolve it by signature. Use d2r::sig::<Name> "
                         "(the toolkit's, or a new row in plugin/common/pd2r_signatures.inc) or a sigscan::Entry of the same file")

    def test_planted_fixed_addresses(self):
        fake = {
            "plugin/core-ui/a.cpp": b"d2r::Engine<int (*)(Unit*) noexcept>(d2r::rva::UnitDead)(unit);\n"
                                    b"Engine<Fn>(\n\t\tSpawnNear)(game); Engine<Fn<int>>(0x1000)();\n"
                                    b"Engine<void (*)()>(d2r::sig::AiIdle)(); Engine<Fn>(\n\t\tsig::GameKey)(1);\n",
            "plugin/common/b.h": b"Engine<Fn>(sig::GameKey)(1);\n",
            "plugin/core-ui/binds/e.inl": b"Engine<Fn>(d2r::rva::UnitStat)(u); Engine<Fn>(d2r::sig::UnitStat)(u);\n",
            # the plugin's own entries, and shared ones by bare name; Fixed is neither
            "plugin/core-rules/f.cpp": b"sigscan::Entry Own {\"Own\"};\nconstexpr uint64_t Fixed = 0x1000;\n"
                                       b"using namespace d2r::sig;\nif (UnitRoom.state != ok) return;\n"
                                       b"for (auto* e : {&FreeList, &d2r::sig::UnitDead}) {}\n"
                                       b"Engine<Fn>(Own)(); Engine<Fn>(\n\tOwn.rva)(); Engine<Fn>(UnitRoom)(); Engine<Fn>(FreeList)();\n"
                                       b"Engine<Fn>(Fixed)(); Engine<Fn>(UnitDead)();\n",
            "plugin/tests/c.cpp": b"Engine<Fn>(0x1000);\n",
            "docs/d.md": b"Engine<Fn>(0x1000)\n",
            "plugin/common/loader140_cache.inc": b"// rows\nR(UnitDead, 0x1000, \"48\")\nR(QueueHit, 0x2000, \"48\")\n",
            "plugin/core-events/g.cpp": b"constexpr uint64_t SpawnCore = 0x493cc0;\nconst uint64_t step = 0x10000;\n"
                                        b"InstallInlineHook(QueueHit, Bytes); InstallInlineHook(d2r::sig::QueueHit.rva, Bytes);\n"
                                        b"PatchWriteU64(d2r::rva::QueueHit + 8, a); auto* p = d2r::imageBase + QueueHit;\n"
                                        b"p = d2r::imageBase + slot; // d2r::rva::QueueHit\n",
        }
        found = Counter(line.split("/")[1] for line in fixed_addresses(list(fake), fake.__getitem__))
        self.assertEqual(found, {"core-ui": 5, "core-rules": 2, "core-events": 4})

    def test_planted_violations_fail(self):
        long = {k: k.encode() * (MD_MAX_LINE // len(k) + 1) for k in ("gate", "after", "other", "kept", "added", "gone")}
        h = lambda f, k: f"{f}: {hashlib.sha1(long[k]).hexdigest()[:12]}"  # noqa: E731
        fake = {
            "docs/README.md": b"[ok](ok.md) [agents](agents/) [wide](wide.md) prose.md agents/ci.md\n"
                              b"`[CI](code.md)` ![img](image.md)\n```\n[F](fenced.md)\n```\n[open](unclosed.md\n"
                              b"[a](borrow.md [b](agents/y.md) and [c](stray.md some text) end) [t](titled.md \"T\")\n"
                              b"[a](<split.md\n\ny>)\n[p](a_(b).md#c(d)) [s](<x y.md>)\n",
            "docs/ok.md": b"see tools/pd2_table.py and toolkit `tools/elsewhere.py`, then tools/gone2.py\n"
                          b"The toolkit validates `files/data/missing2.txt` in this repo.\n"
                          b"Documented in d2r-tools: `docs/a/x.md` and `docs/a/y.md`.\n"
                          b"- `tools/pad.py` (d2r-test-harness#4) presses buttons.\n"
                          b"- tools/gone3.py is ours; see d2r-test-harness#4 for pads.\n",
            "docs/prose.md": b"", "docs/agents/ci.md": b"", "docs/code.md": b"", "docs/image.md": b"", "docs/fenced.md": b"",
            "docs/unclosed.md": b"", "docs/borrow.md": b"", "docs/stray.md": b"", "docs/agents/y.md": b"", "docs/titled.md": b"",
            "docs/split.md": b"", "docs/a_(b).md": b"", "docs/x y.md": b"",
            "docs/big.md": b"short line\n" * (MD_MAX_BYTES // 11 + 1),
            "docs/wide.md": b"y" * (MD_MAX_LINE + 1) + b"\n" + long["kept"] + b"\n" + long["added"] + b"\n" + long["kept"] + b"\n",
            "docs/deviations/10-gate-skills.md": b"",
            "CHANGELOG.md": long["gate"] + b"\n" * (MD_MAX_BYTES + 1),
            "docs/gate.md": b"## Gate patterns\n" + long["other"] + b"\n",
            "tools/pd2_table.py": b"def pd2_extract():\n    pass\n# tools/gone.py tools/NAME tools/pd2_25d_ tools/pd2_tabl\n"
                                  b"# tools/pd2_table.ps1 tools/pd2_table.pd2_extract tools/pd2_table.nothing\n"
                                  b"# the launcher reads files/data/missing.txt\n",
            "tools/pd2_25d_stage.py": b"",
            "plugin/common/owned.h": b"#pragma once\n// core-ui, core-rules: panel math\n",
            "plugin/common/orphan.h": b"#pragma once\n// panel math\n",
            "plugin/common/negated.h": b"// not used by core-ui\n",
            "plugin/common/shared.inc": b"// table\n",
            "plugin/core-ui/x.cpp": b"// tests/x_check.cpp\n",
            "plugin/tests/x_check.cpp": b"",
            "plugin/core-ui/feature/y.cpp": b"", "plugin/settings-host/plugin.cpp": b"", "plugin/core-rules/z.h": b"",
        }
        found = {name: rule(list(fake), fake.__getitem__) for name, rule in RULES.items()}
        known = {"unindexed_docs": ["docs/old.md"], "oversized_markdown": ["docs/wide.md"],
                 "long_markdown_lines": [h("docs/wide.md", "kept"), h("docs/wide.md", "gone")]}
        new, fixed = compare(found, known)
        self.assertEqual(new, {
            "oversized_markdown": ["docs/big.md"],
            # a second long line in a baselined file, and another file's (CHANGELOG.md is SIZE_EXEMPT)
            "long_markdown_lines": sorted([h("docs/gate.md", "other"),
                                           h("docs/wide.md", "added"), h("docs/wide.md", "kept") + " #2",
f"docs/wide.md: {hashlib.sha1(b'y' * (MD_MAX_LINE + 1)).hexdigest()[:12]}"]),
            "dangling_paths": ["docs/ok.md: files/data/missing2.txt", "docs/ok.md: tools/gone2.py", "docs/ok.md: tools/gone3.py",
                               "tools/pd2_table.py: files/data/missing.txt", "tools/pd2_table.py: tools/gone.py",
                               "tools/pd2_table.py: tools/pd2_tabl", "tools/pd2_table.py: tools/pd2_table.nothing",
                               "tools/pd2_table.py: tools/pd2_table.ps1"],
            "unindexed_docs": ["docs/agents/ci.md", "docs/big.md", "docs/borrow.md", "docs/code.md", "docs/fenced.md", "docs/gate.md",
                               "docs/image.md", "docs/prose.md", "docs/split.md", "docs/stray.md", "docs/unclosed.md"],
            "common_without_owner": ["plugin/common/negated.h", "plugin/common/orphan.h", "plugin/common/shared.inc"],
            "target_root_sources": ["plugin/core-rules/z.h", "plugin/core-ui/x.cpp"],
        })
        self.assertEqual(fixed, {"unindexed_docs": ["docs/old.md"], "oversized_markdown": ["docs/wide.md"],
                                 "long_markdown_lines": [h("docs/wide.md", "gone")]})

    def test_planted_markdown_links(self):
        cases = {  # CommonMark 0.31 section 6.3 link examples, plus the review's two
            "[CI]( agents/ci.md )": ["agents/ci.md"],
            "[CI](agents/ci.md )": ["agents/ci.md"],
            "[CI](agents/ci(v2(old)).md)": ["agents/ci(v2(old)).md"],
            "[CI](agents/ci.md#item(v2(old)))": ["agents/ci.md#item(v2(old))"],
            "[l](<x y.md>)": ["x y.md"],
            "[l](esc\\(.md)": ["esc(.md"],
            "[l](t.md \"T\") [m](u.md 'U') [n](v.md (V))": ["t.md", "u.md", "v.md"],
            "[l](\nnl.md\n)": ["nl.md"],
            "[l]() [m](<>)": ["", ""],
            "[l](\n\nblank.md)": [],
            "[l](<a\nb.md>)": [],
            "[l](<a.md\n\ny>)": [],
            "[l](<a.md": [],
            "[l](foo(and(bar))": [],
            "[l](a b.md)": [],
            "[l](a.md text) end)": [],
            "[l](t.md \"T\n\nU\")": [],
            "![i](img.md) \\[l](esc.md)": [],
            "[l](a.md [m](b.md)": ["b.md"],
        }
        for text, want in cases.items():
            with self.subTest(text=text):
                self.assertEqual(markdown_links(text), want)

    def test_planted_index_problems(self):
        index = "- `a-b.py`: ok\n- `gone.py`: x\n- `c.py`: x. No test:\n- `d.py`: x. No test: run once.\n"
        self.assertEqual(index_problems(["a-b.py", "c.py", "d.py", "e.ps1"], index, "a-b"),
                         (["e.ps1"], ["gone.py"], ["c.py"]))

    def test_tools_index(self):
        """Rules 10 and 11: tools/README.md lists every script; each .py is named by a test or says why not."""
        files = tracked()
        tests = "\n".join(read(f).decode("utf-8", "replace") for f in files
                          if f.startswith("tools/tests/") and f.endswith(".py") and f != "tools/tests/test_layout.py")
        scripts = [f[len("tools/"):] for f in files if re.fullmatch(rf"tools/{SCRIPT}", f)]
        unlisted, gone, untested = index_problems(scripts, read("tools/README.md").decode("utf-8"), tests)
        self.assertEqual(unlisted, [], "add each script to tools/README.md under its family")
        self.assertEqual(gone, [], "tools/README.md lists a script that is gone")
        self.assertEqual(untested, [], "name the script in a test, or give a one-line 'No test: <reason>' in tools/README.md")


if __name__ == "__main__":
    if "--prune" in sys.argv:
        known = json.loads(BASELINE.read_text(encoding="utf-8"))
        kept = layout_ratchet.prune(scan(), known)
        BASELINE.write_text(json.dumps(kept, indent=1) + "\n", encoding="utf-8")
        sys.exit(0)
    unittest.main()
