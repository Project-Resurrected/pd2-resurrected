# Account whispers

`/w Name message` sends a private message to another player, and `/r message` answers the last player whose whisper
showed. `/pm` is the same as `/w`, and `/reply` is the same as `/r`. The two players can be in different games
(#3567).

**`Name` is the PD2R username**: the name the player chose once on the website. It is not a character name, a Discord
name or a Battle.net name. An account has one, the same across all its characters, modes and seasons, and upper or lower
case does not matter. Example: `/w Ashveil Is the ring still for sale?`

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

## Lines

`From Name: ...` and `To Name: ...` are green: text colour 2, the value of the game's own `FONTCOLOR_WHISPER`. Every
part of a split message has it. (D2R 3.4 draws its Battle.net whispers with the inline code `P` instead.) Reasons are
orange. The "To" line appears once the service has the message. Lines are cut at 280 bytes between characters, each
with its own prefix, so no part of a message can pose as another player's. Control characters become spaces and
`U+00FF`, which starts every D2R colour code, becomes `y`.

The lines go through D2R's own local chat push on the UI thread, with no packet and no host. Both functions are found by
signature (`plugin/core-ui/whisper/whisper_chat.h`). If either is missing, whispers are off: the log says so once at
load, each attempt gets the SDK's `reply()` as best effort, and everything else works.

## Pipe

The launcher passes the name in `PD2R_CHAT_PIPE` (`pd2r-chat-` plus 16 to 64 of `[A-Za-z0-9_-]`). Version 1, message
mode, one request and one reply per connection, UTF-8 JSON with ordinary escapes and exact members. A request is at most
4 KB and a reply at most 16 KB.

| Request | Reply |
| --- | --- |
| `{"op":"poll","version":1,"ack":<n>}` | `{"lines":[{"seq":<n>,"kind":"from"\|"to"\|"note","name":"<name>","text":"<text>"}]}`; a `note` has no name |
| `{"op":"send","version":1,"id":"<id>","to":"<name>","text":"<text>"}` | `{"ok":true}` once queued, or `{"error":"busy"}` |

- One worker thread makes every call (`plugin/common/pipe_client.h`, shared with the presentation pipe), so the game and
  UI threads never wait. In a game it polls every half second, and only once the last lines are on screen; `ack` is the
  newest `seq` shown. A line is repeated until then. Outside a game it polls nothing.
- `id` is new for each whisper and the same on each retry, up to three. The launcher and the service never send one id
  twice.
- `{"error":"signed_out"}` or a pipe that no longer exists ends whispers for this launch: waiting lines, sends and the
  reply target are cleared.

Tests: `plugin/tests/whisper_check.cpp` (parsing, splitting, protocol, states, a real local pipe, and the lookup on a
small image and, with `D2R_DUMP_140`, on a dump of the 1.4.0 image) and `tools/tests/test_whisper_commands.py`.
