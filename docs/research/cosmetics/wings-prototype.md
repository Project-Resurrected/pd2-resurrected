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

Both candidates together: an original particle effect shaped as two feathered wings (`tools/angelic_wings.py`), placed
in its own local frame (+z is the face, so the wings sit at -z, 4.4 to 7.2 units up), on overlay `angelic_wings`, whose
entity attaches to the `root` bone with an `EntityAttachmentDefinitionComponent`. `root` is one of five bones every
class skeleton shares. Particles convert local to world with translation and rotation, so they turn with the frame in
the CPU simulation. Display state 293 `angelicwings` carries the overlay. Whether the overlay honours the attachment in
game is the open question for the movement check; if it does not, the wings face one way and the check fails.
