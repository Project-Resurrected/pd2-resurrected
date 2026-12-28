// Clay Golem's slow leaves the prime evils alone, as PD2's other slows do (#3988).
//
// A monster that strikes a Clay Golem is slowed by the golem's aura event 27. PD2 writes its own function (ProjectDiablo.dll
// 0x10347300 in PD2.gpr, 0x10347310 installed) over 1.13c's, as it does for the other slow event, item Slow's 19, which
// returns 0 on a monster with monstats `primeevil` (D2Common #10278) and else runs vanilla (#2004). That 27 has the same
// test is inferred from 19 and Slow Missiles (#2219), not read.
// D2R's event 27 (3.4 0x55b6a0) reads the golem's item_slow, caps it by the striker's type and asks NewStateList, its one
// call of it (0x55b760), for state `slowed`; without a list it returns 0 and sets nothing. That call is redirected and a
// prime evil gets no list. No SDK service runs a skill's aura event.
#include "common.h"
#include "registry.h"

#include "../item_rules.h"  // RedirectCall
#include "log.h"

#include <cstdio>
#include <cstring>

namespace {

using d2r::At;
using d2r::Unit;

using NewListFn = void* (*)(d2r::StateListRequest*) noexcept;
NewListFn g_newList = nullptr;

// The caps for a unique (50) and any other monster (90), the request's fields, then the call. Item Slow's event 19 has more
// caps in between, so its copy of the end does not match.
constexpr const char* SlowListCall =
    "bb 32 00 00 00 84 c0 75 05 bb 5a 00 00 00 66 0f 6f 05 ?? ?? ?? ?? 48 8d 4c 24 30 3b fb 48 89 6c 24 30 48 89 74 24 38 "
    "0f 4c df c7 44 24 54 18 00 00 00 f7 db 45 33 ff 89 5c 24 50 4c 89 7c 24 58 f3 0f 7f 44 24 40 e8 ?? ?? ?? ??";
constexpr uint32_t SlowListCallAt = 70;

// request->unit is the monster (or player) that struck the golem
auto SlowList(d2r::StateListRequest* request) noexcept -> void* {
	using namespace d2r::rva;
	Unit* striker = request->unit;
	if (At<int32_t>(striker, UnitType) == UnitMonster) {
		const auto* record = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::MonStatsRecord)(
		    d2r::api.unitDataFlag(striker), At<int32_t>(striker, UnitClassId));
		if (record != nullptr && (At<uint32_t>(record, MonFlags) & MonPrimeEvil) != 0) {
			return nullptr;
		}
	}
	return g_newList(request);
}

}  // namespace

auto InstallClayGolemSlow(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const bool on = d2r::sig::MonStatsRecord.state == sigscan::State::Ok && d2r::api.unitDataFlag != nullptr &&
	                RedirectCall(context, SlowListCall, SlowListCallAt, reinterpret_cast<uint64_t>(&SlowList),
	                             reinterpret_cast<uint64_t*>(&g_newList));
	plog::Info("clay-golem-slow: skip prime evils %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; clay-golem-slow: skip prime evils %s", on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallClayGolemSlow, 800)
