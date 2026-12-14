// Mercenary XP: the merc keeps the full XP of its owner's kills, as in PD2 (#3383); the rule is plugin/common/merc_xp.h.
//
// D2R's kill-XP award 0x44a3b0 finds the killer's (or killing pet's owner's) mercenary, runs the XP function 0x44ece0
// for it (0x7fffff cap, 0 at max level, level factor, experience.txt ratio, stat 85), then scales the result by 86/256
// unless the merc made the kill, and hands it to the hireling gain 0x44f480. PD2's award 0x10373d70 has no such step.
// No SDK service reaches the award: one byte patch turns the je over the scale into a jmp. The XP function, the
// hireling gain (merc below the player's level, max level) and every other recipient are untouched.
#include "common.h"
#include "merc_xp.h"
#include "registry.h"

#include "log.h"
#include "sig.h"

#include <cstdio>
#include <cstring>

namespace mx = pd2::merc_xp;

auto InstallMercXp(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	uint64_t rva = 0;
	static constexpr uint8_t Stock[] = {mx::Stock};
	static constexpr uint8_t Pd2[] = {mx::Pd2};
	const bool on = sigscan::ScanUnique(context->exeBase, mx::Share, mx::JumpAt, &rva) == 1 &&
	                context->PatchBytes(rva, Stock, sizeof(Stock), Pd2, sizeof(Pd2));
	plog::Info("merc-xp: pd2 full share %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; merc-xp: pd2 full share %s", on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallMercXp, 660)
