# 2.5D map cache: fine code keys (#2505)

`tools/pd2_25d_install.py` caches each map's four steps (stage 1x, upscale, stage 4x, light + verify) under
`CACHE/maps/<key>` (#2459, #2463). Before #2505 a step's key held the whole file of its tool and of every `pd2_25d_*`
module it imports, and the installed tree's key held every `pd2_25d_*.py`. So:

- an edit to `pd2_25d_light.py` re-keyed stage 1x of all 132 maps (the stage imports `model_class` from it), and with it
  stage 4x and light;
- a comment, a docstring or a function no step runs re-keyed every map of that step;
- an edit to `pd2_25d_automap.py` (it builds no image) re-keyed the installed tree.

## What the fine keys change (the default since #2505's follow-up; `PD2R_25D_FINE_KEYS=0` rolls back)

`code_used(tool)` starts at the tool's `if __name__ == "__main__"` block and follows, by name, every top-level def,
class and assignment of a `tools/` module that reached code names (`H.draw`, `from M import x`, a bare name), plus each
reached module's import-time statements. Each is hashed as its AST without docstrings, and the key also holds the
Python minor version (`"python": "3.13"`): `ast.dump` output differs between versions, so a lane on another Python
misses instead of hitting an entry keyed by a different dump. `code_of` returns it unless `PD2R_25D_FINE_KEYS=0`; the
installed key then holds `code_used` of install and the three step tools instead of every file. A unit test pins the
key output of a fixture on 3.13: a change to it re-keys every map on purpose.

Limits:
- a name read by string (`getattr(module, "x")`) is not followed (none of the step tools does this);
- a top-level assignment that no reached code names is not keyed, even when its right side has side effects (it runs
  on import);
- toolkit and MXL code are keyed as before (MXL by its pinned files, the toolkit not at all).

## What a key holds (#3629)

Only what can change a map's image or light. No table of `files/data` is hashed: `maps()` turns the level, preset and type
rows into the map's own values, and MXL's build of a DS1 file reads no other table row.

| Key | From `files/data` | From D2R |
|---|---|---|
| Stage 1x | the map's DS1 and PD2 tile files | its tile, palette, biome and vis files, the LOD table and donors, `objpreset.txt` (Fog objects) |
| Light | the DS1, its level's Intensity, Red, Green and Blue | its files, `levels.txt` (stock light), `objects.txt` and `objpreset.txt` (lamps) |
| Installed tree | every map's DS1, tile files and level light | the game build |

The light key also holds the `tools/data/pd2_25d_lamps` rows of the objects and monsters the DS1 places. The tree key holds the
light overrides, the art manifest and the code that writes images (`IMAGE_CODE`), not install's key, prune or link code.
`model_lod_desc.bin` is checked for the maps' own models, so a new monster model leaves the tree valid.

`tools/data/pd2_25d_moved_keys.json` maps each new key to the one its content was already cached under, so the change built
nothing. A real change to a map gives a key the file does not list. The pairs come in four kinds
(stage, light, tree, bin). `test_moved_25d_keys` fails for each kind whose keys moved on. Remake only that kind with
`tools/moved_25d_keys.py pair` when its output stays the same, or `drop` only that kind when its output changed.

## Measured (2026-12-03, `migration/loader-1.4.0` at cbe14c69)

| | current keys | fine keys |
|---|---|---|
| Hashing the code keys of 132 maps x 3 steps | 4.48 s | 0.21 s (each source parsed once per process) |
| Stage 1x re-keys, 26 pipeline commits on the 2.5D branch (c0cbfd96..b69488e5) | 4 | 3 (f37fba42 edited light only) |
| Installed-tree re-keys, 38 commits c0cbfd96..migration head | 10 | 9 (53104f68, automap only) |

Each stage 1x re-key is 132 rebuilds of stage 1x, stage 4x and light (upscale hits when the 1x atlases are unchanged).

## The one-time re-key

Turning the variable on changes every key once: every map's four steps miss on the first build (the upscale's
Real-ESRGAN tile cache still hits, so no GPU drawing unless the atlases changed) and a new installed tree is published.
Measured clean CPU time per map: 9 s (djinnsdomainboss) to 60 s (shadowsofwestmarchv1); the outputs were byte-identical
to the cached ones (tree sha of every step). The old entries stay until pruned (#2506).

The owner approved it; the fine keys are the default. Rollback: set `PD2R_25D_FINE_KEYS=0` for every lane and install
that shares `PD2R_25D_CACHE` (whole-file keys, as before #2505). `prune_25d_cache.py` keeps the entries of both.
