// A fortified kill through the real map stat and death steps (#3623). D2R frees the monster's `map` stat list before the
// death listener runs, so a stat a death step reads must not sit in that list.
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target fortify_death_check
#include "corruption_roll.h"
#include "death_steps.h"
#include "maps/native_area.h"
#include "maps/native_map.h"
#include "maps/native_map_panel.h"
#include "maps/native_stats.h"
#include "part_registry.h"
#include "uber_drops.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

using d2r::Game;
using d2r::Unit;
using D2RL::Lifecycle::UnitType;

// What the two parts call outside this check
auto RollRand() noexcept -> int32_t { return 0; }
auto CorruptItem(Game*, Unit*, bool) noexcept -> bool { return false; }
auto DropUniqueAt(Game*, Unit*, uint32_t, int32_t, int32_t, int32_t) noexcept -> bool { return false; }
void native_map_panel::Open(Game*, int32_t, Unit*, const Stat*, size_t) noexcept {}

namespace {

constexpr int32_t MapLevel = 180, PlainMonster = 247, MapBoss = 896;
using Stats = std::map<int32_t, int32_t>;

struct Fake {
	alignas(8) uint8_t bytes[0x200] {};
	uint8_t data[0x40] {};
	Stats own;             // the unit's own stats
	Stats* list = nullptr;  // the list of state `map`
	auto unit() noexcept -> Unit* { return reinterpret_cast<Unit*>(bytes); }
};
static_assert(offsetof(Fake, bytes) == 0);

std::vector<uint8_t> g_game(d2r::rva::GameCounters + 0x100);
std::map<uint32_t, int32_t> g_counters;
Fake player, item;
int awards = 0, extraDrops = 0;
struct ItemStat {
	int32_t layer, stat, value, extra;
} fortified {0, native_area::SkirmishStat, 50, 0};
alignas(8) uint8_t itemList[0x80] {};

auto Of(Unit* unit) noexcept -> Fake& { return *reinterpret_cast<Fake*>(unit); }
auto game() noexcept -> Game* { return reinterpret_cast<Game*>(g_game.data()); }
template <typename T>
void Put(void* at, int offset, T value) noexcept { std::memcpy(static_cast<uint8_t*>(at) + offset, &value, sizeof(value)); }
void Bind(sigscan::Entry& entry, auto fn) noexcept {
	entry.address = reinterpret_cast<uint64_t>(+fn);
	entry.state = sigscan::State::Ok;
}

void BindEngine() {
	using namespace d2r;
	Bind(sig::PlayerTick, [](Game*, Unit*) noexcept -> uint64_t { return 0; });  // the stats part installs only with it
	Bind(sig::GameCounter, [](uint8_t*, uint32_t* key) noexcept -> int32_t* { return &g_counters[*key]; });
	Bind(sig::UnitRoom, [](Unit*) noexcept -> void* { return &g_game; });
	Bind(sig::RoomLevelId, [](void*) noexcept -> int32_t { return MapLevel; });
	Bind(sig::UnitFlagList, [](Unit* u, int32_t, int32_t) noexcept -> const uint8_t* { return u == item.unit() ? itemList : nullptr; });
	Bind(sig::MonStatsRecord, [](uint32_t, int32_t) noexcept -> const uint8_t* {
		static const uint8_t record[0x400] {};
		return record;
	});
	Bind(sig::UnitId, [](Unit*, const char*, int32_t) noexcept -> int32_t { return 7; });
	Bind(sig::UnitStateList, [](Unit* u, int32_t) noexcept -> void* { return Of(u).list; });
	Bind(sig::NewStatList, [](int32_t, int32_t, int32_t, int32_t) noexcept -> void* { return new Stats; });
	Bind(sig::SetListState, [](void*, int32_t) noexcept {});
	Bind(sig::SetListStat, [](uint32_t, void* l, int32_t stat, int32_t value, int32_t) noexcept { (*static_cast<Stats*>(l))[stat] = value; });
	Bind(sig::AttachStatList, [](Unit* u, void* l, int32_t) noexcept { Of(u).list = static_cast<Stats*>(l); });
	Bind(sig::SetStateBit, [](Unit*, int32_t, int32_t) noexcept {});
	Bind(sig::SetStateGfxFlag, [](Unit*, int32_t, int32_t) noexcept {});
	Bind(sig::SetUnitStat, [](Unit* u, int32_t stat, int32_t value, int32_t) noexcept { Of(u).own[stat] = value; });
	Bind(sig::UnitStat, [](Unit* u, int32_t stat, int32_t) noexcept -> int32_t {
		return Of(u).own[stat] + (Of(u).list != nullptr ? (*Of(u).list)[stat] : 0);
	});
	Bind(sig::FindUnit, [](Game*, int32_t type, uint32_t) noexcept -> Unit* { return type == 0 ? player.unit() : nullptr; });
	Bind(sig::MissileOwner, [](Game*, Unit*) noexcept -> Unit* { return nullptr; });
	Bind(sig::DataTables, [](uint8_t) noexcept -> const uint8_t* { return nullptr; });  // no unique map roll
	Bind(sig::MonsterTcDrop, [](Game*, Unit*, int32_t, void*) noexcept { ++extraDrops; });
	Bind(sig::AwardKillXp, [](Game*, Unit* killer, Unit*) noexcept { awards += killer == player.unit() ? 1 : 100; });
}

// Spawns the monster in the open map, frees its `map` list as D2R's death start does, and runs the death steps
void Kill(int32_t classId, bool spawned, uint32_t flags = 0) {
	Fake monster;
	Put(monster.bytes, d2r::rva::UnitType, int32_t {1});
	Put(monster.bytes, d2r::rva::UnitClassId, classId);
	Put(monster.bytes, d2r::rva::UnitMainFlags, flags);
	Put(monster.bytes, d2r::rva::UnitData, static_cast<void*>(monster.data));
	if (spawned) {
		native_stats::MonsterSpawned(game(), monster.unit());
	}
	delete monster.list;
	monster.list = nullptr;
	D2RL::Lifecycle::MonsterDeathEvent event {};
	event.killer = {.type = UnitType::Player, .id = 1};
	uint32_t seed[2] {1, 2};
	const DeathContext death {game(), monster.unit(), &event, 1, seed};
	awards = extraDrops = 0;
	native_area::FortifiedXp(death);
	native_area::MapDeathDrops(death);
}

}  // namespace

int main() {
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	BindEngine();
	size_t count = 0;
	const D2RL::PluginContext context {};
	char report[parts::ReportSize];
	for (parts::Part* p = parts::Parts(&count); count > 0; ++p, --count) {
		p->install(&context, report, sizeof(report));
	}
	Put(itemList, d2r::rva::ListEntries, static_cast<const void*>(&fortified));

	native_stats::RouteMapStats(game(), item.unit(), MapLevel);
	Kill(PlainMonster, true);
	check("a plain map gives neither", awards == 0 && extraDrops == 0);

	Put(itemList, d2r::rva::ListCount, uint64_t {1});
	native_stats::RouteMapStats(game(), item.unit(), MapLevel);
	Kill(PlainMonster, true);
	check("a fortified kill gives its experience twice after D2R freed the map stat list", awards == 1);
	check("and its extra drop", extraDrops == 1);
	Kill(MapBoss, true);
	check("a fortified map boss gives its experience once", awards == 0);
	Kill(PlainMonster, true, d2r::rva::UnitNoExperience | d2r::rva::UnitNoTreasure);
	check("a raised monster gives neither", awards == 0 && extraDrops == 0);
	Kill(PlainMonster, false);
	check("a monster that never got the map stats gives neither", awards == 0 && extraDrops == 0);

	bool kept = native_area::ReadAtDeath(native_area::SkirmishStat) && native_area::ReadAtDeath(native_area::DropBonusStat) &&
	            !native_area::ReadAtDeath(39) && !native_area::ReadAtDeath(25);
	for (const native_area::StatDrop& d : native_area::StatDrops) {
		kept = kept && native_area::ReadAtDeath(d.stat);
	}
	check("every stat a death step reads is kept, a combat stat is not", kept);
	return fail;
}
