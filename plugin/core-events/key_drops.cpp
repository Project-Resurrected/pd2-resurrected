// PD2's key drop rule (ProjectDiablo.dll 0x103799d0; docs/pd2/uber-bosses-dll.md, section 7). On every
// monster death PD2 rolls odds-only TCs: a TC's Unique x max(Set, 1) is a 1-in-N chance (2-in-N on a fortified
// monster that is no map boss, stat 493 `map_glob_skirmish_mode`), Unique scaled down by the player count, and a hit drops the TC's item by
// the monster. PD2's corrupted-zone rolls (the Talisman, the Worldstone Shard and a T1 map) roll in an active Terror Zone instead
// (docs/deviations.md).
//
// The trigger is the SDK's monster-death listener, which runs on the server thread after D2R's own drop. It hands over
// ids only, so the game, the monster, the Terror Zone test, the TC rows and the drop are engine calls. No SDK service
// covers them from this thread: ItemService creates items for a player handle, not at a dead monster, and
// DataTableService answers Busy off the captured game thread and has no TC lookup by name.
#include "key_drops.h"

#include "host_game.h"
#include "log.h"
#include "map_events.h"
#include "quantity_drops.h"
#include "death_steps.h"
#include "maps/native_area.h"
#include "maps/native_dungeon.h"
#include "maps/native_unique.h"
#include "tc_roll.h"
#include "uber_drops.h"

#include <D2RLPlugin/item.h>
#include <D2RLPlugin/lifecycle_events.h>

#include <atomic>
#include <cstdio>
#include <iterator>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;

enum class Where : uint8_t { Undead, Demon, RedPortal, TerrorZone, Any };

struct KeyRoll {
	uint32_t code;      // items.txt code
	Where where;
	const char* tc[3];  // the TC of each difficulty
};

// PD2 0x1037a319 drops a normal map of a random T1 level at item level 99: `t1m`, their item type, stands for all ten
constexpr uint32_t AnyT1Map = D2RL::Items::MakeItemCode("t1m");
constexpr uint32_t T1Maps[] = {
	D2RL::Items::MakeItemCode("m01"), D2RL::Items::MakeItemCode("m03"), D2RL::Items::MakeItemCode("m04"),
	D2RL::Items::MakeItemCode("m06"), D2RL::Items::MakeItemCode("m13"), D2RL::Items::MakeItemCode("m16"),
	D2RL::Items::MakeItemCode("m20"), D2RL::Items::MakeItemCode("m23"), D2RL::Items::MakeItemCode("m24"),
	D2RL::Items::MakeItemCode("m26")};
constexpr int32_t T1MapItemLevel = 99;

constexpr KeyRoll Rolls[] = {
	{D2RL::Items::MakeItemCode("rtmo"), Where::Undead, {"Rathma Jawbone N", "Rathma Jawbone NM", "Rathma Jawbone H"}},
	{D2RL::Items::MakeItemCode("lucd"), Where::Demon, {"lucdN", "lucdNM", "lucdH"}},
	{D2RL::Items::MakeItemCode("lucb"), Where::RedPortal, {"lucbN", "lucbNM", "lucbH"}},
	{D2RL::Items::MakeItemCode("lucc"), Where::TerrorZone, {"lucc", "lucc", "lucc"}},
	{D2RL::Items::MakeItemCode("wss"), Where::TerrorZone, {"Corrupted Zone", "Corrupted Zone", "Corrupted Zone"}},
	{D2RL::Items::MakeItemCode("t1m"), Where::TerrorZone, {"Corrupted Zone T1 Maps", "Corrupted Zone T1 Maps", "Corrupted Zone T1 Maps"}},
	{D2RL::Items::MakeItemCode("imrn"), Where::Any, {"Demonic Cube N", "Demonic Cube NM", "Demonic Cube H"}},
	// The rest of PD2's rolls (0x103799d0) have no condition either: any monster, any area (#1600)
	{D2RL::Items::MakeItemCode("lbox"), Where::Any, {"Larzuk Puzzlebox N", "Larzuk Puzzlebox NM", "Larzuk Puzzlebox H"}},
	{D2RL::Items::MakeItemCode("lpp"), Where::Any, {"Larzuk Puzzlepiece N", "Larzuk Puzzlepiece NM", "Larzuk Puzzlepiece H"}},
	{D2RL::Items::MakeItemCode("rkey"), Where::Any, {"SkeletonKey N", "SkeletonKey NM", "SkeletonKey H"}},
	{D2RL::Items::MakeItemCode("rtp"), Where::Any, {"Horadric TP Book N", "Horadric TP Book NM", "Horadric TP Book H"}},
	{D2RL::Items::MakeItemCode("rid"), Where::Any, {"Horadric ID Book N", "Horadric ID Book NM", "Horadric ID Book H"}},
	{D2RL::Items::MakeItemCode("llmr"), Where::Any, {"Lillith Mirror N", "Lillith Mirror NM", "Lillith Mirror H"}},
	{D2RL::Items::MakeItemCode("lsvl"), Where::Any, {"Vial of Lightsong N", "Vial of Lightsong NM", "Vial of Lightsong H"}},
};
constexpr int RollCount = static_cast<int>(sizeof(Rolls) / sizeof(Rolls[0]));

// PD2 0x10377b90: Hell Mephisto drops the Prime Evil Soul once in 56 kills. Diablo's and Baal's are in their TCs
constexpr int32_t Mephisto = 242, SoulItemLevel = 130;
constexpr uint32_t SoulOdds = 56;

constexpr int32_t FirstRedPortal = 125, LastRedPortal = 127;  // Abaddon, the Pit of Acheron, the Infernal Pit


std::atomic<uint32_t> g_deaths {0};
std::atomic<uint32_t> g_hits[RollCount] {};

auto Applies(Where where, Game* game, const uint8_t* monstats, int32_t level) noexcept -> bool {
	using namespace d2r::rva;
	switch (where) {
	case Where::Undead: return (At<uint32_t>(monstats, MonFlags) & MonUndead) != 0;
	case Where::Demon: return (At<uint32_t>(monstats, MonFlags) & MonDemon) != 0;
	case Where::RedPortal: return level >= FirstRedPortal && level <= LastRedPortal;
	case Where::TerrorZone:
		return level >= 0 && d2r::Engine<bool (*)(Game*, int32_t) noexcept>(d2r::sig::InTerrorZone)(game, level);
	case Where::Any: return true;
	}
	return false;
}

void OnMonsterDeath(const D2RL::PluginContext* context, const D2RL::Lifecycle::MonsterDeathEvent* event,
                    void* userData) noexcept {
	using namespace d2r::rva;
	(void)context;
	(void)userData;
	if (event == nullptr || event->monster.type != D2RL::Lifecycle::UnitType::Monster || event->gameId > 0xffff) {
		return;
	}
	Game* game = d2r::HostGameById(static_cast<uint16_t>(event->gameId)).game;
	if (game == nullptr) {
		return;
	}
	Unit* monster = d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, 1, event->monster.id);
	const uint8_t dataFlag = static_cast<uint8_t>(d2r::DataFlag(game));
	const uint8_t* monstats =
		monster != nullptr ? d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::MonStatsRecord)(
								 dataFlag, At<int32_t>(monster, UnitClassId))
						   : nullptr;
	// The listener also sees pets, mercenaries and revives (alignment 2), which drop nothing
	if (monstats == nullptr || d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::UnitAlignment)(monster) == 2) {
		return;
	}
	g_deaths.fetch_add(1, std::memory_order_relaxed);
	UberDeathEarly(game, monster);
	const uint32_t difficulty = event->difficulty < 3 ? event->difficulty : 2;
	const int32_t players = d2r::Engine<int32_t (*)(Game*) noexcept>(d2r::sig::PlayerCount)(game);
	auto* seed = d2r::Engine<uint32_t* (*)(Unit*) noexcept>(d2r::sig::UnitSeed)(monster);
	const DeathContext death {game, monster, event, players, seed};
	if (At<int32_t>(monster, UnitClassId) == Mephisto && difficulty == 2 && d2r::RandomBelow(seed, SoulOdds) == 0) {
		DropUniqueAt(game, monster, D2RL::Items::MakeItemCode("dcso"), -1, SoulItemLevel, QualityNormal);
	}
	native_dungeon::BossDeath(game, monster);
	native_unique::UniqueMapDeath(game, monster);  // a unique map boss's portal and drops (#2364)
	native_area::MapBossEssenceDrop(death);  // PD2 rolls after the Outer Void step and before the extra map loot (#3178)
	native_area::MapBossShower(death);  // the dungeon, Djinn and Bitter Depths bosses' extra items (#3622)
	native_area::FortifiedXp(death);  // PD2 awards before its key and map rolls (#3623)
	UberDeathLate(death);
	QuantityDrops(death);
	native_area::MapDeathDrops(death);  // a native map's extra drops and drop stats (#2363)
	SpireShadowDied(game, monster, event->levelId, seed);
	// PD2 0x1037a44d: a monster marked as dropping nothing, such as one a shaman raised, rolls no key drops
	if ((At<uint32_t>(monster, UnitMainFlags) & UnitNoTreasure) != 0) {
		return;
	}
	// PD2's mult: 2 on a fortified monster (stat 493, ported as 546) that is no map boss, else 1 (#3176, #3609)
	const auto mult = static_cast<uint32_t>(native_area::DropRollMultiplier(
		d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(monster, native_area::SkirmishStat, 0),
		At<int32_t>(monster, UnitClassId)));
	for (int i = 0; i < RollCount; ++i) {
		const KeyRoll& r = Rolls[i];
		if (!Applies(r.where, game, monstats, event->levelId)) {
			continue;
		}
		const int64_t odds = TcOdds(dataFlag, r.tc[difficulty], players);
		if (odds <= 0 || odds > 0xffffffffLL || d2r::RandomBelow(seed, static_cast<uint32_t>(odds)) >= mult) {
			continue;
		}
		if (r.code == AnyT1Map) {
			if (DropUniqueAt(game, monster, T1Maps[d2r::RandomBelow(seed, static_cast<uint32_t>(std::size(T1Maps)))], -1,
			                 T1MapItemLevel, QualityNormal)) {
				g_hits[i].fetch_add(1, std::memory_order_relaxed);
			}
			continue;
		}
		const int32_t row = d2r::Engine<int32_t (*)(uint8_t, uint32_t) noexcept>(d2r::sig::ItemRowByCode)(dataFlag, r.code);
		if (row < 0) {
			if (plog::Sample(g_tcMissing)) {
				plog::Warn("key drops: no item \"%.4s\" (%u so far)", reinterpret_cast<const char*>(&r.code), g_tcMissing.load());
			}
			continue;
		}
		d2r::Engine<void* (*)(Game*, Unit*, int32_t, int32_t, int32_t, uint32_t) noexcept>(d2r::sig::DropItemAt)(
			game, monster, row, QualityNormal, 0, 0);
		const uint32_t hits = g_hits[i].fetch_add(1, std::memory_order_relaxed) + 1;
	}
}

}  // namespace

auto InstallKeyDrops(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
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
	std::snprintf(report, reportSize, "%d rolls and the uber boss drops on every monster death", RollCount);
	return 1;
}

auto KeyDropsCounters(char* out, size_t size) noexcept -> void {
	int n = std::snprintf(out, size, "key drops: %u deaths", g_deaths.load());
	for (int i = 0; i < RollCount && n > 0 && static_cast<size_t>(n) < size; ++i) {
		n += std::snprintf(out + n, size - n, ", %.4s %u", reinterpret_cast<const char*>(&Rolls[i].code),
		                   g_hits[i].load());
	}
}
