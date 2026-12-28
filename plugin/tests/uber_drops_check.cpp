// Diablo Clone's death opens PD2's gold portal to Harrogath at the body, once, at every tier (#3901); the mini-ubers' does not.
#include "../core-events/uber_drops.cpp"

#include <cstring>

namespace {

alignas(8) uint8_t g_game[0x2000], g_monster[0x400];
uint32_t g_seed[2] = {1, 666};
int32_t g_tier = 0;
int g_items = 0, g_opened = 0;
int32_t g_portal[4] {};  // object, x, y, level

template <class Fn> void Bind(sigscan::Entry& entry, Fn* fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

auto Counter(uint8_t*, uint32_t* key) noexcept -> int32_t* {
	static int32_t none = 0;
	return *key == TierKey ? &g_tier : &(none = 0);
}
auto ItemRow(uint8_t, uint32_t) noexcept -> int32_t { return 1; }
auto Stat(Unit*, int32_t, int32_t) noexcept -> int32_t { return 110; }
void SetStat(Unit*, int32_t, int32_t, int32_t) noexcept {}
auto DropAt(Game*, Unit* unit, int32_t, int32_t, int32_t, uint32_t) noexcept -> void* { return ++g_items, unit; }
auto ItemValue(Unit*) noexcept -> int32_t { return QualityUnique; }
void Coords(Unit*, int32_t* xy) noexcept { xy[0] = 15129, xy[1] = 6548; }
auto Room(Unit*) noexcept -> void* { return g_game; }

}  // namespace

auto OpenPortalAt(Game*, void* near, int32_t row, int32_t x, int32_t y, int32_t level) noexcept -> Unit* {
	const int32_t portal[] = {row, x, y, level};
	std::memcpy(g_portal, portal, sizeof(portal));
	return ++g_opened, static_cast<Unit*>(near);
}

int main() {
	Bind(d2r::sig::GameCounter, Counter);
	Bind(d2r::sig::ItemRowByCode, ItemRow);
	Bind(d2r::sig::UnitStat, Stat);
	Bind(d2r::sig::SetUnitStat, SetStat);
	Bind(d2r::sig::DropItemAt, DropAt);
	Bind(d2r::sig::ItemQuality, ItemValue);
	Bind(d2r::sig::ItemLevel, ItemValue);
	Bind(d2r::sig::UnitCoords, Coords);
	Bind(d2r::sig::UnitRoom, Room);

	int failures = 0;
	const auto check = [&](const char* label, bool ok) {
		if (!ok) std::printf("FAIL %s\n", label);
		failures += !ok;
	};
	const auto die = [](int32_t classId) {
		g_items = g_opened = 0;
		std::memcpy(g_monster + d2r::rva::UnitClassId, &classId, sizeof(classId));
		UberDeathDrops(reinterpret_cast<Game*>(g_game), reinterpret_cast<Unit*>(g_monster), g_seed);
	};
	for (g_tier = 0; g_tier < 3; ++g_tier) {
		die(Dclone);
		check("Diablo Clone drops Annihilus", g_items >= 1);
		check("one gold portal to Harrogath at the body",
		      g_opened == 1 && g_portal[0] == GoldPortal && g_portal[1] == 15129 && g_portal[2] == 6548 && g_portal[3] == 109);
	}
	die(706);  // Uber Izual
	check("a mini-uber drops its organ and opens nothing", g_items == 1 && g_opened == 0);
	die(247);
	check("any other death does nothing", g_items == 0 && g_opened == 0);
	if (!failures) std::puts("uber drops: OK");
	return failures;
}
