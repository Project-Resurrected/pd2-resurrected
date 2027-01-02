// The Treasure Fallen's drop count belongs to its game (#4064): two games with the same unit ids, and a game made again
// at the same address and id, each pay the ten rolls once.
#include "../core-events/treasure_fallen.cpp"

#include <cstdio>
#include <map>
#include <utility>

namespace {

constexpr uint32_t FallenId = 42, PlayerId = 1;

struct World {
	alignas(8) uint8_t game[d2r::rva::GameCounters + 0x20] {};
	alignas(8) uint8_t fallen[0x400] {};
	int drops = 0;
};
World g_worlds[2];
alignas(8) uint8_t g_player[0x400];
std::map<std::pair<const uint8_t*, uint32_t>, int32_t> g_counters;  // D2R keeps these inside each game

template <class T>
void Put(uint8_t* base, int offset, T value) { std::memcpy(base + offset, &value, sizeof value); }

auto GameOf(World& w) noexcept -> Game* { return reinterpret_cast<Game*>(w.game); }
auto FallenOf(World& w) noexcept -> Unit* { return reinterpret_cast<Unit*>(w.fallen); }

auto FakeCounter(uint8_t* counters, uint32_t* key) noexcept -> int32_t* { return &g_counters[{counters, *key}]; }
// Every fallen is at half life: PD2 pays five of its nine drops before the death
auto FakeStat(Unit*, int32_t, int32_t) noexcept -> int32_t { return 50; }
auto FakeMaxLife(Unit*) noexcept -> int32_t { return 100; }
void FakeTcDrop(Game* game, Unit*, int32_t, void*) noexcept { ++(game == GameOf(g_worlds[0]) ? g_worlds[0] : g_worlds[1]).drops; }
auto FakeGameKey(uint16_t id) noexcept -> uint64_t { return id; }
auto FakeGameById(uint64_t key) noexcept -> Game* { return key == 1 || key == 2 ? GameOf(g_worlds[key - 1]) : nullptr; }
auto FakeFindUnit(Game* game, int32_t type, uint32_t id) noexcept -> Unit* {
	if (type == 0) return id == PlayerId ? reinterpret_cast<Unit*>(g_player) : nullptr;
	return id == FallenId ? FallenOf(game == GameOf(g_worlds[0]) ? g_worlds[0] : g_worlds[1]) : nullptr;
}

template <class Fn>
void Bind(sigscan::Entry& entry, Fn* fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

// A game as D2R makes it: its block cleared, its counters with it
void Start(int i, int32_t frame) {
	World& w = g_worlds[i];
	w = {};
	std::erase_if(g_counters, [&](const auto& c) { return c.first.first == w.game + d2r::rva::GameCounters; });
	Put(w.game, d2r::rva::GameIdField, static_cast<uint16_t>(i + 1));
	Put(w.game, d2r::rva::GameFrame, frame);
	Put(w.fallen, d2r::rva::UnitType, 1);
	Put(w.fallen, d2r::rva::UnitIdField, FallenId);
	Put(w.fallen, d2r::rva::UnitMode, d2r::rva::MonModeDead);  // the think stops after the drops, before the movement
}

void Tick(int i) {
	World& w = g_worlds[i];
	alignas(8) uint8_t tick[0x80] {};
	Put(tick, d2r::rva::AiTickTarget, static_cast<void*>(g_player));
	Put(w.game, d2r::rva::GameFrame, At<int32_t>(w.game, d2r::rva::GameFrame) + 10);
	Think(GameOf(w), FallenOf(w), tick);
}

void Die(int i) {
	using D2RL::Lifecycle::UnitType;
	const D2RL::Lifecycle::MonsterDeathEvent event {
		.structSize = D2RL::Lifecycle::MonsterDeathEventSize, .gameId = static_cast<uint32_t>(i + 1),
		.monster = {UnitType::Monster, FallenId, TreasureFallenMonster, 0}, .killer = {UnitType::Player, PlayerId, 0, 0}};
	OnDeath(nullptr, &event, nullptr);
}

}  // namespace

int main() {
	Bind(d2r::sig::GameCounter, &FakeCounter);
	Bind(d2r::sig::UnitStat, &FakeStat);
	Bind(d2r::sig::UnitMaxLife, &FakeMaxLife);
	Bind(d2r::sig::MonsterTcDrop, &FakeTcDrop);
	Bind(d2r::sig::GameKey, &FakeGameKey);
	Bind(d2r::sig::GameById, &FakeGameById);
	Bind(d2r::sig::FindUnit, &FakeFindUnit);
	int failures = 0;
	const auto check = [&](const char* name, int i, int want) {
		if (g_worlds[i].drops != want) {
			std::printf("FAIL %s: %d drops, want %d\n", name, g_worlds[i].drops, want);
			++failures;
		}
	};

	Start(0, 1000);
	for (int n = 0; n < 20; ++n) Tick(0);
	check("one game, half life", 0, 5);

	// The game ends with that fallen alive. The next one gets the same block and id, and its fallen thinks later in it.
	Start(0, 9000);
	for (int n = 0; n < 20; ++n) Tick(0);
	check("the game made again", 0, 5);
	Die(0);
	check("the game made again, dead", 0, 9);

	// Two games at once, their fallen with the same unit id
	Start(0, 1000);
	Start(1, 5000);
	for (int n = 0; n < 20; ++n) {
		Tick(0);
		Tick(1);
	}
	check("first of two games", 0, 5);
	check("second of two games", 1, 5);
	Die(0);
	check("first of two games, dead", 0, 9);
	Tick(1);
	check("the other game plays on", 1, 5);
	Die(1);
	check("second of two games, dead", 1, 9);
	return failures;
}
