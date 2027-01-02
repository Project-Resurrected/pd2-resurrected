// Diablo Clone heals 20% of his max life when a player leaves or dies (#3958): at any life and any max he ends between the
// life he had and his max. His max can be int32's own (0x7fffffff), so the sum needs 64 bits.
#include "../core-events/dclone_ai.cpp"

#include <map>

// What the thinks need from other files
auto IdleWindow(Game*, Unit*, bool) noexcept -> bool { return false; }
auto ArenaSpotAt(int32_t, const char*, placements::Spot*) noexcept -> bool { return false; }
auto ImmunityStates(Game*, Unit*, bool, bool) noexcept -> int { return 0; }
auto RegisterNihlathakAi(const D2RL::PluginContext*) noexcept -> bool { return false; }
auto NihlathakAiCounts(uint32_t[5]) noexcept -> void {}

namespace {

alignas(8) uint8_t g_game[0x3000], g_clone[0x400], g_player[0x400], g_clients[2][0x800], g_tick[0x100], g_monstats[0x400];
std::map<int32_t, int32_t> g_stats;
std::map<uint32_t, int32_t> g_counters;
int32_t g_max = 0;

template <class Fn>
void Bind(sigscan::Entry& entry, Fn* fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

template <class T>
void Put(void* base, size_t at, T value) {
	std::memcpy(static_cast<uint8_t*>(base) + at, &value, sizeof(value));
}

// His life after a think with one player fewer than at the think before
auto AfterOneLeaves(int32_t life, int32_t max) -> int32_t {
	g_stats = {{d2r::rva::StatLife, life}}, g_max = max;  // phase 0: he only idles after the heal
	Put(g_clients[0], d2r::rva::ClientNext, g_clients[1]);
	ThinkDclone(reinterpret_cast<Game*>(g_game), reinterpret_cast<Unit*>(g_clone), g_tick, Mon {g_monstats});
	Put(g_clients[0], d2r::rva::ClientNext, static_cast<uint8_t*>(nullptr));
	g_stats[StatPhase] = 0;
	ThinkDclone(reinterpret_cast<Game*>(g_game), reinterpret_cast<Unit*>(g_clone), g_tick, Mon {g_monstats});
	return g_stats[d2r::rva::StatLife];
}

}  // namespace

int main() {
	Bind(d2r::sig::GameCounter, +[](uint8_t*, uint32_t* key) noexcept -> int32_t* { return &g_counters[*key]; });
	Bind(d2r::sig::UnitStat, +[](Unit*, int32_t stat, int32_t) noexcept -> int32_t { return g_stats[stat]; });
	Bind(d2r::sig::UnitBaseStat, +[](Unit*, int32_t stat, int32_t) noexcept -> int32_t { return g_stats[stat]; });
	Bind(d2r::sig::SetUnitStat, +[](Unit*, int32_t stat, int32_t value, int32_t) noexcept { g_stats[stat] = value; });
	Bind(d2r::sig::UnitMaxLife, +[](Unit*) noexcept -> int32_t { return g_max; });
	Bind(d2r::sig::UnitRoom, +[](Unit*) noexcept -> void* { return g_game; });
	Bind(d2r::sig::RoomLevelId, +[](void*) noexcept -> int32_t { return 170; });
	Bind(d2r::sig::UnitDead, +[](Unit*) noexcept -> int32_t { return 0; });
	Bind(d2r::sig::ClientUnit, +[](void*, int32_t) noexcept -> Unit* { return reinterpret_cast<Unit*>(g_player); });
	Bind(d2r::sig::SetStateBit, +[](Unit*, int32_t, int32_t) noexcept {});
	Bind(d2r::sig::SetStateGfxFlag, +[](Unit*, int32_t, int32_t) noexcept {});
	Bind(d2r::sig::AiIdle, +[](Game*, Unit*, int32_t) noexcept {});
	Put(g_game, d2r::rva::GameClients, g_clients[0]);
	Put(g_monstats, d2r::rva::MonAiParams + 2 * (3 * 4 + 2), int16_t {7});  // aip5(H): his nova count, no nova now

	int failures = 0;
	const auto check = [&](const char* name, int32_t life, int32_t max, int32_t want) {
		const int32_t got = AfterOneLeaves(life, max);
		std::printf("%s %s: life %d of %d -> %d, want %d\n", got == want ? "PASS" : "FAIL", name, life >> 8, max >> 8, got >> 8, want >> 8);
		failures += got != want;
	};
	check("20% of his max", 500 << 8, 1000 << 8, 700 << 8);
	check("not past his max", 900 << 8, 1000 << 8, 1000 << 8);
	check("at the highest life a monster can have, unhurt", 0x7fffffff, 0x7fffffff, 0x7fffffff);
	check("at the highest life a monster can have, at 85%", 0x6ccccccc, 0x7fffffff, 0x7fffffff);
	return failures;
}
