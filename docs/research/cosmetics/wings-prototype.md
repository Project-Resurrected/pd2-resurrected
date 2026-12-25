# Wings prototype: back-mounted wings as an independent display state

Experiment for #3534 (epic #3533), feeding #3539. Tested at commit `037e702e8a975b19db9f63420ad0720c069e3b93` (PR
#3545 history) on build 3.4 (95032 data), loader 1.4.0-beta, offline single player in one disposable test slot. The
prototype code was withdrawn afterwards. No state, overlay row, HD file or console command from it remains. State 292
is not reserved.

## What the tested commit added

- State 292 `cosmeticwings`, appended after 291 `genesisfootsteps`. Its `overlay1` was a new overlay row
  `cosmetic_wings` (`Character` `common`). Its HD definition was `data/hd/overlays/common/cosmetic_wings.json`.
- A `pd2::aura::Wings` helper in `plugin/common/cosmetic_aura.h` set or cleared only that state, using the same state bit
  plus graphics flag as `aura::Apply`. It ran in the per-player sample next to `aura::Apply`, for the local player only.
  So no backlight choice (level 99, boss markers, Chronicle, Genesis) set or cleared it, and it never touched theirs.
- A developer console switch, `core-rules wings on|off`, turned it on and off. There was no save, launcher or multiplayer
  path.

## Movement check (level 99 Warlock, Hell, Rogue Encampment)

| Step | Result |
|---|---|
| `core-rules wings on`, standing | The overlay drew at the character, centred on the body. |
| Walk north-east, then turn and walk south-west | The overlay stayed centred on the character during both walks; it never lagged or stayed behind. |
| `core-rules wings off` | The overlay was gone two seconds later, in the next shot. |
| `on`, then `off`, with the level 99 backlight showing (second run) | The backlight stayed on, unchanged, through both toggles. |

An overlay state followed the unit's position while moving and turning, and it cleared correctly. **Orientation was not
proven.** The only effect that drew was round, so these shots cannot show whether a shaped effect would turn to keep
the wings on the character's back.

## Technical limitation: Tyrael's wings are not an overlay asset

The only stock wings are Tyrael's (`data/hd/character/npc/tyrael1.json`). They are built from:

- `wings.model` and `Wing_Shell.model`, skinned to `tyrael1.skeleton` and bound with a `UnitPartComponent` (`torso`);
- `vfx_tyrael_wings.particles` and `vfx_tyrael_wings_shell.particles`, loaded as `ObjectEffectDefinitionComponent`s
  that emit from the surface of those meshes.

Two overlay definitions were tried:

1. `vfx_tyrael_wings.particles` as the overlay's `VfxDefinitionComponent`. It drew, but with no host mesh the effect
   fell back to its default `fx_mesh_sphere`. The result was a white-blue sphere around the character, which is not
   usable as Wings.
2. `wings.model` and `Wing_Shell.model` with their object effects as overlay entities. Nothing drew. An overlay entity
   has no skeleton and no unit part, so the skinned mesh had nothing to bind to.

## Candidate approaches for #3539

- **Attachment:** test whether an overlay entity accepts an `EntityAttachmentDefinitionComponent` (`targetbone`, as
  Tyrael's lights use with `root`) on a player skeleton bone, such as a spine bone. If it does, an unskinned wings mesh
  attached there could turn with the facing.
- **Original shaped effect:** author an original particle effect, or an unskinned wings mesh, whose shape comes from its
  own geometry rather than from Tyrael's skinned mesh. Then repeat the movement check with a shape that shows facing,
  checking both moving and turning.

Either path needs its own display-only state, chosen when the work lands. The movement check must prove orientation
before the item ships.

## What #3539 builds

An original particle effect shaped as two wings of light (`tools/angelic_wings.py`) on overlay `angelic_wings`,
carried by display state 293 `angelicwings`.

**Earlier attachment experiment.** The first build attached the overlay entity to the `root` bone with an
`EntityAttachmentDefinitionComponent` and turned the particles with the effect's rotation (xform mask 19). In the
movement check (offline, level 99 Warlock, Rogue Encampment) no wings showed on the back: the points fell to the feet
and, after a turn, bright parallel streaks crossed the whole screen at shin height. No stock overlay uses `EntityAttachmentDefinitionComponent`: every stock use is a character's own entity or
a missile (`bind_demon_channel`, `miasma_chains` on `R_Wrist`). The bind poses are clean (`root` identity, scale 1.15
on four classes, with `helmet` upright at 5.8 to 6.8). A later world-space build also produced ground streaks,
so that symptom alone cannot identify an attachment fault.

**Facing from movement.** The overlay now has no attachment: it sits at the unit's feet at world yaw 0, as every stock
overlay. Each particle compares the effect's position (mask 17, translation only, as the stock sparks measure their
speed) with the one it saw a frame earlier. While the unit moves, that direction is its facing, and the wings go behind
it. Each particle turns towards the last walking direction at a rate that falls from root to tip, so the tips lag a
turn and settle after it, also at rest. About 2,400 particles spawn in the first 1.5 s and never die, so a long rest
loses nothing; clearing the state stops the effect and every particle goes (`hardKillOnDestroy`, and a kill when the
effect stops running). A particle that has not seen a step yet stays invisible: equipping at rest shows the wings
from the first step, never a guessed side. Turning on the spot without a step (a cast) does not turn them; no stock
effect input carries the unit's facing, and the plugin has no proven facing read. The CPU simulation checks it on 3.3
and 3.4: hidden before a step, behind after walking +x, swept back while running, tips lagging mid-turn to -z,
settled behind after 40 s, a span over 12 units, nothing left once stopped.

**Shape and motion.** Four cubic curves rise from each shoulder blade. The crest turns up, the second ribbon
reaches widest and the two lower ribbons curl down. Each carries a white core, a gold veil and a narrower strand
that winds around it. Breathing changes lift and reach. A wave bends each ribbon while a separate pulse of light
travels outwards. The tips sweep back at a run and stay at least 0.8 units above the ground.

Each particle turns through a fraction of the remaining angle to the last walking direction. That fraction falls
towards the tip. The angular calculation lets even a direct reversal settle. The effect also tracks how the facing
changes along the curve so elongated particles stay tangent to a bending ribbon through a turn. The picker uses the
same motion with a fixed facing. Its simulation checks the generated preview file for a moving crest and a pulse
that peaks at three successive points along it.

## How the client draws a state's overlay (#3603)

Static, from the 1.4.0 game image (stamp `0x69a774a9`) and the D2RCore 1.4.0 that runs with it; RVAs are the image's.

- D2RCore's two state handlers (`0x4448a0`, and its wide-state sync `0x4cadd0` for ids over 255) call D2R's client
  state-on `0x21a880(unit, state)`; its removal `0x4449c0` calls state-off `0x21ac50(unit, state)`.
- State-on sets the state bit (`0x3354c0`), then `0x21b640` reads the states.txt record (0x44 bytes: `overlay1` at +2,
  `overlay2` +4, `castoverlay` +0xa) and, for a state without a cast overlay, calls
  `0x150280(unit, overlay, 3, 0, 0, 0, 0)`. State-off takes the overlays away through `0x21b400`, which calls
  `0x152090(unit, 0, overlay)`.
- The overlays sit in a list on the unit's graphics block (unit +0x78, list +0x440: row at +4, next at +0xb0).
  `0x152650(unit, overlay)` searches it.

So a state row without an overlay is a bare marker, as 291 and 292 already were, and a plugin can add the same overlay
with the same call the state would have made. State 293 is now such a marker. `chronicle.cpp` `DrawLooks` compares the
overlay with the marker and its own check every 60 ms and calls add or remove only when they differ, so nothing is kept
per unit and a rebuilt unit, a late proof and an overlay the host sent all come right by themselves.

The names it checks are the client's own: the assign-player handler (packet `0x59`, D2RCore `0x442580` -> `0x995c0` ->
`0x34eba0`) copies the player's name to the start of its unit data, and packet `0x82`'s handler (D2RCore `0x461370` ->
`0x1cb070`) copies a town portal owner's name to the portal's unit data +0x34.

## Runtime payload checks

A fixed-facing picker and an offline simulation both showed the intended ribbons while the game showed gold
fragments near the ground. The generated CPU_VM scripts differed from stock in ways the simulation accepts.
A call could overwrite its own context register. Vector constructors and broadcasts could reuse an input as their
output, and selects could reuse the mask. The compiler also appended an extra unnamed external after `EffectID`,
and the evolve script stored the change in yaw in a stream still declared read-only.

The generator now separates those registers, puts constant multipliers second, keeps the stock external terminator
and marks stream 7 read/write. It transforms the complete point into the billboard position input with mask 17.
The tests inspect both serialized variants and simulate the moving effect from a nonzero world position.
The new particle filename makes a cached copy of the old payload insufficient for the development install.

The next game check showed ribbons, but a bright gold reflection extended from the feet across stairs and onto
lower ground. It persisted with Wings alone and disappeared with Backlight alone. The graph still spawned the
Chronicle Light layer. Its scripts allocated two world lights with ranges of 40 and 20 despite both renderers
being disabled. The generator now disconnects the initial and teleport events from that layer on every platform.
The runtime and picker simulations check for zero light calls. Ribbon brightness still comes from the billboards.

The front view also showed a gap above the shoulders. The roots now sit 0.36 units to either side and 0.56 behind
the torso at heights of 4.62 to 4.80. The curve still scales to 65% about each root. The simulation checks the
front projection at 30 degrees and samples the picker endpoints separately.

Verify the installed particle hash against the generator output before testing. The filename has stayed the same
since the bytecode fix. Compare Wings alone, Backlight alone and both together on reflective stairs. Check the
lower ground beyond the wall for a beam on equip, reload, movement and teleport. Inspect the roots from both
sides through turns and at rest. Removing Wings should leave Backlight unchanged.
