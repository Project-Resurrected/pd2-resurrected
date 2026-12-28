// The character screen's Dragon Tail line (core-ui/descdam_lines.cpp, descdam 16) on fake engine calls: PD2's kick base, which the
// server kick deals, and the explosion on top (#3945).
#include "../core-ui/descdam_lines.cpp"

#include <cstdio>
#include <iterator>
#include <map>

namespace {

using namespace descdam_lines;
using Stats = std::map<int32_t, int32_t>;

struct Thing {
	Stats stats;
	bool linked = true;  // a weapon: its stats count on the player
};

constexpr int32_t Strength = 0, FireDamage = 48;  // FireDamage: on the player without the claw's
Thing g_player, g_claw;
int32_t g_shownMin = 0, g_shownMax = 0, g_boots = 0, g_calc = 0;

auto Of(void* unit) noexcept -> Thing& { return *static_cast<Thing*>(unit); }

auto StatOf(void* unit, int32_t stat, int32_t) noexcept -> int32_t {
	const Stats& s = Of(unit).stats;
	const auto it = s.find(stat);
	return it != s.end() ? it->second : 0;
}
auto Inventory(void* unit, const char*, int32_t) noexcept -> void* { return unit; }
auto Wielded(void*) noexcept -> void* { return &g_claw; }
auto Usable(void*) noexcept -> int32_t { return 1; }
auto IsType(void*, int32_t type) noexcept -> int32_t { return type == kick_base::TypeWeapon ? 1 : 0; }
auto Attached(void* item, int32_t*) noexcept -> uint64_t { return Of(item).linked ? 1 : 0; }
void Link(void*, void* item, int32_t on) noexcept { Of(item).linked = on != 0; }
auto NoCharges() noexcept -> int32_t { return 0; }
// D2R's boots helper: the boots' damage, and their Strength bonus (100 on all our boots) into the kick's percent
void Boots(void* unit, int32_t* min, int32_t* max, int32_t* pct) noexcept {
	*min += g_boots, *max += 2 * g_boots, *pct += StatOf(unit, Strength, 0);
}
auto Calc(uint8_t, void*, int32_t calc, int32_t, int32_t) noexcept -> int32_t { return calc == 77 ? g_calc : 0; }
// D2R's rest of the line: the elemental damage of all gear whose stats are on; the claw's must be
void Rest(void* unit, int32_t* min, int32_t* max, int32_t*, uint64_t, void*) noexcept {
	const int32_t fire = StatOf(unit, FireDamage, 0) + (g_claw.linked ? StatOf(&g_claw, FireDamage, 0) : 0);
	*min += fire, *max += fire;
}
void Shown(int32_t min, int32_t max, char* text) noexcept {
	g_shownMin = min, g_shownMax = max;
	std::snprintf(text, 32, "%d-%d", min, max);
}
void Resize(Line*, size_t) noexcept {}

template <class Fn>
void Fake(sigscan::Entry& entry, Fn* fn) noexcept {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

auto HandlerOf(int32_t id) noexcept -> Handler {
	for (size_t i = 0; i < std::size(Ids); ++i) {
		if (Ids[i] == id) {
			return Ours[i];
		}
	}
	return nullptr;
}

int g_fail = 0;
void Check(const char* name, bool ok) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	g_fail += ok ? 0 : 1;
}

}  // namespace

int main() {
	Fake(d2r::sig::UnitStat, &StatOf);
	Fake(d2r::sig::UnitInventory, &Inventory);
	Fake(d2r::sig::ItemIsType, &IsType);
	Fake(d2r::sig::ItemStatsAttached, &Attached);
	Fake(d2r::sig::StatListLink, &Link);
	Fake(d2r::sig::EvalSkillCalc, &Calc);
	Fake(KickPercent, &NoCharges);
	Fake(KickItemDamage, &Boots);
	Fake(WeaponFillRest, &Rest);
	Fake(FormatRange, &Shown);
	Fake(StringResize, &Resize);
	g_weapon = &Wielded;
	g_usable = &Usable;

	const Handler tail = HandlerOf(16);
	Check("core-ui prints Dragon Tail's line", tail != nullptr);
	if (tail == nullptr) {
		return 1;
	}
	alignas(8) uint8_t record[0x400] {};
	record[0] = 14, record[1] = 1;  // skill 270
	record[SkCalc1] = 77;
	record[SkEType] = 1;  // fire
	char text[32];
	Line line {text, 0};
	int32_t color = 0, none = 0;
	const auto show = [&] { tail(0, &g_player, &record, record, 20, &line, nullptr, &color, &none); };

	// A 40-80 claw with 100 fire damage, 10-20 more damage and 7 fire damage from the other gear, 200 dexterity, boots 80-160,
	// 100 strength: the kick is (10 + 80 + 200/4) x 2 to (20 + 160 + 200/3) x 2 = 280 to 493, its explosion 200% more
	g_claw.stats = {{kick_base::StatMin, 40}, {kick_base::StatMax, 80}, {FireDamage, 100}};
	g_player.stats = {{kick_base::StatMin, 50}, {kick_base::StatMax, 100}, {kick_base::StatDex, 200}, {Strength, 100}, {FireDamage, 7}};
	g_boots = 80;
	g_calc = 200;
	show();
	Check("the kick without the claw's own damage, the explosion, and all fire damage, the claw's too", g_shownMin == 280 * 3 + 107);
	Check("and its maximum", g_shownMax == 493 * 3 + 107);
	Check("a fire skill's line is red", color == 1);
	g_player.stats[Strength] = 300;
	show();
	Check("strength raises the whole kick by 1% a point, not only the boots' part", g_shownMin == 140 * 4 * 3 + 107);
	g_player.stats[kick_base::StatMin] += 30;
	show();
	Check("a charm's +30 minimum damage counts", g_shownMin == 170 * 4 * 3 + 107);
	g_player.stats[FireMastery] = 50;
	show();
	Check("fire skill damage raises the explosion", g_shownMin == 680 + 680 * 250 / 100 + 107);
	return g_fail;
}
