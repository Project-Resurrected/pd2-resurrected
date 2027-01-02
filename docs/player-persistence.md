# Player persistence

PD2 Resurrected creates a SQLite database named **pd2r-player.sqlite3** in the active mod's save directory under Windows Saved Games. The mod's savepath selects the profile. SQLite ships in core-rules.dll.

## Town portals

Inventory > Cosmetics is the place to equip portals, backlights and footsteps, including the native Chronicle
rewards, with the mouse, the controller menu's Cosmetics tab or the Legacy (G) view; see
[the tab notes](research/cosmetics/inventory-tab-prototype.md). The HD panel also has a Back category for wings. Each character keeps one choice per category
(`cosmetic_portal`, `cosmetic_aura` and, from schema 9, `cosmetic_footsteps`: None or Chronicle Footsteps).
Schema 10 adds Black Invader Portal as choice 4 and keeps all earlier portal choices.
Schema 11 preserves both earlier footsteps choices and adds Genesis Footsteps as choice 3. The signed
[account grant](features/cosmetic-rewards.md#account-grant) unlocks it. Without one, a saved Genesis choice displays as None and stays stored until
the player chooses another option. Schema 12 adds Angelic Footprints as choice 4, owned the same way
(`angelic_footprints`). Schema 13 keeps all earlier portal choices and adds Archangel's Wake as choice 5.
A saved Wake the account no longer owns displays as Default and stays stored. Schema 14 moves every category
into one `cosmetic_choice` table keyed by account, character and category (`aura`, `portal`, `footsteps`, `back`)
with a choice from 0 to 255. Each row copies unchanged, including defaults and dormant or retired choices. The store
code decides what each choice means and what the account may equip, so a new look or category needs no migration.
Category names and choice numbers are stable: never rename or reuse one. A choice this build does not know reads as
the category default, cannot be written and keeps its row. Back holds None (1) or Angelic Wings (2). Profiles from the
schema 13 Wings preview, which had a `cosmetic_back` table and the schema 12 portal constraint, move both into the
shared table. Unrecognized schema 13 combinations are left untouched.
The identity tool only opens the current schema. If it refuses an older profile, close the tool, preserve a copy of the
profile and saves, then start the updated mod once in that same profile and exit before retrying. Core-rules
backs up the previous database before upgrading it. If the upgrade fails or the profile is newer, keep the
original and backup intact and use the matching release. Never edit the version stamp to force a profile open.

**/portal** and **/aura** only report status and point to the tab (#3426); they equip nothing.
The loader's local chat reply does not show on a TCP/IP guest, so a verified guest sends its host a fixed reply number and
the host writes the lines to that guest alone (#3433).

The Angelic Portal is retired (#3537): one million monster kills no longer unlock it, and a character
that had it equipped shows **Default** instead. Lifetime kill counts are unchanged. Its stored choice 2 and
rendering variant 2 stay reserved and are never reused.

Equip town portals in Inventory > Cosmetics. **Default** returns control to the game's blue or Chronicle gold
setting. Changes affect future casts. Each character keeps its own choice across games, separately
from its backlight. For LAN development, install the exact same data and
plugin build on every machine, including late joiners. Two local builds can share a version string.

## Cosmetic auras

Use **/aura** to list your rewards. Inventory > Cosmetics equips one boss backlight (Diablo Clone,
Rathma or Lucion) for the current character, or the level 99 glow, which shows only at level 99. A character that never chose shows no backlight; **None** and the Chronicle backlight are picked in the tab. The choice survives game changes and respawns. Gameplay auras and portal choices are independent.

One solo Tier 2 kill unlocks that boss across Hardcore and Softcore in this save directory.
Existing solo and Tier 2 counters must agree for the same boss, character and session.
Guest progress counts on the guest's profile after replication. Move to verify the character on a TCP/IP join.
The host accepts a verified guest's cosmetic display choice from that guest's client.
This display message cannot grant rewards or change saved selections.
Schema 6 adds only the character's selection. Launch the updated mod once before using the updated catalog tools.

## Managed characters

Launch the mod once to initialize the database. Close the game before changing the catalog or publishing a save pair. Use Python 3.11 or later on Windows with **tools/player_identity.py**, passing the active save directory as the first argument. The tool takes names of plain letters, `-` and `_` only. Unenrolled characters keep their home town, play time, counters and cosmetics under every name D2R allows.

| Command | Effect |
| --- | --- |
| **enroll NAME** | Verify both files of an existing Loader v6 save and assign a random character UUID under the directory's stable profile UUID. |
| **list** | Show profile UUID, character UUID, file basename and current revision. |
| **reconcile CHARACTER REVISION** | Verify and record the finished native save for an explicitly selected character after a game exits. Pass its currently confirmed revision to guard against concurrent updates. |
| **rename CHARACTER NEWNAME** | Move the confirmed pair to an unused basename in the same save directory and preserve the UUID. |
| **copy CHARACTER NEWNAME** | Publish the confirmed pair to an unused basename with a fresh UUID. Loader controls how the game's character picker and network admission interpret native names. |
| **restore CHARACTER [REVISION]** | Publish a confirmed pair owned by this character as a new revision. Without a revision, recover the latest confirmed pair. |
| **resume** | Finish a pending managed publication after an interruption. |
| **retire CHARACTER** | Free the locator while keeping identity history and town preferences. Enroll a replacement separately. |

A revision records the linked D2S and D2RL together. PD2R checks the extended save version, size and native checksum, the sidecar version and body hash, and its link to the complete D2S. Either member can be briefly ahead during native writes. A mismatch preserves the last confirmed revision and its recovery material. Managed publication records its intent and full pair in SQLite before touching the native paths. An unexpected change at either path stops recovery for operator inspection. Older revisions remain available. Restore preserves the current town choice and archives any displaced bytes.

The game resolves an enrolled local character from its native selection and the SHA-256 of the snapshot it actually parsed. Keep enrolled saves reconciled after native writes so the next launch can resolve their UUID. Unenrolled local saves continue to use their existing NTFS file keys. Enrollment copies an existing town preference only when the Windows file identity matches. A replacement file requires managed restore or a fresh enrollment.

## Authenticated direct TCP/IP

Authenticated admission is opt-in and currently qualified for D2R 3.4.95032 with Loader 1.4.0-beta, game stamp **0x69a774a9** and core stamp **0x6b0f6e5b**. The game and relay run under the same Windows user. Use a trusted LAN and a certificate provisioned for the host address or DNS name. Share the certificate over a trusted channel. Keep the private key and the separate **pd2r-lan-authority.sqlite3** database private.

1. The guest enrolls their selected character and runs **tools/lan_admission.py SAVE_DIR describe CHARACTER**. This prints their profile UUID, character UUID and verified D2S SHA-256.
2. Generate a random 32-byte profile key and exchange it with the host over a trusted channel. On the host run **tools/lan_admission.py SAVE_DIR enroll PROFILE** and enter the key at the hidden prompt. Run **authorize PROFILE CHARACTER SHA256** to admit that revision. Update the authorized digest after the guest reconciles a changed native save. The guest relay verifies the pair again on every new connection. Running **enroll** again rotates the credential. **revoke PROFILE** retires the credential and the relay closes existing streams when it observes the change.
3. On the host, put a single pipe name such as `pd2r-lan-private` in `pd2r-lan-host.txt`. Use the path that matches the active mod:

   - **Loose `.mpq` folder:** `mods/<mod>/<mod>.mpq/pd2r-lan-host.txt`, inside the folder, not beside an outer `modinfo.json`.
   - **Packed `.mpq` file:** `mods/<mod>/pd2r-lan-host.txt`, beside the MPQ file, not inside the archive.

   Restart the game and check the core-rules log for authenticated admission. Create a LAN-only game on native TCP port 4000 with automatic port mapping disabled. Start **tools/lan_admission.py SAVE_DIR host --pipe pd2r-lan-private --bind HOST_ADDRESS --certificate HOST_CERT --private-key HOST_KEY**. The TLS relay defaults to port 42802.
4. On the guest run **tools/lan_admission.py SAVE_DIR guest CHARACTER --remote HOST_ADDRESS --tls-name HOST_CERT_NAME --certificate HOST_CERT** and enter the profile key at the hidden prompt. Set the guest Loader's game_port to the proxy's loopback port, 42801 by default, and direct-join 127.0.0.1 with the selected character. Restart the guest proxy when selecting a different character. Both directions use relay protocol v2, with the native stream forwarded unchanged. Updated host and guest tools negotiate playtime snapshots through TLS. Older guests continue to receive kill snapshots.
5. In town enter **/set-home 0â€“5** and move the character within eight seconds. The native movement command lets the host correlate the SDK peer with the exact live client. A verified guest sees the host's reminder to move, and the reply is sent after the host commits the UUID-scoped preference.

The relay authenticates a fresh TLS challenge against the host's grant for the profile, character and save digest. It reserves a local backend socket, gives its exact port to the process over a user-restricted named pipe and forwards the native stream. The game independently verifies the connecting process owns that socket and requires the matching single-use grant before SaveRead. The host attests the D2S stream. The guest checks its local D2RL pair during reconciliation and selection. Loader remains responsible for native admission, including its simultaneous duplicate-name rule, and for writing both save files.

The SDK opens the command channel after placement. The host rechecks the command sender against the previously bound native client and player. Missing bindings leave guest persistence unavailable. Unknown builds or missing hooks and SDK services leave the relay unavailable. When the shared SaveRead hook is available, a configured host refuses unverified guests even if its relay setup fails. Without that hook the native game owns admission and the relay has no grant pipe. Ordinary Loader sessions without the host configuration still use native guest admission and placement. The LAN credential store applies only to these direct sessions.

## Experience toggle

Enter **/noexp** to turn kill experience off for the current character. Enter it again to resume. Experience starts enabled on older characters. The game server changes the character's base stat and confirms the change in chat. Authenticated TCP/IP guests use the same movement confirmation as **/set-home**.

The ordinary native character save records the flag on its next save. Exit through Save & Exit before switching games or hosts. A forced exit before the native save can lose a change. Mercenary experience and the Ancients quest reward use separate game routines and go on. The experience in your corpse does not: D2R empties the corpse and then awards it through the same routine as a kill, so a corpse taken while **/noexp** is on gives none of it back. Turn **/noexp** off first.

## Unranked TCP/IP progress

The authoritative game credits the player who killed the monster, including missile, hireling and summon kills. The player's verified character identity selects the credited row. The local player can earn credit from game entry in single-player or TCP/IP. A remote player's credit requires a current authenticated admission. Each game has a fresh random session ID. The event key combines the victim unit ID with its game frame, so a resurrected monster or player can die again. Replaying the same death leaves the character and account totals unchanged.

The SQLite writer batches copied events and commits the per-game event IDs and character totals together. Account totals use those same character rows and survive retirement. The host relay publishes committed, cumulative per-session snapshots for the authenticated guest only. The guest validates its enrolled character and authorized revision in the write transaction, then acknowledges the commit. Native traffic keeps flowing during SQLite contention. Repeated or out-of-order snapshots can only raise a session's total to its highest committed value. Reconnect replays the host's committed snapshots, including updates that missed the last connection. Each guest profile keeps its own records, and a guest claim matching the host's own profile UUID cannot contribute to it.

LAN snapshots are informational and unranked. The SDK provides the authoritative monster-death event and has no general save-commit notification, durable character identity, or pre-placement transport API. The LAN gate remains limited to the qualified game and core stamps above. Older relays cannot exchange v2 frames. The game owns the native saves and keeps its usual simultaneous duplicate-name admission rule.

A forced process exit can lose queued events before SQLite commits them. The host retries transient SQLite contention within a bounded writer queue. Sustained contention or an exhausted queue can drop uncommitted events and emits a warning. A guest can miss late updates during disconnect, then recover them on its next authenticated join to that host. Guest-only replication commits to the primary profile database. The regular plugin backup refresh runs after local writer commits.

### Character combat statistics

Use **/kills** to list the kill types, **/kills all** for the monster total, **/deaths** for the character's deaths, and **/allstats** for playtime and every combat counter. The reports span difficulties and sessions. Each boss kill, its category and its tier-2 subset commit together. Old relay peers continue to exchange monster kills. Playtime-only peers receive monster kills and playtime. Peers that negotiate combat support receive the additional counters. Account totals sum these same character rows. Existing monster totals retain counter ID 1.

PD2 S14's character report (ProjectDiablo.dll RVA 0x3629c0) lists solo Diablo Clone, Rathma and Lucion totals and their tier-2 subsets. Solo credit uses the opening's entrant count. Uber Tristram credits the killer of the last prime. Map and dungeon bosses use PD2's separate monster sets. A fortified non-boss in a map counts twice toward the monster total. The player-death handler counts deaths outside PD2's PvP arenas. The port omits those arenas and the Uber Ancients encounter, so the Player Kills and Uber Ancients lines have no new in-game source. See [map-system scope](features/map-system.md) and [PD2's death handler](research/pd2/w37-server-rules.md#player-death-handler-0x1036fcd0).

### Account statistics

**/accountstats** shows total time played, deaths and all kill categories for the current character's hardcore or softcore mode. PD2 S14's handler (ProjectDiablo.dll RVA `0x363460`) reads the account block at player-data offset `0x3f5`. Its English `StatsCommandAllAcc` string heads the report with the active character's name. PD2 stores offline totals in separate softcore and hardcore shared stashes. PD2 also splits its realm totals by ladder status. PD2R's single-player and authenticated direct TCP/IP games share one unranked profile.

The report includes enrolled and unenrolled local characters and committed guest progress received by this profile. It keeps lifetime totals after deletion or retirement. Enrollment transfers the verified file key's existing rows, and a managed copy or import begins its own progress history. TCP/IP replay still uses the maximum committed value for each origin session and counter. Guests read and display their account totals on their own client. Move to verify the selected LAN character before retrying the command. Late guest progress appears when the relay commits it.

Schema 5 recovers modes for managed characters, including retired ones, from their confirmed save headers. Earlier unenrolled progress enters the account report when the game observes that file identity again or when it is enrolled. If the old file identity was lost before the upgrade, its unclassified progress stays in the database.

## Character playtime and age

Use **/played** for the character's playtime and **/age** for its age. Playtime starts at zero on existing characters because PD2R has no historical timer to import. The authoritative game records elapsed whole seconds while the character is in game, including idle time. Time the PC spends asleep or hibernating does not count. Single-player and the local TCP/IP host record directly. An authenticated guest's host records playtime and the relay copies cumulative session totals to the guest's verified character. The guest verifies its native session by moving after the SDK channel connects, using the same host correlation as **/set-home**. It then reads its own profile, which includes offline play and time already synced from other hosts. The guest sends the requested time value to the current host only for that guest's chat reply. The display request changes no account or character progress. The host checkpoints elapsed time every 15 seconds and on departure. The guest display follows the next committed relay update. The writer retries an accepted time batch during SQLite contention in the same order with the same event IDs. A full queue delays progress. Up to 64 pending departures are retained across game changes while the writer catches up. A forced exit, an exhausted departure buffer, or an unavailable database at shutdown can leave recent time uncommitted.

PD2R persists the first available Windows creation timestamp of the save as the age estimate. A copied or imported save may carry the date of the copy. When no usable date is available, the command says **ancient**, as in PD2. Enrollment preserves time recorded under the same verified Windows file identity. A separately managed copy starts a new character history.

## SQLite recovery

Home choices use a bounded queue and a single writer. The database uses a PD2R application ID and schema version. Migration is transactional and backs up the pre-migration database. An unreadable, unrelated or newer database stays in place and persistence remains unavailable.

A clean exit after a committed home change refreshes **pd2r-player.sqlite3.backup**. Copy backups with all game and relay processes for that profile closed. To recover, move the database and any matching journal files aside and copy the backup to **pd2r-player.sqlite3**. Verify the restored identities, revisions and credential permissions before serving the profile again. Player database backups contain save snapshots. Restoring them leaves LAN revocations intact because the authorization database has its own file.
