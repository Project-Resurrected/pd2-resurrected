// The Treasure Fallen's drops (#1153, docs/research/map-events-audit.md section 5). PD2's Fallen think (0x1035a3c0) drops
// the monster's treasure class once for each 10% of life lost while it is hit (n counts them), and its death step
// (0x10378d10) drops the rest, 9 - n times, so the stock death drop makes it 10 rolls in all. D2R does neither: one roll.
//
// Think: class 962 (treasurefallenMap) on monai row 6 runs the per-10% drop, then walks away from players (#2218).
// n lives in the game's own counters, per unit (maps/treasure_fallen_count.h). Death: a monster-death listener drops
// 9 - n more and clears it. A level left by everybody makes its Fallen again with no n, so the game also counts all rolls
// and stops at nine for each Fallen the event sent (#4175).
// Both drops go through D2R's MonsterTcDrop. PD2 passes no killer; D2R's drop reads one for the quality roll, so the
// killer is a player (the tick's target or the nearest one) and no player means no drop.
// D2R's Fallen think is found by a signature of its own (an entry here, not a d2r::sig one); the part is off without it.
#include "treasure_fallen.h"
#include "treasure_fallen_movement.h"

#include "ai_common.h"
#include "ai_hooks.h"
#include "host_game.h"
#include "log.h"
#include "map_events.h"
#include "maps/treasure_fallen_count.h"
#include "pd2_engine.h"
#include "sig.h"

#include <D2RLPlugin/lifecycle_events.h>

#include <atomic>
#include <cstdio>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;

constexpr int32_t TreasureFallenMonster = 962;  // monstats `treasurefallenMap` (PD2 945), port id
constexpr int32_t FallenRow = 6;                // monai.txt `Fallen`
constexpr int32_t TreasureFallenEvent = 15;     // the game's map event while the Fallen's event runs

// 93847: 0x5ae650, monai row 6's think (reference only), read from the AI table
sigscan::Entry AiFallen {"AiFallen", "ai", sigscan::Kind::Code, 0, 0,
                         "4c 89 44 24 18 55 56 41 55 41 56 48 81 ec 88 00 00 00 48 8b e9 49 8b f0 48 8b ca 4c 8b f2 e8 ?? ?? ?? ??"};
// The SDK has no monster movement service. Call the native AI tactics used by PD2's think.
// Build 93847 references: RunAway 0x4a7df0; Wander 0x4a8320. Patterns start past hookable entries.
sigscan::Entry RunAway {"TreasureFallenRunAway", "ai", sigscan::Kind::Code, -18, 0,
                       "49 8b d8 48 8b fa 4c 8b f9 48 85 d2 74 05 48 85 db 75 26"};
sigscan::Entry Wander {"TreasureFallenWander", "ai", sigscan::Kind::Code, -16, 0,
                      "41 56 41 57 48 83 ec 40 41 0f b6 e8 48 8b da 4c 8b f1 48 85 d2 75 13"};
sigscan::Entry* const Own[] = {&AiFallen, &RunAway, &Wander};

std::atomic<uint32_t> g_hitDrops {0}, g_deathDrops {0};

// The event's Fallen have made all their rolls (a Fallen from a console spawn has no event and no limit)
auto AllPaid(Game* game) noexcept -> bool {
	const int32_t* paid = treasure_fallen::Paid(game);
	const int32_t rolls = paid != nullptr ? *paid : 0;
	return MapEvent(game) == TreasureFallenEvent && rolls >= treasure_fallen::RollsPerFallen * MapEventSpawns(game);
}

// One roll of the unit's treasure class (PD2 0x103843d0); false when nothing was rolled
auto Drop(Game* game, Unit* unit, Unit* killer) noexcept -> bool {
	using namespace d2r::rva;
	if (killer == nullptr || (At<uint32_t>(unit, UnitMainFlags) & UnitNoTreasure) != 0 || AllPaid(game)) {
		return false;
	}
	struct {
		void* unused;
		Unit* monster;
		Unit* killer;
	} drop {nullptr, unit, killer};
	d2r::Engine<void (*)(Game*, Unit*, int32_t, void*) noexcept>(d2r::sig::MonsterTcDrop)(game, unit, 0, &drop);
	if (int32_t* paid = treasure_fallen::Paid(game); paid != nullptr) {
		++*paid;
	}
	return true;
}

// PD2 0x1035a3c0: flee the AI target, wander between attempts, Blink when stationary nearby.
void Flee(Game* game, Unit* unit, uint8_t* tick) noexcept {
	using namespace d2r::rva;
	const auto mode = At<int32_t>(unit, UnitMode);
	if (mode == MonModeDeath || mode == MonModeDead) {
		return;
	}
	d2r::Engine<void (*)(Game*, Unit*, uint32_t, int32_t) noexcept>(d2r::sig::RemoveUnitEvent)(game, unit, 2, 0);
	const auto idle = d2r::Engine<void (*)(Game*, Unit*, int32_t) noexcept>(d2r::sig::AiIdle);
	if (mode != 1 || tick == nullptr) {
		idle(game, unit, 10);
		return;
	}
	uint32_t* seed = d2r::Engine<uint32_t* (*)(Unit*) noexcept>(d2r::sig::UnitSeed)(unit);
	const auto wander = reinterpret_cast<void (*)(Game*, Unit*, uint8_t) noexcept>(Wander.address);
	Unit* target = At<Unit*>(tick, AiTickTarget);
	if (target == nullptr) {
		if (d2r::RandomBelow(seed, 3) == 0) {
			wander(game, unit, 10);
		} else {
			idle(game, unit, 10);
		}
		return;
	}
	auto* control = At<uint8_t*>(tick, AiTickControl);
	if (control != nullptr && At<void*>(unit, UnitPath) != nullptr && At<void*>(target, UnitPath) != nullptr) {
		int32_t x = 0, y = 0, tx = 0, ty = 0;
		d2r::UnitXY(unit, &x, &y);
		d2r::UnitXY(target, &tx, &ty);
		const auto movement = treasure_fallen::Track(
			*reinterpret_cast<uint32_t*>(control + AiControlParams + 4),
			*reinterpret_cast<int32_t*>(control + AiControlParams + 8),
			x, y, At<int32_t>(tick, AiTickDistance));
		if (movement == treasure_fallen::Movement::Blink) {
			const int32_t bx = treasure_fallen::BlinkCoordinate(x, tx, d2r::RandomBelow(seed, 3));
			const int32_t by = treasure_fallen::BlinkCoordinate(y, ty, d2r::RandomBelow(seed, 3));
			const auto* record = At<const uint8_t*>(tick, AiTickMonStats);
			if (record != nullptr) {
				d2r::Engine<int32_t (*)(Game*, Unit*, uint8_t, int32_t, Unit*, int32_t, int32_t, uint8_t) noexcept>(
					d2r::sig::AiUseSkill)(game, unit, 4, ai_common::Mon {record}.Skill(1), nullptr, bx, by, 0);
			} else {
				idle(game, unit, 10);
			}
			return;
		}
		if (movement == treasure_fallen::Movement::Wander) {
			wander(game, unit, 4);
			return;
		}
	}
	reinterpret_cast<int32_t (*)(Game*, Unit*, Unit*, uint8_t, int32_t) noexcept>(RunAway.address)(game, unit, target, 7, 0);
	if (d2r::RandomBelow(seed, 2) == 0) {
		wander(game, unit, 4);
	}
}

void Think(Game* game, Unit* unit, uint8_t* tick) noexcept {
	using namespace d2r::rva;
	const auto life = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(unit, StatLife, 0);
	const int64_t max = d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::UnitMaxLife)(unit);
	if (max > 0) {
		const auto pct = static_cast<int32_t>(static_cast<int64_t>(life) * 100 / max);
		const auto id = At<uint32_t>(unit, UnitIdField);
		const int32_t* n = treasure_fallen::DropCount(game, id);
		if (n != nullptr && *n < 10 - (pct + 9) / 10) {  // PD2: n < 10 - ceil(pct / 10)
			Unit* target = tick != nullptr ? At<Unit*>(tick, AiTickTarget) : nullptr;
			Unit* killer = target != nullptr && At<int32_t>(target, d2r::rva::UnitType) == 0
			                   ? target : ai_common::NearestPlayer(game, unit, ai_common::LevelOf(unit));
			if (Drop(game, unit, killer)) {  // no player: nothing is counted, the next tick tries again
				++*treasure_fallen::DropCount(game, id);  // looked up again: the drop may have moved it
				g_hitDrops.fetch_add(1);
			}
		}
	}
	Flee(game, unit, tick);
}

void OnDeath(const D2RL::PluginContext*, const D2RL::Lifecycle::MonsterDeathEvent* event, void*) noexcept {
	using namespace d2r::rva;
	using D2RL::Lifecycle::UnitType;
	if (event == nullptr || event->monster.type != UnitType::Monster ||
	    event->monster.classId != TreasureFallenMonster || event->gameId > 0xffff) {
		return;
	}
	Game* game = d2r::HostGameById(static_cast<uint16_t>(event->gameId)).game;
	if (game == nullptr) {
		return;
	}
	const auto find = d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit);
	Unit* monster = find(game, 1, event->monster.id);
	int32_t* count = treasure_fallen::DropCount(game, event->monster.id);
	const int32_t n = count != nullptr ? *count : 0;
	if (count != nullptr) {
		*count = 0;
	}
	if (monster == nullptr) {
		return;
	}
	// The killer, a missile counting as its owner (as uber_deaths.cpp); a non-player or none: the nearest player
	Unit* killer = event->killer.type != UnitType::Invalid
	                   ? find(game, static_cast<int32_t>(event->killer.type), event->killer.id) : nullptr;
	if (killer != nullptr && event->killer.type == UnitType::Missile) {
		killer = d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(d2r::sig::MissileOwner)(game, killer);
	}
	if (killer == nullptr || At<int32_t>(killer, d2r::rva::UnitType) != 0) {
		killer = ai_common::NearestPlayer(game, monster, static_cast<int32_t>(event->levelId));
	}
	int32_t dropped = 0;
	for (int32_t i = n; i < treasure_fallen::RollsPerFallen; ++i) {
		dropped += Drop(game, monster, killer) ? 1 : 0;
	}
	g_deathDrops.fetch_add(static_cast<uint32_t>(dropped));
}

}  // namespace

auto InstallTreasureFallen(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	sigscan::Resolve(Own, sizeof(Own) / sizeof(Own[0]), context->exeBase, nullptr, 0);
	for (const auto* entry : Own) {
		if (entry->state != sigscan::State::Ok) {
			std::snprintf(report, reportSize, "off: signature %s %s", entry->name, sigscan::StateText(entry->state));
			return 0;
		}
	}
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize)) {
		std::snprintf(report, reportSize, "off: no lifecycle service");
		return 0;
	}
	if (!ai_registry::RegisterAt(context, FallenRow, AiFallen.address, TreasureFallenMonster, &Think)) {
		std::snprintf(report, reportSize, "off: monai %d think not swapped (%s)", FallenRow, ai_registry::LastRefusal());
		return 0;
	}
	const D2RL::Lifecycle::MonsterDeathListener listener {
		.structSize = D2RL::Lifecycle::MonsterDeathListenerSize, .flags = 0, .callback = OnDeath, .userData = nullptr};
	D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
	if (lifecycle->registerMonsterDeathListener(context, &listener, &handle) != D2RL::Lifecycle::Result::Success) {
		std::snprintf(report, reportSize, "off: monster-death listener refused");
		return 0;
	}
	std::snprintf(report, reportSize, "Treasure Fallen: a drop per 10%% of life lost, the rest on death; flees (monai %d think)", FallenRow);
	return 1;
}

auto TreasureFallenCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "treasure fallen: %u hit drops, %u death drops", g_hitDrops.load(), g_deathDrops.load());
}
