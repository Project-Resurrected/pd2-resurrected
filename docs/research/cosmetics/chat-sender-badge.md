# Chat sender badge: where it can go

Research for [#3535](https://github.com/synpoox/pd2-resurrected/issues/3535), part of the account cosmetics epic
([#3533](https://github.com/synpoox/pd2-resurrected/issues/3533)). The question: where can a badge or title be drawn beside
the sender of a native in-game chat line? The answer: a layout can put an image at the start of **every** chat line, but
it cannot show one only for a chosen sender. The [native implementation](#binding-a-row-to-a-player) follows below.

## How D2R draws an in-game chat line

Static evidence: D2R 3.4 game files (`data/global/ui/layouts`, build 95032) and the analysed D2R image in Ghidra (dump
stamp `6ab3782c`). See the [game check](#game-check) for the observed HD row size.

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
- **Route:** keep the stock text box and add a hidden group to the row template. Only the native row callback
  can turn on that group's children for one entry.
- **Identity stays separate.** The badge says only which cosmetic the sender has equipped. It must never say whether a
  LAN character was verified ([`lan_identity`](../../../plugin/core-rules/lan_identity.h)), and it must not be read as
  proof of who the sender is.

## Binding a row to a player

Static follow-up for #3542 on the same image. The row callback at `0x84e3e0` receives the list, the recycled
row and the index in RCX, RDX and R8D. It calls `0x84d0b0` to select the entry for that data source, then
`0x856220` to find `MessageText` under that row. Its first five pushes and the frame setup through the stack
allocation form a unique 23-byte sequence in the analysed code section.

The entry constructor copies the already formatted line and four optional reporting values. The labels in
`0x8617d0` identify them as account, character, chat epoch and reporting ID. No evidence ties any of those
values to a game unit ID. The `0x26` callers include diagnostics and type 5 overhead text with an empty name.
Matching the last packet, a reporting value or a name in the text could decorate another player's line.
The SDK widget paths also have no selector for an individual recycled row.

[`ForChat`](../../../plugin/core-rules/cosmetics/presentation_link.cpp) takes the player unit ID of a new
line, the name that line shows and the local player's unit ID. Another player's record must be signed for that name.
It selects the title `genesis_founder` and badges `member_1` through
`member_3` independently. The badge sprites keep their 128 × 128 transparent canvases and share one display
size. Capture the result with the entry at insertion. Looking up an old line by unit ID during scrolling
could give it a later player's prefix.

The [chatrows part](../../../plugin/core-rules/cosmetics/chat_rows.cpp) wraps server command `0x26` through
the SDK. D2RCore 1.4.0-beta builds the type 1 packet from the sending player unit. Its client parser reads
two terminated strings after the header. The unit ID at byte 4 selects the prefix only for player units.
The wrapper scopes that result to the synchronous call to the next handler. Only the first push from the
direct player path (return site `0x479254` in that Core image, channel 4) qualifies. Nested commands and
pushes get their own scope. The SDK receives the original command and its outcome passes through.

The push at `0x8617d0` forwards the same source string object to the entry constructor at `0x85c920`,
including through `0x85b2f0` for the HUD copies. Every construction clears the old association for its
destination. A bounded table keeps only entry addresses as opaque keys and the selected literals for the
current session. Reusing a unit ID cannot change the prefix on an old message. The part resolves the three
hooks and its helpers by signature. The signatures were checked on images `69a774a9` and `6ab3782c`.

In the [HD layout](../../../files/data/global/ui/layouts/hudmessagepanelhd.json) every fill first hides
and disables the extra group and uses the native text box. For a short, unlinked line with room, the same
native fill runs on the group's inset body. Both have a direct child called `MessageText`. The callback
uses its row argument only to find that child and adjust its parent's width. The independent height pass
at `0x84cd30` measures the original template. A short HD row can retain the full template width.
The plugin uses the native text bounds at `0x86d740` and list scale at `0x1e6750` to check whether the
message fits beside the prefix. A mismatch in body width, entry, revision or game keeps the stock line
visible. Wrapped lines, links and other chat lists keep their original display.

## Prior art

Project Lage ([Nexus page](https://www.nexusmods.com/diablo2resurrected/mods/1313), [site](https://pl-d2r.online/)) sells
cosmetic chat badges. Its chat is its own plugin, tied to accounts and the website. Its public pages disagree on whether
the badges show in the game or only on the website. It shows that players want such badges. It is no evidence that the
native chat line can carry one. Nothing was taken from it.

## Game check

On build 95032 at 1920 × 1080, a short player line measured 243 × 40 pixels inside a 1100 × 80
layout-unit row at half scale. The badge and title appeared together before the sender without clipping.
System replies stayed plain through row reuse. A wrapped player line kept the original layout and the
following short line showed both items again.

For a multiplayer check, alternate short messages from a decorated player and a plain player. Confirm
that only the correct sender has a prefix, an item link still opens and no prefix carries over on rejoin.
