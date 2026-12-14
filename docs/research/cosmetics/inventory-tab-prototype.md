# Inventory Cosmetics tab prototype

Prototype for an **Inventory | Cosmetics** header in the inventory panel. It is placed like Path of Exile 1's Cosmetics
tab and drawn with PD2R and D2R art. It is not yet filed as an issue or PR.

## What it does

- The panel title is replaced by two header tabs, Inventory and Cosmetics. The panel always opens on Inventory.
- Cosmetics covers the backpack grid with an inset panel: charcoal stone from the PD2R inventory background inside the
  border, corners and inner shadow of the stock Chronicle rewards panel. One framed preview per category, Town Portal
  and Backlight (the cosmetic aura), shows the equipped option. Names show in hover tooltips only.
- Closed, the two equipped previews (a stock reward slot at 0.7 scale) sit side by side in the middle of the panel.
  Clicking one moves both into a column on the left and opens a picker to their right: a native scroll view
  (`ScrollViewWidget`) of cards at 0.55 scale, three across. It clips to about two and a half rows, so the next row
  shows cut off when there is more to see. The mouse wheel and the stock arrows scroll it,
  and the stock Chronicle scroll track appears only when the options overflow. One short row is centred, so two
  options sit together in the middle. The category previews above stay where they are while the picker scrolls.
  Reopening keeps the selection; the scroll position is the view's own.
- Clicking an unlocked option equips it: gold frame and check. A locked option shows the same effect in grey with no
  lock or label. Clicking it does nothing, and its tooltip, under the tile, names the existing unlock rule.
- The options come from `data/global/excel/d2rloader/core-rules/cosmetics.txt` (a D2RLoader custom table): category,
  choice, name, note, requirement, preview and the effect to draw. The picker holds 24 tiles per category;
  more are logged and cut. The unlock rules stay in code (`AuraChoice::Allows`, `PortalChoice::Allows`); a row the code
  does not know never equips.
- Previews work the way the stock Chronicle reward animations do: pre-rendered flipbook sprites (the stock ones are
  291 x 410, 54 frames, in `PANEL\Chronicle\RewardAnims`) played by an `AnimatedImageWidget` at 30 fps, looping.
  Ours are 48 frames at 210 x 296.
- They are derived from Blizzard art, so they are not in git (`.gitignore`). They ship the way the 2.5D maps do
  (#2418): the release workflow runs `tools/cosmetics_art.py` on the owner's runner, and the release package carries
  the finished sprites. Players run nothing and need no toolkit or GPU work. A dev install without them renders them
  once (`install.ps1`, cached); without them the plugin keeps the tab off.
- How `tools/cosmetics_art.py` makes them:
  - It renders 60 frames of each row's effect alone with the toolkit's AssetKit effect renderer, from the mod's and
    the game's files, and cross-fades them into a 48-frame loop.
  - It renders with no ground, so the ground plane does not cut off the effect, in a 700 x 800 field that every
    frame must fade out inside.
  - Each effect is framed whole, never cropped, and centred on a dark vignette, with no character, ground or
    portrait. Options that can be locked also get a grey twin.
  - It also writes the inset frame and the scroll track, cut from the game's Chronicle sprites.
  - The aura's faint straight edge is its own glow card: the billboard mask stops at about 5 %, and the game draws it
    the same way, over terrain.
- A click calls `EquipCosmetic` (`plugin/core-rules/chat_commands.cpp`): a typed write of the choice through the
  per-character save queue, which checks the unlock again and routes a guest's choice to the host. It runs no chat
  command and prints nothing.
- Backlight options, in order: **None** (always available, a bronze no-entry tile, tooltip "No backlight"), the native
  **Chronicle Backlight**, **Level 99** (unlocked at level 99) and the Diablo Clone, Rathma and Lucion auras.
  Town Portal: Default (blue), the native **Chronicle Portal** (gold) and Angelic. See
  [Chronicle rewards](#native-chronicle-rewards).
- A character with no stored backlight shows nothing, also at level 99. None is a stored choice (1): it stays off
  through restarts, level-ups and later unlocks, and never erases an unlock.
- While Cosmetics shows, the grid is hidden and disabled (a hidden grid still took clicks between tiles and picked up
  items). Equipment slots, gold and the padlock stay usable.

## Files

- Code: `plugin/core-rules/cosmetics/tab.cpp` and `tab_view.h`, with the host check
  `plugin/tests/cosmetics_tab_check.cpp`.
- Data: the options table, and the widgets at the end of `playerinventoryoriginallayouthd.json`. The expansion layout
  lists them by name and repeats the picker with its children, because it drops base children it does not list.
- Art: `tools/cosmetics_art.py`, with its test `tools/tests/test_cosmetics_art.py`.
- Chronicle sync: `plugin/core-rules/cosmetics/chronicle.h` (pure `Decide`, checked by `cosmetics_tab_check`) and
  `chronicle.cpp`.
- Saves: `cosmetic_aura` and `cosmetic_portal` in `plugin/common/player_store.cpp` (schema 8 widens both choice lists).

## Coverage

| Case | State |
|---|---|
| Mouse HD, Expansion inventory | checked in game (below) |
| Mouse HD, Classic inventory | same layout file, but not checked in game |
| Controller layouts | not offered and not checked: `InventoryLockOnArt` keeps the tab off there. Pad navigation still needs a design. **Fallback:** `/aura` and `/portal` stay until then; they cannot pick None or a Chronicle reward |
| Legacy (G) view | not offered and not checked: that layout has no tab widgets. Same `/aura` and `/portal` fallback |
| TCP/IP guest | `EquipCosmetic` uses the existing replica path; native Chronicle state is sent by each client for itself; not checked in game |
| Footsteps (native Chronicle "Sets" reward, state 219) | not wired: it needs a third category, its layout and art. The Chronicle panel still toggles it on its own |
| More than 24 options in a category | cut to 24 with a log line |
| Size | about 150 MB of local preview sprites (10 flipbooks and their low-end copies) |

## Native Chronicle rewards

D2R's Chronicle panel toggles three rewards. D2RCore 1.4.0 keeps them in a table at RVA `0x795300`:

| Reward | Chronicle category | State | Setting (per save folder `Settings.json`) |
|---|---|---|---|
| Backlight | 1, uniques | 218 `chroniclebacklight` | `Uniques Reward` |
| Footsteps | 0, sets | 219 `chroniclefootprints` | `Sets Reward` |
| Town Portal (gold) | 2, runewords | 220 `chronicleportal` | `Runewords Reward` |

- The client asks for a reward with packet `0x65` (13 bytes: `u8 0x65`, `u32 state`, `u32 on`, `u32 extra`). The server
  handler (D2RCore `0x43de60`) checks the category's completion for both on and off; the tab never fakes it.
- The tab shows Chronicle Backlight and Chronicle Portal as normal rows. They unlock when the character's Chronicle
  category is complete (`ChronicleCompletion` >= 1.0), and their previews are the stock
  `PANEL\Chronicle\RewardAnims` sprites (per class for the backlight). Locked, they show a grey still.
- One choice per category: the stored PD2R choice is the truth, and the native setting mirrors it. Picking Chronicle
  sets the setting to 1 and sends `0x65 on`; picking anything else (None included) sets it to 0 and sends off. A
  change made in the Chronicle panel is adopted as the stored choice (on = Chronicle, off = None or Blue), so the two
  never disagree or stack.
- First load of a character with no stored choice adopts the current native setting: Chronicle if it is on and earned,
  else None (backlight) or Default (portal). `/portal default` clears the portal choice and adopts again.
- Angelic stays host-applied (stat 364); while it is equipped the client leaves state 220 to the host.
- D2R functions, found by unique signatures in `chronicle.cpp`: setting get `0xa07480`, setting set `0xa07d10`, send to
  server `0xee2a0`, Chronicle completion `0x3d8870` (D2R 1.4.0 image `0x69a774a9`).

## Game check (backlight None and Chronicle, 2026-12-14)

Loader 1.4.0-beta, Slot 4, the installed build, a disposable save folder with copies of a level 1 Paladin and two
level 99 Warlocks, and a fresh player database (no unlocks).

| Check | Result |
|---|---|
| Level 1, no unlocks: picker shows exactly None, Chronicle Backlight, Level 99 and the three bosses; None equipped | pass |
| Level 99, no unlocks: no glow on the character; Level 99 in colour, the rest grey | pass |
| Level 99 equipped: green glow; None: glow gone at once | pass |
| Save and Exit, reload: None kept, no glow | pass |
| Diablo Clone unlocked (database rows) after None: None stays, Diablo Clone turns red-unlocked | pass |
| Diablo Clone equipped: red glow; None again: gone | pass |
| Locked Chronicle Backlight and Chronicle Portal: requirement tooltip, click equips nothing | pass |
| Second character keeps its own None while the first wears Diablo Clone | pass |
| First load stores None and Default (portal 3) for every character | pass |
| Inventory picks up and puts down an item after using the tab | pass |
| A completed Chronicle category (native on/off, replacing PD2R effects, panel sync) | not checked: no save with a complete category and no cheat for it. `Decide` is covered by the host check |

## Earlier game check

Loader 1.4.0-beta, Slot 4, a disposable save folder holding copies of level 99 Expansion characters. The unlocks came
from fixture rows in that folder's player database: 1,000,000 kills plus solo Tier 2 Diablo Clone and Rathma. Lucion
stayed locked. The slot ran the 14-backlight test table.

Animated build (the latest):

| Check | Result |
|---|---|
| Collapsed: two large previews centred; open: a column of two beside three-wide cards, scroll track shown | pass |
| Previews animate in game (successive captures differ; `picker_anim.gif`) | pass |
| Previews show the whole effect, its glow fading out before the slot's edge (red and blue checked at 2x) | pass |
| Diablo Clone (second row) equips: "Cosmetic aura saved.", red aura; Rathma (third row, after scrolling) equips back | pass |
| Wheel scrolls; hovering locked Lucion shows its rule under the card and equips nothing | pass |
| Clicks in the gaps between cards pick up no item; Inventory keeps every item afterwards | pass |

Scroll picker build:

| Check | Result |
|---|---|
| Backlight opens 14 options in rows of six; the third row is cut off and the scroll track shows | pass |
| The wheel and the up arrow scroll; the category previews stay still | pass |
| Rathma (second row) equips after a scroll: "Cosmetic aura saved.", the aura turns blue, gold and check move | pass |
| Closing and reopening the picker, and restarting the game, keep Rathma selected | pass |
| Hovering Lucion or a fixture: grey effect, rule in a tooltip under the tile; the click equips nothing | pass |
| Town Portal opens two centred options with no scrollbar | pass |
| A click in the gap between tiles picks up no item; Inventory picks up and drops items again afterwards | pass |
| Side by side with the stock Chronicle rewards panel at 1080p | done: same border and corners; stock tiles are larger and warmer |

Earlier builds also passed: separate choices for each character across Save and Exit, and Default restoring the green
level 99 aura.

A disabled button shows no tooltip in game, so locked tiles stay enabled and their clicks are ignored instead.
