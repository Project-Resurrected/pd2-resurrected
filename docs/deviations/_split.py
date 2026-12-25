"""Split docs/deviations.md into section files under docs/deviations/ (#2870, plan W5).

    py -3 docs/deviations/_split.py [--ref origin/next]   # split, from docs/deviations.md as it is on REF
    py -3 docs/deviations/_split.py --check [--ref REF]   # prove nothing was lost against REF

Run from the repository root. W4's pattern (docs/features/core-rules/_split.py, whose helpers this imports): the source
is read from git, so a rerun on merge day picks up every row added meanwhile. Each H3 (an H2 without one: the H2) becomes
one file, numbered in document order, because the gate reads the folder's *.md files but README.md (the index) joined in
file-name order (toolkit shared/classic_import/diff.py list_text()). A block over 45 KB splits by row; every part
repeats its table's header, which the gate's parser needs. Gate patterns stays one file here; #3590 split it by table.
docs/deviations.md becomes a pointer to README.md. --check also parses both with the gate's own reader.
"""
import argparse
import posixpath
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path[:0] = ["docs/features/core-rules", "tools"]
import _split as w4  # noqa: E402  W4's helpers: git_show, slug, size, pack, table_split, retarget, anchor_fix, normal

OLD, FOLDER = "docs/deviations.md", "docs/deviations"
PART_BYTES = w4.PART_BYTES
GATE = "gate-patterns"
SCAFFOLD = "<!-- split by docs/deviations/_split.py (#2870) -->"
LAYOUT = {OLD: (FOLDER,)}  # the shape w4.retarget and w4.anchor_fix read


def plan(text):
    """(preamble lines, [(stem, title, lines)]) in document order."""
    pre, secs = w4.sections(text)
    if secs is None:
        sys.exit(f"{OLD} on {ARGS.ref} has no sections: already split")
    blocks = []
    for sec in secs:
        h2, h3 = sec[0][3:], [i for i, l in enumerate(sec) if l.startswith("### ")]
        if not h3:
            blocks.append((w4.slug(h2), h2, sec))
        for a, b in zip(h3, h3[1:] + [len(sec)]):  # the H2's intro goes with its first H3; later ones repeat the H2
            head = sec[:a] if a == h3[0] else [sec[0], ""]
            blocks.append((f"{w4.slug(h2).split('-')[0]}-{w4.slug(sec[a])}", f"{h2}, {sec[a][4:].lower()}", head + sec[a:b]))
    out = []
    for stem, title, lines in blocks:
        if stem == GATE or w4.size(lines) <= PART_BYTES:
            out.append((stem, title, lines))
            continue
        head, rows, tail = w4.table_split(lines)
        parts = w4.pack([[r] for r in rows], PART_BYTES)
        out += [(f"{stem}-{n}", f"{title}, part {n} of {len(parts)}", head + p + (tail if n == len(parts) else []))
                for n, p in enumerate(parts, 1)]
    return pre, [(f"{i:02d}-{stem}", title, lines) for i, (stem, title, lines) in enumerate(out, 1)]


def split():
    pre, files = plan(w4.git_show(ARGS.ref, OLD))
    amap = {}
    for stem, _, lines in [("README", "", pre)] + files:
        for l in lines:
            if l.startswith("#"):
                amap.setdefault((OLD, w4.slug(l)), f"{FOLDER}/{stem}.md")
    moved = lambda lines, to: [w4.retarget(l, OLD, to, LAYOUT, amap) for l in lines]  # noqa: E731
    for stale in Path(FOLDER).glob("*.md"):
        stale.unlink()
    index = [f"- [{t}]({stem}.md)" for stem, t, _ in files]
    w4.write(f"{FOLDER}/README.md", moved(pre, f"{FOLDER}/README.md") + [SCAFFOLD, "## Sections", ""] + index)
    for stem, title, lines in files:
        to = f"{FOLDER}/{stem}.md"
        w4.write(to, [f"# Deviation list: {title}", "", "Part of the [deviation list](README.md) index.", SCAFFOLD, ""]
                 + moved(lines, to))
    w4.write(OLD, ["# Deviation list", "", "Moved to [deviations/README.md](deviations/README.md) by"
                   " [#2870](https://github.com/synpoox/pd2-resurrected/issues/2870): one file per section."
                   " This pointer stays for one release."])
    # docs/README.md links every doc (layout rule 13); the folder's line follows the old path's line.
    readme = [l for l in Path("docs/README.md").read_text(encoding="utf-8").replace("\r\n", "\n").split("\n")
              if not l.startswith("- [deviations/README.md]")]
    at = next(i for i, l in enumerate(readme) if l.startswith("- [deviations.md]"))
    readme.insert(at + 1, "- [deviations/README.md](deviations/README.md) — the deviation list by section (CI gate input): "
                  + ", ".join(f"[{stem}](deviations/{stem}.md)" for stem, _, _ in files))
    Path("docs/README.md").write_text("\n".join(readme), encoding="utf-8", newline="\n")
    # Other docs: only anchor links into the old file break behind the pointer; send them to the section file.
    for doc in subprocess.run(["git", "ls-files", "docs/*.md"], capture_output=True, text=True, check=True).stdout.split():
        if doc == OLD or doc.startswith(FOLDER + "/"):
            continue
        text = Path(doc).read_text(encoding="utf-8")
        new = w4.LINK.sub(lambda m: w4.anchor_fix(m, doc, LAYOUT, amap), text)
        if new != text:
            Path(doc).write_text(new.replace("\r\n", "\n"), encoding="utf-8", newline="\n")
            print("relinked", doc)
    print(OLD, "->", FOLDER, [s for s, _, _ in files])


def check():
    ok = True
    src = w4.git_show(ARGS.ref, OLD)
    new = []
    for p in sorted(Path(FOLDER).glob("*.md")):
        rel = p.as_posix()
        lines = p.read_text(encoding="utf-8").replace("\r\n", "\n").rstrip("\n").split("\n")
        lines = lines[:lines.index(SCAFFOLD)] if p.name == "README.md" else lines[lines.index(SCAFFOLD) + 1:]
        new += [w4.normal(l, rel, [(OLD, FOLDER)]) for l in lines]
    old = [w4.normal(l, OLD, [(OLD, FOLDER)]) for l in src.rstrip("\n").split("\n")]
    rows = [sorted(l for i, l in enumerate(t) if w4.is_data_row(l, t[i - 1] if i else None)) for t in (old, new)]
    print(f"{OLD}: rows {len(rows[0])} -> {len(rows[1])}, sorted rows identical: {rows[0] == rows[1]};"
          f" distinct lines {len(set(old))} -> {len(set(new))}, identical: {set(old) == set(new)}")
    ok &= rows[0] == rows[1] and set(old) == set(new)
    # The gate's own reader (toolkit diff.deviations) on the old file and on the folder.
    import pd2_table  # noqa: F401  puts the toolkit on sys.path
    from pd2_diff import STATUSES
    from shared.classic_import import diff as D
    with tempfile.TemporaryDirectory() as tmp:
        (Path(tmp) / "deviations.md").write_text(src, encoding="utf-8")
        (p_old, e_old), (p_new, e_new) = (D.deviations(Path(tmp) / "deviations.md", STATUSES),
                                          D.deviations(Path(FOLDER), STATUSES))
    print(f"gate reader: {len(p_old)} -> {len(p_new)} patterns, identical: {p_old == p_new}; entries {e_old} -> {e_new}")
    ok &= p_old == p_new and e_old == e_new
    # Every relative link in the new files, the pointer and docs/README.md resolves, anchor included.
    count = bad = 0
    for f in [p.as_posix() for p in Path(FOLDER).glob("*.md")] + [OLD, "docs/README.md"]:
        for m in w4.LINK.finditer(Path(f).read_text(encoding="utf-8")):
            path, _, anchor = m.group(2).partition("#")
            if re.match(r"^[a-z]+:", path):
                continue
            count += 1
            absolute = posixpath.normpath(posixpath.join(posixpath.dirname(f), path)) if path else f
            if not Path(absolute).exists() or anchor and absolute.endswith(".md") and anchor not in {
                    w4.slug(l) for l in Path(absolute).read_text(encoding="utf-8").split("\n") if l.startswith("#")}:
                bad += 1
                print("  broken", f, "->", m.group(2))
    print(f"links: {count} checked, {bad} broken")
    sys.exit(0 if ok and not bad else 1)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--ref", default="origin/next")
    ap.add_argument("--check", action="store_true")
    ARGS = ap.parse_args()
    check() if ARGS.check else split()
