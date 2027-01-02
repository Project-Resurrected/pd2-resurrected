// Three thinks roll for resurrection when they find a corpse: Fallen Shaman and GreaterMummy (unravelers) with Skill1,
// FetishShaman with Skill3. Map rows leave that slot empty (-1: fallenshamanmap, unraveler3Spider, fetishshamanmap),
// which the native cast check asserts on before returning false. Answer false for an empty slot without the lookup,
// whichever think asks (#3053, #4058), so it goes on to its normal attack decisions.
#include "registry.h"

#include "log.h"
#include "pd2_engine.h"
#include "sig.h"

#include <cstdio>
#include <cstring>

namespace {

constexpr char ResurrectionCall[] =
    "44 0f bf 85 c4 01 00 00 4d 8b cf 44 89 6c 24 28 48 8b d7 48 8b ce 44 89 6c 24 20 "
    "e8 ?? ?? ?? ?? 85 c0 74 25 44 0f bf 85 c4 01 00 00";
constexpr int ReturnOffset = 32;
constexpr uint8_t CastCheckEntry[] = {
    0x48, 0x89, 0x5c, 0x24, 0x10, 0x48, 0x89, 0x6c, 0x24, 0x20, 0x56, 0x57, 0x41, 0x54,
};

using CastCheck = int32_t (*)(d2r::Game*, d2r::Unit*, int32_t, d2r::Unit*, int32_t, int32_t) noexcept;
CastCheck g_castCheck = nullptr;

auto CheckCast(d2r::Game* game, d2r::Unit* caster, int32_t skill, d2r::Unit* target, int32_t x, int32_t y) noexcept
    -> int32_t {
	if (skill == -1) {
		return 0;
	}
	return g_castCheck(game, caster, skill, target, x, y);
}

}  // namespace

auto InstallShamanResurrection(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	uint64_t returnRva = 0;
	const int matches = sigscan::ScanUnique(context->exeBase, ResurrectionCall, ReturnOffset, &returnRva);
	bool installed = false;
	if (matches == 1) {
		int32_t displacement;
		std::memcpy(&displacement,
		            reinterpret_cast<const void*>(context->exeBase + returnRva - sizeof(displacement)),
		            sizeof(displacement));
		// The SDK exposes skill records, but no service intercepts native AI cast checks.
		installed = context->InstallInlineHook(returnRva + displacement, CastCheckEntry, sizeof(CastCheckEntry),
		                                       CheckCast, &g_castCheck);
	}
	plog::Info("shaman resurrection guard: %s (call-site matches %d)", installed ? "on" : "off", matches);
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; shaman resurrection guard%s", installed ? "" : " off");
	}
	return installed;
}

PD2R_RULE(InstallShamanResurrection, 550)
