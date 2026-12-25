# Unique HD inventory icons

53 HD inventory icons, one per PD2 unique, each named after its unique, contributed by RuffDood (#3579). RGBA PNGs with a
transparent background, at the item's slot size (98 px per inventory cell).

- **52 icons** are redesigns made with AI image generation (ChatGPT) from Blizzard's D2R HD inventory sprite of the
  unique's base item. Their design briefs avoid PD2's own designs. Dark Abyss, Veil of Steel and Hadriel's Hand follow
  concepts by synpoox.
- **Arkaine's Valor** is an HD remaster, made with OpenAI image generation (Codex), of the sprite in PD2's files, which is
  Blizzard's Diablo 1 art ([PD2 wiki](https://wiki.projectdiablo2.com/wiki/Chests#Arkaine's_Valor)).

They are derived from Blizzard art, so the repository's MIT license does not cover them (see `NOTICE.md`).

The 8 unique maps are left out: they keep their tier icons (#2814).

`tools/make_unique_icons.py` turns these PNGs into the game's sprites, points each unique at its sprite and copies its base
item's ground model file. Replace a PNG here and rerun it to change an icon.
