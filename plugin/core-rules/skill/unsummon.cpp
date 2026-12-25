// unsummon
#include "common.h"
#include "registry.h"

#include "ai_registry.h"
#include "../item_rules.h"
#include "line_spread.h"
#include "log.h"
#include "../missile_functions.h"
#include "parry_roll.h"
#include "pd2_engine.h"
#include "sig.h"
#include "sig_hook.h"
#include "skill_router.h"
#include "../skill_functions.h"

#include <D2RLPlugin/mutations.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <map>
#include <mutex>
#include <span>

using namespace pd2r::skills;

namespace {

// --- Unsummon gives back the Iron Golem's item (PD2 srvdo 4, #1873) -------------------------------------------------
// Read from ProjectDiablo.dll 0x103ae650 (installed 0x103ae6c0), PD2's srvdo 4 over 1.13c's D2Game +0xa2ea0: when the
// used skill's target id is one of the caster's pets (D2Game +0x96600) and that monster is class 291 (irongolem), it
// copies the first item of the golem's inventory (D2Game +0x107e0: serialized and rebuilt with its socketed items),
// drops the copy at a free spot by the golem (D2Game +0xe930, +0xe990), then runs the vanilla unsummon (+0x97b50),
// which kills the golem and its original item with it. With no room or spot it returns 0 and the golem stays.
// D2R 93847's srvdo 4 (0x4305c0) is that vanilla unsummon, so this wraps it. The SDK's item services reach player
// storage only (no monster inventory, no ground destination for an existing item), so the steps are D2R's own calls,
// every one found by signature.
// shortcut: PD2 first walks off a golem tile blocked by walls or doors (0x10389c20, mask 0x805); D2R's spot search
// alone is used, the same final step. Upgrade if a golem ever stands in a wall.
sigscan::Entry UnsummonD2R {"SrvDoUnsummon", "unsummon", sigscan::Kind::Code, 0, 0,
                            "48 89 5c 24 08 57 48 83 ec 20 48 8b f9 48 8b da 48 8b ca e8 ?? ?? ?? ?? 48 85 c0 75 0b 48 8b "
                            "5c 24 30 48 83 c4 20 5f c3 44 8b 40 30 41 b9 01 00 00 00"};  // 0x4305c0
// (caster, unit id) -> the pet type of the caster's pet with that id, 0 when it is not one (the unsummon's own test)
sigscan::Entry PetTypeOf {"PetTypeOf", "unsummon", sigscan::Kind::Code, 0, 0,
                          "48 89 5c 24 10 56 57 41 56 48 83 ec 20 8b f2 48 8b f9 e8 ?? ?? ?? ?? 48 8b d8 48 85 c0 75 13 48 "
                          "8d 4c 24 50 88 44 24 50 e8"};  // 0x4ff3b0
// (game, item) -> a new item with the same data and socketed items (Items.cpp, 1.13c's +0x107e0), or null
sigscan::Entry ItemCopy {"ItemCopy", "unsummon", sigscan::Kind::Code, 0, 0,
                         "48 89 5c 24 18 55 56 57 41 54 41 55 41 56 41 57 48 81 ec 80 04 00 00 48 8b 05 ?? ?? ?? ?? 48 33 "
                         "c4 48 89 84 24 70 04 00 00 48 8b e9 48 89 54 24"};  // 0x43d660
// The cursor drop's two steps, as invaders.cpp uses them: (game, room, xy*, out xy*, 1) -> room or null, the free
// floor spot by xy (1.13c's +0xe930); (game, dropper or null, item, room, x, y) puts the item there and tells the clients
sigscan::Entry GolemDropSpot {"ItemDropSpot", "unsummon", sigscan::Kind::Code, 0, 0,
                              "48 89 5c 24 08 48 89 6c 24 10 48 89 74 24 18 57 41 56 41 57 48 83 ec 40 83 b9 24 01 00 00 00"};

sigscan::Entry GolemDropOnFloor {"ItemDropOnFloor", "unsummon", sigscan::Kind::Code, 0, 0,
                                 "4d 85 c9 0f 84 ?? ?? ?? ?? 48 89 6c 24 10 48 89 74 24 18 4c 89 74 24 20 41 57 48 83 ec 20 "
                                 "49 8b e9"};

// --- A new Iron Golem gives back the old one's item (PD2 pet max update, #3365) ---------------------------------------
// PD2's pet max update (installed 0x103743e0 over 1.13c's D2Game +0x96ea0, docs/pd2/patch-table/records-outside-range-2.md)
// copies the old Iron Golem's first item and drops it by the golem before the kill, as Unsummon does. In D2R the Iron
// Golem do (srvdo 57, 0x55c3f0) makes the new golem, and the pet add (0x501550 -> 0x501830 -> 0x501bc0) kills the old one
// with RemovePet, its item with it. That happens inside the do, so this wraps it: the copy is made before and goes down
// only when the old golem is gone after; when the do made no golem the copy is freed (0x43ec10, the imbue's free).
// With no item copy or no free spot the cast does nothing, so neither item is lost.
sigscan::Entry IronGolemD2R {"SrvDoIronGolem", "unsummon", sigscan::Kind::Code, 0, 0,
                             "48 89 5c 24 08 48 89 74 24 10 48 89 7c 24 18 44 89 4c 24 20 55 41 54 41 55 41 56 41 57 48 8d "
                             "6c 24 c9 48 81 ec 90 00 00 00 45 33 ff 45 8b e0"};  // 0x55c3f0
// (game, item) frees an item that is in no room and no inventory
sigscan::Entry ItemFree {"ItemFree", "unsummon", sigscan::Kind::Code, 0, 0,
                         "48 89 5c 24 08 57 48 83 ec 20 48 8b f9 48 8b da 48 8b ca e8 ?? ?? ?? ?? 48 85 c0 74 14 48 8d 4c "
                         "24 40 c6 44 24 40 00 e8 ?? ?? ?? ?? 84 c0 74 01 cc 48 8b cb e8 ?? ?? ?? ?? 48 85 c0 74 14"};  // 0x43ec10

// (item, body location): the item's equipped slot (item data +0x54). The golem wears its item, and the copy keeps that
// slot; a floor item with one fails the pickup's test (0x471950 refuses a non-zero +0x54), so the copy gets 0
sigscan::Entry ItemSetBodyLoc {"ItemSetBodyLoc", "unsummon", sigscan::Kind::Code, 0, 0,
                               "48 89 5c 24 10 57 48 83 ec 20 0f b6 fa 48 8b d9 48 85 c9 74 0a e8 ?? ?? ?? ?? 83 f8 04 74 19 48 "
                               "8d 4c 24 30 c6 44 24 30 00 e8 ?? ?? ?? ?? 84 c0 74 01 cc 48 85 db 74 3c 48 8b cb e8 ?? ?? ?? ?? "
                               "83 f8 04 75 2f 48 8b cb e8 ?? ?? ?? ?? 48 85 c0 75 1e 48 8d 4c 24 30 88 44 24 30 e8 ?? ?? ?? ?? "
                               "84 c0 74 10 cc 48 8b 5c 24 38 48 83 c4 20 5f c3 40 88 78 54"};  // 0x36d730

sigscan::Entry* const UnsummonEntries[] = {&UnsummonD2R,   &PetTypeOf,        &ItemCopy,
                                           &GolemDropSpot, &GolemDropOnFloor, &ItemSetBodyLoc};

sigscan::Entry* const ReplaceEntries[] = {&IronGolemD2R, &ItemFree};

constexpr int32_t IronGolemClass = 291;  // monstats irongolem: PD2's raw row and the merged row

constexpr int32_t IronGolemPetType = 3;  // pettype irongolem (#3050)

constexpr int32_t IronGolemSrvDo = 57;

constexpr int32_t UnitItem = 4;


struct GolemItem {
	Unit* item;     // the golem's first item, null when it has none
	void* spot;     // the room of a free floor spot by the golem, null when none
	int32_t at[2];  // that spot
};

auto FindGolemItem(Game* game, Unit* golem) noexcept -> GolemItem {
	using namespace d2r::rva;
	GolemItem held {};
	void* inventory = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(golem, __FILE__,
	                                                                                                      __LINE__);
	Unit* item = inventory != nullptr ? d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::InventoryFirstItem)(inventory) : nullptr;
	if (item == nullptr || At<int32_t>(item, UnitType) != UnitItem) {
		return held;
	}
	held.item = item;
	int32_t xy[2] = {};
	void* room = d2r::UnitXY(golem, &xy[0], &xy[1]) ? d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(golem) : nullptr;
	held.spot = room != nullptr
		? d2r::Engine<void* (*)(Game*, void*, int32_t*, int32_t*, uint8_t) noexcept>(GolemDropSpot)(game, room, xy, held.at, 1)
		: nullptr;
	return held;
}

void DropCopy(Game* game, Unit* copy, const GolemItem& held) noexcept {
	d2r::Engine<void (*)(Unit*, uint8_t) noexcept>(ItemSetBodyLoc)(copy, 0);
	d2r::Engine<void (*)(Game*, Unit*, Unit*, void*, int32_t, int32_t) noexcept>(GolemDropOnFloor)(game, nullptr, copy, held.spot,
	                                                                                                held.at[0], held.at[1]);
}

auto SrvDoUnsummon(Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> int64_t {
	using namespace d2r::rva;
	const auto unsummon = [&] { return d2r::Engine<SrvDoFn>(UnsummonD2R)(game, unit, skillId, level); };
	const uint8_t* skill =
		game != nullptr && unit != nullptr ? d2r::Engine<uint8_t* (*)(Unit*) noexcept>(d2r::sig::CurrentSkill)(unit) : nullptr;
	if (skill == nullptr) {
		return unsummon();
	}
	const uint32_t id = At<uint32_t>(skill, USkillTargetId);
	Unit* golem = d2r::Engine<int32_t (*)(Unit*, uint32_t) noexcept>(PetTypeOf)(unit, id) != 0
		? d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, UnitMonster, id)
		: nullptr;
	if (golem == nullptr || At<int32_t>(golem, UnitClassId) != IronGolemClass) {
		return unsummon();
	}
	const GolemItem held = FindGolemItem(game, golem);
	if (held.item == nullptr) {
		return unsummon();
	}
	if (held.spot == nullptr) {
		return 0;  // PD2: no spot, no unsummon (the golem keeps its item)
	}
	// The copy goes down before the unsummon frees the golem and the original; both run in this one server call
	Unit* copy = d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(ItemCopy)(game, held.item);
	if (copy != nullptr) {
		DropCopy(game, copy, held);
	}
	return unsummon();
}

auto SrvDoIronGolem(Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> int64_t {
	using namespace d2r::rva;
	const auto summon = [&] { return d2r::Engine<SrvDoFn>(IronGolemD2R)(game, unit, skillId, level); };
	Unit* old = game != nullptr && unit != nullptr && At<int32_t>(unit, UnitType) == 0
		? d2r::Engine<Unit* (*)(Game*, Unit*, int32_t, int32_t) noexcept>(d2r::sig::FirstPet)(game, unit, IronGolemPetType, 1)
		: nullptr;
	if (old == nullptr || At<int32_t>(old, UnitClassId) != IronGolemClass) {
		return summon();
	}
	const GolemItem held = FindGolemItem(game, old);
	if (held.item == nullptr) {
		return summon();
	}
	Unit* copy = held.spot != nullptr ? d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(ItemCopy)(game, held.item) : nullptr;
	if (copy == nullptr) {
		return 0;  // no spot or no copy: the old golem and both items stay
	}
	const int32_t oldId = d2r::Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitId)(old, __FILE__, __LINE__);
	const int64_t made = summon();
	if (d2r::Engine<int32_t (*)(Unit*, uint32_t) noexcept>(PetTypeOf)(unit, static_cast<uint32_t>(oldId)) != 0) {
		d2r::Engine<void (*)(Game*, Unit*) noexcept>(ItemFree)(game, copy);  // no new golem: the old one keeps its item
	} else {
		DropCopy(game, copy, held);
	}
	return made;
}


}  // namespace

auto InstallUnsummon(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	size_t used = std::strlen(report);
	uint8_t expected[8];
	// Unsummon's do is D2R's: the expected slot value is the function its signature found, which the wrapper calls
	sigscan::Resolve(UnsummonEntries, std::size(UnsummonEntries), context->exeBase, nullptr, 0);
	const bool found = d2r::sig::SrvDoTable.rva != 0 &&
	                   std::all_of(std::begin(UnsummonEntries), std::end(UnsummonEntries),
	                               [](const sigscan::Entry* e) { return e->state == sigscan::State::Ok; });
	std::memcpy(expected, &UnsummonD2R.address, sizeof(expected));
	const bool golemItem = found && context->PatchWriteU64(d2r::sig::SrvDoTable.rva + uint64_t {4} * 8, expected,
	                                                       sizeof(expected),
	                                                       reinterpret_cast<uint64_t>(static_cast<SrvDoFn>(SrvDoUnsummon)));
	plog::Info("unsummon: PD2 iron golem item drop %s",
	           golemItem ? "on" : found ? "FAILED (srvdo 4 slot is not D2R's)" : "FAILED (signature)");
	// The replacement needs the unsummon's entries too (copy, spot, drop, pet test)
	sigscan::Resolve(ReplaceEntries, std::size(ReplaceEntries), context->exeBase, nullptr, 0);
	const bool replaceFound = found && std::all_of(std::begin(ReplaceEntries), std::end(ReplaceEntries),
	                                               [](const sigscan::Entry* e) { return e->state == sigscan::State::Ok; });
	std::memcpy(expected, &IronGolemD2R.address, sizeof(expected));
	const bool replaceItem =
		replaceFound && context->PatchWriteU64(d2r::sig::SrvDoTable.rva + uint64_t {IronGolemSrvDo} * 8, expected,
	                                           sizeof(expected), reinterpret_cast<uint64_t>(static_cast<SrvDoFn>(SrvDoIronGolem)));
	plog::Info("unsummon: PD2 iron golem item on replace %s",
	           replaceItem ? "on" : replaceFound ? "FAILED (srvdo 57 slot is not D2R's)" : "FAILED (signature)");
	used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; unsummon golem item%s%s", golemItem ? "" : " FAILED",
		              replaceItem ? "" : "; golem replace item FAILED");
	}
	return golemItem && replaceItem;
}

PD2R_RULE(InstallUnsummon, -20)

