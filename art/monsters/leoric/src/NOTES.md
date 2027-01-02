# King Leoric (#3117): how the shipped master was made

The shipped master is `../leoric.blend` (the run's `master.rig.blend`, stripped with `strip_bl.py`: maps packed,
compressed). Everything in `files/data` for Leoric was exported from it with `final.sh`.

The first model (TripoSG, voxel remesh, concept projection, repainted) was scrapped before it shipped; its scripts are
removed (Git history before #3137 has them). `approval.log` and `brief.md` are from the concept approval and still apply.

## Re-export (from Git)

`sh final.sh <out>` (Windows, `py` launcher) with `TK` (toolkit at the pinned `toolkit.version`), `BLENDER` (4.5) and `ASSETKIT_CONFIG` (an
`assetkit.toml` whose `[monster3d] d2r_data` holds the donor `skeleton1`'s files): HD export, `author hd`, Legacy render
(`--ss 2`), `author legacy`, `author check`. Copy `<out>/stage/overlay` and `<out>/data` into `files/data`.
`../manifest.json` lists every output with its hash (its `master.blend` input is `leoric.blend`; the key is the
toolkit's name for the master). A re-export from `leoric.blend` at toolkit `dd1f4f3` gave the same bytes for all 36
shipped files (21 HD, 15 Legacy) (checked in #3137). `author legacy` also writes `data/legacy_<monster>.json`, a build note that is not
shipped: leave it out of `files/data`.

`skills` in `../monster.json` (#4056) gives the one sequence state of `skeleton1` to MonCharge (486): the walk clip, repeated,
as D2R's Duriel charges. Only the state machine was written again for it, with the toolkit's `bind_states`.

## Remake (`remake/`, from the run folder; not replayable from Git alone)

`remake/provenance.md` is the full record. The chain needs the generator outputs (about 1.5 GB of meshes and
textures) and the first model's animated master (`master.polish.blend`), which stay in the run folder. Scripts read the
run folder from `LEORIC_WORK`, the generator install from `M3D_TOOLS` (TRELLIS.2 repo, weights and its venv) and
the toolkit from `TK`. The bakes use Cycles on an NVIDIA GPU (OptiX); `xatlas_run.py` runs in `XATLAS_PYTHON`, a Python with xatlas. Each script's docstring gives its arguments;
the bake and calibration scripts (step 4) were run one by one in that order.

1. Generator: TRELLIS.2-4B (MIT), 1536 cascade, with its own PBR. `prep.py` crops the concept front (sword masked
   out) and the head close-up; `trellis_run.py` makes body, head and sword. `icp.py` and `icp_head.py` align body and
   head to the approved rig's frame (`tb_xf.npz`, `th_xf.npz`; the head is seated 0.25 lower than the ICP result
   `th_xf.v1.npz`). `posefit.py` fits the right-arm pose of the old rig to the concept pose (`pose_p.npy`).
2. Parts and graft: `build1_bl.py` (run by `stage1.sh`) cuts the body's own skull, jaw, neck top and hair, and the
   head close-up's pauldron bits, decimates to game meshes (body 28,000, head 10,500 tris), unwraps with
   `xatlas_run.py` and bakes normal and AO; `posbake_bl.py` bakes object-space position (`bake/<set>_pos.npy`, read by
   `cranium.py`). One skull, one neck.
3. Sword: `sword2_bl.py` frames the TRELLIS.2 sword; `swordmask_bl.py`, `sword2/recolour.py` and
   `sword2/swordapply_bl.py` shift only the guard and pommel toward the concept's bronze-gold; `swordlo_bl.py` makes
   the 1,500-tri game sword and bakes it from the raw mesh.
4. Bake and look, in this order (file handoffs by hand, as on the run):
   - `colbake_bl.py` bakes albedo through emission (Cycles' diffuse pass darkens metal) to `bake/<set>_col.png`
     (the sword's to `sword2/bake/`); `rmbake_bl.py` bakes roughness and metal to `bake/<set>_rough.png`, `_metal.png`;
     `aobake_bl.py` (run by `stage1.sh`) bakes AO.
   - Copy `bake/body_col.png` and the sword's `_col.png` to `final/<set>_albedo.base.png`, `bake/head_col.png` to
     `final/head_albedo.gen.png`, and each `bake/<set>_nrm.png` to `final/<set>_normal.png`.
   - `cranium.py` tones the cranium inside the crown: `final/head_albedo.gen.png` to `final/head_albedo.base.png`.
   - `calib_orm.py` pulls ORM into D2R's ranges (skeleton1, mummy1, megademon1) from the AO, rough and metal bakes,
     gating metal by the base albedo: `final/<set>_orm.png`.
   - `lift.py`, the owner-approved 25% albedo lift: `final/<set>_albedo.base.png` to `final/<set>_albedo.png`. Do not
     lift again.
5. Skin: `chain2.sh` runs `build2_bl.py` (the new mesh into the approved rig by inverse skinning, the sword rigid on
   `R_Wrist`) and `islands_bl.py` (islands under 200 faces removed), giving `master.remake.blend`.

## Rig pass 2 (`rig2/`)

`rig2/rig.sh` turns `master.remake.blend` into the shipped master. The look is unchanged; the rig and clips were
remade to fix 8 rig faults. `meas_bl.py` first labels the mesh islands (`islands.npy`: 0 body, 1 head, 2 sword),
which `fix_bl.py` reads.

1. `fix_bl.py` (`LEO_SMOOTH=30`): weights and the sword seat. The sword's grip axis is seated through the right fist's
   finger curl. The robe is taken off `L_Clavicle`; the sleeves, both forearms and the fists are rigid envelopes on
   their own vertices; 30 smoothing passes. The skirt panels go on the cloth chain, blended off the thigh and calf. A
   sheet of sliver faces below the right elbow (the "beak") is cut. (`seat_bl.py` and `sword_bl.py` were the probes
   for the seat; `fix_bl.py` holds the result.)
2. `polish2_bl.py` (`LEO_RPDOWN=0.5`): the 8 approved clips re-applied from `motion.py` (with `../common_arm.py`), same
   motion and COF timing. Both hands are on the grip: the left hand is solved where the right fist really is
   (`hands.json`, `lc.txt`), its wrist roll moved into the forearm roll. The right shoulder is lowered. Cloth springs
   are soft-clamped (tanh, 35°) with a per-clip gain so no panel passes 45°; the tabard's hang scales with how upright
   the torso is. In DT and DD a knee that would sink below the ground is straightened toward the foot.
3. Checks: `fidelity gripframes` (thumb 20.2° in every frame of every clip, off hand 0.0 from the axis:
   `gripframes12.json`), `fidelity grip` (`grip12.json`), `stretchloc_bl.py` (worst excess A1 101.6), `fidelity
   headcheck` 0.016 (limit 0.02), `fidelity lumcmp` vs skeleton1 x0.89, `author check` all modes agree. Every frame of
   every clip at facings 0/16/40 was reviewed at full size (`prev.sh`, `review.py`).

## Gameplay

The skeleton summon is removed on the owner's order (`monstats.txt` Skill1, Sk1mode and Sk1lvl cleared).
