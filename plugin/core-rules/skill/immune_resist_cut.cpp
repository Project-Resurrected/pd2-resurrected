// Curses and auras cut the resists of an immune monster by half, as in PD2, not by a fifth (#3919).
//
// 1.13c D2Game +0x4e230 (game, target, stat, value) gives the value a curse or an aura puts on one target. A resist cut
// (stats 36, 37, 39, 41, 43, 45) on a monster immune to it is a fifth. PD2 points its three calls, +0x502bf and +0x503a0
// in the curse function and +0x9a2a0 in the auras' stat pass, to 0x1036df80 (0x1036df10 in PD2.gpr), which halves it.
// D2R has the same function (3.4 0x55bfb0, CurseStatValue) and the same three calls: 0x55a86b and 0x55aae5 in the curse
// function 0x55a7e0, 0x561b5b in the aura pass 0x5616f0. Only those are redirected: the function's other callers are
// D2R's own (the Warlock's Apocalypse, 0x51e4b0) and keep the fifth. No SDK service gives this value.
#include "common.h"
#include "registry.h"

#include "../item_rules.h"  // RedirectCall
#include "log.h"

#include <cstdio>
#include <cstring>

namespace pd2r::skills {

// D2R's function says whether the cut meets an immune monster (its base resist 100 or more, mercenaries aside): only then
// is its answer not the value itself.
auto TargetStatValue(Game* game, Unit* target, int32_t stat, int32_t value) noexcept -> int32_t {
	const int32_t stock =
		d2r::Engine<int32_t (*)(Game*, Unit*, int32_t, int32_t) noexcept>(d2r::sig::CurseStatValue)(game, target, stat, value);
	return stock == value ? value : value / 2;
}

}  // namespace pd2r::skills

namespace {

struct Site {
	const char* pattern;
	uint32_t callAt;
};
constexpr Site Sites[] = {
	{"44 8b 4e 40 48 8b d7 48 8b 0e e8 ?? ?? ?? ?? 8b d8 85 c0 74", 10},                       // a curse's aurastat1
	{"44 8b 4b 18 48 8b d7 48 8b 0e e8 ?? ?? ?? ?? 85 c0 74 ?? 44 8b 03 44 8b c8", 10},       // its aurastat2-6
	{"45 8b cf 44 8b c7 e8 ?? ?? ?? ?? 8b d8 85 c0 0f 84 ?? ?? ?? ?? 48 8b 0e 8b d7", 6},     // an aura's aurastat1-6
};

}  // namespace

auto InstallImmuneResistCut(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const auto entry = reinterpret_cast<uint64_t>(&pd2r::skills::TargetStatValue);
	bool on = d2r::sig::CurseStatValue.state == sigscan::State::Ok;
	for (const Site& site : Sites) {
		uint64_t stock = 0;
		on = on && RedirectCall(context, site.pattern, site.callAt, entry, &stock) && stock == d2r::sig::CurseStatValue.address;
	}
	plog::Info("immune-resist-cut: curses and auras cut an immune monster's resists by half %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; immune-resist-cut: curses and auras cut an immune monster's resists by half %s",
		              on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallImmuneResistCut, 780)
