# Writhing Deceiver build notes

The Broken Standard is the approved OpenAI ImageGen concept in ref/B.png
(SHA-256 6d84e3325e21e279e5aae4b2bc05b4e38ecbfa27bfb1973b2bc575542c37e241).
Current VI facings informed the written description and scale only. No PD2 pixels or meshes
entered the new art. TRELLIS.2 produced four parts from original images. The reduced, repaired
body, head and two fists with blades use baked PBR maps. The master keeps relative image paths.
Keep maps beside it. The upstream scripts document intermediate work that needs local high
resolution meshes, bakes, donor data and round saves. Start a rebuild at master.blend.

The rig fits the native clawviper1 hierarchy. Sampled native body and lower arm curves drive
the motion. The added claws, curl and rigid grips have custom fits. The hook lies outboard
after the collapse. The raised edge can catch light over the silhouette. The last death
samples share the held corpse pose. The approved clip arrays preserve the five earlier
motions across Blender reloads and the matched settle from round five.

Copy this directory to a fresh working folder. Set PYTHONPATH to the manifest toolkit,
ASSETKIT_CONFIG to its local configuration and BL to Blender 4.5.17. Set DATA to the
absolute path to the mod files/data. Run in PowerShell from the copy.

```powershell
$script = "$env:PYTHONPATH/assetkit/monster3d/blender/author_bl.py"
& $env:BL -b master.blend -noaudio -P $script -- export "$PWD/export"
Copy-Item src/approved/clip_*.npz export
python -m assetkit.monster3d author hd --monster monster.json export stage
$parent = "import bpy; bpy.data.objects['deceiver'].parent=bpy.data.objects['rig']"
& $env:BL -b master.blend -noaudio --python-expr $parent -P $script -- render monster.json "$PWD/render" --ss 2
python -m assetkit.monster3d author legacy --monster monster.json render data
Copy-Item "$env:DATA/global/monsters/vi/cof/*.cof" data/global/monsters/vi/cof
python src/states.py
python -m assetkit.monster3d author check --monster monster.json stage data
python -m assetkit.monster3d author manifest --monster monster.json master.blend export stage data manifest.json
```

Parenting in memory turns the whole mesh with the classic camera rig. Keep the original
COF hover boxes, speed 256 and events on zero-based A1 frame 5 and A2 frame 9.
The existing A1 adds fire and A2 has no listed element. Follow the original monster art
guide for the LOD index and mappings. Only clawviper3ImperialPalaceBoss uses this unit.

The post-export script gives Walk its explicit mode 2, removes unplayed donor states
including Charge and uses the neutral clip for the Assassin's existing S2 spawn request.
The shared clawviper3 mode flags omit S2. Legacy still reports that request even with
an extra neutral COF alias installed. Keep the seven configured modes and leave the
shared row, skill, and animation timings intact.
