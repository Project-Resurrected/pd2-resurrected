#include "lan_progress.h"

#include "game_number.h"
#include "host_game.h"
#include "combat_stats.h"
#include "item_rules.h"
#include "kill_owner.h"
#include "../core-events/maps/native_area.h"
#include "../core-events/maps/native_map.h"
#include "../core-events/maps/native_unique.h"
#include "character_time.h"
#include "alpha/challenge_facts.h"
#include "alpha/uber_clears.h"
#include "socket_rules.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <map>
#include <mutex>
#include <string>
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

// By game id (1 to 0x400), from the last save read into that game. A new game with an old id has no player, and so no kill,
// before its first save is read and replaces the old entry.
std::array<std::atomic<persistence::ProgressMode>, 0x401> g_modes {};

// The game's mode, every player's, and the local player's unit in its own game
auto ModeOf(Game* game, uint32_t* unitId) noexcept -> persistence::ProgressMode {
	if (playtime::IsLocalGame(game)) return playtime::LocalMode(game, unitId);
	const auto id = At<uint16_t>(game, d2r::rva::GameIdField);
	return id < g_modes.size() ? g_modes[id].load() : persistence::ProgressMode::Unknown;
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

// Season Challenges (#3507): the host or single-player character's facts. A registry boss counts when it dies in the
// character's level, dead or alive, whoever killed it; every copy and repeat counts. Hell Baal is the registry's
// `kill:544@hell`. Each guest in that level, dead or alive, gets the same credit on its own device (#3508); a guest
// in town, elsewhere or gone has no unit there. The existing counters above are untouched.
void RecordChallenge(Game* game, const D2RL::Lifecycle::MonsterDeathEvent* event, LanCounter category) noexcept {
	using namespace d2r::sig;
	constexpr auto ok = sigscan::State::Ok;
	if (UnitRoom.state != ok || RoomLevelId.state != ok || UnitHasState.state != ok || !persistence::ChallengeFactsOn()) return;
	uint32_t unitId = D2RL::Lifecycle::InvalidUnitId;
	const auto mode = ModeOf(game, &unitId);
	if (mode == persistence::ProgressMode::Unknown) return;
	const auto find = d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit);
	const auto inLevel = [&](Unit* player) {
		void* room = player ? d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(player) : nullptr;
		return room && d2r::Engine<int32_t (*)(void*) noexcept>(d2r::sig::RoomLevelId)(room) == event->levelId;
	};
	auto* player = find(game, 0, unitId);
	const auto level = player ? d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(player, 12, 0) : 0;
	if (level > 0) persistence::RecordChallengeFact(mode, alpha::LevelKey, static_cast<uint64_t>(level));
	constexpr int32_t MapEventState = 259;  // `mapevent`: Dark Wanderer and Outer Void bosses
	auto* monster = find(game, 1, event->monster.id);
	const bool mapEvent = monster && d2r::Engine<int (*)(Unit*, int) noexcept>(d2r::sig::UnitHasState)(monster, MapEventState) != 0;
	const auto* key = alpha::ChallengeKill(event->monster.classId, event->levelId,
	                                       At<uint8_t>(game, d2r::rva::GameDifficulty), mapEvent);
	// Zhar once per map run: MapCounter's SCZH credit already decided it for this death.
	if (!key || (event->monster.classId == native_unique::Zhar && category != LanCounter::MapBosses)) return;
	if (inLevel(player)) persistence::RecordChallengeFact(mode, key, 1);
	uint32_t guests[16];
	const int count = RemotePlayerIds(game, guests);
	for (int i = 0; i < count; ++i) {
		if (inLevel(find(game, 0, guests[i]))) CreditRemotePlayer(game, guests[i], key, static_cast<uint8_t>(mode));
	}
}

// Solo Uber clears (#3509): the players seen in each arena of each game (Sample, deaths)
struct GameArenas {
	uint16_t gameId;
	alpha::ArenaWatch watch;
};
std::mutex g_arenaLock;
std::map<int32_t, GameArenas> g_arenas;  // by d2r::GameNumber

// Under g_arenaLock. The first look at a game drops the games that ended.
auto ArenasOf(Game* game) noexcept -> alpha::ArenaWatch& {
	const auto number = d2r::GameNumber(game);
	if (const auto known = g_arenas.find(number); known != g_arenas.end()) return known->second.watch;
	std::erase_if(g_arenas, [](const auto& entry) {
		auto* live = d2r::HostGameById(entry.second.gameId).game;
		return !live || d2r::GameNumber(live) != entry.first;
	});
	auto& arenas = g_arenas[number];
	arenas.gameId = At<uint16_t>(game, d2r::rva::GameIdField);
	return arenas.watch;
}

void SeeArenas(Game* game) noexcept {
	using namespace d2r::sig;
	constexpr auto ok = sigscan::State::Ok;
	if (!game || ClientUnit.state != ok || UnitRoom.state != ok || RoomLevelId.state != ok || d2r::sig::GameCounter.state != ok) return;
	const auto getUnit = d2r::Engine<Unit* (*)(void*, int32_t) noexcept>(d2r::sig::ClientUnit);
	struct Sighting { int32_t level; std::string who; uint32_t unit; bool local; };
	std::array<Sighting, 16> seen {};
	size_t count = 0;
	auto* client = At<void*>(game, d2r::rva::GameClients);
	for (unsigned i = 0; client && i < seen.size(); ++i, client = At<void*>(client, d2r::rva::ClientNext)) {
		auto* unit = getUnit(client, 0);
		void* room = unit && At<uint32_t>(unit, 0) == 0 ? d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(unit) : nullptr;
		const auto level = room ? d2r::Engine<int32_t (*)(void*) noexcept>(d2r::sig::RoomLevelId)(room) : 0;
		if (alpha::ArenaOf(level) == alpha::Uber::None) continue;
		const auto unitId = At<uint32_t>(unit, d2r::rva::UnitIdField);
		const auto clientId = At<uint32_t>(client, 0);
		LanWrite actor {};
		auto& s = seen[count++];
		s = {level, {}, unitId, clientId == 0};
		// The verified character; without one, this join only (engine-questions.md §3).
		if (Actor(game, unitId, actor) && actor.identity.key[0]) {
			const auto view = actor.identity.View();
			s.who.append("id:").append(view.account).append("/").append(view.character);
		} else {
			s.who = "unit:" + std::to_string(clientId) + ":" + std::to_string(unitId);
		}
	}
	if (!count) return;
	std::lock_guard lock(g_arenaLock);
	auto& arenas = ArenasOf(game);
	for (size_t i = 0; i < count; ++i) arenas.See(seen[i].level, seen[i].who, seen[i].unit, seen[i].local);
}

// A completed encounter's one credit, to its soloist only. Any supported tier or difficulty.
void RecordUberClear(Game* game, const D2RL::Lifecycle::MonsterDeathEvent* event, LanCounter category) noexcept {
	bool closing = category == LanCounter::UberTristram || category == LanCounter::Rathma;
	if (const auto bit = alpha::AncientBit(event->monster.classId); bit && event->levelId == 137) {
		auto* mask = GameCounter(game, 0x53434341U);  // 'SCCA': the Ancients dead this game
		closing = mask && alpha::CloseMask(*mask, bit, 7);
	}
	const auto uber = alpha::Completes(event->monster.classId, event->levelId, closing);
	if (uber == alpha::Uber::None) return;
	SeeArenas(game);  // whoever stands in the arena at the kill, between samples
	alpha::ArenaWatch::Seen solo {};
	{
		std::lock_guard lock(g_arenaLock);
		if (!ArenasOf(game).Complete(uber, solo)) return;
	}
	const auto* key = alpha::ClearKeys[static_cast<size_t>(uber)];
	// Without a local player no sample runs, so a helper who left in between would go unseen: no credit
	if (!persistence::ChallengeFactsOn() || playtime::LocalMode(nullptr, nullptr) == persistence::ProgressMode::Unknown) return;
	const auto mode = ModeOf(game, nullptr);
	if (mode == persistence::ProgressMode::Unknown) return;
	// The soloist only: the host's own facts, or a guest's on its own device (#3508's delivery, once per clear).
	if (solo.local) persistence::RecordChallengeFact(mode, key, 1);
	else CreditRemotePlayer(game, solo.unit, key, static_cast<uint8_t>(mode));
}

// Level ups between kills (UI thread). A TCP/IP guest has no local mode and gets no level from the host: its own save says
// which mode it counts for (#3885).
void OnLevelChanged(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent* event, void*) noexcept {
	if (!event || event->currentValue <= 0 || !persistence::ChallengeFactsOn()) return;
	const auto mode = playtime::IsReplicaSession() ? persistence::ReadSaveMode(playtime::ReadReplicaCharacter().name)
	                                               : playtime::LocalMode(nullptr, nullptr);
	persistence::RecordChallengeFact(mode, alpha::LevelKey, static_cast<uint64_t>(event->currentValue));
}

void OnMonsterDeath(const D2RL::PluginContext*, const D2RL::Lifecycle::MonsterDeathEvent* event, void*) noexcept {
	using namespace D2RL::Lifecycle;
	if (!event || event->structSize < sizeof(*event) || event->gameId > 0xffff ||
	    event->monster.type != UnitType::Monster || event->monster.id == InvalidUnitId) return;
	const auto host = d2r::HostGameById(static_cast<uint16_t>(event->gameId));
	if (!host.game) return;
	const auto category = BossCounter(host.game, event->monster.classId, event->levelId);
	RecordChallenge(host.game, event, category);
	RecordUberClear(host.game, event, category);
	auto* player = PlayerOwner(host.game, event->killer);
	std::array<LanWrite, 3> writes {};
	if (!player || !Actor(host.game, At<uint32_t>(player, d2r::rva::UnitIdField), writes[0])) return;
	auto& kill = writes[0];
	kill.eventId = EventId(host.game, event->monster.id);
	kill.counter = LanCounter::MonsterKills;
	kill.amount = 1;
	if (native_map::IsNativeMapLevel(event->levelId) && !native_area::IsMapBoss(event->monster.classId)) {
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

void SeeUberArenas(Game* game) noexcept { SeeArenas(game); }

void RememberMode(Game* game, persistence::ProgressMode mode) noexcept {
	if (const auto id = At<uint16_t>(game, d2r::rva::GameIdField); id < g_modes.size()) g_modes[id] = mode;
}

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
	const bool kills = context->QueryService(&lifecycle) == D2RL::ServiceQueryResult::Success &&
	    D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize) &&
	    lifecycle->registerMonsterDeathListener &&
	    lifecycle->registerMonsterDeathListener(context, &listener, &handle) == D2RL::Lifecycle::Result::Success;
	if (kills && lifecycle->registerGameplayEventListener) {
		const D2RL::Lifecycle::GameplayEventListener level {.structSize = D2RL::Lifecycle::GameplayEventListenerSize,
		    .kind = D2RL::Lifecycle::GameplayEventKind::PlayerLevelChanged, .callback = OnLevelChanged};
		lifecycle->registerGameplayEventListener(context, &level, &handle);  // optional: kills also sample the level
	}
	return kills;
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
