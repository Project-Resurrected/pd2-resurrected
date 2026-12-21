# Wings prototype: back-mounted wings as an independent display state

Research for #3534 (epic #3533). Build 3.4 (95032 data), loader 1.4.0-beta, offline single player, one disposable slot.

## What the prototype adds

- State 292 `cosmeticwings` (PD2R id, appended after 291 `genesisfootsteps`), whose `overlay1` is the new overlay row
  `cosmetic_wings` (`Character` `common`, so the HD definition is `data/hd/overlays/common/cosmetic_wings.json`).
- `pd2::aura::Wings` (`plugin/common/cosmetic_aura.h`) sets or clears only that state, through the same
  state bit plus graphics flag `Apply` uses. It runs in the per-player sample next to `aura::Apply`, for the local
  player only, so no backlight choice (`MaxLevel`, boss markers, Chronicle, Genesis) sets or clears it, and it never
  touches theirs.
- Dev switch: console `core-rules wings on|off` (off at start). No save, launcher or multiplayer path yet.

## Movement check (Slot4, level 99 Warlock, Hell, Rogue Encampment)

| Step | Result |
|---|---|
| `core-rules wings on`, standing | The overlay draws at the character, centred on the body. |
| Walk north-east, then turn and walk south-west | The overlay stays centred on the character during both walks; it never lags or stays behind. |
| `core-rules wings off` | The overlay is gone two seconds later, in the next shot. |
| `core-rules wings on`, then `off`, with the level 99 backlight showing (second run) | The backlight stayed on, unchanged, through both toggles. |

So an overlay state follows the unit's position while moving and turning, and clears correctly.

## Technical limitation: Tyrael's wings are not an overlay asset

The only stock wings are Tyrael's (`data/hd/character/npc/tyrael1.json`). They are built from:

- `wings.model` and `Wing_Shell.model`, skinned to `tyrael1.skeleton` and bound with a `UnitPartComponent` (`torso`);
- `vfx_tyrael_wings.particles` and `vfx_tyrael_wings_shell.particles`, loaded as `ObjectEffectDefinitionComponent`s
  that emit from the surface of those meshes.

Tried in the overlay definition:

1. `vfx_tyrael_wings.particles` as the overlay's `VfxDefinitionComponent` (committed): it renders, but with no host mesh
   the effect falls back to its default `fx_mesh_sphere`, a white-blue sphere around the character. Its position follows
   the player; a sphere cannot show whether a shape would turn with the facing.
2. `wings.model` / `Wing_Shell.model` with their object effects as overlay entities (tested, not committed): nothing
   draws. An overlay entity has no skeleton and no unit part, so the skinned mesh has nothing to bind to.

Back-mounted wings that turn with the character therefore need either a purpose-built **unskinned** wings mesh (or a
particle that emits wing shapes from its own geometry) in the overlay, or an attachment to a player bone. Whether an
overlay entity accepts an `EntityAttachmentDefinitionComponent` (`targetbone`, as Tyrael's lights use with `root`) on a
player skeleton bone is the next thing to test; it decides if a static mesh can turn with the facing.
