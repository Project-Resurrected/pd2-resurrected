# Town portal VFX variant: how D2R picks blue or Chronicle gold

Research for #1714 (map #1713). Build 93847, dump `C:/ghidra-work/D2RLoader_6ab3782c_dump.exe` (file offset == RVA),
Ghidra project `C:\ghidra-work\project\D2R.gpr`. Every RVA below was read in that dump. The sections up to "Signatures"
are the static pass. [Runtime validation](#runtime-validation-2026-12-03-loader-140-beta) holds the game runs that settle
most of its **[unverified]** points, and [Recommendation](#recommendation) the route they support.

## Answer in one paragraph

The index is **stat 364 `customization_index` on the portal owner's state 220 `chronicleportal`**. The server reads it
when it sends the portal ownership packet `0x82` and puts it in byte `+0x4f`. The client writes that byte to the
portal object unit at `+0x1bb`. The HD unit code reads `+0x1bb` only for object class 59 (TownPortal) and uses it as
the index into the streams built from `town_portal.json`'s `VfxVariantComponent.vfx` list. The packet carries 8 bits
(0-255). The only cap at 1 is in the server handler of client packet `0x65`, which rejects `extra > 1`. A server-side
plugin that sets the state and the stat itself skips that cap. The variant list in the JSON is a growable vector
(16 entries inline), so more variants can be added.

## The chain

| Step | Where | What it does |
|---|---|---|
| 1. Data | stock `data/global/excel/states.txt` row 220 | `chronicleportal`: `plrstaydeath=1`, `stat=customization_index`. Rows 218 `chroniclebacklight` (overlay `chronicle_backlight`) and 219 `chroniclefootprints` have no stat. Same in our `files/data/global/excel/states.txt` |
| | stock `itemstatcost.txt` row 364 | `customization_index`: `Send Bits=32`, no `Save Bits` |
| 2. Toggle | `FUN_141484670` (0x1484670), Chronicle widget | Sends client packet `0x65` via `FUN_1400ec780` (#1714). The issue's "flag" `0xdc` is state id 220, and `FUN_1403351b0` (0x3351b0) is the state test (bit array at unit data `+0xaf0`, the state array D2RCore also reads; `knowledge/engine-re.md` section 5) |
| 3. Server handler | `FUN_1404b67b0` (0x4b67b0), in `D2Game\src\Player\PlrMsg.cpp` (string at 0x1d33ac0, line 0x1f02) | Packet is 13 bytes (asserts size `0xd`): `+0` cmd, `+1` u32 state, `+5` u32 on/off, `+9` u32 `extra`. It accepts only state 0xda (reward type 1), 0xdb (type 0) or 0xdc (type 2). **For 0xdc it rejects `extra > 1`** (`0x4b6844: cmp [rsp+0x41],eax; jbe`, with eax = 1). Then `FUN_1403d8870(player, type)` must return at least `1.0f` (`DAT_141cba904`; the fraction of that Chronicle category completed). On "on", it creates a stat list (`FUN_1402f7300`), sets its state (`FUN_1402f72f0`), attaches it (`FUN_1402f2cb0`), sets **stat 0x16c = `extra`** (`FUN_1402f7c00(..., list, 0x16c, extra)`) and turns the state on (`FUN_1403354c0`). On "off", it removes the list (`FUN_1402f7920`, `FUN_1402f4180`) |
| 4. Server sender | `FUN_14047a450` (0x47a450), in `D2Game\src\Game\SCmd.cpp` (line 0xcc1) | Builds packet `0x82`, 0x50 bytes, sent with `FUN_1404817f0(client, buf, 0x50)`: `+1` owner unit id, `+5` owner name (up to 0x3c chars), `+0x42` portal id, `+0x46` remote portal id, `+0x4a` u8, `+0x4b` u16, `+0x4d` u16 (callers' args, meaning not traced), **`+0x4f` = 0 unless the owner has state 0xdc; then it is stat 0x16c of that state's stat list** (`FUN_1402f5940(owner, 0xdc)` finds the list, `FUN_1402f5df0(..., list, 0x16c, 0)` reads the stat), truncated to a byte (`0x47a5e3: mov [rsp+0x7f], al`) |
| 5. Client handler | `FUN_14012de40` (0x12de40) | Reads the same layout: owner name at `+5` (`FUN_1401cb070`), copies `+0x4b`/`+0x4d`/`+0x4a` to the portal unit `+0x1b6`/`+0x1b8`/`+0x1ba`, and **`+0x4f` to `+0x1bb` on both the local portal (`+0x42`) and the remote one (`+0x46`)**; then `FUN_140136940` (RosterLinkTownPortal). The opcode `0x82` is the server's (step 4). No table entry for this handler was found in the dump; the link from opcode to handler rests on the matching 0x50-byte layout (1.3.1, static). On 1.4.0 this handler is blanked and D2RCore's own handler writes the byte: runtime R2-R8 read it at portal `+0x1bb` |
| 6. Render pick | `FUN_140778e00` (0x778e00), HD unit setup | Looks up the unit (`FUN_14009a5d0(id, 2)`), and **only if unit type 2 and class `0x3b` (object 59, TownPortal)** reads `idx = byte [unit+0x1bb]` (`0x77903f`). Then it takes the entity's `VfxVariantStreamComponent` (`FUN_1406e5a10`), asserts `idx < size` (`FUN_14074a400`), asserts the stream's state byte `+200 == 4` (loaded) (`FUN_14074d9c0`), and creates the unit's effect from `streams[idx]` (`FUN_14073e130`, then `FUN_140eb2ba0`; the effect object itself was not traced) |
| 7. Streams | `FUN_140d53bc0` (0xd53bc0) -> `FUN_140d30460` (0xd30460) | For every entity with a `VfxVariantComponent`, emplaces a `VfxVariantStreamComponent` (0x98 bytes) and fills it from the variant list (`FUN_140d4a250`) |
| 8. Component | `FUN_140d3f500` (0xd3f500), `FUN_140d33380` (0xd33380), JSON reader `FUN_140d36f40` (0xd36f40) | `VfxVariantComponent` is 0xb98 bytes: a small vector of 0xb8-byte `VfxDefinitionComponent` entries, inline capacity 16 (`0x8000000000000010`), grown on the heap past that. No size cap was seen. entt storage: `FUN_14096a2c0` (0x96a2c0); type index `FUN_14096f460`; type hash `0xc7b32398` (FNV-1a of `struct VfxVariantComponent`). The hash `0x11058700` from #1714 is `struct VfxDefinitionComponent`, not the variant |

Stock `data/hd/objects/vfx_only/town_portal.json` (CASC, `C:/Games/Diablo II Resurrected`): entity `entity_root`
has `VfxDefinitionComponent` `vfx_town_portal_NewStuff.particles` and `VfxVariantComponent.vfx` = `[0]`
`vfx_town_portal_NewStuff.particles` (blue), `[1]` `vfx_town_portal_chronicle.particles` (gold). Both `.particles`
are listed in `dependencies.particles`.

## Answers to #1714

- **Where the index is picked:** `FUN_140778e00` at 0x77903f reads object unit `+0x1bb` for class 59 only.
- **What feeds it:** server packet `0x82` byte `+0x4f` <- owner's stat 364 under state 220 (`FUN_14047a450`) <- client
  packet `0x65` `extra` (`FUN_1404b67b0`). The Chronicle widget sends `extra` = 1 when it turns the portal on.
- **Meaning of `extra`:** the variant index (stat 364). State 220 on + stat 0 would mean variant 0 (blue).
- **Can it go above 1:** in the data and render path, yes. The packet byte allows 0-255, the variant list grows. Only
  the `0x65` handler caps it (`extra <= 1`). An index at or past the list size hits the asserts in step 6; in a release
  build they fall through to an out-of-range read, which crashes every client that draws the portal (runtime R10); keep every index inside the list.
- **Who sees it:** the index rides in packet `0x82`. Whether the server sends it to every client in the game or only
  the owner's: every client in view, late joiners included (runtime R7, R8, R13).
- **Other portals:** the class `0x3b` test means only object 59 uses the variant. Object 60 (permanent portal) and
  PD2's `xactportal_*` objects do not.

## Cheapest plugin route

1. **Data:** add entries to `entity_root`'s `VfxVariantComponent.vfx` in our `town_portal.json` (index 2, 3, ...), each a
   `VfxDefinitionComponent` with its own `.particles`, and list each file in `dependencies.particles`. Keep `[0]` blue
   and `[1]` gold.
2. **Server, no hook:** on the host, give the owner state 220 with stat 364 = N. That is exactly what the `0x65` handler
   does (step 3), so the sender (step 4) and every client after it need no change. The SDK has no state or stat
   service (`third_party/PluginSDK/include/D2RLPlugin/`: no state API in any header), so the plugin calls D2R's own
   functions: `FUN_1402f7300` / `FUN_1402f72f0` / `FUN_1402f2cb0` / `FUN_1402f7c00` / `FUN_1403354c0`, with the
   argument counts read at the handler's call sites (`knowledge/engine-re.md` 4.7). Tried since: it works on loader
   1.4.0 (runtime R1-R8 below).
3. **If a hook is wanted instead:**
   - Server sender, the stat read in `FUN_14047a450` (sets `+0x4f` for every receiver);
   - or the `0x65` gate, to let the client packet carry `extra > 1` (the stock widget only sends 0/1 and needs 100%
     Chronicle, so this alone does not help);
   - or client-only, the `0x82` handler (only that player's view changes).

   On 1.4.0 the `0x65` gate and the client `0x82` handler are blanked (see "Loader 1.4.0: which part of the chain the
   loader owns"); only the server sender is left.

Stat 364 has no `Save Bits`, so its value is not saved; and neither is state 220 (runtime R9). The stock
client sends its Chronicle choice again at join (runtime R12); `FUN_1400942a0` (0x942a0), which re-sends `0x65` for
0xda/0xdb on a timer, is not that path. A plugin should apply the state at every game join.

## Signatures (each matches once in the dump)

`??` covers rip-relative and call/jump displacements.

| Site | RVA | Bytes |
|---|---|---|
| Client `0x82` handler entry | 0x12de40 | `48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 41 56 41 57 48 83 EC 20 44 8B 79 01 48 8B D9 8B 69 42` |
| Client render read (class 59 test + `movzx r15d, byte [rax+0x1bb]`) | 0x77902c | `83 38 02 0F 85 ?? ?? ?? ?? 83 78 04 3B 0F 85 ?? ?? ?? ?? 44 0F B6 B8 BB 01 00 00` |
| Server `0x82` sender entry | 0x47a450 | `40 55 41 54 41 56 41 57 48 81 EC A8 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4` |
| Server sender stat read (state 0xdc, stat 0x16c) | 0x47a5b4 | `BA DC 00 00 00 C6 44 24 7F 00 48 8B CE E8 ?? ?? ?? ?? 48 85 C0 74 ?? 0F B6 8D 06 01 00 00 45 33 C9 41 B8 6C 01 00 00` |
| Server `0x65` handler entry | 0x4b67b0 | `40 53 56 57 41 55 48 83 EC 58 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 48 49 63 D9 49 8B F0 48 8B FA 4C 8B E9 83 FB 0D` |
| Server `0x65` state switch and `extra <= 1` gate | 0x4b6831 | `2D DA 00 00 00 74 ?? 83 E8 01 74 ?? 83 F8 01 75 ?? B2 02 39 44 24 41 76 ??` |

None of these entries starts with `FF 25` (no D2RLoader hook there). `FUN_1402f5df0` (the stat read) is a `jmp` through
`_DAT_143e2a208` (likely set by D2RCore **[unverified]**), so do not hook it.

## Runtime validation (2026-12-03, loader 1.4.0-beta)

Game runs for #1714's open points. Every claim in this section was seen in a run unless marked **[assumption]**.

### Setup (reproducible)

- Slots: Slot3 (host) and Slot4 (TCP/IP client, Direct Join `127.0.0.1`), both D2RLoader **1.4.0-beta**, D2R 3.4.95032,
  game image stamp `0x69a774a9`; the 1.4.0 test harness (d2r-test-harness #10, `test-harness.dll` sha256 `a74a275e…`)
  was already in both slots and drove clicks and console lines. Characters: the slots' level 99 `testpal` (host) and
  `testama` (client), Hell, LAN game. R11-R13 ran later with `testsor` (host) and `testpal` (client), same build.
- Build: `origin/migration/loader-1.4.0` at `a41d6f62` plus two throwaway changes, removed from both slots afterwards
  (clean head reinstalled, saves restored from backup):
  1. a `core-events portalvfx <0-255>|off|show [player unit id]` console command (source below; no id = every player);
  2. `data/hd/objects/vfx_only/town_portal.json` = the stock file (from CASC) with two more `VfxVariantComponent.vfx`
     entries, `[2]` stock `vfx_town_portal_NewStuff_NewRed.particles` and `[3]` our own
     `vfx_invader_portal_black.particles`, both also added to `dependencies.particles`.
- Client-side proof: a read-only probe (`ReadProcessMemory` only, the toolkit's `unit_probe` table walk with the 1.4.0
  stamp) that prints each client TownPortal unit (object 59) and its byte `+0x1bb`. On 1.4.0 the game runs inside the
  loader executable, not `D2R.exe`, so the probe picks the slot process whose image stamp is the game's.

The PoC command (core-events; `FirstGame`, the RVAs and `ThreadService` use are the ones `max_level_aura.cpp` and
`maps/native_stats.cpp` already ship):

```cpp
// Game thread (SDK ThreadService::runOnGameThread), for every in-game client of the host's game:
void* list = UnitStateList(player, 220);                       // replace an old one, as the 0x65 handler's "off"
if (list) { SetStateBit(player, 220, 0); DetachStatList(player, list); FreeStatList(dataFlag, list); }
list = NewStatList(0, 0, /*unit type*/ 0, unitId);
SetListState(list, 220);
AttachStatList(player, list, 1);
SetListStat(dataFlag, list, 364, n, 0);                        // customization_index
SetStateBit(player, 220, 1);
```

### Results

| # | Check | Result | Evidence |
|---|---|---|---|
| R1 | PoC on 1.4.0: SDK console command -> `ThreadService` game thread -> engine calls | **Works.** The core-events log printed `state 220 268435456, list yes, stat 364 = N` (bit 28 set, as the static pass predicted) | core-events log |
| R2 | Index 0, no state | Blue portal, client byte 0 | probe + screenshot |
| R3 | Index 1 (native gold) | Gold portal, byte 1 | probe + screenshot |
| R4 | Index 2 (stock red particles in a new slot) | Red portal, byte 2 | probe + screenshot |
| R5 | Index 3 (a mod-shipped `.particles`) | Black portal, byte 3 | probe + screenshot |
| R6 | State changed while a portal is open | The open portal keeps its old byte and look; only the next cast takes the new index. The variant is fixed when the portal object is created | probe: unit 23 stayed 0 after `portalvfx 1` |
| R7 | Host-owned portal seen by a non-owner client | Client got byte 3 and showed it black. The client **joined after** the portal was cast, so the byte also reaches a late joiner | probe on Slot4 + screenshot |
| R8 | Client-owned portal (state set by the host's plugin on the client's server unit) | Red on the client and on the host; the host's open black portal stayed black on both. The client entered Cold Plains after the host had cast: on arrival its table already held the host's portal with byte 3 | probe on both slots + screenshots |
| R9 | Persistence | After Save and Exit on both and a new game, neither player had state 220 (`state 220 0, list no`). The state and stat are **not saved**: a plugin must apply them at every join | core-events log |
| R10 | Out of range: index 4 with 4 entries | **Both games crashed**, host and client 80 ms apart (see below) | loader logs, crash reports |
| R11 | Stock Chronicle toggle on 1.4.0 (no PoC call): `cheat chronicleFillRunewords 100` (plain `chronicleFill 100` printed "handled" but filled nothing), Esc > Chronicle > View Rewards, tick the portal reward (100%), close the panel | The server set state 220 with stat 364 = **1** when the panel closed (not at the tick); the next portal was gold, byte 1. D2RCore's replacement of the `0x65` gate passes the stock toggle | core-events `portalvfx show` before/after + probe + screenshot |
| R12 | Stock choice after Save and Exit and a new game, nothing ticked again | State 220 with stat 364 = 1 was back on the server right after the join. The stock client keeps the Chronicle choice itself and sends it again at join (unlike R9, where only the PoC had set the state) | core-events log, fresh game |
| R13 | Different index per owner at once: host (stock gold ticked) `portalvfx 3 1`, client `portalvfx 2 27`, both cast in Cold Plains | Host portal byte **3** (the plugin replaced the stock gold), client portal byte **2**, and both clients' tables hold both portals with those bytes | probe on both slots + screenshots |

R10 in detail: `BC_ASSERT: vfxIndex < variantVfx->assets.size()`, then `BC_ASSERT: n < m_size` (`n = 4`, `m_size = 4`,
`blz\vector.h:459`); Slot4 also `variantVfx->assets[vfxIndex]->IsReady()`. Release builds continue past the asserts.
Both games then stopped with `0xC0000005` at `0x14077912E` (inside `FUN_140778e00`, the render pick), reading
`0xFFFFFFFFFFFFFFFF`. Crash reports: `Slot3|Slot4\d2rloader\crashes\d2r-crash-report (2026_12_04 05_43_55_* UTC …).log`
and the matching `d2r-monitor-crash-report`. No dump files. Every client that builds the portal crashes, so one bad
index on the server takes down every player who sees that portal. The owner reported that the PC nearly locked up
while both games crashed at once. **Do not repeat this test with two games**; it needs no repeat.

### Loader 1.4.0: which part of the chain the loader owns

Read in the live 1.4.0 image (Slot3) with the probe, against the "Signatures" table above:

| Site | 1.4.0 |
|---|---|
| Client `0x82` handler `0x12de40` | **Blanked** (`int3`): 0x12cc95..0x130160 (13,515 bytes) is all `cc`; D2RCore runs its own client packet handlers there |
| Render read `0x77902c` | matches |
| Server `0x82` sender `0x47a450`, its stat read `0x47a5b4` | match |
| Server `0x65` handler `0x4b67b0` and its `extra <= 1` gate `0x4b6831` | **Blanked**: 0x4b60d2..0x4bdc10 (31,550 bytes) is all `cc` |

The game build is the same under both loaders (same RSDS GUID, `docs/research/loader-1.4.0/findings.md` R2-3), and the
1.3.1 dump `D2RLoader_6ab3782c_dump.exe` still holds those bytes, so the blanking is 1.4.0's own. D2RCore's
replacements kept the behaviour this research needs: R3-R8 passed through them. So on 1.4.0 any hook on the client
`0x82` handler or on the `0x65` gate has no D2R bytes left to hook, while the hookless route touches neither.

### Proven, assumed, still open

- **Proven (runtime, 1.4.0):** R1-R13 above; the variant byte reaches every client, including a late joiner and a
  client that enters the level after the cast (R8); index 2+ needs only JSON; the variant is fixed at portal
  creation; each owner's portal keeps its own index; the state is not saved by the server, but the stock client re-sends
  its own Chronicle choice at join; a plugin write replaces the stock value; an index at or past the list size crashes
  every client that renders the portal.
- **Proven (static, 1.3.1 dump; not re-run on 1.3.1):** the chain in "The chain". The 1.3.1 harness slot (Slot2) was not
  used for runs because the 1.4.0 slots had a working harness.
- **Assumption:** the server sends `0x82` again whenever a portal comes into view (R7, R8 and R13 never showed a
  portal without its byte). The client handler is D2RCore's on 1.4.0, so it was not traced in code.
- **Not observed, static only:** unticking the Chronicle reward sends `0x65` "off", which removes state 220 whatever set
  it (the handler's "off" branch in "The chain").
- **Not traced:** footprints (219) and backlight (218) carry no stat, so they have no variant index; the "Warlock
  Weapon VFX" panel was not traced.

## Recommendation

Hookless, server-side, data-driven:

1. **Data:** extra variants are entries `[2]`, `[3]`, ... of `entity_root`'s `VfxVariantComponent.vfx` in our
   `town_portal.json` (each `.particles` also in `dependencies.particles`); `[0]` blue and `[1]` gold stay.
2. **Plugin, no hook, SDK services first:** the `max_level_aura.cpp` pattern. Register `GameJoined` (and `LevelChanged`,
   as a cheap re-check) with the SDK lifecycle service; in the callback queue work with `ThreadService::runOnGameThread`;
   there walk the game's clients and give each player who should have a colour state 220 with stat 364 = N, with the
   calls of D2R's own `0x65` handler (the PoC above). It must run at every join (R9). On a TCP/IP client
   `runOnGameThread` returns `Unavailable` and nothing is done there: only the host applies it, and the byte reaches
   every client (R7, R8).
   **Known gap, multiplayer:** the SDK gameplay events fire on the UI thread for the host's own player only
   (`max_level_aura.cpp`'s shortcut note). A remote player's join fires nothing on the host, and that player's stock
   `0x65` at join (R12) then replaces any value already set. Not tested: a remote join with a plugin choice active
   (R13 used console commands). The implementation needs a server-side per-client join trigger, or a periodic
   game-thread re-check of each client's state 220 / stat 364, before multiplayer use.
3. **Clamp:** never set N at or past the JSON's variant count (R10). Keep that count next to the JSON (one constant,
   checked by a test that reads `town_portal.json`), and fall back to 0 for anything out of range, such as a stored
   choice from a newer build. The crash happens on every client that draws the portal, so every player in a TCP/IP
   game needs the same mod version (the same variant count); a host clamp cannot protect a client with fewer entries.
4. **Where the choice lives:** not in the state (R9). Store it where the mod keeps per-character settings and re-apply
   it at join. Which store is a design choice for the implementation issue.
5. **Living with the stock Chronicle toggle:** the stock client re-sends its own choice at join (R12) and on every
   toggle. Seen: stock-to-plugin replacement (R13). **[assumption, static 1.3.1 handler only]** a stock toggle after
   the plugin's write replaces it, and "off" removes it; on 1.4.0 that handler is D2RCore's. Apply after the join's
   own `0x65` (for the host, a `LevelChanged` re-check covers a late one; remote players need the trigger in step 2) and
   treat a player's stock toggle as their latest choice, or hide the stock reward checkbox in the mod's Chronicle UI.

Why this route: it uses only SDK services (console, lifecycle, threads) plus the engine calls the plugins already make
under both loaders, and adds no hook. On 1.4.0 the client `0x82` handler and the `0x65` gate, the two hook sites the
static pass listed, are blanked and run in D2RCore. The two sites this route depends on, the server sender and the
render read, are D2R code unchanged under both loaders. Missing SDK capability: a state or stat service. With one, the
five engine calls become a single SDK call (a request still to be written in `docs/upstream-requests/drafts.md`).

## Angelic Portal readiness (#3330)

The original #3330 implementation put the authored Eclipse effect at
`data/hd/vfx/particles/objects/vfx_only/town_portal/vfx_town_portal.particles`.
At the time, only the third variant and its particle dependency used this path. The root and index 0 still use
`vfx_town_portal_NewStuff.particles`. Index 1 and the mod's `xactportal_gold` use Chronicle gold.
Keep the native dependency order (gold, blue) and append Eclipse. The variant array determines the index.

### Why the filename matters

On the 95032 Loader 1.4.0-beta image (stamp `0x69a774a9`), the initialization loop at RVA
`0x771980` requests 21 paths from `0x2405fe0` and keeps references in the vector at `0x2404510`
until cleanup at `0x77f640`. Entry 15 is the unsuffixed path. Both stock colors are also on the list.
The existing 1.3.1 and 1.4.0 image snapshots both contain these paths and 21 non-null retained handles.
Both snapshots came from installations of 95032. The 93847 asset audit below does not establish
the runtime behavior of that build.

The manifest reader (`0xd81050`) and variant builder (`0xd4a250`) look up particle assets by path
and can start asynchronous work on a cache miss. Neither guarantees completion before object 59
selects its stream. The renderer checks the selected handle's state byte at +0xc8 for 4 before
creating the effect (`unit_translation.cpp` line 2022, assertion return RVA `0x779148`).
Changing dependency order gives no completion guarantee. The SDK's ResourceService registers
virtual file bytes. It exposes no renderer residency guarantee.

### Evidence and limits

- A fresh Angelic-first cast on a separate filename intermittently logged
  `variantVfx->assets[vfxIndex]->IsReady()`. Per-act preload lists still allowed the assertion
  on late join and were removed.
- Two matched LAN controls used index 2. Shared Chronicle gold rendered cleanly. Identical gold
  bytes at a distinct path reproduced the assertion on the fresh late guest. The guest's object 59
  already had byte 2 about 420 ms before the log entry. These were separate single observations.
- One installed-only 95032 control redirected the third entry and dependency to the retained path.
  Both processes held the same respective handle from menu through closure. The read-only probe
  sampled state 4 before the host cast and before the guest joined. Host field unit 29 and guest
  town unit 33 both had byte 2 and visibly rendered Eclipse. The guest reached the Blood Moor,
  the host traveled to town and back, and the portal disappeared on both clients. No assertion
  was logged. The observer frames did not establish a closing flourish. The guest observed the
  host's choice in ordinary LAN play. Authenticated guest selection was outside this check.
- The renderer can reach state 4 on a failed load too. Require visual confirmation of the starry
  aperture, lower-left flare and moving arcs. One clean pair does not establish reliability.

### Source qualification and rechecks

Run `python tools/solar_eclipse.py --game <stock-install> --verify` separately on each supported
installation with the pinned toolkit and CascLib. Omit `--verify` to regenerate in the worktree.
The generator reads the build number from the installation and checks the stock definition,
the build-specific particle SHA-256 and direct filename references in its own CASC inventory.
Hosted tests reconstruct the original definition from committed data and regenerate the authored
effect and masks without opening CASC.

| CASC build | Unsuffixed particle SHA-256 |
| --- | --- |
| 3.3.93847 | `d739fab1236a5c820d20df7e24b1ec8db361c9d226db07ed78daa82e5629e545` |
| 3.4.95032 | `a61afd432b9c75d7971e001925cc1b30a948490e7b5729fe5db621978c428737` |

Independent CascLib product queries confirmed both builds. Their five portal particle payloads
differ. Both unsuffixed effects have 34 layers and ObjectState and Fade inputs. The two stock
town portal definitions, state machines and object registries matched byte for byte. Each audit
covered 8,159 JSON files and 2,206 particle string tables. No direct consumer of the unsuffixed
path was found. Computed names, alternate modes and other mods can still conflict.

**This check runs during authoring only.** A game update can change what an already installed
override replaces. Requalify the consumer list, stock hashes, retained list and load behavior
whenever game data, Loader or its image changes. Do not refresh the hashes just to pass the check.
Every peer, including a late joiner, needs matching data and plugins even when version strings agree.

Before adoption, compare the same build with and without the override using disposable profiles.

1. Start separate fresh processes for the first blue and first Chronicle cast. Verify indices 0
   and 1, actual color, travel and disappearance. Repeat after an act transition and an HD to
   Legacy to HD switch.
2. Compare Cain's rescue portal, the guild and permanent red portals, the second permanent red
   variant, both end-game red portals and the mod's gold and red act portals. Check appearance,
   destination and interaction wherever the object is reachable. Record unreachable cases.
3. Repeat cold index 2 casts and joins with a fresh guest entering after the portal opens.
   Record the retained name, stable handle and sampled state before first use, both unit indices,
   rendered motion, travel and observer closure. Check both logs for readiness, bounds and
   missing assets. Stop on a mismatch or assertion.

## Archangel's Wake readiness (#3541)

On build 95032, the first Wake cast reached the readiness assertion at return RVA `0x779148`.
The variant and dependency both named `vfx_archangels_wake.particles`. There was no bounds assertion
and the effect subsequently appeared. This matches the asynchronous first-use case above.

Both object 59 and the recorded object 60 entrance now select the startup-retained
`vfx_town_portal.particles` for variant 4. The picker reads the same file. Retired variant 2 keeps
its own effect at `vfx_solar_eclipse.particles` and remains unavailable to the sender. The two
particle payloads, their masks, the stock base effects and the other indices are unchanged.

Repeat the cold cast and late-join checks above with index 4 and the white-gold wings and violet
opening. Check both portal ends, travel, closure and a fresh map entrance. Inspect both logs for
readiness assertions even if the effect is visible.

### Only one Wake drawn (#3603)

With two Wakes in one area only the older one was drawn, on every client and whoever owned them. When it closed, the other
appeared. D2R keeps the cards of all Wakes in shared particle pages, and in a page read from the running game the second
card stood at x 22540.05: its portal's 11268.06, added twice, plus the card's own 3.92. Everything else in the row was
right. AssetKit's script compiler had given `xform_l2w_f_masked` its result in the register of its argument. That
fits a transform that writes four floats per particle, so in place the next particle's x is moved early (read from the
result, not from the kernel's code). None of the 47,095 transform calls in the 2,206 stock effects runs in place.
`tools/archangels_wake.py` now keeps the argument in use past the call, and a test refuses such a call in the effect. The
retired Eclipse effect and three direction transforms in `pd2r_warcry_shockwave.particles` still have it.

## Map entrances (#3523)

A map entrance is red portal 60 in Harrogath to the map level just opened. Its look follows the opener's portal choice
(`plugin/core-events/maps/entrance_look.cpp`). Chronicle gold (1), Black Invader (3) and authorized Wake (4) carry over. Angelic (2) is retired (#3537).
Blue, explicit or the default, and anything unknown stay stock red: D2R's sender reads both as stat 0.

- Trace on 95032, loader 1.4.0, host view: the HD unit setup `0x778e00` ran for entrance unit 32 7 ms after the opening,
  with destination 177 already at object data `+0x8`. It did not run again during 13 s in town. It ran again when the
  player came back to town after 25.5 s. The linked return portal (unit 43) had destination 109.
- Since #3603 the record also names the opener, and each client draws Archangel's Wake only for an opener it has checked
  ([who draws a look](../../features/cosmetic-rewards.md#who-draws-a-look)).
- The host records the look per map level before `OpenRedPortal`. It sends the game's records to every guest at
  that point and to each guest at its join. The patch at `0x77902c` gives a class 60 unit a stream only when it
  stands in Harrogath and its destination has a record.
- `portal_permanent.json` is the stock 95032 file plus `[red, gold, Angelic, Black Invader, Wake]` and the
  Angelic and Wake textures from `town_portal.json`. Wake uses the retained path above for both objects.
  A portal without a record never reads the list.
- The relay clobbers only volatile registers. The call just before the site leaves only `rax` live. Both successors
  write `rax`, `rcx` and `rdx` before reading them: the call at `0x77904d`, and `mov rax,[r13]` at `0x7791b6`.
  `mov r15d,eax` zero-extends as the stock `movzx` did, and `ret` keeps the flags of `cmp eax,-1` for the `je`.
- Guests get the records over the plugin channel, which is separate from the game's object packets. A two-client trace
  (guest present: first setup 71 ms after the opening, destination already set; no repeat while watching) showed that the
  look is set once, when the client builds the portal. So the relay also remembers an entrance built before its record,
  with its HD entity (the setup's `r12d`). When the record arrives, a refresh repeats the setup's stream step with the
  setup's own calls, decoded from the same unique block: VFX slot, stream storage and index, effect handle (state 4),
  create, release. It works only for a live entity whose client unit is still that entrance. The new effect is made before
  the old one goes, so a failure leaves the blue or red portal.
- The refresh must run while D2R's entity registry is open (byte `+0x110`, asserted by its getter `0x9125c0` as
  `m_registryIsMutable`). The HD frame step `0x780120` waits for the VFX jobs, which opens the registry (`0x913df0`), then
  closes it (`0x7804c3`, `0x912c90(registry, false)`) and starts the next jobs. Every loader UI-thread callback lands in
  the closed part: in two clients none saw it open during ten minutes of play, while samples from outside found it open
  27% of the time, always held by the thread that ran the setup. So the refresh runs right before that closing call
  (#3603), in place of the terrain wait `0xe7c9f0` called at `0x7804b4`: it does the wait, asks the getter `0x9124e0` for
  the registry as the step does next, and refreshes. The wait takes no arguments, its result is not used, and it leaves the
  registry open. The closing call itself must stay stock: the loot filter checks the calls at `0x7804af`, `0x7804b9` and
  `0x7804c3`, and with one changed its light beams stay off (#3633). With a proof held back for 4 s, a town
  portal opened blue and became the Wake without an assertion.
