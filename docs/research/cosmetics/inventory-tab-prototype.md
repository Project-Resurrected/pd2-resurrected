# Inventory Cosmetics tab prototype

Prototype for an **Inventory | Cosmetics** header in the inventory panel. It is placed like Path of Exile 1's Cosmetics
tab and drawn with PD2R and D2R art. It is not yet filed as an issue or PR.

## What it does

- The panel title is replaced by two header tabs, Inventory and Cosmetics. The panel always opens on Inventory.
- Cosmetics covers the backpack grid with one compact icon box per category, Town Portal and Backlight (the cosmetic
  aura). Each box shows the equipped option's icon. There is no permanent text: names show in hover tooltips.
- Clicking a box opens a picker row of icon cells. Clicking the box again closes it, and more than eight options would
  page with Prev and Next. Clicking an unlocked cell equips it. A locked cell is dimmed under a padlock and ignores
  clicks. Its tooltip names the existing unlock rule.
- The art is existing art: PD2R stash slot cells (`stash_base_slot`, `stash_base_select`), the inventory padlock, and
  existing item icons. Town Portal: town portal scroll, scarab. Backlight: `invcrfu`, Diablo's soul, Rathma's tome,
  Lucion's crest. The art script now makes only the tabs, the backdrop and a dimmer.
- A click runs the same code as `/portal <choice>` and `/aura <choice>` (`SelectCosmetic` in
  `plugin/core-rules/chat_commands.cpp`), which checks the unlock again. Per-character saving, guest routing and the
  chat confirmations are the existing ones. The prototype adds no state, no effect and no persistence.
- While Cosmetics shows, the grid is hidden. Equipment slots, gold and the padlock stay usable.

## Files

`plugin/core-rules/cosmetics/tab.cpp` and `tab_view.h`, the host check `plugin/tests/cosmetics_tab_check.cpp`,
the widgets at the end of `playerinventoryoriginallayouthd.json` (listed by name in the expansion layout, which
drops base children it does not list) and the `panel/pd2r/cosmetics_*` sprites from `tools/make_cosmetics_tab_art.py`.

## Coverage

| Case | State |
|---|---|
| Mouse HD, Expansion inventory | checked in game (below) |
| Mouse HD, Classic inventory | same layout file, but not checked in game |
| Controller layouts | not offered and not checked: `InventoryLockOnArt` keeps the tab off there. Pad navigation still needs a design. |
| Legacy (G) view | not offered and not checked: that layout has no tab widgets |
| TCP/IP guest | uses the existing replica path of `/portal` and `/aura`; not checked in game |
| Picker paging (more than 8 options) | covered only by the host check: no category has that many options |

## Game check

Loader 1.4.0-beta, Slot 4, a disposable save folder holding copies of two level 99 Expansion characters.
The unlocks came from fixture rows in that folder's player database: 1,000,000 kills plus solo Tier 2 Diablo Clone
and Rathma. Lucion stayed locked.

| Check | Result |
|---|---|
| The collapsed tab shows two icon boxes with the equipped icons; the box tooltip names the category and choice | pass |
| A box opens its picker; the equipped cell is framed, and Lucion is dimmed under a padlock | pass |
| Hovering locked Lucion shows "Lucion / Requires a solo Tier 2 Lucion kill"; clicking it equips nothing and posts no message | pass |
| Clicking Diablo Clone, then Rathma, equips it: the glow turns red, then blue, the box icon updates, and chat confirms | pass |
| Default restores the green level 99 aura | pass |
| Choices stay separate for each character across Save and Exit | pass |
| Inventory shows the grid and items again after Cosmetics | pass |

In an earlier build, a disabled button showed no tooltip in game, so locked cells stay enabled and their clicks are
ignored instead.
