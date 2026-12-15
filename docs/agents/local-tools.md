# Shared local tools and extracts

Machine-local builds and extracts that lanes reuse. Check here before building or extracting anything. Add a row when
you make a new reusable one. Nothing listed here goes into Git.

| Path (under `%USERPROFILE%\source\repos\`) | Holds | Made by |
|---|---|---|
| `mxl2012-d2r-71a8403\` | MIT MXL2012-D2R tools at `71a840313da4530f2bc4bf92b6513706fcf2364d` (owner-trusted; run directly, keep read-only, keep attribution) | `git clone https://github.com/Nugwa628/mxl2012-d2r` + checkout |
| `mxl2012-d2r-71a8403\build\{StormLib,CascLib}\Release\*.dll` | StormLib (MXL pin `44ebfbfc109d`) and CascLib (`38a34665624b`) DLLs; MXL tools find them with no env var; `tools/standalone_package.py` uses this StormLib | `<mxl>\tools\build_native.ps1 -Source d2r-native\src` |
| `d2r-native\src\` | StormLib and CascLib sources for rebuilds | clones of the pins above |
| `pd2-data\s14-alliance\extract\{pd2maps,pd2assets}\` | Files extracted from PD2's MPQs (DS1, DT1, palettes), in-archive paths kept | `py -3 <mxl>\tools\mpq_extract.py --any-mpq --src pd2-data\s14-alliance\<mpq> --out <dir>` |
| `d2r-extract\` | D2R 93847 CASC extract for `sprite_scene` (excel, legacy maps, palettes, `model_lod_desc.bin`, env biome/vis/light/lut) plus `filelist.txt` | `<mxl>\tools\casc_extract.py --game <slot> --out d2r-extract --set excel --set legacy-maps --prefix ...`; filelist via `tools\pd2_25d_stage.py filelist` (#2321) |
| `ds1-hd-compiler\.claude\worktrees\ds1-hd-compiler-orchestration-84b66c\` | ds1-hd-compiler at `f02a041e` (`tables.py`, `resolver.py`, `ds1.py`) | existing worktree; use read-only, never clone |
| `pd2r-25d-stage\` | #2319 2.5D test overlays and their rebuild script `l2321_build.ps1` | #2321 |

When you rebuild an extract, read from a PD2R slot (Slot2-5) or Slot1, never writing to it.
