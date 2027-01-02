// royal_fire
#include "common.h"
#include "lucion_fx.h"
#include "royal_fire_seeds.h"
#include "part_registry.h"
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
#include "../core-events/arena_spots.h"

#include <D2RLPlugin/mutations.h>
#include <D2RLPlugin/lifecycle.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <span>

using namespace pd2r::skills;

namespace {

// --- Royal Fire (PD2 srvdofunc 143 -> router 190, cltdofunc 83 -> 123) -----------------------------------------------
// Read from ProjectDiablo.dll: srvdo 143 at 0x103b0df0, cltdo 83 at 0x103ab070; for other skills both fall back to
// vanilla 143 / 83, which D2R keeps in those slots. A ring of srvmissilea (cltmissilea) at every calc1-th of D2's 64
// directions (1.13c D2Game 0x93d60, D2Client 0x40f00, flags 3), from the caster, or for LucionControl from a spot in
// Lucion's arena drawn from its cast sequence (0x103805f0 at unit +0xcc). PD2 steps one on each side per cast; a client
// that missed a cast (a death or a late join) drew almost every later ring in the wrong place, so here only the server
// steps it and sends each client the ring it made (#4005), as Lucion's Nova and Punish do (#3283).
constexpr int32_t RadamentBossRoyalFire = 637, LucionRoyalFire = 643;  // merged ids

constexpr int32_t LucionControl = 1130;                                // PD2 1113 (0x459), merged id

RoyalFireSeeds g_royalSeeds;

auto IsController(Unit* unit) noexcept -> bool {
	return At<int32_t>(unit, d2r::rva::UnitType) == d2r::rva::UnitMonster && At<int32_t>(unit, d2r::rva::UnitClassId) == LucionControl;
}

// The controller's ring centre (x, y) in the arena; other casters cast from where they stand. The ring lies in the
// 40 x 40 square around the arena's `centre` spot (#962, arenaspots.txt), so it follows the arena wherever Cartographer
// builds it. No arena means no ring: nothing is invented.
auto RoyalFireCentre(Unit* unit, int32_t* x, int32_t* y) noexcept -> bool {
	using namespace d2r::rva;
	if (!IsController(unit)) {
		return d2r::UnitXY(unit, x, y);
	}
	placements::Spot c{};
	if (!ArenaSpotOf("lucion", "centre", &c)) {
		return false;
	}
	const uint32_t id = At<uint32_t>(unit, UnitIdField);
	const uint32_t seed = g_royalSeeds.Next(RoyalFireSeeds::Side::Server, id);
	*x = static_cast<int32_t>(c.x - 0x14 + (seed + 0xd) % 0x28);
	*y = static_cast<int32_t>(c.y - 0x14 + (seed + 0x13) % 0x28);
	return true;
}

auto SrvDoRoyalFire(Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> int64_t {
	using namespace d2r::rva;
	const uint32_t dataFlag = d2r::DataFlag(game);
	const uint8_t* skill = d2r::api.getSkillRecord(dataFlag, skillId);
	if (skill == nullptr) {
		return 0;
	}
	const int32_t missile = At<int16_t>(skill, SkSrvMissileA);
	int32_t x = 0, y = 0;
	if (!d2r::ValidMissile(dataFlag, missile) || !RoyalFireCentre(unit, &x, &y)) {
		return 0;
	}
	const int32_t step = d2r::EvalCalc(game, unit, skill, SkCalc1, skillId, level);
	if (step <= 0) {
		return 0;  // PD2 would loop forever
	}
	d2r::MissileParams params = SkillMissileParams(unit, MissileAtXY | MissileAimOffset, missile, x, y, skillId, level);
	pd2::lucion::Cast cast {0, At<uint32_t>(unit, UnitIdField), x, y, level, pd2::lucion::Wave::RoyalFire, 64, 0};
	int32_t dir = 0;
	RingStep(step, [&](int32_t dx, int32_t dy) {
		params.targetX = dx;
		params.targetY = dy;
		const bool made = d2r::api.createMissile(game, &params) != nullptr;
		cast.created |= made ? uint64_t {1} << dir : 0;
		dir += step;
		return made;
	});
	if (IsController(unit)) {
		pd2::lucion::deliver(game, cast);
	}
	return 1;
}


auto CltDoRoyalFire(Unit* unit, int32_t skillId, int32_t level) noexcept -> int32_t {
	using namespace d2r::rva;
	if (unit == nullptr) {
		return 0;
	}
	if (IsController(unit)) {
		return 1;  // drawn from the server's cast (pd2::lucion::draw)
	}
	const uint32_t dataFlag = d2r::api.unitDataFlag(unit);
	const uint8_t* skill = d2r::api.getSkillRecord(dataFlag, skillId);
	if (skill == nullptr) {
		return 0;
	}
	const int32_t missile = At<int16_t>(skill, SkCltMissileA);
	int32_t x = 0, y = 0;
	if (!d2r::ValidMissile(dataFlag, missile) || !d2r::UnitXY(unit, &x, &y)) {
		return 0;
	}
	const int32_t step = d2r::api.evalSkillCalc(dataFlag, unit, At<int32_t>(skill, SkCalc1), skillId, level);
	if (step <= 0) {
		return 0;
	}
	d2r::MissileParams params = SkillMissileParams(unit, MissileAtXY | MissileAimOffset, missile, x, y, skillId, level);
	const int32_t created = RingStep(step, [&](int32_t dx, int32_t dy) {
		params.targetX = dx;
		params.targetY = dy;
		return d2r::api.clientCreateMissile(&params, 0) != nullptr;
	});
	return 1;
}

// --- Death novas (PD2 srvdofunc 169 -> router 190, cltdofunc 105 -> 125) ---------------------------------------------
// Read from ProjectDiablo.dll: srvdo 169 at 0x103b2bc0, cltdo 105 at 0x103ab880 (#480). Each
// half creates one srvmissilea at the caster (flags 1, no target); the client half reads srvmissilea too, not
// cltmissilea, so NihlathakMapDeath (no srvmissilea) draws nothing, as in PD2.

}  // namespace

auto InstallRoyalFireReset(const D2RL::PluginContext* context, char* report, size_t size) noexcept -> bool {
	const D2RL::LifecycleService* lifecycle = nullptr;
	const auto listener = g_royalSeeds.Listener();
	D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
	if (context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize) ||
	    lifecycle->registerGameplayEventListener(context, &listener, &handle) != D2RL::Lifecycle::Result::Success) {
		std::snprintf(report, size, "FAILED (Royal Fire game leave listener unavailable)");
		return false;
	}
	std::snprintf(report, size, "Royal Fire sequences reset on game leave");
	return true;
}

PD2R_RULE(InstallRoyalFireReset, 570)
PD2R_SLOT(38, CltDo, 123, static_cast<CltDoFn>(CltDoRoyalFire), "royal fire")
PD2R_ROUTE(18, RadamentBossRoyalFire, SrvDoRoyalFire)
PD2R_ROUTE(19, LucionRoyalFire, SrvDoRoyalFire)

namespace {

parts::PartReg g_arenaPart(30, "arena", parts::Reported<InstallArenaSpots>);  // Royal Fire reads the arena centre (#962)

}  // namespace
