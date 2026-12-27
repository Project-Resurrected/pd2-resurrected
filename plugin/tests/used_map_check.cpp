// The open map's quality and forcing marker belong to one game, and a refused map leaves them alone.
#include "event_roll.h"
#include "maps/used_map.h"

#include <cstdio>
#include <map>
#include <utility>

namespace {

namespace er = pd2::event_roll;
constexpr int32_t Rare = 6;

struct FakeGame {
	alignas(8) uint8_t bytes[d2r::rva::GameCounters + 8] {};
	auto Get() noexcept -> d2r::Game* { return reinterpret_cast<d2r::Game*>(bytes); }
};

// D2R's counters: made at 0 when missing, one set per game
std::map<std::pair<const uint8_t*, uint32_t>, int32_t> g_counters;
auto Counter(uint8_t* counters, uint32_t* key) noexcept -> int32_t* { return &g_counters[{counters, *key}]; }

int g_fail = 0;
void Check(const char* name, bool ok) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	g_fail += ok ? 0 : 1;
}

auto Use(FakeGame& game, used_map::Map map, bool accepted) -> bool {
	return used_map::Open(game.Get(), map, [] {}, [accepted] { return accepted; });
}

auto Is(used_map::Map map, int32_t quality, bool forced) -> bool { return map.quality == quality && map.forced == forced; }

}  // namespace

int main() {
	d2r::sig::GameCounter.address = reinterpret_cast<uint64_t>(&Counter);
	d2r::sig::GameCounter.state = sigscan::State::Ok;
	{
		FakeGame game;
		Check("an accepted map is reported as used up", Use(game, {Rare, true}, true));
		Check("the first room takes its quality and marker", Is(used_map::Take(game.Get()), Rare, true));
		Check("they are taken once", Is(used_map::Take(game.Get()), 0, false));
	}
	{
		FakeGame game;
		Use(game, {er::QualityNormal, false}, true);
		Check("a refused map is reported as kept", !Use(game, {Rare, true}, false));
		const auto map = used_map::Take(game.Get());
		Check("a refused rare, forced map does not change an open normal map", Is(map, er::QualityNormal, false));
		int rolls = 0;
		const auto roll = [&rolls] { return rolls++ == 0 ? 20 : 1; };  // 20 is an event for a rare map only
		Check("the open normal map keeps its own odds", er::Pick(map.quality, map.forced, roll) == er::NoEvent);
	}
	{
		FakeGame game;
		Use(game, {Rare, true}, true);
		Use(game, {er::QualityNormal, false}, false);
		Check("a refused normal map does not change an open rare, forced map", Is(used_map::Take(game.Get()), Rare, true));
	}
	{
		FakeGame game;
		Use(game, {Rare, true}, false);
		Check("a refused first map leaves nothing", Is(used_map::Take(game.Get()), 0, false));
	}
	{
		FakeGame a, b;
		Use(a, {Rare, true}, true);
		Use(b, {er::QualityNormal, false}, true);
		Check("two games keep their own map: first", Is(used_map::Take(a.Get()), Rare, true));
		Check("two games keep their own map: second", Is(used_map::Take(b.Get()), er::QualityNormal, false));
	}
	{
		FakeGame left, next;
		Use(left, {Rare, true}, true);  // left before anyone walked in
		Check("the next game starts without a map", Is(used_map::Take(next.Get()), 0, false));
	}
	{
		FakeGame game;
		used_map::Map during {};
		used_map::Open(game.Get(), {Rare, true}, [&] { during = used_map::Take(game.Get()); }, [] { return true; });
		Check("a room made while the map opens sees it", Is(during, Rare, true));
		Check("and nothing is left after it", Is(used_map::Take(game.Get()), 0, false));
	}
	return g_fail == 0 ? 0 : 1;
}
