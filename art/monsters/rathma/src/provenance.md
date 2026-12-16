# Bone form and clone rebuild (#3456)

The upright torso and reweighted arms support native Mephisto motion with mirrored
Vampire1 clavicle through wrist on A1, hit and knockback. Fingers retain their
Mephisto source. Vampire1 supplies death and dead. A1 adds a spine drive and bent
lead claw at frame 4. S1 uses attack2 with a frame 6 release. S2 and S3 use cast
with different fitted gestures on frame 5. The S3 press lands at waist height.
The separate attack2 and cast actions are archived but unbound. Both bone IDs
use the same 17 states and 289 transitions. See motion.json for exact sources
and the approved motion sample index.

The owner approved the motion reel before export. Independent technical and frame
inspection covered the fitted master. The maximum world matrix component differences
on decoded HD endpoints were 0.00045 for neutral, 0.00448 for walk and 0.00071 from
death frame 19 to dead. Dead is static. All twelve durations match the previous archive.
Both hand effects hash to 6c334d9c4cb3b2cada161317efea219bedf2ca3a3c2ee58f53037bda8cad6922.
The skin maps are unchanged. The figure glow mask removes the painted blue hand
light and separate particles follow the wrists.

Legacy used 888 new frames at twice classic resolution. The spectral pass includes
raised pins in its crop. The wider corpse fits the 288 by 320 canvas. After locking
DD to decoded DT19, the two agree at every indexed pixel in eight directions.
The sampled Legacy blue ramp disappears by death frame 12 and remains absent in DD.
These are offline checks. See NOTES.md for reproduction and runtime checks.

## Original production record

# Rathma | concept round 1 | 2026-12-12

Original designs from the owner brief in ORCHESTRATOR.md. Codex Astra 6.3 Medium concept author, OpenAI ImageGen through AssetKit codex. No PD2 art, character reference, or extracted mesh used as image input. No game files shipped. Toolkit main 1d5a6a644bd3a5fdcf3d38167e74d6e7bd7e299a. From the toolkit root set PYTHONPATH=. and ASSETKIT_CONFIG=C:/pd2r-cache/monster3d/assetkit.toml. Work is C:/pd2r-cache/monster3d/rathma.

## Technical evidence

- python -m assetkit.monster3d gen doctor reported selected codex and trellis2 usable. No mesh generation attempted.
- python -m assetkit.monster3d author run C:/pd2r-cache/monster3d/rathma --only spec generated monster.json. Both exact-case IDs use MonStatsEx rathma, token $1. Original two-layer COFs, eight directions, hth, from project alone. Verified raw header and event bytes independently against every active spec entry. Zero-based frame -> event.
- NU and WL 16/256. A1 16/256 4->1. S1 16/256 6->2. S2 16/256 5->2. S3 10/256 5->2. DT 20/150. DD 1/256. No other events. GH 4/256 no events exists but mGH off. SQ enabled as sequence alias without independent COF. No new modes.
- python -m assetkit.monster3d donor_advisor --root C:/pd2r-cache/monster3d/cache/casc/95032 --requirements C:/pd2r-cache/monster3d/rathma/monster.json --chain arm=2 --chain axial=1 vampire1 mephisto nihlathakboss wraith1 willowisp1 councilmember1 summoner radament
- donors.json contains full inventories. Mephisto has two arms, central spine, no leg chains, native floating motion, all active hth bindings, 12 clips, 6 spare slots. S1-S3 need authored actions in spare slots. Inspect additive state references and keep gethit available for knockback. LOD 4 needs an earlier body template. Recheck fit, motion and scale on rig. Radament covers slots but has leg-driven locomotion. Vampire1 floats but is one slot short, as are councilmember1 and summoner. Local extract lacked nihlathakboss and wraith1 unit JSONs and willowisp1 rig, states and animation. No conclusion about missing candidates.

## Artwork

Each directions/dirN/front_clean.png was generated first. Both hero_3q.png and gameplay_iso.png used only their matching front via --ref. Each .png.json records prompt, reference paths, worker thread, seed hint and SHA-256. Replay with python -m assetkit.monster3d gen image "<prompt from sidecar>" <new-output.png> [--ref <matching front>]. Generation is stochastic. Rebuild the comparison with python C:/pd2r-cache/monster3d/rathma/src/rathma_comparison.py. The PIL layout checks all nine hashes, trims empty lateral margins on the displayed fronts and preserves the source files.

Visually inspected nine images and comparison. The Nave has the most literal cathedral profile, tapering lancets and tiny tip flames. Show organic vertebral roots in rear study to avoid an equipment read. The Votive has the clearest face framing and broken oval at distance. Keep arcs anchored well below the head. The Taproot has the strongest asymmetry and broadest cloth motion, with more potential for cloth intersections. Keep coiling ribbons visibly fabric. Fire accents stay separate in all designs. Isometrics are generated design studies, not measured renders or game captures.

## Round 2 refined directions | 2026-12-12

Codex Astra 6.3 Medium with OpenAI ImageGen through the AssetKit codex adapter at the same verified toolkit commit. Existing spec unchanged. The owner requested the exposed torso and fragmented robe of Round 1 C, the hair of B and substantially stronger blue shoulder and back fire.

For each directions_r2/optA, optB and optC, front_clean.png used directions/dir3/front_clean.png for the body and directions/dir2/hero_3q.png for hair and face. hero_3q.png used its matching new front. first_iso.png used that front and hero. The first revision used --init first_iso.png to raise and rotate the camera and adjust framing. This became A gameplay_iso.png and B/C angled_iso.png. B/C gameplay_iso.png used --init angled_iso.png --ref hero_3q.png to restore stronger fire on B and eliminate a stray arm on C. All inputs were original concept art. Replay from toolkit root with ASSETKIT_CONFIG=C:/pd2r-cache/monster3d/assetkit.toml and python -m assetkit.monster3d gen image "<prompt>" <new.png> --ref <first> [--ref <second>]. Each .png.json preserves exact prompt, ordered references, seed hint, worker ID and SHA-256. Generation is stochastic. Run python C:/pd2r-cache/monster3d/rathma/src/rathma_comparison_r2.py to verify hashes and rebuild the labeled comparison.

Visually reviewed all nine images. A has five stepped lancets and rising fire. B wraps a broken double crescent in curling blue flame. C carries the widest porous forked crest and lateral surges. Preserve the higher viewer-left spire on A or higher viewer-right growth on B and C in front views. Keep the hair clear of the chest and separate the fire from the physical form. Use the clean front as the geometry reference. The isometrics are generated scale studies. In C the far fork overlaps the hair in projection. Keep the root visibly behind the shoulder and check head clearance in all facings. Measured native comparison remains due after selection. No concept approval or production work.


## Round 3 | Refined Option A | 2026-12-12

Codex Astra 6.3 Medium and OpenAI ImageGen via AssetKit codex, toolkit 1d5a6a644bd3a5fdcf3d38167e74d6e7bd7e299a. Work in directions_r3/optA_refined. Replay from toolkit root with the environment above using python -m assetkit.monster3d gen image "<prompt from sidecar>" <new.png> --init <refs[0]> [--ref <refs[1]>]. The PNG sidecars record the exact prompts, ordered inputs, worker IDs, seed hints and SHA-256 hashes. Results are stochastic.

- front_clean used the Round 2 optA clean front as init and the supplied Votive attachment as the belt and robe reference (SHA-256 01c36cd4172bfd661b42f81ac7d6af68ee3ff0ff1f5b948c1da71f4f1d6c5011).
- hero_3q and first_iso used the respective Round 2 optA hero and gameplay views as init with the new front as reference. The first isometric skirt faced too far forward. Revised gameplay_iso with --init first_iso.png to turn the garment and pull the camera back.
- Rebuild directions_r3/optA_refined_sheet.png with python C:/pd2r-cache/monster3d/rathma/src/rathma_comparison_r3.py. The layout verifies all three final hashes before placing the views.

Inspected the three views. Use the clean front for physical detail. Five stepped bone spires rise highest on the figure's right. Keep the tattered drape on that side, ribs exposed, three vials on the girdle and broad embroidered tiers falling into a single suspended point. No curling streamers. Fire reaches the hero frame's upper edge. The isometric is a generated readability study. Native scale comparison remains pending.

## Final concept pack | 2026-12-12

Owner selected Refined Option A. Only the orchestrator records approval. Codex Astra 6.3 Medium, ImageGen via AssetKit codex. Shared toolkit HEAD ae3aee572c96a3d24840dd66d3beabfbf6aaa1ec at execution. git diff against requested 1d5a6a644bd3a5fdcf3d38167e74d6e7bd7e299a was empty for assetkit/monster3d, assetkit/view and the toolkit authoring guide. Selected codex and trellis2 usable in gen doctor. Updated brief with the approved split, crest, fire and gestures. Ran python -m assetkit.monster3d author run C:/pd2r-cache/monster3d/rathma --only spec successfully.

Copied front_clean and hero_3q byte for byte with original sidecars. New generated art uses only approved original concept inputs and their derived views. From toolkit root set ASSETKIT_CONFIG as above and PYTHONPATH=. Replay new art with python -m assetkit.monster3d gen image "<prompt>" <fresh.png> and one --ref per ordered sidecar input. Rebuild side first, then src/final_gen.py for remaining views in a fresh pack. Stochastic results. pose_s2 duplicates pose_cast for mode lookup. Capture comparison only with python -m assetkit.view render hd/character/enemy/mephisto.json --root C:/pd2r-cache/monster3d/cache/casc/95032 --mode nu --scale 1 --size 640x640 --facings 1 --out C:/pd2r-cache/monster3d/rathma/src/native640. Default canvas clipped the tips. Final metrics 251 px. Run src/final_sheets.py to lay out the approved detail crops, art-directed palette, annotated VFX pair and readability sheet. The 112 px isometric envelope is a projection target from gameplay_iso, separate from the 251 px measured donor. No in-game measurement claimed.

Inspected the turnaround, detail plates, hero, poses and sheets by eye. Normalizing spire to hem resolves framing differences. Anatomical right carries both tallest pinnacle and wrap. Profile overlaps the arches. Rear reveals the roots. Kept full skirt and three pendants. Spaced the 4x comparison away from the 3x front after layout review. Pose studies direct gesture only. Keep the approved geometry in motion.

### back.png

SHA-256 0cf20d081a68af9328a2ae77543f24838072849f1c63f98f1cc9057d278b01b3

Turn figure 180 degrees to exact straight orthographic BACK. Viewer RIGHT is tallest lancet and tattered mantle, viewer left bare. Vertebral ridge branching naturally into scapular buttresses supporting bone arches behind hair. Do not show face, chest or front vials. Rear belt and layered embroidered back panels. Match the front exactly, same orthographic scale and A pose, head 25 percent down, belt halfway, single suspended point at bottom. Whole figure centered with margin. Five connected arched bone lancets in one plane behind shoulders, tallest on his anatomical RIGHT descending to his left. Same tattered wrap on anatomical RIGHT only. Clavicle length wavy silver hair. Long charcoal embroidered skirt with broad overlapping scalloped tiers, no streamers. Identical original character, realistic sculpt with finely weathered surface detail, light grey plain background. No flames, effects, ground, shadows, text or other figures.

### front.png

SHA-256 8e99c8634a5532d387d2a4c03e69fc10174b224779db917fd3f25588b1d86848

Edit FIRST image. Replace everything from the belt down with the SECOND image's exact belt and long, cohesive hanging charcoal ceremonial skirt. Ornate antiqued silver and pale aged gold linked waist girdle with THREE pendant reliquary vials, longest at center. Broad overlapping side panels, stacked pointed embroidered front panels, scalloped tiers and worn brocade borders. Full continuous cloth silhouette narrowing to a gently frayed central point, floating above ground. Completely eliminate all curling tails, streamers and ribbons. No feet. Ignore second image above waist. Preserve first image from waist up precisely: five connected openwork bone cathedral lancets stepping down from tallest at viewer left to shortest at right, long silver-white hair, ancient gaunt human face, blue eyes, bare sternum and ribs, tattered pinned drape on viewer left shoulder only, opposite shoulder bare and both long arms and empty hands. Maintain straight-on orthographic A pose, full body centered on plain light gray. No fire, no aura, no ground, no shadows, no text. Detailed realistic 3D physical reconstruction reference. Keep original height and proportions.

### hands.png

SHA-256 491d354df4d20e45326f504ac930e1c3f2fafc2077c1441e0ea5d576752dcf26

Anatomical detail plate. Show ONLY two separate matching emaciated forearms from elbow to fingertips, side by side pointing down. One palm view and one dorsal view. Long bony fingers slightly spread, four fingers and ONE thumb per hand, natural joints and nails, protruding ulna, parchment skin and tendon detail. No jewelry or sleeves. Identical original character, realistic sculpt with finely weathered surface detail, light grey plain background. No flames, effects, ground, shadows, text or other figures.

### head.png

SHA-256 b1b9530dedb6ecee1050fbfd78ece4b29b0ee73a2910053a0a2e2d48b6060fed

Tight portrait study of only the head and neck, slight three-quarter near frontal. Fill frame with his gaunt elderly human face, weathered ashen skin stretched across cheekbones, thin closed lips, sunken ice blue luminous eyes, flowing silver white waves down past neck. No spires or clothing, isolate for reconstruction. Identical original character, realistic sculpt with finely weathered surface detail, light grey plain background. No flames, effects, ground, shadows, text or other figures.

### hero_vfx.png

SHA-256 02c77a6219b77112e66521f0301f162148b98616be8ca8fc0155f26885f2ec84

Edit FIRST image, replacing ONLY the belt and entire lower garment with the exact NEW physical design of the SECOND image. Preserve FIRST image camera, pose, framing, background, all anatomy above waist, long silver-white hair, exposed ribs, one pinned ragged shoulder drape, stepped openwork bone cathedral spires tallest on his anatomical right, vivid rich spectral blue fire engulfing spires, back and both shoulders, softer wisps on empty hands and hem. Below waist match second reference: antiqued metal girdle with THREE hanging vial reliquaries, longest centered. Continuous broad charcoal bell of heavy embroidered overlapping tiered scalloped panels ending in one frayed central point suspended cleanly above floor. Remove ALL curling ribbon tails and streamers. No feet. Full length gothic three-quarter hero portrait in dark cathedral, chin raised, one open hand raised, other lowered. Retain five descending lancets tallest viewer left. Include all fire tips and air gap beneath robe. No text.

### materials.png

SHA-256 9417acb5d0f1ead8fd4caa09c71a480783808d75eab3cd541c84adadb83ccd1b

Approved detail crops and art-directed sRGB swatches for four material families.

### pose_a1.png

SHA-256 be0948cd9b961381ca35ec6faff0ab1d545ac580eb4067e2ad0f8b502300e406

Attack release frame four. Sharp forward pitch, right shoulder drives low, bent elbow snaps open into a short forward claw swipe at chest level, fingers hooked downward, opposite arm trailing backward, cloth lags behind. Whole original figure centered with space above fire and below pointed hem. Dynamic three-quarter from slightly above, deep slate background. Match front anatomy, five linked stepped bone spires highest on his right behind silver hair, ragged right mantle, bare ribs, 3 vials, continuous pointed brocade skirt, empty hands. Match second image intense blue fire flowing up back, spires and shoulders, smaller wisps around hands. No text, props, feet, other figures or ground effects.

### pose_cast.png

SHA-256 82db42e864914e6ee3a91ae64bffefa9f29603d534fa3e056c65b4d3d544e653

Radial commanding spell release frame five, both arms raised wide in a symmetrical high V, palms open to sky, fingers spread, chest expanded, head tipped back, surging blue energy from both hands. Whole original figure centered with space above fire and below pointed hem. Dynamic three-quarter from slightly above, deep slate background. Match front anatomy, five linked stepped bone spires highest on his right behind silver hair, ragged right mantle, bare ribs, 3 vials, continuous pointed brocade skirt, empty hands. Match second image intense blue fire flowing up back, spires and shoulders, smaller wisps around hands. No text, props, feet, other figures or ground effects.

### pose_idle.png

SHA-256 912bb56e1f10feddbbb78120e052509d9d97a15ffddcf829f58e7fc7ae0e0c57

Levitating neutral idle, erect poised stillness, relaxed shoulders, chin level, both arms hanging loosely with hands beside hips, palms inward, flame drifting straight upward. Whole original figure centered with space above fire and below pointed hem. Dynamic three-quarter from slightly above, deep slate background. Match front anatomy, five linked stepped bone spires highest on his right behind silver hair, ragged right mantle, bare ribs, 3 vials, continuous pointed brocade skirt, empty hands. Match second image intense blue fire flowing up back, spires and shoulders, smaller wisps around hands. No text, props, feet, other figures or ground effects.

### pose_s1.png

SHA-256 7ee16d21c31f620eb5e076e6ba9543f837f32da43fa24ec16762e6d062f1521f

Directional spell release frame six. Strong torso twist, fully straighten RIGHT arm at shoulder height toward screen left, flat vertical palm drives out, fingers pointing upward, left hand drawn back by chest. Blue power surging around leading palm. Whole original figure centered with space above fire and below pointed hem. Dynamic three-quarter from slightly above, deep slate background. Match front anatomy, five linked stepped bone spires highest on his right behind silver hair, ragged right mantle, bare ribs, 3 vials, continuous pointed brocade skirt, empty hands. Match second image intense blue fire flowing up back, spires and shoulders, smaller wisps around hands. No text, props, feet, other figures or ground effects.

### pose_s2.png

SHA-256 82db42e864914e6ee3a91ae64bffefa9f29603d534fa3e056c65b4d3d544e653

Radial commanding spell release frame five, both arms raised wide in a symmetrical high V, palms open to sky, fingers spread, chest expanded, head tipped back, surging blue energy from both hands. Whole original figure centered with space above fire and below pointed hem. Dynamic three-quarter from slightly above, deep slate background. Match front anatomy, five linked stepped bone spires highest on his right behind silver hair, ragged right mantle, bare ribs, 3 vials, continuous pointed brocade skirt, empty hands. Match second image intense blue fire flowing up back, spires and shoulders, smaller wisps around hands. No text, props, feet, other figures or ground effects.

### pose_s3.png

SHA-256 318db0ff8f080c43b5cd79da6eccc6fd317cf49545f571d43d1950d33dc84a00

Downbeat spell release frame five. Sternum curling forward and head bowed, both arms reaching forward and down in parallel, palms pressing downward at waist height with bent wrists. Robe flares behind. Whole original figure centered with space above fire and below pointed hem. Dynamic three-quarter from slightly above, deep slate background. Match front anatomy, five linked stepped bone spires highest on his right behind silver hair, ragged right mantle, bare ribs, 3 vials, continuous pointed brocade skirt, empty hands. Match second image intense blue fire flowing up back, spires and shoulders, smaller wisps around hands. No text, props, feet, other figures or ground effects.

### readability.png

SHA-256 199d6829b7d909671f26522c6999820af1e4bfacfb3619cce5692a71cc0a598c

Native NU measured at 1x against clean front at 1x and 3x. Gameplay crop and silhouette on dark ground at 1x and 4x nearest.

### side.png

SHA-256 3c075ccb85842fa6160c27388a20bcd9cf4e6d1eab01718f04f42d41820e4e62

Rotate the exact original character 90 degrees to show his anatomical RIGHT side, nose pointing screen LEFT. Strict orthographic profile, near arm foreshortened down toward camera, no turn of face or hips. Right ragged shoulder mantle visible. Reveal thin lateral depth of pierced ribcage, silver hair trailing behind cheek to clavicles, tall narrow stepped bone tracery rooted organically in thoracic vertebrae behind hair, tallest near spire overlaps four far spires in profile. Preserve A pose, accurate proportions, head 25 percent down, belt midway, long continuous conical layered brocade skirt tapering into ONE suspended point, three hanging vials at anterior belt. Full height centered from spire tip to hem with margins. Plain flat light grey, physical 3D model, no floor, shadow, glow, flames or text.

### spine.png

SHA-256 b11e64d0000a2afaa6eb32e9572a130c19c7c5354aedc65ec97f1f8733fe2bfa

Isolate entire asymmetric Gothic bone crest from rear three-quarter, five pointed pinnacles descending from viewer right to left linked by four open arches. Show organic roots fused into shoulder blades and upper spinal column, porous ivory struts. Omit hair, head, cloth, arms and lower body for this isolated part study. Include tips and roots. Identical original character, realistic sculpt with finely weathered surface detail, light grey plain background. No flames, effects, ground, shadows, text or other figures.

### threequarter.png

SHA-256 4299cc5cfc30bbe0c616d0a6acddce39ac4b986fd0afc5f0bc0843777dee9ddd

Rotate 35 degrees from front, nose toward screen left. Clean orthographic three quarter volume study, keep his RIGHT drape on viewer left. Exposed ribs, three hanging vials. Match the front exactly, same orthographic scale and A pose, head 25 percent down, belt halfway, single suspended point at bottom. Whole figure centered with margin. Five connected arched bone lancets in one plane behind shoulders, tallest on his anatomical RIGHT descending to his left. Same tattered wrap on anatomical RIGHT only. Clavicle length wavy silver hair. Long charcoal embroidered skirt with broad overlapping scalloped tiers, no streamers. Identical original character, realistic sculpt with finely weathered surface detail, light grey plain background. No flames, effects, ground, shadows, text or other figures.

### vfx_ref.png

SHA-256 55906e3396176b314037b77deea516a61a15b723ec74351162b63ddf637e2b87

Pair approved clean model and lit hero with attachment and surface notes.


## Model and texture takeover | 2026-12-12 | review 1

Astra 6.3 Medium, toolkit f1eaf7cdda2a8a8bdb4c11cd6fda44384dbf1e44, Blender 4.5.17 LTS. Owner requested "God I hope these glove-like hands get fixed. They are swollen as hell compared to the rest of his body." All work stayed in the external cache. No new generation or concept edits. Source SHA-256, five LOD counts, hand sections and staged effects are in review/1/audit.json.

I inspected views/front_raw.jpg, head_raw.jpg, parts_raw.jpg and the rejected assembly. Retained the original TRELLIS.2 high/front.tex.glb for ribs, mantle and lower tiers, head.tex.glb for the face, spine.tex.glb for all five intact spires and four holes, hand_palm.tex.glb for separated digits. Rejected hand_back for its open underside and the body crest for its detached wafer shape. The rejected high.blend and four old parts are unused. The raw stage intentionally shows duplicate geometry before trimming.

1. src/carve.py seats the new head lower than the first trial, deforms the cropped endpoints with varying lengths, reshapes palms, removes the original head/crest and cuts forearms with overlap. The second fit corrected the exaggerated throat and recentered forearms. Crest bends toward the scapulae below the hair and away above them. src/volume.py samples triangle surfaces and closes separate figure and cathedral volumes. I changed the first thick finger shell to a thinner fill with splayed digits. src/skin.py and src/forge.py remove islands and protect face/finger density during decimation, then unwrap via Leoric xatlas. The first detail weighting favored the wrong region. Correcting the weighting restored face and hand geometry.
2. Owner hand correction in src/slender.py transforms both the high and the low around individual finger axes, retaining knuckle ridges, easing palm thickness into the wrist and tapering tips. Measured right palm section 0.491 to 0.385, digit fan 0.745 to 0.551. Re-baked the figure including normal and ORM before exporting. Compare stages/paint/armR.png and armL.png with views/polish/handR.png. No nonadjacent hand triangle crossings or nonmanifold edges in the final rest mesh. src/verify.log also shows zero intersections between the added locks and crest after bringing the lower rear locks forward. Crest overlaps the main figure only from z 9.18 to 10.39 at its root. Validate moving poses separately.
3. Separate high-to-low 2048 Cycles EMIT albedo, roughness, metal and tangent normal/AO passes. Figure cage/ray 0.027/0.078, cathedral 0.035/0.095. src/grade.py uses position and chroma to match skin across the wrist and neck, cool the hair, mute cloth and lift metal trim. First pass misclassified hands below the belt as cloth, fixed by lateral bounds. After reducing normal amplitude and lifting the AO floor a second time, diagnostic hair/throat AO remains stippled. Some pale collar patches survive both bright-texel repair and spatial mask refinement. See stages/bake/head.png and stages/paint/chest.png. The accent atlas from src/accent.py covers the tapered locks and lathed center vial and suspension in src/adorn.py. Side vial detail softens after reduction. Hair still reads in grouped locks and the hem has a deeper side split than the concept. See stages/paint/profile.png, belt.png, side.png.
4. Used the Zhar glow_s* separate-set pattern via s5_glow plus bone-bound native Fire Golem effects instead of Mephisto's arms/body shell models. Blue eye, hand, shoulder and crest masks are separate from albedo. src/cold.py makes the black-to-blue ramp, src/emitters.py attaches eight effects. Cached missing native textures and fire cylinder LOD0 via CASC, removed nonzero black-end contribution to prevent square halos, replaced warm head lights with shoulder fire. First placement moved low back fire to upper bones. Second added bind-relative rear and wrist offsets after side inspection. All four final previews show cold fire, strongest behind the upper back, with uneven coverage across tips. Verify release cues and death fade in later phases. The static look command renders glow but omits moving particles. Windows assetkit.memwatch requires Linux /proc, so I used assetkit.view fx directly. review stages resizes non-square inputs to squares. src/sheets.py pads the silhouettes before this step.
5. First fit only. src/fit.py moves 16 donor bones, weights 11 and holds neutral. LOD0 50,666 split vertices and 52,626 triangles. No actual motion, mode validation, game install, Legacy, index, or mod changes. Inspected the stage views, final hands, review look against Mephisto and four FX simulations. Native lighting is dark, particularly on the robe and hands. At x1 the fingers and trim lose detail. Independent look review still owed.

### Rebuild from the original textured GLBs in this work directory

Set PYTHONPATH to the toolkit root, ASSETKIT_CONFIG to C:/pd2r-cache/monster3d/assetkit.toml and ASSETKIT_M3D_BLENDER to C:/blender-4.5.17-windows-x64/blender.exe. Use Windows Python 3.13 with scipy, scikit-image, Pillow and numpy plus the existing sibling xatlas environment. Keep rig.blend from the donor rig step. Run in PowerShell in this order. export.ps1 rebuilds master and stage, so preserve subsequent animation work before using it.

    & $env:ASSETKIT_M3D_BLENDER -b --factory-startup --python-exit-code 1 -P src/carve.py
    python src/volume.py cathedral figure
    & ./src/run.ps1 cathedral
    & ./src/run.ps1 figure
    & ./src/finebake.ps1 figure
    python src/grade.py
    python src/accent.py
    python src/cold.py
    & ./src/export.ps1
    & ./src/look.ps1
    & ./src/gate.ps1
    python src/sheets.py
    python src/audit.py
    & $env:ASSETKIT_M3D_BLENDER -b master.blend -P src/verify_bl.py
    foreach ($f in 0,1,2,4) { & ./src/preview.ps1 back $f }


## Model and texture | Round 2 response to review/1/review.md and look.json | 2026-12-12

Astra production, toolkit main f1eaf7cdda2a8a8bdb4c11cd6fda44384dbf1e44. Reused the approved Refined A pack and original bakes. No generated replacement art, concept edits, rig animation, game install or mod edits. Used the front for asymmetry, side for taper and separation, and the review's view mapping. The disputed back remains excluded. All evidence below is relative to review/2 unless specified. Round 1 scores remain independent. Round 2 look.json is unscored.

### Geometry and material notes

- **floating_islands / silhouette**. Closed mesh edges and separated front and rear cloth surfaces explained the fork. In src/fit.py I compressed depth progressively below z 4.2, preserving the open outer tiers and letting the longer existing rear fringe converge with the front instead of reversing their order. src/adorn.py adds an inset, capped charcoal lining so no background shows through the lower point. The profile now has one taper with a dark interior fold. The raw duplicate head and hands remain excluded. The neck, three drops and wrists remain seated. All five mesh objects have zero nonmanifold edges in verify.log. The crest and accessories are intentionally overlapping parts, not one welded shell.
- **head_face_sharpness / head_face_hair**. Kept the brow and cheek hollows. Recessed the upper throat, placed a narrow under-jaw shadow, separated the two eye masks and replaced the straight front groups with 11 thinner phased waves on each side with varied tips. Pass two eased the chin highlight, widened the eye cores vertically and brought the tapered ends in front of the collar. The eyes separate in fx_0 and x4, but remain a few dim pixels at x1. The jaw is clearer in profile. The face still falls into shadow on one side and some locks look grouped up close.
- **seams / speckle**. First pass blended a skin tone across the collar, softened noisy AO and tangent normals on hair, throat and brocade, and reduced blue shoulder masking. Second pass reduced strand grain and spread the lower waves so they cross the skin instead of breaking up into pale patches. See paint/chest.png and paint/profile.png. A few dark flecks remain on the bare ribs. No obvious dots outside the outline. Continuous wrist transitions retained.
- **neck_chest_ribs / colour_match**. The sternum stays exposed between the silver locks. Warmed the rib ridges, raised their value contrast, highlighted the clasp, kept the right mantle ragged and the left shoulder skin visible. The collar has less stray blue. The clasp still shares space with hair and the shadow-side ribs lose relief under the dark look light.
- **spine_crest**. Preserved all five connected pinnacles, uninterrupted center pillar, four windows and the scapular root. The longer rear support protects hair clearance. verify.log shows contact with the figure only at z 9.18 to 10.39 and zero rest lock crossings. In clearance.log a synthetic yaw sweep at -30, -15, 0, 15 and 30 degrees found no upper-head or weighted-lock collision. Rotating every lock rigidly produced six triangle pairs at +30. Retain chest influence below the ears and check real poses.
- **hands_arms**. Kept the narrow palms and five digits. Opened the thumbs slightly in depth and eased the pad depth toward the tip. Some pads are still rounded. No hand self-crossings in verify.log. paint/armR.png and armL.png show the wrists, separate fingers and thumbs. The audit widths refer to the slender source before these small adjustments.
- **lower_robes_reliquaries**. Widened the central drop and cap by 34 percent, extended the body below its neighbors, enlarged the ribs on its cage and brightened the warm metal atlas. Lifted the woven edges, then added four double scalloped stitch lines to the central panel. Three front drops can be counted in facing 0. The center keeps a longer gold stroke at x1, though fine thread and lateral vial detail still soften. See paint/belt.png and detail00.png.
- **material_color_calibration / game_scale_readability**. Retained scale 1.0 and the slimmer, slightly shorter outline compared with Mephisto. Lifted bone, forearms, cloth and selected embroidery in two graded passes. Kept warmer metal separate from ivory and deliberately retained matte fabric. Fidelity calib against mephisto confirms packing on all three sets. Figure albedo luminance p10/50/90 is 0.18/0.33/0.62 versus 0.17/0.33/0.55. Figure median roughness 0.81 and AO 0.84 stay higher than the donor's 0.40 and 0.68. See calib*.json. The shaded arm, fine trim and eyes still lose contrast earlier than the native silhouette.

### Facing and effect notes

- **0**. Arms clear the skirt, the mantle overlaps its upper arm and the sternum remains open. Added palm cores and raised forearm values. The shaded forearm remains dark. All five tips read.
- **8**. The far hand clears the chest, near hand is edge-on outside the robe, mantle stays clear of the wrist and windows recede behind the hair.
- **16**. Far arm occluded, near hand still projects over the skirt and spires align in depth. Sampled hand-to-skirt vertex gaps exceed 1.16 Blender units on both sides at rest (clearance.log). No reason to move the hands outward. The lower point is continuous.
- **32**. Both hands clear the flanks. Hair through the arches is expected behind the center upright. The base meets the back, with overlapping robe tiers returning to one tip.
- **vfx_flames_aura**. First attempt placed five individual tips, shoulders, back and wrists using inverse bind transforms and reduced white in the ramp. first_fx_* shows the original generator's lateral jets projected forward across the chest. Second attempt retained the central tongue, added two scapular sources and compensated for native spawn offsets at wrists and tips. The material pass centers persistent cold glow on both palms. The drifting wrist particles still fan to either side at 1.16 s. The five burning tips and shoulder roots are visible, the upper back carries fire, the face and ribs are clear and the windows remain mostly dark. The tallest bone edge is still exposed through the flame. No more placement retries this round.

I inspected look.png at native resolution in eight contiguous detail00 to detail31 tiles, both scales and both units, plus the four full 1024-square fx_{0,1,2,4}/back_t01.16.png previews. Static look includes glow only. FX uses scale 2.7 for framing. These are neutral stills. Other times, facings, hidden surfaces under deformation, motion, casting, release, collapse, corpse extinction, HD and Legacy gameplay remain for subsequent phases.

### Reproduction from the Round 1 bake

Use the same environment as above. review/1/source preserves the earlier scripts. first_material holds the intermediate look. Run python src/grade.py, python src/accent.py, python src/cold.py, ./src/export.ps1, ./src/look.ps1, python src/audit.py and ./src/preview.ps1 back for each of 0,1,2,4. Run Blender background on master.blend with -P src/inspect2.py -- paint, -P src/verify_bl.py and -P src/clearance2.py separately. Use fidelity calib --ref mephisto with each staged alb/orm/nrm texture trio. Do not run the fit step over authored animation.


## Rig and clips | first animation review, evidence 3 | 2026-12-12

Toolkit f1eaf7cdda2a8a8bdb4c11cd6fda44384dbf1e44, Windows Python 3.13 and Blender 4.5.17. Preserved preclips.blend from the approved model phase. No concept or mod edits. Read the approved poses, hero and attachment guide. Sampled Mephisto's native neutral, walk, attack1, attack2, cast, gethit, death and dead in src/nativekeys/sample.jpg. His one-sided, high floating reach, coiled lunge, overhead gather and subsequent forward drop informed the timing and gestures. His suspended death and demonic hunch conflict with the brief. All motion is hand keyed on the fitted master. No Legacy templates, copied motion or animation proxy.

### Direction

The game-size walk and S2 projection pilot in src/pilot.png caught parent-local segment directions. Replaced them with armature-space bind directions before full production. The 30 fps Blender timeline encodes two keys per gameplay frame for editing. Use normalized action time for export. Gameplay frame i is Blender 1 + 2i. The boundary key at N is for sampling. The HD writer samples every quarter frame and uses the COF duration. src/contract.py checks both project rows, event bytes and staged durations. Empty hands throughout.

- NU and WL use 16 frames at 256, 640 ms each. A small quiet rise with opposing head and hem motion gives way to forward pitch, swept hands and a trailing five-joint hem. No planar locomotion. Same first and boundary positions on both loops.
- A1, S1 and S2 use 16 frames at 256. A1 draws back at 2, snaps a bent claw out at 4 (event 1) with the other arm swept back. S1 coils at 4 and straightens the right arm with lifted palm at 6 (event 2). S2 gathers at 3 and opens both palms in a rising V at 5 (event 2). S3 uses 10 frames at 256, gathering high at 3 and pressing with both wrists at 5 (event 2), then recovering. Existing skills and telegraphs remain external.
- DT uses 20 frames at 150, 1.36533 s. The chest folds, catches once, pitches down and spreads the arms as lift fails. The tips flex apart without detaching geometry. Floor correction on cog keeps the hem and face above ground. DD is 1 frame at 256, identical to DT 19. The crest remains one connected set. No new gameplay events.
- src/stagespec.py adds a 160 ms HD fallback gethit for knockback without enabling mGH. Cast and attack2 reuse S2 and A1. The default writer placed all three spells in Mephisto's additive track slots. src/slots.py names those full clips skill1 through skill3 and removes the three donor-only aim layers and their transitions to prevent accidental casting overlays. Original monster state IDs and transitions between them survive. All remaining states bind hth with existing clips. Run plays walk. The two unused donor SQ skill IDs 186 and 192 keep their slot counts and use neutral as specified. Neither Rathma row assigns a skill to SQ. They use A1, S1 and S2, with the S3 action available. No game table, AI, skill or COF edits.

### Build and diagnosis

Run in C:/pd2r-cache/monster3d/rathma. Set PYTHONPATH=<toolkit>, ASSETKIT_CONFIG=C:/pd2r-cache/monster3d/assetkit.toml, ASSETKIT_M3D_BLENDER=C:/blender-4.5.17-windows-x64/blender.exe and ASSETKIT_M3D_MONSTER to the absolute monster.json here. With preclips.blend intact, run ./src/shipclips.ps1 to rebuild the rig, author actions, export, pack, check stretch and render. To restage the existing export only run ./src/pack.ps1. This includes glow and emitter regeneration followed by slot repair. Do not run the old export.ps1 or a bare author hd over this result. Run Blender background on master.blend with -P src/motioncheck.py, then python src/contract.py and python src/vfxcheck.py from the work folder.

39 moved bones, 29 weighted of 88. Fitted the central cloth chain and finger rays to the original shoulder and wrist fit. The lining shares the skirt chain. Chest and both shoulder spike pivots carry the arches with counter-rotation against clavicle movement. The lower locks follow the chest. BVH tests in src/motioncheck.log show no crest contacts with the upper head or locks at integer gameplay samples, exact loop closure and DT19 to DD continuity. src/fullstretch.log includes the staged LOD0 floor minima. The initial direct review stretch command in src/strain.ps1 used the 82-bone torso alone, missing cog and its parents. The resulting false vertical streaks also appeared on idle. src/rebased.py applies the same Skeleton.rebased operation as assetkit.view.scene with the staged 88-bone file and calls review.stretch at the worst gameplay frame for each clip. Use those replacement heat maps in review/3.

The original coordinate masks pulled the elbow and mantle together. Attempt one traced the arm over connected edges, interpolated toward shortest shoulder rotations, adjusted wrist turns, raised the reach and used fidelity weights --smooth 27 --smooth-alpha .56 --rigid head. This reduced broad stretching but left a steep gradient near the fused fold. Attempt two relaxed the right mantle over short edges with the ribs and elbow pinned before smoothing. Evidence in src/pass0, src/pass1 and review/3/stretch_skill2.png. S2 f5 summed excess fell from 28.65 through 16.47 to 8.05. A small taut patch remains under the right arm on A1 f4, S1 f6, S2 f5 and S3 f5, most legible at 0 and 40. Maximum local ratios 3.84, 4.00, 4.72 and 3.00. Both targeted attempts spent. No cutting through the sealed mesh.

src/emitters.py recomputes the twelve attachments on each rebuild. src/vfxcheck.log confirms native render checks and particle kill calls, hardKillOnDestroy on all fires and retained 3.33/s death fade constants on both glow sets. Static frame renders show the glow material, not dynamic particle playback. Native particle shutdown, eye extinction and the perceived surge as the hands accelerate remain in-game checks. No added timed particle burst. Index torso and both glow sets at integration.

The first 320 canvas touched the top on S1 f4, S2 f5-6 and DT f5. Rebuilt every mode at 376 and scale 2, reviewing all eight output lines in src/clips.log. No canvas, rest or missing binding warning. Inspected native pixel crops of idle, glide, anticipation, all releases, death and corpse in facings 0, 16 and 40. Leading hands foreshorten against the torso in facing 0. Facing 16 shows the difference between the low claw, the extended vertical palm and the two-handed press. The crest projects over the head at 40 and the fallen robe foreshortens at 0. The mesh stays connected. DT GIF is 1370 ms after 10 ms GIF quantization versus 1365.33 ms HD. See src/contract.log and review/3. Independent review pending.

## Animation revision and Legacy, evidence 4 | 2026-12-12

Response to review/3/review.md and look.json. The 3/5 overall and face/colour scores pointed to scale and gesture problems. I kept the approved five arches, mantle, exposed chest, pendants, empty hands, silhouette, unit scale and every COF event. The original 333 views covered integer frames. This pass adds quarter-frame staged floor sampling and decoded Legacy checks. Neither substitutes for gameplay.

- NU and WL (4/5 each). Kept the quiet shared tier movement and wider front glide. The side and rear motion already distinguishes the trailing hem from the idle hover. No step or moving root. Preserved the smooth f15 to f0 wrap. Exact endpoint transforms in src/final4.log.
- A1 (3/5). Kept coil 1-2, reversal 3, strike 4, sustain and return. Reduced release yaw from 17 to 5 degrees, opened elbow and forearm and raised wrist from 78 to 116 degrees. At 0 f4-6 the claw now clears the belt and mantle. At 16 the thrust is almost level, with a slightly hooked tip. The opposite arm still sweeps back at 40. Increased delayed hem excursion to 26 degrees for the wind response.
- S1 (3/5). Preserved anticipation through 4, lead 5, release 6, hold and recovery. Reduced yaw from 28 to 10, led farther out with the elbow and lifted the supporting palm to the ribs. The open palm now clears the mantle at 0 f6-8 and still reaches high at 16 and 40. Delayed robe motion peaks after the release. The projected forearm remains short from directly ahead.
- S2 (4/5). Retained the gather and raised V at 5. The 16 near-hand overlap and 40 forearm/spire alignment are temporary in projection. Changing this spread would weaken its strongest frontal silhouette. The angular underarm notch at 0 f5-7 and narrow mantle elbow in A1 remain connected. Earlier two local weight fixes stand. Maximum sampled stretch A1 3.76, S1 3.91, S2 4.72 and S3 3.00. See src/stretch4.log and review/4/stretch_*.png. Sample indices in this log are quarter frames.
- S3 (4/5). Retained the sharp two-hand press on 5 and quick return through 9. The far hand remains occluded at 40 f5-7 and the mantle and hem have little lag at 16. Kept the short cue distinct from S2 without extending the ten-frame action.
- DT (3/5) and DD (4/5). Preserved the inward fold, recoil, fall and slack arms. Added a sideways skirt sweep with counter-bend through the last joints and a delayed shoulder-spike fold. First pass still held the point high at rest. Second pass curls the last three joints down through 18 and folds the crest 43 degrees sideways and 28 forward with overshoot at 17. See src/try4.log, src/settle.log and review/4/ground.png (side projection of evaluated vertices at 9,11,13,14,16,19, orange crest, white floor). The hem tip minimum dropped from 0.83 to 0.25, the skirt rests at 0.045. Staged LOD0 quarter-frame minimum DT 0.0307 and DD 0.0452. No integer crest intersections with upper head or locks. DT19 and DD0 match exactly in Blender and exported transforms. The frontal skirt still foreshortens through 9-11. A single attached layered taper bends as a group, with no cloth simulation. Arches remain connected, partially over the head from 0 and above it in profile. The rear view shows the fold over the shoulder.
- Face sharpness and colour (3/5 each). Compared the earlier stills and the new look at both scales in review/4/facecompare.png. Lifted cheek and brow albedo and occlusion locally, widened both eye masks, lightly raised ribs and forearms. Kept the same fire colour and body mask. The face separates more at 0 and 8 without a blue wash on the ribs. The eyes and far wrist remain dark under static light. The narrow silver locks can still project like a beard at 16. Kept their silhouette and the chest clear, retaining hair clearance. Rear blue stays localized to the back. Legacy palms get a small cold core, with a larger wisp on release. HD fire motion and fade require game QA.
- Seams and speckle (4/5), floating islands (5/5). No new detached component, open seam or obvious isolated noise seen. No topology or smoothing changes to the sealed parts. Existing sharp mantle fold and grouped locks remain. Inspected eight overview grids and native-size release and collapse crops across 0/16/40 plus both scales of the neutral comparison. Read all eight clip lines in src/clips4.log and both replacement DT/DD lines in src/final4.log, no warnings. Independent full-grid review still due.

### Rebuild

Same toolkit and environment as the preceding section. src/round3 preserves prior master and scripts. From the work folder use the current src/grade.py, weighted.blend with Blender -P src/direct.py, then src/build4.ps1. Build HD first as pack.ps1 replaces stage including its data directory. src/final4.ps1 was the targeted DT/DD refresh after the second settle adjustment. Preserve the slot repair. With the final master use Blender -b master.blend --python-exit-code 1 -P src/pins.py -P <toolkit>/assetkit/monster3d/blender/author_bl.py -- render src/classic.json <absolute-work>/raw4 --ss 2. Use an absolute path for Blender output. src/classic.json mirrors monster.json with room above for flames and below for the corpse, plus key and ambient settings. Then run src/legacy4.ps1, python src/audit4.py and python src/contract4.py. Retain only global/ from stage/data when integrating Legacy.

The 888 original EEVEE RGBA frames use four samples at twice classic resolution. src/pins.py projects bind-space points from posed bones at render time. src/spectral.py builds periodic tapered tongues with blue and cyan cores behind the silhouette and local glints on hands, eyes and tips before premultiplied reduction. The eye glints are restricted to front views. Flames fade after DT4 and are absent from DT13 onward and DD. This is a hand-authored approximation of moving HD fire. No original sprite layers used. The first sheet run was interrupted by HD restaging. Use src/legacyfinal.log for the rebuilt files.

### Final cross-check

The standard author check passed before and after the corpse fix. It checks lengths, frames, speed, events, directions, state bindings and material listings. src/audit4.py independently compares decoded frame rectangle unions with the COF header and checks 8 directions, identity palshift, non-empty pixels, palette bounds and loop edges. The initial separately compressed DD had 7138 palette-index differences across all eight views. src/lockcorpse.py now writes the decoded DT19 with up to three transparent pixels of left/top padding to align the DCC cells. No extra colour reduction, identical decoded pixels at every anchor, same union box. This finalization is part of src/legacy4.ps1. See src/check4.log and src/audit4.log. All 888 decoded rectangles agree with boxes. NU and WL wrap differences were 0.85 to 1.09 times their mean adjacent-frame difference. Sampled blue ramp counts peak on A1 4, S1 6, S2 and S3 5, fall to zero by DT12 and stay zero throughout DD. The built sprites keep transparent margins. Blue tongues are brighter than the static HD preview, especially around overlapping hands. DCC colour reduction softens small details.

The stock author sheet at 180 pixels crops spires and the prone extremities. src/sheet4.py calls author.cmd_sheet with larger preview framing only, retaining HD above decoded Legacy and classic direction order. Use review/4/hdleg.png and legacy_full.png. The earlier stock180.png is diagnostic only. No game sessions or mod edits.

## Round 4 pre-game review response | 2026-12-12

The independent review of review/4/review.md and look.json found no offline blocker. Keep the reviewed export for the first game pass. The following choices leave the remaining polish visible for comparison.

- Keep the narrow silhouette, one draped shoulder, five descending points and negative space behind the head. The end-on arches at 16 and narrower idle reach than Mephisto fit the pose. Check the crest tips through turns.
- Face 3/5. The last cheek and brow lift still leaves a band of blue at 0 and 8 and grouped hair in profile. Check moving fire against the dark face gap before further separating the eye highlights or lifting the nose and cheeks.
- Colour 3/5. Keep the ivory and aged gold. The darker ribs and charcoal layers and merged pendant line at 1x remain compromises. Check contrast under game lighting before deepening pendant gaps or picking out scallops.
- Seams 4/5. No open split to repair. Larger brocade shapes on the front panels and shoulder are the first candidates if streaks persist in game.
- Speckle 4/5. Check hem and spire shimmer on turns before smoothing thin edges. Floating islands 5/5. Leave the connected mesh intact.
- NU and WL. Keep the rise, wrist drift, glide and loop joins. Watch the idle wrist against the skirt on dark floors and the single trailing robe mass at wrap.
- A1. Keep the clear profile extension and f4 event. Check the frontal f4-7 sweep at speed before turning the hand or curling the fingers for a stronger grasp.
- S1. At f5-8 assess the dark palm rim and chest hand against the ribs with flames active before widening or brightening the pose. Keep the f6 release.
- S2. Preserve the strong f3 gather and f5 V. Check separate wrist and spire fire at facing 40 f5-7. S3. The near press and bow carry the partly hidden far hand at 40. Keep the f5 cue and short recovery.
- DT and DD. Keep the progressive hem and torso contact, raised head and matched DT19/DD0. Check front foreshortening at f9-12 and rigid side folds at f13-16 before considering delayed flattening. Verify ground contact and no snap at runtime.
- All eight sampled directions agree. No facing, handedness or crop correction indicated. The Legacy preview ends 36 px lower in NU and 41 px lower in DD with a roughly 18% wider corpse. Different preview scales lack a shared floor marker. Leave offsets unchanged until live same-tile comparisons of shadow, centre and footprint in NU, WL and DD against terrain and Mephisto. Inspect stepped edges, matte and halo on light and dark ground.
- Legacy samples support a fade. Check continuous playback and dynamic HD spectral fire on all five spires, back, shoulders and hands, face clearance, eye shutdown and no reignition in DD. Check both IDs in the encounter for loops, event onset, death speed and phase changes. Stills cannot establish playback or dispatch.

## Integration for #3264 | 2026-12-12

Both bone IDs use rathmabone. The 50 overlay files and 17 Legacy files are unchanged from the final stage. Only the global tree under stage/data is part of the manifest. The three five-level model groups use author index for torso and index_glow.py for both glow sets.

The export master SHA-256 was c4e5191010d8fa4f29b317a716504b2e4de6ef1e11c0c9006efff5302d460aa5. The archived master has one saved Documents directory cleared to // with zero padding. All other bytes are unchanged. Blender 4.5.17 opened the archive with all nine actions and resolved its external maps. The manifest hashes the archived copy. Use that copy as master.blend for the post-QA manifest, retaining access to the game report and crop folders beside it. Keep the original production master intact.
