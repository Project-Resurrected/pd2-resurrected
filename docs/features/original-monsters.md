# Original monster art

PD2R gives some monsters new art of its own: one Blender master per monster builds both the native HD model and the
classic (Legacy) sprites, so the two renderers show the same design. The route and its commands
are the toolkit's `docs/monster-authoring.md`; this page is how PD2R uses it. Epic: [#3096](https://github.com/synpoox/pd2-resurrected/issues/3096).

## Rules

- Only new art. PD2's sprites and models set the technical contract (modes, frame counts, speeds, events, directions,
  box sizes) and nothing else: never copy, trace or rebuild them.
- Gameplay stays: keep each mode's classic frame count and COF speed and the frame events, so `animdata.d2`, AI and
  hit and cast timing do not change.
- The HD unit reuses a vanilla donor's skeleton, clip slots and state machine, read from the player's own game copy.
  No donor art is shipped.

## Source

`art/monsters/<monster>/monster.json` holds the monster config: unit and folder names, donor, classic token, every
mode's action, frame count, speed and events, and the Legacy output settings. The master `.blend` and its paint maps
sit beside it once the art is approved. The built files go into `files/data` (`hd/character/enemy/<unit>/`,
`global/monsters/<token>/`), with `manifest.json` from `author manifest` recording the toolkit commit, Blender version
and the hash of every input and output.

| Monster | Token | Donor | Status |
|-|-|-|-|
| Iskatu | `!8` | `megademon1` | original art in HD and Legacy ([#3099](https://github.com/synpoox/pd2-resurrected/issues/3099)): "deep shaman" design, every mode on PD2's timings |
| King Leoric | `!9` | `skeleton1` | original art in HD and Legacy ([#3117](https://github.com/synpoox/pd2-resurrected/issues/3117)): TRELLIS.2 parts (body, head, sword) grafted into one skull and neck, the generator's PBR baked and lifted 25%, the sword's guard and pommel moved to the concept's gold, a hand rig pass with both hands on the grip and the 8 approved clips on skeleton1's timings; master `art/monsters/leoric/leoric.blend`, steps in `src/NOTES.md` |
| Warlord of Blood | `0n` | `ancientbarb3` | [#3263](https://github.com/synpoox/pd2-resurrected/issues/3263) Black plate and gold trim, eight Legacy modes and three additional HD motions for four sequence skills. [Build notes](../../art/monsters/warlord_of_blood/src/NOTES.md) |
| Writhing Deceiver | `VI` | `clawviper1` | [#3267](https://github.com/synpoox/pd2-resurrected/issues/3267) The Broken Standard, with two independent upper claws and two lower blade grips. [Build notes](../../art/monsters/writhing_deceiver/src/NOTES.md) |

### Iskatu's source

`art/monsters/iskatu/` holds the owner's concept sheets (`ref/`), the master `iskatu.blend` (rig, LOD0 mesh and weights,
packed maps, one action per clip) and `src/`, the scripts that made it. `src/NOTES.md` lists every step, its inputs, what
failed and why. In short:

1. TripoSG (MIT, run locally) turns the front sheet into a body mesh and a crop of the side sheet into a head mesh.
2. The head is fitted to the side sheet's scale and grafted onto the body: its neck is morphed onto the body's neck and
   the two are fused by a voxel remesh.
3. The donor's bones are moved onto the mesh (`joints.py`). LOD0 is decimated to 40k triangles and weighted by bone
   heat to the moved bones only.
4. The albedo projects the concept sheets onto the mesh (depth-tested per view). Red scars are painted out and carved
   symbols are drawn on the chest and arms only. A procedural pass supplies the ivory claws and fangs, the glowing
   spines and eyes, and any texel no sheet sees.
5. The clips are keyed by `anim_bl.py` on PD2's frame counts and events.

The master in the repo leaves out the 3.2M-triangle bake source (too big for Git). `src/run_all.sh` rebuilds everything
from the grafted body mesh: master, maps, clips and checked game files.

## Build

From the toolkit root (`PYTHONPATH=.`, `ASSETKIT_CONFIG` naming a `assetkit.toml` whose `[monster3d]` points at your game
data; Blender 4.5 LTS as `BL`), with the master `iskatu.blend` modelled from `rig.blend` (step 3 of the toolkit guide),
`M=<mod>/art/monsters/iskatu` and `W` a work folder outside the repo:

```
python -m assetkit.monster3d author rig --monster $M/monster.json $W/rig.json
BL -b --factory-startup -noaudio --python assetkit/monster3d/blender/author_bl.py -- rig $W/rig.json $W/rig.blend
BL -b $M/iskatu.blend -noaudio --python assetkit/monster3d/blender/author_bl.py -- export $W/export
python -m assetkit.monster3d author hd --monster $M/monster.json $W/export $W/stage
BL -b $M/iskatu.blend -noaudio --python assetkit/monster3d/blender/author_bl.py -- render $M/monster.json $W/render --ss 2
python -m assetkit.monster3d author legacy --monster $M/monster.json $W/render $W/data
# For Iskatu's animation remaster, preserve the approved material and original hover boxes.
DATA=$M/../../../files/data
ORM=hd/character/enemy/pd2r_iskatu/iskatu_orm.texture
cp "$DATA/$ORM" "$W/stage/overlay/$ORM"
cp "$DATA/global/monsters/!8/cof/"*.cof "$W/data/global/monsters/!8/cof/"
python -m assetkit.monster3d author check --monster $M/monster.json $W/stage $W/data
python -m assetkit.monster3d author sheet --monster $M/monster.json $W/stage $W/data $W/sheet.png
python -m assetkit.monster3d author manifest --monster $M/monster.json $M/iskatu.blend $W/export $W/stage $W/data $W/manifest.json
```

Then copy the contents of `$W/stage/overlay` into `files/data` and `$W/data/global` into `files/data/global`, add the model
index records (`author index ... files/data/hd/model_lod_desc.bin`), map the monster to the unit in
`merge/monsters-hd.tsv` and `files/data/hd/character/monsters.json` (keys case-sensitive), and check every mode in
game in both renderers.

The toolkit's `examples/monster_author/proto_biped_bl.py` makes a test master on the same rig, for checking the route
without real art.
