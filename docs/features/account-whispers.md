# Account whispers and global chat

`/w Name message` sends a private message to another player, and `/r message` answers the last player whose whisper
showed. `/pm` is the same as `/w`, and `/reply` is the same as `/r`. The two players can be in different games
(#3567).

**`Name` is the PD2R username**: the name the player chose once on the website. It is not a character name, a Discord
name or a Battle.net name. An account has one, the same across all its characters, modes and seasons, and upper or lower
case does not matter. Example: `/w Ashveil Is the ring still for sale?`

`/g message` (or `/global message`) talks to everyone in the same League season, Softcore and Hardcore together, in
whatever game they are. The same pipe brings server notices and countdowns (#3597).

It works in League, started signed in from the launcher. The launcher does all network work
([resurrected-launcher#405](https://github.com/synpoox/resurrected-launcher/issues/405)); the game only talks to a local
pipe. It is part `whisper` of `core-ui`, which is client-only, so it never makes a host and a guest differ.

## Commands

- `/w`, `/whisper`, `/pm`, `/r` and `/reply` are claimed at load in every mode, before the image gate and the off list.
  When a whisper cannot be sent, the text is swallowed and one local line says why. It never goes out as ordinary game
  chat. With `whisper` in `core-ui-off.txt` that line says whispers are switched off.
- D2R's own `/whisper` and `/reply` need Battle.net and reach nobody here. Its `/reply` also rewrites the input to
  `/w <last Battle.net whisperer>` while the player types, so with no whisperer `/reply Bob hi` became a whisper to Bob.
- The game matches a command by its localized `CommandName` and by its aliases, and its own command beats a plugin's
  without an error. So `files/data/global/commands/whisper.json` and `reply.json` name both by their description text,
  which nobody types. The plugin also claims the Polish, Spanish and Portuguese names. A plugin command must be ASCII,
  so the Chinese names stay in the two files. The Chinese whisper names run `SendMessage`, which reaches nobody. D2R
  registers only `Reply` for `reply.json`, so with `SendMessage` there the Chinese reply names run nothing.
- `/whisper` and its translations never send. D2R's Whisper menu types `/whisper <character name> `, or no name, and a
  character name can be another player's username. They show one line that says to use `/w` and the PD2R username.
- A PD2R username has 3 to 16 letters, digits, `_` or `-`, starts with a letter and can be quoted. A message is up to
  500 characters. Every line a player reads says "PD2R username".
- The reply target changes only when a whisper is on screen. It belongs to this launch and account.

| Command | Does |
| --- | --- |
| `/g <message>`, `/global <message>` | sends to global chat, up to 255 characters |
| `/g off`, `/g on` | hides global chat, shows it again; only the word alone, so `/g on the way` is a message |
| `/countdown` | lists the running countdowns |
| `/block <username>`, `/unblock <username>` | hides that player's messages, or shows them again |

- They are claimed like `/w`: when one cannot work, the text is swallowed and one local line says why. D2R has no command
  with one of these names in any language (`test_whisper_commands.py` keeps the list).
- Clicking a name does not open a whisper. D2R's Whisper menu belongs to its friends list and works on Battle.net
  accounts, and a chat line has none. Type `/w Name`.

## Lines

`From Name: ...` and `To Name: ...` are green: text colour 2, the value of the game's own `FONTCOLOR_WHISPER`. Every
part of a split message has it. (D2R 3.4 draws its Battle.net whispers with the inline code `P` instead.) Reasons are
orange. Text colours of the other lines: global chat 3 (blue), notices 4 (gold), urgent notices 1 (red).

- Global chat: `[Global] [HC] [Genesis Founder] Ashveil: text`. `[SC]` or `[HC]` is the sender's mode; the title shows when
  this build knows its id. The badge sits before a short line, as on a player's own line: `core-rules` draws it
  (`plugin/common/chat_line.h`).
- A notice: `[System] text`. An important or urgent one also shows as a toast (#3599): one short line of small text at the
  top centre for four seconds, fade in (0.35 s) and out (0.65 s) included, with a shadow and no box. A text over 56
  characters ends at a word with `...`; the chat line has all of it. Several toasts follow one another.
- The toast is one of two text boxes in `hudlevelnameshd.json`, the panel of the area names, which the game keeps centred
  at any aspect ratio. It sits between the monster health bar and the area name and takes no input. The SDK sets no alpha,
  so `whisper.cpp` writes the text box's own style, found by signature; without it the toast shows and hides without a
  fade. Legacy graphics show the chat line only.
- In global chat a player's `[` and `]` become `(` and `)`, so no part of a message looks like a system line or a title.

The "To" line appears once the service has the message. Lines are cut at 280 bytes between characters, each
with its own prefix, so no part of a message can pose as another player's. Control characters become spaces,
`U+00FF`, which starts a D2R colour code, becomes `y`, and `U+E07E`, the game's own form of it, is dropped with every
other private-use character.

The lines go through D2R's own local chat push on the UI thread, with no packet and no host. Both functions are found by
signature (`plugin/core-ui/whisper/whisper_chat.h`). If either is missing, whispers are off: the log says so once at
load, each attempt gets the SDK's `reply()` as best effort, and everything else works.

## Pipe

The launcher passes the name in `PD2R_CHAT_PIPE` (`pd2r-chat-` plus 16 to 64 of `[A-Za-z0-9_-]`). Message
mode, one request and one reply per connection, UTF-8 JSON with ordinary escapes. A request is at most
4 KB and a reply at most 16 KB.

Version 1:

| Request | Reply |
| --- | --- |
| `{"op":"poll","version":1,"ack":<n>}` | `{"lines":[{"seq":<n>,"kind":"from"\|"to"\|"note","name":"<name>","text":"<text>"}]}`; a `note` has no name |
| `{"op":"send","version":1,"id":"<id>","to":"<name>","text":"<text>"}` | `{"ok":true}` once queued, or `{"error":"busy"}` |

Version 2 keeps `send` and adds (all answered like `send`):

| Request | Reply |
| --- | --- |
| `{"op":"poll","version":2,"ack":<n>,"mode":"softcore"\|"hardcore"}` | `lines` of version 1, and the two kinds below |
| `{"op":"global","version":2,"id":"<id>","mode":"<mode>","text":"<text>"}` | the message comes back as a `global` line |
| `{"op":"set_global","version":2,"on":<bool>}` | a `note` says the result, as for the next two |
| `{"op":"block","version":2,"name":"<name>","blocked":<bool>}` | |
| `{"op":"countdown","version":2}` | |

- `global`: `name`, `mode`, `text`, and optionally `title` and `badge` (display ids). `notice`: `priority` (`info`, `important`
  or `urgent`), `text` and `banner` (a boolean).
- A line of an unknown kind is acknowledged and not shown, and unknown members are ignored.
- A launcher that answers `bad_request` to a version 2 poll gets version 1 for the rest of the launch: whispers work, and
  the new commands ask for a launcher update.
- `mode` comes from the local character: `core-rules` knows it for the host and reads a guest's own save header. While
  it is unknown (at most a moment after joining) no poll is made; after five seconds polls use version 1.
- One worker thread makes every call (`plugin/common/pipe_client.h`, shared with the presentation pipe), so the game and
  UI threads never wait. In a game it polls every half second, and only once the last lines are on screen; `ack` is the
  newest `seq` shown. A line is repeated until then. Outside a game it polls nothing.
- `id` is new for each whisper and the same on each retry, up to three. The launcher and the service never send one id
  twice.
- `{"error":"signed_out"}` or a pipe that no longer exists ends whispers for this launch: waiting lines, sends and the
  reply target are cleared.

Tests: `plugin/tests/whisper_check.cpp` (parsing, global lines and notices, the version fallback, the toast's text and fade, splitting,
protocol, states, a real local pipe, and the lookup on a
small image and, with `D2R_DUMP_140`, on a dump of the 1.4.0 image) and `tools/tests/test_whisper_commands.py`.
