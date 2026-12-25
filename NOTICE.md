# Notice

PD2 Resurrected is a free, non-commercial fan project.

## What the MIT license covers

[`LICENSE`](LICENSE) (MIT) covers only our own original work in this repository: the plugin code (`plugin/`), tools and
scripts (`tools/`, `tests/`), documentation, and our own changes to game data as far as they are ours to license.

It does **not** cover, and grants no rights to:

- **Diablo II and Diablo II: Resurrected** game assets and data (Blizzard Entertainment). `files/data/` holds data derived
  from the game, modified for this mod; it remains Blizzard's and, where recreated from Project Diablo 2, the PD2 team's.
- **Project Diablo 2**: its content, design and data, which this project recreates or builds on. This includes the upscaled PD2 item pictures in `merge/art/`. All credit for them goes to
  the Project Diablo 2 team and its contributors.
- **The bundled companion plugins** below. Each retains its own license. The manifest lists downloaded
  builds and project files separately.
- **The project loot filter** (`plugin/loot-filter/loot-filter.dll`) includes work by PyreFly and
  Lukaszpg (Unhoarder). The project distributes the modified binary by permission. The original authors
  retain their rights. This permission does not relicense the binary under MIT.
- **The sixteen drop sounds** (`Filter01.flac` through `Filter16.flac` in `files/data/hd/global/sfx/item/`)
  are the sounds shipped with PD2 Resurrected 0.8.1-alpha. The project distributes them by permission
  as separate assets. The former plugin archive carried the files and does not establish their ownership.
- **SQLite** 3.54.1, which is [in the public domain](https://sqlite.org/copyright.html), is statically linked into core-rules.
- **Monocypher** 4.0.2 by Loup Vaillant and contributors, used under its [CC0 option](https://monocypher.org/), is statically linked
  into core-rules to check signed player presentations.
- **StormLib** by Ladislav Zezula is statically linked into core-rules, core-events, core-ui and d2rl-buffhud. Its MIT notice is below.
- **D2RLoader** and its PluginSDK (MIT, D2RLoader contributors), which plugins here are built with.
- **MXL2012-D2R** tools ([Nugwa628/mxl2012-d2r](https://github.com/Nugwa628/mxl2012-d2r), MIT, Copyright (c) 2026
  mxl2012-d2r contributors): `tools/pd2_25d_stage.py` runs them and reads `model_lod_desc.bin` by the layout of
  MXL2012-D2R `tools/model_lod_desc.py`. No Median XL content is used. `tools/pd2_25d_upscale.py` runs their `maps_upscale.py`. `tools/pd2_art_mxl.py` holds four of its functions
  (`maps_upscale.py` @ af17598), with their MIT notice.
- **Real-ESRGAN** ncnn-vulkan v0.2.5.0 (MIT, Xintao Wang; models BSD-3-Clause; ncnn BSD-3-Clause, Tencent): run
  locally by `tools/pd2_25d_upscale.py`. The tool itself is not bundled. Generated map textures and Cosmetics sprites remain derivative game art.
- **OpenAI image generation** (the image tool built into Codex, ImageGen): the remastered map tiles in the release's 2.5D
  textures are repaints made with it from the game's own tiles ([`docs/process/art-generation.md`](docs/process/art-generation.md)).
  They are derived from Blizzard and PD2 art, so the MIT license does not cover them. The unique item icons in
  [`merge/art/unique-icons/`](merge/art/unique-icons/README.md) (contributed by RuffDood) are also made with it, from Blizzard's art,
  and the MIT license does not cover them either.

| Companion | Source | Author | License |
|---|---|---|---|
| Pyre Stash Search, Controller QOL Updates | [Pyre-Flies/D2R-Mods](https://github.com/Pyre-Flies/D2R-Mods) | PyreFly | [PyreFly's license](https://github.com/Pyre-Flies/D2R-Mods/blob/main/LICENSE) (proprietary) |
| Buff HUD | [Pyre-Flies/d2rl-buff-hud](https://github.com/Pyre-Flies/d2rl-buff-hud) | PyreFly | [MIT](https://github.com/Pyre-Flies/d2rl-buff-hud/blob/main/LICENSE) |
| Ethereal Item Rules, Progressive Affixes | [RuffDood/RuffnecKk-D2RLoader-Suite](https://github.com/RuffDood/RuffnecKk-D2RLoader-Suite) | RuffnecKk | MIT |
| Cast Triggers | [Project-Resurrected/d2r-tools](https://github.com/Project-Resurrected/d2r-tools/tree/release-2026.12.05.1/plugins/cast-triggers) | RuffnecKk and contributors | MIT, with separate third-party notices |
| Death Recap | [Project-Resurrected/d2r-tools e56e0eeb](https://github.com/Project-Resurrected/d2r-tools/tree/e56e0eeb22c1ee953c36fa1439aaa0f6208781ac/plugins/death-recap) | Synpoo | MIT, including [StormLib notice](plugin/death-recap/THIRD_PARTY_NOTICES.md) |
| DPS Counter | [Project-Resurrected/d2r-tools](https://github.com/Project-Resurrected/d2r-tools) | synpoox | MIT (our own plugin) |
| Bind And Summon | [Project-Resurrected/d2r-tools](https://github.com/Project-Resurrected/d2r-tools) | synpoox (clean-room of yinyin333333's plugin) | MIT (our own plugin) |
| Left Click Auras | [Project-Resurrected/d2r-tools](https://github.com/Project-Resurrected/d2r-tools) | synpoox (clean-room of CelestialRayOne's plugin) | MIT (our own plugin) |
| Potion Counter | [Project-Resurrected/d2r-tools](https://github.com/Project-Resurrected/d2r-tools) | synpoox | MIT (our own plugin) |

## No affiliation

We are not affiliated with, endorsed or sponsored by the Project Diablo 2 team, Blizzard Entertainment, or the authors of
the bundled companion plugins. All credit for their work goes to their original creators.

## Trademarks

Diablo, Diablo II, Diablo II: Resurrected, Blizzard, Battle.net and Project Diablo 2 are trademarks or names of their
respective owners, used here only to say what this mod is for.

## Use

- You need your own legitimately owned copy of Diablo II: Resurrected. This project ships no Blizzard game files beyond the
  modified data described above.
- For offline / single-player use only. Do not use it on Battle.net: it can get your account actioned.
- Use at your own risk, with no warranty. Mods and plugins can crash the game and lose or corrupt characters and saves;
  back up yours.
- Free and non-commercial: do not sell it.

## Takedown

Rights holders: open a [GitHub issue](https://github.com/Project-Resurrected/pd2-resurrected/issues) and we will promptly remove the
content in question.

## StormLib license

The MIT License (MIT)

Copyright (c) 1999-2013 Ladislav Zezula

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.

## Companion notices

The same pinned companion builds and their existing terms apply in loose and packed installs.
A change of packaging grants no permission to redistribute these files on another site.

### PyreFly plugins (Pyre Loot Filter, Pyre Stash Search and Controller QOL Updates)

Copyright (c) 2026 PyreFly

All rights reserved.

No permission is granted to use, copy, modify, merge, publish, distribute,
sublicense, or sell this software unless the copyright holder grants that
permission in writing. Third-party components remain subject to their own
licenses, including the D2RLoader Plugin SDK referenced as a Git submodule.

### Ethereal Item Rules and Progressive Affixes

MIT License

Copyright (c) 2026 RuffnecKk and contributors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

### D2R Tools

MIT License

Copyright (c) 2026 Synpoo

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
