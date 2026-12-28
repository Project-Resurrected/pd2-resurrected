// PD2 Resurrected's own engine values for D2R 3.3.0 build 93847, on top of d2rAI-toolkit's shared/plugin-common (its d2r.h and
// rvas_93847.h hold every shared address, offset and structure: use those, never a copy here). What stays here is a value
// the toolkit does not hold; each entry says why in a line.
// Include this instead of d2r.h. A value another project needs moves to the toolkit's rvas_93847.h, not a copy there.
//
// Every value was found in the Ghidra analysis of the dumped 93847 image; the comment beside each says where (the
// Split Throw spike's FINDINGS.md on branch research/split-throw, or the D2R function it was read from) and the game
// check that uses it. core-rules' names match the RVA column of docs/features/core-rules.md; another plugin's values sit in a
// section headed by that plugin and the work item that found them (core-ui: LP2, #212).
#pragma once

#include "d2r.h"  // the toolkit's: rva::ImageStamp, Game, Unit, MissileParams, api, Engine, At

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace d2r {
inline constexpr int CharmFirstRow = 4;  // zero-based grid row where charms count: PD2's inventory is 10x8 (#358), rows 5-8
}

namespace d2r::rva {

// --- Kept: values the toolkit has no entry for ----------------------------------------------------------------------

// Missile callback 4 (0x3b7c70) adds callbackArg to the missile's stat 25; the toolkit lists only callback 1.
inline constexpr int MissileCallbackDamagePercent = 4;
// PD2's fragment tests this missile collision mask; the toolkit holds no mask values.
inline constexpr uint16_t CollisionMissile = 0x806;

inline constexpr int32_t ItemTypeMap = 245;   // itemtypes row cmap
inline constexpr int32_t ItemTypeMercGear = 246;  // itemtypes row merc: what a hireling wears outside its weapon slots (#1627)
inline constexpr int32_t ItemTypeOrb = 69, ItemTypeAuricShield = 71;  // itemtypes rows orb and ashd: an Iron Wolf's class gear (#3903)
inline constexpr int32_t StatMapForceEvent = 553, StatMapLevel = 564;
inline constexpr int32_t StatItemQuantity = 652;  // itemstatcost item_quantity (#1596)
inline constexpr int32_t ItemStatCostRows = 655;  // itemstatcost.txt rows in files/data (ids 0..654)

// Tyrael's menu record (monster 367, tyrael2), as NpcMenuOpen picks it; the toolkit has no per-NPC records.
inline constexpr int NpcMenuTyrael = 0x15;
inline constexpr int NpcTableTyrael = 30;
inline constexpr uint16_t MonTyrael2 = 0x16f;
// NPC table row byte: the player level from which this NPC hires without its gate quest (0 = never). Tyrael's gate is
// Terror's End, his travel gate; D2R applies it to hiring too.
inline constexpr int NpcTableHireLevel = 0x11;

// The cube number-of-inputs jump's nop (the toolkit holds D2R's bytes, CubeNumInputsJumpOrig, not our patch).
inline constexpr uint8_t CubeNumInputsJumpOff[] = {0x66, 0x0f, 0x1f, 0x44, 0x00, 0x00};  // 6-byte nop

// --- core-events: the unlimited books' item spells (IR5, #240): entry numbers of our own misc rows -----------------
// The Navigator's entry 17 runs D2R's Town Portal; the Almanac's entry 18 is {0, 0, keep 1}, and core-events' item spell
// hooks identify every inventory and Cube item (PD2: "Identifies all items at once"). keep is also read by the client
// (0x161f20 allows a use only from inputs passing bit (keep != 0) + 1), not by the use-item handler 0x4f40c0.
inline constexpr int32_t UnlimitedPortalSpell = 17, UnlimitedIdentifySpell = 18;
// d2r::sig::ItemSpellUseTable, the item spell USE handler table (.data, 16 pointers of bool fn(game, player, item) noexcept, indexed by an entry's
// use index; the dispatcher 0x581680 calls it for every spell but core-events' 16). Slot 14 reads the deciphered
// Scroll of Inifuss. Core-rules writes Almanac entry 18 as {0, 14, keep 1} and preserves the stock handler for the scroll.
inline constexpr int32_t AlmanacUseSlot = 14;

// --- core-events: the Uber Tristram primes' drop (UB3, #228): our patch over the toolkit's PrimesDropOrig ---------------
inline constexpr uint8_t PrimesDropOff[] = {0xc3, 0x90, 0x90, 0x90, 0x90};  // ret
static_assert(sizeof(PrimesDropOrig) == sizeof(PrimesDropOff));

// --- core-rules: the ethereal bonus (IR8, #243): PD2's weapon durability values ----------------------------------------
inline constexpr uint8_t WeaponDurabilityPd2[] = {2, 5};

// --- core-rules: socketed gems and runes apply their mods once (#450; D2Game\src\Items\ItemMode.cpp) -------------------
// d2r::sig::SocketFillerMods 0x475140 (dataFlag, filler, parent item, 0) applies a socketed filler's gems.txt mods; every insert path calls it
// (0x46eb00 and its siblings 0x46e670, 0x46ea70, 0x46e8c0, 0x46ef30, 0x470ca0, 0x4744a0, 0x475090). It takes the mods
// into the filler's own stat list when the filler is a gem (item type row 0x14) or a rune (0x4b), unless that list was
// saved and sent too: the save/packet writer 0x37ffd0 writes the compact form (no stats) when item data +0x18 has bit
// 0x200000 (`flags >> 0x15 & 1`), and the client and the loader then apply the mods once, from gems.txt.
// Our misc.txt has compactsave=0 for every gem (PD2's stacks), so the flag is set here instead. Not in the toolkit yet.
inline constexpr uint8_t SocketFillerModsEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x20, 0x56, 0x57, 0x41,
                                                    0x56, 0x48, 0x83, 0xec, 0x30};
inline constexpr int ItemDataFlags = 0x18;          // uint32 item flags
inline constexpr uint32_t ItemFlagCompactSave = 0x200000;
inline constexpr int ItemTypeCharm = 13;  // itemtypes row char, the parent of every charm type
inline constexpr int ItemTypeGem = 0x14, ItemTypeRune = 0x4b;
// Items whose quantity is their ammunition: throwing knives and axes, javelins (Amazon javelins too) and quivers. The
// rows cover their child types (tools/tests/test_item_types_ammo.py).
inline constexpr int ItemTypesWithAmmo[] = {42, 43, 44, 56};  // itemtypes rows tkni, taxe, jave, misl

// Drlg room offsets (D2Common Drlg, read for Rathma's stage spawns, UB5, #525); the toolkit has the level and room-at
// functions (LevelGet, LevelRoomExAt, RoomExRoom) but not these two fields.
inline constexpr int RoomDrlg = 0x18;        // a room's drlg room
inline constexpr int DrlgRoomLevel = 0x90;   // a drlg room's drlg level
inline constexpr int DrlgRoomNext = 0x48;    // a drlg room's next room in its level's list

}  // namespace d2r::rva

// PD2R's own engine addresses as signature entries (#1080), beside the toolkit's shared ones: image_gate::Bind resolves both.
// Made with the toolkit's tools/make_signatures.py; each matches once, at the RVA in its comment, on the 1.3.1 image and on the
// 1.4.0 image with our plugins' hooks in. A new one: add it here and to Pd2r[], and list it in the part's `uses` or a pd2r::Require.
namespace d2r::sig {
#define PD2R_SIG(name, kind, at, next, pattern) inline sigscan::Entry name {#name, "pd2r", Kind::kind, at, next, pattern};
#include "pd2r_signatures.inc"
#undef PD2R_SIG
inline sigscan::Entry* const Pd2r[] = {
#define PD2R_SIG(name, ...) &name,
#include "pd2r_signatures.inc"
#undef PD2R_SIG
};
}  // namespace d2r::sig

// /set-home (#1144), read in 93847's save read 0x41df40 and its join (0x409305 state 1): the client's character name
// (strncpy in 0x531e70) and its act, which SetAct 0x4860c0 writes (+0x2b9 = old act) and 0x485350 places the player by.
namespace d2r::rva {
inline constexpr int ClientName = 0x2c, ClientAct = 0x2b8, ClientPrevAct = 0x2b9;
}

namespace d2r {
// --- Hidden item event nodes (#2849) ---
// Crushing blow and Thorns hide a node (event field 0xffff) around one D2RCore dispatch and then put the event back. A
// handler inside that dispatch can unlink and free a node (D2R's dispatcher defers the free only for the node it is
// running), and a write through the saved pointer then lands in freed heap: the allocator crash of #2849. So the event
// goes back only into a node still on the unit's list, still hidden (0xffff, which no registration starts with; a nested
// call that hides a node shows it again before the outer call ends) and still of the stat, layer and handler it had.
// Slow never re-shows a saved node: it sets every slow node of the unit by walking the live list (slow_prime_evil.cpp).
struct EventNodeRef {
	uint8_t* node = nullptr;
	int32_t stat = 0;
	uint16_t layer = 0;
	uint64_t handler = 0;
};
inline constexpr int EventNodeLayer = 0x10, EventNodeHandler = 0x28;  // the stat layer; D2RCore's trampoline (stats.h)
inline auto RefEventNode(uint8_t* node) noexcept -> EventNodeRef {
	return {node, At<int32_t>(node, rva::EventNodeStat), At<uint16_t>(node, EventNodeLayer), At<uint64_t>(node, EventNodeHandler)};
}
// Calls fn(node) for every node on the unit's list, whole and cycle-safe: `lag` steps once every two links, and a corrupt
// chain that loops ends the walk. fn returns false to stop.
template <typename Fn>
inline auto ForEachEventNode(Unit* unit, Fn fn) noexcept -> void {
	uint8_t* lag = At<uint8_t*>(unit, rva::UnitEventNodes);
	int steps = 0;
	for (auto* n = lag; n != nullptr; n = At<uint8_t*>(n, rva::EventNodeNext)) {
		if (!fn(n)) {
			return;
		}
		if (++steps % 2 == 0) {
			lag = At<uint8_t*>(lag, rva::EventNodeNext);
			if (lag == At<uint8_t*>(n, rva::EventNodeNext)) {
				return;
			}
		}
	}
}
inline auto RestoreEventNode(Unit* unit, const EventNodeRef& ref, uint16_t set, uint16_t restore) noexcept -> void {
	ForEachEventNode(unit, [&](uint8_t* n) noexcept {
		if (n != ref.node) {
			return true;
		}
		if (At<uint16_t>(n, rva::EventNodeEvent) == set && At<int32_t>(n, rva::EventNodeStat) == ref.stat &&
		    At<uint16_t>(n, EventNodeLayer) == ref.layer && At<uint64_t>(n, EventNodeHandler) == ref.handler) {
			*reinterpret_cast<uint16_t*>(n + rva::EventNodeEvent) = restore;
		}
		return false;
	});
}
}  // namespace d2r
