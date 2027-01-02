# Controller controls

Every controller control the mod ships: D2R's own binds, Controller QoL's (PyreFly's plugin, pinned in #1453) and ours.
Status is from the [controller audit](research/controller/controller-audit.md) and the merged controller PRs.
"Untested" means no in-game check yet. Parent issue: [#340](https://github.com/Project-Resurrected/pd2-resurrected/issues/340).
Controller QoL ships with `[aim] cast_observer_enabled = false` (`companions/config/controller-qol-updates.toml`) so Cast Triggers can hook the cast input (#1517); aim, snapping and reticles are unaffected.
Its rows in Options > Gameplay (#3861): the release manages that file, so a launcher Repair puts the shipped one back. The settings host keeps the player's choices in `d2rloader/config/aa-settings-host-choices.txt` and sets them again at the next start. Reticle Overlay is not kept, as it ships off for loader 1.4 (#2726), and nothing is kept in League, which needs the release's own files.
Decoy (#2068): QoL's reticle aim is on for Decoy in a new skill profile (`[aim.amazon]` in the same file; an existing profile keeps its own setting, R3 in the skill tree). Without the reticle, core-rules sends a Decoy cast beside the character to the nearest enemy within 20 subtiles.
Native aim per skill (#4126): `files/data/hd/global/excel/controllerskillsettings.json` is D2R's own file, one skill per line, keyed by skill id. A new class skill needs an entry there: without one D2R aims it at no unit and puts it 2 tiles in front of the character. Copy the entry of the closest D2R skill (`targetGroup` 0 enemies, 1 corpses, 8 enemies and allies).
To drive the pad in a game slot, see [Driving the pad](agents/game-check.md#driving-the-pad).


Source: **PD2 mirror** (PD2's bind), **D2R native** (D2R's bind, unchanged), **Controller QoL**, or **Our own**.
No control is a PD2 mirror yet; see [PD2 binds](#pd2-binds) for each PD2 bind's status.

| Control | What it does | Works in | Source | Status |
|---|---|---|---|---|
| RB / LB | Show / hide the [death summary](loader-1.4.md#death-recap) | death screen | Death Recap | manual only, unavailable after revival (#3452) |
| D-pad up / down, left / right | Inspect sources, inspect damage types | death summary | Death Recap | #3449 |
| START | Continue after death | death screen | D2R native | unchanged (#3449) |
| Left stick | Moves the character | world | D2R native | works (audit, section 1) |
| Right stick | Moves the aim cursor | world, menus | Controller QoL | works (audit, section 6) |
| Right stick, snap | Snaps the aim to an enemy near the cursor | world | Controller QoL | untested (#1448) |
| A | Interacts with a world object (altar, portal, map device); picks up and places items | world, inventory | D2R native | works (audit, sections 1 and 2; #1449 for the 10 x 8 grid) |
| X | Tapped on a focused stash item, drops it on the ground at the character's feet, a stack whole; held, it seems to move it to the inventory (the help bar, cut off on screen, reads "X ...op (Held to Move to I...") | stash | D2R native | tap: works (#1637); hold: untested. A 40-Eld stack tapped with X in the Personal tab left the stash and lay on the ground as "40x Eld Rune"; nothing is lost, but the ground is hidden while the stash is open |
| D-pad | Drinks belt potions. The harness pad's D-pad moved no inventory focus (#1449); D2R's D-pad moves focus in the altar panel (#1454) | world, inventory, altar | D2R native | works for potions and the altar (audit, section 2 altar row; #1454); inventory focus not moved (#1449) |
| START | Opens the tabbed game menu on the Inventory tab | world | D2R native | works (audit, section 2) |
| B | Closes the menu | inventory, Cube, skill tree, altar | D2R native | works (audit, section 2; #1454 for the altar) |
| LB | Switches to the previous skill tab | skill tree | Controller QoL | untested with QoL (the audit ran the native LB before the remap) |
| RB | Switches to the skill tab (was the main menu page) | skill tree | Controller QoL | works (audit, section 6) |
| LT | Switches to the previous main menu page | menu | Controller QoL | untested with QoL (the audit ran the native LT before the remap) |
| RT | Switches the main menu page, Inventory to Cosmetics to Skill Tree (was the skill tab) | menu | Controller QoL | works (audit, section 6) |
| LS | Opens the Horadric Cube | inventory | D2R native | works (audit, section 2); focus start open (#1444) |
| Y | Transmutes | Cube | D2R native | works (audit, section 2) |
| Modifier (LB) + B | Transmutes | Cube | Controller QoL | untested (log says "available") |
| Hold LB | Labels up to seven ground items with X, A, Y, B, RB, RT and LT | world | Controller QoL | works with X, A and Y (audit, section 6); B, RB, RT and LT untested |
| LB + X | Picks up the labelled ground item into belt slot 1 (potions) | world | Controller QoL | works (audit, section 6) |
| LB + A | Picks up the labelled ground item into the inventory | world | Controller QoL | works (audit, section 6) |
| LB + Y | Picks up the labelled ground item | world | Controller QoL | untested (Y label seen, pickup not run) |
| LB + A | Identifies the focused item | inventory | Controller QoL | works on an unidentified ring (audit, section 2) |
| LB + X | Transfers the focused item to the stash | inventory, stash | Controller QoL | untested |
| LB + X | Sells the focused item in a shop | shop | Controller QoL | untested |
| LB + Y | Sends the focused item to the Cube | inventory | Controller QoL | Verified on a TCP/IP guest with a Holy Cap of Wraith. LB + X returned it from the Cube (#2131). |
| LB + X | Returns the focused item to inventory | Cube | Controller QoL | Verified on a TCP/IP guest (#2131). |
| LB + R3 | Fills the belt with potions from the inventory | inventory | Controller QoL | untested |
| LB + L3 or LB + R3 | Fills the merchant with potions and tomes | shop | Controller QoL | untested |
| Modifier (LB) + A | Splits a stack on the cursor, as Ctrl-click does | inventory | Our own (the modifier is Controller QoL's setting) | works (#1459); a legend "LB + A Split Stack" shows in the right margin beside the inventory grid only while the cursor holds a stack the chord splits (more than one item; not a tome, a throwable or ammo; never for a TCP/IP guest, who gets no pad split, #3823): `pd2rSplitLegendLB` + `pd2rSplitLegend` (`controller/playerinventoryexpansionlayouthd.json`, hidden by default, #387), shown and hidden by `stack_split.cpp`'s cursor watch through the SDK WidgetService (findPanel, findWidget, setWidgetVisible; on a state change or a reopened panel; no hook). Two widgets as a ButtonLegendWidget draws its presets A first; the LB glyph follows `cycleLeft`. Seen in game, covering nothing (a left-margin spot hid behind the Cube panel) |
| Modifier (LB) + RB + A | Sends the stack under the pad focus (stash or stack tab) to the Cube, at most 50 (its max stack): a stash stack past 50 (up to 255) gives 50 and the rest stays home, the same path as Ctrl+Shift+right click (#2899). The SDK has no focused-item read, so the chord is held with A on the focused item (#1472) | stash, stack tab | Our own (the modifier is Controller QoL's setting) | Maps currency uses the native count when the SDK undercounts (#2955). A stack of 250 should leave 200 in Maps and put 50 in the Cube. This fix awaits a game check. Personal stash verified before #2955: with a real LB + RB on the virtual pad and the 40-rune stack focused, LB+RB+A logged `chord on container 7 page 4 cell 0,0` and `stack of 40 to the Cube moved`, and the stash cell emptied (#1516) |
| RB + A | On a stack-tab cell (Runes, Gems), moves 5 to the inventory and merges them onto carried stacks of that item, as a Ctrl+click take does (#2131); LB + RB + A there moves up to 50 to the Cube (#2899). Hooks D2R's stack-cell activate by signature and calls D2R's own bulk move (#1515) | stack tab | Our own | works from the Runes tab (#1515): RB + A took the stack 80 to 75 and put 5 in the inventory, RB did not change the tab; LB + RB + A filled the Cube (16 runes, then the Cube was full: the stack 75 to 59) |
| START, then LB/RB to the altar tab | Removed (#1480): the altar opens only from the altar object in the Temple, so there is no altar tab | altar | Our own | cut (#1480) |
| D-pad up / down | Moves focus between the amulet slot and the confirm button. A change between mouse and controller closes every D2R screen; the altar then opens again for the input now in use, with the amulet still in its slot (#3947) | altar | Our own | works (#1456: the first DOWN lights the confirm button); amulet pickup and place not proven; the change of input is untested in game (`plugin/tests/altar_pad_check.cpp`) |
| A on the altar | Opens the altar panel with the pad frame, the help bar and focus on the amulet slot; B closes it | world | D2R native | works (#1456, `docs/research/controller/altar-world-focus.md`) |
| Pause menu: D-pad down to Loot Filter, then A | Opens the loot filter settings panel and refreshes the active profile on each open (#3115). The panel takes the pad's focus from the pause menu, on the profile row, and gives it back when it closes, as D2R's own screen does (`SyncPadFocus`, #3946): the D-pad moves over the rows, A changes one, B closes the panel. Light Glows follows Light Beams in the same focus order. The Classic/Expansion pause layout places RotW's native Loot Filter button below Recreate Game (#3100). Without the filter plugin, RotW opens D2R's own screen and Classic/Expansion hide the button. | pause menu | D2R native button, our placement | Classic route checked (#3113). Layout and route covered by `tools/tests/test_pause_loot_filter.py`, the focus by `plugin/tests/loot_filter_pad_check.cpp`, untested in game (#3946). |
| Pause menu: D-pad down to Challenges, then A | Alpha League only: opens the Challenges panel (#3495). The button sits below Chronicle (RotW) or Loot Filter (Classic/Expansion) and is hidden on Standard. In the panel the D-pad moves up and down the chevrons of the rows that open (the map tiers and each Uber; focus starts on the first) and the list scrolls with focus; A opens or closes that row's how-to; B or Esc closes the panel. See [Season Challenges](features/season-challenges/README.md#season-challenges-panel) | pause menu, panel | D2R native pause and panel controls, our button | in game (#3520, c64e5c7f): B and Esc close it, D-pad and A reached the game; since then the panel takes pad focus as the altar does (#1456 steps, untested in game); layout, scroll view and focus links covered by `tools/tests/test_season_challenges_panel.py` |
| D-pad | Moves focus over the mercenary's gear, laid out like the inventory's (gloves, belt and right ring below the torso row; boots, amulet and left ring on the right; taller panel, `controller/hirelinginventorypanelhd.json`, #1627, #1657; handheld PCs use the same panel with smaller text, `controller/pc/handheld/`, #3849, a file that has to list every widget to show it, #4066) | mercenary | Our own | untested |
| D-pad right from the gold button, then A | Focuses the inventory padlock (bottom right under the grid) and toggles Lock Inventory (`controller/playerinventoryoriginallayouthd.json`, #1660); focus stays on the padlock, so A again toggles back (one button under a locked-art image, help bar says Toggle, #1675) | inventory, mercenary | Our own | inventory and mercenary tabs verified in game (focus, A lock and unlock, locked item move refused; on the mercenary tab a locked merc helm pick-up and unequip are refused; #1675: A twice with no D-pad press locks then unlocks with focus kept, inventory and mercenary tabs) |
| D-pad right from the mercenary's off-hand slot or boots | Moves the focus to the inventory beside the mercenary; D-pad left from the inventory's edge goes back | mercenary | D2R native, the link on the boots is ours | off-hand: D2R's link; boots untested in game (#3948), links covered by `tools/tests/test_merc_inventory.py` |
| START, then RT from Inventory | Opens the **Cosmetics** tab, a native tab-strip page between Inventory and Skill Tree on the stock Inventory page frame, showing only Cosmetics: no gear, bag or gold (#3424). The D-pad moves over the category tabs (Town Portal, Backlight, Footsteps, Back; focus switches the category) and down into the option cards (three columns, scrolling as focus moves); focus stays on the page at every edge. The large preview and the text under it show the focused option, its rule when locked, and what is equipped. Standard shows Alpha rewards as locked previews with their requirements. A equips an unlocked option (help bar "Equip"); B closes the menu; LT returns to Inventory | menu | Our own, registered through the PluginSDK controller route (`core-rules/CosmeticsPanel`) | verified in game (#3424): tab strip, category switch, scroll, locked rule, equip, persistence across a restart, edge focus held, LT back to an untouched Inventory, Mercenary, stash and Cube with item moves after a visit; the same tab in the Legacy view |
| (display) Charm rows 5-8 tint | The inventory grid's rows 5-8, the only rows where charms count, carry the same `inventory_charm_tint` sprite as the mouse layout (`charm_tint` in `controller/playerinventoryoriginallayouthd.json`, grid x 216, y 893 + 4 * 98; #1701). A charm outside them is inactive and its cell is red | inventory | D2R native cell colours, our tint sprite | works (#1701, virtual pad): rows 5-8 show the tint; a small charm of Dexterity (+1) at cell (0,0) has a red cell and Dexterity stays 20, with a second one in row 8 it reads 21 |
| LT / RT | Switches stash tabs; past Runes RT opens Maps, then Bossing, then wraps to Personal (LT the other way). On the Legacy stash layout, the forward order is Personal, Shared, Maps, Bossing. Core-ui catches the tabLeft/tabRight action in the stash panel's OnMessage, so any binding, pad number and pad type (DS4, Steam Input) works (#1671): the stash's own tab bar stays on Shared under our tabs, as an index past 4 (5 or more) crashes the stash (`controller/bankexpansionlayouthd.json`, #1661) | stash | Our own (stock bar extended) | works (#1661, redone for #1671 on the action catch, virtual pad only: a rebound LT/RT and DS4 untested): Runes RT Maps (page 16), RT Bossing (page 20), RT Personal; LT back the same way, no assert. The Maps tab shows its tier 1-5 and base buttons (#2383) and the Maps and Bossing backgrounds (#1669). The stash counts as open only while `getWidgetState` reads it visible (loader 1.4.0; 1.3.1 uses the Open/ClosePanel messages), so a close that sends no message cannot leave LT/RT caught in the world (#1676): on 1.4.0-beta, B, death in town and in the field, and a panel hide each sent ClosePanel, and LT/RT after them were not caught |
| LB / RB, left stick click | On the Maps tab only: release LB or RB alone to step the base of the shown tier back or forward (wrapping). Holding both for the Cube chord cancels the base step (#2955), the left stick click (D2R's `option3`) steps the tier I to V and round. Caught in the stash's OnMessage like LT/RT, no focus needed, and run the same code as a click on the buttons (the D-pad focuses currency cells but cannot reach the base buttons). On Bossing they do nothing; on Shared LB and RB page back and on as in D2R, but never onto pages 16-22 (#3822: D2R goes round from page 1 to the last page; from page 23 LB goes to 15 when let go, and not when RB joined it for the Cube chord), and on the stock tabs they keep their usual roles, and the right stick click stays Hold to Sort (#1669) | stash (Maps tab) | Our own | works (#1669, virtual pad, before #2383's tiers IV-V and 10-base rows: not retested): LB/RB log `pad base (view 1, tier 2, base 1)` and wrap 0 to 7; left stick click logs `pad tier (view 1, tier 2, ...)` through tiers 2, 3, 1, 2; LT/RT still cycle all tabs and LB+RT on Shared still stops at 15; after B no press is caught. A legend in the panel (not the help bar, which only names a focused widget) names them: LS Next Tier, LB Previous Base, RB Next Base, drawn by `pd2rMapsLegend` (`bankexpansionlayouthd.json`, shown by core-ui on Maps only, #1687; seen in game on Maps, absent on Shared and Bossing); the Maps and Bossing art are the pad Mats art with our cell recesses drawn on it, so frame and edges match Mats (#1686) |
| (none) | The Maps and Bossing tabs glow when a quick-moved item goes home to them, as Gems, Materials and Runes do: core-ui shows and fades BankTabs' own notification icon on its tabs 5 and 6 through D2R's tab-bar calls, with the stash's fade (#2116). On the Maps tab a map gone home to another tier fades that tier's button, one to another base of the shown tier that base's button (`pd2rTierGlow<n>`, `pd2rBaseGlow<n>_<i>`) | stash | Our own | untested (#2116; the earlier blink build worked on the mouse) |
| LB + LT / RT | Pages the Shared tab; page right stops at page 15, as pages 16-22 are the Maps and Bossing pages. Caught in the stash's OnMessage as tabLeft/tabRight while the cycleLeft action (LB) is held (any binding, pad and pad type, #1671). Counted with the mouse arrows, so mixed paging stops there too (#1661) | stash | D2R native, stop is our own | works (#1661): stops at `Page 15 / 20` (the stash had 20 pages then) with `Shared pad page right at page 15 stops`; pad to 12, then mouse, then pad still stop at 15 |
| (none) | Pyre Stash Search box hidden in the controller stash: its box takes the x of a `StashSearchAnchor` widget in `controller/bankexpansionlayouthd.json`, set off-screen (x 20000); the mouse layout has none and keeps the box (#1684) | stash | Our own | works (#1684, virtual pad): pad stash shows no Search box and the plugin logs `layout invalid (StashSearchAnchor=...)`; after a mouse click the stash shows the box and its drop-down again |
| A, X, B, Y, RB, RT | Skill slots 1 to 6 | world | D2R native | from strings (`ControllerHelpSkill1..6`), not tested |
| Town Portal slot (default skill button) | Casts the scroll, else the tome, else the Horadric Navigator (#4127) | world | D2R native, the Navigator is our own | untested |
| LT | Swaps the skill bar (Skills Bar and Skills Back Bar) | world | D2R native | from strings (`ControllerHelpSkillsBar`, `ControllerHelpSkillsBackBar`), not tested |
| L3 | Run / walk toggle | world | D2R native | from strings (`ControllerHelpRun`), not tested |
| R3 | Swaps weapons; hold for the emote wheel | world | D2R native | from strings (the "Swap Weapons" and "Emote wheel" help text), not tested |
| Automap | Opens the Automap, used in place of PD2's LT minimap | world | D2R native | from strings (`ControllerHelpAutoMap`), not tested |
| Interact, Loot, Show Items | Pseudo-skills in the skill bar: interact with the world, pick up items, show item labels | world | D2R native | from strings (`SkillNameInteract`, `SkillNameLoot`, `ControllerHelpHighItems`), not tested |

The controller's mercenary panel has no Advanced Stats button, as in D2R's own controller panel (#4072).

Leaving a game cancels any queued LB + RB + A stash transfer. The next game can accept a new transfer immediately (#2131).

On a TCP/IP guest, LB + RB + A on a stash stack runs D2R's own withdrawal into the backpack and then sends the new backpack
stack to the Cube over the guest Cube channel. A Maps or Bossing stack past 50 leaves the rest at home. A full Cube or backpack
moves nothing. If the Cube request is refused, the stack stays in the backpack (#2131).

The confirm button of the Sacrifice Altar has the mouse panel's "Sacrifice" tooltip (#4073).

## PD2 binds

One line per PD2 pad bind, with its status.

- Assign a skill: covered by D2R.
- LT minimap: D2R's Automap is used instead, since LT clashes.
- RT swap weapons: covered by D2R (R3).
- RT attack with the right skill: covered by D2R.
- LB show loot: covered by D2R and QoL.
- Always show loot: covered by D2R's Show Items.
- Belt potion to mercenary: covered natively by D2R's LT + D-pad left/right, proven in game 2026-11-21, no plugin bind (#1513).
- Run/walk: covered by D2R (L3).
- Resync: cut, since D2R has no resync.
- Per-skill auto-aim: covered by QoL (R3 in the skill tree).
- Inventory LT/RT as Shift/Ctrl: replaced by QoL's LB modifier.
- Identify, transfer, drop, Cube transfer and sell: covered by QoL LB chords and D2R prompts.
- Multi-buy: additional PD2-style functionality cut by owner decision (#3180, 2026-12-10). Retain native D2R bulk-buy for supported items; no custom LB + Y shop chord or expansion. QoL's LB+R3 fills potions and tomes only.
- Stack-tab "transfer 5": built as RB + A on a stack-tab cell (#1515), see the table.
- Stack-tab stack to the Cube: built as LB + RB + A (#1472), up to 50 (#2899), see the table.
- Gamble Refresh and Repair All: unverified.

PD2's own combos can't be mirrored: its LT + X multi-buy clashes with Controller QoL's LT/RT page change, and its other three are keyboard-only in PD2.

## Shop confirmation text

The native Buy confirmation keeps its gold item-name color and omits a redundant inline gold marker from Anya's map
orb names (#2249). Other item-name contexts keep their original formatting. No binds change.

## Known gaps

- #1444: Cube focus starts on the wrong widget (the belt slot, not the grid).
- #1457: closed by #1480 (the altar tab is gone, so no "Missing string" tab).
- #1463: stack split with modifier + A onto an occupied cell, and without Controller QoL. The slot 4 check (2026-11-18) reached neither case: the harness pad moved no inventory focus (#1449) and the free pad cursor would not land on a spawned item. From the code, `ModifierHeld()` falls back to LB when Controller QoL is absent, so LB + A on a held stack would split there too. Not proven in game.
- #1466: Holy Sword parry is missing (PD2's class-5 parry roll).
- #1468: the Item Roll Ranges companion is dropped on loader 1.4 ([#2687](https://github.com/Project-Resurrected/pd2-resurrected/issues/2687)); the loader's own item stat ranges are not yet game-checked on 1.4 with a pad.
- #1469: Potion Counter shows no counts under the controller HUD.
- #1513, #1515: PD2 pad bind gaps (belt potion to mercenary, stack-tab transfer); #1514: historical multi-buy research, cut in #3180; #1516: owner pad check of the Cube chord.
- #1448: aim assist. Owner test of D2R's aim behaviour; Controller QoL's snap is untested.

## Rule

- Controller binds mirror PD2 where possible, or reuse D2R's or Controller QoL's own binds.
- No new binds without the owner's approval.
- Every controller PR updates this file.
