// Mendeln's and Rathma's retreat (#3912): below 15% life he opens the ghostly portal to the next level and walks into it,
// as PD2's AI does (0x10358510, state 6), before he is gone.
#include "../core-events/rathma_ai.cpp"
#include "../placements/rathma.cpp"

#include <map>
#include <vector>

namespace {

struct Walk {
	Unit* target;
	int32_t mode, x, y, searchStart, flags;
};
std::map<uint32_t, int32_t> g_counters;
std::vector<Walk> g_walks;
std::vector<int32_t> g_delays;
int g_deaths = 0, g_opened = 0, g_portalX = 0, g_portalY = 0, g_portalLevel = 0;

template <class T> void Put(void* base, size_t at, T value) { std::memcpy(static_cast<uint8_t*>(base) + at, &value, sizeof(value)); }
template <class Fn> void Bind(sigscan::Entry& entry, Fn* fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

void WalkTo(Game*, Unit*, Unit* target, int32_t mode, int32_t x, int32_t y, uint8_t searchStart, uint16_t flags) noexcept {
	g_walks.push_back({target, mode, x, y, searchStart, flags});
}

// One boss's whole retreat from `stage`: Blink, portal, walk, gone. Returns the number of failed checks.
int Retreats(const char* name, int32_t classId, int32_t stage, int32_t nextLevel) {
	alignas(8) static uint8_t game[0x2630 + 128 * 8], unit[0x400], rec[0x400];
	g_counters.clear(), g_walks.clear(), g_delays.clear();
	g_deaths = g_opened = 0;
	g_counters[StageKey] = stage;
	Put(unit, d2r::rva::UnitClassId, classId);
	Tick t {};
	t.game = reinterpret_cast<Game*>(game);
	t.unit = reinterpret_cast<Unit*>(unit);
	t.m.rec = rec;
	t.classId = classId;
	t.stage = stage;
	int failures = 0;
	const auto check = [&](const char* label, bool ok) {
		if (!ok) std::printf("FAIL %s: %s\n", name, label);
		failures += !ok;
	};
	Retreat(t);
	check("he blinks first, no portal and no walk yet", t.sub == 1 && g_opened == 0 && g_walks.empty());
	Retreat(t);
	check("the portal to the next level opens", t.sub == 2 && g_opened == 1 && g_portalLevel == nextLevel && g_walks.empty());
	Retreat(t);
	check("he walks into it, 4 subtiles past the portal", g_walks.size() == 1 && g_walks[0].target == nullptr && g_walks[0].mode == 2 &&
	          g_walks[0].x == g_portalX - 4 && g_walks[0].y == g_portalY && g_walks[0].searchStart == 1 && g_walks[0].flags == 0);
	check("he has 50 frames for it", t.sub == 3 && t.next == 6 && g_deaths == 0 && !g_delays.empty() && g_delays.back() == 50);
	Retreat(t);
	check("then he is gone", g_deaths == 1 && g_walks.size() == 1 && g_opened == 1 && t.next == 1 && t.sub == 0);
	return failures;
}

}  // namespace

auto OpenPortalAt(Game*, void*, int32_t row, int32_t x, int32_t y, int32_t level) noexcept -> Unit* {
	g_opened += row == GhostlyPortal ? 1 : 0;
	g_portalX = x, g_portalY = y, g_portalLevel = level;
	return nullptr;
}
auto IdleWindow(Game*, Unit*, bool) noexcept -> bool { return false; }
auto ImmunityStates(Game*, Unit*, bool, bool) noexcept -> int { return 0; }

int main() {
	Bind(d2r::sig::GameCounter, +[](uint8_t*, uint32_t* key) noexcept -> int32_t* { return &g_counters[*key]; });
	Bind(d2r::sig::AiUseSkill, +[](Game*, Unit*, uint8_t, int32_t, Unit*, int32_t, int32_t, uint8_t) noexcept -> int32_t { return 1; });
	Bind(d2r::sig::AiSetDelay, +[](Game*, Unit*, int32_t frames) noexcept { g_delays.push_back(frames); });
	Bind(d2r::sig::AiIdle, +[](Game*, Unit*, int32_t) noexcept {});
	Bind(d2r::sig::UnitDead, +[](Unit*) noexcept -> int32_t { return 0; });
	Bind(d2r::sig::UnitRoom, +[](Unit*) noexcept -> void* { return nullptr; });
	Bind(d2r::sig::SetUnitStat, +[](Unit*, int32_t, int32_t, int32_t) noexcept {});
	Bind(d2r::sig::SetUnitFlags, +[](Unit*, uint32_t, int32_t) noexcept {});
	Bind(d2r::sig::ModeCmdInit, +[](Unit*, int32_t, void*) noexcept {});
	Bind(d2r::sig::MissileOwner, +[](Game*, Unit*) noexcept -> void* { return nullptr; });
	Bind(d2r::sig::ModeCmdRun, +[](Game*, void*, int32_t) noexcept -> uint64_t { return ++g_deaths; });
	g_walk = WalkTo;

	const int failures = Retreats("Mendeln", RathmaPoison, 1, 225) + Retreats("Rathma", RathmaBone, 3, 226);
	if (failures == 0) std::puts("PASS Mendeln and Rathma walk into their portals");
	return failures;
}
