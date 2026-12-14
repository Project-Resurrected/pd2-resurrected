# Inventory Cosmetics tab prototype

Prototype for an **Inventory | Cosmetics** header in the inventory panel. It is placed like Path of Exile 1's Cosmetics
tab and drawn with PD2R and D2R art. It is not yet filed as an issue or PR.

## What it does

- The panel title is replaced by two header tabs, Inventory and Cosmetics. The panel always opens on Inventory.
- Cosmetics covers the backpack grid with an inset panel: charcoal stone from the PD2R inventory background inside the
  border, corners and inner shadow of the stock Chronicle rewards panel. One framed preview per category, Town Portal
  and Backlight (the cosmetic aura), shows the equipped option. Names show in hover tooltips only.
- Clicking a preview opens a picker below it. The picker is a native scroll view (`ScrollViewWidget`) six previews wide.
  It clips to about two and a half rows, so a third row shows cut off when there is more to see. The mouse wheel and the stock arrows scroll it,
  and the stock Chronicle scroll track appears only when the options overflow. One short row is centred, so two
  options sit together in the middle. The category previews above stay where they are while the picker scrolls.
  Reopening keeps the selection; the scroll position is the view's own.
- Clicking an unlocked option equips it: gold frame and check. A locked option shows the same effect in grey with no
  lock or label. Clicking it does nothing, and its tooltip, under the tile, names the existing unlock rule.
- The options come from `data/global/excel/d2rloader/core-rules/cosmetics.txt` (a D2RLoader custom table): category,
  command, choice, name, note, requirement, preview and the effect to draw. The picker holds 24 tiles per category;
  more are logged and cut. The unlock rules stay in code (`AuraChoice::Allows`, `PortalChoice::Allows`); a row the code
  does not know never equips.
- Previews are drawn at install from the local D2R, not kept in git. `tools/cosmetics_art.py` (run by `install.ps1`)
  renders each row's effect alone with the toolkit's offline effect renderer (AssetKit), from the mod's and the
  game's own files. It frames each effect like the stock Chronicle previews: centred on a dark vignette, with no
  character, ground or portrait. It also writes a grey twin for locked options, and it cuts the frame and the scroll
  track from the game's Chronicle sprites. Renders are cached under `out/cosmetics-render/`.
- A click runs the same code as `/portal <choice>` and `/aura <choice>` (`SelectCosmetic` in
  `plugin/core-rules/chat_commands.cpp`), which checks the unlock again. Per-character saving, guest routing and the
  chat confirmations are the existing ones. The prototype adds no state, no effect and no persistence.
- While Cosmetics shows, the grid is hidden and disabled (a hidden grid still took clicks between tiles and picked up
  items). Equipment slots, gold and the padlock stay usable.

## Files

- Code: `plugin/core-rules/cosmetics/tab.cpp` and `tab_view.h`, with the host check
  `plugin/tests/cosmetics_tab_check.cpp`.
- Data: the options table, and the widgets at the end of `playerinventoryoriginallayouthd.json`. The expansion layout
  lists them by name and repeats the picker with its children, because it drops base children it does not list.
- Art: `tools/cosmetics_art.py`, with its test `tools/tests/test_cosmetics_art.py`.
- `tools/tests/fixtures/cosmetics-many.txt` is a test-only table of 14 backlights. It holds the 4 real ones plus
  "Fixture" rows with choices 901 and up, which never equip. It is never installed by default.

## Coverage

| Case | State |
|---|---|
| Mouse HD, Expansion inventory | checked in game (below) |
| Mouse HD, Classic inventory | same layout file, but not checked in game |
| Controller layouts | not offered and not checked: `InventoryLockOnArt` keeps the tab off there. Pad navigation still needs a design. |
| Legacy (G) view | not offered and not checked: that layout has no tab widgets |
| TCP/IP guest | uses the existing replica path of `/portal` and `/aura`; not checked in game |
| More than 24 options in a category | cut to 24 with a log line |
| Install without a GPU or the toolkit | the art step fails the install; no fallback art |

## Game check

Loader 1.4.0-beta, Slot 4, a disposable save folder holding copies of level 99 Expansion characters. The unlocks came
from fixture rows in that folder's player database: 1,000,000 kills plus solo Tier 2 Diablo Clone and Rathma. Lucion
stayed locked. The slot ran the 14-backlight test table.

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
