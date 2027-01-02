"""PD2's strings (decision #29): the merge/strings.json rule and the command that assigns new string IDs.

    python tools/pd2_strings.py --assign     # append newly referenced PD2 keys to merge/strings.json

The rule writes complete copies of each touched D2R string file (strings/ and its strings-legacy/ twin) into
generated/data/local/lng/. merge/strings.json holds key names and numbers only, never PD2 text:
  overrides  vanilla keys PD2 changed that take PD2's text (enUS only; D2R's placeholders must stay the same)
  literal_percent  overrides whose "%" is plain text the placeholder check misreads ("50% chance")
  renames    our key -> the PD2 key whose text it carries (Runeword171 means another runeword in D2R)
  ids        key -> [string ID, D2R file], append-only. New keys copy PD2's English into all 13 languages; a
             hiredesc_<code> key takes the description in PD2's hiredesc table (PD2 has no string for it).
  entries    key -> LevelName key, for the LevelEntry keys shared/classic_import ids.fix_levels gives PD2-only levels: "Entering " and that
             name, PD2's text (else D2R's), in all 13 languages; --assign adds them from the merged levels.txt
  cut        ids keys the rule leaves out (their IDs stay listed, append-only): names of PD2's cut map levels and its
             cut Monastery Map item, which nothing in files/data names (#964, #1231, #1249, #1233)
  texts      key -> English the mod writes itself, for listed keys PD2 has no text for (skilldesc lines in D2R's
             format, #73); written into all 13 languages like PD2's
A key in pd2_port.PLAIN_STRINGS' values takes its source key's text without printf codes (#383). The rule fails if a
descfunc 6-9 stat's descstr2 text has a printf code.
Text going into skills.json has its lines flipped (D2R stacks multi-line skill text top-down). A trailing `ÿc/` (a PD2
colour D2R lacks) is dropped. The rule fails if D2R
starts using a listed key or the low 16 bits of a listed ID.

D2R's string files come from the D2R data root pd2_merge passes (modkit's cache); modkit's Strings does the editing.
"""
from __future__ import annotations

import argparse
import json
import re
import struct
import sys
from collections import Counter, defaultdict
from pathlib import Path

import pd2_port
import pd2_table
from shared.classic_import import tables

ROOT = Path(__file__).resolve().parent.parent
TBL = "local/lng/eng/patchstring.tbl"  # under PD2's data root
FIRST_ID = 50000  # leaves 28,106-49,999 to Blizzard (decision #29)
ENTERING = "Entering "  # an entries key's text: this and its level's name (D2R has no localized "Entering %s")


def read_tbl(data: bytes) -> dict[str, str]:
    """Key -> text of a classic .tbl. A repeated key resolves as the game's lookup does: the entry its hash probe
    meets first."""
    n, size = struct.unpack_from("<HI", data, 2)
    out: dict[str, tuple[int, str]] = {}
    for slot in struct.unpack_from(f"<{n}H", data, 21):
        _, _, hv, ko, vo, _ = struct.unpack_from("<BHIIIH", data, 21 + 2 * n + 17 * slot)
        key, text = (data[o:data.index(0, o)].decode("utf-8") for o in (ko, vo))
        dist = (slot - hv % size) % size
        if key not in out or dist < out[key][0]:
            out[key] = (dist, text)
    return {k: t for k, (_, t) in out.items()}


def modkit():
    """modkit.base and modkit.strings, from PYTHONPATH or the toolkit the finder returns."""
    try:
        from modkit import base, strings
    except ImportError:
        sys.path.insert(0, str(pd2_table.toolkit(ROOT)))
        from modkit import base, strings
    return base, strings


class DataRoot:
    """The slice of modkit's Base that Strings uses, over a folder holding data/... (D2R's files)."""

    def __init__(self, data: Path):
        self.root = data.parent

    def list(self, prefix: str):
        raise OSError("no CASC listing: Strings globs the folder")

    def text(self, rel: str) -> str:
        return (self.root / rel).read_text("utf-8-sig")

    def exists(self, rel: str) -> bool:
        return (self.root / rel).is_file()


def flip(file: str, text: str) -> str:
    # D2R has no colour `ÿc/` and draws it as "*/" (#461); PD2 only ends a string with it
    text = text.removesuffix("ÿc/")
    return "\n".join(reversed(text.split("\n"))) if file == "skills.json" else text


def build(cfg: dict, pd2: dict[str, str], s, out_root: Path) -> list[str]:
    """Applies cfg to modkit Strings `s` and writes the touched files under out_root (the generated/ folder)."""
    from_key = {k: cfg.get("renames", {}).get(k, k) for k in cfg["ids"]}
    index = s.index()
    d2r_keys = {e["Key"] for hits in index.values() for _, e in hits}
    used16 = {int(e["id"]) & 0xFFFF for hits in index.values() for _, e in hits}
    mk = modkit()[1]
    for key in cfg["overrides"]:
        hits = [(rel, e) for rel, e in index.get(key.lower(), []) if e["Key"] == key]
        if not hits or key not in pd2:
            raise ValueError(f"override {key!r}: not in {'D2R' if not hits else 'PD2'}")
        for rel, e in hits:
            new = flip(rel.rsplit("/", 1)[1], pd2[key])
            if key not in cfg.get("literal_percent", []) and                     sorted(mk.PLACEHOLDER.findall(e["enUS"])) != sorted(mk.PLACEHOLDER.findall(new)):
                raise ValueError(f"override {key!r} changes D2R's placeholders (crash risk)")
            e["enUS"] = new
            s.changed.add(rel)
    plain_src = {v: k for k, v in pd2_port.PLAIN_STRINGS.items()}
    entries = cfg.get("entries", {})
    seen: set[int] = set()
    for key, (sid, file) in sorted(cfg["ids"].items(), key=lambda kv: kv[1][0]):
        if key in d2r_keys:
            raise ValueError(f"D2R now has key {key!r}: rename ours (decision #29)")
        if sid & 0xFFFF in used16 or sid > 0xFFFF or sid in seen:
            raise ValueError(f"string ID {sid} ({key}) is used by D2R, repeated or above 65535")
        seen.add(sid)
        if key in cfg.get("cut", []):
            continue
        src = plain_src.get(key, entries.get(key))
        if src is not None:  # PD2's text of the source key, else D2R's in each language
            d2r = next((e for rel, e in index.get(src.lower(), []) if e["Key"] == src), None)
            own = cfg.get("texts", {})  # a level the mod adds names its own LevelName text
            if d2r is None and src not in pd2 and src not in own:
                raise ValueError(f"{key!r}: neither game has key {src!r}")
            # a plain copy drops the format codes; a PD2-only level's area banner reads "Entering " and its name
            make = plain if key in plain_src else lambda t: ENTERING + t
            # PD2 is English only: a plain copy keeps D2R's text of the same line in the other languages
            texts = {la: make(d2r[la] if d2r and key in plain_src and la != "enUS" else
                              pd2[src] if src in pd2 else own[src] if src in own else d2r[la]) for la in mk.LANGS}
        else:
            own = cfg.get("texts", {}).get(key)
            if own is None and from_key[key] not in pd2:
                raise ValueError(f"{key!r}: PD2 has no key {from_key[key]!r}")
            text = flip(file, pd2[from_key[key]] if own is None else own)
            texts = {la: text for la in mk.LANGS}
        for folder in mk.FOLDERS:
            rel = f"{folder}/{file}"
            if s.base.exists(rel):
                s.load(rel).append({"id": sid, "Key": key, **texts})
                s.changed.add(rel)
    return s.write(out_root)


def plain(text: str) -> str:
    """text without its printf codes and what is left beside them: the sign ("%+d%% Deadly Strike" -> "Deadly Strike"),
    the brackets, colon or "de" that held the number in another language ("命中率（%+d）" -> "命中率")."""
    words = " ".join(w for w in modkit()[1].PLACEHOLDER.sub("", text).split(" ") if w not in ("", "+"))
    return re.sub(r"（[^（）]*）$|\s*[:：]$| del?$", "", words)


def pd2_texts(pd2_data: Path) -> dict[str, str]:
    """PD2's strings by key, and hiredesc_<code> for the descriptions the moved hireling rows name (shared/classic_import tables)."""
    return {**{f"hiredesc_{c}": d for c, d in tables.hire_descs(pd2_data).items()}, **read_tbl((pd2_data / TBL).read_bytes())}


def check_stat_strings(excel: Path, lng: Path, d2r_lng: Path) -> None:
    """Fails when a stat that prints its value before descstr2 (descfunc 6-9) names English text with a printf code."""
    text: dict[str, str] = {}
    for root in (lng, d2r_lng):  # the built files first: they hold the mod's text
        for f in sorted((root / "strings").glob("*.json")):
            for e in json.loads(f.read_text("utf-8-sig")):
                text.setdefault(e["Key"], e["enUS"])
    rows = (excel / "itemstatcost.txt").read_bytes().decode("latin-1").splitlines()
    head = rows[0].split("\t")
    bad = []
    for r in rows[1:]:
        f = dict(zip(head, r.split("\t")))
        if f.get("descfunc") in ("6", "7", "8", "9") and modkit()[1].PLACEHOLDER.search(text.get(f.get("descstr2"), "")):
            bad.append(f"{f['Stat']} ({f['descstr2']})")
    if bad:
        raise ValueError(f"descstr2 text with printf codes, printed raw after the value: {', '.join(bad)}")


def check_cut(cfg: dict, excel: Path) -> None:
    """pd2_merge runs this on the finished tables (mid-merge, PD2's level rows still name the keys). Fails when a cut key is not an ids key (a typo) or a merged table still names it (its text would go missing)."""
    cut = set(cfg.get("cut", []))
    if cut - set(cfg["ids"]):
        raise ValueError(f"cut keys not in ids: {sorted(cut - set(cfg['ids']))}")
    used = cut & set(referenced(excel))
    if used:
        raise ValueError(f"cut keys a table names: {sorted(used)}")


def rule(rule_file: Path, pd2_data: Path, d2r_data: Path, out_data: Path) -> None:
    """pd2_merge rule kind for merge/strings.json."""
    if not (d2r_data / "local" / "lng" / "strings").is_dir():
        raise ValueError(f"no D2R strings under {d2r_data}: run `modkit fetch` or pass --d2r")
    cfg = json.loads(rule_file.read_text("utf-8"))
    build(cfg, pd2_texts(pd2_data), modkit()[1].Strings(DataRoot(d2r_data)), out_data.parent)
    excel = out_data / "global" / "excel"
    if (excel / "itemstatcost.txt").is_file():  # merged by ids-itemstatcost.tsv, which runs first
        check_stat_strings(excel, out_data / "local" / "lng", d2r_data / "local" / "lng")


def referenced(excel: Path) -> dict[str, set[tuple[str, str]]]:
    """Every excel cell value -> the (table, column)s it appears in, comment columns left out."""
    refs: dict[str, set[tuple[str, str]]] = defaultdict(set)
    for t in sorted(excel.glob("*.txt")):
        rows = t.read_bytes().decode("latin-1").splitlines()
        cols = rows[0].split("\t")
        for row in rows[1:]:
            for c, v in zip(cols, row.split("\t")):
                if v and not c.startswith("*") and c.lower() != "description":  # comment columns
                    refs[v].add((t.stem, c))
    return refs


def assign(cfg: dict, pd2: dict[str, str], excel: Path, s, levels: Path | None = None) -> list[str]:
    """Appends to cfg["ids"] each renamed key and each PD2 key a table names that D2R lacks (exact case), with the
    D2R file the column's other keys mostly sit in, numbered from FIRST_ID skipping D2R's low-16 values. With the
    merged levels.txt, each LevelEntry key neither game has (shared/classic_import ids.entry_key) also goes to cfg["entries"], naming
    its row's LevelName key."""
    index = s.index()
    d2r = {e["Key"]: rel.rsplit("/", 1)[1] for hits in index.values() for rel, e in hits if "-legacy" not in rel}
    refs = referenced(excel)
    votes: dict[object, Counter] = defaultdict(Counter)  # (table, col), col and table -> D2R files of its keys
    for v, cols in refs.items():
        if v in d2r:
            for t, c in cols:
                for k in ((t, c), c, t):
                    votes[k][d2r[v]] += 1
    renames = cfg.setdefault("renames", {})
    want = [(k, sorted(refs[src])) for k, src in renames.items()]
    want += [(k, sorted(refs[k])) for k in sorted(pd2) if k not in d2r and refs.get(k)]
    entries = cfg.setdefault("entries", {})
    if levels is not None and levels.is_file():
        rows = levels.read_bytes().decode("latin-1").splitlines()
        head = rows[0].split("	")
        for r in rows[1:]:
            f = dict(zip(head, r.split("	")))
            key, name = f.get("LevelEntry", ""), f.get("LevelName", "")
            if key and name and key not in d2r and key not in pd2:
                entries.setdefault(key, name)
    want += [(k, [("levels", "LevelEntry")]) for k in entries]
    used16 = {int(e["id"]) & 0xFFFF for hits in index.values() for _, e in hits}
    used16 |= {sid & 0xFFFF for sid, _ in cfg["ids"].values()}
    nxt = max([FIRST_ID - 1] + [sid for sid, _ in cfg["ids"].values()]) + 1
    added = []
    for key, cols in want:
        if key in cfg["ids"]:
            continue
        tally = next((sum((votes[k] for k in ks), Counter()) for ks in (cols, {c for _, c in cols}, {t for t, _ in cols})
                      if any(votes[k] for k in ks)), None)
        while nxt & 0xFFFF in used16:
            nxt += 1
        if nxt > 0xFFFF:
            raise ValueError("no free string ID below 65536")
        cfg["ids"][key] = [nxt, tally.most_common(1)[0][0] if tally else "ui.json"]
        used16.add(nxt & 0xFFFF)
        added.append(key)
    return added


def dump(cfg: dict) -> str:
    """strings.json with one id row per line, so appends diff as one line each."""
    rows = ",\n".join(f"    {json.dumps(k, ensure_ascii=False)}: {json.dumps(v)}" for k, v in cfg["ids"].items())
    head = {k: v for k, v in cfg.items() if k != "ids"}
    return json.dumps(head, indent=2, ensure_ascii=False)[:-2] + ',\n  "ids": {\n' + rows + "\n  }\n}\n"


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--assign", action="store_true", required=True)
    ap.add_argument("--root", type=Path, default=ROOT)
    ap.add_argument("--d2r", type=Path, help="D2R data root (default: pd2_merge's)")
    a = ap.parse_args(argv)
    pd2_data = pd2_table.pd2_extract(a.root) / "data"
    cfg_file = a.root / "merge" / "strings.json"
    cfg = json.loads(cfg_file.read_text("utf-8"))
    strings = modkit()[1].Strings(DataRoot(a.d2r or pd2_table.D2R_DATA))
    levels = a.root / "generated" / "data" / "global" / "excel" / "levels.txt"  # pd2_merge's
    if not levels.is_file():
        print(f"warning: no {levels}: run tools/pd2_merge.py first, or the levels' LevelEntry keys get no IDs",
              file=sys.stderr)
    added = assign(cfg, read_tbl((pd2_data / TBL).read_bytes()), pd2_data / "global" / "excel", strings, levels)
    cfg_file.write_text(dump(cfg), "utf-8", newline="\n")
    print(f"assigned {len(added)} new string IDs ({len(cfg['ids'])} listed)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
