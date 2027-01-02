# PD2's patch table against our ports: Patch records by feature, part 1 of 3

Part of the [PD2's patch table against our ports](README.md) index.
<!-- split by docs/features/core-rules/_split.py (#2867) -->

## Patch records by feature

Each row lists its record count, then each site. A D2Game call site is the `e8` byte; the record's offset is one byte later.

### Sound engine (volume groups)

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 261: D2Client call `+0x14f92`, `+0x14fb2`, `+0x15192`, `+0x1ddbd`, `+0x1df0e`, `+0x1df79`, `+0x1e212`, `+0x1e278`, `+0x1e290`, `+0x1e2a8`, `+0x1e2c0`, `+0x1e2f3`, `+0x1e305`, `+0x1e324`, `+0x1f367`, `+0x20b61`, `+0x22c6f`, `+0x22d11`, `+0x22d77`, `+0x231b1`, `+0x23506`, `+0x23683`, `+0x23695`, `+0x2373c`, `+0x23755`, `+0x237b0`, `+0x23836`, `+0x23898`, `+0x238e0`, `+0x23a00`, `+0x23d96`, `+0x23e04`, `+0x23f72`, `+0x23f8a`, `+0x23fae`, `+0x24003`, `+0x24029`, `+0x2404f`, `+0x24072`, `+0x24080`, `+0x240a3`, `+0x240b1`, `+0x240d7`, `+0x240e8`, `+0x24112`, `+0x2413f`, `+0x24157`, `+0x24189`, `+0x241a1`, `+0x241b9`, `+0x2420a`, `+0x242fb`, `+0x2440b`, `+0x2446c`, `+0x24554`, `+0x24563`, `+0x24a26`, `+0x24ac8`, `+0x28226`, `+0x282e2`, `+0x29a8e`, `+0x2c02d`, `+0x40b47`, `+0x40c80`, `+0x40d29`, `+0x46f48`, `+0x4786e`, `+0x479be`, `+0x479d2`, `+0x47a5a`, `+0x4804e`, `+0x484be`, `+0x49278`, `+0x4a84a`, `+0x4aabb`, `+0x4ab09`, `+0x4b264`, `+0x4b281`, `+0x4b60b`, `+0x4b69e`, `+0x4bcf1`, `+0x4e5f0`, `+0x4e60a`, `+0x4e624`, `+0x4e63e`, `+0x4e66f`, `+0x4e6b8`, `+0x506f8`, `+0x507ab`, `+0x53271`, `+0x57a66`, `+0x598b1`, `+0x59921`, `+0x59991`, `+0x5a2cb`, `+0x5a347`, `+0x5a384`, `+0x5a3bb`, `+0x5a45d`, `+0x5a492`, `+0x5a4da`, `+0x64cef`, `+0x65167`, `+0x65205`, `+0x65227`, `+0x66f86`, `+0x6849c`, `+0x68518`, `+0x68659`, `+0x6fc9b`, `+0x71963`, `+0x71a1c`, `+0x72c78`, `+0x736b2`, `+0x7380f`, `+0x7417c`, `+0x7987d`, `+0x79b13`, `+0x79c33`, `+0x7cde2`, `+0x7d081`, `+0x7d374`, `+0x7d5ad`, `+0x7d834`, `+0x7e660`, `+0x80687`, `+0x82761`, `+0x827e5`, `+0x827fa`, `+0x828e6`, `+0x84704`, `+0x8ad73`, `+0x90f82`, `+0x91095`, `+0x9617e`, `+0x9624d`, `+0x96440`, `+0x96652`, `+0x96851`, `+0x96a63`, `+0x96dde`, `+0x96fe1`, `+0x97096`, `+0x972ae`, `+0x98d49`, `+0x98e82`, `+0x98ec7`, `+0x991b3`, `+0x9ad3c`, `+0x9ae4a`, `+0x9b391`, `+0x9b3e7`, `+0x9b4bc`, `+0x9bd84`, `+0x9bdcc`, `+0x9be12`, `+0x9bf63`, `+0x9c15d`, `+0x9c19a`, `+0x9c1cc`, `+0x9c20e`, `+0x9c341`, `+0x9f80f`, `+0x9f84e`, `+0x9f9a6`, `+0x9f9cf`, `+0x9fddd`, `+0x9fead`, `+0xa02c9`, `+0xa0456`, `+0xa1c4c`, `+0xa1c72`, `+0xa20db`, `+0xa2124`, `+0xa2194`, `+0xa2bdf`, `+0xa2c05`, `+0xa2e75`, `+0xa2e9b`, `+0xa4541`, `+0xa45a1`, `+0xa6f9e`, `+0xa6fb2`, `+0xaa552`, `+0xaa5ca`, `+0xaa9b1`, `+0xadb09`, `+0xadb1e`, `+0xb15f4`, `+0xb255e`, `+0xb36df`, `+0xb759f`, `+0xb91a9`, `+0xbb4df`, `+0xbb630`, `+0xbcd87`, `+0xbce6e`, `+0xc4bbc`, `+0xc5020`, `+0xc6974`, `+0xc6c9a`, `+0xc6ccd`, `+0xc6cde`, `+0xc6df5`, `+0xc8872`, `+0xc8f23`, `+0xc916e`, `+0xc9c74` (to `0x88a70`) -> PD2 `0x102c6c60`<br>D2Client `+0x22625`: `8e` -> `92`<br>D2Client `+0x22642`: `8e` -> `92`<br>D2Client `+0x22e41`: `8e` -> `92`<br>D2Client `+0x22f51`: `8e` -> `92`<br>D2Client `+0x230e7`: `8e` -> `92`<br>D2Client call `+0x232ce`, `+0x232fc`, `+0x2331e`, `+0x23346`, `+0x23374`, `+0x2339f`, `+0x233c7`, `+0x233ef`, `+0x2341a`, `+0x23445`, `+0x23470`, `+0x53089`, `+0x53103`, `+0x53263`, `+0x5349e` (to `0x45570`) -> PD2 `0x102c82b0`<br>D2Client `+0x23ab7`: `8e` -> `92`<br>D2Client `+0x23b6d`: `8e` -> `92`<br>D2Client call `+0x44bcb`, `+0x44ea0`, `+0x71adf`, `+0x71bae` (to `0x5f020`) -> PD2 `0x102c5520`<br>D2Client call `+0x4509d` (to `0x5ef90`) -> PD2 `0x102c5460`<br>D2Client call `+0x4515d`, `+0x453b5`, `+0x89a9b` (to `0x5d110`) -> PD2 `0x102c73a0`<br>D2Client call `+0x45162`, `+0x453ba`, `+0x89aa0` (to `0x885a0`) -> PD2 `0x102c83b0`<br>D2Client call `+0x453bf` (to `0x88d20`) -> PD2 `0x102c79a0`<br>D2Client call `+0x453c4` (to `0x5d180`) -> PD2 `0x102c7360`<br>D2Client call `+0x453c9` (to `0x5df50`) -> PD2 `0x102c6a70`<br>D2Client `+0x5deb3`: `8e` -> `92`<br>D2Client `+0x5dedf`: `8e` -> `92`<br>D2Client `+0x5df16`: `8e` -> `92`<br>D2Client `+0x7d9ec`: `54` -> `6c`<br>D2Client call `+0x7da1a`, `+0x88ae3` (to `0x87d80`) -> PD2 `0x102c76d0`<br>D2Client `+0x87ffc`: `8e` -> `92`<br>D2Client `+0x8803b`: `8e` -> `92`<br>D2Client `+0x8828e`: `8e` -> `92`<br>D2Client `+0x88458`: `8e` -> `92`<br>D2Client `+0x8856b`: `8e` -> `92`<br>D2Client `+0x88735`: `8e` -> `92`<br>D2Client `+0x88aa4`: `8e` -> `92`<br>D2Client `+0x88c7f`: `8e` -> `92`<br>D2Client call `+0x892cd` (to `0x5d7a0`) -> PD2 `0x102c6b20`<br>D2Client call `+0x89aa5` (to `0x45520`) -> PD2 `0x102c5690`<br>D2Client call `+0x9cdae` (to `0x5ee70`) -> PD2 `0x102c5d70` | `+0x14f40`, `+0x14fd0`, `+0x1e160`, `+0x1ef10`, `+0x20a60`, `+0x225d0`, `+0x22c10`, `+0x22ca0`, `+0x22d60`, `+0x22da0`, `+0x22eb0`, `+0x23070`, `+0x23170`, `+0x23200`, `+0x23630`, `+0x237e0`, `+0x23a30`, `+0x23c00`, `+0x23f20`, `+0x242b0`, `+0x24490`, `+0x24680`, `+0x24a70`, `+0x29990`, `+0x2bf40`, `+0x40ca0`, `+0x44b50`, `+0x46ee0`, `+0x47970`, `+0x47d60`, `+0x483b0`, `+0x4a4f0`, `+0x4a8c0`, `+0x4b5d0`, `+0x4bc80`, `+0x4dc70`, `+0x50750`, `+0x53070`, `+0x530d0`, `+0x578f0`, `+0x598a0`, `+0x59910`, `+0x59980`, `+0x5de90`, `+0x64fd0`, `+0x68440`, `+0x684e0`, `+0x68560`, `+0x6fab0`, `+0x72c20`, `+0x73630`, `+0x73760`, `+0x796f0`, `+0x7cc60`, `+0x7cfc0`, `+0x7d200`, `+0x7d3c0`, `+0x7d610`, `+0x7d850`, `+0x7dfb0`, `+0x805a0`, `+0x82660`, `+0x827c0`, `+0x82820`, `+0x844f0`, `+0x87fe0`, `+0x88230`, `+0x88440`, `+0x88550`, `+0x886f0`, `+0x88a70`, `+0x88c20`, `+0x88dd0`, `+0x8ad30`, `+0x90f60`, `+0x91070`, `+0x96690`, `+0x96aa0`, `+0x98b60`, `+0x98dc0`, `+0x9a920`, `+0x9cd07`, `+0x9f7b0`, `+0x9f830`, `+0x9f950`, `+0x9fd70`, `+0x9fe50`, `+0xa0250`, `+0xa1b10`, `+0xa1cf0`, `+0xa2950`, `+0xa2c90`, `+0xa6f60`, `+0xb1420`, `+0xb2500`, `+0xb30f0`, `+0xb73e0`, `+0xb8f00`, `+0xbb470`, `+0xbb5b0`, `+0xc4b00`, `+0xc6940`, `+0xc6aa0`, `+0xc6d00`, `+0xc8710`, `+0xc8ce0`, `+0xc9030` | PD2's own client sound engine: sounds.txt record grows 0x8e -> 0x92 with a volume-group field read by PD2's play, update, init and close functions; per-sound 50 ms replay throttle | deviation | PD2 tables soundenviron and sounds: D2R's are kept | - |

### Level ambient light

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 4: D2Client call `+0x138d6` (to `0xc5a4` D2Common#10731) -> PD2 `0x102eeb30`<br>D2Client call `+0x52f44`, `+0xa9cfe`, `+0xa9d68` (to `0xa9a20`) -> PD2 `0x102eea60` | `+0x138c0`, `+0x52f10`, `+0xa9c90` | For levels 109-137 PD2 replaces the level light value (D2Common #10731) and the ambient light colour (D2Client 0xa9a20) with a per-level byte (+0x88 of PD2's level record) or 0x80 | missing | [#1846](https://github.com/synpoox/pd2-resurrected/issues/1846); unclear (triage): the byte is levels.txt Intensity; whether D2R's HD renderer uses it is unknown | - |

### Object class limit

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 8: D2Client `+0x224fa`..`+0x224fb`: `734a` -> `7343`<br>D2Client `+0x2257a`..`+0x2257b`: `7328` -> `731d`<br>D2Client `+0x22bb5`..`+0x22bbb`: `3d3d020000721f` -> `9090909090eb43`<br>D2Client `+0x247fe`..`+0x2480e`: `83f83b740c83f83c74076860..` -> `909090909090909090909090..` | `+0x224f0`, `+0x22570`, `+0x22b20`, `+0x247a0` | Client checks that exit past object class 572 are skipped, and the class 59/60 check in the object-mode packet is NOPed, so PD2's objects past 572 work | deviation | PD2's blank <reserved> objects rows 573-583: D2R's rows stand there | - |
| 6: D2Game `+0x2e8d1`: `3d` -> `e8`<br>D2Game call `+0x2e8d1(3d)` (to `0x2eb13`) -> PD2 `0x103a2660`<br>D2Game `+0x2e8d6`: `7d` -> `75`<br>D2Game `+0x2f3a0`..`+0x2f3a4`: `6681ff3d02` -> `9090909090`<br>D2Game `+0x2f3af`..`+0x2f3b0`: `7207` -> `eb07` | `+0x2e8b0`, `+0x2f300` | cmp 0x23d raised for objects 573-583 (103a2660) | deviation | PD2's blank <reserved> objects rows 573-583: D2R's rows stand there | - |
| 7: D2Common `+0xc59c`: `3d` -> `e8`<br>D2Common call `+0xc59c(3d)` (to `0xc7de`) -> PD2 `0x103a2660`<br>D2Common `+0xc5a1`..`+0xc5a2`: `0f8d` -> `0f85`<br>D2Common `+0x19fea`: `3d` -> `e8`<br>D2Common call `+0x19fea(3d)` (to `0x1a22c`) -> PD2 `0x103a2660`<br>D2Common `+0x19fef`: `7d` -> `75` | `+0x19fa0`, `+0xc060` | D2Common Preset.cpp +0xc59c and +0x19fea: the object class test cmp 0x23d (573) becomes PD2's range check 573-583 (0x103a2660) | deviation | PD2's blank <reserved> objects rows 573-583: D2R's rows stand there | - |

### Unlimited TP and ID books

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Client call `+0x28c70`, `+0x3e93e` (to `0xce9e` D2Common#10353) -> PD2 `0x102fbc20` | `+0x28bc0`, `+0x3e7f0` | Client quantity read returns 99 for items 513/514 (rid, rtp) | ported | plugin/core-rules/almanac.cpp; rtp: plugin/core-rules/item_rules.cpp | - |
| 3: D2Game call `+0xd43ed`, `+0xd3206`, `+0xd2be5` (to `0xd1aa0`) -> PD2 `0x10382b80` | `+0xd2be0`, `+0xd31d0`, `+0xd43e0` | the item skill of a book is read through 0x10382b80, which returns rid/rtp's skill | ported | plugin/core-rules/almanac.cpp (IR5) | - |

### Phasing

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Client call `+0x2b29f` (to `0xcf16` D2Common#11093) -> PD2 `0x103753e0` | `+0x2b1e0` | Client state hook re-runs PD2's phasing (0x10380c50) when state 13 or 244 turns on or off | deviation | Phasing: path calls and state refresh | - |
| 1: D2Client call `+0x55d9d` (to `0x54e10`) -> PD2 `0x102ee7b0` | `+0x55b20` | Tooltip prints StrPhasingStatDesc for Phasing SelfAura level 1 | deviation | Phasing tooltip line | - |
| 1: D2Game `+0xfbba4`..`+0xfbba7`: ptr PD2 `0x10345ee0` | - | state callback (+0xfbba4) refreshes Phasing (0x10345ee0) | ported | plugin/core-rules/item_rules.cpp (IR7) | - |

### Desecration panel

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Client call `+0x9fb28` (to `0x9f460` useitem.cpp) -> PD2 `0x102f1af0`<br>D2Client `+0xdeccc`..`+0xdeccf`: ptr PD2 `0x102c0ff0` | `+0x9fb00` | Using item 621 on the cursor opens PD2's desecrate panel; a client packet handler is replaced to drive it | deviation | Desecration: made at the Sacrifice Altar's plugin panel, with the cube's art | - |

### Stat and skill point bulk assign

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Client call `+0x79675` (to `0x14a10`) -> PD2 `0x10398450`<br>D2Client call `+0xbdf43` (to `0x143e0`) -> PD2 `0x10398370` | `+0x78fc0`, `+0xbdca0` | Shift or ctrl (or a controller button) on the stat or skill tree button spends 5 or 20 points at once instead of 1 | not needed | close enough ([#1845](https://github.com/synpoox/pd2-resurrected/issues/1845) triage): D2R already has bulk stat assignment; only the 5/20 steps differ | D2R's own bulk assign |

### Prime evil damage to mercenaries and pets

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0xdc17f` (to `0xdac10`) -> PD2 `0x10300970` | `+0xdc0b0` | the damage percent between two units (+0xdac10) replaced by PD2's: a prime evil deals 100% to hirelings (1.13c: 200%) and 300% to other pets (1.13c: 400%). The same function's 17 and 25 percent between players go with PvP | ported | difficultylevels `PrimeEvilDamagePercentVSMercenary` 100, `PrimeEvilDamagePercentVSPet` 300 ([#3607](https://github.com/Project-Resurrected/pd2-resurrected/issues/3607)); between players: cut on roadmap (PvP) | difficultylevels data |

### PvP

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 26: D2Client call `+0x1948c` (to `0x51ae0`) -> PD2 `0x102ef530`<br>D2Client call `+0x1bc33`, `+0x1bcb3`, `+0x1bd9a`, `+0x1bdc6`, `+0x1be19` (to `0x1b7f0` Player.cpp) -> PD2 `0x102ef5c0`<br>D2Client call `+0x51cb9` (to `0x51650` Select.cpp) -> PD2 `0x102ef4f0`<br>D2Client call `+0x51cf3` (to `0x51390`) -> PD2 `0x102ef8c0`<br>D2Client call `+0x51dfb`, `+0x51e4c`, `+0x51ee5`, `+0x52164` (to `0x51860`) -> PD2 `0x102f3ac0`<br>D2Client call `+0x61a3c` (to `0x61490` automap.cpp) -> PD2 `0x102ee230`<br>D2Client `+0x659cd`: `8b` -> `e8`<br>D2Client call `+0x659cd(8b)` (to `0xbcbfd9e7`) -> PD2 `0x102ee270`<br>D2Client `+0x659d2`..`+0x659d9`: `6ff682eb01000004` -> `90909090909085c0`<br>D2Client call `+0x76b7a`, `+0x762db`, `+0x77773` (to `0xc208` D2Common#10057) -> PD2 `0x102faea0`<br>D2Client `+0xc1b1f`: `a1` -> `e8`<br>D2Client call `+0xc1b1f(a1)` (to `0x6fc8d4a4`) -> PD2 `0x102ee270`<br>D2Client `+0xc1b24`..`+0xc1b2a`: `f680eb01000004` -> `909090909085c0` | `+0x19350`, `+0x1bbc0`, `+0x1bc40`, `+0x1bcc0`, `+0x1bde0`, `+0x51ae0`, `+0x51d10`, `+0x51e30`, `+0x51e80`, `+0x619e0`, `+0x65760`, `+0x761c0`, `+0x76b20`, `+0xc1a80` | Client hover, select, automap and party checks gated on PD2's PvP arena tests (0x1037c7b0, 0x1037c740, 0x1037c820) and a client flag at +0x1eb | not needed | cut on roadmap: PvP | - |
| 5: D2Game call `+0xbfbcc`, `+0xbe85e`, `+0xbdddf` (to `0xbcaa0`) -> PD2 `0x10385130`<br>D2Game call `+0xbf89f`, `+0xbf7be` (to `0xbf2e0`) -> PD2 `0x103844b0` | `+0xbdd80`, `+0xbe640`, `+0xbf990` | vendors keep PvP potions and PvP charms (pvpp, cm1p-cm3p) in stock (0x10385130); PvP arenas hand out PvP potions (0x103844b0) | not needed | cut on roadmap: PvP | - |
| 3: D2Game call `+0xa4a49`, `+0xb0729`, `+0xb11a9` (to `0xa478` D2Common#10331) -> PD2 `0x102fafd0` | `+0xa4a10`, `+0xb0720`, `+0xb11a0` | +0xa4a49, +0xb0729, +0xb11a9: D2Common #10331 refused in the PvP arenas (0x102fafd0) | not needed | cut on roadmap: PvP | - |
| 1: D2Game call `+0xe1072` (to `0xa66a` D2Common#11003) -> PD2 `0x102fcae0` | `+0xe0f40` | +0xe1072: a missile of class 0x62 or 0xc0 gets +0x44 = 2 in the PvP arenas (0x102fcae0) | not needed | cut on roadmap: PvP | - |
| 8: D2Game, 8 byte writes at `+0xfb5a4`, `+0xfb5ac`, `+0xfb5b4`, `+0xfb5bc`, `+0xfb5c4`, `+0xfb5cc`, `+0xfb5e4`, `+0xfb5ec` | - | arena.cpp's handler table (+0xfb5a4-+0xfb5ec): every handler gated by PD2's arena check | not needed | cut on roadmap: PvP | - |

### Controller

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Client call `+0xc3d5f` (to `0x58fb0` showitems.cpp) -> PD2 `0x102ee090`<br>D2Client call `+0xc3daf` (to `0x52d90`) -> PD2 `0x102ee0b0` | `+0xc39e0` | Controller-mode overlays drawn after the item and UI passes (controller flag 0x104ac34e) | deviation | Controller: PD2's own screens and binds | - |

### Cast spam guard

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Client call `+0x6264d` (to `0x61d00`) -> PD2 `0x102925a0` | `+0x62580` | Client stamps GetTickCount+250 at player data +0x16c and sends message 0x5b when a 250 ms window passes 200 casts | not needed | client-only anti-spam; see docs/research/skills/w34-gate-b.md | - |

### Weapon mastery read

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 5: D2Client call `+0x2c347`, `+0x2c56d`, `+0x30a0f`, `+0x3136e`, `+0x8ecb2` (to `0xc922` D2Common#10804) -> PD2 `0x103066c0` | `+0x2c2d0`, `+0x2c4f0`, `+0x308c0`, `+0x31220`, `+0x8ea20` | Client copy of the D2Common #10804 mastery read (crit and others) for the character screen | not needed | client display mirror of the server rule (IR3) | - |

### Client mirror of a server rule

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 4: D2Client call `+0x735a9`, `+0xa5a10(e9)`, `+0xa5a25(e9)`, `+0xaf6ba` (to `0xc502` D2Common#10704) -> PD2 `0x102fb2c0` | `+0x73560`, `+0xa59e0`, `+0xaf640` | Client copy of D2Common #10704 wrapper that caps a path field at 2 while state 96 is on | not needed | client mirror of the D2Game call (same PD2 function 0x102fb2b0) | - |
| 7: D2Client call `+0x47ddb`, `+0x8f391` (to `0xc99a` D2Common#10071) -> PD2 `0x102e85b0`<br>D2Client call `+0x55beb`, `+0x55c06`, `+0x55c5c` (to `0xcca0` D2Common#10308) -> PD2 `0x102fa8f0`<br>D2Client call `+0x9ad0f`, `+0x8e994` (to `0xc898` D2Common#10244) -> PD2 `0x1036e620` | `+0x47d60`, `+0x55b20`, `+0x8e8e0`, `+0x8f260`, `+0x9a920` | Client copies of the D2Common #10071 inventory walk, #10308 stat-list copy and #10244 item-use check (item ids 0x10f, 0x152, 0x167, 0x230/0x231) | not needed | client mirror of the matching D2Game calls | - |

### Missile pierce (client)

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Client call `+0xb363c` (to `0xb0a60`) -> PD2 `0x103750d0` | `+0xb30f0` | Client missile hit test reads stats 156 and 166 against player targets | not needed | client prediction; the server decides the hit | - |

### Classic struct growth

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 9: D2Client `+0x24da`..`+0x24db`: `f41d` -> `0a2a`<br>D2Client call `+0x1930b` (to `0xcfca` D2Common#10356) -> PD2 `0x102fa440`<br>D2Client `+0x452e6`: `66` -> `e8`<br>D2Client call `+0x452e6(66)` (to `0x1efe176`) -> PD2 `0x102f3e30`<br>D2Client `+0x452eb`..`+0x45303`: `0000c1e00a050005000081e1..` -> `909090909090909090909090..`<br>D2Client call `+0x834c7`, `+0x83697`, `+0xa7489` (to `0xc61c` D2Common#10874) -> PD2 `0x102fa5c0` | `+0x191e0`, `+0x24b0`, `+0x833f0`, `+0x835c0`, `+0xa7400` | Client game, player-data and item-data allocations grow (0x1df4 -> 0x2a0a, 0x7d4, 0xa0) and a bit field at +0x1eb is rewritten for PD2's extra fields | not needed | 1.13c struct layout; D2R has its own structs | - |

### PD2 client packets

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Client call `+0x144a1` (to `0xd252` D2Net#10024) -> PD2 `0x10321b30`<br>D2Client `+0x1aa4e`: `0c` -> `2e` | `+0x143e0`, `+0x1a060` | A D2Net send wrapper and a client command id (0x0c -> 0x2e) for PD2's own messages | not needed | PD2 client-server protocol; plugins use their own | - |

### Item inventory art

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 15: D2Client call `+0x169ec`, `+0x16b77`, `+0x290da`, `+0x9525f`, `+0x9533c`, `+0x954e3`, `+0x955b7`, `+0x95709`, `+0x95849`, `+0x95a54`, `+0x95b73`, `+0x9fc18` (to `0x6b5a0` Gfx.cpp) -> PD2 `0x102f1fc0`<br>D2Client call `+0x6b66d`, `+0x6cfbb`, `+0x6dfc1` (to `0xcc04` D2Common#10893) -> PD2 `0x102fb080` | `+0x16910`, `+0x16a90`, `+0x28dc0`, `+0x6b5a0`, `+0x6cc00`, `+0x6dee0`, `+0x95140`, `+0x952a0`, `+0x953b0`, `+0x958a0`, `+0x9fb00` | Client picks item graphics (gold pile size by amount, a per-item cel byte at +0x141) | not needed | client render; D2R draws its own HD item art | - |

### Client file loading

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 11: D2Client call `+0x4301e`, `+0x44ec7`, `+0x718d5(e9)`, `+0x71c22`, `+0x71d67`, `+0x71ea7`, `+0x89e33`, `+0xa7f7b`, `+0xc1523` (to `0xd39c` D2Win#10065) -> PD2 `0x102fb260`<br>D2Client call `+0xbf0e1` (to `0xc1f0` D2Common#10331) -> PD2 `0x102ec440`<br>D2Client call `+0xc3bba` (to `0x50e70`) -> PD2 `0x102ec450` | `+0x44b50`, `+0xa7e20`, `+0xbf0d0`, `+0xc14f0`, `+0xc39e0` | Wrappers around D2Win #10065 and the archive loader for PD2's files | not needed | client loader; D2R loads its own CASC data | - |

### Chat commands

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Client call `+0x439a8` (to `0xace20`) -> PD2 `0x102f11a0` | `+0x43920` | A ? chat line opens PD2's help instead of being sent | not needed | cut on roadmap: chat stat commands | - |

### OS version spoof

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 3: D2Client `+0x44f6f`: `ff` -> `e8`<br>D2Client call `+0x44f6f(ff)` (to `0xb7f41389`) -> PD2 `0x1036d5e0`<br>D2Client `+0x44f74`: `6f` -> `90` | - | GetVersionExA reports Windows XP (5.1.2600) | not needed | 1.13c compatibility shim | - |

### Client UI text

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 8: D2Client call `+0x591e0`, `+0xc0eaa` (to `0xbfec0` ui.cpp) -> PD2 `0x102af9d0`<br>D2Client call `+0x70b75` (to `0x147a0`) -> PD2 `0x102f1210`<br>D2Client call `+0x842e5`, `+0x8490d`, `+0x8508f` (to `0x82660`) -> PD2 `0x10385060`<br>D2Client call `+0x9a6ce` (to `0x8cfb0`) -> PD2 `0x102ed8b0`<br>D2Client call `+0xc1085` (to `0xbe240`) -> PD2 `0x1036e020` | `+0x58fb0`, `+0x707f0`, `+0x84080`, `+0x84750`, `+0x84f00`, `+0x99440`, `+0xc0d30` | Item name, hover and inventory panel text replaced by PD2's own builders (quality colours, cursor item panel, message buffers) | not needed | client render; D2R draws its own HD UI | - |
| 4: D2Client call `+0x49adc`, `+0x49b51` (to `0xce26` D2Common#10091) -> PD2 `0x102fbeb0`<br>D2Client call `+0x54b3a`, `+0x54e64` (to `0x546e0`) -> PD2 `0x102ee8d0` | `+0x49440`, `+0x54ac0`, `+0x54e10` | Client string and stat value helpers (D2Common #10091 switch, stats 488 and 489 shown as 100 minus value or scaled by stat 184) | not needed | client render; D2R prints stats from its own descfuncs | - |

### Client internals (not decoded)

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 30: D2Client `+0x14d6e`: `fa` -> `19`<br>D2Client `+0x18d51`..`+0x18d52`: `7e27` -> `9090`<br>D2Client call `+0x18d6e` (to `0xcfe2` D2Common#10029) -> PD2 `0x1036f940`<br>D2Client `+0x30393`: `8b` -> `e8`<br>D2Client call `+0x30393(8b)` (to `0x8b2f27ec`) -> PD2 `0x103a1d20`<br>D2Client `+0x30398`..`+0x303a1`: `f08bc5e83029fdff03f0` -> `90909090909090909090`<br>D2Client `+0x325af`: `01` -> `00`<br>D2Client `+0x3313b`: `8b` -> `e8`<br>D2Client call `+0x3313b(8b)` (to `0x448e319d`) -> PD2 `0x103a1c80`<br>D2Client `+0x33140`..`+0x331e0`: `24108d0c380fafcbb81f85eb..` -> `909090909090909090909090..`<br>D2Client `+0x517ef`: `0a` -> `07`<br>D2Client `+0x5bebd`..`+0x5bebe`: `85ed` -> `4590`<br>D2Client `+0x6175d`..`+0x61762`: `8a0d11c2bc6f` -> `b16290909090`<br>D2Client `+0x74444`..`+0x74449`: `57e8a6bd0000` -> `909090909090`<br>D2Client `+0x776ce`..`+0x776d3`: `0f84a6010000` -> `909090909090`<br>D2Client `+0x7b471`: `85` -> `33`<br>D2Client `+0x8c7c9`..`+0x8c7ca`: `7407` -> `9090`<br>D2Client `+0xa2aa5`: `85` -> `e8`<br>D2Client call `+0xa2aa5(85)` (to `0x8d55a96a`) -> PD2 `0x103a1ce0`<br>D2Client `+0xa2aaa`..`+0xa2af3`: `9df6000000900fbf138b0c95..` -> `909090909090909090909090..`<br>D2Client `+0xbdef5`..`+0xbdef6`: `ff15` -> `90e8`<br>D2Client call `+0xbdef6(15)` (to `0x6fc3cfff`) -> PD2 `0x102cc6a0`<br>D2Client `+0xc6c91`: `74` -> `eb`<br>D2Client `+0xe25f8`: `6b` -> `24`<br>D2Client `+0xe2640`: `24` -> `6b` | `+0x30340`, `+0x316c0`, `+0x32f30`, `+0x51650`, `+0x61490`, `+0x74350`, `+0x7b470`, `+0x8c760`, `+0xa2950`, `+0xbdca0`, `+0xc6aa0` | Small client code and data patches: a 250 -> 25 delay, select radius 10 -> 7, an automap colour fixed to 0x62, NOPed draw and inventory checks, replaced UI maths, a file-name byte pair | not needed | client render and input; D2R's client replaces it (not decoded further) | - |

### Replenish charges

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 7: D2Game call `+0xeb80`, `+0x108a6`, `+0x11859`, `+0x12f87`, `+0x13136`, `+0xd4c8b`, `+0xd684b` (to `0xea70`) -> PD2 `0x10345140` | `+0x107e0`, `+0x11490`, `+0x12ee0`, `+0xd4a70`, `+0xd6760`, `+0xeae0` | PD2's replenish rule (10345140) replaces vanilla's item charge replenish | ported | plugin/core-rules/item_rules.cpp (replenish) | - |

### Unit free guard

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 65: D2Game call `+0xeb96`, `+0xee85(e9)`, `+0xf24b(e9)`, `+0xfc0e`, `+0x115ed`, `+0x1319e`, `+0x20492`, `+0x204a1`, `+0x20995`, `+0x20a8c`, `+0x2cd26(e9)`, `+0x332b4`, `+0x35b4d(e9)`, `+0x36598`, `+0x37a3c`, `+0x3878d`, `+0x387c2`, `+0x38884`, `+0x3e4fe`, `+0x3e56d(e9)`, `+0x440c1`, `+0x490c4`, `+0x4bae5`, `+0x4c009`, `+0x4c110`, `+0x5199b`, `+0x548f6`, `+0x5496a`, `+0x6ccd6`, `+0x6d530`, `+0x6d55f`, `+0x6fee4`, `+0x71c92`, `+0x72b8a`, `+0x72dd7`, `+0x799de`, `+0x8f4a6`, `+0x90212`, `+0x902d1`, `+0x974d8`, `+0x9b50f`, `+0xa242a`, `+0xa2f51`, `+0xa74c6`, `+0xa7abf`, `+0xafd8d`, `+0xb0664`, `+0xb5dd4`, `+0xbd9a0`, `+0xbf016`, `+0xbf050`, `+0xc0d4c`, `+0xc9070`, `+0xd2cd5`, `+0xd2d7b`, `+0xd2e8b`, `+0xd40aa`, `+0xd6dcd`, `+0xe1271`, `+0xe1297`, `+0xe1370`, `+0xe222a`, `+0xed86f`, `+0xedad5`, `+0xedd46` (to `0xe20a0` SUnit.cpp) -> PD2 `0x10375390` | `+0x11490`, `+0x13180`, `+0x203d0`, `+0x20760`, `+0x209b0`, `+0x2cd10`, `+0x33290`, `+0x36470`, `+0x379e0`, `+0x386f0`, `+0x38860`, `+0x3e3f0`, `+0x43fa0`, `+0x48fc0`, `+0x4b7f0`, `+0x518b0`, `+0x54810`, `+0x6cc00`, `+0x6d0f0`, `+0x6fec0`, `+0x71b00`, `+0x72220`, `+0x79910`, `+0x8f470`, `+0x90170`, `+0x90260`, `+0x97420`, `+0x9b3b0`, `+0xa22e0`, `+0xa2ee0`, `+0xa7410`, `+0xa7a10`, `+0xafce0`, `+0xb0640`, `+0xbd920`, `+0xbee30`, `+0xc0b90`, `+0xc8fd0`, `+0xd2c70`, `+0xd2cf0`, `+0xd2d90`, `+0xd3cb0`, `+0xd6c80`, `+0xe1110`, `+0xe12d0`, `+0xe21f0`, `+0xeae0`, `+0xed710`, `+0xed960`, `+0xedb50`, `+0xee70`, `+0xfb70` | null and unit-type checks, then vanilla's unit free (10375390) | not needed | crash guard; D2R frees its own units | - |

### Random sockets on drop

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 4: D2Game `+0xebf7`..`+0xebfc`: `0f8485000000` -> `909090909090`<br>D2Game `+0xecb5`..`+0xecba`: `0f85fd000000` -> `909090909090`<br>D2Game call `+0x106af`, `+0x10ca8` (to `0xec90`) -> PD2 `0x10374c50` | `+0x10600`, `+0x10a20`, `+0xebb0`, `+0xec90` | two rolls at item creation. +0xebf7, in the ethereal roll (+0xebb0): the jump that leaves set items out is NOPed, so they can be ethereal. +0xecb5 and the two calls: the socket roll (+0xec90) runs only for non-stackable items or throwing weapons and quivers (types 42 43 44 87 5 6) (10374c50) | ported | ethereal set items: `companions/config/ruffneckk-ethereal-item-rules.toml` (`allow_set_items`); sockets: `plugin/core-rules/socket_rules.cpp` ([#1828](https://github.com/synpoox/pd2-resurrected/issues/1828)) | ethereal roll: the set test at `0x443312` in `0x442d60`; socket roll `0x441fc0` |

### Rarity-0 uniques

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game `+0xf5ce`: `7d` -> `eb` | `+0xf370` | +0xf5ce jge to jmp: a unique row with blank or 0 rarity weighs 0 (vanilla and D2R weigh it 1) | deviation | data: Embersworn is unspawnable ([#1852](https://github.com/synpoox/pd2-resurrected/issues/1852)) | D2R 0x443910 sets weight 1 for rarity < 1 |

### Item and save serialisation buffers

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 94: D2Game, 94 byte writes at `+0xf781`, `+0xf7f5`, `+0xf80a`, `+0xf811`, `+0xf818`, `+0xf820`, `+0xf831`, `+0xf88d`, `+0xf8da`, `+0xf8e9`, `+0xf8f1`, `+0xf953`, `+0xf95a`, `+0xf962`, `+0xf973`, `+0xf9cc`, `+0xfa1b`, `+0xfa29`, `+0xfa31`, `+0xfa93`, `+0xfa9a`, `+0xfaa2`, `+0xfab3`, `+0xfb0c`, `+0xfb5b`, `+0xfb69`, `+0x537d1`, `+0x537de`, `+0x537fc`, `+0x5383f`, `+0x53887`, `+0x538ab`, `+0x538d1`, `+0x538ed`, `+0x538ff`, `+0x5391d`, `+0x5396c`, `+0x539c1`, `+0x53a34`, `+0x53a7d`, `+0x53ab9`, `+0x53afc`, `+0x53b38`, `+0x53e51`, `+0x53e7a`, `+0x53e82`, `+0x53e8e`, `+0x53e9a`, `+0x53f00`, `+0x53f11`, `+0x53f3c`, `+0x53f5b`, `+0x53f62`, `+0x53f6e`, `+0x53f73`, `+0x53f7f`, `+0x53fd7`, `+0x53ff4`, `+0x54001`, `+0x5401c`, `+0x54023`, `+0x5402f`, `+0x54051`, `+0x54245`, `+0x5424c`, `+0x54254`, `+0x5425d`, `+0x5426c`, `+0x54276`, `+0x542c4`, `+0x542cf`, `+0x542d7`, `+0x542ea`, `+0x5430b`, `+0x56251`, `+0x5625d`, `+0x56283`, `+0x562bd`, `+0x5630a`, `+0x56319`, `+0x56320`, `+0x56327`, `+0x5632f`, `+0x56337`, `+0x56354`, `+0x5635b`, `+0x56362`, `+0x5636c`, `+0x56378`, `+0x5639c`, `+0x563b1`, `+0x70fee`, `+0x71000`, `+0x7167e` | `+0x537d0`, `+0x53e50`, `+0x53f10`, `+0x54000`, `+0x56250`, `+0x70fb0`, `+0x715e0`, `+0xf780`, `+0xf8f0`, `+0xfa30` | buffer sizes 0x2000 to 0x20000 in the item and save writers | not needed | D2R serialises with its own buffers | - |

### Affix picker

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 12: D2Game call `+0x1026e`, `+0x102ba`, `+0x1030b`, `+0x1034f`, `+0x14b74`, `+0x14bc1`, `+0x14d34`, `+0x14df7`, `+0x15049`, `+0x15109`, `+0x1535f`, `+0x153de` (to `0x144d0`) -> PD2 `0x103890f0` | `+0x10240`, `+0x14b50`, `+0x14bf0`, `+0x14f20`, `+0x15240` | PD2's affix picker (103890f0) honours the affix rare column | ported | plugin/core-rules/loot_rules.cpp (affix rare) | - |

### Magic items force both affixes at high ilvl

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Game call `+0x1040c`, `+0x1047c` (to `0x144d0`) -> PD2 `0x103855d0` | `+0x103c0` | the magic affix roll (+0x103c0, calls +0x1040b and +0x1047b to 103855d0) forces a prefix and a suffix at ilvl 65+ (85+ rings amulets jewels, 90+ charms, always type 105) | ported | data: `companions/config/ruffneckk-progressive-affixes.toml` ([#1829](https://github.com/synpoox/pd2-resurrected/issues/1829)) | D2R's magic affix roll |

### Forced unique and set id

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Game call `+0x10d57` (to `0xf370`) -> PD2 `0x103856d0`<br>D2Game call `+0x141f5` (to `0x13c20`) -> PD2 `0x10385670` | `+0x10a20`, `+0x141e0` | a forced unique or set id (103856d0, 10385670) skips vanilla's row filters | not needed | D2R's forced-unique path (cube outputs) already sets the row; moderate confidence | - |

### Weapon durability

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Game `+0x12f16`: `04` -> `02`<br>D2Game `+0x12f36`: `0a` -> `05` | `+0x12ee0` | PD2's weapon durability rule | ported | plugin/core-rules/loot_rules.cpp (weapon durability) | - |

### Staff mods

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 3: D2Game call `+0x13e20` (to `0x135e0`) -> PD2 `0x1036f470`<br>D2Game call `+0x13e3b`, `+0x13e4c` (to `0x13320`) -> PD2 `0x1036f470` | `+0x13de0` | PD2's staffmods rule | ported | plugin/core-rules/loot_rules.cpp (staffmods, [#663](https://github.com/synpoox/pd2-resurrected/issues/663)) | - |

### Rare affix group check

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 5: D2Game `+0x14e36`: `66` -> `e8`<br>D2Game call `+0x14e36(66)` (to `0x1425ca74`) -> PD2 `0x1036f250`<br>D2Game `+0x14e3b`..`+0x14e46`: `0f84a50000008b405c3b435c` -> `9090909090909090909085c0` | `+0x14bf0` | same duplicate and group check plus a null guard (1036f250) | not needed | recompile of vanilla's rule | - |

### Rare affix count

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 5: D2Game `+0x152bf`..`+0x152c0`: `83f8` -> `56e8`<br>D2Game call `+0x152c0(f8)` (to `0x7508ddff`) -> PD2 `0x10384080`<br>D2Game `+0x152c5`..`+0x15301`: `1fb9c590c66af7e18b4f0403..` -> `909090909090909090909090..`<br>D2Game `+0x15303`: `54` -> `44` | `+0x15240` | PD2's rare affix count by item level (10384080) | ported | progressive affixes companion config; deviations row rare affix count at item level 45-64 | - |

### Room spawn roll

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Game call `+0x1bc85`, `+0x1dd23` (to `0x1bbc0`) -> PD2 `0x10361120` | `+0x1db40` | same 66% room spawn roll with rand() and guards (10361120) | not needed | recompile of vanilla's rule | - |

### Mercenary think

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 8: D2Game `+0x1deb3`: `76` -> `eb`<br>D2Game `+0x1ded6`: `76` -> `eb`<br>D2Game `+0x1defb`: `76` -> `eb`<br>D2Game `+0x1e000`: `7d` -> `eb`<br>D2Game `+0x1e047`: `19` -> `19`<br>D2Game call `+0x1e05d` (to `0x1c8a0`) -> PD2 `0x10360fd0`<br>D2Game `+0x1e0eb`: `77` -> `eb`<br>D2Game `+0x1e11c`: `05` -> `00` | `+0x1dd40` | PD2's hireable think rules: follow moves, step aside and wander dropped (+0x1deb3, +0x1ded6, +0x1defb, +0x1e0eb, +0x1e11c), no search-skip roll (+0x1e000), Whirlwind and A4 AmpDmg before the attack (10360fd0) | ported | plugin/core-rules/merc_ai.cpp ports +0x1e000 and 10360fd0 (and the think's aura restart and party/pet Battle Orders, [#1925](https://github.com/synpoox/pd2-resurrected/issues/1925)); plugin/core-rules/skill/pet_leash.cpp ports the five follow patches with the pre-think leash that replaces them ([#1926](https://github.com/synpoox/pd2-resurrected/issues/1926)) | 0x5beac0 |

### Outer void level rules

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 3: D2Game call `+0x1f77f` (to `0x1ef50`) -> PD2 `0x10371590`<br>D2Game call `+0x1ff58` (to `0x1f2d0`) -> PD2 `0x10371600`<br>D2Game call `+0x204f2` (to `0x1f600` SUnitInactive.cpp) -> PD2 `0x10371530` | `+0x1f600`, `+0x1fb90`, `+0x204e0` | in-level portals, step drops and the bosses' list on room release (10371590, 10371600, 10371530) | deviation | deviations row the outer void: in-level portals, step drops, the bosses' list on room release ([#532](https://github.com/synpoox/pd2-resurrected/issues/532)) | - |

### Object spawn class limit

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Game call `+0x201d2`, `+0xe13da` (to `0xe12d0`) -> PD2 `0x10371b30` | `+0x200e0`, `+0xe13b0` | spawn unit e12d0 accepts PD2's object rows past the class limit (10371b30) | deviation | PD2's blank <reserved> objects rows 573-583: D2R's rows stand there | - |

### Aura-enchanted bosses

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 3: D2Game `+0x242eb`..`+0x242ee`: ptr PD2 `0x1036e8f0`<br>D2Game call `+0x24e4d` (to `0x9f9a0` Skills.cpp) -> PD2 `0x1036f950`<br>D2Game `+0x24e52`..`+0x24e63`: `8b87b0e4d26f6aff508bce33..` -> `909090909090909090909090..` | `+0x24cd0` | bosses with umod aura pick an aura from PD2's list at level mlvl/7 clamped 1-13 (1036e8f0, 1036f950, NOP +0x24e52) | ported | `plugin/core-rules/boss_aura.cpp` ([#1830](https://github.com/synpoox/pd2-resurrected/issues/1830)) | D2R 0x495cd0 (umod 30 of 0x494a60) |

### Frenzy stacks

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Game call `+0x2966e`, `+0x296af` (to `0x28e70`) -> PD2 `0x10306790` | `+0x29600` | srvdo 9 helper (+0x28e70 to 10306790) stacks skill_frenzy (169) capped by calc4, sets stat 351 and fills aurastats per stack | ported | `plugin/core-rules/skill/frenzy.cpp` ([#1831](https://github.com/synpoox/pd2-resurrected/issues/1831)) | D2R's srvdo 9 |

### Timed state helper

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Game call `+0x29799`, `+0x3eac7` (to `0x29240`) -> PD2 `0x10373680` | - | recompile of the timed-state helper (10373680) | not needed | recompile of vanilla's rule | - |

### Client connection records

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 4: D2Game call `+0x2bb8e`, `+0x2c46b` (to `0x4a9b0` Clients.cpp) -> PD2 `0x1036c480`<br>D2Game call `+0x4b830` (to `0x4ae90`) -> PD2 `0x103a0810`<br>D2Game call `+0x4bc16` (to `0xa2ec` Fog#10046) -> PD2 `0x1039ee80` | `+0x2bb10`, `+0x2c2d0`, `+0x4b7f0` | client and player connection handling (1036c480, 103a0810, 1039ee80) | not needed | multiplayer server; D2R runs its own | - |

### Character save format

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 14: D2Game call `+0x2c8aa`, `+0x2c93a`, `+0x2c9b6`, `+0x2d74c`, `+0x2d8d9`, `+0x2de9e`, `+0x54411`, `+0x7980f` (to `0x54320`) -> PD2 `0x1036e9c0`<br>D2Game call `+0x53f93`, `+0x53ea6`, `+0x5403e` (to `0xec7f0`) -> PD2 `0x1039c900`<br>D2Game call `+0x56388`, `+0x5618b` (to `0xedb50`) -> PD2 `0x1039d130`<br>D2Game call `+0x5622d` (to `0x49630` Clients.cpp) -> PD2 `0x1039f510` | `+0x2c830`, `+0x2c910`, `+0x2d670`, `+0x2d820`, `+0x2de30`, `+0x53e50`, `+0x53f10`, `+0x54000`, `+0x54400`, `+0x56140`, `+0x561a0`, `+0x56250`, `+0x79730` | save wrappers for PD2's stash pages and save sections (1036e9c0, 1039c900, 1039d130, 1039f510) | not needed | D2R saves its own stash; the set-home section belongs to [#1144](https://github.com/synpoox/pd2-resurrected/issues/1144) | - |

### Room activation

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0x2ccb8` (to `0x47a20`) -> PD2 `0x1036ff60` | `+0x2cbe0` | PD2's map events on room activation (1036ff60) | ported | plugin/core-events/map_events.cpp and rathma.cpp, with deviation rows | - |

### Game and task lifecycle

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 20: D2Game call `+0x2d07b`, `+0x2d117`, `+0x2d2d6`, `+0x2d35d`, `+0x2d902`, `+0x2ddad`, `+0x2e3dd`, `+0x52796` (to `0x4b7f0` Clients.cpp) -> PD2 `0x103a21b0`<br>D2Game call `+0x2d28a`, `+0x2d656`, `+0x2d760`, `+0x2d802`, `+0x2def1`, `+0xd14fe` (to `0x2d090`) -> PD2 `0x103a2170`<br>D2Game call `+0x2d92b`, `+0x2dfda`, `+0x52815` (to `0x2ce20`) -> PD2 `0x103a21f0`<br>D2Game call `+0x2db2d` (to `0x2c120`) -> PD2 `0x102ffa70`<br>D2Game call `+0x2e2db`, `+0x52712` (to `0x2e050` Game.cpp) -> PD2 `0x103003c0` | `+0x2cfd0`, `+0x2d090`, `+0x2d140`, `+0x2d2f0`, `+0x2d500`, `+0x2d670`, `+0x2d7e0`, `+0x2d820`, `+0x2d9b0`, `+0x2dc70`, `+0x2dec0`, `+0x2df10`, `+0x2e1e0`, `+0x2e360`, `+0x526f0` | game create, close and task records | not needed | multiplayer server; D2R runs its own | - |

### Set-home start level

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0x2e43e` (to `0x4b500`) -> PD2 `0x10371da0` | `+0x2e360` | start level (+0x2e43e to 10371da0) uses the player's set home | built | [#1144](https://github.com/synpoox/pd2-resurrected/issues/1144) (W38b .set-home) | - |

### New character starting items

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Game `+0x380b4`: `02` -> `01`<br>D2Game `+0x380d4`: `85` -> `33` | `+0x38090` | the starting item creator (+0x38090) passes 1 for 2 and always adds the item skill stat 107 | missing | [#1832](https://github.com/synpoox/pd2-resurrected/issues/1832); low confidence; effect needs decoding | D2R's starting items |

### Gold loss on death in PvP

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0x383a8` (to `0x38180`) -> PD2 `0x103732e0` | `+0x383a0` | gold loss on death skipped in PvP (10373270) | not needed | PvP cut on the roadmap | - |

### Skill on equip

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game `+0x38660`..`+0x38663`: ptr PD2 `0x1036f6b0` | `+0x38620` | item_skillonequip | ported | plugin/core-rules/item_rules.cpp (item_skillonequip) | - |

### Player data size

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0x3866d` (to `0xb29a` D2Common#10356) -> PD2 `0x102fa440` | `+0x38620` | PD2's bigger player data record (0x7d4) | not needed | D2R has its own player data | - |

### Crit rework

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Game call `+0x3a72f` (to `0xa42a` D2Common#10973) -> PD2 `0x103045b0`<br>D2Game `+0x3a734`..`+0x3a743`: `85c0740c8b5508d1e2804d05..` -> `909090909090909090909090..` | `+0x3a4e0` | crit rule (103045b0) and NOP +0x3a734 | ported | plugin/core-rules/item_rules.cpp (crit rework) | - |

### Curses

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 7: D2Game call `+0x5034c`, `+0x50c47`, `+0x51e44`, `+0x42819`, `+0x44166`, `+0x3acf8`, `+0x9a22c` (to `0xa00b0`) -> PD2 `0x1036d840` | `+0x3abd0`, `+0x42730`, `+0x43fa0`, `+0x50250`, `+0x50b70`, `+0x9a1a0` | PD2's curse rules (1036d840) | ported | `plugin/core-rules/item/curses.cpp`, with deviation rows; Attract's and Confuse's own calls: `item/list_curses.cpp` (#3974) | - |

### Parry and block roll

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 4: D2Game call `+0x3af04`, `+0xde660` (to `0xdb790`) -> PD2 `0x10303470`<br>D2Game call `+0x3aff6`, `+0xde558` (to `0x3ae10`) -> PD2 `0x10301ff0` | `+0x3ae10`, `+0x3aff0`, `+0xde380`, `+0xde5a0` | Holy Sword parry in the block roll (10303470, 10301ff0) | ported | plugin/core-rules/skill_functions.cpp (Holy Sword parry, deviation row) | - |

### Telekinesis item types

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Game call `+0x43386` (to `0xa430` D2Common#10744) -> PD2 `0x102fb350`<br>D2Game `+0x4338f`..`+0x433ca`: `6a0455e89970fcff85c07547..` -> `909090909090909090909090..` | `+0x431c0` | Telekinesis (+0x431c0, 102fb350) no longer picks up arrows and bolts (type 56 removed) | ported | `plugin/core-rules/item/patches.cpp` ([#1833](https://github.com/synpoox/pd2-resurrected/issues/1833)) | D2R's Telekinesis item check |

### Skill start rules

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 10: D2Game call `+0x4b7cb`, `+0xa1db9`, `+0xa1f0a`, `+0xa2012`, `+0xa209b`, `+0xa3840`, `+0xadbe4`, `+0xf16b4` (to `0xa19a0` Skills.cpp) -> PD2 `0x1036fa60`<br>D2Game call `+0x4fa53`, `+0xd94f8` (to `0x370e0`) -> PD2 `0x1036eb60` | `+0x4b500`, `+0x4f970`, `+0xa1d10`, `+0xa2060`, `+0xa37d0`, `+0xadb30`, `+0xd9470`, `+0xf14f0` | skill start (+0xa19a0 to 1036fa60, 8 sites) gates per player, schedules event 0xe at frame+5 for listed skills, sends packet 0x83 for skills 249 250 593 (PD2 raw rows: Armageddon, Hurricane, Armageddon SelfAura, ours 662); event lookup (1036eb60) re-registers skill_cooldown events | missing | [#1834](https://github.com/synpoox/pd2-resurrected/issues/1834): the gate is D2R's own per-skill cooldown (see [Skill cooldowns](records-outside-range-1.md#skill-cooldowns)); left: packet 0x83, the client's state timer for these three skills, and the frame+5 event, whose purpose is unknown: event 0xe is queued in `0x1036f9f0` also for monsters, gated on skill row bytes `+0x10`/`+0x13` and room/level checks, not item driven | D2R's skill start |

### Summon first think delay and revive path

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 3: D2Game `+0x4d879`: `14` -> `08`<br>D2Game `+0x50ad1`: `0f` -> `08`<br>D2Game call `+0x51529` (to `0xa5da` D2Common#10704) -> PD2 `0x102fb2c0` | `+0x4d710`, `+0x509e0`, `+0x51340` | Valkyrie first think 20 to 8 frames (+0x4d879), Revive pet 15 to 8 (+0x50ad1), revive state 96 and path +0x44 capped at 2 (102fb2c0) | ported | `plugin/core-rules/skill/summon_think.cpp` ([#1835](https://github.com/synpoox/pd2-resurrected/issues/1835)) | D2R's srvdo 16 and 58 |

### Fend, Zeal and Fury splash radius

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0x4dc46` (to `0xded30`) -> PD2 `0x10303a60` | - | Fend, Zeal and Fury (srvdo 13) hits add 20 inc_splash_radius (PD2 raw stat 478; merged 531) to the attacker's temp_skill_buff (PD2 raw state 224; merged 270) stat list, when it has one, then run the melee hit (`0x10303a50` in PD2.gpr). PD2's srvst 37 (`0x103b6310`) keeps or makes that permanent list from aurastate and sets aurastatcalc1 (1) each start (1.13c `+0x448e0`, D2Common #10261 is a set), so 3 hits run with 21, 41, 61; srvst 78 also sets it, a splash does not reset it | ported | [#1936](https://github.com/synpoox/pd2-resurrected/issues/1936): `SrvStMeleeSplash` and `SrvDoMeleeSplash` wrap D2R's srvst 37 and srvdo 13 slots ([deviations](../../deviations.md): the list's 10-minute life). [#1836](https://github.com/synpoox/pd2-resurrected/issues/1836) misnamed the ids from the merged tables | D2R srvst 37 0x5582a0, srvdo 13 0x5568e0 |

### Life drain cap

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Game call `+0xdb5b7`, `+0x4e8ac` (to `0xa472` D2Common#10887) -> PD2 `0x102fbc60` | `+0xdb570` | PD2's life-drain cap | ported | plugin/core-rules/item_rules.cpp (life-drain cap) | - |

### Resist reduction

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 3: D2Game call `+0x502bf`, `+0x503a0`, `+0x9a2a0` (to `0x4e230`) -> PD2 `0x1036df80` | `+0x50250`, `+0x9a1a0` | PD2's resist reduction | ported | `plugin/core-rules/skill/immune_resist_cut.cpp` ([#3919](https://github.com/Project-Resurrected/pd2-resurrected/issues/3919)): curses and auras. The cuts of Static Field, Enchant's and Frozen Armor's allies and missile debuffs go through `ImmuneHalved` in `skill/common.h` | `0x55bfb0`, called at `0x55a86b`, `0x55aae5`, `0x561b5b` |

### Curse effectiveness

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0x503b8` (to `0xa6e2` D2Common#10188) -> PD2 `0x102fad60` | `+0x50250` | PD2's curse effectiveness | ported | plugin/core-rules/item_rules.cpp (curse effectiveness) | - |

