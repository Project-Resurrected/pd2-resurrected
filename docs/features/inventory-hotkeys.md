# Inventory hotkeys

core-ui's `hotkeys` part gives the inventory, stash and Cube PD2's mouse binds (#1567):

| Action | Default | What it does |
|---|---|---|
| `drop` | Ctrl + right click | Drops the item (D2R's own drop path), with the stash, Cube, trade or any other panel open |
| `stash` | Shift + right click | Moves the item to the stash, or back to the inventory; only with the stash panel open, on either button (with it shut the click stays D2R's, #2619). A Gems, Materials or Runes tab item goes to its tab cell and a map of the base the Maps tab shows goes onto the Maps tab, as Ctrl + click puts them (#1773, #1774) |
| `cube` | Ctrl + Shift + right click | Moves the item to the Cube (back from the Cube), even with the Cube closed and any other panel open. A stash stack past its max stack (50; stash tabs hold 255) sends 50 and the rest stays home (#2899): one SDK transaction when the SDK reads the count, else (map currency, boss parts: #1628) 50 made in the Cube and the source cut natively, each read back and undone on failure |
| `identify` | Shift + left click | With a Horadric Almanac in the inventory, identifies the clicked item plus all unidentified inventory and Cube items. A Tome of Identify (one charge, never its last) or Scroll of Identify identifies only the clicked item |

A full destination leaves the item in place. Stash moves require an open stash panel.
Local moves and drops play the item drop sound. Local identification plays the identify cursor sound.
Shift + left click on an identified item still equips it. The sections below describe which shortcuts
TCP/IP guests can use with the default bindings (#2130).

## Stack split

core-ui's `split` part: with a stack held, Ctrl + left click puts one item down and keeps the rest on the cursor (#316,
[stack-split](../research/items/stack-split.md)). As in PD2, tomes, throwables (throwing knives, axes, javelins and
potions) and ammo (arrows, bolts) never split (#1789): the stack goes down whole, and the log reads `split: refused`.
PD2 prices a throwing weapon as one item whatever its stack size, buying and selling (#1539,
[item-prices](../research/items/item-prices.md)), so a split would turn one bought stack into many full-price sales.
On a Shared stash tab (#1820) the SDK reads the stack's count as 0 and refuses `splitStack`, so the split goes through the
inventory: the stack moves there, splits, and the item left down moves back to its page and cell. With no free inventory
cell the stack stays down whole and the log reads `split: refused, no room in the inventory`.
The move back home took over the client's cursor, so the rest was held but not drawn until the next click put it down
([#2097](https://github.com/synpoox/pd2-resurrected/issues/2097)). After that move an `editItem` of the cursor stack to its
own count sends it again, as `ResendCursor` does for the stash ([stash-affinity](stash-affinity.md)); the `split:` line ends
with `(resent 0)` after a shared-page split, `(resent 2)` elsewhere.

## Rebinding

`<game>\mods\<mod>\d2rloader\config\core-ui-hotkeys.toml` is written on first run. Each line is `action = "modifiers+button"`
(modifiers `shift`, `ctrl`, `alt`; button `left` or `right`; `off` turns an action off). Restart the game after a change.
`drop` must stay `ctrl+right` or be off. The tooltip labels name the default binds only. There is no Options > Controls
entry: the SDK input service binds keys, not mouse chords.

## Ordinary TCP/IP stash moves (#2130)

Guests can Shift + right click an ordinary backpack item to send it to the selected personal or shared stash tab.
The same click on a stored item sends it back to the backpack. Open both panels and leave the cursor empty.
The inventory padlock still protects the lower rows. Reserved items and pages keep their own routing.

The guest has no authoritative SDK game thread. The right-click handler uses the native grid quick move with the
clicked cell. D2R sends the request and the host validates it as for Ctrl + left click. This adds no server permission.
On builds 93847 and 95032 the seven signatures in `guest_stash.cpp` each matched once. The left-click handler
(`0x2c7540`) checks grid access, owner, cursor, interaction mode, item and target before the stash branch.
It checks withdrawal (`0x15a2f0`) before special and ordinary deposit (`0x15a0b0`, `0x15a340`).
Grid slot `+0xd8` (`0x2c73d0`, widget, pointer to packed cell, destination byte 0 or 4) repeats only the deposit check.

For a LAN check, move one ordinary item both ways on each tab and rejoin to verify one copy.
Repeat with a full destination and a locked lower-row source. Both should leave the item in place.

## How

Left clicks arrive as the SDK's item interaction event. D2R sends none for a right click, so the grid widget's right-click
handler (93847 `0x2c3310`) is hooked by signature; every other right click goes to D2R unchanged. Moves and identify are SDK
item transactions (`executeExistingItemTransaction`) on the game thread. The SDK reaches no Gems, Materials or Runes tab, so a stash move of an inventory item those tabs take runs D2R's own Ctrl + click deposit on the UI thread, both found by signature: the gate 93847 `0x15a0b0` (stash open, the item's class in the tabs' table) and the grid's deposit `0x2aaaa0` (sends the tab deposit 0x63), as the grid's left click `0x2c7540` calls them (#1774). A drop blanks D2R's panel-open table around the call so the game takes its inventory-only drop path. Identify sources are Almanac `rid`, tome `ibk` (never its last charge: the SDK cannot set a stack to 0, so D2R's own right-click use spends that one) and scroll `isc`: the first one in the inventory is used.

## Guest Cube moves and reserved deposits (#2130)

Ctrl + Shift + right click moves an item between the backpack and a carried Cube. The host resolves the sender on the game thread, checks the source cell, quantity, empty cursor and backpack lock, then runs the same Cube move or capped split. The guest gets no extra move sound. Shift + right click on an eligible backpack item with Maps or Bossing open uses the same deposit request as Ctrl + click (#3322). Native drop and stock tab deposits keep their original paths.

On Personal or ordinary Shared pages, guests can Ctrl + Shift + right click a ring, amulet or jewel.
Carry the Cube, unlock the backpack, empty the cursor and leave space in both grids. Keep the tab open.
The stock withdrawal moves the item to the backpack first. Only when the same item appears there does the
guest send its current cell and quantity over channel 4. The host still accepts only backpack and Cube sources.

This takes two moves. Closing or switching tabs, rearranging either grid, losing the connection or waiting
more than 1.5 seconds can interrupt the shortcut. A completed withdrawal then leaves the item in the backpack.
Check there before retrying. Stacks, reserved pages and stock stack tabs are outside this shortcut.

The stock Ctrl + Shift branch at `0x2c7540` gates destination 3 on a carried Cube and BankTabs indices 2–4
(`0x23bac0`). Personal and Shared use indices 0 and 1. The shortcut checks the selected index (`0x23af50`),
owner (`0x15eec0`) and available Cube space (`0x15a170`), then asks the grid only for destination 0.

## Regression check (#2123)

| Setup | Action | Expected |
|---|---|---|
| Level 99, Hell; Almanac in inventory; multiple unidentified inventory and Cube items, one in stash | Shift + left click an unidentified inventory item | Inventory and Cube identify together, stash item stays unidentified, Almanac remains |
| Same items, identify tome or scroll instead of Almanac | Shift + left click one unidentified item | Only clicked item identifies; one charge or scroll is spent |

Offline: `almanac_identify_check` exercises the operation collector with multiple inventory/Cube targets, an already identified item, a duplicate clicked target, and stash/equipment/custom-page exclusions.
