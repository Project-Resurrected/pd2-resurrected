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
the widgets at the end of `playerinventoryoriginallayouthd.json` (listed by name in the expansion layout, which
drops base children it does not list) and four
`panel/pd2r/cosmetics_*` sprites from `tools/make_cosmetics_tab_art.py`.

## Coverage

| Case | State |
|---|---|
| Mouse HD, Expansion inventory | checked in game (below) |
| Mouse HD, Classic inventory | same layout file, but not checked in game |
| Controller layouts | not offered and not checked: `InventoryLockOnArt` keeps the tab off there. Pad navigation still needs a design. |
| Legacy (G) view | not offered and not checked: that layout has no tab widgets |
| TCP/IP guest | uses the existing replica path of `/portal` and `/aura`; not checked in game |

## Game check

Loader 1.4.0-beta, Slot 4, a disposable save folder holding copies of two level 99 Expansion characters.
The unlocks came from fixture rows in that folder's player database: 1,000,000 kills plus solo Tier 2 Diablo Clone
and Rathma. Lucion stayed locked.

| Check | Result |
|---|---|
| The tabs replace the title; the panel opens on Inventory and reopens on Inventory | pass |
| Cosmetics hides the grid and shows both rows, the current choice, the requirements and the selection frame | pass |
| A locked option (Angelic, then Lucion) does nothing: no write, no message, no change | pass |
| Default restores the native portal and the green level 99 aura, with the existing chat confirmations | pass |
| Owned choices apply at once: Diablo Clone turns the glow red and Rathma turns it blue | pass |
| Unlocks are shared; choices stay separate for each character and persist across Save and Exit and a restart | pass |
| An item held on the cursor stays held when the backdrop is clicked; it goes back into the grid normally | pass |
| Ctrl/Shift clicks, equipment swaps, gold and the padlock with the tab open | not checked |
| Angelic Portal cast while selected | not checked (#3330 checked the effect) |

Finding: locked buttons look nearly the same as owned ones. Only the requirement note marks them. Make the disabled
frame much darker before review.
