// Horazon, split out of event_portals.cpp (#943). PD2's map event Horazon (ProjectDiablo.dll 0x10377ca0): when `summonerMap`
// dies while the game's event is Horazon's, once per game, it drops six maps from PD2's `Map Tier 1`-`3` pools by the
// map's tier (#2362) and opens a red portal to a second map. On a native map (171-223) the portal is D2R's red portal
// pair at the body to a tiered map of the same or the next tier (native_open.h HorazonLevel); a level whose DS1 is not
// installed is refused, as its open would crash; off a native map no portal opens (#2367). The second map gets the
// open map's area stats (native_map.h ApplyMapArea, #2363), and its
// monsters lose their positive resists. One death in ten also drops a unique map (#3623).
// The trigger is the SDK's monster-death listener; the TC drop is an engine call, as no SDK service rolls a TC. The
// listener also hands the Altar of the Catalyst's guardian to map_events.cpp.
#include "horazon.h"

#include "event_portals.h"

#include "corruption_roll.h"
#include "host_game.h"
#include "kill_owner.h"
#include "log.h"
#include "map_events.h"
#include "maps/native_area.h"
#include "maps/native_map.h"
#include "maps/native_map_panel.h"
#include "maps/native_open.h"
#include "maps/native_stats.h"

#include <D2RLPlugin/lifecycle_events.h>

#include <atomic>
#include <cstdio>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;

constexpr int32_t SummonerMap = 936;  // monstats `summonerMap` (PD2 919), port id
constexpr int32_t HorazonEvent = 12;
constexpr int32_t StatLevel = 12;
constexpr const char* MapPools[] = {"Map Tier 1", "Map Tier 2", "Map Tier 3"};
// PD2's picks from each pool by the map's tier (T1: 3, 2, 1; T2: 1, 3, 2; T3: 1, 2, 3): six maps
constexpr int32_t PoolPicks[3][3] = {{3, 2, 1}, {1, 3, 2}, {1, 2, 3}};
// Once per game: Horazon's drops and portal run on the first death only; the counter marks it done
constexpr uint32_t HorazonKey = 0x48525a4e;  // 'HRZN'

std::atomic<uint32_t> g_deaths {0};
std::atomic<uint32_t> g_drops {0};

// The tier's picks from the three pools (a tier outside 1-3 drops as T1). `player` is the quality roll's player (its magic find).
auto DropMaps(Game* game, Unit* monster, Unit* player, int32_t tier) noexcept -> int32_t {
	using namespace d2r::rva;
	const uint8_t dataFlag = static_cast<uint8_t>(d2r::DataFlag(game));
	const uint8_t* tables = d2r::Engine<const uint8_t* (*)(uint8_t) noexcept>(d2r::sig::DataTables)(dataFlag);
	const int32_t ilvl = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(monster, StatLevel, 0);
	const int32_t* picks = PoolPicks[tier >= 1 && tier <= 3 ? tier - 1 : 0];
	int32_t dropped = 0;
	for (int32_t pool = 0; pool < 3; ++pool) {
		const int32_t index = tables == nullptr ? 0 : d2r::Engine<int32_t (*)(void*, const char*, int32_t) noexcept>(d2r::sig::TcIndexByName)(
			At<void*>(tables, TablesTcNames), MapPools[pool], 0);
		const uint8_t* tc = index > 0 ? d2r::Engine<const uint8_t* (*)(uint8_t, uint16_t, int32_t) noexcept>(d2r::sig::TcRecord)(
											dataFlag, static_cast<uint16_t>(index), 0)
		                              : nullptr;
		if (tc == nullptr) {
			plog::Warn("horazon: no TC \"%s\"", MapPools[pool]);
			continue;
		}
		for (int32_t n = 0; n < picks[pool]; ++n, ++dropped) {
			d2r::Engine<void (*)(Game*, Unit*, Unit*, const uint8_t*, int32_t, int32_t, int32_t, void*, int32_t*,
			                     int32_t) noexcept>(d2r::sig::TcDrop)(game, monster, player, tc, 0, ilvl, 0, nullptr, nullptr, 1);
		}
	}
	return dropped;
}

// The native portal: a built tiered map of this one's tier or the next, at the body (a level with no installed DS1
// would crash D2R's open, so only built levels are drawn)
auto OpenNativePortal(Game* game, Unit* monster, int32_t level) noexcept -> void {
	using namespace d2r::rva;
	const int32_t tier = native_map::NativeMapTier(level);
	const int32_t to = native_open::HorazonLevel(level, tier, static_cast<uint32_t>(RollRand()), native_open::LevelBuilt);
	if (to == 0) {
		plog::Info("horazon: no portal from level %d (no built map of tier %d or the next)", level, tier);
		return;
	}
	native_stats::ClearResists(game, to);  // before the portal, which may already fill the arrival room
	int32_t xy[2] = {0, 0};
	d2r::Engine<void (*)(Unit*, int32_t*) noexcept>(d2r::sig::UnitCoords)(monster, xy);
	void* room = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(monster);
	const bool made = OpenEventPortal(game, room, xy[0], xy[1], to) != nullptr;
	if (made) {
		native_map::ApplyMapArea(game, to);  // the open map's area stats on the second map too (#2363)
		native_map_panel::AddLevel(game, to);
	}
	plog::Info("horazon: %s from level %d to level %d (tier %d)", made ? "red portal" : "no portal (D2R refused)", level, to,
	           native_map::NativeMapTier(to));
}

void OnMonsterDeath(const D2RL::PluginContext* context, const D2RL::Lifecycle::MonsterDeathEvent* event,
                    void* userData) noexcept {
	using namespace d2r::rva;
	using D2RL::Lifecycle::UnitType;
	(void)context;
	(void)userData;
	if (event == nullptr || event->monster.type != UnitType::Monster ||
	    (event->monster.classId != SummonerMap && event->monster.classId != AltarGuardian) || event->gameId > 0xffff) {
		return;
	}
	Game* game = d2r::HostGameById(static_cast<uint16_t>(event->gameId)).game;
	if (game == nullptr) {
		return;
	}
	Unit* monster = d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, 1, event->monster.id);
	if (event->monster.classId == AltarGuardian) {
		AltarGuardianDied(game, monster);
		return;
	}
	// A missile's or a pet's kill rolls for its owner; with no owning player (a console cheat), for the game's first one
	Unit* killer = pd2::lan::PlayerOwner(game, event->killer);
	auto* client = At<uint8_t*>(game, GameClients);
	killer = killer != nullptr || client == nullptr ? killer
		: d2r::Engine<Unit* (*)(void*, int32_t) noexcept>(d2r::sig::ClientUnit)(client, 0);
	if (monster == nullptr || killer == nullptr) {
		return;
	}
	if (MapEvent(game) != HorazonEvent) {  // PD2 runs it only while the event is Horazon's (game +0x1df4 == 12)
		return;
	}
	const auto opened = [game]() noexcept {  // fetched each time: a counter call may insert and move the others
		uint32_t counter = HorazonKey;
		return d2r::Engine<int32_t* (*)(uint8_t*, uint32_t*) noexcept>(d2r::sig::GameCounter)(
			reinterpret_cast<uint8_t*>(game) + GameCounters, &counter);
	};
	if (opened() == nullptr || *opened() > 0) {
		return;
	}
	++g_deaths;
	*opened() += 1;
	// The portal beside Horazon's body: `killer` is the player the portal opens for, `monster` the unit it opens beside.
	const auto level = static_cast<int32_t>(event->levelId);
	const bool native = native_map::IsNativeMapLevel(level);
	if (native) {
		OpenNativePortal(game, monster, level);
	}
	if (RollRand() % 10 < 1) {  // PD2 0x10377fbc
		native_area::DropUniqueMap(game, monster);
	}
	const int32_t dropped = DropMaps(game, monster, killer, native ? native_map::NativeMapTier(level) : MapTier(game));
	g_drops += static_cast<uint32_t>(dropped);
}

}  // namespace

auto InstallEventPortals(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize)) {
		std::snprintf(report, reportSize, "off: no lifecycle service");
		return 0;
	}
	const D2RL::Lifecycle::MonsterDeathListener listener {
		.structSize = D2RL::Lifecycle::MonsterDeathListenerSize,
		.flags = 0,
		.callback = OnMonsterDeath,
		.userData = nullptr,
	};
	D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
	if (lifecycle->registerMonsterDeathListener(context, &listener, &handle) != D2RL::Lifecycle::Result::Success) {
		std::snprintf(report, reportSize, "off: monster-death listener refused");
		return 0;
	}
	std::snprintf(report, reportSize, "Horazon's map drops and portal on summonerMap's death");
	return 1;
}

auto EventPortalsCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "horazon deaths %u, maps dropped %u", g_deaths.load(), g_drops.load());
}
