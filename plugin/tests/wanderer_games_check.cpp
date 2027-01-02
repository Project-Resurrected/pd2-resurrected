// The Dark Wanderer's spot and the boss he leaves behind belong to his game (#4171): games with the same unit ids play at
// once, each with three Wanderers, and one is made again with the same id. wanderer_check.cpp has the shards.
#include "../core-events/maps/wanderer.cpp"

#include <cstdio>
#include <map>
#include <utility>
#include <vector>

auto MapEvent(Game*) noexcept -> int32_t { return DarkWandererEvent; }
auto PlayLevelSound(Game*, int32_t, int32_t) noexcept -> void {}
auto RollRand() noexcept -> int32_t { return 0; }
auto DropUniqueAt(Game*, Unit*, uint32_t, int32_t, int32_t, int32_t) noexcept -> bool { return true; }

namespace {

using namespace d2r::rva;
constexpr int Games = 3, Wanderers = 3;
constexpr uint32_t FirstId = 42;  // the Wanderers' unit ids, the same in every game

template <class T>
void Put(uint8_t* base, int offset, T value) { std::memcpy(base + offset, &value, sizeof value); }

struct FakeUnit {
	alignas(8) uint8_t bytes[0x400] {};
	alignas(8) uint8_t path[0x40] {};
	alignas(8) uint8_t control[0x80] {};
	int32_t walkX = 0, walkY = 0;
	bool left = false;

	void At(int32_t x, int32_t y) {
		Put(path, 2, static_cast<uint16_t>(x));
		Put(path, 6, static_cast<uint16_t>(y));
	}
	void Make(uint32_t id, int32_t x, int32_t y) {
		*this = {};
		Put(bytes, UnitType, 1);
		Put(bytes, UnitIdField, id);
		Put(bytes, UnitPath, static_cast<void*>(path));
		At(x, y);
	}
	auto unit() noexcept -> Unit* { return reinterpret_cast<Unit*>(bytes); }
};
struct World {
	alignas(8) uint8_t game[GameCounters + 0x20] {};
	FakeUnit wanderers[Wanderers];
	std::vector<std::pair<int32_t, int32_t>> bosses;  // where each one came
};
World g_worlds[Games];
FakeUnit g_boss;
alignas(8) uint8_t g_player[0x400], g_tables[0x1000];
std::map<std::pair<const uint8_t*, uint32_t>, int32_t> g_counters;  // D2R keeps these inside each game
std::vector<void*> g_jobs;

auto GameAt(int i) noexcept -> Game* { return reinterpret_cast<Game*>(g_worlds[i].game); }
auto WorldOf(Game* game) noexcept -> World& {
	return g_worlds[(reinterpret_cast<uint8_t*>(game) - g_worlds[0].game) / sizeof(World)];
}
auto FakeOf(Unit* unit) noexcept -> FakeUnit& { return *reinterpret_cast<FakeUnit*>(unit); }

auto FakeCounter(uint8_t* counters, uint32_t* key) noexcept -> int32_t* { return &g_counters[{counters, *key}]; }
auto FakeGameKey(uint16_t id) noexcept -> uint64_t { return id; }
auto FakeGameById(uint64_t key) noexcept -> Game* { return key >= 1 && key <= Games ? GameAt(static_cast<int>(key) - 1) : nullptr; }
auto FakeFindUnit(Game* game, int32_t type, uint32_t id) noexcept -> Unit* {
	return type == 1 && id - FirstId < Wanderers ? WorldOf(game).wanderers[id - FirstId].unit() : nullptr;
}
void FakeWalk(Game*, Unit* unit, int32_t x, int32_t y) noexcept { FakeOf(unit).walkX = x, FakeOf(unit).walkY = y; }
auto FakeDistance(Unit* unit, int32_t x, int32_t y) noexcept -> uint32_t {
	int32_t ux = 0, uy = 0;
	d2r::UnitXY(unit, &ux, &uy);
	return static_cast<uint32_t>(std::max(std::abs(ux - x), std::abs(uy - y)));
}
void FakeStep(Unit*, int32_t, int32_t, int32_t) noexcept {}
void FakeFlags(Unit*, uint32_t, int32_t) noexcept {}
void FakeMode(Game*, Unit* unit, int32_t, int32_t, int32_t) noexcept { FakeOf(unit).left = true; }
auto FakeRoom(Unit* unit) noexcept -> void* { return unit; }
void FakeFreeSpot(Game*, void* room, int32_t*, uint32_t, uint32_t, void** found, uint64_t, int32_t) noexcept { *found = room; }
auto FakeTables(uint8_t) noexcept -> const uint8_t* { return g_tables; }
auto FakeSpawn(Game* game, void*, int32_t, int32_t x, int32_t y, int32_t, int32_t) noexcept -> Unit* {
	WorldOf(game).bosses.emplace_back(x, y);
	return g_boss.unit();
}
auto FakeUnitId(Unit*, const char*, int32_t) noexcept -> int32_t { return 900; }
auto FakeStat(Unit*, int32_t, int32_t) noexcept -> int32_t { return 100; }
void FakeSetStat(Unit*, int32_t, int32_t, int32_t) noexcept {}
auto FakeNewList(int32_t, int32_t, int32_t, int32_t) noexcept -> void* { return nullptr; }  // max life only
auto FakeQueue(const D2RL::PluginContext*, D2RL::Threads::Callback, void* user) noexcept -> D2RL::Threads::Result {
	g_jobs.push_back(user);
	return D2RL::Threads::Result::Success;
}

template <class Fn>
void Bind(sigscan::Entry& entry, Fn* fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

// A game as D2R makes it: its block cleared, its counters with it. Its Wanderers stand where no other game's do.
void Start(int i, int32_t frame) {
	World& w = g_worlds[i];
	std::erase_if(g_counters, [&](const auto& c) { return c.first.first == w.game + GameCounters; });
	std::memset(w.game, 0, sizeof w.game);
	w.bosses.clear();
	Put(w.game, GameIdField, static_cast<uint16_t>(i + 1));
	Put(w.game, GameFrame, frame);
	for (int n = 0; n < Wanderers; ++n) {
		w.wanderers[n].Make(FirstId + n, 1000 * (i + 1) + 100 * n, 5000);
	}
}

void Think(int i, int n) {
	FakeUnit& f = g_worlds[i].wanderers[n];
	alignas(8) uint8_t tick[0x80] {};
	Put(tick, AiTickControl, static_cast<void*>(f.control));
	Put(tick, AiTickTarget, static_cast<void*>(g_player));
	ThinkWanderer(GameAt(i), f.unit(), tick);
}

// One update of every game: the work queued before it runs once
void Update(int32_t frames) {
	for (int i = 0; i < Games; ++i) {
		Put(g_worlds[i].game, GameFrame, At<int32_t>(g_worlds[i].game, GameFrame) + frames);
	}
	for (void* job : std::exchange(g_jobs, {})) {
		RunPending(nullptr, job);
	}
}

}  // namespace

int main() {
	Bind(d2r::sig::GameCounter, &FakeCounter);
	Bind(d2r::sig::GameKey, &FakeGameKey);
	Bind(d2r::sig::GameById, &FakeGameById);
	Bind(d2r::sig::FindUnit, &FakeFindUnit);
	Bind(d2r::sig::WalkToSpot, &FakeWalk);
	Bind(d2r::sig::SpotDistance, &FakeDistance);
	Bind(d2r::sig::AiStepBeforeWalk, &FakeStep);
	Bind(d2r::sig::SetUnitFlags, &FakeFlags);
	Bind(d2r::sig::AiSetModeXY, &FakeMode);
	Bind(d2r::sig::UnitRoom, &FakeRoom);
	Bind(d2r::sig::FindFreeSpot, &FakeFreeSpot);
	Bind(d2r::sig::DataTables, &FakeTables);
	Bind(d2r::sig::SpawnMonsterAt, &FakeSpawn);
	Bind(d2r::sig::UnitId, &FakeUnitId);
	Bind(d2r::sig::UnitStat, &FakeStat);
	Bind(d2r::sig::SetUnitStat, &FakeSetStat);
	Bind(d2r::sig::NewStatList, &FakeNewList);
	D2RL::ThreadService threads {};
	threads.runOnGameThread = &FakeQueue;
	g_threads = &threads;
	g_boss.Make(900, 0, 0);

	int failures = 0;
	const auto check = [&](bool ok, const char* name, int game) {
		if (!ok) {
			std::printf("FAIL %s (game %d)\n", name, game + 1);
			++failures;
		}
	};
	// Every Wanderer starts his walk, is asked again on the way, then arrives: each time it is his own spot
	const auto walkAndLeave = [&](int from, int to) {
		for (int step = 0; step < 3; ++step) {
			for (int n = 0; n < Wanderers; ++n) {
				for (int i = from; i < to; ++i) {
					FakeUnit& f = g_worlds[i].wanderers[n];
					const int32_t x = 1000 * (i + 1) + 100 * n;
					if (step == 2) f.At(x, 4980);
					f.walkX = f.walkY = 0;
					Think(i, n);
					check(step == 2 || (f.walkX == x && f.walkY == 4980), "a Wanderer walks to his own spot", i);
					check(f.left == (step == 2), "he leaves at his spot and not before", i);
				}
			}
		}
	};
	for (int i = 0; i < Games; ++i) Start(i, 1000 * (i + 1));
	walkAndLeave(0, Games);

	Update(84);
	for (int i = 0; i < Games; ++i) check(g_worlds[i].bosses.empty(), "no boss before its frame", i);

	// The first game ends with its bosses still to come and is made again with the same id, later in its time. The work
	// queued for the old one still runs.
	Start(0, 9000);
	Update(1);
	check(g_worlds[0].bosses.empty(), "a game made again gets no boss of the old one", 0);
	for (int i = 1; i < Games; ++i) {
		const std::vector<std::pair<int32_t, int32_t>> want {{1000 * (i + 1), 4980}, {1000 * (i + 1) + 100, 4980}, {1000 * (i + 1) + 200, 4980}};
		check(g_worlds[i].bosses == want, "three Wanderers, three bosses where they left", i);
	}

	// The game made again plays its own event, twice: its slots are free again after the first bosses
	for (int round = 1; round <= 2; ++round) {
		for (int n = 0; n < Wanderers; ++n) g_worlds[0].wanderers[n].Make(FirstId + n, 1000 + 100 * n, 5000);
		walkAndLeave(0, 1);
		Update(84);
		check(g_worlds[0].bosses.size() == 3u * (round - 1), "made again, no boss before its frame", 0);
		Update(1);
		check(g_worlds[0].bosses.size() == 3u * round, "made again, three bosses", 0);
		Update(200);
		check(g_worlds[0].bosses.size() == 3u * round && g_jobs.empty(), "each boss comes once", 0);
	}
	for (int i = 1; i < Games; ++i) check(g_worlds[i].bosses.size() == 3, "the other games are left alone", i);
	return failures;
}
