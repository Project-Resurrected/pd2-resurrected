# River of Blood, Temple of the Triune and Sewers of Harrogath

The HD overlay uses the installed floor variants and the original DS1 layer order.
It adds model entities above the painted art. It leaves the floor models, DS1s,
collision and entrances in place. Each module includes its DS1s in the cache key.

## Selecting the surface

- [Blood](../../../tools/native_liquid_blood.py) uses the Travincal blood plane
  from `mephcomp.json`. Its material has a constant current and no flow texture.
  Travincal 46.0, 46.30 and 46.31 are open pools. On 46.1 each skeleton cuts a
  hole in the surface. Only connected dark reds qualify on mixed rims and
  terraces. Bloodstains on paving and steps stay still. At Temple cells
  (44, 15) and (45, 16), tiles 48.22 and 48.18 have separate stains on the
  circular steps. The final material excludes all 111 and 258 stain samples
  respectively and covers 1,232 and 1,194 adjacent moat samples.
- [Sewers](../../../tools/native_liquid_sewers.py) uses the Act III sewerEW
  material with a flow texture generated for each layout. The basin pigment
  also occurs in arch shadows, so 45.1 and 45.3 stay dry. On 45.16 the water
  flows over dark shadows. Grouping nearby weed highlights into cutouts
  keeps the mesh within 16-bit indices.
  The upper layer's opaque pixels mask out boats and debris. Padding that
  mask before tracing the water keeps the eased contour off all 191 boat
  placements above water across the three layouts.

## Offline checks

The table uses PD2R level IDs. The counts come from the 1x floor atlases and
installed floor geometry before writing models. Each cell contributes up to
16 wet samples on a 4 by 4 grid. The last column counts unique vertices in the
largest 64 by 64 cell block, with a limit of 65,535.

| Level | Layout | Wet samples | Blocks | Peak vertices |
| --- | --- | ---: | ---: | ---: |
| 176 | riverofblood | 258,028 | 12 | 30,228 |
| 176 | riverofblood2 | 258,022 | 12 | 30,228 |
| 176 | riverofblood3 | 371,653 | 12 | 29,678 |
| 176 | riverofblood4 | 365,122 | 12 | 29,614 |
| 228 | lucionvault | 27,418 | 1 | 4,936 |
| 173 | sewermap1 | 178,234 | 8 | 62,060 |
| 173 | sewermap2 | 204,227 | 7 | 64,938 |
| 173 | sewermap3 | 200,188 | 7 | 63,590 |

All floor chunks in these presets have entity height zero. Within each block
they share a quantization scale. At block boundaries the far edge rounds up
and the next block starts at zero. If a future export splits the floor across
heights, check projected joins between bands before accepting it. No cell
has two visible wet layers. In riverofblood4 at (180, 59) the upper 48.3
tile hides all the water on the lower 48.1 tile.

StormLib measured a packed increase of 5,696,134 bytes for blood and
8,750,058 bytes for sewers, each against the corresponding painted files
and an empty initial loader record list. These are changed-file estimates.

Run `python -m unittest tools.tests.test_native_liquid_blood_sewers` for the
[mask and preset checks](../../../tools/tests/test_native_liquid_blood_sewers.py).
In game, check motion and lighting at the moat stairs, exposed bones, boats
and masonry. The offline viewer approximates scene lighting and reflections.
