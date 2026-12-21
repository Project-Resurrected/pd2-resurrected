# Chat sender badge: where it can go

Research for [#3535](https://github.com/synpoox/pd2-resurrected/issues/3535), part of the account cosmetics epic
([#3533](https://github.com/synpoox/pd2-resurrected/issues/3533)). The question: where can a badge or title be drawn beside
the sender of a native in-game chat line? The answer: a layout can put an image at the start of **every** chat line, but
it cannot show one only for a chosen sender. A badge for one player needs native code. Nothing here was shipped.

## How D2R draws an in-game chat line

Static evidence: D2R 3.4 game files (`data/global/ui/layouts`, build 95032) and the analysed D2R image in Ghidra (dump
stamp `6ab3782c`). The text was not checked in a running game.

- The lines are drawn by `hudmessagepanelhd.json` (`HUDMessagePanel`), not by `chatpanelhd.json`. `ChatPanel` holds
  only the input box, the channel name and the autocomplete list.
- `GlobalChatListContainer` is a `ChatListWidget` that reads data source `ChatNotificationMessages`. It grows from the
  bottom up and scrolls with `GlobalChatScrollBar`.
- Every line is a copy of the one `ListItemWidget` named `ChatEntryTemplate` (1100 x 50). It has one child,
  `MessageText`, a `TextBoxWithLinksWidget` with font type `Chat`. That box holds the whole line: the sender name and the
  message are one string, in one font and one box.
- The code agrees: `ChatListWidget` (`D2UI\src\ChatListWidget.cpp`, functions `0x84d5c0`, `0x84d770`) reads
  `ChatDataSource`. `ChatData` (`D2UI\src\ChatData.cpp`) adds an entry in `0x8617d0` (`ChatEntryPushed`). Each entry
  is `0x2e8` bytes and is built by `0x85c920` from the line's text and type. The same function logs an account id and
  a character id for chat reporting. Whether an entry also keeps the sender's name on its own is not known yet.
- The server's `SendChat` takes a packet `0x26` with the name (`+10`, up to 60 bytes) and text (`+0x47`) apart
  (toolkit `knowledge/d2r-93847-addresses.md`). It packs the text directly after the terminated name on the wire.
  This packet alone does not establish the sender of a particular chat row.
- The chat strings contain no image markup. `pipeCharacterBehavior: handle` and the `ÿc` colour codes are the only text
  markup the chat box uses, so a glyph or image cannot be put inside the line's text.

## What a layout can do

A mod layout can add a child to `ChatEntryTemplate`. Every line copies the template, so the child appears on every line:
player lines, system lines and command replies alike. The sender name starts each player line, so an image at the
left of the template sits right before the name:

```json
{
    "type": "ImageWidget", "name": "SenderBadge",
    "fields": {
        "rect": { "x": 0, "y": 5, "width": 40, "height": 40 },
        "filename": "FrontEnd\\HD\\Final\\FrontEnd_LadderIconSmall"
    }
}
```

`MessageText` then gets `"rect": { "x": 46, "y": 0, "width": 1054, "height": 50 }` in place of `fitToParent`, so the
text starts after the badge. The layout cannot pick the badge by sender, hide it on system lines, or put it after the
name: the name's width is only known inside the text box.

## Limitation, and the route for a per-sender badge

- **Per-sender badges need native code.** No layout field and no SDK service reaches a chat line's widget. The
  PluginSDK has `ChatCommandService` (commands and local replies), an overlay that draws lines, rectangles and text but
  no images, and network observers that cannot change a stock packet.
- **Route (not built):** hook where `ChatListWidget` fills a copy of `ChatEntryTemplate` from a `ChatData` entry. Show
  or hide a `SenderBadge` child for that entry's sender. Resolve the hook by a byte signature, never a fixed address.
  The entry fields that carry the sender still need to be found first.
- **Identity stays separate.** The badge says only which cosmetic the sender has equipped. It must never say whether a
  LAN character was verified ([`lan_identity`](../../../plugin/core-rules/lan_identity.h)), and it must not be read as
  proof of who the sender is.

## Binding a row to a player

Static follow-up for #3542 on the same image. The row callback at `0x84e3e0` receives the list, the recycled
row and the index in RCX, RDX and R8D. It calls `0x84d0b0` to select the entry for that data source, then
`0x856220` to find `MessageText` under that row. Its first five pushes and the frame setup through the stack
allocation form a unique 23-byte sequence in the analysed code section. No hook is installed.

The entry constructor copies the already formatted line and four optional reporting values. The labels in
`0x8617d0` identify them as account, character, chat epoch and reporting ID. No evidence ties any of those
values to a game unit ID. The `0x26` callers include diagnostics and type 5 overhead text with an empty name.
Matching the last packet, a reporting value or a name in the text could decorate another player's line.
The SDK widget paths also have no selector for an individual recycled row.

[`ForChat`](../../../plugin/core-rules/cosmetics/presentation_link.cpp) takes the player unit ID of a new
line and the local player's unit ID. It selects the title `genesis_founder` and badges `member_1` through
`member_3` independently. The badge sprites keep their 128 × 128 transparent canvases and share one display
size. Capture the result with the entry at insertion. Looking up an old line by unit ID during scrolling
could give it a later player's prefix.

Still needed before enabling drawing is a verified link from the player chat event to that entry and a way
to set and clear its row children. Check a titled player's line with its badge, then another player's line
and a system reply. Scroll until the same row is reused and confirm the prefix stays with its original line.

## Prior art

Project Lage ([Nexus page](https://www.nexusmods.com/diablo2resurrected/mods/1313), [site](https://pl-d2r.online/)) sells
cosmetic chat badges. Its chat is its own plugin, tied to accounts and the website. Its public pages disagree on whether
the badges show in the game or only on the website. It shows that players want such badges. It is no evidence that the
native chat line can carry one. Nothing was taken from it.

## Game check

Not run. Slot 5's `PD2Resurrected.mpq` is a packed release archive. StormLib opens it as malformed and read-only (MPQ flags
`0x5`), so the layout above could not be added in place. Loose files do not load beside a packed archive
([manual install](../../manual-install.md)). A slot with a folder MPQ can run it with one chat line in a town. The
expected result: the badge shows left of the name on every line.
