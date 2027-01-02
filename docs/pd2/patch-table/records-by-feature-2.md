# PD2's patch table against our ports: Patch records by feature, part 2 of 3

Part of the [PD2's patch table against our ports](README.md) index.
<!-- split by docs/features/core-rules/_split.py (#2867) -->

## Patch records by feature

### Curse duration on monsters and Hit-Blinds state

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 5: D2Game `+0x505a0`..`+0x505a6`: `0fbf9182000000` -> `bad80000009090`<br>D2Game `+0x506a8`..`+0x506ae`: `e8b3d8ffff8bf0` -> `90909090909090` | `+0x50470`, `+0x505d0` | srvdo 30 skips the AiCurseDivisor divide (NOP +0x506a8), so curses keep full duration in NM and Hell; Dim Vision by hit uses state 216 (+0x505a0) | ported | `plugin/core-rules/item/patches.cpp` ([#1837](https://github.com/synpoox/pd2-resurrected/issues/1837)) | D2R's srvdo 30 |

### Max level (99) aura

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Game call `+0xde735`, `+0x5c03d` (to `0xeb090`) -> PD2 `0x1036f8c0` | `+0x5bf70`, `+0xde6d0` | level-up (+0x5c03c, +0xde734 to 1036f8c0) sets player data flags and marker states 0xd1-0xed at level 99 | deviation | Level 99 marker glow is opt-in, `plugin/common/cosmetic_aura.h` ([#1838](https://github.com/synpoox/pd2-resurrected/issues/1838)) | D2R's level-up |

### Anya maps

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Game call `+0x5fa18`, `+0x5cb64` (to `0x36470` QUESTS.CPP) -> PD2 `0x10372050` | - | PD2's Anya map rule (10372050) | ported | plugin/core-events/maps/anya_maps.cpp | - |

### Crit mastery

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Game call `+0x69b64`, `+0xdc6a0` (to `0xa80e` D2Common#10804) -> PD2 `0x103065e0` | `+0x69b00`, `+0xdc530` | PD2's crit mastery | ported | plugin/core-rules/item_rules.cpp (crit mastery) | - |

### Stamina shrine velocity

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0x6acd4` (to `0xa76c` D2Common#10261) -> PD2 `0x10371250` | - | stamina shrine +35 velocity (10371250) | ported | plugin/core-rules/shrine_rules.cpp ([#1572](https://github.com/synpoox/pd2-resurrected/issues/1572)) | - |

### Shrine potion codes

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 8: D2Game `+0x6c281`..`+0x6c284`: `67706d20` -> `74706773`<br>D2Game `+0x6c601`..`+0x6c604`: `6f706d20` -> `74706673` | `+0x6c200`, `+0x6c580` | shrines 21 and 22 (Exploding, Poison) drop 'tpgs' and 'tpfs' (PD2's small gas and fire throwing potions, weapons.txt) instead of 'gpm ' and 'opm ' | ported | `plugin/core-rules/item/patches.cpp` ([#1851](https://github.com/synpoox/pd2-resurrected/issues/1851)) | D2R's shrine drops 'opm'/'gpm' |

### PvP quest entry

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 11: D2Game `+0x6d13e`..`+0x6d168`: `8b470885c0750583ceffeb03..` -> `909090909090909090909090..`<br>D2Game `+0x6d13e`: `8b` -> `e8`<br>D2Game call `+0x6d13e(8b)` (to `0xc08bd98a`) -> PD2 `0x1036f1e0`<br>D2Game `+0x6d143`..`+0x6d14a`: `750583ceffeb038b` -> `85c00f85cd040000` | `+0x6d0f0` | quest-table entry +0x6d0f0 (1036f1e0) | not needed | PvP cut on the roadmap | - |

### Item rule

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0x6f63d` (to `0xb132` D2Common#10413) -> PD2 `0x102fe740` | `+0x6f620` | PD2's own missile fill (live fill `0x102fe730` -> `0x103069d0`) | ported | crit roll: plugin/core-rules/item_rules.cpp MissileStrike; mastery: D2R's own fill ([#1868](https://github.com/synpoox/pd2-resurrected/issues/1868)) | - |

### Missile pierce cap

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0x6fe59` (to `0x6f660`) -> PD2 `0x10374f90` | `+0x6f930` | at missile creation (+0x6f660 in +0x6f930 to 10374f90) a piercing missile rolls item_pierce + skill_pierce + mastery chance up to 10 times (6 for missile 35) into pierce_idx (328), capping its pierces | ported | `plugin/core-rules/item/patches.cpp` ([#1839](https://github.com/synpoox/pd2-resurrected/issues/1839)): vanilla rolls pierce per hit with no cap | D2R's missile creation |

### Trade stash pages

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 5: D2Game call `+0x717a6` (to `0xd5590`) -> PD2 `0x10382e10`<br>D2Game call `+0x71a00`, `+0x71a07`, `+0x73b38`, `+0x73b3f` (to `0x700c0` PlrTrade.cpp) -> PD2 `0x10382d90` | `+0x716d0`, `+0x719a0`, `+0x73aa0` | stash page handling in trade (10382e10, 10382d90) | not needed | PD2's stash pages; D2R has its own stash | - |

### Cube stack matching

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0x73462` (to `0x70cf0`) -> PD2 `0x10364ea0` | `+0x72fc0` | stack-aware cube matching: the call goes to the thunk 0x103a17e0 (PD2.gpr 0x103a1770), which calls the function 0x10364ea0 (PD2.gpr 0x10364e30) | ported | plugin/core-rules/cube_stacks.cpp | - |

### Cube stack executor

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0x73492` (to `0x72220` ItemMode.cpp,PlrTrade.cpp) -> PD2 `0x10365440` | `+0x72fc0` | the cube executor (10365440) takes what the row needs off stacks | ported | plugin/core-rules/cube_stacks.cpp (executor 0x3653d0) | - |

### Cube recipes

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0x734f1` (to `0x72fc0`) -> PD2 `0x10366fb0` | `+0x734e0` | PD2's cube recipe rules (10366fb0) | ported | plugin/core-rules/cube_rules.cpp, with deviation the pandemonium keys' recipe | - |

### Mode end event

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Game call `+0x7514d`, `+0x75f96` (to `0x74e60`) -> PD2 `0x1037bac0` | `+0x750f0`, `+0x75e10` | the mode end-event (+0x74e60 to 1037bac0) skips scheduling while an unflagged event 2 is pending | not needed | recompile of vanilla's rule | - |

### Open wounds

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0x751de` (to `0xad24` D2Common#10527) -> PD2 `0x102fe6b0` | - | open wounds rework (102fe6b0) | ported | plugin/core-rules/item_rules.cpp (open wounds, ir3) | - |

### Animation frame events

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 12: D2Game call `+0x759be`, `+0x75a0a`, `+0x75d46`, `+0x75d5c`, `+0x75d8b`, `+0x76a1e` (to `0xb08a` D2Common#10853) -> PD2 `0x1037aaf0`<br>D2Game call `+0x76016`, `+0x781a5`, `+0x78215`, `+0x78818`, `+0x78885`, `+0x79f20` (to `0xdf7b0`) -> PD2 `0x1037a540` | `+0x75ce0`, `+0x75e10`, `+0x79e40` | PD2's frame advance (D2Common #10853 to 1037aaf0, 6 sites) and frame event scheduler (+0xdf7b0 to 1037a540) read the anim rate unsigned, cap frames at 0x90 and count event 4 | not needed | close enough ([#1840](https://github.com/synpoox/pd2-resurrected/issues/1840) triage): the 0x90 cap and event 4 are vanilla's | D2R 0x491240 runs the same loop |

### Monster mode assert

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game `+0x75e45`: `74` -> `eb` | `+0x75e10` | +0x75e45 je to jmp skips the fatal error when a monster in state 54 sets a mode | not needed | crash guard | - |

### Monster 991 leap hold

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Game call `+0x76f28` (to `0xb084` D2Common#10426) -> PD2 `0x102fbd50`<br>D2Game call `+0x76fc4` (to `0xb08a` D2Common#10853) -> PD2 `0x102fbdb0` | `+0x76f43` | for monster 991 using skill 143 with flag 0x100, the anim never ends (#10426 to 102fbd50) and freezes at frame 8 (#10853 to 102fbdb0) | not needed | close enough ([#1841](https://github.com/synpoox/pd2-resurrected/issues/1841) triage): monster 991 is uberancientbarb3, cut content | D2R's frame advance |

### Crash guard

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 13: D2Game call `+0x77ef7`, `+0x7ad17`, `+0x7ad2a`, `+0xccabf`, `+0xccae2`, `+0xcd5dc`, `+0xcd5eb`, `+0xe0b18`, `+0xf0c80`, `+0xf0ea1`, `+0xf0f01`, `+0xf1196`, `+0xf11a3` (to `0xf02a0`) -> PD2 `0x10374090` | `+0x77e70`, `+0x7acb0`, `+0xcd530`, `+0xe0a60`, `+0xf0c60` | null guard (10374020) | not needed | crash guard | - |

### Gate A and B

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 4: D2Game call `+0x7849b`, `+0x78583` (to `0x78340`) -> PD2 `0x1037bb90`<br>D2Game call `+0x784ba`, `+0x7859e` (to `0x77fa0` PlrModes.cpp) -> PD2 `0x10373300` | `+0x78430`, `+0x78550` | PD2's skill gates | ported | plugin/core-rules/skill_functions.cpp (gate A/B) | - |

### Death handler

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0x798fd` (to `0x79730`) -> PD2 `0x1036fd40` | `+0x79850` | death handler with no rule outside PvP | not needed | PvP cut on the roadmap | - |

### State info to the client

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0x7a6e7` (to `0xa5d4` D2Common#10871) -> PD2 `0x102fb8d0` | `+0x7a5e0` | state stat list lookup (#10871 to 102fb8d0) sends aura and buff state levels and durations to the client | deviation | deviations row PD2's buff timers, mini skill icons and skill bar (Buff HUD companion) | - |

### Inventory guard

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 15: D2Game call `+0x7b1b4`, `+0x8ddcf`, `+0x8de10`, `+0x8de98`, `+0x8def8`, `+0x8df58`, `+0x8dfb8`, `+0x8e018`, `+0x8e078`, `+0x8e0eb`, `+0x9b90b`, `+0x9b938`, `+0x9b965`, `+0xd398d`, `+0xd7ef4` (to `0x8d3d0`) -> PD2 `0x10385380` | `+0x7b0a0`, `+0x8dda0`, `+0x8de50`, `+0x8deb0`, `+0x8df10`, `+0x8df70`, `+0x8dfd0`, `+0x8e030`, `+0x8e090`, `+0x9b630`, `+0xd3950`, `+0xd7e30` | null and owner checks, then the same call on both paths (10385380) | not needed | crash guard | - |

### Unit timer events

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 4: D2Game `+0x8ee2f`..`+0x8ee32`: ptr PD2 `0x104984c8`<br>D2Game `+0x8ee4c`..`+0x8ee4f`: ptr PD2 `0x104984c8`<br>D2Game `+0x8eeb0`..`+0x8eeb3`: ptr PD2 `0x104984c8`<br>D2Game `+0x8eec9`..`+0x8eecc`: ptr PD2 `0x104984c8` | `+0x8edd0` | PD2 moves D2Game's unit timer-event table (+0xfb110) to its own copy and replaces event 3 with its replenish-charges handler (0x10345390) | ported | plugin/core-rules/item_rules.cpp (ReplenishEvent) | D2R item event 3 (0x4730d0 caller) |

### Unit appearance

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 17: D2Game call `+0x8fe14`, `+0x8fe2e`, `+0x8fe48`, `+0x8fe5f`, `+0x8fe73`, `+0x8fe87`, `+0x8fe98`, `+0x8feb5`, `+0x8fecc`, `+0x8ff11`, `+0x8ff2b`, `+0x8ff48`, `+0x8ff5c`, `+0x8ff6d`, `+0x8ff91`, `+0x8ffa5`, `+0x8ffb6` (to `0x8f4e0` sunitproxy.cpp) -> PD2 `0x103751e0` | `+0x8fbe0` | the gear sent for a unit's look maps PD2's arrow and bolt quiver codes (aqv/aqv3, cqv/cqv3) to aqv2/cqv2 | not needed | client art: D2R draws its own item models | - |

### Undecoded D2Game patches

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 3: D2Game call `+0x91de4` (to `0xabb6` D2Common#11111) -> PD2 `0x1036ee20`<br>D2Game `+0x91de9`..`+0x91dee`: `57e8bb8df7ff` -> `909090909090`<br>D2Game call `+0x91e0d` (to `0xafa0` D2Common#10993) -> PD2 `0x1036ee90` | `+0x91b70` | +0x91b70: two D2Common calls (#11111, #10993) skipped when a state list check fails (0x1036ee20, 0x1036ee90), one call NOPed at +0x91de9 | ported | skills.txt `prgchargesconsumed` 3 on the five skills, 0 on Left Hand Swing ([#3960](https://github.com/Project-Resurrected/pd2-resurrected/issues/3960)): the release frees the progressive charges only for a skill in PD2's set (PD2.gpr `0x10190ae0`: 0 Attack, 255 Dragon Talon, 260 Dragon Claw, 270 Dragon Tail, 275 Dragon Flight); Left Hand Swing (5, the second claw's normal attack) also reaches the release and is not in the set | the release `0x56c3e0` takes `prgchargesconsumed` charges (`0x56bfe0`) and frees the state only when none are left; D2R's rows hold 1 |
| 4: D2Game `+0x92c19`: `0c` -> `04`<br>D2Game `+0x92c5a`: `8b` -> `e8`<br>D2Game call `+0x92c5a(8b)` (to `0xa7517`) -> PD2 `0x103a1d00`<br>D2Game `+0x92c5f`..`+0x92c6b`: `008d4aff0faf884c01000003..` -> `909090909090909090909090..` | `+0x92bb0` | +0x92bb0 (Dragon Talon's hit builder, srvdo 42): the last kick's result flags 0xc (get-hit + knockback) become 0x4, and the kick's damage% Param1 + (lvl-1) x Param2 (record +0x148/+0x14c) is replaced by calc2 (0x103022a0 -> 0x1030ad70) | ported | plugin/core-rules/skill_functions.cpp (KickFill, [#1862](https://github.com/synpoox/pd2-resurrected/issues/1862)) | builder 0x572eb0, fill call 0x573035, flags 0x572feb |
| 1: D2Game `+0x934f9`: `85` -> `33` | `+0x934a0` | +0x934f9: the result of call +0x91240 is forced to 0 (test eax,eax -> xor eax,eax) | not needed | close enough ([#1847](https://github.com/synpoox/pd2-resurrected/issues/1847)): `xor eax,eax` switches the length from `+0x91240` (prgcalc1, skills `+0x38`) to the #10786 fallback on `+0x64` (aurarangecalc); no difference only because Blade Shield's prgcalc1 and aurarangecalc are both `par4` | - |
| 1: D2Game call `+0x986d8` (to `0xaf52` D2Common#10501) -> PD2 `0x102fb290` | `+0x98680` | Redemption's per-corpse callback (srvdo 82 `+0x9a400`): D2Common #10501 returns 0 for a corpse with an owner id (+0x98) and owner type 0 (+0x94), a player-owned monster (0x102fb290) | ported | [#1987](https://github.com/synpoox/pd2-resurrected/issues/1987), PR #2032 | `0x565e86` (RedemptionCorpse) |
| 1: D2Game call `+0x9a397` (to `0xa59e` D2Common#10819) -> PD2 `0x102fc860` | `+0x9a1a0` | +0x9a397 (SkilPal.cpp, an aura's stat pass): the anim-rate refresh D2Common #10819 is skipped while the unit has state 18 `skill_move` (Charge, Lucion Dash) (0x102fc860) | ported | plugin/core-rules/skill/aura_charge_rate.cpp ([#1993](https://github.com/synpoox/pd2-resurrected/issues/1993)) | `0x5616f0` calls `0x350b40` at `0x561cf2`: that call is redirected to the state 18 skip |
| 1: D2Game call `+0x9cdc5` (to `0x9cb30`) -> PD2 `0x103606e0` | `+0x9cd90` | +0x9cdc5 (AI pre-think): 1.13c's minion-to-leader step +0x9cb30 becomes a leash for every player-owned monster but AI 106 and 102 (0x103606e0): 1.0 or 3.2 (target) x 361 squared, warp at 0x900, step aside within 5, wander 1 think in 12; a move skips the think | ported | plugin/core-rules/skill/pet_leash.cpp: D2R's pre-think call redirected ([#1989](https://github.com/synpoox/pd2-resurrected/issues/1989)); the mercenary mover of [#1926](https://github.com/synpoox/pd2-resurrected/issues/1926) | 0x4a3a20 (call 0x4a2bbb) |
| 1: D2Game call `+0x9d494` (to `0x9d160`) -> PD2 `0x1035fcc0` | `+0x9d3b0` | +0x9d494: when the game has a value at +0x26fe the call +0x9d160 is replaced by a check that sends event 0x14 (0x1035fcc0) | ported | core-events `ai_hooks` (`IdleWindowKey`); deviation row "The idle window for a boss left alone" | - |
| 3: D2Game `+0xa2b25`..`+0xa2b29`: `e8c6b9ffff` -> `9090909090`<br>D2Game `+0xa2c25`..`+0xa2c29`: `e8c6b8ffff` -> `9090909090`<br>D2Game `+0xa2d94`..`+0xa2db0`: `6a2656e8de80f6ff85c07411..` -> `909090909090909090909090..` | `+0xa2a40`, `+0xa2b40`, `+0xa2c40` | skill code +0xa2a40, +0xa2b40: a call to +0xbe4f0 NOPed; +0xa2c40: the Thunderstorm (state 38) branch NOPed | not needed | close enough ([#1847](https://github.com/synpoox/pd2-resurrected/issues/1847)): Throw (srvdo 3) and Left Hand Throw (5) have no ToHit or damage%, so the NOPed +0xbe4f0 adds nothing; the Thunderstorm branch needs a charge-up Assassin attacking under state 38 | srvdo 1 `0x42feb0` keeps the branch |
| 1: D2Game call `+0xa3602` (to `0xe2600`) -> PD2 `0x1037a980` | `+0xa35d0` | +0xa3602: 1.13c's frame-event computation +0xe2600 replaced by PD2's copy (0x1037a980) | not needed | the same events: PD2.gpr `0x1037a910` against +0xe2600 has the same (100 - pct)% start, events 1-4 at the same ticks and the end event at tick + 1; only the frame position lives in PD2's player +0x198 copy ([#1840](https://github.com/synpoox/pd2-resurrected/issues/1840)) | - |
| 1: D2Game `+0xa37b7`: `19` -> `06` | `+0xa3610` | +0xa37b7 (the shared summon creator +0xa3610): the new pet's first AI event at frame + 6, not + 25 | ported | [#1988](https://github.com/synpoox/pd2-resurrected/issues/1988), PR #2033 | `0x4350e0`, `add r9d,0x19` at `0x435444` |
| 3: D2Game `+0xa5eec`: `75` -> `eb`<br>D2Game `+0xa608d`: `75` -> `eb`<br>D2Game `+0xa630b`..`+0xa6310`: `0f8401020000` -> `909090909090` | `+0xa5eb0`, `+0xa62d0` | monster AI +0xa5eb0, +0xa608d, +0xa62d0: a jne/je that idles the monster 25 frames is forced, so the active branch always runs | not needed | the three Ancients' thinks (AI row 133) idle until quest 35's data +0x11 is set; the forced branch serves PD2's Uber Ancients level, which is cut ([#1849](https://github.com/synpoox/pd2-resurrected/issues/1849) row 133); the effect on the normal Summit (quest 35 data `+0x11` unset, idle 0x19 frames, AI raw 133) is not checked | - |
| 1: D2Game call `+0xbc0b2` (to `0x34130`) -> PD2 `0x10375300` | `+0xbc050` | +0xbc0b2 (SUnit.cpp): when 1.13c's free-spot search +0x34130 finds none for a town NPC move (callers +0xbc4a0, +0xbc510, +0xbc580), PD2 tries (0x1e46, 0x1446), then (0x1e6e, 0x1446) (0x10375300) | not needed | a fallback spot when the search fails, no game rule | - |
| 2: D2Game call `+0xc057c`, `+0xd9f65` (to `0xa1280`) -> PD2 `0x10373030` | `+0xd9bf0` | +0xc057c, +0xd9f65: before 1.13c's item refresh +0xa1280 the left and right skills' aura states (skills.txt flag 0x20) are removed, so the auras restart at the new level (0x10373030) | missing | [#1991](https://github.com/synpoox/pd2-resurrected/issues/1991) | - |
| 1: D2Game call `+0xc16ec` (to `0xbcc60`) -> PD2 `0x10372ff0` | `+0xc1510` | +0xc16ec (NPC trade +0xc1510): after 1.13c's gold move +0xbcc60, PD2 walks a list in its own player record (+0x60, 0x1037fc20 PD2.gpr), calls a D2Game function through `0x105e0e98` on each equipped item and sends packet 0x17 (0x10372ff0) | unclear | the D2Game function behind `0x105e0e98` is not resolved ([#1979](https://github.com/synpoox/pd2-resurrected/issues/1979)) | - |
| 1: D2Game `+0xc9fc9`..`+0xc9fcc`: ptr PD2 `0x10374d50` | `+0xc9f60` | a2q6.cpp: the Duriel-kill callback +0xc97d0 is run, then three room-unit passes with 1.13c's a2q6 functions +0xc59a0, +0xc65a0, +0xc4bd0 (quest 0xe flags) (0x10374d50) | deviation | quest credit for the party: D2R runs the same three passes after the talk with Tyrael, and the owner keeps that ([#3388](https://github.com/synpoox/pd2-resurrected/issues/3388), [engine rules, cut](../../deviations/05-engine-cut.md)) | - |
| 3: D2Game `+0xcfc58`..`+0xcfc59`: `751f` -> `9090`<br>D2Game call `+0xcfc61` (to `0xa430` D2Common#10744) -> PD2 `0x102fb2f0`<br>D2Game call `+0xcfdef` (to `0xd51a0` ItemMode.cpp) -> PD2 `0x103734e0` | `+0xcfbc0` | +0xcfbc0 (an item from the cursor onto a mercenary): the swap takes the left slot for a Rogue with bowq or xboq and an Iron Wolf with shie or ashd (1.13c: Iron Wolf with shie) (0x102fb2f0); after ItemMode +0xd51a0 the merc gets 0x103a4240 (0x103734e0) | deviation | Act 1 mercenary's quiver pairing ([#1990](https://github.com/synpoox/pd2-resurrected/issues/1990)): the `0x103734e0` follow-up is not decoded | - |
| 3: D2Game `+0xd0655`..`+0xd0656`: `7405` -> `9090`<br>D2Game call `+0xd070e` (to `0xa934` D2Common#10244) -> PD2 `0x1036e620` | - | +0xd070e: the mercenary equip test D2Common #10244 through PD2's list (0x1036e620): Iron Wolf one-handed swor, wand, orb, mace, scep, ashd or shie; Barbarians axe, swor, mace, hamm; Rogue bow/abow with bowq, xbow with xboq | deviation | Act 3 and Act 5 mercenaries take PD2's weapon types ([#1990](https://github.com/synpoox/pd2-resurrected/issues/1990)) | - |
| 2: D2Game `+0xd9a41`..`+0xd9a42`: `7e2a` -> `9090`<br>D2Game call `+0xd9a5e` (to `0xaa12` D2Common#10029) -> PD2 `0x1036f940` | `+0xd9470` | ItemMode +0xd9470, stat 204: with the jle at +0xd9a41 NOPed, a charged skill with 0 charges is added with 0 charges instead of removed (#10029's remove argument 1) (0x1036f940) | ported | [#1992](https://github.com/synpoox/pd2-resurrected/issues/1992); D2R stat callbacks `0x46fdd0` (server) and `0xfd1c0` (client, PD2's D2Client `+0x18d51` twin) case 204, wrapped at StatCallbackInit `0x2f65d0` (core-rules, zero-charge skills) | - |
| 1: D2Game call `+0xdc477` (to `0xda7b0`) -> PD2 `0x10304dc0` | `+0xdc0b0` | +0xdc477: with item_halffreezeduration and no item_cannotbefrozen, PD2 halves the cold length fields too (0x10304dc0) | ported | [#1847](https://github.com/synpoox/pd2-resurrected/issues/1847); D2R `0x44eb83` in `0x44df10` (core-rules byte patch); [#1864](https://github.com/synpoox/pd2-resurrected/issues/1864) | - |
| 1: D2Game call `+0xdc88d` (to `0xa76c` D2Common#10261) -> PD2 `0x1036e510` | `+0xdc780` | SUnitDmg.cpp +0xdc88d: the chill list's attackrate add also adds PD2 stat 423 (`item_leap_speed`) at 3x and lowers item_fastercastrate by the chill value, not below 0 FCR (0x1036e510) | ported | [#1847](https://github.com/synpoox/pd2-resurrected/issues/1847); D2R `0x450b70` in `0x4509b0` (core-rules call redirect); [#1861](https://github.com/synpoox/pd2-resurrected/issues/1861) | - |
| 1: D2Game call `+0xde287` (to `0xdcc20`) -> PD2 `0x10302a30` | `+0xde0c0` | +0xde287: the stun apply +0xdcc20 replaced by 0x10302a30 (PD2.gpr `0x10302a20`): skill 273 Mind Blast at 1 hard point stuns 50 frames (33 on PD2's PvP levels), Smite (97) between players at most 63; on PD2's PvP levels and its arena mode a player hit on a player can skip the stun; an existing stun on a player is not refreshed by a player or a player-owned attacker | ported | [#1847](https://github.com/synpoox/pd2-resurrected/issues/1847); D2R call `0x44d11c` to the stun apply `0x451c30` in `0x44ce80` (core-rules call redirect); the PvP-level parts are a deviation row; the refresh rule in the same wrapper ([#1947](https://github.com/synpoox/pd2-resurrected/issues/1947)); [#1865](https://github.com/synpoox/pd2-resurrected/issues/1865) | - |
| 1: D2Game call `+0xe1e8d` (to `0xa5e0` D2Common#10874) -> PD2 `0x102fa5c0` | `+0xe1d90` | +0xe1e8d: D2Common #10874 through 0x102fa5c0, which allocates item data for an item unit that has none | not needed | a crash guard, no rule | - |
| 1: D2Game call `+0xe97d7` (to `0x36470` QUESTS.CPP) -> PD2 `0x103721c0` | `+0xe9600` | +0xe97d7: the Gidbinn reward's rare `rin ` (Ormus) goes through PD2.gpr `0x10372150`, which makes it, then rolls a normal Corruption on it (`0x103649d0`, flag 0) | ported | [#1950](https://github.com/synpoox/pd2-resurrected/issues/1950); plugin/core-events/maps/ormus_ring.cpp | the ring grant's execute `0x5e9ba0` |
| 1: D2Game `+0xfa128`..`+0xfa12b`: ptr PD2 `0x103943e0` | - | client message 0x16 (pick up): gold and item types 76-78 are picked up from up to 6 away; after a pickup 0x10374850 runs on the item (0x103943e0) | ported | [#1863](https://github.com/synpoox/pd2-resurrected/issues/1863) (PR [#1983](https://github.com/synpoox/pd2-resurrected/pull/1983)): PD2's client takes gold within 3 outside town, ported on the server until loader 1.4, whose own gold pickup (`d2rcore.gold`) replaced it ([#2717](https://github.com/synpoox/pd2-resurrected/issues/2717)); the handler's range 5 for gold and potions is a deviation row | - |
| 6: D2Game, 6 byte writes at `+0xfa228`, `+0xfa240`, `+0xfa280`, `+0xfa288`, `+0xfa290`, `+0xfa388` | - | client messages: 0x36 (NPC trade, +0xd0060) and 0x62 (+0xcfb90) refused with Qual-Kehk (515) in PD2's Guild levels 202-206 (0x103971e0); 0x39 is PD2's chat line to all clients (0x10397e80); 0x41 (resurrect) revives in place on PvP levels 157, 159, 166 and restarts both auras (0x10395840); 0x42 (7 bytes, the cursor item) and 0x43 (16 entries at player data +0x5be) are PD2 client messages | deviation | rows "Guild halls (Guild 1 to 5)" and "PvP: PD2's PvP Map, Pvp Map 2 and BR Arena"; 0x39, 0x42 and 0x43 are not needed: D2R's client never sends them, and nothing else reads +0x5be | - |
| 1: D2Game `+0xfbb94`..`+0xfbb97`: ptr PD2 `0x10345a40` | - | callback table +0xfbb94: 1.13c's aura restart +0xa1e80 (skill -1) replaced by 0x10345a40, which restarts the right skill's aura and the left skill's | missing | [#1991](https://github.com/synpoox/pd2-resurrected/issues/1991) | - |

### Crit and deadly strike

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 3: D2Game call `+0x92c82`, `+0x92a22`, `+0x93807` (to `0x92360`) -> PD2 `0x103022c0` | `+0x92940`, `+0x92bb0` | PD2's kick fill (0x103022c0): the base from the unit's 21/22 less the weapon's own, item_normaldamage 111, the boots and dexterity ([#2051](https://github.com/synpoox/pd2-resurrected/issues/2051)), and its crit and deadly strike multiplier (IR3) | ported | plugin/core-rules/skill/kick_base.cpp (base), plugin/core-rules/item_rules.cpp (WeaponStrike) | WeaponDamage 0x44c030 |
| 4: D2Game `+0xdd52a`..`+0xdd52c`: `74286a` -> `9090e8`<br>D2Game call `+0xdd52c(6a)` (to `0x500e3f33`) -> PD2 `0x10303170`<br>D2Game `+0xdd531`..`+0xdd5b3`: `53e8d7d2f2ff85c089442410..` -> `909090909090909090909090..` | `+0xdd450` | +0xdd450: the strike multiplier call (0x10303170) replaces 1.13c's block | ported | plugin/core-rules/item_rules.cpp (WeaponStrike) | - |
| 2: D2Common call `+0x6bf87`, `+0x6bd1a` (to `0x6b180`) -> PD2 `0x103046b0` | `+0x6baa0` | D2Common missile fill +0x6baa0: PD2's gated missile crit roll (0x103046b0); IR3 calls it dead code because PD2 runs its own missile fill | ported | plugin/core-rules/item_rules.cpp (IR3 missile roll) | 0x3ba820 |

### Guilds

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0x973c8` (to `0x972c0`) -> PD2 `0x10371ff0` | `+0x97340` | a guild check (0x1034b4b0) before a monster interaction call (+0x972c0) | not needed | cut on roadmap: guilds | - |
| 6: D2Game, 6 byte writes at `+0xfa1d8`, `+0xfa1e0`, `+0xfa2a0`, `+0xfa2c8`, `+0xfa2e8`, `+0xfa308` | - | client messages 0x2c, 0x2d, 0x45 and PD2's new 0x4a, 0x4e, 0x52: guild actions and guild chat | not needed | cut on roadmap: guilds | - |

### NPC vendors in map levels

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 14: D2Game call `+0x9b6f5`, `+0x9b739` (to `0xbc840` SUNITNPC.CPP) -> PD2 `0x10384ca0`<br>D2Game call `+0xbd935`, `+0xbe71c`, `+0xbf8d2`, `+0xf3ba3` (to `0x8faa0`) -> PD2 `0x10384bf0`<br>D2Game call `+0xbe872` (to `0xa430` D2Common#10744) -> PD2 `0x10384dd0`<br>D2Game call `+0xbe887` (to `0xd1b20`) -> PD2 `0x10384fa0`<br>D2Game `+0xbf1ec`..`+0xbf1ee`: `5f5ee9` -> `9090e8`<br>D2Game call `+0xbf1ee(e9)` (to `0xbe2a0` SUNITNPC.CPP) -> PD2 `0x10384740`<br>D2Game `+0xbf88c`..`+0xbf88f`: `c6450700` -> `90909090`<br>D2Game `+0xfa330`..`+0xfa333`: ptr PD2 `0x10396f10` | `+0x9b630`, `+0xbd920`, `+0xbe640`, `+0xf3a40` | SUNITNPC patches: in a PD2 map level (game +0x1df4 = 0x12) vendor 147 (Gheed) uses a store not tied to the act (0x10384ca0, 0x10384bf0, 0x10384740); the sell/repair item-type test is PD2's list (0x10384dd0, 0x10384fa0); two byte patches in the trade code (+0xbf1ec, +0xbf88c); client message 0x57 reopens an NPC trade in a map level (0x10396f10) | deviation | `plugin/core-events/maps/gheed_store.cpp`, The Gheed map event's store ([#1842](https://github.com/synpoox/pd2-resurrected/issues/1842)) | - |

### Item prices

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 3: D2Game call `+0xbe8f0`, `+0xbea25`, `+0xbec7f` (to `0xbdd80`) -> PD2 `0x10385220` | `+0xbe640` | vendor buy and sell prices go through PD2's copy (0x10385220, item-prices) | ported | plugin/core-rules/item_prices.cpp | - |
| 1: D2Common call `+0x29d7d` (to `0x28e80` Items.cpp) -> PD2 `0x10385090` | `+0x29d60` | D2Common #10107's call goes to PD2's price copy (0x10385090) | ported | plugin/core-rules/item_prices.cpp | - |

### Crash guards

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game `+0x9d247`..`+0x9d267`: `741f68a6010000e887d0f6ff..` -> `909090909090909090909090..` | `+0x9d230` | +0x9d247: NOPs a fatal error and exit(-1) path | not needed | no behaviour change (crash guard) | - |
| 1: D2Game `+0xfa348`..`+0xfa34b`: ptr PD2 `0x10396ff0` | - | PD2's new client message 0x5a does nothing | not needed | no behaviour change | - |
| 1: D2Game `+0xfbba0`..`+0xfbba3`: ptr PD2 `0x10345e60` | - | callback +0xfbba0 (+0x79a60) runs only for a player with player data (0x10345e60) | not needed | no behaviour change (crash guard) | - |

### Thunks to 1.13c

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 4: D2Game call `+0xa0971`, `+0xb46a5`, `+0xb6802`, `+0xf1695` (to `0x9fd00`) -> PD2 `0x103a2060` | `+0xa0830`, `+0xb4660`, `+0xf14f0` | four calls of +0x9fd00 go through a PD2 pointer back to 1.13c code (0x103a2060) | not needed | no behaviour change (thunk) | - |
| 1: D2Game `+0xfa1e8`..`+0xfa1eb`: ptr PD2 `0x1031e8c0` | - | client message 0x2e goes through a PD2 pointer back to 1.13c's handler | not needed | no behaviour change (thunk) | - |

### Holy Sword parry

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 5: D2Game call `+0xa10f0`, `+0xdb79f`, `+0xdb7c1`, `+0xdb845` (to `0xdb030`) -> PD2 `0x10303600`<br>D2Game `+0xdb0c0`: `85` -> `33` | `+0xa10b0`, `+0xdb030`, `+0xdb790` | PD2's parry roll (0x10303600) replaces +0xdb030's, and +0xdb0c0's test is forced | ported | plugin/core-rules/skill_functions.cpp, plugin/common/parry_roll.h | - |

### Dark Wanderer

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game `+0xa6e90`..`+0xa6e91`: `741c` -> `9090` | `+0xa6e60` | the a3q7 gate's jump is NOPed, so his leave spot is undefined | deviation | Dark Wanderer's leave spot | - |

### Summon AI

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Game `+0xab26e`: `00` -> `01`<br>D2Game `+0xab494`..`+0xab4b1`: `6a0253e8f2f1f5ff85c00f85..` -> `909090909090909090909090..` | `+0xab070`, `+0xab360` | CycleOfLife flag (+0xab26e) and the Vines poisoned/immune skip (+0xab494) | ported | plugin/core-rules/summon_ai.cpp ([#1802](https://github.com/synpoox/pd2-resurrected/issues/1802), origin/main 2eede0a4) | - |
| 7: D2Game call `+0xab66e`, `+0xab939` (to `0x1e140`) -> PD2 `0x10360d40`<br>D2Game `+0xab865`: `75` -> `eb`<br>D2Game `+0xab8e2`: `74` -> `eb`<br>D2Game `+0xab99d`: `74` -> `eb`<br>D2Game `+0xabb48`: `7e` -> `eb`<br>D2Game `+0xac337`: `74` -> `eb` | - | ShadowMaster think: PD2's leash and five branch patches | ported | plugin/core-rules/summon_ai.cpp ([#1790](https://github.com/synpoox/pd2-resurrected/issues/1790)) | 0x5cd740 |
| 1: D2Game call `+0xac550` (to `0x1e140`) -> PD2 `0x1036e9a0` | `+0xac410` | ShadowWarrior think (+0xac410): the leash call is skipped for a player-owned Shadow Warrior (0x1036e9a0) | not needed | dead code: row 105 is the only AI row with this think and PD2 replaces it (`0x10360240`), ported in plugin/core-rules/summon_ai.cpp ([#1800](https://github.com/synpoox/pd2-resurrected/issues/1800)) | 0x5ceea0 |

### Skill while equipped

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game `+0xaff16`..`+0xaff19`: ptr PD2 `0x1036f6b0` | `+0xafdb0` | the stat callback pointer at +0xaff16 goes to PD2's item_skillonequip callback (0x1036f6b0) | ported | plugin/core-rules/item_rules.cpp (IR7) | - |
| 2: D2Game `+0xfbb98`..`+0xfbb9b`: ptr PD2 `0x10345cd0`<br>D2Game `+0xfbc38`..`+0xfbc3b`: ptr PD2 `0x102e8f80` | - | item aura tick (+0xfbb98, +0xfbc38): PD2's tick for item_skillonequip auras | ported | plugin/core-rules/item_rules.cpp (IR7, ItemAuraTick) | - |

### Loot

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0xbb4b7` (to `0x75e10`) -> PD2 `0x10372e80` | `+0xbb3b0` | the Chaos seal sweep kills without drops (0x10372e80) | ported | plugin/core-rules/loot_rules.cpp | 0x5e5990 |

### Stash pages

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Game call `+0xbdf33`, `+0xbdfc9` (to `0xac5e` D2Common#10071) -> PD2 `0x102e85b0` | - | +0xbdf33, +0xbdfc9: D2Common #10071 (inventory fit) through PD2's copy that walks its extra stash pages (0x102e85b0) | not needed | D2R's own stash and tabs | - |
| 1: D2Game `+0xfa320`..`+0xfa323`: ptr PD2 `0x10396ed0` | - | PD2's new client message 0x55 resets its stash page | not needed | D2R's own stash and tabs | - |

### 2H Phase Blade

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0xc0422` (to `0x11490`) -> PD2 `0x10374ca0` | - | a Phase Blade (7cr) that Charsi imbues has a 1 in 280 (Normal), 140 (Nightmare) or 70 (Hell) chance to become a 2H Phase Blade (7cr2) (0x10374ca0, 0x10388ae0) | ported | `plugin/core-rules/loot_rules.cpp` ([#1843](https://github.com/synpoox/pd2-resurrected/issues/1843)) | item creation call at +0xc0422 |

### Save and packet buffers

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game `+0xcb0de`..`+0xcb0e1`: `00200000` -> `00000200` | `+0xcaf30` | CCmd.cpp's message size limit 0x2000 becomes 0x20000 | not needed | D2R has its own message and save handling | - |
| 21: D2Game, 21 byte writes at `+0xec7f1`, `+0xec7fd`, `+0xec806`, `+0xec812`, `+0xec8c3`, `+0xec8ce`, `+0xec8dd`, `+0xec8f5`, `+0xec907`, `+0xec92c`, `+0xec936`, `+0xec953`, `+0xec95d`, `+0xec99c`, `+0xec9a3`, `+0xec9c0`, `+0xeca0a`, `+0xeca15`, `+0xeca32`, `+0xeca41`, `+0xeca51` | `+0xec7f0` | +0xec7f0's 0x8000-byte stack buffer becomes 0x20000 (21 offsets) | not needed | D2R's own save format | - |

### Stash gold

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0xd14a2` (to `0x74200`) -> PD2 `0x103999f0` | - | +0xd14a2: gold to and from the stash through PD2's copy (0x103999f0) with a 25,000,000 cap | ported | loader 1.4.0 `shared_stash_gold_per_tab` = 25,000,000 per shared tab (#2693; the core-rules patch is removed, the personal stash returns to D2R's 2,500,000; deviation: PD2's one 25,000,000 pool covered the whole shared stash, the loader caps each shared tab); withdraw keeps the inventory cap ([#2027](https://github.com/synpoox/pd2-resurrected/issues/2027)) | `0x34b310`, `0x133610`, `0x4ba580` |

### Teleport blocked

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Game call `+0xd9761` (to `0x1420`) -> PD2 `0x1036eb20`<br>D2Game call `+0xeb248` (to `0xd24b0`) -> PD2 `0x1036eaa0` | `+0xd9470`, `+0xeb090` | while a skill is used from an item (+0xd24b0 wrapped, player +0x170 set) Teleport (97) is refused, and a level that blocks it sends string 0x17c (0x1036eb20, 0x1036eaa0) | deviation | Teleport, Blink, LucionBlink, Mon Bloodwarp | - |

### Stun and get-hit timing

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Game call `+0xdd41a` (to `0x78550`) -> PD2 `0x10302c10`<br>D2Game `+0xfa4a8`..`+0xfa4ab`: ptr PD2 `0x1037bac0` | `+0xdcf20` | a hit on a stunned player shortens the stun (state 21) by 2 frames (0x10302c10); the monster get-hit mode (+0xfa4a8, 1.13c +0x74e60) schedules its end event only when none is pending (0x1037bac0) | missing | [#1844](https://github.com/synpoox/pd2-resurrected/issues/1844); unclear (triage): the stun part is PvP only, the get-hit end event is open | - |

### Uber bosses

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0xde2ae` (to `0xdcab0`) -> PD2 `0x103055c0` | `+0xde0c0` | poison damage step (0x103055c0): the final pair's shared life | ported | plugin/core-events/rathma_life.cpp | - |

### .noexp

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 5: D2Game call `+0xde7b9`, `+0xde89c`, `+0xde95e`, `+0xde9dd`, `+0xdeb8d` (to `0xde6d0`) -> PD2 `0x10373280` | `+0xde750`, `+0xde870`, `+0xde8f0`, `+0xdea00` | experience gain (+0xde6d0) skipped while the player's .noexp flag is on, and in two level groups below 80 | deviation | .noexp toggle | - |

### Map system

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 2: D2Game call `+0xe14d2`, `+0xe1542` (to `0xe13b0`) -> PD2 `0x1038c030` | `+0xe1430` | area/map open handling (0x1038c030) | ported | plugin/core-events/map_open.cpp | - |
| 2: D2Game call `+0xe1b02`, `+0xe1be1` (to `0xe1610`) -> PD2 `0x1038b070` | `+0xe19c0` | on a level change PD2 refreshes the map stats and clears two map states (0x1038b070) | ported | plugin/core-events/map_open.cpp (MS3) | - |

### Character stat commands

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0xef3a3` (to `0xca5b0`) -> PD2 `0x10375470` | `+0xeef10` | monster kills counted in player data (+0x2cc) for .kills (0x10375470) | deviation | Character stat commands (.kills, .deaths, .played, .age, .allstats, .accountstats) | - |
| 1: D2Game `+0xfa120`..`+0xfa123`: ptr PD2 `0x10394380` | - | client message 0x15 (chat): PD2's dot commands are parsed first (0x103645a0) | deviation | Character stat commands (.kills, .deaths, .played, .age, .allstats, .accountstats) | - |

### Towns

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game call `+0xf1146` (to `0xa808` D2Common#10057) -> PD2 `0x102faf30` | - | the town test (D2Common #10057) also counts the PvP arenas and PD2's extra town levels (0x102faf30) | not needed | cut on roadmap: PvP and guild halls | - |
| 9: D2Common call `+0x127cf`, `+0x3575f`, `+0x3b234`, `+0x3c3a7`, `+0x444f9`, `+0x4451b`, `+0x4f142`, `+0x7b7f2`, `+0x7ba81` (to `0x2d320`) -> PD2 `0x1037c7b0` | `+0x12720`, `+0x356e0`, `+0x3b230`, `+0x3c390`, `+0x444f0`, `+0x4f120`, `+0x7ba00` | D2Common town test (+0x2d320, 9 sites) also counts levels 202-206, the guild halls (0x1037c7b0) | not needed | cut on roadmap: guild halls | - |

### Lock Inventory

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 12: D2Game, 12 byte writes at `+0xfa138`, `+0xfa140`, `+0xfa148`, `+0xfa150`, `+0xfa158`, `+0xfa160`, `+0xfa168`, `+0xfa170`, `+0xfa1b8`, `+0xfa210`, `+0xfa378`, `+0xfa380` | - | client messages 0x18-0x1f, 0x28, 0x33, 0x60, 0x61: PD2's wrappers refuse body-slot and charm-row moves while the lock (player +0x269) is on; 0x18 also handles PD2's stash pages and 0x1a a preferred ring slot | deviation | Lock Inventory (plugin/core-ui/inventory_lock.cpp) | PlrMsg 0x4f2fa0 |
| 1: D2Game `+0xfa358`..`+0xfa35b`: ptr PD2 `0x10397010` | - | PD2's new client message 0x5c (settings): 2 sets the inventory lock; 0 the aura display (states 209-211, 237, not ported); 5 a setting at +0x7d0; 6 the Compendium deposit (gold and items) | deviation | Lock Inventory (sub 2, plugin/core-ui/inventory_lock.cpp); Grail panel (sub 6) | - |

### Stack split

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game `+0xfa188`..`+0xfa18b`: ptr PD2 `0x10394f60` | - | client message 0x22: PD2's split handler (0x10394f60) | ported | core-ui split part (docs/research/items/stack-split.md) | - |

### Skill points

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game `+0xfa250`..`+0xfa253`: ptr PD2 `0x103956b0` | - | client message 0x3b (add skill) takes an optional count byte and spends that many points at once, capped by the skill's max level and the character level (0x103956b0) | not needed | close enough ([#1845](https://github.com/synpoox/pd2-resurrected/issues/1845) triage): D2R already has bulk point assignment; only the 5/20 steps differ | D2R's own bulk assign |

### Desecration

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game `+0xfa298`..`+0xfa29b`: ptr PD2 `0x10396220` | - | client message 0x44 (altar) runs PD2's Desecration roll | ported | plugin/core-events/lucion.cpp | - |

### Cube rules

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game `+0xfa2d8`..`+0xfa2db`: ptr PD2 `0x103965e0` | - | client message 0x4c (transmute) runs PD2's cube (stack-aware matching, corruption, cube ops) | ported | plugin/core-rules/cube_rules.cpp, plugin/core-rules/cube_stacks.cpp, plugin/core-events/cube_ops.cpp | - |

### Player death

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game `+0xfa480`..`+0xfa483`: ptr PD2 `0x1036fd40` | - | player dead mode (+0xfa480) runs PD2's handler (counters, PvP arena branch) | not needed | w37: no rule outside PvP and the stat commands | - |

### Monster death

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game `+0xfa498`..`+0xfa49b`: ptr PD2 `0x1037a3a0` | - | monster dead mode (+0xfa498) runs PD2's death steps (map events, uber and key drops) | ported | plugin/core-events/map_events.cpp, plugin/core-events/uber_drops.cpp, plugin/core-events/key_drops.cpp, plugin/core-events/maps/wanderer.cpp | - |

### Monsters Remaining

| Records | 1.13c function | Change | Status | Ours / evidence | D2R |
|---|---|---|---|---|---|
| 1: D2Game `+0xfbb80`..`+0xfbb83`: ptr PD2 `0x10345400` | - | the per-level monster ledger callback (0x10345400) sends packet 0xAD | deviation | Monsters Remaining (plugin/core-ui/monsters_remaining.cpp) | - |

