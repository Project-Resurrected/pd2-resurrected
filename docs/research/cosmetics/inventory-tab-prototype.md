# Inventory Cosmetics tab prototype

Prototype for an **Inventory | Cosmetics** header in the inventory panel. It is placed like Path of Exile 1's Cosmetics
tab and drawn with PD2R and D2R art. It is not yet filed as an issue or PR.

## What it does

- The panel title is replaced by two header tabs, Inventory and Cosmetics. Each time the panel opens, it starts on
  Inventory.
- Cosmetics covers the backpack grid with exactly two rows: **Town Portal** (Default, Angelic) and **Backlight**, the
  cosmetic aura (Default, Diablo Clone, Rathma, Lucion). Each row shows the current choice, frames the selected option,
  disables locked options and states the existing unlock requirement.
- While Cosmetics is shown, the grid is hidden. Equipment slots, gold and the padlock stay usable.
- A click runs the same code as `/portal <choice>` and `/aura <choice>` (`SelectCosmetic` in
  `plugin/core-rules/chat_commands.cpp`). The account unlock check, the per-character rows, guest routing and the chat
  confirmations are the existing ones. The prototype adds no state, no effect and no persistence.
- The clock thread reads the stored choices once a second while the tab is open (`PollTab`).

## Files

`plugin/core-rules/cosmetics/tab.cpp` and `tab_view.h`, the host check `plugin/tests/cosmetics_tab_check.cpp`,
the widgets at the end of `playerinventoryoriginallayouthd.json` (the expansion layout inherits them) and four
`panel/pd2r/cosmetics_*` sprites from `tools/make_cosmetics_tab_art.py`.

## Coverage

| Case | State |
|---|---|
| Mouse HD, Classic and Expansion inventory | built; not yet checked in game |
| Controller layouts | not offered: the widgets are inherited hidden and stay hidden (`InventoryLockOnArt` marks these layouts). Pad navigation still needs a design. |
| Legacy (G) view | not offered: that layout has no tab widgets |
| TCP/IP guest | uses the existing replica path of `/portal` and `/aura`; not checked in game |

## Pending game check (Loader 1.4.0-beta, disposable profile)

1. The tabs replace the title; the panel opens on Inventory; the Cosmetics view hides the grid.
2. Locked Angelic and boss options are disabled, and clicking them does nothing. Default always works.
3. Selections persist per character across Save and Exit, reload and a second character.
4. Item handling is unchanged: moving items, Ctrl/Shift clicks, equipment slots, gold and the padlock. Reopening the
   panel restores the grid. Check that an item held on the cursor cannot be dropped or placed while the Cosmetics view
   is open.
5. Look: the text fits, the selection frame lines up and the lowend textures work.
