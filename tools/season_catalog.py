"""Season Challenges (#3506): the fact-key registry and the season catalog's edit -> validate -> preview -> pin workflow.

    py -3 tools/season_catalog.py keys [--check]                     write (or check) fact-keys.tsv and the plugin's challenge_keys.inc and challenge_how.inc
    py -3 tools/season_catalog.py validate CATALOG.json              exit 1 and list every problem
    py -3 tools/season_catalog.py preview CATALOG.json [FACTS ...]   progress of the facts files (softcore, hardcore)
    py -3 tools/season_catalog.py pin CATALOG.json SEASONS_DIR       freeze a validated revision
    py -3 tools/season_catalog.py verify SEASONS_DIR                 every pinned revision still matches its hash

Spec: docs/features/season-challenges/README.md. Monster rows count monstats rows without the `Expansion` divider, as
the game and plugin/core-events/maps/native_area.h do.
"""
from __future__ import annotations

import csv
import hashlib
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EXCEL = ROOT / "files/data/global/excel"
REGISTRY = ROOT / "docs/features/season-challenges/fact-keys.tsv"
EMITTED = ROOT / "plugin/core-rules/alpha/challenge_keys.inc"  # the kill facts core-rules emits (#3507)
CLEARS = ROOT / "plugin/core-rules/alpha/uber_clears.h"  # the solo Uber clears it emits (#3509)
HOW = ROOT / "plugin/core-rules/alpha/challenge_how.inc"  # the panel's how-to names for each key (#3495)
COLUMNS = ("key", "group", "map", "monster", "row", "levels", "difficulty", "merge", "note")

# The keys the game emits. One line per key: (group, map item, monstats Ids, levels, difficulty, note).
# A `kill:<row>` key is earned when that monster dies in one of its levels; an Outer Void copy of a tier boss is its own
# `kill:<row>@201` key. A `clear:` key is one full encounter, earned by the last of its monsters.
TIER_BOSSES = {
    "tier1": [("m01", "act2hireTraitorBoss", 185), ("m03", "IceBoss", 178), ("m04", "torajanBoss", 180),
              ("m06", "megademonboss", 177), ("m13", "unravelerboss", 175), ("m16", "westmarchMapBoss", 192),
              ("m20", "doomknight3LibraryBoss", 191), ("m23", "TombBoss", 183), ("m24", "spiderboss", 187),
              ("m26", "PoisonedWellBoss", 221)],
    "tier2": [("m02", "ThroneBoss", 182), ("m05", "CanyonBoss", 188), ("m08", "ArcaneBoss", 174),
              ("m10", "AshenBoss", 196), ("m15", "archerBoss", 186), ("m17", "SewerBoss", 173),
              ("m21", "lernaeanhydra2", 171), ("m25", "TortureHallsBoss", 211), ("m28", "DarkTempleBoss", 222),
              ("m29", "DescentBoss", 223)],
    "tier3": [("m07", "baalminionboss", 176), ("m07", "griswoldmap", 176), ("m09", "SiegeBoss", 172),
              ("m11", "MarketBoss", 179), ("m12", "CowBoss", 184), ("m14", "SkovosBoss", 208),
              ("m18", "BastionBoss", 181), ("m19", "KyovoshadBoss", 219), ("m22", "leoricMapBoss", 193),
              ("m27", "DemonRoadBoss", 209)],
    "dungeon": [("m30", "fingermageboss", 190), ("m31", "siegebeastMapBoss", 195), ("m32", "KanemithBoss", 207)],
    "unique": [("m33", "ZharTheMad", 197), ("m34", "WarlordOfBlood", 203), ("m35", "Rakanoth", 204),
               ("m35", "Iskatu", 205), ("m36", "ImperialPalaceMiniBoss", 210), ("m36", "ImperialPalaceBoss", 212),
               ("m38", "CityofUrehBoss", 214), ("m39", "DjinnLightBoss", (215, 217)), ("m39", "DjinnDarkBoss", 216),
               ("m40", "NaKrulBoss", 218)],
}
OUTER_VOID = 201  # m37: its three placeholders become random tier bosses (native_area.h MaterialBossesA-C)
UBERS = [  # clear key, levels, completing monsters (the last of them to die completes the encounter)
    ("ubertristram", (136,), ("ubermephisto", "uberdiablo", "uberbaal")),
    ("dclone", (170,), ("uberdiablonew",)),
    ("rathma", (224, 225, 226), ("rathmaBoneClone", "rathmaPoisonClone")),
    ("lucion", (227,), ("Lucion",)),
    ("colossalancients", (137,), ("colossal1", "colossal2", "colossal3")),
]
# The panel's one-line name for each encounter, as a target of a grouped objective (#3520): the encounter, not its bosses
ENCOUNTERS = {"ubertristram": "Uber Tristram", "dclone": "Diablo Clone", "rathma": "Rathma", "lucion": "Lucion",
              "colossalancients": "Colossal Ancients"}
KEY = re.compile(r"(kill:\d+(@(normal|nightmare|hell|\d+))?|clear:[a-z0-9]+|level|[a-z]+:[a-z0-9@:_-]+)")
ID = re.compile(r"[a-z0-9][a-z0-9-]{0,39}")
INSTRUCTION_MAX = 72  # one line of the narrow in-game panel (challenge_panel.h InstructionMax)
KINDS = {"reach": "max", "total": "sum", "each": "sum"}  # goal kind -> the merge its facts need
FACTS_HEADER = "pd2r-challenge-facts 1"
FACTS_CAP = 16 * 1024
MODES = ("softcore", "hardcore")


def _rows(path: Path) -> list[dict[str, str]]:
    with path.open(encoding="latin-1", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))


def build_keys() -> list[dict[str, str]]:
    """The registry rows from the committed tables."""
    monstats = [r["Id"] for r in _rows(EXCEL / "monstats.txt") if r["Id"] != "Expansion"]
    levels = {int(r["Id"]): r["LevelName"] for r in _rows(EXCEL / "levels.txt") if r["Id"].isdigit()}
    maps = {r["code"]: (r["name"], int(r["len"])) for r in _rows(EXCEL / "misc.txt") if re.fullmatch(r"m\d\d", r["code"])}

    def row(name: str) -> int:
        if monstats.count(name) != 1:
            raise ValueError(f"monstats Id {name!r} found {monstats.count(name)} times")
        return monstats.index(name)

    def where(ids) -> str:
        for n in ids:
            if n not in levels:
                raise ValueError(f"level {n} not in levels.txt")
        return ",".join(f"{n} {levels[n]}" for n in ids)

    out = []
    for group, entries in TIER_BOSSES.items():
        for code, name, lv in entries:
            lvs = lv if isinstance(lv, tuple) else (lv,)
            out.append({"key": f"kill:{row(name)}", "group": group, "map": f"{code} {maps[code][0]}", "monster": name,
                        "row": str(row(name)), "levels": where(lvs), "difficulty": "hell", "merge": "sum", "note": ""})
    void = f"m37 {maps['m37'][0]}"
    for e in [e for g in ("tier1", "tier2", "tier3") for e in TIER_BOSSES[g]]:
        if e[1] == "griswoldmap" or e[1] == "KyovoshadBoss":
            continue  # not in the Outer Void lists
        r = row(e[1])
        out.append({"key": f"kill:{r}@{OUTER_VOID}", "group": "outervoid", "map": void, "monster": e[1], "row": str(r),
                    "levels": where((OUTER_VOID,)), "difficulty": "hell", "merge": "sum", "note": "Outer Void step boss"})
    baal = row("baalcrab")
    out.append({"key": f"kill:{baal}@hell", "group": "actboss", "map": "", "monster": "baalcrab", "row": str(baal),
                "levels": where((132,)), "difficulty": "hell", "merge": "sum", "note": "Hell Baal"})
    for key, lvs, names in UBERS:
        out.append({"key": f"clear:{key}", "group": "uber", "map": "", "monster": ",".join(names),
                    "row": ",".join(str(row(n)) for n in names), "levels": where(lvs), "difficulty": "any",
                    "merge": "sum", "note": "solo full encounter; last listed monster to die completes it"})
    out.append({"key": "level", "group": "character", "map": "", "monster": "", "row": "", "levels": "",
                "difficulty": "any", "merge": "max", "note": "highest character level in the mode"})
    return out


def keys_text(rows: list[dict[str, str]]) -> str:
    return "\t".join(COLUMNS) + "\n" + "".join("\t".join(r[c] for c in COLUMNS) + "\n" for r in rows)


def emitted_text(rows: list[dict[str, str]]) -> str:
    """The plugin's kill-fact table, generated from the registry so the game emits exactly its `kill:` keys."""
    out = ["// Generated by `py -3 tools/season_catalog.py keys` from the committed tables (#3507). Do not edit.",
           "// key, monstats row, the levels it counts in (-1 none), difficulty (-1 any, 2 hell)"]
    for r in rows:
        if not r["key"].startswith("kill:"):
            continue
        levels = [x.split(" ")[0] for x in r["levels"].split(",")]
        if len(levels) > 2:
            raise ValueError(f"{r['key']}: the plugin table holds two levels")
        diff = {"hell": "2", "any": "-1"}[r["difficulty"]]
        out.append(f'{{"{r["key"]}", {r["row"]}, {{{", ".join((levels + ["-1"])[:2])}}}, {diff}}},')
    return "\n".join(out) + "\n"


def how_text(rows: list[dict[str, str]]) -> str:
    """The Season Challenges panel's how-to table: each key's monster and level string keys, which the game localizes."""
    names = {r["Id"]: r["NameStr"] for r in _rows(EXCEL / "monstats.txt") if r["Id"] != "Expansion"}
    levels = {r["Id"]: r["LevelName"] for r in _rows(EXCEL / "levels.txt") if r["Id"].isdigit()}
    out = ["// Generated by `py -3 tools/season_catalog.py keys` from the committed tables (#3495). Do not edit.",
           "// key, monster name string keys (| between), the first level's name string key, Hell only, encounter name"]
    for r in rows:
        if not r["monster"]:
            continue  # `level`: the panel words it from the goal
        monsters = "|".join(names[m] for m in r["monster"].split(","))
        level = levels[r["levels"].split(" ")[0]]
        encounter = ENCOUNTERS.get(r["key"].removeprefix("clear:"), "") if r["key"].startswith("clear:") else ""
        out.append(f'{{"{r["key"]}", "{monsters}", "{level}", {"true" if r["difficulty"] == "hell" else "false"}, '
                   f'"{encounter}"}},')
    return "\n".join(out) + "\n"


def emitted() -> set[str]:
    """The fact keys the game writes today: its kill table, its Uber clears and `level`."""
    return (set(re.findall(r'^\{"([^"]+)"', EMITTED.read_text("utf-8"), re.M)) |
            set(re.findall(r'"(clear:[a-z0-9]+)"', CLEARS.read_text("utf-8"))) | {"level"})


def load_registry(path: Path = REGISTRY) -> list[dict[str, str]]:
    return _rows(path)


def _expand(selector: list, registry: list[dict[str, str]], problems: list[str], where: str) -> list[str]:
    by_key = {r["key"]: r for r in registry}
    keys: list[str] = []
    for s in selector if isinstance(selector, list) else [None]:
        if not isinstance(s, str):
            problems.append(f"{where}: facts must be a list of keys or group:<name>")
        elif s.startswith("group:"):
            found = [r["key"] for r in registry if r["group"] == s[6:]]
            if not found:
                problems.append(f"{where}: unsupported group {s!r}")
            keys += found
        elif s in by_key:
            keys.append(s)
        else:
            problems.append(f"{where}: unsupported fact {s!r}")
    if len(set(keys)) != len(keys):
        problems.append(f"{where}: a fact is selected twice")
    return keys


def validate(catalog: dict, registry: list[dict[str, str]] | None) -> tuple[list[str], dict]:
    """(problems, the resolved catalog). With registry None the catalog must already be resolved (a pinned file)."""
    p: list[str] = []
    if not isinstance(catalog, dict):
        return ["catalog must be a JSON object"], {}
    if catalog.get("schema") != 1:
        p.append("schema must be 1")
    season, rev = catalog.get("season"), catalog.get("revision")
    if not isinstance(season, str) or not ID.fullmatch(season):
        p.append("season must be a lower-case id (a-z, 0-9, -; up to 40)")
    if not isinstance(rev, int) or isinstance(rev, bool) or rev < 1:
        p.append("revision must be a whole number of 1 or more")
    merge = {r["key"]: r["merge"] for r in registry} if registry is not None else {}
    objectives, seen = [], set()
    for i, o in enumerate(catalog.get("objectives") or [None]):
        where = f"objective {i + 1}"
        if not isinstance(o, dict):
            p.append(f"{where}: must be an object")
            continue
        oid, label, goal = o.get("id"), o.get("label"), o.get("goal")
        if set(o) - {"id", "label", "instruction", "goal"}:
            p.append(f"{where}: unknown fields: {', '.join(sorted(set(o) - {'id', 'label', 'instruction', 'goal'}))}")
        if not isinstance(goal, dict):
            p.append(f"{where}: goal must be an object")
            goal = {}
        # a pinned (resolved) goal also carries its merges
        extra = set(goal) - {"kind", "facts", "target"} - ({"merge"} if registry is None else set())
        if extra:
            p.append(f"{where}: unknown goal fields: {', '.join(sorted(extra))}")
        if not isinstance(oid, str) or not ID.fullmatch(oid):
            p.append(f"{where}: id must be a lower-case id")
        elif oid in seen:
            p.append(f"{where}: duplicate id {oid!r}")
        seen.add(oid)
        where = f"objective {oid!r}"
        if not isinstance(label, str) or not label.strip() or len(label) > 80:
            p.append(f"{where}: label must be 1-80 characters")
        instruction = o.get("instruction")
        if "instruction" in o and (not isinstance(instruction, str) or not instruction.strip() or
                                   len(instruction) > INSTRUCTION_MAX or any(ord(c) < 0x20 for c in instruction)):
            p.append(f"{where}: instruction must be one line of 1-{INSTRUCTION_MAX} characters")
        kind, target = goal.get("kind"), goal.get("target")
        if kind not in KINDS:
            p.append(f"{where}: goal kind must be one of {', '.join(KINDS)}")
        if registry is not None:
            keys = _expand(goal.get("facts"), registry, p, where)
        else:
            keys = goal.get("facts") if isinstance(goal.get("facts"), list) else []
            for k in keys:
                if not isinstance(k, str) or not KEY.fullmatch(k) or k.startswith("group:"):
                    p.append(f"{where}: pinned fact {k!r} is not a resolved key")
            merge.update(goal.get("merge", {}))
        if not keys:
            p.append(f"{where}: no facts selected")
        if kind in KINDS and any(merge.get(k) not in (None, KINDS[kind]) for k in keys):
            p.append(f"{where}: goal kind {kind!r} needs facts that merge by {KINDS[kind]}")
        if kind == "reach" and len(keys) != 1:
            p.append(f"{where}: reach takes exactly one fact")
        if kind == "each" and target is None:
            target = len(keys)
        if not isinstance(target, int) or isinstance(target, bool) or target < 1:
            p.append(f"{where}: target must be a whole number of 1 or more")
        elif kind == "each" and target > len(keys):
            p.append(f"{where}: target {target} is more than the {len(keys)} facts selected")
        elif kind == "reach" and keys == ["level"] and target > 99:
            p.append(f"{where}: target level must be 99 or less")
        objectives.append({"id": oid, "label": label,
                           **({"instruction": instruction} if "instruction" in o else {}),  # old pins keep their bytes
                           "goal": {"kind": kind, "facts": keys, "target": target,
                                    "merge": {k: merge.get(k, "") for k in keys}}})
    milestones, mseen, last = [], set(), 0
    for i, m in enumerate(catalog.get("milestones") or []):
        where = f"milestone {i + 1}"
        if not isinstance(m, dict):
            p.append(f"{where}: must be an object")
            continue
        mid, at = m.get("id"), m.get("objectives")
        if set(m) - {"id", "label", "objectives", "reward"}:
            p.append(f"{where}: unknown fields: {', '.join(sorted(set(m) - {'id', 'label', 'objectives', 'reward'}))}")
        if not isinstance(mid, str) or not ID.fullmatch(mid) or mid in mseen or mid in seen:
            p.append(f"{where}: id must be a lower-case id used once in the catalog")
        mseen.add(mid)
        if not isinstance(m.get("label"), str) or not m["label"].strip():
            p.append(f"{where}: label is required")
        if not isinstance(at, int) or isinstance(at, bool) or not last < at <= len(objectives):
            p.append(f"{where}: objectives must grow from milestone to milestone and be at most {len(objectives)}")
        else:
            last = at
        reward = m.get("reward")
        if reward is not None and (not isinstance(reward, str) or not ID.fullmatch(reward)):
            p.append(f"{where}: reward must be a cosmetic id or null")
        milestones.append({"id": mid, "label": m.get("label"), "objectives": at, "reward": reward})
    unknown = set(catalog) - {"schema", "season", "revision", "title", "objectives", "milestones"}
    if unknown:
        p.append(f"unknown catalog fields: {', '.join(sorted(unknown))}")
    resolved = {"schema": 1, "season": season, "revision": rev, "title": catalog.get("title", ""),
                "objectives": objectives, "milestones": milestones}
    return p, resolved


def read_facts(text: str) -> dict:
    """A facts file -> {"season", "mode", "facts": {key: value}}; ValueError on anything malformed."""
    if len(text.encode("utf-8")) > FACTS_CAP:
        raise ValueError("facts file is over the size cap")
    lines = text.split("\n")
    if lines[-1] == "":
        lines.pop()
    if len(lines) < 3 or lines[0] != FACTS_HEADER:
        raise ValueError("facts file header is wrong")
    head = {}
    for ln, name in zip(lines[1:3], ("season", "mode")):
        word, _, value = ln.partition(" ")
        if word != name or not value:
            raise ValueError(f"facts file needs a {name} line")
        head[name] = value
    if head["mode"] not in MODES:
        raise ValueError("mode must be softcore or hardcore")
    facts: dict[str, int] = {}
    for ln in lines[3:]:
        key, _, value = ln.partition(" ")
        if not KEY.fullmatch(key) or not value.isdigit() or key in facts:
            raise ValueError(f"bad facts line {ln!r}")
        facts[key] = int(value)
    return {**head, "facts": facts}


def write_facts(season: str, mode: str, facts: dict[str, int]) -> str:
    return "\n".join([FACTS_HEADER, f"season {season}", f"mode {mode}"] +
                     [f"{k} {facts[k]}" for k in sorted(facts)]) + "\n"


def grow(old: dict[str, int], new: dict[str, int]) -> list[str]:
    """The keys whose count fell: a reader rejects such a file and keeps the last accepted one."""
    return sorted(k for k, v in old.items() if new.get(k, 0) < v)


def merge_modes(catalog: dict, files: list[dict]) -> dict[str, int]:
    """Cross-mode merge: counts add, `max` facts take the highest. Files of another season are refused."""
    merged: dict[str, int] = {}
    kinds = {k: m for o in catalog["objectives"] for k, m in o["goal"]["merge"].items()}
    if len({f["mode"] for f in files}) != len(files):
        raise ValueError("one facts file per mode")
    for f in files:
        if f["season"] != catalog["season"]:
            raise ValueError(f"facts file of season {f['season']!r}, catalog {catalog['season']!r}")
        for k, v in f["facts"].items():
            merged[k] = max(merged.get(k, 0), v) if kinds.get(k) == "max" else merged.get(k, 0) + v
    return merged


def progress(catalog: dict, merged: dict[str, int]) -> dict:
    """Each objective's (value, target, done) and the unlocked milestones."""
    out, done = [], 0
    for o in catalog["objectives"]:
        g = o["goal"]
        values = [merged.get(k, 0) for k in g["facts"]]
        value = {"reach": max(values), "total": sum(values), "each": sum(v > 0 for v in values)}[g["kind"]]
        ok = value >= g["target"]
        done += ok
        out.append({"id": o["id"], "label": o["label"], "value": min(value, g["target"]), "target": g["target"],
                    "done": ok})
    return {"objectives": out, "done": done,
            "milestones": [m["id"] for m in catalog["milestones"] if done >= m["objectives"]]}


def canonical(resolved: dict) -> bytes:
    return (json.dumps(resolved, indent=1, sort_keys=True, ensure_ascii=False) + "\n").encode("utf-8")


def pin(catalog: dict, seasons: Path, registry: list[dict[str, str]]) -> Path:
    """Freeze a validated revision as seasons/<season>/r<revision>.json and record its hash in seasons/pins.tsv."""
    problems, resolved = validate(catalog, registry)
    if problems:
        raise ValueError("; ".join(problems))
    pins = seasons / "pins.tsv"
    rows = [ln.split("\t") for ln in pins.read_text("utf-8").splitlines()] if pins.exists() else []
    held = [int(r[1]) for r in rows if r[0] == resolved["season"]]
    if held and resolved["revision"] <= max(held):
        raise ValueError(f"season {resolved['season']} is pinned at revision {max(held)}; a change needs a new revision")
    data = canonical(resolved)
    path = seasons / resolved["season"] / f"r{resolved['revision']}.json"
    if path.exists():
        raise ValueError(f"{path} already exists")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)
    with pins.open("a", encoding="utf-8", newline="\n") as f:
        f.write(f"{resolved['season']}\t{resolved['revision']}\t{hashlib.sha256(data).hexdigest()}\n")
    return path


def verify(seasons: Path) -> list[str]:
    """Every pinned revision exists, matches its hash and still validates on its own."""
    problems = []
    for ln in (seasons / "pins.tsv").read_text("utf-8").splitlines():
        season, rev, digest = ln.split("\t")
        path = seasons / season / f"r{rev}.json"
        if not path.exists() or hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            problems.append(f"{season} r{rev}: missing or changed since it was pinned")
            continue
        p, _ = validate(json.loads(path.read_bytes()), None)
        problems += [f"{season} r{rev}: {x}" for x in p]
    return problems


def load_pinned(path: Path) -> dict:
    """A pinned revision, ready for progress() (it carries its own resolved keys and merges)."""
    return json.loads(path.read_bytes())


def main(argv: list[str]) -> int:
    cmd, args = (argv[0], argv[1:]) if argv else ("", [])
    if cmd == "keys":
        rows = build_keys()
        outputs = ((REGISTRY, keys_text(rows)), (EMITTED, emitted_text(rows)), (HOW, how_text(rows)))
        if "--check" in args:
            stale = [p.name for p, text in outputs
                     if not p.exists() or p.read_bytes().decode("utf-8").replace("\r\n", "\n") != text]
            print(f"out of date, run keys: {', '.join(stale)}" if stale else "fact keys are up to date")
            return 1 if stale else 0
        for p, text in outputs:
            p.write_bytes(text.encode("utf-8"))
            print("wrote", p.relative_to(ROOT))
        return 0
    if cmd in ("validate", "preview", "pin") and args:
        catalog = json.loads(Path(args[0]).read_bytes())
        problems, resolved = validate(catalog, load_registry())
        for x in problems:
            print("error:", x)
        if problems:
            return 1
        waiting = sorted({k for o in resolved["objectives"] for k in o["goal"]["facts"]} - emitted())
        if waiting:
            print("note: the game does not emit these facts yet:", ", ".join(waiting))
        if cmd == "validate":
            print(f"{resolved['season']} r{resolved['revision']}: {len(resolved['objectives'])} objectives, "
                  f"{len(resolved['milestones'])} milestones, valid")
        elif cmd == "preview":
            files = [read_facts(Path(a).read_text("utf-8")) for a in args[1:]]
            report = progress(resolved, merge_modes(resolved, files))
            for o in report["objectives"]:
                print(f"[{'x' if o['done'] else ' '}] {o['id']}: {o['label']} ({o['value']}/{o['target']})")
            for m in resolved["milestones"]:
                state = "unlocked" if m["id"] in report["milestones"] else "locked"
                print(f"milestone {m['id']} at {m['objectives']}: {state}")
        else:
            if len(args) != 2:
                print("pin needs CATALOG.json SEASONS_DIR")
                return 2
            print("pinned", pin(catalog, Path(args[1]), load_registry()))
        return 0
    if cmd == "verify" and args:
        problems = verify(Path(args[0]))
        for x in problems:
            print("error:", x)
        return 1 if problems else 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
