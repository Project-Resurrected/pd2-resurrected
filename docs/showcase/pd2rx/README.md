# pd2rX showcase

A tour of what I built in [pd2rX](https://github.com/BRODIABLO/pd2rX), my build of PD2R. **Please don't merge this.** The diff holds only this page and its screenshots. Tell me which parts you'd want, and I'll send those as small PRs.

### 1. Character screens

Character selection has a new moonlit chapel for all five acts, and a Play button under your character:

![Character selection](images/01-character-select.jpg)

Character creation is a full 3D cathedral courtyard with fog and fire:

![Character creation, one 16-second loop](images/02-character-creation.gif)

The moon is made from NASA's [CGI Moon Kit](https://science.nasa.gov/svs/cgi-moon-kit/).

### 2. Dark Cathedral UI

I went with a dark cathedral to match the look and feel of PD2's main menu, so the whole game feels like it belongs with that first screen.

One look for the HUD, inventory, character sheet, all eight classes' skill trees, vendors and menus. The Horadric Cube and the Sacrifice Altar each have their own carved panel.

![Character sheet and inventory](images/04-character-inventory.jpg)

Each skill tab has its own engraved art. The Sorceress gets flames for Fire, bolts for Lightning and ice crystals for Cold:

![Sorceress skill trees](images/05-skill-trees.gif)

![Horadric Cube](images/07-cube.jpg)

![Sacrifice Altar](images/22-altar.jpg)

<details><summary>Vendor and pause menu</summary>

![Vendor](images/09-vendor.jpg)

![Pause menu](images/08-pause-menu.jpg)

</details>

### 3. The remade stash

The stash has three parts that work together: storage tabs, the **Compendium** collection tabs, and a **page grid with search**.

#### Storage tabs

**Gems / Runes**, **Materials** and **Maps** give each item its own labelled place, with its count. The Horadric Cube is built into these tabs, so you can Transmute without leaving the stash. The Deposit button in the inventory, or Shift+D, sends gems, runes, materials, map items and gold to their places.

![Gems and runes](images/13-gems-runes.jpg)

![Materials](images/14-materials.jpg)

<details><summary>Maps</summary>

![Maps](images/15-maps.jpg)

</details>

**Empty slots show the item's real tooltip.** Point at anything you don't have yet and you get the same tooltip as if you owned it. You can check what a Cham does, or where a Pandemonium Talisman is used, before you ever find one:

![Tooltip on an empty rune slot](images/24-empty-rune.jpg)

![Tooltip on an empty material slot](images/25-empty-material.jpg)

#### Stash Page Grid

The numbered grid beside the stash is every shared page at once. It's Unique OC's Stash Page Grid, adapted for pd2rX.

![Stash page grid](images/17-page-grid.jpg)

- **Jump:** click a number to open that page. No more arrow clicking.
- **Name pages:** right-click a page to give it a title, such as "Rings" or "Bases".
- **Color pages:** the same right-click offers 24 text colors, so groups of pages stand out.
- **Move items across pages:** pick an item up, click a page number and put it down there.
- **Page with the wheel:** Ctrl + wheel turns shared pages. Ctrl + Shift + wheel changes stash tabs.
- **Fold it away:** the arrow beside the search box hides or shows the grid, and it stays that way next time.
- **Protected pages:** the grid skips the pages reserved for Maps and Bossing.

**It can't go into PD2R as it is.** pd2rX adds 995 shared tabs and PD2R adds 19, some of them reserved for Maps and Bossing. The grid would need a much smaller layout. I still think it's worth having: page titles, colors and one-click jumps help with a handful of pages too, and the search comes with it.

#### Search

Type in the box under the stash. Results open in a menu, grouped by page. Each one shows its name in its item color, its base and its sockets. This is `fcr -ring`: everything with faster cast rate, except rings.

![Search menu](images/18-search-menu.jpg)

**Point at Preview on a result and you get the item's real tooltip**, without opening its page:

![Search tooltip](images/19-search-tooltip.jpg)

- **It searches everything on the item**, not only its name: stats, affixes, sets, quality and sockets.
- **It knows the usual shorthand:** `fcr`, `ias`, `frw`, `mf`, `allres`, `eth`, `4os`, `unid`.
- **You can combine terms:** `ring & fcr`, `ias | fcr`, `unique -ring`.
- **`dupe` finds duplicates** across the stash.
- **It covers the storage tabs.** Runes, gems, materials and maps you hold are listed with their tab.
- **It searches the Compendium too.** On the Uniques, Sets or Runewords tab, type an item you've never found and its result opens that card.

**Click a result** and it opens the right page and lights up the item. Everything that doesn't match goes dark:

![Search jumping to an item](images/21-search-jump.jpg)

<details><summary>Searching the Compendium</summary>

![Search finding a Compendium card](images/16-search.jpg)

</details>

PD2R ships Pyre Stash Search today. This search keeps PyreFly's query syntax and adds the Compendium and storage results.

### 4. Compendium

The Compendium starts from the same idea as PD2's: a stash that shows everything there is to find. **None of PD2's panel art is copied.** The panels, frames and buttons were made for pd2rX in the Dark Cathedral style, and the cards show the item pictures the mod already uses.

What I did match is how it behaves. I studied PD2 Season 14, including its tables and `ProjectDiablo.dll`, so the counting and discovery rules would be the same.

![Uniques](images/10-uniques.jpg)

**Uniques** and **Sets** follow PD2: one card per item, the same filters, and the full stats on hover, even for an item you've never found. Each card tells you two separate things:

- **The art lights up** when you own the item now.
- **The red gem lights up** once you have discovered it, even if you've since sold it.

**Runewords** is an extra tab built the same way, with each runeword's roll ranges:

![Runewords](images/12-runewords.jpg)

<details><summary>Sets</summary>

![Sets](images/11-sets.jpg)

</details>

### 5. Holy Grail: the same rules as PD2

The goal was full parity with PD2 Season 14, including multiplayer and the odd cases. I listed the cases one by one, then checked them in game, in single player and with two players over TCP/IP.

#### The progress bar

- It counts **discoveries**, not what you own. Selling an item never lowers it.
- Uniques, Sets and Runewords each have their own bar.
- The total never changes when you filter the page.
- PD2R and pd2rX have the same items to find: **438 uniques and 136 set items**. The bar would read the same in PD2R.
- PD2 counts 427 and 128. The difference is the **Warlock**, which PD2 doesn't have. The Warlock update brought 12 new uniques, such as the Ars grimoires, and two sets with 8 pieces, Bane's and Horazon's. One PD2 unique, Embersworn, is turned off in PD2R, so it isn't counted.
- Versions of the same item share one discovery, as in PD2. The two Leorics count once.
- Rainbow Facets are left out.

#### What counts as a discovery

| Case | Counts? | Compared with PD2 |
| --- | --- | --- |
| Monster drop, identified in the same game | Yes | Same |
| Carried unidentified into another game | No | Same |
| Left on the ground, you travel away, come back and identify it | Yes | PD2's code has no rule against it |
| Gambled or bought | Yes, for the buyer only | **Different on purpose:** PD2 doesn't count it |
| Runeword you make | Yes, for its maker only | pd2rX's own rule |
| Runeword that dropped or was given ready-made | No | pd2rX's own rule |
| Found before | No count, line or sound | Not seen in PD2 |

#### Multiplayer

| Case | Who gets it? | Compared with PD2 |
| --- | --- | --- |
| Party members in the same act when it drops | Everyone, whoever identifies it | Same |
| Party member in another act | Not them | Same |
| Player who joins after the drop | Not them | Same |
| Player who left the party | Not them | Not compared |

The PD2 side comes from its in-game text and its developers' published Season 14 rules. Host and guest were both checked, in both directions. Each player gets their own chat line and sound.

#### Your history

It survives Save and Exit. All Softcore characters in the mod share one, all Hardcore characters share another, and difficulty doesn't matter. If the history can't be read, the page says so instead of showing zero.

#### On a new discovery

One yellow line and one sound, the Cairn Stones chime. PD2 plays the Horadric Malus hammer here, so the sound is also different on purpose.

**The Chronicle stays on.** The game already prints its own "Chronicle Item Discovered" line, so every find showed two chat messages. pd2rX hooks that message and hides only the chat line. The Chronicle still records every find, and players can still open it from the menu.

![Discovery](images/20-discovery.jpg)

#### What I couldn't prove

- How PD2 treats another character, difficulty or Hardcore, and traded items. I never saw it happen in PD2, so the sharing rule above is pd2rX's own.
- PD2's server code, which isn't public.

**Planned, not built:** a sound and an unnamed line when an item you're missing drops, before you identify it.

## Before any of it could go into PD2R

- **Loader:** the Compendium and Holy Grail are built for D2RLoader 1.4.2 and PluginSDK 0.6.0. `next` pins 1.4.0.
- **Size:** the creation scene is about 1.07 GB installed and the Compendium's art about 320 MB, both already compressed. The scene's 3D textures are most of what's left.
- **Shared pages:** the page grid needs a layout for PD2R's smaller tab count.
- **Art:** the source of each piece needs checking against your art rules first.
- **Source:** pd2rX ships the Compendium as a built plugin. Its source isn't public yet.

## Which parts would you want?

Each part can be its own PR. Naming your favorite is enough for me to start.
