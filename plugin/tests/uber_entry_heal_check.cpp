// Each entry into an uber area heals the fight's bosses by 20% of their max life, capped at it (#3986). With three or more
// players Lucion's max is int32's own (0x7fffffff), so the sum needs 64 bits.
#include "../core-events/uber_entry.cpp"

#include <cstdio>
#include <cstring>
#include <map>

namespace {
constexpr int32_t Arena = 227, LucionClass = 1129;
}  // namespace

// The rest of core-events, which the heal does not reach
std::atomic<uint32_t> g_openFailed {0};
auto OpenCounter(Game*, uint32_t) noexcept -> int32_t* { return nullptr; }
auto PlayerLevelId(Unit*) noexcept -> int32_t { return Arena; }
auto OpenPortalAt(Game*, void*, int32_t, int32_t, int32_t, int32_t) noexcept -> Unit* { return nullptr; }
auto MarkBossAlone(Unit*) noexcept -> void {}
auto ArenaSpotAt(int32_t, const char*, placements::Spot*) noexcept -> bool { return false; }
auto LevelRoomAt(Game*, void*, int32_t, int32_t, int32_t) noexcept -> void* { return nullptr; }
auto RathmaArenaPortal(Game*, Unit*, int32_t) noexcept -> bool { return false; }
auto RathmaMoveReentry(Game*, Unit*, int32_t, int32_t) noexcept -> void {}
auto RathmaReentry(Game*, int32_t&, int32_t[2]) noexcept -> bool { return false; }
auto RathmaPlaceAt(Game*, Unit*, const int32_t[2]) noexcept -> void {}
auto native_dungeon::KeepsRoom(Unit*, void*) noexcept -> bool { return false; }

namespace {

alignas(8) uint8_t g_game[0x3000], g_boss[0x400];
std::map<int32_t, int32_t> g_stats;

template <class Fn>
void Bind(sigscan::Entry& entry, Fn* fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

template <class T>
void Put(void* base, size_t at, T value) {
	std::memcpy(static_cast<uint8_t*>(base) + at, &value, sizeof(value));
}

}  // namespace

int main() {
	Bind(d2r::sig::UnitStat, +[](Unit*, int32_t stat, int32_t) noexcept -> int32_t { return g_stats[stat]; });
	Bind(d2r::sig::SetUnitStat, +[](Unit*, int32_t stat, int32_t value, int32_t) noexcept { g_stats[stat] = value; });
	Bind(d2r::sig::UnitDead, +[](Unit*) noexcept -> int32_t { return 0; });
	Put(g_game, d2r::rva::GameMonsters, g_boss);
	Put(g_boss, d2r::rva::UnitClassId, LucionClass);

	int failures = 0;
	const auto check = [&](const char* name, int32_t life, int32_t max, int32_t want) {
		g_stats = {{d2r::rva::StatLife, life}, {d2r::rva::StatMaxLife, max}};
		const int32_t healed = HealBosses(reinterpret_cast<Game*>(g_game), Arena);
		const int32_t got = g_stats[d2r::rva::StatLife];
		const bool ok = healed == 1 && got == want;
		std::printf("%s %s: life %d of %d -> %d, want %d\n", ok ? "PASS" : "FAIL", name, life >> 8, max >> 8, got >> 8, want >> 8);
		failures += !ok;
	};
	check("20% of his max", 500 << 8, 1000 << 8, 700 << 8);
	check("not past his max", 900 << 8, 1000 << 8, 1000 << 8);
	check("at the highest life a monster can have, unhurt", 0x7fffffff, 0x7fffffff, 0x7fffffff);
	check("at the highest life a monster can have, at 85%", 0x6ccccccc, 0x7fffffff, 0x7fffffff);
	check("at the highest life a monster can have, at half", 0x40000000, 0x7fffffff, 0x40000000 + 0x7fffffff / 5);
	return failures;
}
