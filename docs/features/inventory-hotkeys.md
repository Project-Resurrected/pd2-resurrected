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

## How

Left clicks arrive as the SDK's item interaction event. D2R sends none for a right click, so the grid widget's right-click
handler (93847 `0x2c3310`) is hooked by signature; every other right click goes to D2R unchanged. Moves and identify are SDK
item transactions (`executeExistingItemTransaction`) on the game thread. The SDK reaches no Gems, Materials or Runes tab, so a stash move of an inventory item those tabs take runs D2R's own Ctrl + click deposit on the UI thread, both found by signature: the gate 93847 `0x15a0b0` (stash open, the item's class in the tabs' table) and the grid's deposit `0x2aaaa0` (sends the tab deposit 0x63), as the grid's left click `0x2c7540` calls them (#1774). A drop blanks D2R's panel-open table around the call so the game takes its inventory-only drop path. Identify sources are Almanac `rid`, tome `ibk` (never its last charge: the SDK cannot set a stack to 0, so D2R's own right-click use spends that one) and scroll `isc`: the first one in the inventory is used.

## Guest Cube moves and reserved deposits (#2130)

Ctrl + Shift + right click moves an item between the backpack and a carried Cube. The host resolves the sender on the game thread, checks the source cell, quantity, empty cursor and backpack lock, then runs the same Cube move or capped split. The guest gets no extra move sound. Shift + right click on an eligible backpack item with Maps or Bossing open uses the same deposit request as Ctrl + click (#3322). Native drop and stock tab deposits keep their original paths.

Stash-to-Cube moves and stack-tab withdrawal top-up still need guest support. Channel 4 accepts only backpack and Cube sources. The guest's selected tab alone cannot establish stash access on the host.

## Regression check (#2123)

| Setup | Action | Expected |
|---|---|---|
| Level 99, Hell; Almanac in inventory; multiple unidentified inventory and Cube items, one in stash | Shift + left click an unidentified inventory item | Inventory and Cube identify together, stash item stays unidentified, Almanac remains |
| Same items, identify tome or scroll instead of Almanac | Shift + left click one unidentified item | Only clicked item identifies; one charge or scroll is spent |

Offline: `almanac_identify_check` exercises the operation collector with multiple inventory/Cube targets, an already identified item, a duplicate clicked target, and stash/equipment/custom-page exclusions.
