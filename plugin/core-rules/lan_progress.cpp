#include "lan_progress.h"

#include "host_game.h"
#include "combat_stats.h"
#include "item_rules.h"
#include "skill/common.h"
#include "../core-events/maps/native_area.h"
#include "../core-events/maps/native_map.h"
#include "../core-events/maps/native_unique.h"
#include "character_time.h"

#include <algorithm>
#include <cstdio>
#include "lan_identity.h"

#include <D2RLPlugin/context.h>
#include <D2RLPlugin/lifecycle_events.h>

namespace pd2::lan {
namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;
using persistence::LanCounter;
using persistence::LanWrite;

auto EventId(Game* game, uint32_t unit) noexcept -> uint64_t {
	// One real death per unit per game frame. A resurrected monster keeps its unit ID.
	const auto frame = At<uint32_t>(game, d2r::rva::GameFrame) & 0x7fffffffU;
	return (static_cast<uint64_t>(frame) << 32) | unit;
}

auto Actor(Game* game, uint32_t unitId, LanWrite& write) noexcept -> bool {
	return playtime::ResolveLocalProgress(game, unitId, write) || ResolveProgressActor(game, unitId, write);
}

auto GameCounter(Game* game, uint32_t key) noexcept -> int32_t* {
	return d2r::Engine<int32_t* (*)(uint8_t*, uint32_t*) noexcept>(d2r::sig::GameCounter)(
	    reinterpret_cast<uint8_t*>(game) + d2r::rva::GameCounters, &key);
}

auto PlayerOwner(Game* game, D2RL::Lifecycle::UnitIdentity killer) noexcept -> Unit* {
	using D2RL::Lifecycle::UnitType;
	if (killer.type != UnitType::Player && killer.type != UnitType::Monster && killer.type != UnitType::Missile) return nullptr;
	const auto find = d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit);
	auto* unit = find(game, static_cast<int32_t>(killer.type), killer.id);
	// PD2 0x3749f0 follows the AI owner's link for monsters and the native owner for missiles.
	for (int depth = 0; unit && depth < 2; ++depth) {
		const auto type = static_cast<UnitType>(At<int32_t>(unit, d2r::rva::UnitType));
		if (type == UnitType::Player) return unit;
		Unit* owner = nullptr;
		if (type == UnitType::Monster) {
			using namespace pd2r::skills;
			const auto* data = At<const uint8_t*>(unit, d2r::rva::UnitData);
			const auto* ai = data ? At<const uint8_t*>(data, MonDataAi) : nullptr;
			// 93847 AI owner getter: the AI stores the game at +0x60 beside the unit reference.
			if (ai && At<Game*>(ai, 0x60) == game) {
				const auto ownerType = At<int32_t>(ai, AiOwnerType);
				if (ownerType == 0 || ownerType == 1) owner = find(game, ownerType, At<uint32_t>(ai, AiOwnerId));
			}
		}
		if (!owner && (type == UnitType::Missile || type == UnitType::Monster)) {
			owner = d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(d2r::sig::MissileOwner)(game, unit);
		}
		unit = owner;
	}
	return unit && At<int32_t>(unit, d2r::rva::UnitType) == 0 ? unit : nullptr;
}

auto MapCounter(Game* game, int32_t level, uint32_t monster) noexcept -> LanCounter {
	using enum LanCounter;
	if (!native_map::IsNativeMapLevel(level)) return {};
	if (const auto counter = combat::TierOrDungeon(monster); counter != LanCounter{}) return counter;
	using namespace native_unique;
	const auto* entry = GameCounter(game, native_map::LevelKey);
	const auto map = entry ? MapOf(*entry) : Map::None;
	if (monster == Zhar && map == Map::Zhar) {
		// PD2 awards the final Zhar kill once as the map advances to its completed stage.
		auto* credited = GameCounter(game, 0x53435a48U);
		if (!credited || *credited) return {};
		*credited = 1;
		return MapBosses;
	}
	if ((monster == Warlord && map == Map::Warlord) ||
	    ((monster == Rakanoth || monster == Iskatu) && map == Map::Gardens) ||
	    ((monster == ImperialBoss || monster == Kamyr) && map == Map::Imperial) ||
	    (monster == UrehBoss && map == Map::Ureh)) return MapBosses;
	return {};
}

auto BossCounter(Game* game, uint32_t monster, int32_t level) noexcept -> LanCounter {
	using enum LanCounter;
	switch (monster) {
	case 156: return Andariel;
	case 211: return Duriel;
	case 242: return Mephisto;
	case 243: return Diablo;
	case 544: return Baal;
	case 806: return DiabloClone;
	case 1129: return Lucion;
	case 952:
	case 953:
	case 704:
	case 705:
	case 709: {
		// Collect the final Rathma pair or all three Tristram primes, regardless of who killed
		// the earlier members. Only the closing kill receives credit. No listener-order dependency.
		const bool pair = monster == 952 || monster == 953;
		if (pair) {
			// UBRG can already have advanced in core-events' listener for this same death.
			const auto* stage = GameCounter(game, 0x55425247U);
			if (!stage || *stage < 5 || *stage > 7) return {};
		}
		auto* mask = GameCounter(game, pair ? 0x53435250U : 0x53435450U);
		if (!mask) return {};
		const int bit = pair ? (monster == 952 ? 1 : 2) : (monster == 704 ? 1 : monster == 705 ? 2 : 4);
		if (*mask & bit) return {};
		*mask |= bit;
		if (*mask == (pair ? 3 : 7)) return pair ? Rathma : UberTristram;
		return {};
	}
	default: return MapCounter(game, level, monster);
	}
}

void OnMonsterDeath(const D2RL::PluginContext*, const D2RL::Lifecycle::MonsterDeathEvent* event, void*) noexcept {
	using namespace D2RL::Lifecycle;
	if (!event || event->structSize < sizeof(*event) || event->gameId > 0xffff ||
	    event->monster.type != UnitType::Monster || event->monster.id == InvalidUnitId) return;
	const auto host = d2r::FindHostGame();
	if (!host.game || host.id != event->gameId) return;
	const auto category = BossCounter(host.game, event->monster.classId, event->levelId);
	auto* player = PlayerOwner(host.game, event->killer);
	std::array<LanWrite, 3> writes {};
	if (!player || !Actor(host.game, At<uint32_t>(player, d2r::rva::UnitIdField), writes[0])) return;
	auto& kill = writes[0];
	kill.eventId = EventId(host.game, event->monster.id);
	kill.counter = LanCounter::MonsterKills;
	kill.amount = 1;
	if (native_map::IsNativeMapLevel(event->levelId) && !combat::FortifyBoss(event->monster.classId)) {
		auto* monster = d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(host.game, 1, event->monster.id);
		if (monster && d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(
		                   monster, native_area::SkirmishStat, 0) != 0) kill.amount = 2;
	}
	size_t count = 1;
	const auto add = [&](LanCounter counter) {
		auto& row = writes[count++];
		row = kill;
		row.counter = counter;
		row.amount = 1;
	};
	if (category == LanCounter::DiabloClone || category == LanCounter::Rathma || category == LanCounter::Lucion) {
		const auto* entries = GameCounter(host.game, 0x55425245);  // UBRE, uber_entry.cpp
		if (entries && *entries == 1) {
			add(category);
			const auto* tier = GameCounter(host.game, 0x55425254);  // UBRT
			const auto trophy = combat::SoloTier2(category, *entries, tier ? *tier : -1);
			if (trophy != LanCounter{}) add(trophy);
		}
	} else if (category != LanCounter{}) {
		add(category);
	}
	persistence::QueueLanWrites({writes.data(), count});
}

}  // namespace

void RecordPlayerDeath(Game* game, Unit* player) noexcept {
	LanWrite write {};
	if (game && player && At<int32_t>(player, d2r::rva::UnitType) == 0) {
		const auto id = At<uint32_t>(player, d2r::rva::UnitIdField);
		if (Actor(game, id, write)) {
			write.eventId = EventId(game, id);
			write.counter = LanCounter::Deaths;
			write.amount = 1;
			persistence::QueueLanWrite(write);
		}
	}
}

auto RegisterMonsterKills(const D2RL::PluginContext* context) noexcept -> bool {
	const D2RL::LifecycleService* lifecycle = nullptr;
	const D2RL::Lifecycle::MonsterDeathListener listener {sizeof(listener), 0, OnMonsterDeath, nullptr};
	D2RL::Lifecycle::ListenerHandle handle {};
	return context->QueryService(&lifecycle) == D2RL::ServiceQueryResult::Success &&
	    D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize) &&
	    lifecycle->registerMonsterDeathListener &&
	    lifecycle->registerMonsterDeathListener(context, &listener, &handle) == D2RL::Lifecycle::Result::Success;

}

auto RecordProgress(d2r::Game* game, uint32_t playerId, persistence::LanCounter counter,
                    uint32_t eventId, uint32_t amount) noexcept -> bool {
	persistence::LanWrite write {};
	if (!amount || !ResolveProgressActor(game, playerId, write)) return false;
	write.counter = counter;
	write.eventId = eventId;
	write.amount = amount;
	return persistence::QueueLanWrite(write);
}

}  // namespace pd2::lan
