# Inventory hotkeys

core-ui's `hotkeys` part gives the inventory, stash and Cube PD2's mouse binds (#1567).
The table describes local play. Guest shortcuts are covered below.

| Action | Default | What it does |
|---|---|---|
| `drop` | Ctrl + right click | Drops the item (D2R's own drop path), with the stash, Cube, trade or any other panel open |
| `stash` | Shift + right click | Moves the item to the stash, or back to the inventory; only with the stash panel open, on either button (with it shut the click stays D2R's, #2619). A Gems, Materials or Runes tab item goes to its tab cell and a map of the base the Maps tab shows goes onto the Maps tab, as Ctrl + click puts them (#1773, #1774) |
| `cube` | Ctrl + Shift + right click | Moves the item to the Cube (back from the Cube), even with the Cube closed and any other panel open. A stash stack past its max stack (50; stash tabs hold 255) sends 50 and the rest stays home (#2899): one SDK transaction when the SDK reads the count, else (map currency, boss parts: #1628) 50 made in the Cube and the source cut natively, each read back and undone on failure |
| `identify` | Shift + left click | With a Horadric Almanac in the inventory, identifies the clicked item plus all unidentified inventory and Cube items. A Tome of Identify (one charge, never its last) or Scroll of Identify identifies only the clicked item |

A move that has no room leaves the item where it was. The stash move still needs the stash panel open (no remote stash). Every action plays its game sound: the item drop sound for drop and moves, the identify cursor sound for identify. Shift + left click on an identified item is still D2R's own equip. Host and single player only.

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

## Guest identify (#2130)

With an empty cursor, Shift + left click an unidentified item in your backpack or Cube.
Keep the source in your backpack. A Horadric Almanac identifies the backpack and Cube together.
Otherwise the shortcut uses a Tome of Identify with at least two charges, then a loose scroll.
It skips the last tome charge. Stash targets, custom pages and other binds are outside this guest shortcut.
The Almanac's host spell only sweeps the backpack and Cube. An identified item keeps its normal click.

On build 95032 (Loader 1.4.0), the grid's left-click slot calls `ActivateInventoryGridWidget`.
Its item listener runs before the original grid action. The guest calls native inventory use once
and consumes the Almanac click. For a tome or scroll it returns Continue only after the grid's getters
report mode 5 and the selected client item. The original click then supplies the target. D2R checks
and spends the source on the host, including removal of a lone scroll. No plugin debit or destroy runs.
The use signature and the mode/source call pair each matched once in the 95032 image.

The cursor mode also tracks mouse animation. On 95032 the cursor update (`0x14e1d0`) enters mode 1
after five idle seconds. Mouse motion (`0x14fae0` → `0x14f380`) reverses the hand animation in mode 2.
The cursor table sends mode 2 back to 0. These three modes require an empty SDK cursor and no active
source for the shortcut. Mode 3 can carry an item. Modes 5 and 6 are targeting. All other modes
keep their native action.

LAN check with a host and one guest. Give the guest an unidentified backpack item, a Cube
item and a stash control, plus an Almanac, a two-charge tome and a scroll. Click the Cube item and
check the sweep and unchanged supplies. Stash the Almanac and repeat on two fresh targets. Expect one
tome charge spent, then the scroll gone with one charge still in the tome. Try another unidentified
item with only the last charge and check that it stays unidentified. Keep the inventory open between
clicks. Retrieve the Almanac with Shift + right click and repeat the sweep with the stash open.
Verify both inventories after rejoining, including the unchanged host and stash controls.

## Rebinding

`<game>\mods\<mod>\d2rloader\config\core-ui-hotkeys.toml` is written on first run. Each line is `action = "modifiers+button"`
(modifiers `shift`, `ctrl`, `alt`; button `left` or `right`; `off` turns an action off). Restart the game after a change.
`drop` must stay `ctrl+right` or be off. The tooltip labels name the default binds only. There is no Options > Controls
entry: the SDK input service binds keys, not mouse chords.

## How

Left clicks arrive as the SDK's item interaction event. D2R sends none for a right click, so the grid widget's right-click
handler (93847 `0x2c3310`) is hooked by signature; every other right click goes to D2R unchanged. Local moves and identify are SDK
item transactions (`executeExistingItemTransaction`) on the game thread. The SDK reaches no Gems, Materials or Runes tab, so a stash move of an inventory item those tabs take runs D2R's own Ctrl + click deposit on the UI thread, both found by signature: the gate 93847 `0x15a0b0` (stash open, the item's class in the tabs' table) and the grid's deposit `0x2aaaa0` (sends the tab deposit 0x63), as the grid's left click `0x2c7540` calls them (#1774). A drop blanks D2R's panel-open table around the call so the game takes its inventory-only drop path. Identify sources are Almanac `rid`, tome `ibk` (never its last charge: the SDK cannot set a stack to 0, so D2R's own right-click use spends that one) and scroll `isc`: the first one in the inventory is used.

## Regression check (#2123)

| Setup | Action | Expected |
|---|---|---|
| Level 99, Hell; Almanac in inventory; multiple unidentified inventory and Cube items, one in stash | Shift + left click an unidentified inventory item | Inventory and Cube identify together, stash item stays unidentified, Almanac remains |
| Same items, identify tome or scroll instead of Almanac | Shift + left click one unidentified item | Only clicked item identifies; one charge or scroll is spent |

Offline: `almanac_identify_check` exercises the operation collector with multiple inventory/Cube targets, an already identified item, a duplicate clicked target, and stash/equipment/custom-page exclusions.
