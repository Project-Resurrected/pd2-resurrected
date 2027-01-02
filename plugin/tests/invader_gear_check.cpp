// The gear an invader holds belongs to its game (#4171): two games with the same unit ids each drop their own, a game that
// ends takes nothing from the other, and one made again with the same ids starts with nothing held.
#include "../core-events/maps/invaders.cpp"

#include <cstdio>
#include <map>
#include <utility>

int32_t g_event = InvadersEvent;
auto MapEvent(Game*) noexcept -> int32_t { return g_event; }
auto MapEventSpawns(Game*) noexcept -> int32_t { return 0; }
auto MapEventNotify(Game*, int32_t, const char*) noexcept -> void {}
auto RollRand() noexcept -> int32_t { return 0; }

namespace {

using namespace d2r::rva;
constexpr uint32_t InvaderId = 42, FirstItem = 100;  // the same in every game
constexpr int Worn = 9;                              // the Amazon's TCs with the spear, one item each

template <class T>
void Put(uint8_t* base, int offset, T value) { std::memcpy(base + offset, &value, sizeof value); }

struct FakeUnit {
	alignas(8) uint8_t bytes[0x400] {};
	bool inRoom = false;
	auto unit() noexcept -> Unit* { return reinterpret_cast<Unit*>(bytes); }
};
struct World {
	alignas(8) uint8_t game[GameCounters + 0x20] {};
	FakeUnit invader, items[4 * Worn];
	uint32_t made = 0;       // items rolled so far
	uint32_t worn = 0;       // of them: put down at the death
	uint32_t ears = 0;
};
World g_worlds[2];
std::map<std::pair<const uint8_t*, uint32_t>, int32_t> g_counters;  // D2R keeps these inside each game
alignas(8) uint8_t g_tables[0x4000], g_record[0x100], g_path[0x40];

auto GameAt(int i) noexcept -> Game* { return reinterpret_cast<Game*>(g_worlds[i].game); }
auto WorldOf(Game* game) noexcept -> World& { return game == GameAt(0) ? g_worlds[0] : g_worlds[1]; }

auto FakeCounter(uint8_t* counters, uint32_t* key) noexcept -> int32_t* { return &g_counters[{counters, *key}]; }
auto FakeGameKey(uint16_t id) noexcept -> uint64_t { return id; }
auto FakeGameById(uint64_t key) noexcept -> Game* { return key == 1 || key == 2 ? GameAt(static_cast<int>(key) - 1) : nullptr; }
auto FakeFindUnit(Game* game, int32_t type, uint32_t id) noexcept -> Unit* {
	World& w = WorldOf(game);
	if (type == UnitMonster) return id == InvaderId ? w.invader.unit() : nullptr;
	return id - FirstItem < w.made ? w.items[id - FirstItem].unit() : nullptr;
}
auto FakeTables(uint8_t) noexcept -> const uint8_t* { return g_tables; }
auto FakeTcIndex(void*, const char*, int32_t) noexcept -> int32_t { return 1; }
auto FakeTcRecord(uint8_t, uint16_t, int32_t) noexcept -> const uint8_t* { return g_record; }
auto FakeStat(Unit*, int32_t, int32_t) noexcept -> int32_t { return 90; }
// One item on the floor per TC
void FakeTcDrop(Game* game, Unit*, Unit*, const uint8_t*, int32_t, int32_t, int32_t, Unit** items, int32_t* count, int32_t) noexcept {
	World& w = WorldOf(game);
	FakeUnit& item = w.items[w.made];
	item = {};
	Put(item.bytes, UnitType, 4);
	Put(item.bytes, UnitIdField, FirstItem + w.made++);
	item.inRoom = true;
	if (items != nullptr) items[(*count)++] = item.unit();
}
auto FakeRoom(Unit* unit) noexcept -> void* { return reinterpret_cast<FakeUnit*>(unit)->inRoom ? unit : nullptr; }
void FakeGone(Game*, Unit*) noexcept {}
void FakePathOff(Unit*) noexcept {}
void FakeRoomOff(Unit* item) noexcept { reinterpret_cast<FakeUnit*>(item)->inRoom = false; }
void FakeFlags(Unit*, uint32_t, int32_t) noexcept {}
void FakeSetMode(Unit* item, int32_t mode) noexcept { Put(reinterpret_cast<uint8_t*>(item), UnitMode, mode); }
auto FakeCode(Unit*) noexcept -> uint32_t { return 0x20202020; }
auto FakeQuality(Unit*) noexcept -> int32_t { return 2; }
auto FakeSpot(Game*, void* room, int32_t*, int32_t*, uint8_t) noexcept -> void* { return room; }
void FakeOnFloor(Game* game, Unit*, Unit* item, void*, int32_t, int32_t) noexcept {
	reinterpret_cast<FakeUnit*>(item)->inRoom = true;
	++WorldOf(game).worn;
}
auto FakeItemRow(uint8_t, uint32_t) noexcept -> int32_t { return 5; }
auto FakeDropItem(Game* game, Unit*, int32_t, int32_t, int32_t, uint32_t) noexcept -> void* {
	++WorldOf(game).ears;
	return game;
}

template <class Fn>
void Bind(sigscan::Entry& entry, Fn* fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

// A game as D2R makes it: its block cleared, its counters with it. An invader stands in it.
void Start(int i) {
	World& w = g_worlds[i];
	std::erase_if(g_counters, [&](const auto& c) { return c.first.first == w.game + GameCounters; });
	w = {};
	Put(w.game, GameIdField, static_cast<uint16_t>(i + 1));
	Put(w.invader.bytes, UnitType, UnitMonster);
	Put(w.invader.bytes, UnitIdField, InvaderId);
	Put(w.invader.bytes, UnitPath, static_cast<void*>(g_path));
	w.invader.inRoom = true;
}

void Dress(int i) { RollGear(GameAt(i), g_worlds[i].invader.unit(), nullptr, 0); }

void Die(int i) {
	using D2RL::Lifecycle::UnitType;
	const D2RL::Lifecycle::MonsterDeathEvent event {
		.structSize = D2RL::Lifecycle::MonsterDeathEventSize, .gameId = static_cast<uint32_t>(i + 1),
		.monster = {UnitType::Monster, InvaderId, FirstInvader, 0}, .killer = {UnitType::Invalid, 0, 0, 0}};
	OnInvaderDeath(nullptr, &event, nullptr);
}

}  // namespace

int main() {
	Bind(d2r::sig::GameCounter, &FakeCounter);
	Bind(d2r::sig::GameKey, &FakeGameKey);
	Bind(d2r::sig::GameById, &FakeGameById);
	Bind(d2r::sig::FindUnit, &FakeFindUnit);
	Bind(d2r::sig::DataTables, &FakeTables);
	Bind(d2r::sig::TcIndexByName, &FakeTcIndex);
	Bind(d2r::sig::TcRecord, &FakeTcRecord);
	Bind(d2r::sig::UnitStat, &FakeStat);
	Bind(d2r::sig::TcDrop, &FakeTcDrop);
	Bind(d2r::sig::UnitRoom, &FakeRoom);
	Bind(d2r::sig::SetUnitFlags, &FakeFlags);
	Bind(d2r::sig::SetObjectMode, &FakeSetMode);
	Bind(d2r::sig::ItemCode, &FakeCode);
	Bind(d2r::sig::ItemQuality, &FakeQuality);
	Bind(d2r::sig::ItemRowByCode, &FakeItemRow);
	Bind(d2r::sig::DropItemAt, &FakeDropItem);
	Bind(DropSpot, &FakeSpot);
	Bind(DropOnFloor, &FakeOnFloor);
	Bind(FloorGoneClients, &FakeGone);
	Bind(FloorPathOff, &FakePathOff);
	Bind(FloorRoomOff, &FakeRoomOff);
	g_gearOn = true;

	int failures = 0;
	const auto check = [&](const char* name, int i, uint32_t made, uint32_t worn, uint32_t ears) {
		const World& w = g_worlds[i];
		if (w.made != made || w.worn != worn || w.ears != ears) {
			std::printf("FAIL %s: %u rolled, %u dropped, %u ears, want %u, %u, %u\n", name, w.made, w.worn, w.ears, made, worn, ears);
			++failures;
		}
	};

	// Two games, the invaders and their items with the same unit ids
	Start(0);
	Start(1);
	Dress(0);
	Dress(1);
	Die(0);
	check("the first game's invader drops what it holds", 0, Worn, Worn, 1);
	check("the other one still holds its own", 1, Worn, 0, 0);

	// The first game ends. In the other one the event is over by now: what the invader holds still drops, no second roll.
	Start(0);
	g_event = 0;
	Die(1);
	check("the other game's invader drops what it holds", 1, Worn, Worn, 1);
	Die(1);
	check("the gear drops once", 1, Worn, Worn, 1);

	// The first game ends with its invader alive and dressed. Made again at the same address with the same ids, its invader
	// holds nothing: it rolls at its death, as one that came without the portal.
	Dress(0);
	Start(0);
	g_event = InvadersEvent;
	g_worlds[0].made = Worn;  // items of the new game with the old ids, stored somewhere
	Die(0);
	check("a game made again starts with nothing held", 0, 2 * Worn, 0, 1);
	Dress(0);
	Die(0);
	check("and its next invader drops what it holds", 0, 3 * Worn, Worn, 2);
	return failures;
}
