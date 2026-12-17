# Rathma (#3264)

Both rathmaBone and rathmaBoneClone use rathmabone and the eight-direction $1 hth set.
The manifest hashes the source master.blend (archived as rathma.blend) and the 67 shipped
overlay and Legacy files. The combined mod index and unit mapping are shared files.

## Approved rebuild (#3456)

Use toolkit 39a33e97eeffb1eafd4c9d41c185476ffee547ae, Blender 4.5.17 LTS and a local
build 95032 extract. Set PYTHONPATH to the toolkit, ASSETKIT_CONFIG to the local site,
ASSETKIT_M3D_BLENDER to Blender and ASSETKIT_M3D_MONSTER to the absolute work folder
monster.json. Copy src, ref and monster.json into a fresh author folder. Copy
rathma.blend as master.blend. Set RATHMA_MAPS to the local parts directory containing figure,
cathedral and the accent maps. It defaults to parts in the work folder. The build
checks all twelve hashes in src/maps.json and relinks images in memory for both
Blender passes. The master includes the upright fit, 12 degree crest adjustment,
repaired weights and twelve fitted actions.

Restore the local state.json, clips/report.json, clips/{mephisto,vampire1}_src.npz,
clips/review.json and Owner-R8.mp4 from the approved author run. Keep donor data and
review media local. The original transfer hash differs from the fitted master.
The toolkit reopens the saved actions for its native curve check. From the work
folder run the following with the path to the project index.

~~~powershell
python src/rebuild.py "$project/files/data/hd/model_lod_desc.bin"
~~~

The build generates five LODs from LOD0 and keeps the R8 spec through HD packing.
slots.py restores the three hosted skill names and shipped bindings. The historical
build4.ps1, pack.ps1 and stagespec.py belong to the original build only.
apply_fire.py uses two authored glow masks, modified Fire Golem particles and
the cold gradient. Both wrist effects use Palm. fire_anchors.py transforms the
original chest targets once, keeps both clavicles separate and derives palms from
the current bind. The same bind feeds pins.py for the Legacy spectral pass.
The HD viewer simulates active particles even on a dead pose. Check actual death,
corpse, despawn and phase changes in game.

Copy the HD overlay, the global folder from the release output and the updated HD index. The manifest
covers 67 unit files. The shared index stays outside the manifest. motion.json
records archive hashes, donor assignments, frame counts, events and all shared
states. Review frame intervals have exclusive ends.

## Offline comparisons

For each resolved HD clip and facing use a fresh output directory. Example for S2
facing key 1 (dir64 8) at gameplay scale, with the matching Legacy data staged.

```powershell
python src/measure_hands.py stage/overlay review/s2-k1 skill2 16 --key 1
python src/compare_hands.py review/s2-k1 stage/data s2 ref --label "Combined S2 offline preview"
```

Use keys 0 through 7 and pass the COF frame count and speed (DT uses 20 frames and
`--speed 150` on both commands). For HD-only slots use measure_hands.py alone. Check
comparison.gif, comparison.png and core.csv. Positive signed_px means beyond the
projected knuckles along the wrist axis. Inspect sparse and foreshortened rows by eye.
The viewer warms up for 640 ms on a looping pose. Check actual dispatch, transitions,
particle shutdown and repeated summons separately in game.
