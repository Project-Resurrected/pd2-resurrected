// core-rules, core-events, core-ui: PD2R's own engine entries (pd2_engine.h): PD2R_SIG(name, kind, at, next, pattern)  // 93847 RVA: meaning
PD2R_SIG(TeleportFreePoint, Code, -19, 0, "c7 44 24 38 32 00 00 00 89 44 24 30 44 89 4c 24 28")  // 0x362f90: TeleportUnit's free-point search
PD2R_SIG(UnitCollidesAt, Code, -14, 0, "41 57 48 83 ec 40 45 8b f1 45 8b f8 44 8b e2")  // 0x350a20: srvdo 27's unit-to-target collision check
PD2R_SIG(ItemSpellUseTable, Rip, 3, 7, "4c 8d 0d ?? ?? ?? ?? 41 80 fe ff")  // 0x1d3ea90: 16 use handlers, uint8 fn(game, player, item)
PD2R_SIG(ItemSpellCheckTable, Rip, 3, 7, "4c 8d 0d ?? ?? ?? ?? 41 80 ff ff")  // 0x1d3ea30: 11 check handlers, uint64 fn(game, player, item)
PD2R_SIG(KeyStubOriginal, Rip, 1, 5, "e8 ?? ?? ?? ?? 84 c0 74 4b 48 8b 0d ?? ?? ?? ??")  // 0x77ee0: `mov al,1; ret`, slot 0 of both tables
PD2R_SIG(AlmanacUseSlotOriginal, Rip, 1, 71, "e9 ?? ?? ?? ?? 0f bf b8 98 00 00 00 66 85 ff 7e 67")  // 0x580f10: use slot 14, sends the Cairn Stone order via 0x5d9710, returns 1
PD2R_SIG(SocketFillerMods, Code, -16, 0, "49 8b d8 48 8b fa 0f b6 f1")  // 0x475140
PD2R_SIG(UnitItemData, Rip, 4, 8, "48 8b ce e8 ?? ?? ?? ?? 48 85 c0 75 14")  // 0x34a500: (item) -> item data, null for a non-item
PD2R_SIG(UseItem, Code, -17, 0, "48 81 ec a8 01 00 00 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 85 90 00 00 00 45 33 e4 48 89 4c 24 70")  // 0x4f40c0: the use-item packet handler (game, player, packet)
PD2R_SIG(SpawnCore, Code, -15, 0, "55 41 54 41 55 41 56 41 57 48 8d 6c 24 f0 48 81 ec 10 01 00 00 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 45 f0")  // 0x493cc0: the monster spawn core (params)
PD2R_SIG(AiSummoner, Code, -14, 0, "41 57 48 83 ec 50 41 8b 40 20 48 8b e9 49 8b 70 10 48 8b ca 49 8b d8")  // 0x5b4d50: monai row 53's think
PD2R_SIG(ItemUniqueRow, Rip, 1, 5, "e8 ?? ?? ?? ?? 41 0f b6 cd 4c 63 f8")  // 0x36ce70: (item) -> unique row + 1
PD2R_SIG(ItemStatsAttached, Code, -14, 0, "88 4c 24 30 48 8d 4c 24 30 e8 ?? ?? ?? ?? 84 c0 74 1f")  // 0x2f8120: (item, int* out) -> the item's stat list's owner, 0 when not linked
PD2R_SIG(BlockChance, Rip, 1, 5, "e8 ?? ?? ?? ?? 8b e8 85 c0 0f 8e ?? ?? ?? ?? 41 b8 4d 0e 00 00")  // 0x450070: (unit) -> block chance
PD2R_SIG(CompositClass, Code, -15, 0, "48 8b ea 48 8b f9 48 85 c9 75 20")  // 0x3b6e00: (unit, inventory, int* class, -1, 1)
PD2R_SIG(AddUnitEventCallback, Code, -15, 0, "57 48 83 ec 40 41 8b e9 41 8b f8")  // 0x48be80: AddUnitEvent with a callback (sacrifice.cpp)
PD2R_SIG(MonLevelStats, Code, -16, 0, "4c 63 b4 24 a8 00 00 00")  // 0x3a26c0: 1.13c D2Common #11089 (sacrifice.cpp)
PD2R_SIG(GameMonsterInfo, Code, -17, 0, "48 33 c4 48 89 44 24 58 0f b6 82 04 01 00 00")  // 0x48ff40: (out, game, unit) (sacrifice.cpp)
PD2R_SIG(GridItemDraw, Rip, 1, 5, "e8 ?? ?? ?? ?? 4c 8b 75 b0 ff c3")  // 0x2a72d0: grid item draw (widget, item)
PD2R_SIG(WidgetScale, Code, 0, 0, "40 53 48 83 ec 20 48 8b d9 48 8b 49 30 48 85 c9 74 13 e8 ?? ?? ?? ??")  // 0x1e6750: (parent widget) -> UI scale; null parent: BaseScale
PD2R_SIG(BaseScale, Rip, 4, 8, "f3 0f 10 15 ?? ?? ?? ?? 0f 28 c1 0f 14 c1")  // 0x1cba904: float
PD2R_SIG(ItemCells, Rip, 1, 5, "e8 ?? ?? ?? ?? 0f b6 44 24 68")  // 0x371850: (item, u8* width, u8* height, file, line), items record +0x11e/+0x11f
PD2R_SIG(ItemPicture, Code, -19, 0, "48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 84 24 10 01 00 00 48 89 54 24 38")  // 0x15bb80: (item, y << 32 | x, scale, out)
PD2R_SIG(TextDraw, Code, -15, 0, "0f 29 74 24 60 49 8b f0 0f 28 f3")  // 0x902e20: (text, int32 rect[4] screen px, D2WinFont*, scale), TextBoxWidget::Draw 0x86d410 calls it
PD2R_SIG(ClientRemoveMissile, Code, -14, 0, "48 8b f9 48 89 5c 24 30 e8 ?? ?? ?? ?? 41 b8 3b 20 00 00")  // 0x1b8500: (missile) off the client at once, its own or the host's; how D2R's client do functions end one
PD2R_SIG(ClientFindOwnUnit, Code, 0, 0, "4c 63 ca 48 8d 05 ?? ?? ?? ?? 8b d1 44 8b c1 49 8b c9 83 e2 7f 48 c1 e1 0a 48 03 c8 e9 ?? ?? ?? ?? cc cc cc cc cc cc cc cc cc cc cc cc cc cc cc 4c 63 ca 48 8d 05")  // 0x9a5a0: (id, type) -> a unit this client made itself; ClientFindUnit, right after it, has the host's, and the two share ids
PD2R_SIG(InventoryGridVtable, Rip, 3, 7, "48 8d 05 ?? ?? ?? ?? 48 89 03 33 d2")  // 0x1cf3800: InventoryGridWidget's vtable
PD2R_SIG(AwardKillXp, Code, -9, 0, "55 56 57 48 81 ec f0 00 00 00 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 84 24 b0 00 00 00 49 8b e8 48 8b fa 48 8b f1")  // 0x44a3b0: (game, killer, monster) kill experience to the party and the mercenary; the caller checks UnitNoExperience
PD2R_SIG(ShapeshiftFormMode, Code, 4, 0, "44 8b 4d 30 41 b8 ?? 00 00 00 8b 55 cc 48 8b ce 88 5c 24 28 48 89 44 24 20 e8")  // 0x3514df: `mov r8d,4` in the unit rate setter 0x350b40, the form's animation mode (#3615)
PD2R_SIG(DualWieldClassCall, Code, 8, 0, "eb 03 49 8b de 48 8b ce e8 ?? ?? ?? ?? 84 c0 0f 84")  // 0x35128a: the rate setter's call of 0x3484e0, DualWieldClass and no restrict state (#3615)
PD2R_SIG(DualWieldClass, Rip, 10, 14, "40 53 48 83 ec 20 48 8b d9 e8 ?? ?? ?? ?? 85 c0 74 14 48 8b cb e8")  // 0x348510: (unit) -> 1 for a Barbarian, an Assassin or a monster with two weapons (#3615)
PD2R_SIG(MissileStoredToHit, Code, 0, 0, "8b c7 4d 85 f6 74 0e 45 33 c0 8d 57 13 49 8b ce e8 ?? ?? ?? ?? 48 8b 4c 24 40 41 b9 01 00 00 00 44 8b c0 49 8b d7 e8")  // 0x463c39: missile collision reads the missile's stat 19 for its to-hit roll (missile/attack_rating.cpp)
PD2R_SIG(HirelingClass, Code, -41, 0, "83 39 01 75 34 f7 81 24 01 00 00 00 02 00 00 74 28 0f b6 89 bd 01 00 00 33 d2 44 8b 40 04")  // 0x3473d0: (unit) -> a hireling's hireling.txt EquivalentCharClass, 8 = none
PD2R_SIG(KillPetsOfType, Code, -12, 0, "48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 84 24 a0 00 00 00 49 89 5b 20 45 33 ff 49 8b 18 41 8b c1")  // 0x501120: (game, owner, pet type's entry, 1 = hireling, 1 = keep it on the list, dead, for an NPC to revive), as a player's death calls it (0x4ff0b1)
PD2R_SIG(HitDelayOpen, Rip, 9, 13, "44 8b cf 44 8b c3 8b d0 e8 ?? ?? ?? ?? 85 c0 74 47")  // 0x324a50: (table, cast id, unit id, unit type, frame) -> 0 while a Next Hit Delay entry blocks the unit (missile/target_history.cpp)
PD2R_SIG(HitDelayAdd, Rip, 9, 13, "89 74 24 28 89 6c 24 20 e8 ?? ?? ?? ?? 4c 8b 6c 24 50")  // 0x324820: (table, cast id, unit id, unit type, frame, delay, owner type, owner id, skill) adds one (missile/target_history.cpp)
