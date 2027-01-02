// walls
#include "common.h"
#include "registry.h"
#include "royal_fire_seeds.h"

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

#include <D2RLPlugin/lifecycle.h>
#include <D2RLPlugin/mutations.h>

#define NOMINMAX
#include <windows.h>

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

// --- Firestorm and the wall makers (PD2 srvdofunc 166 -> router 190, cltdofunc 119) ------------------------------
// Read from ProjectDiablo.dll: srvdo 166 at 0x103b29d0, cltdo 119 at 0x103acb70, their maker callback 0x1036f220
// (docs/research/skills/druid-w22.md). calc1 makers of srvmissilea (the client reads it too), all from the caster to the
// target, each with the maker callback; D2R's Firestorm (srvdo 117) sends its first maker without it and DiabWall's
// (srvdo 102) skips the path one time in five.
constexpr int32_t DiabWall = 197, Firestorm = 225, FingermageBossDiabWall = 473, UberDiabWall = 502,
                  KanemithFirestorm = 632;  // merged ids

// The makers' seeds (#4004). A maker walks a path drawn from its seed, and the client makes its own, so both sides need the
// same seed or the flames are drawn away from the ground that burns. PD2 seeds each maker from a counter on the caster
// (+0xcc, bumped per maker by 0x103805f0), one on the server's unit and one on the client's, so the two agree while both
// have run the same casts. A cast that only one side ran (cut off by a hit, out of the client's sight, before it joined)
// would leave that Druid's flames apart for the rest of the game, so here the counter starts over after SeedPause without
// a cast, which both sides see (#4070). It steps once per cast and maker i takes i more, as in D2R's own Firestorm, so a
// client that counts other makers than the server still draws the ones both have in the same place. D2R's own Firestorm
// makes flame 1 without the callback (93847: server call to 0x4333f0 at 0x576a6f, client 0x213f50) and gives flames 2, 3
// and 4 the arguments 0, 1 and 2 on both sides (0x576b65, 0x2b1de2).
RoyalFireSeeds g_makerSeeds;
constexpr uint64_t SeedPause = 2000;  // ms: longer than the time between two casts in a row
// shortcut: the four monster walls keep one game-wide counter. Their client half is D2R's cltdo 58, which seeds by the
// flame's number, so no counter here can match it. Upgrade together with a client half of our own.
std::atomic<int32_t> g_monsterSeeds {0};

auto MonsterWall(int32_t skillId) noexcept -> bool {
	return skillId == DiabWall || skillId == UberDiabWall || skillId == FingermageBossDiabWall || skillId == KanemithFirestorm;
}

}  // namespace

namespace pd2r::skills {

// Callback 1 (93847: 0x3b75c0) seeds the maker with its argument plus the path's target X, which is targetX (one more for a
// cast at the caster's own feet: 0x5378a8, client 0x1b80c5). Taken off here, the seed is the caster's counter, also when the
// two sides see the target a step apart.
auto MakerArg(Unit* caster, bool client, int32_t skillId, int32_t tx, int32_t makers) noexcept -> uint32_t {
	if (MonsterWall(skillId)) {
		return static_cast<uint32_t>(g_monsterSeeds.fetch_add(makers));
	}
	// a player and a monster can share an id, and only the player's makers are ours on the client: the type tells them apart,
	// above the 20 bits the first seed takes
	const uint32_t key = At<uint32_t>(caster, d2r::rva::UnitIdField) ^ (At<uint32_t>(caster, d2r::rva::UnitType) << 28);
	const uint32_t seed = g_makerSeeds.Next(client ? RoyalFireSeeds::Side::Client : RoyalFireSeeds::Side::Server, key,
	                                        GetTickCount64(), SeedPause);
	return seed - static_cast<uint32_t>(tx);
}

}  // namespace pd2r::skills

namespace {

auto SrvDoWall(Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> int64_t {
	const uint32_t dataFlag = d2r::DataFlag(game);
	const uint8_t* skill = d2r::api.getSkillRecord(dataFlag, skillId);
	if (skill == nullptr) {
		return 0;
	}
	const int32_t missile = At<int16_t>(skill, d2r::rva::SkSrvMissileA);
	int32_t tx = 0, ty = 0;
	if (!d2r::ValidMissile(dataFlag, missile) ||
	    d2r::api.skillTargetXY(game, unit, &tx, &ty) == 0) {
		return 0;
	}
	d2r::api.setUnitSkillFlag(unit, 1);
	const int32_t count = d2r::EvalCalc(game, unit, skill, d2r::rva::SkCalc1, skillId, level);
	const int32_t created = Walls(unit, false, missile, count, skillId, level, tx, ty, [&](d2r::MissileParams* p) {
		return d2r::api.createMissile(game, p) != nullptr;
	});
	return 1;
}


auto CltDoWall(Unit* unit, int32_t skillId, int32_t level) noexcept -> int32_t {
	if (unit == nullptr) {
		return 0;
	}
	const uint32_t dataFlag = d2r::api.unitDataFlag(unit);
	const uint8_t* skill = d2r::api.getSkillRecord(dataFlag, skillId);
	if (skill == nullptr) {
		return 0;
	}
	const int32_t missile = At<int16_t>(skill, d2r::rva::SkSrvMissileA);
	int32_t tx = 0, ty = 0;
	if (!d2r::ValidMissile(dataFlag, missile) ||
	    d2r::api.clientSkillTargetXY(unit, &tx, &ty) == 0) {
		return 0;
	}
	d2r::api.setUnitSkillFlag(unit, 1);
	const int32_t count =
		d2r::api.evalSkillCalc(dataFlag, unit, At<int32_t>(skill, d2r::rva::SkCalc1), skillId, level);
	const int32_t created = Walls(unit, true, missile, count, skillId, level, tx, ty, [](d2r::MissileParams* p) {
		return d2r::api.clientCreateMissile(p, 0) != nullptr;
	});
	return 1;
}

// --- Fire Claws (PD2 srvdofunc 175, cltdofunc 110; docs/research/skills/druid-w24.md) ------------------------------------
// Read from ProjectDiablo.dll: srvdo 175 at 0x103b3ad0, cltdo 110 at 0x103abbd0. A claw hit on the skill's target
// unit, then calc2 makers of srvmissilea (the client: cltmissilea, aimed at the target unit) with Firestorm's maker
// callback. The hit is D2R's Fire Claws hit: its start (srvst 58, kept as data) rolls and queues it with the skill's
// fire damage and srvdo 2 applies it; PD2 puts the fire on its start's buff (srvst 79) and rolls the hit here.

}  // namespace

PD2R_SLOT(40, CltDo, 119, static_cast<CltDoFn>(CltDoWall), "wall")
PD2R_ROUTE(41, Firestorm, SrvDoWall)
PD2R_ROUTE(42, DiabWall, SrvDoWall)
PD2R_ROUTE(43, UberDiabWall, SrvDoWall)
PD2R_ROUTE(44, FingermageBossDiabWall, SrvDoWall)
PD2R_ROUTE(45, KanemithFirestorm, SrvDoWall)

// Both sequences belong to the game that is left: the next game's units reuse the ids.
auto InstallMakerSeedReset(const D2RL::PluginContext* context, char* report, size_t size) noexcept -> bool {
	const D2RL::LifecycleService* lifecycle = nullptr;
	const auto listener = g_makerSeeds.Listener();
	D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
	if (context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize) ||
	    lifecycle->registerGameplayEventListener(context, &listener, &handle) != D2RL::Lifecycle::Result::Success) {
		std::snprintf(report, size, "FAILED (Firestorm game leave listener unavailable)");
		return false;
	}
	std::snprintf(report, size, "Firestorm sequences reset on game leave");
	return true;
}

PD2R_RULE(InstallMakerSeedReset, 850)
