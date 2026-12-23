// Crafted level requirement (#1866). PD2 NOPs 1.13c D2Common's `add ebp,esi` (+0x26473): a crafted item (quality 8)
// needs only the highest requirement of its base and affixes, not that plus 10 + 3 per affix.
//
// D2R's level requirement (0x376de0, (item, player) -> int) is a D2RLoader thunk, `jmp [slot]` into D2RCore's own copy
// (1.4.0: ReadWideItemLevelRequirement, body D2RCore+0x4b88a0), which adds the bonus and calls itself for socket
// fillers. D2RCore is never written. Its only callers are D2R.exe code: the requirement check (0x36c06d, server and
// client) and the UI wrapper 0x371aa0 (`jmp` to the thunk; tooltips, the inventory's red tint). Both are pointed at
// CraftedLevelReq through one relay, in one MutationService transaction, so the shown and the enforced value never part.
// CraftedLevelReq asks D2RCore first (the slot, read only). An item with no crafted unit in it keeps that answer. For one
// with, the requirement is recomputed the way D2RCore's body does (1.4.0 disassembly), once with the bonus and once
// without: the first must equal D2RCore's answer, or D2RCore's answer stands (logged once). Same in every process, so
// a joined TCP/IP client and its host show and enforce the same value.
#include "shared.h"

namespace {

using LevelReqFn = int32_t (*)(Unit* item, Unit* player) noexcept;
using MaxLevelFn = int32_t (*)(uint32_t dataFlag, int32_t charClass) noexcept;
using MasteryFn = int32_t (*)(Unit* player, Unit* item, int32_t a3, int32_t a4) noexcept;
using InventoryFn = uint8_t* (*)(Unit* unit, const char* file, int32_t line) noexcept;

LevelReqFn g_levelReqNative = nullptr;
MaxLevelFn g_maxLevel = nullptr;
std::atomic<uint32_t> g_levelReqMismatch {0};

// Call sites (D2R 1.4.0 image, same on loader 1.3.1)
constexpr const char* ReqCheckCall = "48 8b d5 48 8b cf e8 ?? ?? ?? ?? 4c 8b 7c 24 40 44 8b f0 83 f8 ff 74";
constexpr int ReqCheckCallAt = 6;
constexpr const char* UiWrapperCall = "85 c0 74 2f 49 8b d4 48 8b cb e8 ?? ?? ?? ?? 83 f8 01 7e 1f";  // a caller of 0x371aa0
constexpr int UiWrapperCallAt = 10;
// experience.txt MaxLvl by (dataFlag, class) (0x300c70); D2RCore's body caps the crafted value at its class 0 value - 1
constexpr const char* MaxLevelEntry = "48 89 5c 24 08 48 89 74 24 10 57 48 83 ec 30 33 f6 0f b6 c1 83 fa 07 48 89 44 24 50 8b fa 0f 47 fe";

// Engine layout the body reads (D2RCore+0x4b88a0, 1.4.0)
constexpr int UnitTypeAt = 0x0, UnitClassAt = 0x4, UnitItemDataAt = 0x10, UnitStatsAt = 0x88, UnitDataFlagAt = 0x1bd;
constexpr uint32_t UnitItem = 4;
constexpr int ItemQualityAt = 0x0, ItemFileIndexAt = 0x34, ItemUniqueFlagAt = 0x40, ItemNextAt = 0xb0;
constexpr int ItemAffixAt[6] = {-0x18, -0xc, -0x14, -0x8, -0x10, -0x4};  // the body's order; the first two only on magic
constexpr int ItemAutoAffixAt = -0x1c;
constexpr uint32_t QualityMagic = 4, QualitySet = 5, QualityUnique = 7, QualityCrafted = 8;
constexpr int TablesAffixes = 0x15e8, TablesAffixCount = 0x15f0, AffixSize = 0x8c;
constexpr int AffixLevelReq = 0x65, AffixClass = 0x67, AffixClassLevelReq = 0x68;
constexpr int TablesItems = 0x15a0, TablesItemCount = 0x15a8, ItemsSize = 0x1c0, ItemsLevelReq = 0x14f;
constexpr int TablesUniques = 0x13c8, TablesUniqueCount = 0x13d0, UniqueSize = 0x15c, UniqueLevelReq = 0x3a;
constexpr int TablesSets = 0x13a8, TablesSetCount = 0x13b0, SetSize = 0x1cc, SetLevelReq = 0x36;
constexpr int SkillReqLevel = 0x214, SkillCharClass = 0x2c;
constexpr int StatListFlags = 0x1c, StatListStats = 0xa8, StatListCount = 0xb0, StatEntrySize = 0x10;
constexpr uint32_t InventoryMagic = 0x1020304;
constexpr int InventoryFirstAt = 0x10;
constexpr int32_t StatItemLevelReq = 0x5c, StatNonClassSkill = 0x61, StatSingleSkill = 0x6b;

auto IsItem(const Unit* unit) noexcept -> bool {
	return unit != nullptr && At<uint32_t>(unit, UnitTypeAt) == UnitItem && At<const uint8_t*>(unit, UnitItemDataAt) != nullptr;
}

// The body's socket walk: the item's inventory, its first item, then each item's next
template <typename Visit>
auto ForEachFiller(Unit* item, Visit visit) noexcept -> void {
	const uint8_t* inventory = d2r::Engine<InventoryFn>(d2r::sig::UnitInventory)(item, __FILE__, __LINE__);
	if (inventory == nullptr || At<uint32_t>(inventory, 0) != InventoryMagic) {
		return;
	}
	for (Unit* filler = At<Unit*>(inventory, InventoryFirstAt); IsItem(filler);
	     filler = At<Unit*>(At<const uint8_t*>(filler, UnitItemDataAt), ItemNextAt)) {
		visit(filler);
	}
}

auto HasCrafted(Unit* item) noexcept -> bool {
	bool crafted = At<uint32_t>(At<const uint8_t*>(item, UnitItemDataAt), ItemQualityAt) == QualityCrafted;
	ForEachFiller(item, [&](Unit* filler) { crafted = crafted || HasCrafted(filler); });
	return crafted;
}

// An affix's requirement: its class level requirement for a player of its class, else its level requirement
auto AffixReq(const uint8_t* tables, uint32_t index, const Unit* player, bool* present) noexcept -> int32_t {
	*present = index != 0 && index <= At<uint64_t>(tables, TablesAffixCount);
	if (!*present) {
		return 0;
	}
	const uint8_t* row = At<const uint8_t*>(tables, TablesAffixes) + static_cast<uint64_t>(index - 1) * AffixSize;
	const uint8_t cls = row[AffixClass];
	return row[player != nullptr && cls != 0xff && At<uint32_t>(player, UnitClassAt) == cls ? AffixClassLevelReq : AffixLevelReq];
}

// The highest requirement of the item's skill stats (stat, layer = skill) in its full stat list, as the body binary-searches it
template <typename Req>
auto SkillStatReq(const uint8_t* list, int32_t stat, int32_t req, Req skillReq) noexcept -> int32_t {
	if (list == nullptr || At<int32_t>(list, StatListFlags) >= 0) {
		return req;
	}
	const uint8_t* stats = At<const uint8_t*>(list, StatListStats);
	const uint64_t count = At<uint64_t>(list, StatListCount);
	uint64_t lo = 0;
	for (uint64_t n = count; n != 0;) {
		const uint64_t half = n >> 1;
		if (At<uint32_t>(stats, static_cast<int>((lo + half) * StatEntrySize + 4)) < static_cast<uint32_t>(stat)) {
			lo += half + 1;
			n -= half + 1;
		} else {
			n = half;
		}
	}
	for (uint64_t i = lo; i < count && At<uint16_t>(stats, static_cast<int>(i * StatEntrySize + 4)) == stat; ++i) {
		const uint32_t skill = At<uint32_t>(stats, static_cast<int>(i * StatEntrySize));
		if (skill < 0x8000) {
			req = std::max(req, skillReq(static_cast<int32_t>(skill)));
		}
	}
	return req;
}

// D2RCore's level requirement, with or without the crafted bonus (and so with or without it on crafted fillers)
auto LevelReq(Unit* item, Unit* player, bool bonus) noexcept -> int32_t {
	if (!IsItem(item)) {
		return 0;
	}
	const uint8_t dataFlag = At<uint8_t>(item, UnitDataFlagAt);
	const uint8_t* tables = DataTables(dataFlag);
	if (tables == nullptr) {
		return 0;
	}
	const uint8_t* data = At<const uint8_t*>(item, UnitItemDataAt);
	const uint32_t quality = At<uint32_t>(data, ItemQualityAt);
	int32_t req = 0;
	if (quality == QualityMagic || quality == 6 || quality == QualityCrafted) {
		int32_t affixes = 0;
		for (int i = 0; i < (quality == QualityMagic ? 2 : 6); ++i) {
			bool present = false;
			req = std::max(req, AffixReq(tables, At<uint32_t>(data, ItemAffixAt[i]), player, &present));
			affixes += present ? 1 : 0;
		}
		if (quality == QualityCrafted) {
			// PD2 drops the bonus (#1866); D2R adds 10 + 3 per affix. Both keep D2R's cap below the max level.
			req = std::min(req + (bonus ? 10 + 3 * affixes : 0), g_maxLevel(dataFlag, 0) - 1);
		} else {
			bool present = false;
			req = std::max(req, AffixReq(tables, At<uint32_t>(data, ItemAutoAffixAt), player, &present));
		}
	} else if (quality == QualityUnique || quality == QualitySet) {
		const uint32_t file = At<uint32_t>(data, ItemFileIndexAt);
		const bool unique = quality == QualityUnique;
		if (file < At<uint64_t>(tables, unique ? TablesUniqueCount : TablesSetCount) &&
		    (!unique || player == nullptr || At<uint8_t>(player, UnitDataFlagAt) != 1 || At<int16_t>(data, ItemUniqueFlagAt) != 0)) {
			const uint8_t* row = At<const uint8_t*>(tables, unique ? TablesUniques : TablesSets) +
			                     static_cast<uint64_t>(file) * (unique ? UniqueSize : SetSize);
			req = std::max<int16_t>(At<int16_t>(row, unique ? UniqueLevelReq : SetLevelReq), 0);
		}
	}
	const uint32_t cls = At<uint32_t>(item, UnitClassAt);
	if (cls < At<uint64_t>(tables, TablesItemCount)) {
		req = std::max<int32_t>(req, At<const uint8_t*>(tables, TablesItems)[static_cast<uint64_t>(cls) * ItemsSize + ItemsLevelReq]);
	}
	ForEachFiller(item, [&](Unit* filler) { req = std::max(req, LevelReq(filler, player, bonus)); });
	const uint8_t* list = At<const uint8_t*>(item, UnitStatsAt);
	req = SkillStatReq(list, StatSingleSkill, req, [&](int32_t skill) {
		const uint8_t* row = d2r::api.getSkillRecord(dataFlag, skill);
		return row != nullptr ? static_cast<int32_t>(At<int16_t>(row, SkillReqLevel)) : 0;
	});
	req = SkillStatReq(list, StatNonClassSkill, req, [&](int32_t skill) {
		const uint8_t* row = d2r::api.getSkillRecord(dataFlag, skill);
		if (row == nullptr) {
			return 0;
		}
		const uint8_t skillClass = row[SkillCharClass];
		const bool own = player != nullptr && skillClass <= 7 && At<uint32_t>(player, UnitTypeAt) == 0 &&
		                 At<uint8_t>(player, UnitClassAt) == skillClass;  // the body compares the byte
		return At<int16_t>(row, SkillReqLevel) + (own ? 0 : 6);  // another class's skill needs 6 more levels
	});
	const int32_t raised = StatOf(item, StatItemLevelReq, 0) + req;
	const int32_t total = std::max(raised, 0);
	if (player == nullptr) {
		return total;
	}
	// The player's requirement percent (D2RCore's call: (player, item, 0, 7)), with the body's overflow branches
	const int32_t percent = d2r::Engine<MasteryFn>(d2r::sig::MasteryBonus)(player, item, 0, 7);
	int32_t extra = 0;
	if (raised >= 0x100001) {
		extra = static_cast<int32_t>(static_cast<uint32_t>(percent) * (static_cast<uint32_t>(total) / 100));
	} else if (percent >= 0x10001) {
		extra = static_cast<int32_t>((static_cast<uint32_t>(percent) / 100) * static_cast<uint32_t>(total));
	} else {
		extra = static_cast<int32_t>(static_cast<uint32_t>(percent) * static_cast<uint32_t>(total)) / 100;
	}
	return total + extra;
}

auto CraftedLevelReq(Unit* item, Unit* player) noexcept -> int32_t {
	const int32_t native = g_levelReqNative(item, player);
	if (!IsItem(item) || !HasCrafted(item)) {
		return native;
	}
	if (LevelReq(item, player, true) != native) {  // our model of D2RCore's body is off for this item: keep its answer
		if (g_levelReqMismatch.fetch_add(1, std::memory_order_relaxed) == 0) {
			plog::Warn("crafted level requirement: recompute differs from D2RCore (%d), its value kept", native);
		}
		return native;
	}
	return LevelReq(item, player, false);
}

}  // namespace

auto PatchCraftedLevelReq(const D2RL::PluginContext* context) noexcept -> bool {
	uint64_t check = 0, ui = 0, maxLevel = 0;
	if (sigscan::ScanUnique(context->exeBase, ReqCheckCall, ReqCheckCallAt, &check) != 1 ||
	    sigscan::ScanUnique(context->exeBase, UiWrapperCall, UiWrapperCallAt, &ui) != 1 ||
	    sigscan::ScanUnique(context->exeBase, MaxLevelEntry, 0, &maxLevel) != 1) {
		return false;
	}
	const auto target = [](uint64_t at) { return at + 5 + *reinterpret_cast<const int32_t*>(at + 1); };
	const uint64_t checkSite = context->exeBase + check;
	const uint64_t thunk = target(checkSite);
	const uint64_t wrapper = target(context->exeBase + ui);  // 0x371aa0: `jmp thunk`
	const auto* t = reinterpret_cast<const uint8_t*>(thunk);
	if (*reinterpret_cast<const uint8_t*>(checkSite) != 0xe8 || *reinterpret_cast<const uint8_t*>(wrapper) != 0xe9 ||
	    target(wrapper) != thunk || t[0] != 0xff || t[1] != 0x25) {
		return false;
	}
	g_levelReqNative = *reinterpret_cast<const LevelReqFn*>(thunk + 6 + *reinterpret_cast<const int32_t*>(thunk + 2));
	g_maxLevel = reinterpret_cast<MaxLevelFn>(context->exeBase + maxLevel);
	if (g_levelReqNative == nullptr) {
		return false;
	}
	uint8_t* const relay = AllocateRelay(context->exeBase);
	if (relay == nullptr) {
		return false;
	}
	const uint64_t entry = reinterpret_cast<uint64_t>(&CraftedLevelReq);
	static constexpr uint8_t Jump[6] = {0xff, 0x25, 0, 0, 0, 0};  // jmp [rip+0]; &CraftedLevelReq
	std::memcpy(relay, Jump, sizeof(Jump));
	std::memcpy(relay + sizeof(Jump), &entry, sizeof(entry));
	const uint64_t sites[2] = {checkSite, wrapper};
	uint8_t stock[2][5];
	uint8_t bytes[2][5];
	D2RL::Mutations::BytePatchRequest requests[2] {};
	bool fits = true;
	for (int i = 0; i < 2; ++i) {
		std::memcpy(stock[i], reinterpret_cast<const void*>(sites[i]), 5);
		const int64_t reach = static_cast<int64_t>(reinterpret_cast<uint64_t>(relay)) - static_cast<int64_t>(sites[i] + 5);
		const int32_t rel = static_cast<int32_t>(reach);
		fits = fits && reach == rel;
		bytes[i][0] = stock[i][0];  // the call stays a call, the wrapper's jmp a jmp
		std::memcpy(bytes[i] + 1, &rel, 4);
		requests[i] = {.structSize = D2RL::Mutations::BytePatchRequestSize,
		               .rva = sites[i] - context->exeBase,
		               .expected = stock[i],
		               .expectedSize = 5,
		               .bytes = bytes[i],
		               .size = 5};
	}
	DWORD old = 0;
	if (!fits || VirtualProtect(relay, 0x1000, PAGE_EXECUTE_READ, &old) == 0) {
		VirtualFree(relay, 0, MEM_RELEASE);
		return false;
	}
	if (!PatchBytesTogether(context, requests, 2)) {  // the page stays: a failed commit may not have restored both sites
		return false;
	}
	plog::Info("crafted level requirement: no +10 +3 per affix bonus (check +0x%llx, wrapper +0x%llx)",
	           static_cast<unsigned long long>(check), static_cast<unsigned long long>(wrapper - context->exeBase));
	return true;
}

// Item rules (item/registry.h): the order numbers keep InstallItemRules' earlier call order.
static void InstallItemCraftedLevelReq(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	rule(PatchCraftedLevelReq(context), "crafted level requirement", " FAILED: D2R's +10 +3 per affix stays (signature, thunk or relay)");
}
PD2R_ITEM_RULE(InstallItemCraftedLevelReq, 140)
