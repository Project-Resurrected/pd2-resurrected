// Mercenary XP from kills as in PD2 (#3383); the rules are plugin/common/merc_xp.h and level_xp.h's RouteFor.
//
// D2R's kill-XP award 0x44a3b0 finds the killer's (or killing pet's owner's) mercenary, runs the XP function 0x44ece0
// for it, scales the result by 86/256 unless the merc made the kill, and hands it to the hireling gain 0x44f480, which
// refuses only when the merc is at or above the player's level, so one big kill can lift it past the player.
// PD2's award 0x10373d70 has no 86/256 step and caps the gain (0x10373ca0) so the merc stays below the XP of the
// player's level + 1. No SDK service reaches the award, so two MutationService patches in it:
//   - the gain call at +0x1b5 goes through Gain, which applies PD2's cap and calls 0x44f480 (RedirectCall);
//   - the je over the 86/256 step becomes a jmp, only once the cap is on.
// The XP function's level factor is skipped for hirelings in level_xp.cpp. Every other caller of 0x44f480 (the
// generic XP grant 0x44a730) and every other recipient are untouched.
#include "../item_rules.h"
#include "common.h"
#include "merc_xp.h"
#include "registry.h"

#include "log.h"
#include "sig.h"

#include <cstdio>
#include <cstring>

namespace {

namespace mx = pd2::merc_xp;

using GainFn = uint64_t (*)(void*, void*, void*, int32_t, int32_t) noexcept;
using UnitIdFn = uint32_t (*)(void*, const char*, int32_t) noexcept;
using PetFn = const uint8_t* (*)(void*, uint32_t) noexcept;
using RowFn = const uint8_t* (*)(int32_t, int32_t, int32_t, int32_t) noexcept;
using StatFn = int32_t (*)(void*, int32_t, int32_t) noexcept;
using MaxLevelFn = int32_t (*)(int32_t, int32_t) noexcept;

uint64_t g_gain = 0;
UnitIdFn g_unitId = nullptr;
PetFn g_pet = nullptr;
RowFn g_row = nullptr;
StatFn g_stat = nullptr;
MaxLevelFn g_maxLevel = nullptr;

auto CallTarget(uint64_t at) noexcept -> uint64_t {
	int32_t rel = 0;
	std::memcpy(&rel, reinterpret_cast<const void*>(at + 1), 4);
	return at + 5 + static_cast<int64_t>(rel);
}

// The award's call to 0x44f480: rcx game, rdx player, r8 merc, r9d merc level, [rsp+0x20] xp.
auto Gain(void* game, void* player, void* merc, int32_t mercLevel, int32_t xp) noexcept -> uint64_t {
	const int32_t expansion = *(static_cast<const uint8_t*>(game) + mx::GameExpansion);
	const uint8_t* pet = g_pet(player, g_unitId(merc, nullptr, 0));  // the id call reads only the unit when it is set
	const uint8_t* row = nullptr;
	if (pet != nullptr) {
		int32_t hireling = 0;
		std::memcpy(&hireling, pet + mx::PetHireling, 4);
		row = g_row(expansion, expansion != 1 ? 1 : 0, hireling, mercLevel);
	}
	int32_t perLevel = -1;
	if (row != nullptr) {
		std::memcpy(&perLevel, row + mx::RowExpPerLevel, 4);
	}
	const int32_t capped = mx::CappedGain(xp, g_stat(player, mx::StatLevel, 0), g_maxLevel(expansion, 0), perLevel,
	                                      g_stat(merc, mx::StatExperience, 0));
	return reinterpret_cast<GainFn>(g_gain)(game, player, merc, mercLevel, capped);
}

}  // namespace

auto InstallMercXp(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const uint64_t base = context->exeBase;
	uint64_t gainFn = 0;
	uint64_t gainCall = 0;
	const bool found = sigscan::ScanUnique(base, mx::GainFn, 0, &gainFn) == 1 &&
	                   sigscan::ScanUnique(base, mx::GainCall, static_cast<int>(mx::GainCallAt), &gainCall) == 1 &&
	                   CallTarget(base + gainCall) == base + gainFn;
	if (found) {
		g_unitId = reinterpret_cast<UnitIdFn>(CallTarget(base + gainFn + mx::UnitIdCall));
		g_pet = reinterpret_cast<PetFn>(CallTarget(base + gainFn + mx::PetCall));
		g_row = reinterpret_cast<RowFn>(CallTarget(base + gainFn + mx::RowCall));
		g_stat = reinterpret_cast<StatFn>(CallTarget(base + gainFn + mx::StatCall));
		g_maxLevel = reinterpret_cast<MaxLevelFn>(CallTarget(base + gainFn + mx::MaxLevelCall));
	}
	// The cap first: alone it only limits the stock share; the full share never runs without it.
	const bool cap = found && RedirectCall(context, mx::GainCall, mx::GainCallAt, reinterpret_cast<uint64_t>(&Gain), &g_gain);
	uint64_t rva = 0;
	static constexpr uint8_t Stock[] = {mx::Stock};
	static constexpr uint8_t Pd2[] = {mx::Pd2};
	const bool on = cap && sigscan::ScanUnique(base, mx::Share, mx::JumpAt, &rva) == 1 &&
	                context->PatchBytes(rva, Stock, sizeof(Stock), Pd2, sizeof(Pd2));
	plog::Info("merc-xp: pd2 cap %s, full share %s", cap ? "on" : "FAILED", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; merc-xp: pd2 cap %s, full share %s", cap ? "on" : "FAILED",
		              on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallMercXp, 660)
