# Season Challenges: facts files and season catalog

The contract the game, the launcher and the league service share for Alpha League Season Challenges
([#3506](https://github.com/synpoox/pd2-resurrected/issues/3506), epic [#3505](https://github.com/synpoox/pd2-resurrected/issues/3505)).
The game records **facts** (what happened). A versioned **season catalog** turns facts into objectives and milestones.
The launcher shows the result and writes back what the league service **confirmed**. Standard writes and reads none of these files.

- Fact keys: [fact-keys.tsv](fact-keys.tsv), generated from the committed tables by `tools/season_catalog.py keys`.
- Reference reader, merge, validator and pin: `tools/season_catalog.py`; tests: `tools/tests/test_season_catalog.py`.
- Engine questions the design left open: [research notes](../../research/season-challenges/engine-questions.md).

## Facts files

Two files in the Alpha save folder (`Saved Games\Diablo II Resurrected\mods\PD2RLeague\`), one per mode:

| File | Holds |
| --- | --- |
| `pd2r-challenges-softcore.txt` | facts of every softcore character in the profile |
| `pd2r-challenges-hardcore.txt` | facts of every hardcore character in the profile |

The game writes them only under the same opt-in as the [session hint](../../alpha-session-hint.md) (a valid
`PD2R_ALPHA_RUN` on the `PD2RLeague` profile) and only while the [confirmed-track file](#confirmed-track-file) names an
open season. Retired and deleted characters keep their facts: the file is the mode's account total, not a character's.

Format: plain UTF-8 text (ASCII in practice), LF line ends, no BOM, at most **16 KiB**. A reader refuses a larger
file. The registry has under 100 keys, so a full file is about 2 KiB.

```text
pd2r-challenge-facts 1
season alpha-s1
mode softcore
clear:dclone 6
kill:544@hell 1
kill:910 3
level 85
```

- Line 1 is the format and its version. A reader refuses any other version.
- `season` is copied from the confirmed-track file. A file of another season is not merged; the game starts a new
  file when the season changes and keeps the old one as `<name>.<season>.txt`.
- `mode` is `softcore` or `hardcore`. The reader of the file (launcher or service) checks that it matches the file name; `read_facts()` only checks the value, and `merge_modes()` refuses two files of one mode.
- Then one `<key> <count>` line per fact, sorted by key, each key once, counts as non-negative whole numbers. A key
  that is absent is 0.

Atomic write, as the session hint: write `<name>.tmp`, flush, then `MoveFileEx` replace with write-through. Readers
ignore `.tmp` files and never see a partial document. Writes run on the player database's writer thread, not the
game thread, and the game writes the file at Save & Exit and on game leave, not per kill.

### Counts only grow

A count never goes down. The writer writes the larger of the value it holds and the value in the file, for every key.
A reader compares each new file with the last one it accepted: if any key's count fell (`grow()` in the tool) it
refuses the whole file, keeps the last accepted one and reports it. A deleted file is the same as a file whose counts
fell. `level` is the highest level any character of the mode has reached, so it only grows too.

## Fact keys

| Key | Earned when | Merge |
| --- | --- | --- |
| `kill:<row>` | the monster with that monstats row dies in one of its registry levels | counts add |
| `kill:<row>@<difficulty>` | as above, only on `normal`, `nightmare` or `hell`; `kill:544@hell` is Hell Baal | counts add |
| `kill:<row>@<level>` | the monster dies in that level; `kill:<row>@201` is a tier boss in the Outer Void | counts add |
| `clear:<encounter>` | one full solo Uber encounter, credited at its completing kill | counts add |
| `level` | a character of the mode reaches a level | highest |

`<row>` is the monstats row counted without the `Expansion` divider, as the game and
`plugin/core-events/maps/native_area.h` count it. The registry gives each key its monstats `Id`, row, level ids and
level names, read from `files/data/global/excel` (`monstats.txt`, `levels.txt`, `misc.txt`). A tier boss killed in the
Outer Void writes only its `@201` key, so the tier objectives need the boss's own map.

| Group | Keys | Source |
| --- | --- | --- |
| `tier1`, `tier2`, `tier3` | 10 each: one boss per tier map (m01-m29); Tier 3 has both River of Blood bosses (`baalminionboss`, `griswoldmap`), Kyovashad, Demon Road and Skovos | `native_area.h` `Swaps`; Skovos and Demon Road are placed by their DS1s |
| `dungeon` | 3: `fingermageboss`, `siegebeastMapBoss`, `KanemithBoss` | `MaterialBossesD` |
| `unique` | Zhar, Warlord of Blood, Rakanoth, Iskatu, Kamyr, the Imperial Palace boss, the City of Ureh boss, both Djinns, Na-Krul | `native_area.h`, `native_unique.h` |
| `outervoid` | 28 `kill:<row>@201` keys: every boss the Outer Void can roll | `MaterialBossesA`-`C` |
| `actboss` | `kill:544@hell` | `baalcrab` |
| `uber` | `clear:ubertristram`, `clear:dclone`, `clear:rathma`, `clear:lucion`, `clear:colossalancients` | completing monsters in the registry |
| `character` | `level` | |

Uber clears and their completing monsters: Uber Tristram (136) the last of `ubermephisto`, `uberdiablo`, `uberbaal`;
Diablo Clone (170) `uberdiablonew`; Rathma (224-226) the last of `rathmaBoneClone` and `rathmaPoisonClone` at stage 5-7;
Lucion (227) `Lucion`; Colossal Ancients (137, D2R's own five-statue arena; PD2's map route stays cut) the last of
`colossal1`-`colossal3`. The first four follow `BossCounter` in `plugin/core-rules/lan_progress.cpp`; the Ancients have
their own once-per-game mask (`SCCA`).

Crediting rules the emitter follows (epic #3505): a map boss or Hell Baal credits every connected player in the boss's
level at the kill, dead or alive; players in town or disconnected get nothing. A clear counts only solo: a second
player entering the arena at any point voids it, the same player may leave and re-enter. Zhar counts once per map run
(the `SCZH` counter `lan_progress.cpp` already uses). Random map-event bosses have no key.

Gaps between today's counters and these rules ([research](../../research/season-challenges/engine-questions.md)),
for the emitter issue: today `lan_progress.cpp` credits only the player who lands the killing blow, not every player in
the level; its solo test (`UBRE` == 1) counts re-entries, so a rejoin of the same player voids a clear; each Tristram and
Rathma mask allows one clear per game; Uber Tristram has no solo test at all (its entry count is forced to 0, `uber_entry.cpp`); and nothing credits Djinn, Na-Krul or the Colossal Ancients. The solo rule must
key on the verified character identity, never the character name.

A genuinely new event type (for example corruption) is one adapter in the game that emits a new key family and one
registry row; no catalog, sync, reward or UI code changes. Until its row exists, the validator refuses a catalog that
uses it.

## In the game

`core-rules` records the facts of the host or single-player character (#3507), and its guests' (#3508; Uber clears: #3509):

- `level`: the character's level at each monster death in its game and at each level up. A guest's level ups count on
  its own device, in the mode of its own save, whether or not the host has the Alpha opt-in (#3885).
- `kill:` keys: the table `plugin/core-rules/alpha/challenge_keys.inc`, which `keys` generates from this registry, so the
  game emits every registry kill key and a catalog-only edit needs no plugin change. A key counts when its monster dies
  in one of its levels (and difficulty) while the character is in that level, alive or dead, whoever killed it. Every copy
  and repeat counts; Zhar counts once per map run (`SCZH`); a monster with the `mapevent` state (259) counts only in the Outer Void, whose bosses carry it, and
  map-event bosses and the Tomb Event boss have no key. The existing kill counters and their reports are unchanged.
- Facts gather in memory and are written on the player database's writer thread just before the session hint reports
  `left`, when a recreated game starts (Recreate Game sends no `left`, #4147), and when the game closes. The writer keeps the larger of its own total and the file's for every key, so a
  restart, a crash or a deleted file never lowers a count. If the track or facts file cannot be read, the facts wait in
  memory for the next write. A file of an earlier season is kept as
  `<name>.<season>.txt`; an unreadable one as `<name>.txt.bad`.
- Guests (#3508): in a player-hosted Alpha game, each guest in the boss's level at the kill, dead or alive, gets the
  same `kill:` credit as the host, on its own device. Players in town, in another level or disconnected get nothing.
  The credit travels over core-rules' existing plugin channel (the sockets channel) in an ordinary Loader session,
  with no authenticated relay, and the guest adds it to its own facts file. Each credit has the host game's random id
  and a sequence number; the guest records each pair once, in any order, and acknowledges every copy. The host resends
  an unacknowledged credit every 3 seconds while the guest stays in the game. A guest names itself with a random token
  made once per game process, not its character name (names are not unique over time, research section 3), so a guest
  who rejoins the same game gets the credits it missed and none twice (its newest connection takes the token over,
  [#3723](https://github.com/Project-Resurrected/pd2-resurrected/issues/3723)). A guest that restarts its game is a new guest
  and misses credits it never acknowledged. A guest without the feature, without the Alpha opt-in, or on Standard sends
  no hello and gets nothing; a credit that still reaches one is ignored. Plugin check:
  `plugin/tests/challenge_credit_check.cpp` (duplicate, lost acknowledgement, out-of-order delivery, rejoin).
- **Trust:** a guest's credit comes from the host, which the guest cannot check. A host (or a guest that claims another
  player's unit) can send false credit. This is within the accepted trust limits: progress is honest-play provenance
  like Alpha saves, not cheat-proof (epic #3505), and a player can already edit their own facts file.
- `clear:` keys (#3509): while an arena is live the host notes every player in it (each 250 ms sample and at the
  completing kill), keyed on the verified character identity; a player without one counts as a new entrant each join.
  At completion exactly one player seen means one clear for that player, otherwise none; the arena then starts over.
  The `UBRE` entry counter, the solo Tier 2 aura rule and the kill reports are unchanged. The host records its own clear;
  a guest soloist gets it through the guest delivery below, which accepts the `kill:` and these five `clear:` keys.
  A host or guest in town or another level never voids a clear. Pure rules:
  `plugin/core-rules/alpha/uber_clears.h`, check `plugin/tests/uber_clears_check.cpp`.
- `validate` and `preview` print a note for catalog facts the game does not emit yet.
- Plugin check: `plugin/tests/challenge_facts_check.cpp` (file format, track file, classification, merge and goals).

## Season catalog

One JSON file per season revision, edited by hand:

```json
{
  "schema": 1, "season": "alpha-s1", "revision": 1, "title": "Alpha Season 1",
  "objectives": [
    {"id": "reach-80", "label": "Reach level 80", "goal": {"kind": "reach", "facts": ["level"], "target": 80}},
    {"id": "tier1-bosses", "label": "Kill every Tier 1 map boss", "goal": {"kind": "each", "facts": ["group:tier1"]}},
    {"id": "solo-dclone-10", "label": "Clear Diablo Clone solo",
     "goal": {"kind": "total", "facts": ["clear:dclone"], "target": 10}}
  ],
  "milestones": [{"id": "milestone-3", "label": "Three objectives", "objectives": 3, "reward": null}]
}
```

| Field | Rule |
| --- | --- |
| `schema` | 1 |
| `season` | lower-case id (`a-z`, `0-9`, `-`, up to 40), stable for the whole season |
| `revision` | whole number from 1; every pinned change takes a higher one |
| `objectives` | the display order is the array order; any number of them |
| objective `id` | lower-case id, unique in the catalog (milestones included), never reused for another meaning |
| `label` | 1-80 characters, shown in game and in the launcher |
| `instruction` | optional: the authored how-to the game panel shows when the objective is expanded; one line of 1-72 characters (the narrow panel's width). Without it the panel words the goal from its facts |
| `goal.facts` | keys from the registry, or `group:<name>` for a whole group; a fact selected twice is refused |
| `goal.kind` | `reach`: the one fact's highest value (only `level`); `total`: the sum of the counts; `each`: how many of the facts are at least 1 |
| `goal.target` | whole number from 1; `each` defaults to all its facts and cannot exceed them; a `reach` on `level` is at most 99 |
| `milestones` | each unlocks when that many objectives are done; counts grow strictly and are at most the number of objectives; `reward` is a cosmetic id or null (the owner's choice) |

Unknown fields are refused. The epic's twelve objectives and four milestones are design fixtures in the test, not
launch content; the sizes are not fixed in any API or UI.

## Cross-mode merge

The track is account-wide, so the launcher (and the league service, from the accepted saves) merges the two mode files
before the catalog reads them (`merge_modes()`):

- counts add: softcore 6 Diablo Clone clears and hardcore 4 make 10;
- named entries and one-time goals count once: an `each` goal counts a key that is at least 1 in either mode once;
- `level` is the highest of the two;
- a file of another season, or two files of one mode, is refused.

Saves, stashes, standings and Fallen status stay per mode; only the challenge track is merged.

## Confirmed-track file

`pd2r-challenges-track.txt` in the same folder. The launcher writes it (atomic, as above) after the league service
accepts a save after Save & Exit, and at launch. The game only reads it; without it the game writes no facts, and the
[panel](#season-challenges-panel) shows this PC's progress as pending.

```text
pd2r-challenge-track 1
season alpha-s1
revision 2
catalog-sha256 <hex of the pinned revision file>
state open
end 1798761600
objective reach-80 85 90
objective tier1-bosses 10 10 done
milestone milestone-3 unlocked
```

- `state` is `open` or `closed`. After the season's hard cutoff it is `closed`: the game keeps showing the track,
  read-only, and stops writing facts.
- `end` (optional) is the hard cutoff in Unix seconds (UTC). The panel shows a Save & Exit reminder in the last 24 hours
  and turns read-only once it passes, even before the launcher writes `closed`. Without it there is no reminder.
- `objective <id> <value> <target> [done]` in catalog order; `milestone <id> unlocked|locked`. Labels come from the
  pinned catalog, which the launcher installs beside it as `pd2r-challenges-catalog.json` (the pinned bytes, checked
  against `catalog-sha256`).
- The game shows confirmed values, and its own facts above them as pending, until the next file confirms them.
  Confirmed values count only when the track's `season` and `revision` match the installed catalog.

## Season Challenges panel

Esc > **Challenges** (#3495), in the RotW pause menu below Chronicle and in the Classic/Expansion one below Loot
Filter, with keyboard and mouse or the controller ([controller](../../controller.md)). The row ships hidden in every HD
pause layout; `plugin/core-rules/alpha/season_challenges.cpp` shows it only under the Alpha opt-in above, so Standard has no
entry and writes no file. The legacy (SD) pause layouts have no row.

- The panel reads `pd2r-challenges-catalog.json` and the track on each join and each opening, never per frame. Its
  objectives and targets come from the catalog.
- The stock tall panel frame (`PANEL_BG`, about 674 x 874 px at 1080p, centred), titled **Challenges**. Under the title
  Chronicle's completion bar, filled by confirmed challenges only, with `confirmed / total` beside it. A status line
  shows only for the cutoff reminder, the read-only closed season, or no catalog (no offline banner: pending values
  show blue on their rows). Then one list in D2R's own scroll view (wheel, arrows and bar, as the stock options; the bar shows only when
  the rows overflow). No pages.
- One row per objective, each its own dark bevelled card (the advanced stats panel's nine-tile cell; no gold lines)
  with a small gap to the next; the card grows over its open how-to. The label names the activity without repeating
  the count (`Kill map bosses`; level and tier numbers stay) and `value / target` at the card's right edge: green
  (`$FontColorGreen`) once confirmed complete, otherwise white. No completion icon and no column for one. A value above the
  confirmed one (done or counted on this PC, not yet confirmed) is blue, never the check. The chevrons have no tooltip.
- The bar and its count share one midline, centred between the title band and the first card; the count sits in its
  own slot about 14 px after the bar's end cap, and the bar is scaled to reach it.
- Only an `each` goal with more than one target (the map tiers, each Uber encounter) has Chronicle's chevron on the
  left and opens; every other row, totals included, stays a single line. Open, it lists its targets straight away (no
  lead-in line), one per line: a map boss as its monster and level from the game's own names (`challenge_how.inc`,
  written by `season_catalog.py keys`), an Uber encounter as its one name (`ENCOUNTERS`: Uber Tristram, Diablo Clone,
  Rathma, Lucion, Colossal Ancients). Green (`$FontColorGreen`) once confirmed done, neutral otherwise; no icons and
  no done or not yet words. An authored `instruction` stays in the catalog; a row that opens shows only its targets. Lines longer than the card wrap at spaces
  (`Wrap`, 56 characters).
- With the controller the panel takes pad focus on the first row that opens, as the Sacrifice Altar does (openPanel skips the
  UI switcher; [altar-world-focus.md](../../research/controller/altar-world-focus.md)): D-pad moves between rows, A opens
  one, B closes the panel. Any missing signature leaves it to mouse and keyboard.
- The layout pools 64 rows
  (`tools/season_challenges_layout.py` writes it from shared size tokens); a catalog past 64 objectives shows its
  first 64 and logs it.
- Pending values are both modes' facts files as the game found them at start plus every fact earned since, merged as
  [above](#cross-mode-merge) (`ChallengeTotals` in `player_persistence.cpp`).
- When a whole challenge completes, one small notice shows for a few seconds; a kill or a step inside a challenge shows
  none. Close to `end`, one reminder shows on joining a game. After the cutoff only confirmed values count and the
  status line says the track is read-only.
- Without a catalog the panel opens with a note to start the game from the launcher; without a track every local value
  shows as pending.
- Checks: `plugin/tests/challenge_panel_check.cpp` (readers, confirmed vs pending marks, how-to and targets, wrapping,
  status, completion, cutoff, any catalog size, one open per click) and `tools/tests/test_season_challenges_panel.py`
  (pause rows, controller focus, scroll view, panel widgets, layout matches its generator).

## Milestone rewards

Each milestone's reward is a row of the Cosmetics options table
(`files/data/global/excel/d2rloader/core-rules/cosmetics.txt`, [#3510](https://github.com/synpoox/pd2-resurrected/issues/3510))
whose `Milestone` column holds the milestone id. Inventory > Cosmetics shows it beside the other options:

- Only the confirmed-track file unlocks it: `milestone <id> unlocked`, in an open or a closed season. The game's own
  facts are pending and never unlock a reward. Once unlocked it serves every Alpha character of the account, softcore and
  hardcore; the choice is saved per character like the other cosmetics, and the host shows it to everyone.
- Standard shows each reward in table order with a grey preview and its Alpha unlock requirement.
  Inspecting a reward in Standard cannot grant or equip it.
- The Alpha candidate has one reward, Black Invader Portal (`black-invader-portal`). Only `milestone-6` at six
  completed objectives grants it. Its stored portal choice is 4. It uses rendering variant 3, reusing the black
  Invader effect. Saved choice 3 remains blue. Choice and variant 2 belong to the retired Angelic Portal (#3537) and stay unused.
- Guests send the selected appearance to the host through the existing cosmetics display message. An Alpha host
  displays the guest's selection without granting it to anyone. All peers need the shared release with this variant.
  Before promotion, bump the shared core-rules version with the release and verify that an older three-variant
  peer cannot join. The host cannot inspect the peer's local variant count. Never distribute either half alone.

## Edit, validate, preview, pin

```text
py -3 tools/season_catalog.py validate CATALOG.json
py -3 tools/season_catalog.py preview CATALOG.json softcore.txt hardcore.txt
py -3 tools/season_catalog.py pin CATALOG.json SEASONS_DIR
py -3 tools/season_catalog.py verify SEASONS_DIR
```

1. **Edit** the one catalog file: add, remove, reorder or retune objectives and milestones. Facts already emitted
   need no code change.
2. **Validate** lists every problem: duplicate ids, unsupported facts or groups, invalid targets, wrong goal kinds,
   milestone counts.
3. **Preview** prints each objective's progress and the milestones for sample facts files (softcore, hardcore).
4. **Pin** at season start. It validates again, resolves every `group:` to its keys and stores the result as
   `SEASONS_DIR/<season>/r<revision>.json`, with its SHA-256 in `SEASONS_DIR/pins.tsv`. A pinned revision is frozen:
   pinning the same or a lower revision again is refused, and a change is a new revision. Because the pinned file carries
   its resolved keys and merges, a later registry change cannot alter an old season.
5. **Verify** checks that every pinned revision still matches its hash and validates on its own, so an old season
   stays reproducible.

The test walks two revisions: revision 2 removes one objective, moves another to the top, retunes a target and adds a
synthetic `corrupt:map` objective that is refused until its registry row exists. Revision 1's result is unchanged after
revision 2 is pinned, and editing its pinned bytes fails verification.
