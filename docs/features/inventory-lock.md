# Lock Inventory

PD2's Lock Inventory ([#1578](https://github.com/synpoox/pd2-resurrected/issues/1578)): a padlock at the bottom right of the
inventory panel. Locked, clicks, Ctrl/Shift clicks and the pad cannot put an item on, take it off or swap it on the player's or
the mercenary's body slots. Click it again to unlock. Weapon swap (W) still works: it changes no item. The lock also covers charms in the charm rows, inventory rows 5-8
([#1727](https://github.com/synpoox/pd2-resurrected/issues/1727)): no taking an item out of them and no putting one in.

## How it works

- **Button.** Two `ButtonWidget`s at one spot in `playerinventoryoriginallayouthd.json` (the expansion layout lists them), x 977,
  y 1690 beside the gold field: `InventoryLock` (unlocked art) and `InventoryLockOn` (locked art). A frame watch shows only the
  one matching the lock (shown and enabled: a hidden button still takes the hover and hid the other's tooltip, #1659); the
  loader's widget service cannot set a toggle button's state, but it can show and hide widgets. Art:
  `PANEL\pd2r\inventory_lock` (`files/data/hd/global/ui/panel/pd2r/`, HD 96 px, just under the 98 px cell, and lowend), PD2's padlock
  (`buysellbtn.dc6` frames 24-27, upscaled in `merge/art/ui/`) altered by `tools/make_inventory_lock.py`: gold and bronze metal,
  a taller shackle, a soft bevel (frames: unlocked, pressed, locked, pressed; rerun it to redraw).
- **Legacy.** `playerinventoryoriginallayout.json` (the expansion layout lists them) holds the same two buttons at x 277, y 462 in
  the bottom strip, art `PANEL\pd2r_inventory_lock` (`files/data/global/ui/panel/pd2r_inventory_lock.dc6`, 28 px, just under the 29 px cell, the HD frames
  scaled by `tools/make_inventory_lock.py`).
- **Toggle.** The click sends `PanelManager:OpenPanel:core-ui/InventoryLock`; core-ui's `lock` part catches it, flips the lock and
  consumes it. The lock carries over to the next game and is saved per character, as PD2 saves it: while locked,
  `<mod>/d2rloader/config/inventory-lock-<name>.locked` exists, and `inventory-lock.locked` holds the last lock in use, which the
  padlock shows on entry. When the local character is ready, the plugin reads their saved lock.
- **Block.** Core-ui uses the loader's client command wrappers to look up the sender and refuse moves for that player
  while their lock is on. The player whose move is refused, and nobody else, hears their class's "it's locked" line, as in PD2
  (`0x10394d50` -> `0x1037f3b0` -> `0x1037f330`; sounds.txt `<class>_needkey_2`, `LockedLines`); the hotkeys below that never reach the
  wrapper stay silent. In TCP/IP, each guest sends their preference to the host over a private plugin channel.
  The filter (`ChangesEquipment` in `plugin/core-ui/inventory_lock.h`) covers 0x1a-0x1e,
  0x21 and their player-id forms 0x56-0x5a (0x58 is Shift+click unequip); 0x51 and 0x5b for the mercenary's slots; 0x5c (drop to
  the ground) only from a body slot; and the list forms 0x22 and 0x60 when they name a worn item.
- **Charm rows.** The same wrappers drop, while locked, the messages that take an item out of inventory rows 5-8 or swap one out:
  0x19 (take it), 0x54 and 0x55 (Ctrl+click or the pad's quick-move to the own stash or Cube, and to a shared page: client `0x15f8b0`, #3877; the item is sent again), 0x5c (Ctrl+click drop), 0x1f (swap with the cursor item, so a tall item dropped above row 5 onto a charm is
  refused too), and the list forms 0x22 and 0x60, each when a stored inventory item they name has its top row in rows 5-8
  (`TouchesCharmRows`; 0x22 at +1 and +5, 0x60 at +5 and +0x0d, offsets read in Ghidra; neither was seen in game). It also drops 0x18 (put the cursor item on a free cell) aimed at rows 5-8. Only charms count (item type charm, parents walked): a potion, gem or other item in rows 5-8 stays movable, and only a charm put is refused (#2181).
  Our own Shift+right-click (stash) and Ctrl+Shift+right-click (Cube) hotkeys, and the Ctrl+click to a Maps or Bossing page, refuse the same charms and no other item
  (`Holds`, `HoldsHostItem`; for a TCP/IP guest `GuestMoveAllowed` on the host, #3741; log `hotkeys: ... refused: inventory lock`), as they never reach the command wrapper.
- **PD2.** `ProjectDiablo.dll` keeps `equipment_lock` in its settings and sends it to the server (packet 0x5c); its wrappers of
  the 1.13c body-slot handlers refuse while it is on, and also refuse picking up magic or better charms from the inventory.

- **Controller.** `controller/playerinventoryoriginallayouthd.json` (the expansion layout is based on it) holds one button,
  `InventoryLock`, at the grid's bottom right, under its last column (x 1100, y 1690, 96 px, the grid's right edge 1196), and an
  `ImageWidget` `InventoryLockOnArt` (locked art) over it that the frame watch shows while locked: hiding the focused button
  dropped the pad focus (#1675). D-pad right from the gold button focuses it, A toggles it (same click message) and focus
  stays, so A again toggles back. The help bar says Toggle: one button cannot name both actions; its focus tooltip, inherited from the mouse layout, says Lock Inventory in both states. The mercenary tab shows the inventory panel too, so the padlock is on both tabs
  ([#1660](https://github.com/synpoox/pd2-resurrected/issues/1660)).

## Differences

TCP/IP guest enforcement is enabled on the verified D2RLoader 1.4.0-beta build.
See [deviations](../deviations.md) for the other differences from PD2.
